#pragma once

#include "config.h"
#include "policy.h"
#include "shaders.h"

#include <d3d9.h>
#include <string>

namespace lightao {

enum class DepthFormatKind {
    None = 0,
    INTZ,
    DF24
};

struct CameraFrameInfo {
    float proj11 = 1.0f;
    float proj22 = 1.0f;
    float proj33 = 1.0003f;
    float proj43 = -0.1f;
    float nearPlane = 0.1f;
    float farPlane = 300.0f;
    float fogEnd = 300.0f;
    bool pauseMenuActive = false;
};

using SetDepthStencilFn = HRESULT(WINAPI*)(IDirect3DDevice9*, IDirect3DSurface9*);

class D3D9Pipeline {
public:
    D3D9Pipeline() = default;
    ~D3D9Pipeline();

    D3D9Pipeline(const D3D9Pipeline&) = delete;
    D3D9Pipeline& operator=(const D3D9Pipeline&) = delete;

    // Initializes GPU resources and allocates Readable Depth Surface (INTZ with DF24 fallback).
    bool Initialize(IDirect3DDevice9* device,
                    UINT backbufferWidth,
                    UINT backbufferHeight,
                    D3DMULTISAMPLE_TYPE multiSampleType,
                    const Config& config,
                    SetDepthStencilFn rawSetDepthStencil = nullptr);

    // Releases all D3DPOOL_DEFAULT resources prior to IDirect3DDevice9::Reset.
    void OnLostDevice();

    // Recreates GPU resources after IDirect3DDevice9::Reset succeeds.
    bool OnResetDevice(IDirect3DDevice9* device,
                       UINT backbufferWidth,
                       UINT backbufferHeight,
                       D3DMULTISAMPLE_TYPE multiSampleType,
                       const Config& config,
                       SetDepthStencilFn rawSetDepthStencil = nullptr);

    // Releases all GPU resources permanently.
    void Shutdown();

    // Updates runtime config; recompiles shaders or resizes AO targets if preset changed.
    bool ApplyConfig(const Config& config);

    // Returns the hardware Readable Depth Surface (nullptr if Safe Bypass / unsupported).
    IDirect3DSurface9* GetReadableDepthSurface() const { return depthSurface_; }
    IDirect3DTexture9* GetReadableDepthTexture() const { return depthTexture_; }
    DepthFormatKind GetDepthFormat() const { return depthFormat_; }
    bool IsMsaaActive() const { return msaaActive_; }
    bool IsDepthReady() const { return depthSurface_ != nullptr && depthTexture_ != nullptr; }
    bool IsInitialized() const { return device_ != nullptr && shaders_.IsValid(); }

    // Runs Occlusion Pass -> Edge-Preserving Blur (H+V) -> Composite Pass at HUD Boundary.
    // Returns BypassReason::None if AO rendered, otherwise the Safe Bypass reason.
    BypassReason Execute(const CameraFrameInfo& camera, const Config& config);

private:
    bool CreateDepthResources(UINT width, UINT height);
    bool CreateRenderTargets(UINT width, UINT height, bool halfResolution);
    void ReleaseDefaultPoolResources();
    void DrawFullscreenQuad(float width, float height);
    HRESULT RawSetDepthStencil(IDirect3DSurface9* surf);

    IDirect3DDevice9* device_ = nullptr;
    SetDepthStencilFn rawSetDepthStencil_ = nullptr;

    UINT width_ = 0;
    UINT height_ = 0;
    UINT aoWidth_ = 0;
    UINT aoHeight_ = 0;
    bool halfResolution_ = true;
    bool msaaActive_ = false;
    bool deviceLost_ = false;
    DepthFormatKind depthFormat_ = DepthFormatKind::None;

    IDirect3DTexture9* depthTexture_ = nullptr;
    IDirect3DSurface9* depthSurface_ = nullptr;

    IDirect3DTexture9* aoTexA_ = nullptr;
    IDirect3DSurface9* aoSurfA_ = nullptr;
    IDirect3DTexture9* aoTexB_ = nullptr;
    IDirect3DSurface9* aoSurfB_ = nullptr;

    IDirect3DStateBlock9* savedState_ = nullptr;
    CompiledShaderSet shaders_{};
    BypassReason lastLoggedBypass_ = BypassReason::None;
};

const char* DepthFormatToString(DepthFormatKind kind);

} // namespace lightao
