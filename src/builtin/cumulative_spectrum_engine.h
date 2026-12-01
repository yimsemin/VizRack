#pragma once

#include "builtin/draw_list.h"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace vizrack::builtin {

enum class SpectrumRegionGuide { none, harley, stereophile };
enum class SpectrumRegionName {
    bass, lowMid, mid, upperMid, treble, deepBass, midBass, upperBass,
    lowerTreble, middleTreble, upperTreble, topOctave,
};

struct SpectrumRegion {
    SpectrumRegionName name;
    int lowHz;
    int highHz;
};

class CumulativeSpectrumEngine {
public:
    static constexpr size_t kBandCount = 30;
    static constexpr std::array<int, 6> kFrequencyTicks{20, 100, 500, 2000, 8000, 20480};
    static constexpr std::array<int, 5> kLevelTicks{0, -10, -20, -30, -40};
    using BandPowers = std::array<double, kBandCount>;

    struct SpectrumPair {
        BandPowers audio{};
        BandPowers reference{};
    };

    struct Plot {
        bool visible{};
        float left{}, top{}, right{}, bottom{};
        std::array<float, kFrequencyTicks.size()> frequencyX{};
        std::array<float, kLevelTicks.size()> levelY{};
        std::array<std::optional<double>, kBandCount> audioDb{};
        std::array<std::optional<double>, kBandCount> referenceDb{};

        std::optional<size_t> bandAt(float x, float y) const noexcept;
        float xForHz(int hz) const;
        const SpectrumRegion* regionAt(float x, SpectrumRegionGuide guide) const;
    };

    void ingest(std::span<const float> left, std::span<const float> right,
                uint32_t sampleRate, bool discontinuous = false);
    void setPaused(bool paused) noexcept;
    void reset() noexcept;
    bool paused() const noexcept { return paused_; }
    bool hasData() const noexcept { return seconds_ > 0.0; }
    double seconds() const noexcept { return seconds_; }
    BandPowers meanBandPowers() const noexcept;
    static BandPowers popularMusicReference();
    static BandPowers musicNoiseReference() noexcept;
    static double bandEdgeHz(size_t index);
    static std::span<const SpectrumRegion> frequencyRegions(SpectrumRegionGuide guide) noexcept;
    void setRegionGuide(SpectrumRegionGuide guide) noexcept { regionGuide_ = guide; }
    SpectrumRegionGuide regionGuide() const noexcept { return regionGuide_; }
    void setReference(const BandPowers& powers) noexcept { reference_ = powers; }
    SpectrumPair displayPowers() const noexcept;
    Plot buildFrame(float width, float height, DrawList& output) const;

private:
    struct BinShare {
        size_t bin;
        size_t band;
        double weight;
    };

    void prepare(uint32_t sampleRate);
    void clearWindow() noexcept;
    void finishHop();
    void addChannelSpectrum(std::span<const float> samples,
                            std::array<double, kBandCount>& powers);

    uint32_t sampleRate_{};
    size_t filled_{};
    bool overlapping_{};
    bool paused_{};
    double hopSquareSum_{};
    double seconds_{};
    double powerScale_{};
    std::vector<float> left_, right_, window_, real_, imag_, cosine_, sine_;
    std::vector<size_t> reversed_;
    std::vector<BinShare> shares_;
    BandPowers bandPowerSeconds_{};
    BandPowers bandSeconds_{};
    BandPowers reference_{popularMusicReference()};
    SpectrumRegionGuide regionGuide_{SpectrumRegionGuide::harley};
    std::array<bool, kBandCount> available_{};
};

} // namespace vizrack::builtin
