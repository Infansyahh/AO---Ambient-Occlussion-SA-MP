#include "gtasa_hooks.h"
#include "config.h"
#include "d3d9_pipeline.h"
#include "logger.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <d3d9.h>
#include <string>

namespace lightao {

namespace {

// Verified GTA San Andreas 1.0 US (HOODLUM) addresses
constexpr uintptr_t kAddrRwD3D9Device            = 0x00C97C28;
constexpr uintptr_t kAddrRwD3D9PresentParams     = 0x00C9C040;
constexpr uintptr_t kAddrSceneRwCamera           = 0x00C1703C;
constexpr uintptr_t kAddrFrontEndMenuActive      = 0x00BA67A4;
constexpr uintptr_t kAddrCallRenderScene         = 0x0053EABF;
constexpr uintptr_t kAddrCallRenderEffects       = 0x0053EAD3;

constexpr size_t kVtableIdxReset                 = 16;
constexpr size_t kVtableIdxSetDepthStencil       = 39;

struct RwV2d {
    float x;
    float y;
};

// Verified RenderWare 3.6 RwCamera layout for GTA SA 1.0 US
// Confirmed from gta_sa.exe: 0x7EE1D0 (+0x80 near), 0x7EE2A0 (+0x84 far), 0x53EAB4 (+0x88 fog)
struct RwCameraMinimal {
    uint8_t pad0[0x68];
    RwV2d viewWindow;      // +0x68
    RwV2d recipViewWindow; // +0x70
    RwV2d viewOffset;      // +0x78
    float nearPlane;       // +0x80
    float farPlane;        // +0x84
    float fogPlane;        // +0x88
};

using RenderSceneFn         = void (__cdecl*)();
using RenderEffectsFn       = void (__cdecl*)();
using ResetFn               = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);

struct HookState {
    bool hooksInstalled = false;
    bool vtableHooked = false;
    bool needInitialZClear = false;
    bool inSetDepthHook = false;
    bool inResetHook = false;

    std::string iniPath;
    std::string logPath;
    Config config = DefaultConfig();
    D3D9Pipeline pipeline;

    IDirect3DDevice9* hookedDevice = nullptr;
    void** hookedVtable = nullptr;
    IDirect3DSurface9* origDepthSurface = nullptr;

    RenderSceneFn origRenderScene = nullptr;
    RenderEffectsFn origRenderEffects = nullptr;
    ResetFn origReset = nullptr;
    SetDepthStencilFn origSetDepthStencil = nullptr;

    bool prevToggleDown = false;
    bool prevReloadDown = false;
    bool prevDebugDown = false;
};

HookState gState;

std::string GetModuleDirectory(HMODULE mod) {
    char pathBuf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(mod, pathBuf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return ".";
    }
    std::string fullPath(pathBuf, len);
    size_t slash = fullPath.find_last_of("\\/");
    if (slash == std::string::npos) {
        return ".";
    }
    return fullPath.substr(0, slash);
}

bool PatchRelativeCall(uintptr_t callSite, void* newTarget, uintptr_t& outPrevTarget) {
    auto* site = reinterpret_cast<uint8_t*>(callSite);
    if (site[0] != 0xE8) {
        return false;
    }

    int32_t oldRel = 0;
    std::memcpy(&oldRel, site + 1, sizeof(oldRel));
    outPrevTarget = callSite + 5 + static_cast<uintptr_t>(oldRel);

    DWORD oldProtect = 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    int32_t newRel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(newTarget) - (callSite + 5));
    std::memcpy(site + 1, &newRel, sizeof(newRel));
    VirtualProtect(site, 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return true;
}

bool RestoreRelativeCall(uintptr_t callSite, uintptr_t prevTarget) {
    auto* site = reinterpret_cast<uint8_t*>(callSite);
    if (site[0] != 0xE8 || prevTarget == 0) {
        return false;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    int32_t origRel = static_cast<int32_t>(prevTarget - (callSite + 5));
    std::memcpy(site + 1, &origRel, sizeof(origRel));
    VirtualProtect(site, 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return true;
}

bool PatchVtableEntry(void** vtable, size_t index, void* newFn, void*& outOrigFn) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(&vtable[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    outOrigFn = vtable[index];
    vtable[index] = newFn;
    VirtualProtect(&vtable[index], sizeof(void*), oldProtect, &oldProtect);
    return true;
}

void ReleaseOrigDepthRef() {
    if (gState.origDepthSurface) {
        gState.origDepthSurface->Release();
        gState.origDepthSurface = nullptr;
    }
}

void BindReadableDepthIfReady(IDirect3DDevice9* device) {
    if (!device || !gState.pipeline.IsDepthReady()) {
        return;
    }

    IDirect3DSurface9* currentDS = nullptr;
    device->GetDepthStencilSurface(&currentDS);

    IDirect3DSurface9* readableDS = gState.pipeline.GetReadableDepthSurface();
    if (currentDS != readableDS) {
        if (!gState.origDepthSurface && currentDS) {
            gState.origDepthSurface = currentDS;
            gState.origDepthSurface->AddRef();
        }
        if (gState.origSetDepthStencil) {
            gState.origSetDepthStencil(device, readableDS);
        } else {
            device->SetDepthStencilSurface(readableDS);
        }
        gState.needInitialZClear = true;
    }

    if (currentDS) {
        currentDS->Release();
    }
}

HRESULT WINAPI HookedSetDepthStencilSurface(IDirect3DDevice9* device, IDirect3DSurface9* pNewZStencil) {
    if (gState.inSetDepthHook || !gState.origSetDepthStencil) {
        return D3D_OK;
    }

    gState.inSetDepthHook = true;
    IDirect3DSurface9* targetSurf = pNewZStencil;

    if (device == gState.hookedDevice && gState.pipeline.IsDepthReady() && pNewZStencil != nullptr) {
        IDirect3DSurface9* readableDS = gState.pipeline.GetReadableDepthSurface();
        if (pNewZStencil == readableDS || pNewZStencil == gState.origDepthSurface) {
            targetSurf = readableDS;
        } else {
            // Check if this surface matches main backbuffer dimensions (main Z-buffer)
            D3DSURFACE_DESC desc{};
            const auto* pp = reinterpret_cast<const D3DPRESENT_PARAMETERS*>(kAddrRwD3D9PresentParams);
            if (SUCCEEDED(pNewZStencil->GetDesc(&desc)) &&
                desc.Width == pp->BackBufferWidth &&
                desc.Height == pp->BackBufferHeight &&
                desc.MultiSampleType == D3DMULTISAMPLE_NONE) {
                ReleaseOrigDepthRef();
                gState.origDepthSurface = pNewZStencil;
                gState.origDepthSurface->AddRef();
                targetSurf = readableDS;
            }
        }
    }

    HRESULT hr = gState.origSetDepthStencil(device, targetSurf);
    gState.inSetDepthHook = false;
    return hr;
}

HRESULT WINAPI HookedReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* pPresentationParameters) {
    if (gState.inResetHook || !gState.origReset) {
        return D3D_OK;
    }

    gState.inResetHook = true;
    if (device == gState.hookedDevice) {
        Logger::Instance().Info("D3D9 Reset intercepted; releasing LightAO GPU resources");
        if (gState.origSetDepthStencil) {
            gState.inSetDepthHook = true;
            gState.origSetDepthStencil(device, gState.origDepthSurface);
            gState.inSetDepthHook = false;
        }
        ReleaseOrigDepthRef();
        gState.pipeline.OnLostDevice();
    }

    HRESULT hr = gState.origReset(device, pPresentationParameters);

    if (device == gState.hookedDevice && SUCCEEDED(hr) && pPresentationParameters) {
        gState.pipeline.OnResetDevice(
            device,
            pPresentationParameters->BackBufferWidth,
            pPresentationParameters->BackBufferHeight,
            pPresentationParameters->MultiSampleType,
            gState.config,
            gState.origSetDepthStencil);
        BindReadableDepthIfReady(device);
    }

    gState.inResetHook = false;
    return hr;
}

void EnsureDeviceInitialized() {
    auto* device = *reinterpret_cast<IDirect3DDevice9**>(kAddrRwD3D9Device);
    if (!device) {
        return;
    }

    if (gState.vtableHooked && gState.hookedDevice == device) {
        return;
    }

    const auto* pp = reinterpret_cast<const D3DPRESENT_PARAMETERS*>(kAddrRwD3D9PresentParams);
    if (!pp || pp->BackBufferWidth == 0 || pp->BackBufferHeight == 0) {
        return;
    }

    void** vtable = *reinterpret_cast<void***>(device);
    if (!vtable) {
        return;
    }

    Logger::Instance().Info("Initializing on D3D9 device=0x%p, vtable=0x%p (prevDevice=0x%p, prevVtable=0x%p)",
                            static_cast<void*>(device), static_cast<void*>(vtable),
                            static_cast<void*>(gState.hookedDevice), static_cast<void*>(gState.hookedVtable));

    // Release old device's cached depth surface before switching devices
    ReleaseOrigDepthRef();

    // Only patch vtable if this vtable is not already patched by us (prevents self-recursion!)
    const bool alreadyPatchedThisVtable =
        (gState.vtableHooked && gState.hookedVtable == vtable) ||
        (vtable[kVtableIdxReset] == reinterpret_cast<void*>(&HookedReset)) ||
        (vtable[kVtableIdxSetDepthStencil] == reinterpret_cast<void*>(&HookedSetDepthStencilSurface));

    if (!alreadyPatchedThisVtable) {
        // Restore previous distinct vtable if SA-MP wrapped RwD3D9Device with a proxy
        if (gState.vtableHooked && gState.hookedVtable && gState.hookedVtable != vtable) {
            void* dummy = nullptr;
            if (gState.origReset) {
                PatchVtableEntry(gState.hookedVtable, kVtableIdxReset,
                                 reinterpret_cast<void*>(gState.origReset), dummy);
            }
            if (gState.origSetDepthStencil) {
                PatchVtableEntry(gState.hookedVtable, kVtableIdxSetDepthStencil,
                                 reinterpret_cast<void*>(gState.origSetDepthStencil), dummy);
            }
        }

        void* origReset = nullptr;
        void* origSetDS = nullptr;

        if (!PatchVtableEntry(vtable, kVtableIdxReset, reinterpret_cast<void*>(&HookedReset), origReset)) {
            Logger::Instance().Error("Failed to hook IDirect3DDevice9::Reset");
            return;
        }
        if (!PatchVtableEntry(vtable, kVtableIdxSetDepthStencil,
                              reinterpret_cast<void*>(&HookedSetDepthStencilSurface), origSetDS)) {
            Logger::Instance().Error("Failed to hook IDirect3DDevice9::SetDepthStencilSurface");
            void* dummy = nullptr;
            PatchVtableEntry(vtable, kVtableIdxReset, origReset, dummy);
            return;
        }

        gState.hookedVtable = vtable;
        gState.origReset = reinterpret_cast<ResetFn>(origReset);
        gState.origSetDepthStencil = reinterpret_cast<SetDepthStencilFn>(origSetDS);
        gState.vtableHooked = true;
    }

    gState.hookedDevice = device;

    gState.pipeline.Initialize(
        device,
        pp->BackBufferWidth,
        pp->BackBufferHeight,
        pp->MultiSampleType,
        gState.config,
        gState.origSetDepthStencil);

    BindReadableDepthIfReady(device);
}

bool IsHotkeyDown(const HotkeyBinding& binding) {
    if (binding.vkCode <= 0) {
        return false;
    }
    if ((GetAsyncKeyState(binding.vkCode) & 0x8000) == 0) {
        return false;
    }
    const bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool ctrlDown  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool altDown   = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;

    return (shiftDown == binding.requireShift) &&
           (ctrlDown == binding.requireCtrl) &&
           (altDown == binding.requireAlt);
}

void PollHotkeys() {
    // Only react to hotkeys while GTA SA owns the foreground window
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD fgPid = 0;
        GetWindowThreadProcessId(fg, &fgPid);
        if (fgPid != GetCurrentProcessId()) {
            return;
        }
    }

    const bool reloadDown = IsHotkeyDown(gState.config.reloadKey);
    const bool debugDown  = IsHotkeyDown(gState.config.debugKey);
    const bool toggleDown = IsHotkeyDown(gState.config.toggleKey);

    if (reloadDown && !gState.prevReloadDown) {
        gState.config = LoadOrCreateConfig(gState.iniPath);
        gState.pipeline.ApplyConfig(gState.config);
        Logger::Instance().Info(
            "Reloaded LightAO.ini (Enabled=%d, Preset=%s, Samples=%d, Intensity=%.2f, Radius=%.2f)",
            gState.config.enabled ? 1 : 0,
            PresetToString(gState.config.preset),
            gState.config.sampleCount,
            gState.config.intensity,
            gState.config.radius);
    }

    if (debugDown && !gState.prevDebugDown) {
        gState.config.debugView = NextDebugView(gState.config.debugView);
        Logger::Instance().Info("Debug View switched to: %s",
                                DebugViewToString(gState.config.debugView));
    }

    if (toggleDown && !gState.prevToggleDown) {
        gState.config.enabled = !gState.config.enabled;
        Logger::Instance().Info("LightAO toggled: %s", gState.config.enabled ? "ON" : "OFF");
    }

    gState.prevReloadDown = reloadDown;
    gState.prevDebugDown  = debugDown;
    gState.prevToggleDown = toggleDown;
}

CameraFrameInfo ReadCameraFrameInfo(IDirect3DDevice9* device) {
    CameraFrameInfo info{};

    const auto* cam = *reinterpret_cast<const RwCameraMinimal* const*>(kAddrSceneRwCamera);
    if (cam) {
        info.nearPlane = cam->nearPlane;
        info.farPlane  = cam->farPlane;
        info.fogEnd    = (cam->farPlane > 1.0f) ? cam->farPlane : 300.0f;
        if (cam->viewWindow.x > 1e-4f) info.proj11 = 1.0f / cam->viewWindow.x;
        if (cam->viewWindow.y > 1e-4f) info.proj22 = 1.0f / cam->viewWindow.y;
    }

    // Prefer live D3DTS_PROJECTION from RenderWare (handles aspect ratio, sniper zoom, cutscenes)
    D3DMATRIX proj{};
    if (device && SUCCEEDED(device->GetTransform(D3DTS_PROJECTION, &proj))) {
        if (std::fabs(proj._11) > 1e-4f && std::fabs(proj._22) > 1e-4f &&
            std::fabs(proj._33) > 1e-4f && std::fabs(proj._43) > 1e-6f) {
            info.proj11 = proj._11;
            info.proj22 = proj._22;
            info.proj33 = proj._33;
            info.proj43 = proj._43;
        } else if (info.farPlane > info.nearPlane + 0.01f && info.nearPlane > 0.0f) {
            info.proj33 = info.farPlane / (info.farPlane - info.nearPlane);
            info.proj43 = -(info.nearPlane * info.farPlane) / (info.farPlane - info.nearPlane);
        }
    }

    // Query live D3D9 fog distance if fog is enabled
    if (device) {
        DWORD fogEnable = 0;
        DWORD fogEndRaw = 0;
        if (SUCCEEDED(device->GetRenderState(D3DRS_FOGENABLE, &fogEnable)) && fogEnable != 0 &&
            SUCCEEDED(device->GetRenderState(D3DRS_FOGEND, &fogEndRaw))) {
            float fogEnd = 0.0f;
            std::memcpy(&fogEnd, &fogEndRaw, sizeof(fogEnd));
            if (fogEnd > 1.0f && fogEnd < 100000.0f) {
                info.fogEnd = fogEnd;
            }
        }
    }

    const uint8_t menuActive = *reinterpret_cast<const uint8_t*>(kAddrFrontEndMenuActive);
    info.pauseMenuActive = (menuActive != 0);
    return info;
}

void __cdecl HookedRenderScene() {
    EnsureDeviceInitialized();
    if (gState.hookedDevice && gState.pipeline.IsDepthReady()) {
        BindReadableDepthIfReady(gState.hookedDevice);
        if (gState.needInitialZClear) {
            gState.hookedDevice->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
            gState.needInitialZClear = false;
        }
    }

    gState.origRenderScene();
}

void __cdecl HookedRenderEffects() {
    PollHotkeys();

    if (gState.hookedDevice && gState.pipeline.IsInitialized()) {
        CameraFrameInfo camInfo = ReadCameraFrameInfo(gState.hookedDevice);
        gState.pipeline.Execute(camInfo, gState.config);
    }

    gState.origRenderEffects();
}

} // namespace

bool InstallGtaSaHooks(HMODULE moduleHandle) {
    if (gState.hooksInstalled) {
        return true;
    }

    std::string dir = GetModuleDirectory(moduleHandle);
    gState.iniPath = dir + "\\LightAO.ini";
    gState.logPath = dir + "\\LightAO.log";

    Logger::Instance().Open(gState.logPath);
    Logger::Instance().Info("LightAO starting in %s", dir.c_str());

    bool createdIni = false;
    gState.config = LoadOrCreateConfig(gState.iniPath, &createdIni);
    Logger::Instance().Info(
        "Config %s: Enabled=%d, Preset=%s, HalfRes=%d, Samples=%d, Fade=%.1fm..%.1fm",
        createdIni ? "created default LightAO.ini" : "loaded LightAO.ini",
        gState.config.enabled ? 1 : 0,
        PresetToString(gState.config.preset),
        gState.config.halfResolution ? 1 : 0,
        gState.config.sampleCount,
        gState.config.fadeStart,
        gState.config.fadeEnd);

    uintptr_t prevRenderScene = 0;
    uintptr_t prevRenderEffects = 0;

    if (!PatchRelativeCall(kAddrCallRenderScene,
                           reinterpret_cast<void*>(&HookedRenderScene),
                           prevRenderScene)) {
        Logger::Instance().Error("Failed to hook RenderScene at 0x%08X (non-1.0 US exe?)",
                                 static_cast<unsigned int>(kAddrCallRenderScene));
        return false;
    }

    if (!PatchRelativeCall(kAddrCallRenderEffects,
                           reinterpret_cast<void*>(&HookedRenderEffects),
                           prevRenderEffects)) {
        Logger::Instance().Error("Failed to hook RenderEffects (HUD Boundary) at 0x%08X",
                                 static_cast<unsigned int>(kAddrCallRenderEffects));
        RestoreRelativeCall(kAddrCallRenderScene, prevRenderScene);
        return false;
    }

    gState.origRenderScene   = reinterpret_cast<RenderSceneFn>(prevRenderScene);
    gState.origRenderEffects = reinterpret_cast<RenderEffectsFn>(prevRenderEffects);
    gState.hooksInstalled = true;

    Logger::Instance().Info("Installed GTA SA 1.0 US hooks (RenderScene=0x%08X, HudBoundary=0x%08X)",
                            static_cast<unsigned int>(prevRenderScene),
                            static_cast<unsigned int>(prevRenderEffects));
    return true;
}

void UninstallGtaSaHooks() {
    if (!gState.hooksInstalled) {
        return;
    }

    if (gState.vtableHooked && gState.hookedVtable) {
        if (gState.hookedDevice && gState.origSetDepthStencil && gState.origDepthSurface) {
            gState.origSetDepthStencil(gState.hookedDevice, gState.origDepthSurface);
        }
        void* dummy = nullptr;
        PatchVtableEntry(gState.hookedVtable, kVtableIdxReset,
                         reinterpret_cast<void*>(gState.origReset), dummy);
        PatchVtableEntry(gState.hookedVtable, kVtableIdxSetDepthStencil,
                         reinterpret_cast<void*>(gState.origSetDepthStencil), dummy);
        gState.vtableHooked = false;
    }

    RestoreRelativeCall(kAddrCallRenderEffects,
                        reinterpret_cast<uintptr_t>(gState.origRenderEffects));
    RestoreRelativeCall(kAddrCallRenderScene,
                        reinterpret_cast<uintptr_t>(gState.origRenderScene));

    ReleaseOrigDepthRef();
    gState.pipeline.Shutdown();
    gState.hooksInstalled = false;

    Logger::Instance().Info("LightAO unloaded cleanly");
    Logger::Instance().Close();
}

} // namespace lightao
