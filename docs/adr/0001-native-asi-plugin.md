# Use a Native .asi Plugin Instead of a d3d9.dll Wrapper or ReShade

We will build the Ambient Occlusion mod as a native 32-bit C++ `.asi` plugin rather than a `d3d9.dll` wrapper or a ReShade shader preset. The target GTA San Andreas 1.0 US + SA-MP 0.3DL installation already runs an ASI Loader alongside `SilentPatchSA.asi` and `SAMPGraphicRestore.asi`, so an `.asi` plugin avoids `d3d9.dll` wrapper conflicts and lets us hook RenderWare right before HUD, chat, and SA-MP overlays are drawn while keeping overhead minimal on integrated GPUs such as AMD Radeon R5.

## Considered Options

- **`d3d9.dll` wrapper**: Works without an ASI Loader, but conflicts with other D3D9 wrappers and is more prone to interference or rejection in SA-MP environments.
- **ReShade shader preset**: Requires no C++ build step, but adds higher runtime overhead on low-end GPUs and blocks depth buffer access by default in multiplayer (SA-MP).
