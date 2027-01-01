#include "../src/config.h"
#include "../src/d3d9_pipeline.h"
#include "../src/logger.h"
#include "../src/policy.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <d3d9.h>
#include <fstream>
#include <string>
#include <windows.h>

using namespace lightao;

namespace {

int gTestsRun = 0;
int gTestsFailed = 0;

#define EXPECT_TRUE(cond)                                                     \
    do {                                                                      \
        ++gTestsRun;                                                          \
        if (!(cond)) {                                                        \
            ++gTestsFailed;                                                   \
            std::printf("[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
        }                                                                     \
    } while (0)

#define EXPECT_EQ(a, b)                                                       \
    do {                                                                      \
        ++gTestsRun;                                                          \
        if (!((a) == (b))) {                                                  \
            ++gTestsFailed;                                                   \
            std::printf("[FAIL] %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); \
        }                                                                     \
    } while (0)

#define EXPECT_NEAR(a, b, eps)                                                \
    do {                                                                      \
        ++gTestsRun;                                                          \
        if (std::fabs((a) - (b)) > (eps)) {                                   \
            ++gTestsFailed;                                                   \
            std::printf("[FAIL] %s:%d: %s (%.4f) != %s (%.4f)\n",             \
                        __FILE__, __LINE__, #a, static_cast<double>(a),       \
                        #b, static_cast<double>(b));                          \
        }                                                                     \
    } while (0)

void TestConfigDefaultsAndPresets() {
    Config def = DefaultConfig();
    EXPECT_TRUE(def.enabled);
    EXPECT_EQ(def.preset, QualityPreset::Performance);
    EXPECT_TRUE(def.halfResolution);
    EXPECT_EQ(def.sampleCount, 6);
    EXPECT_NEAR(def.fadeStart, 60.0f, 1e-3f);
    EXPECT_NEAR(def.fadeEnd, 120.0f, 1e-3f);
    EXPECT_EQ(def.debugView, DebugView::Off);
    EXPECT_EQ(def.toggleKey.vkCode, 0x7A); // F11
    EXPECT_TRUE(!def.toggleKey.requireShift && !def.toggleKey.requireCtrl);
    EXPECT_EQ(def.reloadKey.vkCode, 0x7A);
    EXPECT_TRUE(def.reloadKey.requireShift);
    EXPECT_EQ(def.debugKey.vkCode, 0x7A);
    EXPECT_TRUE(def.debugKey.requireCtrl);

    Config bal = ParseConfigText("Preset=Balanced\n");
    EXPECT_EQ(bal.preset, QualityPreset::Balanced);
    EXPECT_TRUE(bal.halfResolution);
    EXPECT_EQ(bal.sampleCount, 10);

    Config qual = ParseConfigText("Preset=Quality\n");
    EXPECT_EQ(qual.preset, QualityPreset::Quality);
    EXPECT_TRUE(!qual.halfResolution);
    EXPECT_EQ(qual.sampleCount, 12);

    Config custom = ParseConfigText(
        "Preset=Performance\n"
        "HalfResolution=0\n"
        "Samples=8\n"
        "Intensity=2.0\n"
        "Radius=2.5\n"
        "Bias=0.08\n"
        "FadeStart=90\n"
        "FadeEnd=40\n" // invalid (< FadeStart), should auto-fix above FadeStart
        "DebugView=AoOnly\n"
        "ToggleKey=None\n"
        "ReloadKey=Alt+F12\n");
    EXPECT_TRUE(!custom.halfResolution);
    EXPECT_EQ(custom.sampleCount, 8);
    EXPECT_NEAR(custom.intensity, 2.0f, 1e-3f);
    EXPECT_NEAR(custom.radius, 2.5f, 1e-3f);
    EXPECT_TRUE(custom.fadeEnd > custom.fadeStart);
    EXPECT_EQ(custom.debugView, DebugView::AoOnly);
    EXPECT_EQ(custom.toggleKey.vkCode, 0);
    EXPECT_EQ(custom.reloadKey.vkCode, 0x7B); // F12
    EXPECT_TRUE(custom.reloadKey.requireAlt);

    EXPECT_EQ(NextDebugView(DebugView::Off), DebugView::AoOnly);
    EXPECT_EQ(NextDebugView(DebugView::AoOnly), DebugView::DepthView);
    EXPECT_EQ(NextDebugView(DebugView::DepthView), DebugView::Off);
}

void TestConfigAutoCreateAndReload() {
    const std::string tmpPath = "build/test_auto_lightao.ini";
    std::remove(tmpPath.c_str());

    bool created = false;
    Config cfg1 = LoadOrCreateConfig(tmpPath, &created);
    EXPECT_TRUE(created);
    EXPECT_EQ(cfg1.preset, QualityPreset::Performance);

    // Modify file and live reload
    {
        std::ofstream out(tmpPath, std::ios::trunc);
        out << "[General]\nEnabled=1\nPreset=Quality\n[AO]\nIntensity=1.75\n";
    }
    bool created2 = true;
    Config cfg2 = LoadOrCreateConfig(tmpPath, &created2);
    EXPECT_TRUE(!created2);
    EXPECT_EQ(cfg2.preset, QualityPreset::Quality);
    EXPECT_EQ(cfg2.sampleCount, 12);
    EXPECT_TRUE(!cfg2.halfResolution);
    EXPECT_NEAR(cfg2.intensity, 1.75f, 1e-3f);

    std::remove(tmpPath.c_str());
}

void TestSafeBypassAndDistanceFadePolicy() {
    FrameBypassInput in{};
    in.userEnabled = true;
    in.msaaActive = false;
    in.pauseMenuActive = false;
    in.deviceLost = false;
    in.depthSurfaceReady = true;
    in.nearPlane = 0.1f;
    in.farPlane = 300.0f;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::None);

    in.msaaActive = true;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::MsaaActive);
    in.msaaActive = false;

    in.pauseMenuActive = true;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::PauseMenuActive);
    in.pauseMenuActive = false;

    in.depthSurfaceReady = false;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::DepthSurfaceUnavailable);
    in.depthSurfaceReady = true;

    in.deviceLost = true;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::DeviceLost);
    in.deviceLost = false;

    in.userEnabled = false;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::UserDisabled);
    in.userEnabled = true;

    in.farPlane = 0.05f;
    EXPECT_EQ(EvaluateSafeBypass(in), BypassReason::InvalidCamera);

    // Distance Fade clamping
    DistanceFadeRange ext = ComputeDistanceFade(60.0f, 120.0f, 250.0f, 300.0f);
    EXPECT_NEAR(ext.startMeters, 60.0f, 1e-3f);
    EXPECT_NEAR(ext.endMeters, 120.0f, 1e-3f);

    DistanceFadeRange foggy = ComputeDistanceFade(60.0f, 120.0f, 80.0f, 300.0f);
    EXPECT_NEAR(foggy.startMeters, 60.0f, 1e-3f);
    EXPECT_NEAR(foggy.endMeters, 80.0f, 1e-3f);

    DistanceFadeRange interior = ComputeDistanceFade(60.0f, 120.0f, 40.0f, 50.0f);
    EXPECT_NEAR(interior.startMeters, 20.0f, 1e-3f);
    EXPECT_NEAR(interior.endMeters, 40.0f, 1e-3f);
}

struct SceneVertex {
    float x, y, z;
    DWORD color;
};

constexpr DWORD kSceneFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

D3DMATRIX MakePerspectiveLH(float fovY, float aspect, float zn, float zf) {
    D3DMATRIX m{};
    float yScale = 1.0f / std::tan(fovY * 0.5f);
    float xScale = yScale / aspect;
    m._11 = xScale;
    m._22 = yScale;
    m._33 = zf / (zf - zn);
    m._34 = 1.0f;
    m._43 = (-zn * zf) / (zf - zn);
    return m;
}

D3DMATRIX MakeIdentity() {
    D3DMATRIX m{};
    m._11 = m._22 = m._33 = m._44 = 1.0f;
    return m;
}

int ReadPixelLuma(IDirect3DDevice9* device, UINT w, UINT h, UINT px, UINT py) {
    IDirect3DSurface9* backbuf = nullptr;
    IDirect3DSurface9* sysSurf = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuf))) {
        return -1;
    }
    if (FAILED(device->CreateOffscreenPlainSurface(w, h, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sysSurf, nullptr))) {
        backbuf->Release();
        return -1;
    }
    int luma = -1;
    if (SUCCEEDED(device->GetRenderTargetData(backbuf, sysSurf))) {
        D3DLOCKED_RECT lr{};
        if (SUCCEEDED(sysSurf->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            const auto* row = static_cast<const unsigned char*>(lr.pBits) + py * lr.Pitch;
            int b = row[px * 4 + 0];
            int g = row[px * 4 + 1];
            int r = row[px * 4 + 2];
            luma = (r + g + b) / 3;
            sysSurf->UnlockRect();
        }
    }
    sysSurf->Release();
    backbuf->Release();
    return luma;
}

void DrawConcaveCornerScene(IDirect3DDevice9* device, const D3DMATRIX& proj) {
    D3DMATRIX id = MakeIdentity();
    device->SetTransform(D3DTS_WORLD, &id);
    device->SetTransform(D3DTS_VIEW, &id);
    device->SetTransform(D3DTS_PROJECTION, &proj);

    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetFVF(kSceneFvf);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetTexture(0, nullptr);

    const DWORD white = 0xFFFFFFFF;

    // Floor plane at y = -0.8, z in [2.0, 6.0], x in [-4.0, 4.0]
    const SceneVertex floorVerts[4] = {
        {-4.0f, -0.8f, 6.0f, white},
        { 4.0f, -0.8f, 6.0f, white},
        {-4.0f, -0.8f, 2.0f, white},
        { 4.0f, -0.8f, 2.0f, white}
    };

    // Back wall at z = 6.0, y in [-0.8, 1.5], x in [-4.0, 4.0]
    // Notice top of screen (y > 1.5 at z=6) remains open sky (Z = 1.0)!
    const SceneVertex backWallVerts[4] = {
        {-4.0f,  1.5f, 6.0f, white},
        { 4.0f,  1.5f, 6.0f, white},
        {-4.0f, -0.8f, 6.0f, white},
        { 4.0f, -0.8f, 6.0f, white}
    };

    // Perpendicular side wall at x = -0.2 sticking out toward camera (z in [3.0, 6.0])
    // Forms a strong 90-degree concave crease with back wall around (x=-0.2, y=-0.5..0.5, z=6.0)
    const SceneVertex sideWallVerts[4] = {
        {-0.2f,  1.5f, 3.0f, white},
        {-0.2f,  1.5f, 6.0f, white},
        {-0.2f, -0.8f, 3.0f, white},
        {-0.2f, -0.8f, 6.0f, white}
    };

    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, floorVerts, sizeof(SceneVertex));
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, backWallVerts, sizeof(SceneVertex));
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, sideWallVerts, sizeof(SceneVertex));
}

void TestHeadlessD3D9Pipeline() {
    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "LightAOTestWindow";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowA(wc.lpszClassName, "LightAO Test", WS_OVERLAPPEDWINDOW,
                              0, 0, 320, 240, nullptr, nullptr, wc.hInstance, nullptr);
    EXPECT_TRUE(hwnd != nullptr);

    IDirect3D9* d3d9 = Direct3DCreate9(D3D_SDK_VERSION);
    EXPECT_TRUE(d3d9 != nullptr);
    if (!d3d9) return;

    const UINT kW = 320;
    const UINT kH = 240;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hwnd;
    pp.BackBufferWidth = kW;
    pp.BackBufferHeight = kH;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.MultiSampleType = D3DMULTISAMPLE_NONE;

    IDirect3DDevice9* device = nullptr;
    HRESULT hr = d3d9->CreateDevice(
        D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
        D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &device);
    if (FAILED(hr)) {
        hr = d3d9->CreateDevice(
            D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
            D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &device);
    }
    EXPECT_TRUE(SUCCEEDED(hr) && device != nullptr);
    if (!device) {
        d3d9->Release();
        DestroyWindow(hwnd);
        return;
    }

    // 1. MSAA Safe Bypass test
    {
        D3D9Pipeline msaaPipe;
        Config cfg = DefaultConfig();
        EXPECT_TRUE(msaaPipe.Initialize(device, kW, kH, D3DMULTISAMPLE_2_SAMPLES, cfg));
        EXPECT_TRUE(msaaPipe.IsMsaaActive());
        EXPECT_TRUE(!msaaPipe.IsDepthReady());
        CameraFrameInfo cam{};
        EXPECT_EQ(msaaPipe.Execute(cam, cfg), BypassReason::MsaaActive);
        msaaPipe.Shutdown();
    }

    // 2. Real INTZ/DF24 depth capture + SAO corner darkening + sky preservation
    D3D9Pipeline pipeline;
    Config cfg = DefaultConfig();
    cfg.intensity = 1.8f;
    cfg.radius = 1.6f;
    cfg.bias = 0.03f;
    cfg.fadeStart = 60.0f;
    cfg.fadeEnd = 120.0f;

    EXPECT_TRUE(pipeline.Initialize(device, kW, kH, D3DMULTISAMPLE_NONE, cfg));
    EXPECT_TRUE(pipeline.IsDepthReady());
    EXPECT_TRUE(pipeline.GetDepthFormat() == DepthFormatKind::INTZ ||
                pipeline.GetDepthFormat() == DepthFormatKind::DF24);
    std::printf("[INFO] Headless GPU Readable Depth Surface format: %s\n",
                DepthFormatToString(pipeline.GetDepthFormat()));

    const float aspect = static_cast<float>(kW) / static_cast<float>(kH);
    const float nearP = 0.5f;
    const float farP = 200.0f;
    D3DMATRIX proj = MakePerspectiveLH(1.0471975f /* 60 deg */, aspect, nearP, farP);

    CameraFrameInfo cam{};
    cam.proj11 = proj._11;
    cam.proj22 = proj._22;
    cam.proj33 = proj._33;
    cam.proj43 = proj._43;
    cam.nearPlane = nearP;
    cam.farPlane = farP;
    cam.fogEnd = 200.0f;
    cam.pauseMenuActive = false;

    IDirect3DSurface9* origDS = nullptr;
    device->GetDepthStencilSurface(&origDS);
    device->SetDepthStencilSurface(pipeline.GetReadableDepthSurface());

    // Render normal AO composite
    device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFF, 1.0f, 0);
    device->BeginScene();
    DrawConcaveCornerScene(device, proj);
    BypassReason br = pipeline.Execute(cam, cfg);
    device->EndScene();
    EXPECT_EQ(br, BypassReason::None);

    // Sample sky (top-right), open flat back wall (middle-right), concave corner crease, and bottom edge
    int skyLuma = ReadPixelLuma(device, kW, kH, kW - 20, 10);
    int flatWallLuma = ReadPixelLuma(device, kW, kH, kW - 40, kH / 2);
    int cornerCreaseLuma = ReadPixelLuma(device, kW, kH, kW / 2 - 4, kH / 2 + 22);
    int bottomEdgeLuma = ReadPixelLuma(device, kW, kH, kW - 40, kH - 1);
    int bottomNearEdgeLuma = ReadPixelLuma(device, kW, kH, kW - 40, kH - 4);
    std::printf("[INFO] Luma (Normal AO): sky=%d, flatWall=%d, cornerCrease=%d, bottomEdge=%d, bottomNear=%d\n",
                skyLuma, flatWallLuma, cornerCreaseLuma, bottomEdgeLuma, bottomNearEdgeLuma);
    EXPECT_TRUE(skyLuma >= 253);             // Sky must remain untouched!
    EXPECT_TRUE(flatWallLuma >= 235);        // Open flat wall should stay bright
    EXPECT_TRUE(cornerCreaseLuma < flatWallLuma - 15); // Concave corner must be visibly darker!
    EXPECT_TRUE(bottomEdgeLuma >= 245);      // Bottom screen edge must NOT have dark artifact line!
    EXPECT_TRUE(bottomNearEdgeLuma >= 245);  // Near-bottom floor must NOT have dark artifact band!

    // 3. Debug View: Depth View must differentiate wall depth (< 150) vs sky (255)
    cfg.debugView = DebugView::DepthView;
    device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000, 1.0f, 0);
    device->BeginScene();
    DrawConcaveCornerScene(device, proj);
    EXPECT_EQ(pipeline.Execute(cam, cfg), BypassReason::None);
    device->EndScene();

    int depthSky = ReadPixelLuma(device, kW, kH, kW - 20, 10);
    int depthWall = ReadPixelLuma(device, kW, kH, kW - 40, kH / 2);
    std::printf("[INFO] Luma (DepthView): sky=%d, wall(z=6m)=%d\n", depthSky, depthWall);
    EXPECT_TRUE(depthSky >= 250);
    EXPECT_TRUE(depthWall > 0 && depthWall < 60); // 6m / 120m * 255 ~= 13

    // 4. Live config switch to Quality preset (full-res, 12 samples)
    cfg.debugView = DebugView::Off;
    cfg.preset = QualityPreset::Quality;
    cfg.halfResolution = false;
    cfg.sampleCount = 12;
    EXPECT_TRUE(pipeline.ApplyConfig(cfg));

    // 5. D3D9 Device Reset (Alt-Tab / resolution change) must succeed with zero resource leaks
    device->SetDepthStencilSurface(origDS);
    if (origDS) {
        origDS->Release();
        origDS = nullptr;
    }
    pipeline.OnLostDevice();

    pp.BackBufferWidth = 400;
    pp.BackBufferHeight = 300;
    hr = device->Reset(&pp);
    EXPECT_TRUE(SUCCEEDED(hr));
    if (SUCCEEDED(hr)) {
        EXPECT_TRUE(pipeline.OnResetDevice(device, pp.BackBufferWidth, pp.BackBufferHeight,
                                           pp.MultiSampleType, cfg));
        EXPECT_TRUE(pipeline.IsDepthReady());
        device->SetDepthStencilSurface(pipeline.GetReadableDepthSurface());
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFF, 1.0f, 0);
        device->BeginScene();
        DrawConcaveCornerScene(device, proj);
        EXPECT_EQ(pipeline.Execute(cam, cfg), BypassReason::None);
        device->EndScene();
    }

    pipeline.Shutdown();
    device->Release();
    d3d9->Release();
    DestroyWindow(hwnd);
}

} // namespace

int main() {
    Logger::Instance().Open("build/test_lightao.log");

    TestConfigDefaultsAndPresets();
    TestConfigAutoCreateAndReload();
    TestSafeBypassAndDistanceFadePolicy();
    TestHeadlessD3D9Pipeline();

    Logger::Instance().Close();

    std::printf("\n=== LightAO Test Summary: %d assertions, %d failed ===\n",
                gTestsRun, gTestsFailed);
    return (gTestsFailed == 0) ? 0 : 1;
}
