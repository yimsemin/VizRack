#include "builtin/art_visualizer_engine.h"
#include "builtin/campfire_engine.h"
#include "builtin/cumulative_spectrum_engine.h"
#include "builtin/draw_list.h"
#include "builtin/oscilloscope_engine.h"
#include "builtin/spectrum3d_engine.h"
#include "builtin/rhythm_ripple_engine.h"
#include "builtin/star_guitar_engine.h"
#include "core/audio_ring.h"
#include "core/channel_mapper.h"
#include "core/i18n.h"
#include "core/logger.h"
#include "core/plugin_paths.h"
#include "core/plugin_storage.h"
#include "core/plugin_state.h"
#include "core/portable_paths.h"
#include "core/reconnect_policy.h"
#include "core/settings.h"
#include "platform/reference_track.h"
#include "vst/plugin_catalog.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(expression)                                                                      \
    do {                                                                                       \
        if (!(expression)) {                                                                   \
            std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #expression "\n"; \
            ++failures;                                                                        \
        }                                                                                      \
    } while (false)

std::filesystem::path testDirectory() {
    wchar_t temporary[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temporary);
    const auto directory = std::filesystem::path(temporary) /
                           (L"VizRackTests-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    return directory;
}

void testPortablePaths() {
    const auto paths = vizrack::PortablePaths::fromExecutable(L"C:\\Portable\\VizRack\\VizRack.exe");
    CHECK(paths.root.filename() == L"VizRack");
    CHECK(paths.data == paths.root / L"data");
    CHECK(paths.plugins == paths.root / L"data" / L"plugins");
    CHECK(paths.settings == paths.root / L"data" / L"settings.json");
}

void testSettings(const std::filesystem::path& directory) {
    vizrack::Settings original;
    original.followDefaultDevice = false;
    original.fixedDeviceId = "device-{테스트}";
    original.selectedPluginId = "mvmeter2";
    original.uiLanguage = "ko";
    original.windowX = -120;
    original.windowY = 44;
    original.windowWidth = 777;
    original.windowHeight = 555;
    original.alwaysOnTop = true;
    original.borderless = true;
    original.opacityPercent = 75;
    original.oscilloscopeFps = 30;
    original.oscilloscopeScalePercent = 50;
    original.oscilloscopeSmoothing = 2;
    original.oscilloscopeHistoryMode = true;
    original.artScene = 5;
    original.artPalette = 4;
    original.campfireFlameResponse = 30;
    original.campfireStarSpeed = 70;
    original.campfireStarBrightness = 40;
    original.campfireStarResponse = 80;
    original.campfireParticleAmount = 90;
    original.campfireParticleIntensity = 60;
    original.campfireYawDegrees = 315;
    CHECK(original.campfireFlameSpeed == 50);
    CHECK(original.campfireFlameMerge == 50);
    original.campfireFlameSpeed = 20;
    original.campfireFlameMerge = 90;
    CHECK(original.campfireFlameAmount == 50 && !original.campfireHighQuality);
    original.campfireFlameAmount = 80;
    original.campfireHighQuality = true;
    original.spectrum3dPalette = 3;
    CHECK(original.oscilloscopeGpu);
    CHECK(original.starGuitarGpu);
    CHECK(original.rhythmRippleGpu);
    CHECK(original.cumulativeSpectrumGpu);
    CHECK(original.artGpu);
    CHECK(original.campfireGpu);
    CHECK(original.spectrum3dGpu);
    CHECK(original.joyDivisionGpu);
    original.oscilloscopeGpu = false;
    original.starGuitarGpu = false;
    original.rhythmRippleGpu = false;
    original.cumulativeSpectrumGpu = false;
    original.artGpu = false;
    original.campfireGpu = false;
    original.spectrum3dGpu = false;
    original.spectrum3dYaw = -135.5f;
    original.spectrum3dPitch = 62.0f;
    original.spectrum3dPerspective = 80;
    original.spectrum3dDepth = 90;
    original.spectrum3dHeight = 20;
    original.joyDivisionPalette = 5;
    original.joyDivisionTilt = 80;
    original.joyDivisionDepth = 40;
    original.joyDivisionHeight = 100;
    std::string error;
    const auto path = directory / L"settings.json";
    CHECK(vizrack::saveSettings(path, original, error));
    const auto loaded = vizrack::loadSettings(path);
    CHECK(loaded.loaded);
    CHECK(!loaded.preserveFile);
    CHECK(!vizrack::loadSettings(directory / L"missing-settings.json").preserveFile);
    CHECK(loaded.value.fixedDeviceId == original.fixedDeviceId);
    CHECK(loaded.value.selectedPluginId == original.selectedPluginId);
    CHECK(loaded.value.uiLanguage == "ko");
    CHECK(loaded.value.windowX == original.windowX);
    CHECK(loaded.value.windowWidth == original.windowWidth);
    CHECK(loaded.value.alwaysOnTop);
    CHECK(loaded.value.borderless);
    CHECK(loaded.value.opacityPercent == 75);
    CHECK(loaded.value.oscilloscopeFps == 30);
    CHECK(loaded.value.oscilloscopeScalePercent == 50);
    CHECK(loaded.value.oscilloscopeSmoothing == 2);
    CHECK(loaded.value.oscilloscopeHistoryMode);
    CHECK(loaded.value.artScene == 5);
    CHECK(loaded.value.artPalette == 4);
    CHECK(loaded.value.campfireFlameResponse == 30);
    CHECK(loaded.value.campfireStarSpeed == 70);
    CHECK(loaded.value.campfireStarBrightness == 40);
    CHECK(loaded.value.campfireStarResponse == 80);
    CHECK(loaded.value.campfireParticleAmount == 90);
    CHECK(loaded.value.campfireParticleIntensity == 60);
    CHECK(loaded.value.campfireYawDegrees == 315);
    CHECK(loaded.value.campfireFlameSpeed == 20);
    CHECK(loaded.value.campfireFlameMerge == 90);
    CHECK(loaded.value.campfireFlameAmount == 80);
    CHECK(loaded.value.campfireHighQuality);
    CHECK(loaded.value.spectrum3dPalette == 3);
    CHECK(!loaded.value.oscilloscopeGpu);
    CHECK(!loaded.value.starGuitarGpu);
    CHECK(!loaded.value.rhythmRippleGpu);
    CHECK(!loaded.value.cumulativeSpectrumGpu);
    CHECK(!loaded.value.artGpu);
    CHECK(!loaded.value.campfireGpu);
    CHECK(!loaded.value.spectrum3dGpu);
    CHECK(loaded.value.joyDivisionGpu);
    auto mixed = original;
    mixed.oscilloscopeFps = 120;
    mixed.starGuitarGpu = true;
    mixed.cumulativeSpectrumGpu = true;
    const auto mixedPath = directory / L"mixed-renderers.json";
    CHECK(vizrack::saveSettings(mixedPath, mixed, error));
    const auto restored = vizrack::loadSettings(mixedPath);
    CHECK(restored.loaded);
    CHECK(restored.value.oscilloscopeFps == 120);
    CHECK(!restored.value.oscilloscopeGpu && restored.value.starGuitarGpu);
    CHECK(!restored.value.rhythmRippleGpu && restored.value.cumulativeSpectrumGpu);
    CHECK(std::abs(loaded.value.spectrum3dYaw - (-135.5f)) < 0.01f);
    CHECK(std::abs(loaded.value.spectrum3dPitch - 62.0f) < 0.01f);
    CHECK(loaded.value.spectrum3dPerspective == 80);
    CHECK(loaded.value.spectrum3dDepth == 90);
    CHECK(loaded.value.spectrum3dHeight == 20);
    CHECK(loaded.value.joyDivisionPalette == 5);
    CHECK(loaded.value.joyDivisionTilt == 80);
    CHECK(loaded.value.joyDivisionDepth == 40);
    CHECK(loaded.value.joyDivisionHeight == 100);
    {
        std::ifstream input(path, std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(input)), {});
        CHECK(json.find("\"schemaVersion\": 1") != std::string::npos);
    }

    // The palette choices appended to the original six slots survive a save and reload.
    original.artPalette = 6;
    original.spectrum3dPalette = 7;
    original.joyDivisionPalette = 8;
    CHECK(vizrack::saveSettings(path, original, error));
    const auto extendedPalettes = vizrack::loadSettings(path);
    CHECK(extendedPalettes.loaded);
    CHECK(extendedPalettes.value.artPalette == 6);
    CHECK(extendedPalettes.value.spectrum3dPalette == 7);
    CHECK(extendedPalettes.value.joyDivisionPalette == 8);

    const auto damaged = directory / L"damaged.json";
    {
        std::ofstream output(damaged, std::ios::binary);
        output << "not-json";
    }
    const auto damagedResult = vizrack::loadSettings(damaged);
    CHECK(!damagedResult.loaded && damagedResult.preserveFile);

    const auto unsupported = directory / L"unsupported-settings.json";
    {
        std::ofstream output(unsupported, std::ios::binary);
        output << "{\"schemaVersion\":99}";
    }
    const auto unsupportedResult = vizrack::loadSettings(unsupported);
    CHECK(!unsupportedResult.loaded);
    CHECK(unsupportedResult.preserveFile);
    CHECK(!unsupportedResult.warning.empty());

    const auto badLanguage = directory / L"bad-language.json";
    {
        std::ofstream output(badLanguage, std::ios::binary);
        output << "{\"schemaVersion\":1,\"uiLanguage\":\"xx\"}";
    }
    const auto badLanguageResult = vizrack::loadSettings(badLanguage);
    CHECK(badLanguageResult.loaded);
    CHECK(badLanguageResult.value.uiLanguage == "auto");
}

void testPluginCatalogAndStorage(const std::filesystem::path& directory) {
    const auto& catalog = vizrack::pluginCatalog();
    CHECK(!catalog.empty());
    constexpr std::array<std::string_view, 8> builtInOrder{
        "builtin-oscilloscope", "builtin-art-visualizer", "builtin-campfire", "builtin-spectrum3d",
        "builtin-rhythmripple", "builtin-cumulative-spectrum", "builtin-joydivision", "builtin-starguitar",
    };
    CHECK(catalog.size() >= builtInOrder.size());
    if (catalog.size() >= builtInOrder.size()) {
        CHECK(std::ranges::equal(std::span(catalog).first(builtInOrder.size()), builtInOrder,
                                {}, &vizrack::PluginDefinition::id));
    }
    std::set<std::string> ids;
    for (const auto& item : catalog) {
        CHECK(!item.id.empty());
        CHECK(ids.insert(item.id).second);
        if (item.kind == vizrack::PluginKind::vst3) CHECK(!item.installUrl.empty());
    }
    const auto* builtIn = vizrack::findPluginDefinition("builtin-oscilloscope");
    CHECK(builtIn != nullptr);
    CHECK(catalog.front().id == "builtin-oscilloscope");
    if (builtIn) {
        CHECK(builtIn->kind == vizrack::PluginKind::builtIn);
        CHECK(builtIn->displayName == "Oscilloscope");
        CHECK(builtIn->installUrl.empty());
        CHECK(builtIn->searchLocations.empty());
    }
    const auto* art = vizrack::findPluginDefinition("builtin-art-visualizer");
    CHECK(art != nullptr);
    if (art) {
        CHECK(art->kind == vizrack::PluginKind::builtIn);
        CHECK(art->displayName == "Art Visualizer");
        CHECK(art->installUrl.empty());
        CHECK(art->searchLocations.empty());
    }
    const auto* campfire = vizrack::findPluginDefinition("builtin-campfire");
    CHECK(campfire != nullptr);
    if (campfire) {
        CHECK(campfire->kind == vizrack::PluginKind::builtIn);
        CHECK(campfire->displayName == "Campfire");
        CHECK(campfire->editionLabel == "Natural Flame / Audio Reactive");
        CHECK(campfire->installUrl.empty());
        CHECK(campfire->searchLocations.empty());
    }
    const auto* spectrum3d = vizrack::findPluginDefinition("builtin-spectrum3d");
    CHECK(spectrum3d != nullptr);
    if (spectrum3d) {
        CHECK(spectrum3d->kind == vizrack::PluginKind::builtIn);
        CHECK(spectrum3d->displayName == "Classic Cascade");
        CHECK(spectrum3d->installUrl.empty());
        CHECK(spectrum3d->searchLocations.empty());
    }
    const auto* joyDivision = vizrack::findPluginDefinition("builtin-joydivision");
    CHECK(joyDivision != nullptr);
    if (joyDivision) {
        CHECK(joyDivision->kind == vizrack::PluginKind::builtIn);
        CHECK(joyDivision->displayName == "Joy Division");
        CHECK(joyDivision->inspiration == "Joy Division");
        CHECK(joyDivision->installUrl.empty());
        CHECK(joyDivision->searchLocations.empty());
    }
    const auto* starGuitar = vizrack::findPluginDefinition("builtin-starguitar");
    CHECK(starGuitar != nullptr);
    if (starGuitar) {
        CHECK(starGuitar->kind == vizrack::PluginKind::builtIn);
        CHECK(starGuitar->displayName == "Star Guitar");
        CHECK(starGuitar->inspiration ==
              "The Chemical Brothers / Michel Gondry · \"Star Guitar\"");
        CHECK(starGuitar->installUrl.empty());
        CHECK(starGuitar->searchLocations.empty());
    }
    const auto* rhythmRipple = vizrack::findPluginDefinition("builtin-rhythmripple");
    CHECK(rhythmRipple != nullptr);
    if (rhythmRipple) {
        CHECK(rhythmRipple->kind == vizrack::PluginKind::builtIn);
        CHECK(rhythmRipple->displayName == "Rhythm Ripple");
        CHECK(rhythmRipple->inspiration.empty());
        CHECK(rhythmRipple->installUrl.empty());
        CHECK(rhythmRipple->searchLocations.empty());
    }
    for (const auto& item : catalog) {
        if (item.id != "builtin-joydivision" && item.id != "builtin-starguitar") {
            CHECK(item.inspiration.empty());
        }
    }

    const auto* definition = vizrack::findPluginDefinition("mvmeter2");
    CHECK(definition != nullptr);
    if (!definition) return;
    CHECK(definition->displayName == "mvMeter2");
    CHECK(definition->kind == vizrack::PluginKind::vst3);
    CHECK(definition->vendorName == "TBProAudio");
    CHECK(definition->installUrl == "https://www.tbproaudio.de/products/mvmeter2");
    CHECK(definition->binaryMarker.empty());
    CHECK(definition->editionLabel == "GPU / noGPU");
    const auto* anspec = vizrack::findPluginDefinition("anspec");
    CHECK(anspec != nullptr);
    if (anspec) {
        CHECK(anspec->displayName == "AnSpec");
        CHECK(anspec->vendorName == "Voxengo");
        CHECK(anspec->classNameContains == "anspec");
        CHECK(anspec->vendorContains == "voxengo");
        CHECK(anspec->binaryMarker == "com.voxengo.audio-plugins.VST3.AnSpec");
        CHECK(anspec->searchLocations.size() == 1);
        CHECK(anspec->searchLocations.front() ==
              std::filesystem::path(L"VST3") / L"AnSpec.vst3");
        CHECK(anspec->installUrl == "https://www.voxengo.com/product/anspec/");
    }
    CHECK(vizrack::findPluginDefinition("not-whitelisted") == nullptr);

    const auto storage = vizrack::pluginStoragePaths(directory / L"plugins", definition->id);
    CHECK(storage.directory.filename() == L"mvmeter2");
    CHECK(storage.location.filename() == L"location.txt");
    CHECK(storage.state.filename() == L"plugin-state.bin");
    const std::filesystem::path module = L"C:\\VST3\\mvMeter2.vst3";
    std::string error;
    CHECK(vizrack::savePluginLocation(storage.location, module, error));
    std::string warning;
    CHECK(vizrack::loadPluginLocation(storage.location, warning) == "C:\\VST3\\mvMeter2.vst3");
    CHECK(warning.empty());
    bool rejectedUnsafeId = false;
    try {
        static_cast<void>(vizrack::pluginStoragePaths(directory, ".."));
    } catch (const std::invalid_argument&) {
        rejectedUnsafeId = true;
    }
    CHECK(rejectedUnsafeId);
}

void testChannels() {
    const auto stereo = vizrack::selectFrontLeftRight(2, 0x3);
    CHECK(stereo.valid);
    CHECK(!stereo.multichannel);
    CHECK(stereo.leftIndex == 0 && stereo.rightIndex == 1);

    const auto surround = vizrack::selectFrontLeftRight(8, 0x63f);
    CHECK(surround.valid);
    CHECK(surround.multichannel);
    CHECK(surround.leftIndex == 0 && surround.rightIndex == 1);
    CHECK(vizrack::channelStatusText(8).find("Front Left") != std::string::npos);
    CHECK(!vizrack::selectFrontLeftRight(1, 0x4).valid);
    CHECK(!vizrack::selectFrontLeftRight(2, 0xc).valid);
    CHECK(!vizrack::selectFrontLeftRight(2, 0x5).valid);
}

void testPluginPaths(const std::filesystem::path& directory) {
    const auto plugins = directory / L"plugins";
    const auto singleFile = plugins / L"mvMeter2.vst3";
    const auto bundle = plugins / L"Nested" / L"Meter.vst3";
    const auto bundleBinary = bundle / L"Contents" / L"x86_64-win" / L"Meter.vst3";
    std::filesystem::create_directories(bundleBinary.parent_path());
    {
        std::ofstream output(singleFile, std::ios::binary);
        output << "module";
    }
    {
        std::ofstream output(bundleBinary, std::ios::binary);
        output << "bundle";
    }
    CHECK(vizrack::isVst3CandidatePath(singleFile));
    CHECK(vizrack::isVst3CandidatePath(bundle));
    CHECK(!vizrack::isVst3CandidatePath(plugins / L"wrong.dll"));
    CHECK(vizrack::resolveVst3Binary(singleFile) == singleFile);
    CHECK(vizrack::resolveVst3Binary(bundle) == bundleBinary);
    const auto candidates = vizrack::discoverVst3Candidates(plugins);
    CHECK(candidates.size() == 2);
    CHECK(vizrack::discoverVst3Candidates(directory / L"missing").empty());
}

void testRing() {
    vizrack::StereoFrameRing ring(4);
    const std::array<float, 10> input{1, 11, 2, 12, 3, 13, 4, 14, 5, 15};
    CHECK(ring.capacity() == 4);
    CHECK(ring.pushInterleaved(input.data(), 5) == 4);
    CHECK(ring.droppedFrames() == 1);
    std::array<float, 3> left{};
    std::array<float, 3> right{};
    CHECK(ring.popPlanar(left.data(), right.data(), 3) == 3);
    CHECK(left[0] == 1 && left[2] == 3);
    CHECK(right[0] == 11 && right[2] == 13);
    CHECK(ring.pushInterleaved(input.data() + 8, 1) == 1);
    CHECK(ring.available() == 2);
    ring.discardOlderThan(1);
    CHECK(ring.available() == 1);
}

void testLatestAudioBatch() {
    vizrack::StereoFrameRing ring(4);
    const std::array<float, 10> input{1, 11, 2, 12, 3, 13, 4, 14, 5, 15};
    std::array<float, 4> left{};
    std::array<float, 4> right{};
    const auto pop = [&](size_t maximum) {
        return ring.popLatestPlanar(left.data(), right.data(), maximum);
    };

    ring.beginStream(48000);
    CHECK(ring.pushInterleaved(input.data(), 2) == 2);
    auto batch = pop(4);
    CHECK(batch.count == 2 && batch.sampleRate == 48000 && batch.discontinuous);
    CHECK(pop(4).count == 0);
    CHECK(ring.pushInterleaved(input.data(), 2) == 2);
    batch = pop(4);
    CHECK(batch.count == 2 && !batch.discontinuous);

    CHECK(ring.pushInterleaved(input.data(), 2) == 2);
    ring.beginStream(96000);
    CHECK(ring.pushInterleaved(input.data() + 4, 2) == 2);
    batch = pop(4);
    CHECK(batch.count == 2 && batch.sampleRate == 96000 && batch.discontinuous);
    CHECK(left[0] == 3 && right[1] == 14);

    CHECK(ring.pushInterleaved(input.data(), 5) == 4);
    batch = pop(2);
    CHECK(batch.count == 2 && batch.discontinuous);
    CHECK(left[0] == 3 && right[1] == 14);
    CHECK(ring.pushInterleaved(input.data() + 8, 1) == 1);
    batch = pop(4);
    CHECK(batch.count == 1 && batch.discontinuous);
    CHECK(left[0] == 5 && right[0] == 15);

    ring.beginStream(96000);
    CHECK(ring.pushInterleaved(input.data(), 1) == 1);
    batch = pop(4);
    CHECK(batch.count == 1 && batch.sampleRate == 96000 && batch.discontinuous);
}

void checkDrawList(const vizrack::builtin::DrawList& drawList) {
    const auto points = drawList.points();
    for (const auto& point : points) {
        CHECK(std::isfinite(point.x));
        CHECK(std::isfinite(point.y));
    }
    for (const auto& command : drawList.commands()) {
        CHECK(std::isfinite(command.strokeWidth));
        CHECK(std::isfinite(command.x));
        CHECK(std::isfinite(command.y));
        CHECK(std::isfinite(command.width));
        CHECK(std::isfinite(command.height));
        CHECK(std::isfinite(command.x2));
        CHECK(std::isfinite(command.y2));
        CHECK(std::isfinite(command.startAngle));
        CHECK(std::isfinite(command.sweepAngle));
        if (command.primitive == vizrack::builtin::DrawPrimitive::bitmap) {
            CHECK(command.columns && command.rows);
            CHECK(command.pixelOffset + size_t{command.columns} * command.rows <= drawList.pixels().size());
        }
        if (command.primitive == vizrack::builtin::DrawPrimitive::polyline ||
            command.primitive == vizrack::builtin::DrawPrimitive::fillPolygon ||
            command.primitive == vizrack::builtin::DrawPrimitive::strokePolygon) {
            CHECK(command.points.offset <= points.size());
            if (command.points.offset <= points.size()) {
                CHECK(command.points.count <= points.size() - command.points.offset);
            }
            const uint32_t minimum =
                command.primitive == vizrack::builtin::DrawPrimitive::fillPolygon ? 3u : 2u;
            CHECK(command.points.count >= minimum);
        }
    }
}

void testSharedVisualizerPalettes() {
    using namespace vizrack::builtin;
    constexpr std::array<std::string_view, 6> originalArt{
        "HATSUNE MIKU", "AURORA", "SUNSET", "OCEAN", "MONO", "EMBER",
    };
    constexpr std::array<std::string_view, 6> originalSpectrum{
        "STEEL BLUE", "NEON", "EMBER", "AURORA", "ICEFIELD", "MONO",
    };
    for (int index = 0; index < static_cast<int>(originalArt.size()); ++index) {
        CHECK(ArtVisualizerEngine::palette(index).name == originalArt[index]);
        CHECK(Spectrum3dEngine::palette(index).name == originalSpectrum[index]);
    }
    std::set<const VisualizerPalette*> art;
    std::set<const VisualizerPalette*> spectrum;
    for (int index = 0; index < kVisualizerPaletteCount; ++index) {
        art.insert(&ArtVisualizerEngine::palette(index));
        spectrum.insert(&Spectrum3dEngine::palette(index));
    }
    CHECK(art.size() == kVisualizerPaletteCount);
    CHECK(spectrum == art);
    CHECK(spectrum.contains(&visualizerPalette(PaletteId::hatsuneMiku)));
    CHECK(visualizerPalette(PaletteId::hatsuneMiku).name == "HATSUNE MIKU");
}

void testArtVisualizerCore() {
    using vizrack::builtin::ArtVisualizerEngine;
    using vizrack::builtin::DrawList;

    ArtVisualizerEngine engine;
    engine.setOptions({-100, 100});
    CHECK(engine.options().scene == 0);
    CHECK(engine.options().palette == ArtVisualizerEngine::kPaletteCount - 1);
    engine.setSampleRate(96000);

    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    for (size_t index = 0; index < left.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.03125f;
        left[index] = std::sin(phase) * 0.35f;
        right[index] = std::cos(phase * 1.07f) * 0.28f;
    }
    left[3] = std::numeric_limits<float>::quiet_NaN();
    right[7] = std::numeric_limits<float>::infinity();
    engine.update(ArtVisualizerEngine::kMaxSamples + 128, 1.0f / 60.0f);

    DrawList drawList;
    for (int scene = 0; scene < ArtVisualizerEngine::kSceneCount; ++scene) {
        CHECK(!ArtVisualizerEngine::sceneName(scene).empty());
        for (int palette = 0; palette < ArtVisualizerEngine::kPaletteCount; ++palette) {
            CHECK(!ArtVisualizerEngine::palette(palette).name.empty());
            engine.setOptions({scene, palette});
            engine.buildFrame(1920.0f, 1080.0f, drawList);
            CHECK(!drawList.commands().empty());
            CHECK(drawList.commands().front().primitive ==
                  vizrack::builtin::DrawPrimitive::verticalGradient);
            CHECK(drawList.commands().size() <= 1200);
            CHECK(drawList.points().size() <= 5000);
            checkDrawList(drawList);
            const auto info = engine.frameInfo();
            CHECK(info.scene == scene);
            CHECK(info.palette == palette);
            CHECK(std::isfinite(info.lowLevel) && info.lowLevel >= 0.0f && info.lowLevel <= 1.0f);
            CHECK(std::isfinite(info.midLevel) && info.midLevel >= 0.0f && info.midLevel <= 1.0f);
            CHECK(std::isfinite(info.highLevel) && info.highLevel >= 0.0f && info.highLevel <= 1.0f);
            CHECK(std::isfinite(info.stereoLevel) && info.stereoLevel >= 0.0f &&
                  info.stereoLevel <= 1.0f);
        }
    }

    const size_t commandCapacity = drawList.commandCapacity();
    const size_t pointCapacity = drawList.pointCapacity();
    for (int scene = 0; scene < ArtVisualizerEngine::kSceneCount; ++scene) {
        engine.setOptions({scene, 0});
        engine.update(0, 1.0f / 15.0f);
        engine.buildFrame(1920.0f, 1080.0f, drawList);
        CHECK(drawList.commandCapacity() == commandCapacity);
        CHECK(drawList.pointCapacity() == pointCapacity);
    }
    engine.buildFrame(0.0f, 1080.0f, drawList);
    CHECK(drawList.commands().empty());
    CHECK(drawList.points().empty());
    engine.update(0, std::numeric_limits<float>::quiet_NaN());
    engine.buildFrame(std::numeric_limits<float>::quiet_NaN(), 1080.0f, drawList);
    CHECK(drawList.commands().empty());
}

void testCampfireCore() {
    using vizrack::CampfireOptions;
    using vizrack::builtin::CampfireEngine;
    using vizrack::builtin::DrawList;
    using vizrack::builtin::DrawPrimitive;

    CampfireEngine engine;
    CHECK(engine.options().flameSpeed == 50);
    CHECK(engine.options().flameMerge == 50);
    CHECK(engine.options().flameAmount == 50 && !engine.options().highQuality);
    engine.setOptions({-1, 101, -20, 140, -50, 120, 0, -10, 110, 120});
    const auto normalized = engine.options();
    CHECK(normalized.flameResponse == 0);
    CHECK(normalized.starSpeed == 100);
    CHECK(normalized.starBrightness == 0);
    CHECK(normalized.starResponse == 100);
    CHECK(normalized.particleAmount == 0);
    CHECK(normalized.particleIntensity == 100);
    CHECK(normalized.flameSpeed == 0);
    CHECK(normalized.flameMerge == 100);
    CHECK(normalized.flameAmount == 100);
    engine.setOptions(CampfireOptions{});
    engine.setSampleRate(96000);
    engine.setSampleRate(1);
    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    for (size_t index = 0; index < left.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.027f;
        left[index] = std::sin(phase) * 0.32f;
        right[index] = std::cos(phase * 0.91f) * 0.27f;
    }
    left[11] = std::numeric_limits<float>::quiet_NaN();
    right[17] = std::numeric_limits<float>::infinity();
    engine.update(CampfireEngine::kMaxSamples + 64, 1.0f / 60.0f);

    DrawList drawList;
    engine.buildFrame(1920.0f, 1080.0f, drawList);
    CHECK(!drawList.commands().empty());
    CHECK(drawList.commands().front().primitive == DrawPrimitive::verticalGradient);
    CHECK(drawList.commands().size() <= 600);
    CHECK(drawList.points().size() <= 800);
    bool hasRadialGlow = false;
    bool hasFilledFlame = false;
    bool hasGroundRectangle = false;
    for (const auto& command : drawList.commands()) {
        hasRadialGlow = hasRadialGlow ||
                        command.primitive == DrawPrimitive::radialGradientEllipse;
        hasFilledFlame = hasFilledFlame ||
                         command.primitive == DrawPrimitive::bitmap;
        hasGroundRectangle = hasGroundRectangle ||
                             command.primitive == DrawPrimitive::fillRectangle;
    }
    CHECK(hasRadialGlow);
    CHECK(hasFilledFlame);
    CHECK(!hasGroundRectangle);
    checkDrawList(drawList);
    const auto info = engine.frameInfo();
    CHECK(std::isfinite(info.lowLevel) && info.lowLevel >= 0.0f && info.lowLevel <= 1.0f);
    CHECK(std::isfinite(info.midLevel) && info.midLevel >= 0.0f && info.midLevel <= 1.0f);
    CHECK(std::isfinite(info.highLevel) && info.highLevel >= 0.0f && info.highLevel <= 1.0f);
    CHECK(std::isfinite(info.stereoLevel) && info.stereoLevel >= 0.0f &&
          info.stereoLevel <= 1.0f);
    CHECK(std::isfinite(info.beatLevel) && info.beatLevel >= 0.0f &&
          info.beatLevel <= 1.0f);
    CHECK(std::isfinite(info.particleActivity) && info.particleActivity >= 0.0f &&
          info.particleActivity <= 1.0f);
    CHECK(std::isfinite(info.meteorActivity) && info.meteorActivity >= 0.0f &&
          info.meteorActivity <= 1.0f);
    CHECK(info.intensity >= 1.0f);

    const size_t commandCapacity = drawList.commandCapacity();
    const size_t pointCapacity = drawList.pointCapacity();
    // Warm up the largest target before alternating sizes.
    engine.buildFrame(2560, 1440, drawList);
    const auto* pixelBuffer = drawList.pixels().data();
    for (int frame = 0; frame < 180; ++frame) {
        engine.update(0, frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        engine.buildFrame(frame % 3 == 0 ? 640.0f : 2560.0f,
                          frame % 3 == 0 ? 480.0f : 1440.0f, drawList);
        CHECK(pixelBuffer == drawList.pixels().data());
        for (const auto& command : drawList.commands()) {
            if (command.primitive != DrawPrimitive::bitmap) continue;
            CHECK(command.width == command.columns);
            CHECK(command.height == command.rows);
            CHECK(command.width >= (frame % 3 == 0 ? 480.0f : 1440.0f) * 0.56f);
        }
        CHECK(drawList.commandCapacity() == commandCapacity);
        CHECK(drawList.pointCapacity() == pointCapacity);
        CHECK(drawList.commands().size() <= 600);
        CHECK(drawList.points().size() <= 800);
        checkDrawList(drawList);
    }

    CampfireEngine at15Fps;
    CampfireEngine at60Fps;
    for (int frame = 0; frame < 15; ++frame) at15Fps.update(0, 1.0f / 15.0f);
    for (int frame = 0; frame < 60; ++frame) at60Fps.update(0, 1.0f / 60.0f);
    DrawList frame15;
    DrawList frame60;
    at15Fps.buildFrame(800.0f, 600.0f, frame15);
    at60Fps.buildFrame(800.0f, 600.0f, frame60);
    CHECK(frame15.commands().size() == frame60.commands().size());
    CHECK(frame15.points().size() == frame60.points().size());
    CHECK(frame15.commands().size() > 1);
    CHECK(frame60.commands().size() > 1);
    if (frame15.commands().size() > 1 && frame60.commands().size() > 1) {
        CHECK(std::abs(frame15.commands()[1].x - frame60.commands()[1].x) < 0.02f);
        CHECK(std::abs(frame15.commands()[1].y - frame60.commands()[1].y) < 0.02f);
    }
    if (!frame15.points().empty() && frame15.points().size() == frame60.points().size()) {
        float maximumDifference = 0.0f;
        for (size_t index = 0; index < frame15.points().size(); ++index) {
            maximumDifference =
                std::max(maximumDifference,
                         std::abs(frame15.points()[index].x - frame60.points()[index].x));
            maximumDifference =
                std::max(maximumDifference,
                         std::abs(frame15.points()[index].y - frame60.points()[index].y));
        }
        CHECK(maximumDifference < 0.02f);
    }

    CampfireEngine idleHeight;
    CampfireEngine reactiveHeight;
    auto reactiveLeft = reactiveHeight.inputLeft();
    auto reactiveRight = reactiveHeight.inputRight();
    for (size_t index = 0; index < reactiveLeft.size(); ++index) {
        const float lowWave = std::sin(static_cast<float>(index) * 0.011f) * 0.82f;
        reactiveLeft[index] = lowWave;
        reactiveRight[index] = lowWave;
    }
    idleHeight.update(0, 1.0f / 60.0f);
    reactiveHeight.update(reactiveLeft.size(), 1.0f / 60.0f);
    DrawList idleFrame;
    DrawList reactiveFrame;
    idleHeight.buildFrame(960.0f, 720.0f, idleFrame);
    reactiveHeight.buildFrame(960.0f, 720.0f, reactiveFrame);
    CHECK(reactiveHeight.frameInfo().beatLevel > idleHeight.frameInfo().beatLevel);
    CHECK(reactiveHeight.frameInfo().particleActivity >
          idleHeight.frameInfo().particleActivity);
    // A beat raises the flame without widening its base (ARCHITECTURE ▸ Campfire).
    const auto flameBounds = [](const DrawList& list) {
        for (const auto& command : list.commands()) {
            if (command.primitive == DrawPrimitive::bitmap) return command;
        }
        return vizrack::builtin::DrawCommand{};
    };
    const auto box = flameBounds(idleFrame);
    const auto firstLitRow = [&](const DrawList& list) {
        const auto pixels = list.pixels();
        const auto first = std::ranges::find_if(pixels, [](uint32_t p) { return (p >> 24) >= 128; });
        return box.columns ? (first - pixels.begin()) / box.columns : 0;
    };
    CHECK(firstLitRow(reactiveFrame) < firstLitRow(idleFrame));
    CHECK(flameBounds(reactiveFrame).width == box.width);

    // Rotate a frozen scene. Both the airborne flame and the solid fire pit
    // change at a quarter turn and return exactly after one revolution.
    auto view = idleHeight.options();
    view.yawDegrees = -90;
    idleHeight.setOptions(view);
    CHECK(idleHeight.options().yawDegrees == 270);
    DrawList rotated;
    idleHeight.buildFrame(960, 720, rotated);
    const size_t horizon = box.columns * (box.rows / 2);
    CHECK(!std::ranges::equal(idleFrame.pixels().first(horizon), rotated.pixels().first(horizon)));
    CHECK(!std::ranges::equal(idleFrame.pixels().subspan(horizon), rotated.pixels().subspan(horizon)));
    view.yawDegrees = 360;
    idleHeight.setOptions(view);
    idleHeight.buildFrame(960, 720, rotated);
    CHECK(idleHeight.options().yawDegrees == 0);
    CHECK(std::ranges::equal(idleFrame.pixels(), rotated.pixels()));
    for (const uint32_t pixel : idleFrame.pixels()) {
        const auto alpha = pixel >> 24;
        CHECK((pixel & 255u) <= alpha && ((pixel >> 8) & 255u) <= alpha &&
              ((pixel >> 16) & 255u) <= alpha);
    }

    // Changing speed preserves the current frame, then advances ignition
    // independently of the sky. Merging affects a live pair immediately.
    CampfireEngine adjusted;
    CampfireEngine reference;
    DrawList before, after;
    auto motion = adjusted.options();
    bool mergeChanged = false;
    for (int i = 0; i < 30; ++i) {
        adjusted.update(0, 1.0f / 30);
        reference.update(0, 1.0f / 30);
        adjusted.buildFrame(480, 320, before);
        motion.flameMerge = 0;
        adjusted.setOptions(motion);
        adjusted.buildFrame(480, 320, after);
        mergeChanged |= !std::ranges::equal(before.pixels(), after.pixels());
        adjusted.setOptions({});
    }
    CHECK(mergeChanged);
    motion.flameMerge = 50;
    motion.flameSpeed = 100;
    adjusted.setOptions(motion);
    adjusted.buildFrame(480, 320, after);
    CHECK(std::ranges::equal(before.pixels(), after.pixels()));
    adjusted.update(0, 0.1f);
    reference.update(0, 0.1f);
    adjusted.buildFrame(480, 320, after);
    reference.buildFrame(480, 320, before);
    CHECK(!std::ranges::equal(before.pixels(), after.pixels()));
    CHECK(before.commands()[1].x == after.commands()[1].x);

    // Compare the same instant with more ignition sites, then switch quality
    // without changing the output dimensions or advancing the simulation.
    const auto litArea = [](const DrawList& list) {
        return std::ranges::count_if(list.pixels(), [](uint32_t p) {
            return (p >> 24) >= 128 && ((p >> 16) & 255u) >= 200;
        });
    };
    auto density = reference.options();
    density.flameAmount = 100;
    reference.setOptions(density);
    reference.buildFrame(480, 320, after);
    CHECK(litArea(after) > litArea(before));
    density.highQuality = true;
    reference.setOptions(density);
    reference.buildFrame(480, 320, before);
    CHECK(before.pixels().size() == after.pixels().size());
    CHECK(!std::ranges::equal(before.pixels(), after.pixels()));
    CHECK(litArea(before) > 0);
    density.highQuality = false;
    reference.setOptions(density);
    reference.buildFrame(480, 320, before);
    CHECK(std::ranges::equal(before.pixels(), after.pixels()));

    // Flames behind a log must show through its partly covered edge pixels.
    // Compare the opacity with high quality, which resolves the lit scene.
    CampfireEngine edges;
    int gaps = 0;
    for (int instant = 0; instant < 12; ++instant) {
        for (int frame = 0; frame < 13; ++frame) edges.update(0, 1.0f / 30);
        auto look = edges.options();
        look.yawDegrees = instant * 30;
        look.highQuality = false;
        edges.setOptions(look);
        edges.buildFrame(480, 320, before);
        look.highQuality = true;
        edges.setOptions(look);
        edges.buildFrame(480, 320, after);
        for (size_t i = 0; i < before.pixels().size(); ++i) {
            if ((after.pixels()[i] >> 24) >= 250 && (before.pixels()[i] >> 24) < 200) ++gaps;
        }
    }
    CHECK(gaps == 0);

    // Fresh ignition sequences should vary, but the same seed must replay.
    adjusted.reset(123u);
    adjusted.buildFrame(480, 320, before);
    adjusted.reset(456u);
    adjusted.buildFrame(480, 320, after);
    CHECK(!std::ranges::equal(before.pixels(), after.pixels()));
    adjusted.reset(123u);
    adjusted.buildFrame(480, 320, after);
    CHECK(std::ranges::equal(before.pixels(), after.pixels()));

    // At minimum amount, inspect the central fuel bed through a full turn
    // and the transition to the smaller, silent fire.
    auto lowFire = adjusted.options();
    lowFire.flameAmount = 0;
    for (int frame = 0; frame < 180; ++frame) {
        lowFire.yawDegrees = frame * 2;
        lowFire.highQuality = frame >= 90;
        adjusted.setOptions(lowFire);
        adjusted.update(0, 0.1f);
        adjusted.buildFrame(480, 320, after);
        const auto pit = flameBounds(after);
        const int cx = static_cast<int>(pit.columns / 2);
        const int cy = static_cast<int>(pit.rows) - 38;
        int lit = 0;
        for (int y = cy - 9; y <= cy + 1; ++y) {
            for (int x = cx - 11; x < cx + 11; ++x) {
                const auto pixel = after.pixels()[pit.pixelOffset + y * pit.columns + x];
                if ((pixel >> 24) > 110 && ((pixel >> 16) & 255u) > 135) ++lit;
            }
        }
        CHECK(lit >= 15);
    }

    // Count distinct tongues crossing the same height above the logs.
    CampfireEngine risingFire;
    DrawList fireFrame;
    bool multiple = false, joined = false, splitAfterJoin = false;
    for (int frame = 0; frame < 540; ++frame) {
        risingFire.update(0, 1.0f / 30.0f);
        risingFire.buildFrame(960, 720, fireFrame);
        for (const auto& command : fireFrame.commands()) {
            if (command.primitive != DrawPrimitive::bitmap || command.pixelOffset != 0) continue;
            const auto row = fireFrame.pixels().subspan(
                (command.rows / 2) * command.columns, command.columns);
            int peaks = 0;
            int run = 0;
            for (const uint32_t pixel : row) {
                run = (pixel >> 24) >= 128 ? run + 1 : 0;
                if (run == 4) ++peaks;
            }
            if (peaks >= 3) multiple = true;
            if (multiple && peaks == 1) joined = true;
            if (joined && peaks >= 2) splitAfterJoin = true;
        }
    }
    CHECK(multiple);
    CHECK(joined);
    CHECK(splitAfterJoin);


    CampfireEngine movingSky;
    DrawList skyStart;
    DrawList skyLater;
    movingSky.buildFrame(960.0f, 720.0f, skyStart);
    for (int frame = 0; frame < 60; ++frame) movingSky.update(0, 1.0f / 60.0f);
    movingSky.buildFrame(960.0f, 720.0f, skyLater);
    // The night sky keeps animating without audio: an early structural command
    // (drawn before the audio-driven flame/embers) has moved a second later.
    CHECK(skyStart.commands().size() > 2);
    CHECK(skyLater.commands().size() > 2);
    bool skyMoved = false;
    size_t earlyCount = skyStart.commands().size() < skyLater.commands().size()
                            ? skyStart.commands().size()
                            : skyLater.commands().size();
    if (earlyCount > 6) earlyCount = 6;
    for (size_t index = 1; index < earlyCount; ++index) {
        if (std::abs(skyStart.commands()[index].x - skyLater.commands()[index].x) > 0.1f ||
            std::abs(skyStart.commands()[index].y - skyLater.commands()[index].y) > 0.1f) {
            skyMoved = true;
            break;
        }
    }
    CHECK(skyMoved);

    CampfireEngine quietFire;
    for (int frame = 0; frame < 9 * 60; ++frame) {
        quietFire.update(0, 1.0f / 60.0f);
    }
    CHECK(quietFire.frameInfo().quietSeconds < 10.0f);
    CHECK(quietFire.frameInfo().fireScale > 0.95f);
    for (int frame = 0; frame < 3 * 60; ++frame) {
        quietFire.update(0, 1.0f / 60.0f);
    }
    CHECK(quietFire.frameInfo().quietSeconds >= 10.0f);
    CHECK(quietFire.frameInfo().fireScale < 0.5f);

    CampfireEngine meteorSky;
    bool sawMeteor = false;
    float firstMeteorSeconds = 0.0f;
    for (int frame = 0; frame < 90 * 60; ++frame) {
        meteorSky.update(0, 1.0f / 60.0f);
        if (!sawMeteor && meteorSky.frameInfo().meteorActivity > 0.0f) {
            sawMeteor = true;
            firstMeteorSeconds = static_cast<float>(frame + 1) / 60.0f;
            break;
        }
    }
    CHECK(sawMeteor);
    CHECK(firstMeteorSeconds >= 30.0f);  // roughly once a minute; wide sanity band
    CHECK(firstMeteorSeconds <= 85.0f);
    DrawList meteorFrame;
    meteorSky.buildFrame(960.0f, 720.0f, meteorFrame);
    CHECK(meteorFrame.commands().size() <= 600);
    CHECK(meteorFrame.points().size() <= 800);
    checkDrawList(meteorFrame);

    engine.reset();
    engine.buildFrame(640.0f, 480.0f, drawList);
    CHECK(!drawList.commands().empty());
    engine.buildFrame(0.0f, 480.0f, drawList);
    CHECK(drawList.commands().empty());
    engine.update(0, std::numeric_limits<float>::quiet_NaN());
    engine.buildFrame(std::numeric_limits<float>::infinity(), 480.0f, drawList);
    CHECK(drawList.commands().empty());
}

void testStarGuitarCore() {
    using vizrack::StarGuitarOptions;
    using vizrack::builtin::DrawList;
    using vizrack::builtin::DrawPrimitive;
    using vizrack::builtin::StarGuitarEngine;

    StarGuitarEngine engine;
    engine.setOptions(StarGuitarOptions{});

    // Per-band sensitivity values must clamp to 0-100 rather than being
    // stored out of range.
    StarGuitarOptions outOfRange{};
    outOfRange.lowSensitivity = -20;
    outOfRange.midSensitivity = 250;
    outOfRange.trebleSensitivity = 50;
    outOfRange.airSensitivity = 101;
    engine.setOptions(outOfRange);
    const auto clamped = engine.options();
    CHECK(clamped.lowSensitivity == 0);
    CHECK(clamped.midSensitivity == 100);
    CHECK(clamped.trebleSensitivity == 50);
    CHECK(clamped.airSensitivity == 100);
    engine.setOptions(StarGuitarOptions{});

    engine.setSampleRate(96000);
    engine.setSampleRate(1);  // out of range, ignored

    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    for (size_t index = 0; index < left.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.019f;
        left[index] = std::sin(phase) * 0.4f;
        right[index] = std::cos(phase * 0.87f) * 0.35f;
    }
    left[9] = std::numeric_limits<float>::quiet_NaN();
    right[23] = std::numeric_limits<float>::infinity();
    engine.update(StarGuitarEngine::kMaxSamples + 32, 1.0f / 60.0f);

    DrawList drawList;
    engine.buildFrame(1920.0f, 1080.0f, drawList);
    CHECK(!drawList.commands().empty());
    CHECK(drawList.commands().front().primitive == DrawPrimitive::verticalGradient);
    CHECK(drawList.commands().size() > 3);
    CHECK(drawList.commands().size() <= 4000);
    CHECK(drawList.points().size() <= 2000);
    checkDrawList(drawList);

    engine.reset();
    engine.buildFrame(1280.0f, 720.0f, drawList);
    StarGuitarEngine fresh;
    DrawList afterConstruction;
    fresh.buildFrame(1280.0f, 720.0f, afterConstruction);
    CHECK(drawList.commands().size() == afterConstruction.commands().size());
    CHECK(drawList.points().size() == afterConstruction.points().size());

    // No steady-state per-frame heap growth across many frames and several
    // window sizes, mirroring the other builtin engines' regression coverage.
    DrawList stress;
    engine.buildFrame(2560.0f, 1440.0f, stress);
    const size_t commandCapacity = stress.commandCapacity();
    const size_t pointCapacity = stress.pointCapacity();
    for (int frame = 0; frame < 240; ++frame) {
        // Alternate silence with loud input so onset-triggered spawns keep
        // hitting every layer's fixed capacity (round-robin reuse) rather
        // than only exercising the quiet/ambient fallback path.
        if (frame % 4 == 0) {
            engine.update(left.size(), frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        } else {
            engine.update(0, frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        }
        engine.buildFrame(frame % 3 == 0 ? 640.0f : 2560.0f,
                          frame % 3 == 0 ? 480.0f : 1440.0f, stress);
        CHECK(stress.commandCapacity() == commandCapacity);
        CHECK(stress.pointCapacity() == pointCapacity);
        checkDrawList(stress);
    }

    // Degenerate sizes must not draw anything.
    engine.buildFrame(0.0f, 480.0f, stress);
    CHECK(stress.commands().empty());
    engine.update(0, std::numeric_limits<float>::quiet_NaN());
    engine.buildFrame(std::numeric_limits<float>::infinity(), 480.0f, stress);
    CHECK(stress.commands().empty());
}

void testStarGuitarBandResponse() {
    using vizrack::builtin::DrawList;
    using vizrack::builtin::DrawPrimitive;
    using vizrack::builtin::StarGuitarEngine;

    const auto skyObjects = [](float frequency, uint32_t rate, size_t chunk, bool inverted) {
        StarGuitarEngine engine;
        engine.setSampleRate(rate);
        const size_t total = rate / 2;
        for (size_t start = 0; start < total; start += chunk) {
            const size_t count = std::min(chunk, total - start);
            for (size_t index = 0; index < count; ++index) {
                const double t = static_cast<double>(start + index) / rate;
                const auto sample = static_cast<float>(0.2 * std::sin(2 * std::numbers::pi * frequency * t));
                engine.inputLeft()[index] = sample;
                engine.inputRight()[index] = inverted ? -sample : sample;
            }
            engine.update(count, static_cast<float>(count) / static_cast<float>(rate));
        }
        DrawList drawList;
        engine.buildFrame(1920.0f, 1080.0f, drawList);
        std::array<size_t, 2> arms{};
        for (const auto& command : drawList.commands()) {
            if (command.y >= 400.0f || command.primary.rgb != 0xdce8ff) continue;
            if (command.primitive == DrawPrimitive::fillRectangle) ++arms[0];
            if (command.primitive == DrawPrimitive::line) ++arms[1];
        }
        return arms;
    };

    CHECK((skyObjects(5000, 48000, 800, false) == std::array<size_t, 2>{0, 0}));
    CHECK((skyObjects(12000, 48000, 800, false) == std::array<size_t, 2>{2, 0}));
    CHECK((skyObjects(18000, 48000, 800, false) == std::array<size_t, 2>{0, 2}));
    CHECK(skyObjects(18000, 48000, 137, true) == skyObjects(18000, 48000, 800, false));
    CHECK(skyObjects(18000, 96000, 1650, false) == skyObjects(18000, 48000, 800, false));
}

void testRhythmRippleCore() {
    using vizrack::RhythmRippleOptions;
    using vizrack::builtin::DrawList;
    using vizrack::builtin::DrawPrimitive;
    using vizrack::builtin::RhythmRippleEngine;

    RhythmRippleEngine engine;
    engine.setOptions(RhythmRippleOptions{});

    // The sensitivity clamps to 0-100 and the sync delay to 0-300ms rather
    // than being stored out of range.
    RhythmRippleOptions outOfRange{};
    outOfRange.sensitivity = -30;
    outOfRange.syncDelayMs = -5;
    engine.setOptions(outOfRange);
    CHECK(engine.options().sensitivity == 0);
    CHECK(engine.options().syncDelayMs == 0);
    outOfRange.sensitivity = 250;
    outOfRange.syncDelayMs = 900;
    engine.setOptions(outOfRange);
    CHECK(engine.options().sensitivity == 100);
    CHECK(engine.options().syncDelayMs == RhythmRippleEngine::kMaxSyncDelayMs);
    engine.setOptions(RhythmRippleOptions{});

    engine.setSampleRate(96000);
    engine.setSampleRate(1);  // out of range, ignored

    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    left[9] = std::numeric_limits<float>::quiet_NaN();
    right[23] = std::numeric_limits<float>::infinity();

    DrawList drawList;
    // Feed a repeating "beat" pattern: a loud burst of samples followed by
    // several quiet frames, simulating a steady kick roughly every ~8 frames
    // at 60fps (~0.13s), exercising the band onset detector and refractory time.
    for (int frame = 0; frame < 400; ++frame) {
        const bool beat = (frame % 8) == 0;
        if (beat) {
            for (size_t index = 0; index < left.size(); ++index) {
                const float phase = static_cast<float>(index) * 0.35f;
                left[index] = std::sin(phase) * 0.9f;
                right[index] = std::cos(phase * 0.91f) * 0.85f;
            }
            engine.update(left.size(), 1.0f / 60.0f);
        } else {
            engine.update(0, 1.0f / 60.0f);
        }
        engine.buildFrame(1920.0f, 1080.0f, drawList);
        checkDrawList(drawList);
    }
    // The background wash must always be present once sizes are valid.
    CHECK(!drawList.commands().empty());
    CHECK(drawList.commands().front().primitive == DrawPrimitive::verticalGradient);

    // A silent stretch must not spawn ripples nor crash.
    for (int frame = 0; frame < 120; ++frame) {
        engine.update(0, 1.0f / 60.0f);
        engine.buildFrame(1280.0f, 720.0f, drawList);
        checkDrawList(drawList);
    }

    // A click drops a ripple at the cursor: it is drawn at once, ignores the
    // sync delay, and invalid sizes or points are ignored.
    RhythmRippleEngine clicked;
    DrawList clickedList;
    clicked.buildFrame(1280.0f, 720.0f, clickedList);
    const size_t emptyCommands = clickedList.commands().size();
    RhythmRippleOptions slow{};
    slow.syncDelayMs = 300;
    clicked.setOptions(slow);
    clicked.dropRippleAt(0.0f, 0.0f, 0.0f, 720.0f); // zero width
    clicked.dropRippleAt(std::numeric_limits<float>::quiet_NaN(), 10.0f, 1280.0f, 720.0f);
    CHECK(clicked.spawnedRippleCount() == 0);
    clicked.dropRippleAt(640.0f, 360.0f, 1280.0f, 720.0f);
    CHECK(clicked.spawnedRippleCount() == 1);
    CHECK(clicked.lastSpawnStartAge() == 0.0f);
    clicked.buildFrame(1280.0f, 720.0f, clickedList);
    CHECK(clickedList.commands().size() > emptyCommands);
    checkDrawList(clickedList);

    // Reset returns the engine to its construction-time state.
    engine.reset();
    RhythmRippleEngine fresh;
    DrawList afterReset;
    DrawList afterConstruction;
    engine.buildFrame(1280.0f, 720.0f, afterReset);
    fresh.buildFrame(1280.0f, 720.0f, afterConstruction);
    CHECK(afterReset.commands().size() == afterConstruction.commands().size());

    // No steady-state per-frame heap growth across many frames and several
    // window sizes, mirroring the other builtin engines' regression coverage.
    DrawList stress;
    engine.buildFrame(2560.0f, 1440.0f, stress);
    const size_t commandCapacity = stress.commandCapacity();
    const size_t pointCapacity = stress.pointCapacity();
    for (int frame = 0; frame < 240; ++frame) {
        if (frame % 5 == 0) {
            engine.update(left.size(), frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        } else {
            engine.update(0, frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        }
        engine.buildFrame(frame % 3 == 0 ? 640.0f : 2560.0f,
                          frame % 3 == 0 ? 480.0f : 1440.0f, stress);
        CHECK(stress.commandCapacity() == commandCapacity);
        CHECK(stress.pointCapacity() == pointCapacity);
        checkDrawList(stress);
    }

    // Degenerate sizes must not draw anything.
    engine.buildFrame(0.0f, 480.0f, stress);
    CHECK(stress.commands().empty());
    engine.update(0, std::numeric_limits<float>::quiet_NaN());
    engine.buildFrame(std::numeric_limits<float>::infinity(), 480.0f, stress);
    CHECK(stress.commands().empty());
}

// Known sample positions let us match each detected ripple to one hit.
struct DetectorTiming {
    int hits{};
    int detected{};
    int extra{};
    double meanLatencyMs{};
    double worstLatencyMs{};
};

enum class Drum { kick, snare, hat };

DetectorTiming measureDetector(Drum drum, bool withBed, bool swellOnly) {
    using vizrack::RhythmRippleOptions;
    using vizrack::builtin::RhythmRippleEngine;
    constexpr double kRate = 48000.0;
    constexpr size_t kChunk = 128; // one analysis block at 48 kHz
    constexpr size_t kTotal = 48000 * 6;
    constexpr double kPi = 3.14159265358979323846;

    std::vector<float> signal(kTotal, 0.0f);
    std::vector<size_t> onsets;
    uint32_t noise = 12345;
    auto nextNoise = [&noise]() {
        noise = noise * 1664525u + 1013904223u;
        return static_cast<float>(noise >> 8) / 8388608.0f - 1.0f;
    };
    if (withBed) {
        for (size_t i = 0; i < kTotal; ++i) {
            const double t = static_cast<double>(i) / kRate;
            signal[i] += static_cast<float>(0.07 * std::sin(2 * kPi * 220 * t) +
                                            0.05 * std::sin(2 * kPi * 330 * t) +
                                            0.04 * std::sin(2 * kPi * 523 * t));
        }
    }
    if (swellOnly) {
        for (size_t i = 0; i < kTotal; ++i) {
            const double t = static_cast<double>(i) / kRate;
            const double ramp = std::min(1.0, t / 2.0);
            signal[i] += static_cast<float>(0.4 * ramp * std::sin(2 * kPi * 55 * t));
        }
    } else {
        // Vary the phase of each hit relative to the analysis block.
        for (int hit = 0; hit < 8; ++hit) {
            const size_t start = 24000 + static_cast<size_t>(hit) * 26400 + static_cast<size_t>(hit) * 137;
            onsets.push_back(start);
            float previousNoise = 0.0f;
            for (size_t n = 0; n < 12000 && start + n < kTotal; ++n) {
                const double t = static_cast<double>(n) / kRate;
                float value = 0.0f;
                if (drum == Drum::kick) {
                    const double freq = 45.0 + 75.0 * std::exp(-t / 0.025);
                    value = static_cast<float>(0.8 * std::exp(-t / 0.080) * std::sin(2 * kPi * freq * t));
                } else if (drum == Drum::snare) {
                    value = static_cast<float>(0.45 * nextNoise() * std::exp(-t / 0.040) +
                                               0.30 * std::exp(-t / 0.060) * std::sin(2 * kPi * 190 * t));
                } else {
                    const float current = nextNoise();
                    value = static_cast<float>(0.35 * (current - previousNoise) * std::exp(-t / 0.015));
                    previousNoise = current;
                }
                signal[start + n] += value;
            }
        }
    }

    RhythmRippleEngine engine;
    RhythmRippleOptions options{};
    engine.setOptions(options);
    engine.setSampleRate(48000);
    auto left = engine.inputLeft();
    auto right = engine.inputRight();

    std::vector<double> spawnTimes; // effective ripple start, in seconds
    uint32_t seenSpawns = 0;
    for (size_t offset = 0; offset + kChunk <= kTotal; offset += kChunk) {
        for (size_t i = 0; i < kChunk; ++i) {
            left[i] = signal[offset + i];
            right[i] = signal[offset + i];
        }
        engine.update(kChunk, static_cast<float>(kChunk / kRate));
        const uint32_t spawns = engine.spawnedRippleCount();
        if (spawns != seenSpawns) {
            CHECK(spawns == seenSpawns + 1);
            const double frameEnd = static_cast<double>(offset + kChunk - 1) / kRate;
            spawnTimes.push_back(frameEnd - static_cast<double>(engine.lastSpawnStartAge()));
            seenSpawns = spawns;
        }
    }

    DetectorTiming result;
    result.hits = static_cast<int>(onsets.size());
    std::vector<bool> used(spawnTimes.size(), false);
    double latencySum = 0.0;
    for (const size_t onset : onsets) {
        const double hitTime = static_cast<double>(onset) / kRate;
        for (size_t index = 0; index < spawnTimes.size(); ++index) {
            if (used[index]) continue;
            const double latency = spawnTimes[index] - hitTime;
            if (latency >= 0.0 && latency <= 0.012) {
                used[index] = true;
                ++result.detected;
                latencySum += latency;
                result.worstLatencyMs = std::max(result.worstLatencyMs, latency * 1000.0);
                break;
            }
        }
    }
    result.extra = static_cast<int>(spawnTimes.size()) - result.detected;
    result.meanLatencyMs = result.detected > 0 ? latencySum * 1000.0 / result.detected : 0.0;
    return result;
}

void testRhythmRippleDetectorTiming() {
    struct Scenario {
        Drum drum;
        bool bed;
        bool swell;
    };
    const Scenario scenarios[] = {
        {Drum::kick, false, false}, // kick, quiet
        {Drum::kick, true, false},  // kick over a loud bed
        {Drum::snare, false, false},
        {Drum::snare, true, false},
        {Drum::hat, false, false},
        {Drum::kick, false, true},  // slow bass swell, no hits at all
    };
    for (const auto& scenario : scenarios) {
        const auto result = measureDetector(scenario.drum, scenario.bed, scenario.swell);
        if (scenario.swell) {
            CHECK(result.extra <= 1);
        } else {
            CHECK(result.detected == result.hits);
            CHECK(result.meanLatencyMs <= 8.0);
            CHECK(result.worstLatencyMs <= 12.0);
            CHECK(result.extra <= 2);
        }
    }
}

void testRhythmRippleSyncDelay() {
    using vizrack::builtin::DrawList;
    using vizrack::builtin::RhythmRippleEngine;

    RhythmRippleEngine engine;
    engine.setOptions({50, 50});
    DrawList drawList;
    const auto drawsRipple = [&] {
        engine.buildFrame(1280.0f, 720.0f, drawList);
        return drawList.commands().size() > 1;
    };
    const auto feedHit = [&] {
        std::fill_n(engine.inputLeft().begin(), 800, 0.0f);
        std::fill_n(engine.inputRight().begin(), 800, 0.0f);
        for (int block = 0; block < 6; ++block) engine.update(800);
        for (size_t i = 640; i < 800; ++i) {
            const float value = 0.8f * std::sin(static_cast<float>(i - 640) * 0.35f);
            engine.inputLeft()[i] = value;
            engine.inputRight()[i] = -value;
        }
        engine.update(800);
    };

    feedHit();
    CHECK(engine.spawnedRippleCount() == 1);
    const float due = -engine.lastSpawnStartAge();
    CHECK(due > 0.04f && due <= 0.05f);
    CHECK(!drawsRipple());
    engine.update(0, due - 0.002f);
    CHECK(!drawsRipple());
    engine.update(0, 0.004f);
    CHECK(drawsRipple());

    engine.reset();
    feedHit();
    CHECK(engine.spawnedRippleCount() == 1);
    engine.resetAudioInput();
    engine.update(0, 0.06f);
    CHECK(!drawsRipple());
}

void testRhythmRippleCloseHits() {
    using vizrack::builtin::RhythmRippleEngine;
    const auto rippleCount = [](uint32_t rate, size_t chunk) {
        RhythmRippleEngine engine;
        engine.setSampleRate(rate);
        const size_t total = rate / 3;
        for (size_t start = 0; start < total; start += chunk) {
            const size_t count = std::min(chunk, total - start);
            for (size_t index = 0; index < count; ++index) {
                const double time = static_cast<double>(start + index) / rate;
                const double kick = time - 0.100;
                const double hat = time - 0.160;
                float sample = 0.0f;
                if (kick >= 0.0 && kick < 0.035) {
                    sample = static_cast<float>(0.45 * std::sin(2 * std::numbers::pi * 95 * kick) *
                                                std::exp(-kick / 0.012));
                }
                if (hat >= 0.0 && hat < 0.010) {
                    sample = static_cast<float>(0.35 * std::sin(2 * std::numbers::pi * 5500 * hat) *
                                                std::exp(-hat / 0.003));
                }
                engine.inputLeft()[index] = engine.inputRight()[index] = sample;
            }
            engine.update(count, static_cast<float>(count) / static_cast<float>(rate));
        }
        return engine.spawnedRippleCount();
    };
    CHECK(rippleCount(48000, 4000) == 2);
    CHECK(rippleCount(48000, 137) == 2);
    CHECK(rippleCount(96000, 1071) == 2);
}

void testCumulativeSpectrum() {
    using vizrack::builtin::CumulativeSpectrumEngine;
    constexpr uint32_t rate = 48000;
    constexpr size_t hop = 4096;
    constexpr size_t count = 3 * hop;
    CumulativeSpectrumEngine engine;
    std::array<float, count> left{}, right{}, silence{};
    for (size_t i = 0; i < count; ++i) {
        left[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 8000.0 *
                                                  static_cast<double>(i) / rate));
        right[i] = -left[i];
    }

    engine.ingest(silence, silence, rate);
    CHECK(!engine.hasData());
    // The FFT hop boundaries must be independent of capture batch sizes.
    engine.ingest(std::span(left).first(1777), std::span(right).first(1777), rate);
    engine.ingest(std::span(left).subspan(1777), std::span(right).subspan(1777), rate);
    const double analyzed = static_cast<double>(count) / rate;
    CHECK(std::abs(engine.seconds() - analyzed) < 1e-10);
    const auto measured = engine.meanBandPowers();
    // Band 25 covers 6.45–8.13 kHz. Opposite channel polarities still add power.
    CHECK(std::abs(measured[25] - 0.125) < 1e-5);
    CHECK(measured[24] < 1e-7);
    CHECK(measured[26] < 1e-7);

    engine.ingest(silence, silence, rate);
    CHECK(engine.seconds() == analyzed);
    CHECK(engine.meanBandPowers() == measured);
    engine.setPaused(true);
    engine.ingest(left, right, rate);
    CHECK(engine.seconds() == analyzed);
    CHECK(engine.meanBandPowers() == measured);
    engine.setPaused(false);
    engine.ingest(left, right, rate);
    CHECK(std::abs(engine.seconds() - 2.0 * analyzed) < 1e-10);
    CHECK(std::abs(engine.meanBandPowers()[25] - measured[25]) < 1e-8);

    engine.setPaused(true);
    engine.reset();
    CHECK(!engine.paused());
    CHECK(!engine.hasData());
    CHECK(engine.meanBandPowers()[25] == 0.0);
    engine.ingest(std::span(left).first(hop), std::span(right).first(hop), rate);
    engine.ingest(std::span(left).first(hop), std::span(right).first(hop), rate, true);
    CHECK(!engine.hasData());
    engine.ingest(std::span(left).first(hop), std::span(right).first(hop), rate);
    CHECK(engine.hasData());

    // Independent tones use different bins and channel gains. Each band
    // receives half of the power of its channel, regardless of channel order.
    for (size_t i = 0; i < count; ++i) {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) / rate;
        left[i] = static_cast<float>(0.5 * std::sin(375.0 * phase));
        right[i] = static_cast<float>(0.25 * std::sin(1500.0 * phase));
    }
    engine.reset();
    engine.ingest(left, right, rate);
    const auto stereo = engine.meanBandPowers();
    CHECK(std::abs(stereo[12] - 0.0625) < 1e-6);
    CHECK(std::abs(stereo[18] - 0.015625) < 1e-6);
    engine.reset();
    engine.ingest(right, left, rate);
    const auto swapped = engine.meanBandPowers();
    for (size_t band = 0; band < stereo.size(); ++band) {
        CHECK(std::abs(swapped[band] - stereo[band]) < 1e-7);
    }
}

void testCumulativeSpectrumLive() {
    using vizrack::builtin::CumulativeSpectrumEngine;
    constexpr uint32_t rate = 48000;
    constexpr size_t window = 8192;
    constexpr size_t oldBand = 15;
    constexpr size_t newBand = 25;
    CumulativeSpectrumEngine engine;
    vizrack::builtin::DrawList output;
    std::array<float, window> oldTone{}, newTone{}, silence{};
    for (size_t i = 0; i < window; ++i) {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) / rate;
        oldTone[i] = static_cast<float>(0.5 * std::sin(750.0 * phase));
        newTone[i] = static_cast<float>(0.5 * std::sin(8000.0 * phase));
    }
    for (int i = 0; i < 9; ++i) engine.ingest(oldTone, oldTone, rate, true);
    engine.ingest(newTone, newTone, rate, true);
    const auto mean = engine.meanBandPowers();
    CHECK(std::abs(mean[oldBand] - 0.1125) < 1e-5);
    CHECK(std::abs(mean[newBand] - 0.0125) < 1e-5);

    const auto live = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(live.liveDb[newBand] && *live.liveDb[newBand] > -0.1);
    CHECK(live.audioDb[newBand] && std::abs(*live.audioDb[newBand] + 10.0) < 1e-2);
    CHECK(live.liveDb[oldBand] && *live.liveDb[oldBand] < -40.0);
    engine.setShowLive(false);
    const auto hidden = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(std::none_of(hidden.liveDb.begin(), hidden.liveDb.end(), [](const auto& level) {
        return level.has_value();
    }));
    CHECK(hidden.audioDb == live.audioDb);
    CHECK(hidden.referenceDb == live.referenceDb);
    engine.setShowLive(true);
    engine.setReference({});
    const auto relative = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(relative.liveDb[newBand] == 0.0);
    CHECK(relative.audioDb[oldBand] == 0.0);
    const double seconds = engine.seconds();
    engine.ingest(silence, silence, rate);
    CHECK(!engine.hasLiveData());
    engine.ingest(newTone, newTone, rate);
    CHECK(engine.hasLiveData());
    engine.setPaused(true);
    CHECK(!engine.hasLiveData());
    CHECK(engine.seconds() > seconds);
    engine.reset();
    CHECK(!engine.hasLiveData() && !engine.hasData());
}

void testFrequencyResponseImport() {
    using vizrack::builtin::FrequencyResponseColumn;
    using vizrack::builtin::frequencyResponseAt;
    using vizrack::builtin::parseFrequencyResponse;
    constexpr std::string_view rew =
        "\xEF\xBB\xBF* Measurement data measured by REW\r\n"
        "* Freq(Hz)\tSPL(dB)\tPhase(degrees)\r\n"
        "20.000\t?\t0\r\n"
        "100.000\t80.0\t-15.2\r\n"
        "10000.000\t68.0\t0\r\n";
    const auto measurement = parseFrequencyResponse(rew, FrequencyResponseColumn::measurement);
    CHECK(measurement.size() == 2);
    const auto interpolated = frequencyResponseAt(measurement, 1000.0);
    CHECK(interpolated && std::abs(*interpolated - 74.0) < 1e-10);
    CHECK(!frequencyResponseAt(measurement, 20.0));
    CHECK(!frequencyResponseAt(measurement, 20000.0));

    constexpr std::string_view autoEq =
        "frequency,raw,error,smoothed,equalization,target\n"
        "20,82,6,81,-6,76\n"
        "20000,73,-3,72,3,76\n";
    const auto deviation = parseFrequencyResponse(autoEq, FrequencyResponseColumn::deviation);
    CHECK(frequencyResponseAt(deviation, 20.0) == 6.0);
    CHECK(frequencyResponseAt(deviation, 20000.0) == -3.0);
    const auto target = parseFrequencyResponse(autoEq, FrequencyResponseColumn::target);
    CHECK(frequencyResponseAt(target, 20000.0) == 76.0);
    const auto raw = parseFrequencyResponse(autoEq, FrequencyResponseColumn::measurement);
    CHECK(frequencyResponseAt(raw, 20000.0) == 73.0);
    const auto localCsv = parseFrequencyResponse(
        "frequency;deviation_db\n20000;-3,5\n20;+2,25\n", FrequencyResponseColumn::deviation);
    CHECK(frequencyResponseAt(localCsv, 20.0) == 2.25);
    CHECK(frequencyResponseAt(localCsv, 20000.0) == -3.5);
    CHECK(parseFrequencyResponse("frequency,raw,error\n20,82,6\n20000,73\n",
                                 FrequencyResponseColumn::deviation).empty());
    CHECK(parseFrequencyResponse("frequency,raw\n20,80\n20000,70", FrequencyResponseColumn::deviation).empty());
    CHECK(parseFrequencyResponse("GraphicEQ: 20 2; 1000 -3", FrequencyResponseColumn::deviation).empty());
    CHECK(parseFrequencyResponse("20,4\n20,8", FrequencyResponseColumn::deviation).empty());
    CHECK(parseFrequencyResponse("20,4\n100,NaN", FrequencyResponseColumn::deviation).empty());
}

void testCumulativeSpectrumFrequencyResponse() {
    using vizrack::builtin::CumulativeSpectrumEngine;
    using vizrack::builtin::FrequencyResponsePoint;
    constexpr uint32_t rate = 48000;
    constexpr size_t lowerBand = 15;
    constexpr size_t upperBand = 25;
    CumulativeSpectrumEngine engine;
    vizrack::builtin::DrawList output;
    std::array<float, 8192> tone{};
    for (size_t i = 0; i < tone.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) / rate;
        tone[i] = static_cast<float>(0.25 * (std::sin(750.0 * phase) + std::sin(8000.0 * phase)));
    }
    engine.ingest(tone, tone, rate);
    const auto before = engine.buildFrame(620.0f, 420.0f, output);
    const std::array deviation{
        FrequencyResponsePoint{30.0, 6.0}, FrequencyResponsePoint{1000.0, 6.0},
        FrequencyResponsePoint{6000.0, -4.0}, FrequencyResponsePoint{10000.0, -4.0},
    };
    CHECK(engine.setFrequencyResponse(deviation));
    const auto after = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(after.audioDb == before.audioDb);
    CHECK(after.referenceDb == before.referenceDb);
    CHECK(!after.predictedDb.front() && !after.predictedDb.back());
    CHECK(after.predictedDb[lowerBand] && after.predictedDb[upperBand]);
    CHECK(after.audioDb[lowerBand] && after.audioDb[upperBand]);
    if (after.predictedDb[lowerBand] && after.predictedDb[upperBand] &&
        after.audioDb[lowerBand] && after.audioDb[upperBand]) {
        CHECK(std::abs(*after.predictedDb[lowerBand] - *after.predictedDb[upperBand] - 10.0) < 1e-4);
        CHECK(*after.predictedDb[lowerBand] > *after.audioDb[lowerBand]);
        CHECK(*after.predictedDb[upperBand] < *after.audioDb[upperBand]);
    }
    CHECK(std::any_of(output.commands().begin(), output.commands().end(), [](const auto& command) {
        return command.primitive == vizrack::builtin::DrawPrimitive::line &&
               command.primary.rgb == CumulativeSpectrumEngine::kPredictionColor.rgb;
    }));

    const std::array measurement{
        FrequencyResponsePoint{30.0, 86.0}, FrequencyResponsePoint{1000.0, 86.0},
        FrequencyResponsePoint{6000.0, 76.0}, FrequencyResponsePoint{10000.0, 76.0},
    };
    const std::array target{FrequencyResponsePoint{20.0, 80.0}, FrequencyResponsePoint{20000.0, 80.0}};
    CHECK(engine.setFrequencyResponse(measurement, target));
    const auto paired = engine.buildFrame(620.0f, 420.0f, output);
    for (size_t band = 0; band < CumulativeSpectrumEngine::kBandCount; ++band) {
        const auto expected = after.predictedDb[band];
        const auto actual = paired.predictedDb[band];
        CHECK(actual.has_value() == expected.has_value());
        if (actual && expected) CHECK(std::abs(*actual - *expected) < 1e-10);
    }
    const std::array disjointTarget{FrequencyResponsePoint{11000.0, 80.0},
                                     FrequencyResponsePoint{20000.0, 80.0}};
    CHECK(!engine.setFrequencyResponse(measurement, disjointTarget));
    CHECK(engine.buildFrame(620.0f, 420.0f, output).predictedDb == paired.predictedDb);

    engine.setReference({});
    const auto noReference = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(noReference.predictedDb[lowerBand] == 0.0);
    CHECK(noReference.audioDb[lowerBand] && *noReference.audioDb[lowerBand] < 0.0);
    CHECK(engine.setFrequencyResponse(target, target));
    const auto flat = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(flat.predictedDb == flat.audioDb);
    engine.reset();
    CHECK(engine.hasFrequencyResponse());
    CHECK(!engine.buildFrame(620.0f, 420.0f, output).predictedDb[lowerBand]);
    engine.clearFrequencyResponse();
    CHECK(!engine.hasFrequencyResponse());

    engine.ingest(tone, tone, rate);
    engine.setPaused(true);
    engine.setShowLive(false);
    engine.setRegionGuide(vizrack::builtin::SpectrumRegionGuide::none);
    CHECK(engine.setFrequencyResponse(deviation));
    const auto analyzedSeconds = engine.seconds();
    const auto analyzedPowers = engine.meanBandPowers();
    engine.restoreDisplayDefaults();
    CHECK(engine.showLive());
    CHECK(engine.regionGuide() == vizrack::builtin::SpectrumRegionGuide::harley);
    CHECK(!engine.hasFrequencyResponse());
    CHECK(engine.paused());
    CHECK(engine.seconds() == analyzedSeconds);
    CHECK(engine.meanBandPowers() == analyzedPowers);
    CHECK(engine.buildFrame(620.0f, 420.0f, output).referenceDb == before.referenceDb);
}

void testCumulativeSpectrumReferences() {
    using vizrack::builtin::CumulativeSpectrumEngine;
    CumulativeSpectrumEngine engine;
    const auto research = CumulativeSpectrumEngine::popularMusicReference();
    CHECK(research[0] == 0.0);
    CHECK(research[2] > 0.0);
    CHECK(research[27] > 0.0);
    CHECK(research[28] == 0.0);
    CHECK(research[6] > research[25]);
    const auto referenceBeforeCapture = engine.displayPowers().reference;
    CHECK(std::abs(std::accumulate(referenceBeforeCapture.begin(), referenceBeforeCapture.end(), 0.0) -
                   1.0) < 1e-12);
    vizrack::builtin::DrawList output;
    const auto emptyPlot = engine.buildFrame(620.0f, 420.0f, output);
    const auto lastReferenceSegment = output.commands().back();
    const auto noise = CumulativeSpectrumEngine::musicNoiseReference();
    CHECK(noise.front() > noise.back() * 10.0);

    std::array<float, 8192> tone{};
    for (size_t i = 0; i < tone.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) / 48000.0;
        tone[i] = static_cast<float>(0.25 * std::sin(140.625 * phase) +
                                    0.001 * std::sin(1500.0 * phase));
    }
    engine.ingest(tone, tone, 48000);
    const auto comparison = engine.displayPowers();
    double audioTotal = 0.0;
    for (size_t band = 0; band < research.size(); ++band) {
        if (research[band] > 0.0) audioTotal += comparison.audio[band];
    }
    const double referenceTotal = std::accumulate(comparison.reference.begin(), comparison.reference.end(), 0.0);
    CHECK(audioTotal > 0.99);
    CHECK(std::abs(audioTotal - referenceTotal) < 1e-12);
    CHECK(std::abs(comparison.reference[6] / comparison.reference[25] -
                   research[6] / research[25]) < 1e-10);
    CHECK(comparison.reference == referenceBeforeCapture);
    const auto plot = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(plot.referenceDb == emptyPlot.referenceDb);
    CHECK(output.commands().back().y == lastReferenceSegment.y);
    CHECK(output.commands().back().y2 == lastReferenceSegment.y2);
    const float x = plot.left + (plot.right - plot.left) * 8.5f /
                                static_cast<float>(CumulativeSpectrumEngine::kBandCount);
    const auto hovered = plot.bandAt(x, plot.top + 10.0f);
    CHECK(hovered == 8);
    CHECK(!plot.bandAt(plot.right, plot.top + 10.0f));
    CHECK(CumulativeSpectrumEngine::bandEdgeHz(8) < 140.625);
    CHECK(CumulativeSpectrumEngine::bandEdgeHz(9) > 140.625);
    CHECK(plot.audioDb[8].has_value() && *plot.audioDb[8] > -0.1);
    CHECK(plot.referenceDb[8].has_value() && *plot.referenceDb[8] < -8.0);
    // The weak 1.5 kHz tone has a readable level below the chart floor.
    CHECK(plot.audioDb[18].has_value() && *plot.audioDb[18] < -47.0 && *plot.audioDb[18] > -49.0);
    const float bandWidth = (plot.right - plot.left) /
                            static_cast<float>(CumulativeSpectrumEngine::kBandCount);
    const auto bar = std::find_if(output.commands().begin(), output.commands().end(),
                                  [&](const auto& command) {
        return command.primitive == vizrack::builtin::DrawPrimitive::verticalGradient &&
               command.x >= plot.left + 18.0f * bandWidth &&
               command.x < plot.left + 19.0f * bandWidth;
    });
    CHECK(bar == output.commands().end());

    engine.reset();
    for (size_t i = 0; i < tone.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) / 48000.0;
        tone[i] = static_cast<float>(0.1 * std::sin(23.4375 * phase) +
                                    0.2 * std::sin(750.0 * phase) + 0.1 * std::sin(17000.0 * phase));
    }
    engine.ingest(tone, tone, 48000);
    const auto full = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(full.audioDb.front() && *full.audioDb.front() > -30.0);
    CHECK(full.audioDb.back() && *full.audioDb.back() > -30.0);
    CHECK(full.liveDb.front() && full.liveDb.back());
    CHECK(!full.referenceDb.front() && !full.referenceDb.back());

    engine.reset();
    engine.ingest(tone, tone, 8000);
    const auto narrowPlot = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(narrowPlot.referenceDb == emptyPlot.referenceDb);
    CHECK(!narrowPlot.audioDb[25]);
    const double seconds = engine.seconds();
    const auto measured = engine.meanBandPowers();
    engine.setReference(noise);
    CHECK(engine.displayPowers().reference.front() > 0.0);
    engine.setReference({});
    CHECK(engine.displayPowers().audio == measured);
    CHECK(engine.seconds() == seconds);
}

void testReferenceTrack(const std::filesystem::path& directory) {
    using vizrack::ReferenceTrackStatus;
    using vizrack::analyzeReferenceTrack;
    using vizrack::builtin::CumulativeSpectrumEngine;
    const auto path = directory / L"기준 트랙.wav";
    constexpr uint32_t sampleRate = 48000;
    const std::vector<float> silence(sampleRate, 0.0f);
    std::vector<float> left(sampleRate), right(sampleRate);
    for (size_t i = 0; i < sampleRate; ++i) {
        const double time = static_cast<double>(i) / sampleRate;
        left[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 900.0 * time));
        right[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 3600.0 * time));
    }
    const auto writeWave = [&](const std::vector<float>& a, const std::vector<float>& b) {
        const uint16_t channels = b.empty() ? 1 : 2;
        const uint16_t blockAlign = channels * 2;
        const uint32_t dataSize = static_cast<uint32_t>(a.size()) * blockAlign;
        std::ofstream file(path, std::ios::binary);
        const auto writeNumber = [&file](auto value) {
            file.write(reinterpret_cast<const char*>(&value), sizeof(value));
        };
        file.write("RIFF", 4);
        writeNumber(uint32_t{36} + dataSize);
        file.write("WAVEfmt ", 8);
        writeNumber(uint32_t{16});
        writeNumber(uint16_t{1}); // PCM
        writeNumber(channels);
        writeNumber(sampleRate);
        writeNumber(sampleRate * blockAlign);
        writeNumber(blockAlign);
        writeNumber(uint16_t{16});
        file.write("data", 4);
        writeNumber(dataSize);
        for (size_t i = 0; i < a.size(); ++i) {
            writeNumber(static_cast<int16_t>(std::lround(a[i] * 32768.0)));
            if (!b.empty()) writeNumber(static_cast<int16_t>(std::lround(b[i] * 32768.0)));
        }
        file.close();
        CHECK(file.good());
    };

    CHECK(analyzeReferenceTrack(path).status == ReferenceTrackStatus::unreadable);
    writeWave(left, right);
    std::stop_source stop;
    stop.request_stop();
    CHECK(analyzeReferenceTrack(path, stop.get_token()).status == ReferenceTrackStatus::cancelled);
    const auto stereo = analyzeReferenceTrack(path);
    if (stereo.status == ReferenceTrackStatus::unavailable) {
        std::cout << "Reference track decoding skipped: Windows media features unavailable\n";
        return;
    }
    CHECK(stereo.status == ReferenceTrackStatus::loaded);
    CumulativeSpectrumEngine engine;
    engine.ingest(left, right, sampleRate);
    engine.setReference(stereo.powers);
    const auto comparison = engine.displayPowers();
    for (size_t i = 0; i < comparison.audio.size(); ++i) {
        CHECK(std::abs(comparison.audio[i] - comparison.reference[i]) < 0.0001);
    }

    writeWave(left, {});
    const auto mono = analyzeReferenceTrack(path);
    CHECK(mono.status == ReferenceTrackStatus::loaded);
    CHECK(std::abs(std::accumulate(mono.powers.begin(), mono.powers.end(), 0.0) - 0.125) < 0.001);
    writeWave(silence, {});
    CHECK(analyzeReferenceTrack(path).status == ReferenceTrackStatus::noSpectrum);
    auto shortTrack = left;
    shortTrack.resize(100);
    writeWave(shortTrack, {});
    CHECK(analyzeReferenceTrack(path).status == ReferenceTrackStatus::noSpectrum);
    {
        std::ofstream file(path, std::ios::binary);
        file << "Invalid WAV file";
    }
    CHECK(analyzeReferenceTrack(path).status == ReferenceTrackStatus::unreadable);
}

void testCumulativeSpectrumFrequencyRegions() {
    using vizrack::builtin::CumulativeSpectrumEngine;
    using vizrack::builtin::SpectrumRegionGuide;
    using vizrack::builtin::SpectrumRegionName;
    CumulativeSpectrumEngine engine;
    vizrack::builtin::DrawList output;
    CHECK(engine.regionGuide() == SpectrumRegionGuide::harley);
    const auto harley = engine.buildFrame(620.0f, 420.0f, output);
    const auto* region = harley.regionAt(harley.xForHz(80), engine.regionGuide());
    CHECK(region && region->name == SpectrumRegionName::midBass &&
          region->lowHz == 40 && region->highHz == 100);
    region = harley.regionAt(harley.xForHz(8000), engine.regionGuide());
    CHECK(region && region->name == SpectrumRegionName::upperTreble &&
          region->lowHz == 6000 && region->highHz == 10000);
    engine.setRegionGuide(SpectrumRegionGuide::stereophile);
    const auto stereophile = engine.buildFrame(620.0f, 420.0f, output);
    region = stereophile.regionAt(stereophile.xForHz(20), engine.regionGuide());
    CHECK(region && region->name == SpectrumRegionName::bass && region->highHz == 160);
    region = stereophile.regionAt(stereophile.xForHz(160), engine.regionGuide());
    CHECK(region && region->name == SpectrumRegionName::mid && region->highHz == 1300);
    region = stereophile.regionAt(stereophile.xForHz(1300), engine.regionGuide());
    CHECK(region && region->name == SpectrumRegionName::treble && region->highHz == 20000);
    CHECK(stereophile.referenceDb == harley.referenceDb);

    engine.setRegionGuide(SpectrumRegionGuide::none);
    const auto hidden = engine.buildFrame(620.0f, 420.0f, output);
    CHECK(hidden.regionAt(hidden.xForHz(500), engine.regionGuide()) == nullptr);
    CHECK(hidden.bottom > stereophile.bottom);
}

void testSpectrum3dCore() {
    using vizrack::Spectrum3dOptions;
    using vizrack::builtin::DrawList;
    using vizrack::builtin::DrawPrimitive;
    using vizrack::builtin::Spectrum3dEngine;

    Spectrum3dEngine engine;
    engine.setOptions({-3, 99});
    CHECK(engine.options().style == 0);
    CHECK(engine.options().palette == Spectrum3dEngine::kPaletteCount - 1);
    engine.setOptions({0, 0, 250, -1, 300, 540.0f, 120.0f, 400});
    CHECK(engine.options().tilt == 100);
    CHECK(engine.options().depth == 0);
    CHECK(engine.options().heightScale == 100);
    CHECK(std::abs(engine.options().yaw - 180.0f) < 0.01f);
    CHECK(engine.options().pitch == 90.0f);
    CHECK(engine.options().perspective == 100);
    engine.setOptions({0, 0, 50, 50, 50, -190.0f, -120.0f, -5});
    CHECK(std::abs(engine.options().yaw - 170.0f) < 0.01f);
    CHECK(engine.options().pitch == -90.0f);
    CHECK(engine.options().perspective == 0);
    engine.setOptions({0, 0, 50, 50, 50, std::nanf(""), std::nanf(""), 50});
    CHECK(engine.options().yaw == Spectrum3dOptions{}.yaw);
    CHECK(engine.options().pitch == Spectrum3dOptions{}.pitch);
    engine.setOptions({});
    engine.setSampleRate(96000);
    engine.setSampleRate(1);  // out of range, ignored

    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    for (size_t index = 0; index < left.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.05f;
        left[index] = std::sin(phase) * 0.30f + std::sin(phase * 6.0f) * 0.15f;
        right[index] = std::sin(phase * 1.03f) * 0.27f;
    }
    left[4] = std::numeric_limits<float>::quiet_NaN();
    right[8] = std::numeric_limits<float>::infinity();

    for (int frame = 0; frame < 200; ++frame) {
        engine.update(Spectrum3dEngine::kMaxSamples + 32, 1.0f / 60.0f);
    }
    CHECK(engine.frameInfo().fill > 0.99f);

    DrawList drawList;
    for (int style = 0; style < Spectrum3dEngine::kStyleCount; ++style) {
        CHECK(!Spectrum3dEngine::styleName(style).empty());
        for (int palette = 0; palette < Spectrum3dEngine::kPaletteCount; ++palette) {
            CHECK(!Spectrum3dEngine::palette(palette).name.empty());
            engine.setOptions({style, palette});
            engine.buildFrame(1920.0f, 1080.0f, drawList);
            CHECK(!drawList.commands().empty());
            CHECK(drawList.commands().front().primitive == DrawPrimitive::verticalGradient);
            CHECK(drawList.commands().size() <= 400);
            CHECK(drawList.points().size() <= Spectrum3dEngine::kMaxRenderedPoints);
            checkDrawList(drawList);
            const auto info = engine.frameInfo();
            CHECK(info.style == style);
            CHECK(info.palette == palette);
            CHECK(std::isfinite(info.lowLevel) && info.lowLevel >= 0.0f && info.lowLevel <= 1.0f);
            CHECK(std::isfinite(info.highLevel) && info.highLevel >= 0.0f &&
                  info.highLevel <= 1.0f);
            CHECK(info.styleName == Spectrum3dEngine::styleName(style));
        }
    }

    engine.setOptions({1, 0});
    engine.buildFrame(1600.0f, 900.0f, drawList);
    size_t polylines = 0;
    size_t fills = 0;
    for (const auto& command : drawList.commands()) {
        polylines += command.primitive == DrawPrimitive::polyline ? 1u : 0u;
        fills += command.primitive == DrawPrimitive::fillPolygon ? 1u : 0u;
    }
    CHECK(polylines >= 10);
    CHECK(fills >= 10);

    const size_t commandCapacity = drawList.commandCapacity();
    const size_t pointCapacity = drawList.pointCapacity();
    for (int frame = 0; frame < 240; ++frame) {
        engine.setOptions({frame % 2, frame % Spectrum3dEngine::kPaletteCount});
        engine.update(frame % 3 == 0 ? size_t{0} : size_t{256},
                      frame % 2 == 0 ? 1.0f / 15.0f : 1.0f / 60.0f);
        engine.buildFrame(frame % 2 == 0 ? 640.0f : 2560.0f,
                          frame % 2 == 0 ? 480.0f : 1440.0f, drawList);
        CHECK(drawList.commandCapacity() == commandCapacity);
        CHECK(drawList.pointCapacity() == pointCapacity);
        CHECK(drawList.commands().size() <= 400);
        CHECK(drawList.points().size() <= Spectrum3dEngine::kMaxRenderedPoints);
        checkDrawList(drawList);
    }

    // Orbit camera: every view angle, including from behind and below, stays within the
    // fixed buffers and emits finite geometry.
    for (int yawStep = 0; yawStep < 12; ++yawStep) {
        for (int pitchStep = -3; pitchStep <= 3; ++pitchStep) {
            engine.setOptions({0, 0, 50, 100, 50, static_cast<float>(yawStep * 30 - 180),
                               static_cast<float>(pitchStep * 30), (yawStep * 10) % 101});
            engine.update(256, 1.0f / 60.0f);
            engine.buildFrame(1280.0f, 720.0f, drawList);
            CHECK(drawList.commands().size() <= 400);
            CHECK(drawList.points().size() <= Spectrum3dEngine::kMaxRenderedPoints);
            checkDrawList(drawList);
        }
    }

    Spectrum3dEngine slow;
    Spectrum3dEngine fast;
    for (int frame = 0; frame < 30; ++frame) slow.update(0, 1.0f / 15.0f);
    for (int frame = 0; frame < 120; ++frame) fast.update(0, 1.0f / 60.0f);
    CHECK(std::abs(slow.frameInfo().fill - fast.frameInfo().fill) < 0.05f);

    // A rate change on an already-used engine must update its band mapping.
    Spectrum3dEngine fresh;
    engine.reset();
    engine.setOptions({});
    engine.setSampleRate(8000);
    fresh.setSampleRate(8000);
    std::ranges::copy(left, fresh.inputLeft().begin());
    std::ranges::copy(right, fresh.inputRight().begin());
    for (int frame = 0; frame < 20; ++frame) {
        engine.update(left.size());
        fresh.update(left.size());
    }
    DrawList freshList;
    engine.buildFrame(960.0f, 540.0f, drawList);
    fresh.buildFrame(960.0f, 540.0f, freshList);
    CHECK(!freshList.points().empty());
    CHECK(std::ranges::equal(drawList.points(), freshList.points(), [](auto a, auto b) {
        return a.x == b.x && a.y == b.y;
    }));

    engine.reset();
    CHECK(engine.frameInfo().fill == 0.0f);
    engine.buildFrame(800.0f, 600.0f, drawList);
    CHECK(drawList.commands().size() == 1);
    engine.buildFrame(0.0f, 600.0f, drawList);
    CHECK(drawList.commands().empty());
    engine.update(0, std::numeric_limits<float>::quiet_NaN());
    engine.buildFrame(std::numeric_limits<float>::infinity(), 600.0f, drawList);
    CHECK(drawList.commands().empty());
}

void testOscilloscopeCore() {
    using vizrack::builtin::DrawList;
    using vizrack::builtin::OscilloscopeEngine;

    OscilloscopeEngine engine;
    engine.setOptions({27, 83, -5, false});
    CHECK(engine.options().fps == 60);
    CHECK(engine.options().scalePercent == 70);
    CHECK(engine.options().smoothing == 0);
    engine.setSampleRate(96000);
    CHECK(engine.frameInfo().sampleRate == 96000);
    engine.setSampleRate(1);
    CHECK(engine.frameInfo().sampleRate == 96000);

    auto left = engine.inputLeft();
    auto right = engine.inputRight();
    for (size_t index = 0; index < left.size(); ++index) {
        const float phase = static_cast<float>(index) * 0.04f;
        left[index] = std::sin(phase) * 0.4f;
        right[index] = std::sin(phase * 0.93f + 0.4f) * 0.32f;
    }
    left[5] = std::numeric_limits<float>::quiet_NaN();
    right[9] = -std::numeric_limits<float>::infinity();
    engine.update(OscilloscopeEngine::kMaxSamples + 64);

    DrawList drawList;
    engine.buildFrame(4096.0f, 900.0f, drawList);
    CHECK(engine.frameInfo().hasSignalTrace);
    CHECK(!drawList.commands().empty());
    CHECK(drawList.points().size() <= OscilloscopeEngine::kMaxRenderedPoints * 2);
    checkDrawList(drawList);
    const size_t commandCapacity = drawList.commandCapacity();
    const size_t pointCapacity = drawList.pointCapacity();

    engine.setOptions({15, 100, 2, true});
    for (size_t frame = 0; frame < OscilloscopeEngine::kHistoryPoints + 20; ++frame) {
        engine.update(frame % 2 == 0 ? 128 : 0);
    }
    engine.buildFrame(4096.0f, 900.0f, drawList);
    CHECK(drawList.commandCapacity() == commandCapacity);
    CHECK(drawList.pointCapacity() == pointCapacity);
    CHECK(drawList.points().size() <= OscilloscopeEngine::kMaxRenderedPoints * 2);
    checkDrawList(drawList);

    engine.reset();
    engine.setOptions({60, 70, 1, false});
    engine.buildFrame(640.0f, 480.0f, drawList);
    CHECK(!engine.frameInfo().hasSignalTrace);
    CHECK(drawList.points().empty());
    CHECK(!drawList.commands().empty());
    engine.buildFrame(-1.0f, 480.0f, drawList);
    CHECK(drawList.commands().empty());
    engine.buildFrame(std::numeric_limits<float>::infinity(), 480.0f, drawList);
    CHECK(drawList.commands().empty());
}

void testReconnect() {
    vizrack::ReconnectPolicy policy;
    policy.start();
    CHECK(policy.state() == vizrack::CaptureState::connecting);
    CHECK(policy.failed().count() == 500);
    CHECK(policy.failed().count() == 1000);
    policy.deviceChanged();
    CHECK(policy.failureCount() == 0);
    policy.connected();
    CHECK(policy.state() == vizrack::CaptureState::running);
    policy.stop();
    CHECK(policy.state() == vizrack::CaptureState::stopped);
}

void testPluginState(const std::filesystem::path& directory) {
    vizrack::PluginStateData input;
    for (size_t i = 0; i < input.classId.size(); ++i) input.classId[i] = static_cast<uint8_t>(i);
    input.component = {1, 2, 3, 4, 5};
    input.controller = {9, 8, 7};
    auto bytes = vizrack::encodePluginState(input);
    vizrack::PluginStateData decoded;
    std::string error;
    CHECK(vizrack::decodePluginState(bytes, decoded, error));
    CHECK(decoded.classId == input.classId);
    CHECK(decoded.component == input.component);
    CHECK(decoded.controller == input.controller);
    bytes.back() ^= 0xff;
    CHECK(!vizrack::decodePluginState(bytes, decoded, error));

    const auto path = directory / L"plugin-state.bin";
    CHECK(vizrack::savePluginStateFile(path, input, error));
    CHECK(vizrack::loadPluginStateFile(path, decoded, error));
}

void testI18n() {
    using vizrack::Str;
    using vizrack::UiLanguage;

    const int count = static_cast<int>(Str::count_);
    CHECK(count > 0);

    // Every string must be present and non-empty in every language, and must
    // survive the UTF-8 -> UTF-16 conversion used for Win32. This is the guard
    // that a newly added Str row was translated in both columns.
    for (int index = 0; index < count; ++index) {
        const auto id = static_cast<Str>(index);
        vizrack::setUiLanguage(UiLanguage::english);
        const char* english = vizrack::tr(id);
        const std::wstring englishWide = vizrack::trw(id);
        vizrack::setUiLanguage(UiLanguage::korean);
        const char* korean = vizrack::tr(id);
        const std::wstring koreanWide = vizrack::trw(id);
        CHECK(english != nullptr && english[0] != '\0');
        CHECK(korean != nullptr && korean[0] != '\0');
        CHECK(!englishWide.empty());
        CHECK(!koreanWide.empty());
    }

    CHECK(vizrack::resolveUiLanguage("en") == UiLanguage::english);
    CHECK(vizrack::resolveUiLanguage("ko") == UiLanguage::korean);
    static_cast<void>(vizrack::resolveUiLanguage("auto"));  // must not crash
    CHECK(vizrack::uiLanguageToken(UiLanguage::english) == "en");
    CHECK(vizrack::uiLanguageToken(UiLanguage::korean) == "ko");

    // The sync-delay value label is a format string: it must take exactly one
    // number in both languages.
    const int delayMs = 150;
    const std::wstring artist = L"Joy Division";
    vizrack::setUiLanguage(UiLanguage::english);
    CHECK(std::vformat(vizrack::trw(Str::RhythmRippleSyncDelayValue), std::make_wformat_args(delayMs)) ==
          L"150 ms");
    CHECK(std::vformat(vizrack::trw(Str::InspiredBy), std::make_wformat_args(artist)) ==
          L"Inspired by Joy Division");
    vizrack::setUiLanguage(UiLanguage::korean);
    CHECK(std::vformat(vizrack::trw(Str::RhythmRippleSyncDelayValue), std::make_wformat_args(delayMs)) ==
          L"150 ms");
    CHECK(std::vformat(vizrack::trw(Str::InspiredBy), std::make_wformat_args(artist)) ==
          L"영감의 출처 · Joy Division");

    vizrack::setUiLanguage(UiLanguage::english);
    CHECK(vizrack::currentUiLanguage() == UiLanguage::english);
}

void testLoggerRotation(const std::filesystem::path& directory) {
    const auto logs = directory / L"logs";
    vizrack::Logger logger;
    CHECK(logger.open(logs, 120, 3));
    for (int index = 0; index < 10; ++index) {
        logger.info("rotation-test-message-" + std::to_string(index));
    }
    CHECK(std::filesystem::exists(logs / L"vizrack.log"));
    CHECK(std::filesystem::exists(logs / L"vizrack.1.log"));
}

} // namespace

int main() {
    const auto directory = testDirectory();
    testPortablePaths();
    testSettings(directory);
    testPluginCatalogAndStorage(directory);
    testChannels();
    testPluginPaths(directory);
    testRing();
    testLatestAudioBatch();
    testSharedVisualizerPalettes();
    testArtVisualizerCore();
    testCampfireCore();
    testStarGuitarCore();
    testStarGuitarBandResponse();
    testRhythmRippleCore();
    testRhythmRippleDetectorTiming();
    testRhythmRippleSyncDelay();
    testRhythmRippleCloseHits();
    testSpectrum3dCore();
    testCumulativeSpectrum();
    testCumulativeSpectrumLive();
    testFrequencyResponseImport();
    testCumulativeSpectrumFrequencyResponse();
    testCumulativeSpectrumReferences();
    testReferenceTrack(directory);
    testCumulativeSpectrumFrequencyRegions();
    testOscilloscopeCore();
    testReconnect();
    testPluginState(directory);
    testI18n();
    testLoggerRotation(directory);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    if (failures == 0) {
        std::cout << "All tests passed\n";
        return 0;
    }
    std::cerr << failures << " test(s) failed\n";
    return 1;
}
