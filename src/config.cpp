#include "config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace lightao {

namespace {

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string ToLower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

float ClampFloat(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

int ClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

bool ParseBool(const std::string& value, bool fallback) {
    std::string lower = ToLower(Trim(value));
    if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") {
        return true;
    }
    if (lower == "0" || lower == "false" || lower == "no" || lower == "off") {
        return false;
    }
    return fallback;
}

float ParseFloat(const std::string& value, float fallback) {
    char* endPtr = nullptr;
    float parsed = std::strtof(value.c_str(), &endPtr);
    if (endPtr == value.c_str()) {
        return fallback;
    }
    return parsed;
}

int ParseInt(const std::string& value, int fallback) {
    char* endPtr = nullptr;
    long parsed = std::strtol(value.c_str(), &endPtr, 0);
    if (endPtr == value.c_str()) {
        return fallback;
    }
    return static_cast<int>(parsed);
}

int ParseKeyToken(const std::string& token) {
    std::string lower = ToLower(Trim(token));
    if (lower.empty() || lower == "none" || lower == "off" || lower == "0") {
        return 0;
    }
    if (lower.size() >= 2 && lower[0] == 'f') {
        int fnNum = ParseInt(lower.substr(1), 0);
        if (fnNum >= 1 && fnNum <= 24) {
            return 0x70 + (fnNum - 1); // VK_F1 = 0x70
        }
    }
    if (lower == "insert" || lower == "ins") return 0x2D;
    if (lower == "home") return 0x24;
    if (lower == "end") return 0x23;
    if (lower == "pageup" || lower == "pgup") return 0x21;
    if (lower == "pagedown" || lower == "pgdn") return 0x22;
    if (lower == "pause") return 0x13;
    if (lower == "scrolllock") return 0x91;
    if (lower.size() == 1 && std::isalnum(static_cast<unsigned char>(lower[0]))) {
        return std::toupper(static_cast<unsigned char>(lower[0]));
    }
    return ParseInt(lower, 0);
}

HotkeyBinding ParseHotkey(const std::string& raw, const HotkeyBinding& fallback) {
    std::string trimmed = Trim(raw);
    if (trimmed.empty()) {
        return fallback;
    }
    std::string lower = ToLower(trimmed);
    if (lower == "none" || lower == "off" || lower == "0") {
        return HotkeyBinding{0, false, false, false};
    }

    HotkeyBinding binding{};
    std::stringstream ss(trimmed);
    std::string part;
    while (std::getline(ss, part, '+')) {
        std::string p = ToLower(Trim(part));
        if (p == "shift") {
            binding.requireShift = true;
        } else if (p == "ctrl" || p == "control") {
            binding.requireCtrl = true;
        } else if (p == "alt") {
            binding.requireAlt = true;
        } else {
            binding.vkCode = ParseKeyToken(p);
        }
    }
    return binding;
}

void ApplyPresetDefaults(Config& cfg) {
    switch (cfg.preset) {
        case QualityPreset::Performance:
            cfg.halfResolution = true;
            cfg.sampleCount = 6;
            break;
        case QualityPreset::Balanced:
            cfg.halfResolution = true;
            cfg.sampleCount = 10;
            break;
        case QualityPreset::Quality:
            cfg.halfResolution = false;
            cfg.sampleCount = 12;
            break;
    }
}

} // namespace

Config DefaultConfig() {
    Config cfg{};
    ApplyPresetDefaults(cfg);
    return cfg;
}

Config ParseConfigText(const std::string& iniText) {
    Config cfg = DefaultConfig();

    bool hasHalfResOverride = false;
    bool halfResOverride = cfg.halfResolution;
    bool hasSamplesOverride = false;
    int samplesOverride = cfg.sampleCount;

    std::istringstream stream(iniText);
    std::string line;
    while (std::getline(stream, line)) {
        // Strip inline comments starting with ';' or '#'
        size_t commentPos = line.find_first_of(";#");
        if (commentPos != std::string::npos) {
            line = line.substr(0, commentPos);
        }
        line = Trim(line);
        if (line.empty() || line[0] == '[') {
            continue;
        }

        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) {
            continue;
        }

        std::string key = ToLower(Trim(line.substr(0, eqPos)));
        std::string val = Trim(line.substr(eqPos + 1));

        if (key == "enabled") {
            cfg.enabled = ParseBool(val, cfg.enabled);
        } else if (key == "preset") {
            std::string p = ToLower(val);
            if (p == "performance" || p == "low" || p == "0") {
                cfg.preset = QualityPreset::Performance;
            } else if (p == "balanced" || p == "medium" || p == "1") {
                cfg.preset = QualityPreset::Balanced;
            } else if (p == "quality" || p == "high" || p == "2") {
                cfg.preset = QualityPreset::Quality;
            }
            ApplyPresetDefaults(cfg);
        } else if (key == "halfresolution") {
            hasHalfResOverride = true;
            halfResOverride = ParseBool(val, cfg.halfResolution);
        } else if (key == "samples" || key == "samplecount") {
            hasSamplesOverride = true;
            samplesOverride = ClampInt(ParseInt(val, cfg.sampleCount), 4, 16);
        } else if (key == "intensity") {
            cfg.intensity = ClampFloat(ParseFloat(val, cfg.intensity), 0.0f, 4.0f);
        } else if (key == "radius") {
            cfg.radius = ClampFloat(ParseFloat(val, cfg.radius), 0.1f, 10.0f);
        } else if (key == "bias") {
            cfg.bias = ClampFloat(ParseFloat(val, cfg.bias), 0.0f, 1.0f);
        } else if (key == "fadestart") {
            cfg.fadeStart = ClampFloat(ParseFloat(val, cfg.fadeStart), 1.0f, 1000.0f);
        } else if (key == "fadeend") {
            cfg.fadeEnd = ClampFloat(ParseFloat(val, cfg.fadeEnd), 2.0f, 2000.0f);
        } else if (key == "blursharpness") {
            cfg.blurSharpness = ClampFloat(ParseFloat(val, cfg.blurSharpness), 0.5f, 30.0f);
        } else if (key == "debugview") {
            std::string d = ToLower(val);
            if (d == "off" || d == "0") {
                cfg.debugView = DebugView::Off;
            } else if (d == "ao" || d == "aoonly" || d == "1") {
                cfg.debugView = DebugView::AoOnly;
            } else if (d == "depth" || d == "depthview" || d == "2") {
                cfg.debugView = DebugView::DepthView;
            }
        } else if (key == "togglekey") {
            cfg.toggleKey = ParseHotkey(val, cfg.toggleKey);
        } else if (key == "reloadkey") {
            cfg.reloadKey = ParseHotkey(val, cfg.reloadKey);
        } else if (key == "debugkey") {
            cfg.debugKey = ParseHotkey(val, cfg.debugKey);
        }
    }

    if (hasHalfResOverride) {
        cfg.halfResolution = halfResOverride;
    }
    if (hasSamplesOverride) {
        cfg.sampleCount = samplesOverride;
    }
    if (cfg.fadeEnd <= cfg.fadeStart + 0.5f) {
        cfg.fadeEnd = cfg.fadeStart + 1.0f;
    }
    return cfg;
}

std::string GenerateDefaultIniText() {
    return
        "; LightAO configuration for GTA San Andreas 1.0 US & SA-MP 0.3DL\n"
        "; Press Shift+F11 in-game to reload this file without restarting.\n"
        "\n"
        "[General]\n"
        "Enabled=1\n"
        "; Quality Preset: Performance (half-res, 6 samples), Balanced (half-res, 10 samples), Quality (full-res, 12 samples)\n"
        "Preset=Performance\n"
        "; Optional overrides (uncomment to override Preset defaults):\n"
        "; HalfResolution=1\n"
        "; Samples=6\n"
        "\n"
        "[AO]\n"
        "Intensity=1.15\n"
        "Radius=1.25\n"
        "Bias=0.045\n"
        "; Distance Fade in world meters (automatically clamped to scene fog and camera far clip)\n"
        "FadeStart=60.0\n"
        "FadeEnd=120.0\n"
        "BlurSharpness=8.0\n"
        "\n"
        "[Debug]\n"
        "; Off, AoOnly, DepthView\n"
        "DebugView=Off\n"
        "\n"
        "[Hotkeys]\n"
        "; Set to None or 0 to disable a hotkey. F1-F10 are avoided for SA-MP compatibility.\n"
        "ToggleKey=F11\n"
        "ReloadKey=Shift+F11\n"
        "DebugKey=Ctrl+F11\n";
}

Config LoadOrCreateConfig(const std::string& iniPath, bool* createdDefault) {
    if (createdDefault) {
        *createdDefault = false;
    }

    std::ifstream inFile(iniPath);
    if (!inFile.is_open()) {
        std::ofstream outFile(iniPath);
        if (outFile.is_open()) {
            outFile << GenerateDefaultIniText();
            outFile.close();
            if (createdDefault) {
                *createdDefault = true;
            }
        }
        return DefaultConfig();
    }

    std::ostringstream buffer;
    buffer << inFile.rdbuf();
    return ParseConfigText(buffer.str());
}

DebugView NextDebugView(DebugView current) {
    switch (current) {
        case DebugView::Off: return DebugView::AoOnly;
        case DebugView::AoOnly: return DebugView::DepthView;
        case DebugView::DepthView: return DebugView::Off;
    }
    return DebugView::Off;
}

const char* PresetToString(QualityPreset preset) {
    switch (preset) {
        case QualityPreset::Performance: return "Performance";
        case QualityPreset::Balanced: return "Balanced";
        case QualityPreset::Quality: return "Quality";
    }
    return "Performance";
}

const char* DebugViewToString(DebugView view) {
    switch (view) {
        case DebugView::Off: return "Off";
        case DebugView::AoOnly: return "AoOnly";
        case DebugView::DepthView: return "DepthView";
    }
    return "Off";
}

} // namespace lightao
