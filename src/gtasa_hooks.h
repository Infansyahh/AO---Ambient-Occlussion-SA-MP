#pragma once

#include <windows.h>

namespace lightao {

// Installs GTA SA 1.0 US + SA-MP 0.3DL RenderWare/D3D9 hooks.
bool InstallGtaSaHooks(HMODULE moduleHandle);

// Restores hooks and releases resources on DLL unload.
void UninstallGtaSaHooks();

} // namespace lightao
