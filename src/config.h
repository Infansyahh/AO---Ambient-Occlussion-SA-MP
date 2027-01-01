#pragma once

#include <string>

namespace lightao {

enum class QualityPreset {
    Performance = 0,
    Balanced = 1,
    Quality = 2
};

enum class DebugView {
    Off = 0,
    AoOnly = 1,
    DepthView = 2
};

struct HotkeyBinding {
    int vkCode = 0; // 0 disables the hotkey
    bool requireShift = false;
    bool requireCtrl = false;
    bool requireAlt = false;
};

struct Config {
    bool enabled = true;
    QualityPreset preset = QualityPreset::Performance;

    // Resolved from QualityPreset unless overridden by explicit INI keys
    bool halfResolution = true;
    int sampleCount = 6;

    // Manual AO tuning knobs
    float intensity = 1.15f;
    float radius = 1.25f;      // World-space meters
    float bias = 0.045f;       // World-space meters to prevent self-occlusion
    float fadeStart = 60.0f;   // World-space meters
    float fadeEnd = 120.0f;    // World-space meters
    float blurSharpness = 8.0f;

    DebugView debugView = DebugView::Off;

    // Hotkeys (avoiding SA-MP F1-F10 defaults)
    HotkeyBinding toggleKey{0x7A, false, false, false};  // F11
    HotkeyBinding reloadKey{0x7A, true, false, false};   // Shift+F11
    HotkeyBinding debugKey{0x7A, false, true, false};    // Ctrl+F11
};

// Returns default LightAO configuration (Performance preset, half-res, 6 samples).
Config DefaultConfig();

// Parses INI text content into a validated Config.
Config ParseConfigText(const std::string& iniText);

// Serializes a human-readable, commented LightAO.ini template.
std::string GenerateDefaultIniText();

// Loads Config from disk; auto-generates default LightAO.ini if missing.
Config LoadOrCreateConfig(const std::string& iniPath, bool* createdDefault = nullptr);

// Cycles DebugView: Off -> AoOnly -> DepthView -> Off.
DebugView NextDebugView(DebugView current);

const char* PresetToString(QualityPreset preset);
const char* DebugViewToString(DebugView view);

} // namespace lightao
