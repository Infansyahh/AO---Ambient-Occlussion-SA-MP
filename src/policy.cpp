#include "policy.h"

#include <algorithm>

namespace lightao {

BypassReason EvaluateSafeBypass(const FrameBypassInput& input) {
    if (!input.userEnabled) {
        return BypassReason::UserDisabled;
    }
    if (input.deviceLost) {
        return BypassReason::DeviceLost;
    }
    if (input.pauseMenuActive) {
        return BypassReason::PauseMenuActive;
    }
    if (input.msaaActive) {
        return BypassReason::MsaaActive;
    }
    if (!input.depthSurfaceReady) {
        return BypassReason::DepthSurfaceUnavailable;
    }
    if (input.nearPlane <= 0.0f || input.farPlane <= input.nearPlane + 0.01f) {
        return BypassReason::InvalidCamera;
    }
    return BypassReason::None;
}

DistanceFadeRange ComputeDistanceFade(float configFadeStart,
                                      float configFadeEnd,
                                      float sceneFogEnd,
                                      float cameraFarClip) {
    float safeStart = std::max(0.5f, configFadeStart);
    float safeEnd = std::max(safeStart + 0.5f, configFadeEnd);

    float sceneLimit = safeEnd;
    if (cameraFarClip > 1.0f) {
        sceneLimit = std::min(sceneLimit, cameraFarClip);
    }
    if (sceneFogEnd > 1.0f) {
        sceneLimit = std::min(sceneLimit, sceneFogEnd);
    }

    float effectiveEnd = std::max(1.0f, sceneLimit);
    float effectiveStart = safeStart;
    if (effectiveStart >= effectiveEnd) {
        effectiveStart = std::max(0.5f, effectiveEnd * 0.5f);
    }
    if (effectiveEnd <= effectiveStart + 0.1f) {
        effectiveEnd = effectiveStart + 0.1f;
    }

    return DistanceFadeRange{effectiveStart, effectiveEnd};
}

const char* BypassReasonToString(BypassReason reason) {
    switch (reason) {
        case BypassReason::None: return "None";
        case BypassReason::UserDisabled: return "UserDisabled";
        case BypassReason::MsaaActive: return "MsaaActive";
        case BypassReason::PauseMenuActive: return "PauseMenuActive";
        case BypassReason::DeviceLost: return "DeviceLost";
        case BypassReason::DepthSurfaceUnavailable: return "DepthSurfaceUnavailable";
        case BypassReason::InvalidCamera: return "InvalidCamera";
    }
    return "Unknown";
}

} // namespace lightao
