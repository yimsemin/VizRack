#include "builtin/cumulative_spectrum_engine.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <numeric>

namespace vizrack::builtin {
namespace {

// -80 dBFS RMS across the two channels, measured over each half-window.
constexpr double kSilencePower = 1e-8;
constexpr Color kRegionBoundary = color(0x77BFFF, 185);

constexpr std::array kStereophileRegions{
    SpectrumRegion{SpectrumRegionName::bass, 20, 160},
    SpectrumRegion{SpectrumRegionName::mid, 160, 1300},
    SpectrumRegion{SpectrumRegionName::treble, 1300, 20000},
};
constexpr std::array kHarleyRegions{
    SpectrumRegion{SpectrumRegionName::deepBass, 16, 40},
    SpectrumRegion{SpectrumRegionName::midBass, 40, 100},
    SpectrumRegion{SpectrumRegionName::upperBass, 100, 250},
    SpectrumRegion{SpectrumRegionName::lowMid, 250, 500},
    SpectrumRegion{SpectrumRegionName::mid, 500, 1000},
    SpectrumRegion{SpectrumRegionName::upperMid, 1000, 2000},
    SpectrumRegion{SpectrumRegionName::lowerTreble, 2000, 3500},
    SpectrumRegion{SpectrumRegionName::middleTreble, 3500, 6000},
    SpectrumRegion{SpectrumRegionName::upperTreble, 6000, 10000},
    SpectrumRegion{SpectrumRegionName::topOctave, 10000, 20000},
};

} // namespace

std::span<const SpectrumRegion> CumulativeSpectrumEngine::frequencyRegions(
    SpectrumRegionGuide guide) noexcept {
    switch (guide) {
        case SpectrumRegionGuide::harley: return kHarleyRegions;
        case SpectrumRegionGuide::stereophile: return kStereophileRegions;
        case SpectrumRegionGuide::none: return {};
    }
    return {};
}

float CumulativeSpectrumEngine::Plot::xForHz(int hz) const {
    const auto frequency = std::clamp(hz, kFrequencyTicks.front(), kFrequencyTicks.back());
    const double position = std::log2(static_cast<double>(frequency) / kFrequencyTicks.front()) / 10.0;
    return left + (right - left) * static_cast<float>(position);
}

const SpectrumRegion* CumulativeSpectrumEngine::Plot::regionAt(float x, SpectrumRegionGuide guide) const {
    if (!visible) return nullptr;
    for (const auto& region : frequencyRegions(guide)) {
        if (x >= xForHz(region.lowHz) && x < xForHz(region.highHz)) return &region;
    }
    return nullptr;
}

double CumulativeSpectrumEngine::bandEdgeHz(size_t index) {
    return kFrequencyTicks.front() * std::exp2(static_cast<double>(index) / 3.0);
}

std::optional<size_t> CumulativeSpectrumEngine::Plot::bandAt(float x, float y) const noexcept {
    if (!visible || !(x >= left && x < right && y >= top && y < bottom)) return std::nullopt;
    const float band = (x - left) * static_cast<float>(kBandCount) / (right - left);
    return std::min(static_cast<size_t>(band), kBandCount - 1);
}

CumulativeSpectrumEngine::BandPowers CumulativeSpectrumEngine::popularMusicReference() {
    // Elowsson & Friberg (2017), AES 9762, §3.2. Convert the fitted
    // power density to linear power before integrating over each band.
    BandPowers powers{};
    for (size_t band = 0; band < powers.size(); ++band) {
        const double low = bandEdgeHz(band);
        const double high = bandEdgeHz(band + 1);
        if (low < 30.0 || high > 15700.0) continue;
        constexpr int steps = 48;
        const double step = (high - low) / steps;
        for (int i = 0; i < steps; ++i) {
            const double hz = low + (i + 0.5) * step;
            const double x = 1.0 + 60.0 * std::log2(hz / 30.0);
            const double db = x < 100.0 ? (-0.000907 * x + 0.256) * x - 32.942
                                        : (-0.000183 * x + 0.0213) * x - 16.735;
            powers[band] += std::pow(10.0, db / 10.0) * step;
        }
    }
    return powers;
}

CumulativeSpectrumEngine::BandPowers CumulativeSpectrumEngine::musicNoiseReference() noexcept {
    // Measured with this engine from the official mono PCM16 Music-Noise_48kHz.wav.
    // AES SHA-1: 46672df0844964f470f1f8eeea1a35099257a9d0.
    return {
        3.040397545e-04, 3.055493859e-04, 3.126408406e-04, 3.132163898e-04, 3.284421590e-04,
        3.216885169e-04, 3.301309793e-04, 3.029851628e-04, 3.085810614e-04, 3.066610231e-04,
        3.075934177e-04, 2.991272692e-04, 3.025130351e-04, 3.001742910e-04, 2.769111044e-04,
        2.635704780e-04, 2.311773661e-04, 2.012492108e-04, 1.686479914e-04, 1.365449446e-04,
        1.147557740e-04, 9.554479369e-05, 7.922472017e-05, 6.654068845e-05, 5.697673614e-05,
        4.915211251e-05, 4.137470692e-05, 3.388217849e-05, 2.678423019e-05, 1.914627822e-05,
    };
}

void CumulativeSpectrumEngine::prepare(uint32_t sampleRate) {
    sampleRate_ = sampleRate;
    const size_t size = std::bit_ceil(static_cast<size_t>((sampleRate + 5) / 6));
    left_.resize(size);
    right_.resize(size);
    window_.resize(size);
    real_.resize(size);
    imag_.resize(size);
    reversed_.resize(size);
    cosine_.resize(size / 2);
    sine_.resize(size / 2);
    double windowPower = 0.0;
    const double radiansPerSample = 2.0 * std::numbers::pi / static_cast<double>(size);
    for (size_t i = 0; i < size; ++i) {
        const double radians = static_cast<double>(i) * radiansPerSample;
        const double weight = 0.5 - 0.5 * std::cos(radians);
        window_[i] = static_cast<float>(weight);
        windowPower += weight * weight;
        reversed_[i] = i == 0 ? 0 : (reversed_[i / 2] / 2) + (i % 2) * (size / 2);
        if (i < size / 2) {
            cosine_[i] = static_cast<float>(std::cos(radians));
            sine_[i] = static_cast<float>(-std::sin(radians));
        }
    }
    // One-sided, window-corrected power with the two channels averaged.
    powerScale_ = 1.0 / (static_cast<double>(size) * windowPower);
    const double binWidth = static_cast<double>(sampleRate) / static_cast<double>(size);
    shares_.clear();
    available_.fill(false);
    for (size_t band = 0; band < kBandCount; ++band) {
        const double low = bandEdgeHz(band);
        const double high = bandEdgeHz(band + 1);
        available_[band] = high <= sampleRate * 0.5;
        if (!available_[band]) break;
        const size_t first = static_cast<size_t>(std::floor(low / binWidth + 0.5));
        const size_t last = static_cast<size_t>(std::ceil(high / binWidth + 0.5));
        for (size_t bin = first; bin < last; ++bin) {
            const double center = static_cast<double>(bin) * binWidth;
            const double overlap = std::min(high, center + binWidth * 0.5) -
                                   std::max(low, center - binWidth * 0.5);
            if (overlap > 0.0) shares_.push_back({bin, band, overlap / binWidth});
        }
    }
    endInputSegment();
}

void CumulativeSpectrumEngine::endInputSegment() noexcept {
    filled_ = 0;
    overlapping_ = false;
    hopSquareSum_ = 0.0;
    latestPowers_.reset();
}

void CumulativeSpectrumEngine::reset() noexcept {
    setPaused(false);
    endInputSegment();
    seconds_ = 0.0;
    bandPowerSeconds_.fill(0.0);
    bandSeconds_.fill(0.0);
}

void CumulativeSpectrumEngine::setPaused(bool paused) noexcept {
    if (paused_ == paused) return;
    paused_ = paused;
    endInputSegment();
}

void CumulativeSpectrumEngine::ingest(std::span<const float> left, std::span<const float> right,
                                      uint32_t sampleRate, bool discontinuous) {
    if (paused_ || sampleRate < 8000 || sampleRate > 768000) return;
    if (sampleRate != sampleRate_) prepare(sampleRate);
    if (discontinuous) endInputSegment();
    const size_t count = std::min(left.size(), right.size());
    const size_t hop = window_.size() / 2;
    for (size_t i = 0; i < count; ++i) {
        const float l = std::isfinite(left[i]) ? left[i] : 0.0f;
        const float r = std::isfinite(right[i]) ? right[i] : 0.0f;
        left_[filled_] = l;
        right_[filled_] = r;
        hopSquareSum_ += static_cast<double>(l) * l + static_cast<double>(r) * r;
        ++filled_;
        if (filled_ % hop == 0) finishHop();
    }
}

void CumulativeSpectrumEngine::finishHop() {
    const size_t hop = window_.size() / 2;
    if (hopSquareSum_ < kSilencePower * static_cast<double>(2 * hop)) {
        endInputSegment();
        return;
    }
    hopSquareSum_ = 0.0;
    if (filled_ < window_.size()) return;
    std::array<double, kBandCount> powers{};
    addChannelSpectrum(left_, powers);
    addChannelSpectrum(right_, powers);
    latestPowers_ = powers;
    const double duration = static_cast<double>(overlapping_ ? hop : 2 * hop) / sampleRate_;
    seconds_ += duration;
    for (size_t band = 0; band < kBandCount && available_[band]; ++band) {
        bandPowerSeconds_[band] += powers[band] * duration;
        bandSeconds_[band] += duration;
    }
    std::copy_n(left_.begin() + hop, hop, left_.begin());
    std::copy_n(right_.begin() + hop, hop, right_.begin());
    filled_ = hop;
    overlapping_ = true;
}

void CumulativeSpectrumEngine::addChannelSpectrum(std::span<const float> samples,
                                                  std::array<double, kBandCount>& powers) {
    const size_t size = samples.size();
    for (size_t i = 0; i < size; ++i) real_[reversed_[i]] = samples[i] * window_[i];
    std::fill(imag_.begin(), imag_.end(), 0.0f);
    for (size_t span = 2; span <= size; span *= 2) {
        const size_t half = span / 2;
        const size_t step = size / span;
        for (size_t base = 0; base < size; base += span) {
            for (size_t j = 0; j < half; ++j) {
                const size_t a = base + j;
                const size_t b = a + half;
                const float c = cosine_[j * step];
                const float s = sine_[j * step];
                const float real = real_[b] * c - imag_[b] * s;
                const float imag = real_[b] * s + imag_[b] * c;
                real_[b] = real_[a] - real;
                imag_[b] = imag_[a] - imag;
                real_[a] += real;
                imag_[a] += imag;
            }
        }
    }
    for (const auto& share : shares_) {
        const double real = real_[share.bin];
        const double imag = imag_[share.bin];
        powers[share.band] += (real * real + imag * imag) * powerScale_ * share.weight;
    }
}

CumulativeSpectrumEngine::BandPowers CumulativeSpectrumEngine::meanBandPowers() const noexcept {
    BandPowers result{};
    for (size_t band = 0; band < kBandCount; ++band) {
        if (bandSeconds_[band] > 0.0) result[band] = bandPowerSeconds_[band] / bandSeconds_[band];
    }
    return result;
}

CumulativeSpectrumEngine::SpectrumPair CumulativeSpectrumEngine::displayPowers() const noexcept {
    SpectrumPair pair{meanBandPowers(), reference_};
    const double referenceTotal = std::accumulate(reference_.begin(), reference_.end(), 0.0);
    if (referenceTotal <= 0.0) return pair;
    for (auto& power : pair.reference) power /= referenceTotal;
    pair.audio = alignToReference(pair.audio, pair.reference);
    return pair;
}

CumulativeSpectrumEngine::BandPowers CumulativeSpectrumEngine::alignToReference(
    BandPowers powers, const BandPowers& reference) const noexcept {
    double audioTotal = 0.0;
    double coveredReferenceShare = 0.0;
    for (size_t band = 0; band < kBandCount; ++band) {
        if (reference[band] == 0.0 || bandSeconds_[band] < seconds_) {
            powers[band] = 0.0;
            continue;
        }
        audioTotal += powers[band];
        coveredReferenceShare += reference[band];
    }
    // Anchor audio to the fixed reference share over the bands measured
    // throughout the session, including when the input's bandwidth changes.
    if (audioTotal > 0.0) {
        for (auto& power : powers) power = power / audioTotal * coveredReferenceShare;
    }
    return powers;
}

bool CumulativeSpectrumEngine::setFrequencyResponse(
    std::span<const FrequencyResponsePoint> response,
    std::span<const FrequencyResponsePoint> target) noexcept {
    if (!validFrequencyResponse(response) || (!target.empty() && !validFrequencyResponse(target))) return false;
    BandPowers gains{};
    size_t coveredBands = 0;
    for (size_t band = 0; band < kBandCount; ++band) {
        const double centerHz = std::sqrt(bandEdgeHz(band) * bandEdgeHz(band + 1));
        const auto responseDb = frequencyResponseAt(response, centerHz);
        const auto targetDb = target.empty() ? std::optional{0.0} : frequencyResponseAt(target, centerHz);
        if (!responseDb || !targetDb) continue;
        gains[band] = std::pow(10.0, (*responseDb - *targetDb) / 10.0);
        ++coveredBands;
    }
    if (coveredBands < 2) return false;
    responseGains_ = gains;
    return true;
}

CumulativeSpectrumEngine::BandPowers CumulativeSpectrumEngine::predictSpectrum(
    const BandPowers& audio) const noexcept {
    BandPowers predicted{};
    if (!responseGains_) return predicted;
    double originalTotal = 0.0;
    double predictedTotal = 0.0;
    size_t coveredBands = 0;
    for (size_t band = 0; band < kBandCount; ++band) {
        if ((*responseGains_)[band] <= 0.0 || bandSeconds_[band] < seconds_) continue;
        predicted[band] = audio[band] * (*responseGains_)[band];
        originalTotal += audio[band];
        predictedTotal += predicted[band];
        if (audio[band] > 0.0) ++coveredBands;
    }
    if (coveredBands < 2 || predictedTotal <= 0.0) return {};
    // Match total power over shared bands so a uniform gain does not change the comparison.
    const double levelMatch = originalTotal / predictedTotal;
    for (auto& power : predicted) power *= levelMatch;
    return predicted;
}

CumulativeSpectrumEngine::Plot CumulativeSpectrumEngine::buildFrame(
    float width, float height, DrawList& output) const {
    output.reset();
    output.addVerticalGradient(0, 0, width, height, color(0x101C2A), color(0x0A111B));
    const auto regions = frequencyRegions(regionGuide_);
    const float footer = regions.empty() ? 33.0f : 53.0f;
    const float top = showLive_ || hasFrequencyResponse() ? 114.0f : 94.0f;
    Plot plot{width >= 240.0f && height >= 176.0f, 56.0f, top, width - 20.0f, height - footer};
    if (!plot.visible) return plot;
    const float chartWidth = plot.right - plot.left;
    const float chartHeight = plot.bottom - plot.top;
    for (size_t i = 0; i < plot.frequencyX.size(); ++i) {
        const float x = plot.xForHz(kFrequencyTicks[i]);
        plot.frequencyX[i] = x;
        output.addLine(x, plot.top, x, plot.bottom, color(0x314353), 1.0f);
    }
    for (size_t i = 0; i < plot.levelY.size(); ++i) {
        const float y = plot.top + chartHeight * static_cast<float>(kLevelTicks[i]) /
                                   static_cast<float>(kLevelTicks.back());
        plot.levelY[i] = y;
        output.addLine(plot.left, y, plot.right, y, color(0x314353), 1.0f);
    }
    const auto [audio, reference] = displayPowers();
    const auto predicted = predictSpectrum(audio);
    const bool comparing = std::any_of(reference.begin(), reference.end(),
                                       [](double power) { return power > 0.0; });
    const double peak = std::max(*std::max_element(audio.begin(), audio.end()),
                                 *std::max_element(predicted.begin(), predicted.end()));
    const double scale = comparing || peak <= 0.0 ? 1.0 : peak;
    const float bandWidth = chartWidth / static_cast<float>(kBandCount);
    const float gap = std::min(2.0f, bandWidth * 0.17f);
    const auto yForDb = [&](double db) {
        return plot.top + chartHeight * static_cast<float>(
            std::clamp(db, static_cast<double>(kLevelTicks.back()), 0.0) / kLevelTicks.back());
    };
    for (size_t band = 0; band < kBandCount; ++band) {
        if (audio[band] <= 0.0) continue;
        plot.audioDb[band] = 10.0 * std::log10(audio[band] / scale);
        const float y = yForDb(*plot.audioDb[band]);
        const float x = plot.left + static_cast<float>(band) * bandWidth + gap / 2.0f;
        const float barWidth = bandWidth - gap;
        if (y >= plot.bottom) continue;
        output.addVerticalGradient(x, y, barWidth, plot.bottom - y,
                                   color(0x69E5C6), color(0x176C72, 195));
        output.addLine(x, y, x + barWidth, y, color(0xA0F6DE), 1.0f);
    }
    for (size_t i = 0; i < regions.size(); ++i) {
        const float start = plot.xForHz(regions[i].lowHz);
        const float end = plot.xForHz(regions[i].highHz);
        output.addFillRectangle(start, plot.bottom + 26.0f, end - start, 22.0f,
                                color(i % 2 == 0 ? 0x224465 : 0x162F49));
        if (i > 0) output.addLine(start, plot.top, start, plot.bottom, kRegionBoundary, 1.0f);
    }
    if (!regions.empty()) {
        const float x = plot.xForHz(regions.back().highHz);
        output.addLine(x, plot.top, x, plot.bottom, kRegionBoundary, 1.0f);
    }
    const auto drawCurve = [&](const BandPowers& powers, double curveScale, Color stroke, auto& levels) {
        std::optional<Point> previous;
        for (size_t band = 0; band < kBandCount; ++band) {
            if (powers[band] <= 0.0) {
                previous.reset();
                continue;
            }
            levels[band] = 10.0 * std::log10(powers[band] / curveScale);
            const Point point{plot.left + (static_cast<float>(band) + 0.5f) * bandWidth,
                              yForDb(*levels[band])};
            if (previous && (previous->y < plot.bottom || point.y < plot.bottom)) {
                output.addLine(previous->x, previous->y, point.x, point.y, stroke, 2.0f, true);
            } else if (!previous && point.y < plot.bottom) {
                output.addFillEllipse(point.x - 2.0f, point.y - 2.0f, 4.0f, 4.0f, stroke);
            }
            previous = point;
        }
    };
    if (showLive_ && latestPowers_) {
        const auto live = comparing ? alignToReference(*latestPowers_, reference) : *latestPowers_;
        const double livePeak = *std::max_element(live.begin(), live.end());
        if (livePeak > 0.0) drawCurve(live, comparing ? 1.0 : livePeak, kLiveColor, plot.liveDb);
    }
    drawCurve(reference, 1.0, color(0xFFC785), plot.referenceDb);
    drawCurve(predicted, scale, kPredictionColor, plot.predictedDb);
    return plot;
}

} // namespace vizrack::builtin
