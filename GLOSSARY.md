# GTA SA Lightweight Ambient Occlusion

Domain vocabulary for a lightweight, cross-GPU Ambient Occlusion plugin targeting GTA San Andreas 1.0 US and SA-MP 0.3DL.

## Language

**Readable Depth Surface**:
The hardware depth buffer of the active 3D scene exposed so the **Occlusion Pass** can read scene depth without re-rendering world geometry.
_Avoid_: Z-buffer copy, depth pre-pass

**Occlusion Pass**:
The screen-space calculation that estimates per-pixel contact darkening from the **Readable Depth Surface** before smoothing.
_Avoid_: Shadow pass, shading pass

**Edge-Preserving Blur**:
The smoothing step that removes sampling noise from the **Occlusion Pass** without bleeding darkening across depth boundaries between foreground and background objects.
_Avoid_: Gaussian blur, bloom blur

**HUD Boundary**:
The point in each frame after 3D world rendering finishes and before 2D HUD, radar, pause menus, and SA-MP overlays are drawn, where the **Composite Pass** runs.
_Avoid_: End of frame, present hook

**Composite Pass**:
The blending step at the **HUD Boundary** that multiplies the smoothed occlusion onto the 3D scene color buffer.
_Avoid_: Overlay, post-FX stack

**Distance Fade**:
The gradual attenuation of occlusion strength toward far distances and active scene fog so sky and distant silhouettes remain unaffected.
_Avoid_: Fog mask, sky cutout

**Quality Preset**:
A named configuration tier (`Performance`, `Balanced`, `Quality`) that defines default resolution scale and sample count while permitting manual overrides.
_Avoid_: Profile, graphics level

**Safe Bypass**:
Automatic suspension of the **Occlusion Pass** and **Composite Pass** whenever valid depth capture or compositing is unavailable, such as active MSAA, the pause menu, or device reset.
_Avoid_: Crash guard, silent fail

**Debug View**:
A diagnostic display mode (`Off`, `AO Only`, or `Depth View`) that replaces the **Composite Pass** output to inspect depth capture and occlusion tuning in-game.
_Avoid_: Wireframe mode, shader preview
