#include "d3d9_pipeline.h"
#include "logger.h"

#include <algorithm>
#include <cstring>

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3)                              \
    ((DWORD)(BYTE)(ch0) | ((DWORD)(BYTE)(ch1) << 8) |               \
     ((DWORD)(BYTE)(ch2) << 16) | ((DWORD)(BYTE)(ch3) << 24))
#endif

namespace lightao {

namespace {

constexpr D3DFORMAT kFourccINTZ = static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z'));
constexpr D3DFORMAT kFourccDF24 = static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '2', '4'));

struct QuadVertex {
    float x, y, z, rhw;
    float u, v;
};

constexpr DWORD kQuadFvf = D3DFVF_XYZRHW | D3DFVF_TEX1;

template <typename T>
void SafeReleaseCom(T*& ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

} // namespace

const char* DepthFormatToString(DepthFormatKind kind) {
    switch (kind) {
        case DepthFormatKind::None: return "None";
        case DepthFormatKind::INTZ: return "INTZ";
        case DepthFormatKind::DF24: return "DF24";
    }
    return "None";
}

D3D9Pipeline::~D3D9Pipeline() {
    Shutdown();
}

HRESULT D3D9Pipeline::RawSetDepthStencil(IDirect3DSurface9* surf) {
    if (!device_) {
        return E_FAIL;
    }
    if (rawSetDepthStencil_) {
        return rawSetDepthStencil_(device_, surf);
    }
    return device_->SetDepthStencilSurface(surf);
}

bool D3D9Pipeline::Initialize(IDirect3DDevice9* device,
                              UINT backbufferWidth,
                              UINT backbufferHeight,
                              D3DMULTISAMPLE_TYPE multiSampleType,
                              const Config& config,
                              SetDepthStencilFn rawSetDepthStencil) {
    Shutdown();
    if (!device || backbufferWidth == 0 || backbufferHeight == 0) {
        Logger::Instance().Error("D3D9Pipeline::Initialize invalid arguments");
        return false;
    }

    device_ = device;
    rawSetDepthStencil_ = rawSetDepthStencil;
    width_ = backbufferWidth;
    height_ = backbufferHeight;
    halfResolution_ = config.halfResolution;
    msaaActive_ = (multiSampleType != D3DMULTISAMPLE_NONE);
    deviceLost_ = false;
    lastLoggedBypass_ = BypassReason::None;

    // Log GPU adapter info
    IDirect3D9* d3d9 = nullptr;
    D3DDEVICE_CREATION_PARAMETERS creationParams{};
    if (SUCCEEDED(device_->GetDirect3D(&d3d9)) && d3d9) {
        if (SUCCEEDED(device_->GetCreationParameters(&creationParams))) {
            D3DADAPTER_IDENTIFIER9 ident{};
            if (SUCCEEDED(d3d9->GetAdapterIdentifier(creationParams.AdapterOrdinal, 0, &ident))) {
                Logger::Instance().Info("GPU Adapter: %s (Backbuffer %ux%u, MSAA=%d)",
                                        ident.Description, width_, height_,
                                        static_cast<int>(multiSampleType));
            }
        }
        d3d9->Release();
    }

    std::string shaderErr;
    if (!CompileLightAOShaders(device_, config.sampleCount, shaders_, shaderErr)) {
        Logger::Instance().Error("Shader compile error: %s", shaderErr.c_str());
        Shutdown();
        return false;
    }

    if (msaaActive_) {
        Logger::Instance().Warn(
            "In-game MSAA is active (MultiSampleType=%d); entering Safe Bypass. "
            "Disable Anti-Aliasing in GTA SA Display settings to enable LightAO.",
            static_cast<int>(multiSampleType));
        return true;
    }

    if (!CreateDepthResources(width_, height_)) {
        Logger::Instance().Warn("Readable Depth Surface (INTZ/DF24) unsupported; entering Safe Bypass.");
        return true;
    }

    if (!CreateRenderTargets(width_, height_, halfResolution_)) {
        Logger::Instance().Error("Failed to create AO render targets.");
        ReleaseDefaultPoolResources();
        return false;
    }

    if (FAILED(device_->CreateStateBlock(D3DSBT_ALL, &savedState_))) {
        Logger::Instance().Error("Failed to create D3D9 state block.");
        ReleaseDefaultPoolResources();
        return false;
    }

    Logger::Instance().Info(
        "D3D9Pipeline initialized: depth=%s, AO target=%ux%u (Preset=%s, Samples=%d)",
        DepthFormatToString(depthFormat_), aoWidth_, aoHeight_,
        PresetToString(config.preset), config.sampleCount);
    return true;
}

void D3D9Pipeline::OnLostDevice() {
    deviceLost_ = true;
    ReleaseDefaultPoolResources();
    Logger::Instance().Info("D3D9Pipeline::OnLostDevice released default-pool resources");
}

bool D3D9Pipeline::OnResetDevice(IDirect3DDevice9* device,
                                 UINT backbufferWidth,
                                 UINT backbufferHeight,
                                 D3DMULTISAMPLE_TYPE multiSampleType,
                                 const Config& config,
                                 SetDepthStencilFn rawSetDepthStencil) {
    ReleaseDefaultPoolResources();
    device_ = device;
    rawSetDepthStencil_ = rawSetDepthStencil;
    width_ = backbufferWidth;
    height_ = backbufferHeight;
    halfResolution_ = config.halfResolution;
    msaaActive_ = (multiSampleType != D3DMULTISAMPLE_NONE);
    deviceLost_ = false;
    lastLoggedBypass_ = BypassReason::None;

    if (!device_ || width_ == 0 || height_ == 0) {
        return false;
    }

    if (!shaders_.IsValid() || shaders_.compiledSampleCount != config.sampleCount) {
        std::string shaderErr;
        if (!CompileLightAOShaders(device_, config.sampleCount, shaders_, shaderErr)) {
            Logger::Instance().Error("Shader recompile on reset failed: %s", shaderErr.c_str());
            return false;
        }
    }

    if (msaaActive_) {
        Logger::Instance().Warn(
            "D3D9 Reset detected MSAA=%d; entering Safe Bypass until Anti-Aliasing is disabled.",
            static_cast<int>(multiSampleType));
        return true;
    }

    if (!CreateDepthResources(width_, height_)) {
        Logger::Instance().Warn("Readable Depth Surface unavailable after Reset; entering Safe Bypass.");
        return true;
    }

    if (!CreateRenderTargets(width_, height_, halfResolution_)) {
        Logger::Instance().Error("Failed to recreate AO render targets after Reset.");
        ReleaseDefaultPoolResources();
        return false;
    }

    if (FAILED(device_->CreateStateBlock(D3DSBT_ALL, &savedState_))) {
        Logger::Instance().Error("Failed to recreate D3D9 state block after Reset.");
        ReleaseDefaultPoolResources();
        return false;
    }

    Logger::Instance().Info("D3D9Pipeline::OnResetDevice succeeded (%ux%u, depth=%s, AO=%ux%u)",
                            width_, height_, DepthFormatToString(depthFormat_), aoWidth_, aoHeight_);
    return true;
}

void D3D9Pipeline::Shutdown() {
    ReleaseDefaultPoolResources();
    shaders_.Release();
    device_ = nullptr;
    rawSetDepthStencil_ = nullptr;
    width_ = 0;
    height_ = 0;
    aoWidth_ = 0;
    aoHeight_ = 0;
    msaaActive_ = false;
    deviceLost_ = false;
    depthFormat_ = DepthFormatKind::None;
}

bool D3D9Pipeline::ApplyConfig(const Config& config) {
    if (!device_ || deviceLost_) {
        return false;
    }

    if (!shaders_.IsValid() || shaders_.compiledSampleCount != config.sampleCount) {
        std::string shaderErr;
        if (!CompileLightAOShaders(device_, config.sampleCount, shaders_, shaderErr)) {
            Logger::Instance().Error("Live shader recompile failed: %s", shaderErr.c_str());
            return false;
        }
    }

    if (!msaaActive_ && IsDepthReady() && halfResolution_ != config.halfResolution) {
        SafeReleaseCom(aoSurfA_);
        SafeReleaseCom(aoTexA_);
        SafeReleaseCom(aoSurfB_);
        SafeReleaseCom(aoTexB_);
        halfResolution_ = config.halfResolution;
        if (!CreateRenderTargets(width_, height_, halfResolution_)) {
            Logger::Instance().Error("Failed to resize AO render targets on config reload.");
            return false;
        }
        Logger::Instance().Info("Resized AO targets to %ux%u (HalfResolution=%d)",
                                aoWidth_, aoHeight_, halfResolution_ ? 1 : 0);
    }

    return true;
}

bool D3D9Pipeline::CreateDepthResources(UINT width, UINT height) {
    depthFormat_ = DepthFormatKind::None;
    SafeReleaseCom(depthSurface_);
    SafeReleaseCom(depthTexture_);

    IDirect3D9* d3d9 = nullptr;
    D3DDEVICE_CREATION_PARAMETERS cp{};
    D3DDISPLAYMODE mode{};
    bool canCheckFormat = false;
    if (SUCCEEDED(device_->GetDirect3D(&d3d9)) && d3d9) {
        if (SUCCEEDED(device_->GetCreationParameters(&cp)) &&
            SUCCEEDED(d3d9->GetAdapterDisplayMode(cp.AdapterOrdinal, &mode))) {
            canCheckFormat = true;
        }
    }

    auto tryFormat = [&](D3DFORMAT fmt, DepthFormatKind kind) -> bool {
        if (canCheckFormat) {
            HRESULT chk = d3d9->CheckDeviceFormat(
                cp.AdapterOrdinal, cp.DeviceType, mode.Format,
                D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, fmt);
            if (FAILED(chk)) {
                return false;
            }
        }
        IDirect3DTexture9* tex = nullptr;
        HRESULT hr = device_->CreateTexture(
            width, height, 1, D3DUSAGE_DEPTHSTENCIL, fmt, D3DPOOL_DEFAULT, &tex, nullptr);
        if (FAILED(hr) || !tex) {
            return false;
        }
        IDirect3DSurface9* surf = nullptr;
        hr = tex->GetSurfaceLevel(0, &surf);
        if (FAILED(hr) || !surf) {
            tex->Release();
            return false;
        }
        depthTexture_ = tex;
        depthSurface_ = surf;
        depthFormat_ = kind;
        return true;
    };

    bool ok = tryFormat(kFourccINTZ, DepthFormatKind::INTZ);
    if (!ok) {
        ok = tryFormat(kFourccDF24, DepthFormatKind::DF24);
    }

    if (d3d9) {
        d3d9->Release();
    }
    return ok;
}

bool D3D9Pipeline::CreateRenderTargets(UINT width, UINT height, bool halfResolution) {
    SafeReleaseCom(aoSurfA_);
    SafeReleaseCom(aoTexA_);
    SafeReleaseCom(aoSurfB_);
    SafeReleaseCom(aoTexB_);

    aoWidth_ = halfResolution ? std::max<UINT>(1, width / 2) : width;
    aoHeight_ = halfResolution ? std::max<UINT>(1, height / 2) : height;

    auto createTarget = [&](IDirect3DTexture9** outTex, IDirect3DSurface9** outSurf) -> bool {
        HRESULT hr = device_->CreateTexture(
            aoWidth_, aoHeight_, 1, D3DUSAGE_RENDERTARGET,
            D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, outTex, nullptr);
        if (FAILED(hr) || !(*outTex)) {
            return false;
        }
        hr = (*outTex)->GetSurfaceLevel(0, outSurf);
        if (FAILED(hr) || !(*outSurf)) {
            SafeReleaseCom(*outTex);
            return false;
        }
        return true;
    };

    if (!createTarget(&aoTexA_, &aoSurfA_)) {
        return false;
    }
    if (!createTarget(&aoTexB_, &aoSurfB_)) {
        SafeReleaseCom(aoSurfA_);
        SafeReleaseCom(aoTexA_);
        return false;
    }
    return true;
}

void D3D9Pipeline::ReleaseDefaultPoolResources() {
    SafeReleaseCom(savedState_);
    SafeReleaseCom(aoSurfA_);
    SafeReleaseCom(aoTexA_);
    SafeReleaseCom(aoSurfB_);
    SafeReleaseCom(aoTexB_);
    SafeReleaseCom(depthSurface_);
    SafeReleaseCom(depthTexture_);
    depthFormat_ = DepthFormatKind::None;
}

void D3D9Pipeline::DrawFullscreenQuad(float width, float height) {
    const QuadVertex verts[4] = {
        {-0.5f,          -0.5f,           0.0f, 1.0f, 0.0f, 0.0f},
        {width - 0.5f,   -0.5f,           0.0f, 1.0f, 1.0f, 0.0f},
        {-0.5f,          height - 0.5f,   0.0f, 1.0f, 0.0f, 1.0f},
        {width - 0.5f,   height - 0.5f,   0.0f, 1.0f, 1.0f, 1.0f}
    };
    device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, verts, sizeof(QuadVertex));
}

BypassReason D3D9Pipeline::Execute(const CameraFrameInfo& camera, const Config& config) {
    FrameBypassInput bypassIn{};
    bypassIn.userEnabled = config.enabled;
    bypassIn.msaaActive = msaaActive_;
    bypassIn.pauseMenuActive = camera.pauseMenuActive;
    bypassIn.deviceLost = deviceLost_ || !device_ || !shaders_.IsValid();
    bypassIn.depthSurfaceReady = IsDepthReady() && aoSurfA_ != nullptr && aoSurfB_ != nullptr && savedState_ != nullptr;
    bypassIn.nearPlane = camera.nearPlane;
    bypassIn.farPlane = camera.farPlane;

    BypassReason bypass = EvaluateSafeBypass(bypassIn);
    if (bypass != BypassReason::None) {
        if (bypass != lastLoggedBypass_) {
            Logger::Instance().Info("Safe Bypass active: %s", BypassReasonToString(bypass));
            lastLoggedBypass_ = bypass;
        }
        return bypass;
    }
    if (lastLoggedBypass_ != BypassReason::None) {
        Logger::Instance().Info("Safe Bypass cleared; resuming LightAO");
        lastLoggedBypass_ = BypassReason::None;
    }

    IDirect3DSurface9* origRT0 = nullptr;
    IDirect3DSurface9* origDS = nullptr;
    if (FAILED(device_->GetRenderTarget(0, &origRT0)) || !origRT0) {
        return BypassReason::DeviceLost;
    }
    device_->GetDepthStencilSurface(&origDS);

    savedState_->Capture();

    // Unbind depth-stencil surface so AMD/Intel/NVIDIA drivers allow sampling INTZ/DF24
    RawSetDepthStencil(nullptr);

    // Common clean fullscreen states
    device_->SetVertexShader(nullptr);
    device_->SetFVF(kQuadFvf);
    device_->SetRenderState(D3DRS_ZENABLE, FALSE);
    device_->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device_->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device_->SetRenderState(D3DRS_LIGHTING, FALSE);
    device_->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device_->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    device_->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    device_->SetRenderState(D3DRS_CLIPPING, FALSE);
    device_->SetRenderState(D3DRS_COLORWRITEENABLE,
                            D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                            D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);

    for (DWORD s = 0; s < 2; ++s) {
        device_->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device_->SetSamplerState(s, D3DSAMP_SRGBTEXTURE, FALSE);
    }

    const DistanceFadeRange fade = ComputeDistanceFade(
        config.fadeStart, config.fadeEnd, camera.fogEnd, camera.farPlane);

    const float aspect = (height_ > 0)
        ? (static_cast<float>(width_) / static_cast<float>(height_))
        : (16.0f / 9.0f);

    if (config.debugView != DebugView::DepthView) {
        D3DVIEWPORT9 aoVp{};
        aoVp.X = 0;
        aoVp.Y = 0;
        aoVp.Width = aoWidth_;
        aoVp.Height = aoHeight_;
        aoVp.MinZ = 0.0f;
        aoVp.MaxZ = 1.0f;

        // Pass 1: Occlusion Pass (depthTexture_ -> aoSurfA_)
        device_->SetRenderTarget(0, aoSurfA_);
        device_->SetViewport(&aoVp);
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device_->SetTexture(0, depthTexture_);
        device_->SetTexture(1, nullptr);
        device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        device_->SetPixelShader(shaders_.occlusionPS);

        const float cProj[4] = {camera.proj11, camera.proj22, camera.proj33, camera.proj43};
        const float cAo[4] = {config.intensity, config.radius, config.bias, aspect};
        const float cFade[4] = {
            fade.startMeters,
            fade.endMeters,
            1.0f / static_cast<float>(aoWidth_),
            1.0f / static_cast<float>(aoHeight_)
        };
        device_->SetPixelShaderConstantF(0, cProj, 1);
        device_->SetPixelShaderConstantF(1, cAo, 1);
        device_->SetPixelShaderConstantF(2, cFade, 1);
        DrawFullscreenQuad(static_cast<float>(aoWidth_), static_cast<float>(aoHeight_));

        // Pass 2: Edge-Preserving Blur Horizontal (aoTexA_ -> aoSurfB_)
        device_->SetRenderTarget(0, aoSurfB_);
        device_->SetViewport(&aoVp);
        device_->SetTexture(0, aoTexA_);
        device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        device_->SetPixelShader(shaders_.blurPS);

        const float cBlurH[4] = {1.0f / static_cast<float>(aoWidth_), 0.0f, config.blurSharpness, 0.0f};
        device_->SetPixelShaderConstantF(0, cBlurH, 1);
        DrawFullscreenQuad(static_cast<float>(aoWidth_), static_cast<float>(aoHeight_));

        // Pass 3: Edge-Preserving Blur Vertical (aoTexB_ -> aoSurfA_)
        device_->SetRenderTarget(0, aoSurfA_);
        device_->SetViewport(&aoVp);
        device_->SetTexture(0, aoTexB_);
        const float cBlurV[4] = {0.0f, 1.0f / static_cast<float>(aoHeight_), config.blurSharpness, 0.0f};
        device_->SetPixelShaderConstantF(0, cBlurV, 1);
        DrawFullscreenQuad(static_cast<float>(aoWidth_), static_cast<float>(aoHeight_));
    }

    // Pass 4: Composite Pass onto original scene backbuffer at HUD Boundary
    D3DVIEWPORT9 fullVp{};
    fullVp.X = 0;
    fullVp.Y = 0;
    fullVp.Width = width_;
    fullVp.Height = height_;
    fullVp.MinZ = 0.0f;
    fullVp.MaxZ = 1.0f;

    device_->SetRenderTarget(0, origRT0);
    device_->SetViewport(&fullVp);
    device_->SetTexture(0, aoTexA_);
    device_->SetTexture(1, depthTexture_);
    device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    device_->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_POINT);

    if (config.debugView == DebugView::Off) {
        // Hardware multiplicative blend: dst = dst * ao (zero backbuffer copy!)
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device_->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        device_->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
        device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
    } else {
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    }

    device_->SetPixelShader(shaders_.compositePS);
    const float cComp[4] = {
        static_cast<float>(static_cast<int>(config.debugView)),
        camera.proj33,
        camera.proj43,
        fade.endMeters
    };
    device_->SetPixelShaderConstantF(0, cComp, 1);
    DrawFullscreenQuad(static_cast<float>(width_), static_cast<float>(height_));

    // Restore textures, render targets, depth-stencil, and all D3D9 states
    device_->SetTexture(0, nullptr);
    device_->SetTexture(1, nullptr);
    device_->SetPixelShader(nullptr);
    device_->SetRenderTarget(0, origRT0);
    RawSetDepthStencil(origDS);
    savedState_->Apply();

    SafeReleaseCom(origRT0);
    SafeReleaseCom(origDS);
    return BypassReason::None;
}

} // namespace lightao
