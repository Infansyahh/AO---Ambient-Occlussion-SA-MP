#include "gtasa_hooks.h"

#include <windows.h>

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    switch (ul_reason_for_call) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            lightao::InstallGtaSaHooks(hModule);
            break;
        case DLL_PROCESS_DETACH:
            lightao::UninstallGtaSaHooks();
            break;
        default:
            break;
    }
    return TRUE;
}
