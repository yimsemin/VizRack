#pragma once

#include <filesystem>
#include <string>

namespace vizrack {

struct Settings {
    bool followDefaultDevice{true};
    std::string fixedDeviceId;
    std::string selectedPluginId;
    std::string uiLanguage{"auto"};  // "auto" | "en" | "ko"
    int windowX{100};
    int windowY{100};
    int windowWidth{640};
    int windowHeight{480};
    bool alwaysOnTop{false};
    bool borderless{false};
    int opacityPercent{100};
    bool showOverlayText{true};
    int oscilloscopeFps{60};
    int oscilloscopeScalePercent{70};
    int oscilloscopeSmoothing{1};
    bool oscilloscopeHistoryMode{false};
    bool oscilloscopeGpu{true};
    bool starGuitarGpu{true};
    bool rhythmRippleGpu{true};
    bool cumulativeSpectrumGpu{true};
    bool artGpu{true};
    bool campfireGpu{true};
    int artScene{0};
    int artPalette{0};
    int campfireFlameResponse{20};
    int campfireStarSpeed{60};
    int campfireStarBrightness{60};
    int campfireStarResponse{40};
    int campfireParticleAmount{60};
    int campfireParticleIntensity{50};
    int campfireYawDegrees{};
    int campfireFlameSpeed{50};
    int campfireFlameMerge{50};
    int campfireFlameAmount{50};
    bool campfireHighQuality{};
    int starGuitarLowSensitivity{50};
    int starGuitarMidSensitivity{50};
    int starGuitarTrebleSensitivity{50};
    int starGuitarAirSensitivity{50};
    int rhythmRippleSensitivity{50};
    int rhythmRippleSyncDelayMs{0};
    int spectrum3dPalette{0};
    float spectrum3dYaw{30.0f};
    float spectrum3dPitch{22.5f};
    int spectrum3dPerspective{50};
    bool spectrum3dGpu{true};
    int spectrum3dDepth{50};
    int spectrum3dHeight{50};
    bool joyDivisionGpu{true};
    int joyDivisionPalette{0};
    int joyDivisionTilt{50};
    int joyDivisionDepth{50};
    int joyDivisionHeight{50};
};

struct SettingsLoadResult {
    Settings value;
    bool loaded{false};
    bool preserveFile{false};
    std::string warning;
};

SettingsLoadResult loadSettings(const std::filesystem::path& path);
bool saveSettings(const std::filesystem::path& path, const Settings& settings, std::string& error);

} // namespace vizrack
