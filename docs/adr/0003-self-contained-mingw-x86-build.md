# Build as Self-Contained 32-Bit MinGW C++ Without plugin-sdk

We will compile the `.asi` plugin using a lightweight 32-bit (`i686`) MinGW-w64 / LLVM-MinGW toolchain with self-contained C++ code referencing known GTA San Andreas 1.0 US addresses and standard Win32/Direct3D 9 headers instead of `plugin-sdk`. This avoids installing multi-gigabyte Visual Studio Build Tools and large third-party SDK dependencies while keeping build times fast and binary dependencies self-contained.

## Considered Options

- **Visual Studio Build Tools (MSVC x86) + `plugin-sdk`**: Standard ecosystem choice for large GTA mods, but requires a ~3–5 GB toolchain install and heavy SDK setup for a mod that only needs a handful of RenderWare/game hooks.
