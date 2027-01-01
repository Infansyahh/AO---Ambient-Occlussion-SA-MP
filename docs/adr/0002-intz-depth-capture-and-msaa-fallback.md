# Use Hardware INTZ/DF24 Depth Capture and Safely Bypass AO When MSAA Is Active

We will replace GTA San Andreas's standard D3D9 depth-stencil surface with a shader-readable hardware depth surface using `INTZ` (with `DF24` fallback for older AMD GPUs), and automatically bypass Ambient Occlusion whenever in-game MSAA is enabled. This avoids re-rendering world geometry—keeping GPU cost low on integrated graphics like AMD Radeon R5—without crashing or overriding the player's display settings when multisampling is turned on.

## Considered Options

- **Depth pre-pass (re-rendering scene geometry)**: Supports MSAA, but adds significant CPU draw-call and GPU overhead in GTA San Andreas, undermining the lightweight performance goal.
- **Forcing MSAA off on device reset**: Keeps AO always active, but silently overrides the user's in-game graphics settings and risks unexpected interactions with `SAMPGraphicRestore.asi`.

## Consequences

- Players must keep in-game Anti-Aliasing disabled for AO to appear; when MSAA is detected, the mod logs a warning and remains safely inactive until MSAA is turned off.
