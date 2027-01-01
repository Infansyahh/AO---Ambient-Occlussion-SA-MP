#pragma once

namespace lightao {

enum class BypassReason {
    None = 0,
    UserDisabled,
    MsaaActive,
    PauseMenuActive,
    DeviceLost,
    DepthSurfaceUnavailable,
    InvalidCamera
};

struct FrameBypassInput {
    bool userEnabled = true;
    bool msaaActive = false;
    bool pauseMenuActive = false;
    bool deviceLost = false;
    bool depthSurfaceReady = false;
    float nearPlane = 0.1f;
    float farPlane = 300.0f;
};

struct DistanceFadeRange {
    float startMeters = 60.0f;
    float endMeters = 120.0f;
};

// Evaluates Safe Bypass priority order for the current frame.
BypassReason EvaluateSafeBypass(const FrameBypassInput& input);

// Computes effective Distance Fade bounds clamped to active fog and camera far clip.
DistanceFadeRange ComputeDistanceFade(float configFadeStart,
                                      float configFadeEnd,
                                      float sceneFogEnd,
                                      float cameraFarClip);

const char* BypassReasonToString(BypassReason reason);

} // namespace lightao
