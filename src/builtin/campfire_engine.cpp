#include "builtin/campfire_engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace vizrack::builtin {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;

float finiteSample(float value) noexcept {
    return std::isfinite(value) ? value : 0.0f;
}

float clampUnit(float value) noexcept {
    return std::clamp(value, 0.0f, 1.0f);
}

float frameFollow(float current, float target, float attack, float release,
                  float frameScale) noexcept {
    const float base = target > current ? attack : release;
    const float coefficient = 1.0f - std::pow(1.0f - base, frameScale);
    return current + (target - current) * coefficient;
}

float hash01(uint32_t value) noexcept {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return static_cast<float>(value & 0x00ffffffu) / 16777215.0f;
}

float cycle(float value) noexcept {
    return value - std::floor(value);
}

float smoothNoise(float coordinate, uint32_t seed) noexcept {
    const float floored = std::floor(coordinate);
    const auto cell = static_cast<uint32_t>(static_cast<int32_t>(floored));
    const float fraction = coordinate - floored;
    const float smooth = fraction * fraction * (3.0f - 2.0f * fraction);
    const float first = hash01(cell ^ seed);
    const float second = hash01((cell + 1u) ^ seed);
    return first + (second - first) * smooth;
}

// Smooth two-dimensional value noise in [-1, 1].
float fireNoise(float x, float y) noexcept {
    const float ix = std::floor(x), iy = std::floor(y);
    const auto key = static_cast<uint32_t>(static_cast<int>(ix)) +
                     65537u * static_cast<uint32_t>(static_cast<int>(iy));
    const auto smooth = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = smooth(x - ix), ty = smooth(y - iy);
    const float a = hash01(key), b = hash01(key + 65537u);
    const float top = a + tx * (hash01(key + 1u) - a);
    const float bottom = b + tx * (hash01(key + 65538u) - b);
    return 2.0f * (top + ty * (bottom - top)) - 1.0f;
}

// Orthographic camera with a fixed elevation. The same depth coordinate
// clips both solid triangles and the glowing gas along each viewing ray.
struct PitPoint {
    float x, y, z;
};

struct PitRaster {
    int width, height;
    float scale;
    std::span<uint32_t> pixels;
    std::span<float> depth, heat;
    float cosine, sine;
    // Heat ignoring the solids, for pixels they only partly cover.
    std::span<float> openHeat{};
    // Pixels touched by flames, as half-open ranges.
    int heatLeft = width, heatRight = 0, heatTop = height, heatBottom = 0;

    PitPoint project(float x, float y, float z) const {
        const float across = x * cosine + z * sine;
        const float nearZ = z * cosine - x * sine;
        return {width * 0.5f + scale * across,
                height - 0.12f * scale + scale * (0.32f * nearZ - 0.9474f * y),
                scale * (0.9474f * nearZ + 0.32f * y)};
    }

    void triangle(PitPoint a, PitPoint b, PitPoint c, uint32_t rgb) {
        const float bx = b.x - a.x, by = b.y - a.y;
        const float cx = c.x - a.x, cy = c.y - a.y;
        const float area = bx * cy - by * cx;
        if (std::abs(area) < 0.001f) return;
        const float inverseArea = 1.0f / area;
        const int x0 = std::max(0, static_cast<int>(std::min({a.x, b.x, c.x})));
        const int x1 = std::min(width, 1 + static_cast<int>(std::max({a.x, b.x, c.x})));
        const int y0 = std::max(0, static_cast<int>(std::min({a.y, b.y, c.y})));
        const int y1 = std::min(height, 1 + static_cast<int>(std::max({a.y, b.y, c.y})));
        for (int y = y0; y < y1; ++y) {
            const float dy = y + 0.5f - a.y;
            // Narrow the row to the triangle, with a pixel to spare. The exact
            // coverage test below still decides every edge pixel.
            float left = static_cast<float>(x0), right = static_cast<float>(x1);
            const auto clip = [&](float slope, float value) {
                if (std::abs(slope) < 0.00001f) return;
                const float edge = a.x - 0.5f - (value + 0.0001f) / slope;
                if (slope > 0) left = std::max(left, edge - 1.0f);
                else right = std::min(right, edge + 2.0f);
            };
            const float uSlope = cy * inverseArea, uStart = -dy * cx * inverseArea;
            const float vSlope = -by * inverseArea, vStart = dy * bx * inverseArea;
            clip(uSlope, uStart);
            clip(vSlope, vStart);
            clip(-uSlope - vSlope, 1.0f - uStart - vStart);
            if (left >= right) continue;
            const int end = static_cast<int>(right);
            for (int x = static_cast<int>(left); x < end; ++x) {
                const float dx = x + 0.5f - a.x;
                const float u = (dx * cy - dy * cx) * inverseArea;
                const float v = (dy * bx - dx * by) * inverseArea;
                if (u < -0.0001f || v < -0.0001f || u + v > 1.0001f) continue;
                const float z = a.z + (b.z - a.z) * u + (c.z - a.z) * v;
                const int index = y * width + x;
                if (z > depth[index]) {
                    depth[index] = z;
                    pixels[index] = 0xff000000u | rgb;
                }
            }
        }
    }

    // Standard mode resolves the solids and their depth before adding fire.
    // High quality resolves the fully lit scene, including transparent edges.
    void resolve(const PitRaster& solids, int firstRow = 0) {
        const int start = height - solids.height / 2;
        for (int y = start + firstRow; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const int dst = y * width + x;
                const int a = 2 * ((y - start) * solids.width + x);
                const int b = a + solids.width;
                if (!depth.empty()) {
                    const float z = std::max(std::max(solids.depth[a], solids.depth[a + 1]),
                                             std::max(solids.depth[b], solids.depth[b + 1]));
                    if (z <= -1000.0f) continue;
                    depth[dst] = z * 0.5f;
                }
                const auto sum = [&](int shift) {
                    return ((solids.pixels[a] >> shift) & 0x00ff00ffu) +
                           ((solids.pixels[a + 1] >> shift) & 0x00ff00ffu) +
                           ((solids.pixels[b] >> shift) & 0x00ff00ffu) +
                           ((solids.pixels[b + 1] >> shift) & 0x00ff00ffu);
                };
                pixels[dst] = ((sum(0) >> 2) & 0x00ff00ffu) | ((sum(8) << 6) & 0xff00ff00u);
            }
        }
    }

    // Sweep a tapered cross-section along a world-space flame. At each
    // scanline, clip the glowing chord against the nearest opaque surface.
    void flameSegment(PitPoint a, PitPoint b, float r0, float r1, float heat0, float heat1) {
        if (a.y <= b.y) return;
        const int first = std::max(0, static_cast<int>(std::ceil(b.y - 0.5f)));
        const int end = std::min(height, static_cast<int>(std::ceil(a.y - 0.5f)));
        for (int y = first; y < end; ++y) {
            const float t = (a.y - (y + 0.5f)) / (a.y - b.y);
            const float cx = a.x + (b.x - a.x) * t;
            const float cz = a.z + (b.z - a.z) * t;
            const float r = scale * (r0 + (r1 - r0) * t);
            const float intensity = heat0 + (heat1 - heat0) * t;
            if (r <= 0) continue;
            const float emission = intensity / (2 * r);
            const int x0 = std::max(0, static_cast<int>(cx - r));
            const int x1 = std::min(width, static_cast<int>(cx + r) + 1);
            if (x0 >= x1) continue;
            heatLeft = std::min(heatLeft, x0);
            heatRight = std::max(heatRight, x1);
            heatTop = std::min(heatTop, y);
            heatBottom = std::max(heatBottom, y + 1);
            float* const heatRow = heat.data() + y * width;
            const float* const depthRow = depth.data() + y * width;
            for (int x = x0; x < x1; ++x) {
                const float dx = x + 0.5f - cx;
                const float half = std::sqrt(std::max(0.0f, r * r - dx * dx));
                const float visible = std::min(std::max(cz + half - depthRow[x], 0.0f), 2 * half);
                heatRow[x] += emission * visible;
            }
            if (openHeat.empty()) continue;
            float* const openRow = openHeat.data() + y * width;
            for (int x = x0; x < x1; ++x) {
                const float dx = x + 0.5f - cx;
                openRow[x] += emission * 2 * std::sqrt(std::max(0.0f, r * r - dx * dx));
            }
        }
    }

    struct Glow {
        float alpha, green, blue;
    };

    static Glow glow(float t) {
        if (t < 0.002f) return {};
        const float amber = clampUnit((t - 0.42f) * 4.0f);
        const float core = clampUnit((t - 1.25f) * 1.6f);
        return {clampUnit(t * 6.0f) * 0.62f + clampUnit(t * 1.2f) * 0.38f,
                64 + 78 * amber + 87 * core, 7 + 13 * amber + 99 * core};
    }

    // Consume the heat, leaving the buffers clear for the next frame.
    void illuminate() {
        for (int y = heatTop; y < heatBottom; ++y) {
            for (int x = heatLeft; x < heatRight; ++x) {
                const int i = y * width + x;
                const float t = heat[i];
                heat[i] = 0.0f;
                float open = t;
                if (!openHeat.empty()) {
                    open = openHeat[i];
                    openHeat[i] = 0.0f;
                }
                const uint32_t covered = pixels[i] >> 24;
                const bool edge = covered > 0 && covered < 255;
                if (t < 0.002f && (!edge || open < 0.002f)) continue;
                const Glow front = glow(t);
                // At a solid's edge the uncovered part shows the flame behind it.
                const Glow back = edge ? glow(open) : front;
                const float coverage = edge ? covered / 255.0f : 1.0f;
                const auto blend = [&](int shift, float value, float behind) {
                    const float old = static_cast<float>((pixels[i] >> shift) & 255u);
                    return static_cast<uint32_t>(
                        old + front.alpha * (coverage * value - old) +
                        (1.0f - coverage) * back.alpha * behind) << shift;
                };
                pixels[i] = blend(24, 255, 255) | blend(16, 255, 255) |
                            blend(8, front.green, back.green) |
                            blend(0, front.blue, back.blue);
            }
        }
    }
};

Point rotatedPoint(float centerX, float centerY, float axisX, float axisY,
                   float normalX, float normalY, float along, float across) noexcept {
    return {centerX + axisX * along + normalX * across,
            centerY + axisY * along + normalY * across};
}

} // namespace

CampfireEngine::CampfireEngine() {
    meteorCountdown_ = 38.0f + hash01(0x71e3a95du ^ 0xb84f2d17u) * 44.0f;
}

void CampfireEngine::setOptions(CampfireOptions options) noexcept {
    options.flameResponse = std::clamp(options.flameResponse, 0, 100);
    options.starSpeed = std::clamp(options.starSpeed, 0, 100);
    options.starBrightness = std::clamp(options.starBrightness, 0, 100);
    options.starResponse = std::clamp(options.starResponse, 0, 100);
    options.particleAmount = std::clamp(options.particleAmount, 0, 100);
    options.particleIntensity = std::clamp(options.particleIntensity, 0, 100);
    options.yawDegrees = (options.yawDegrees % 360 + 360) % 360;
    options.flameSpeed = std::clamp(options.flameSpeed, 0, 100);
    options.flameMerge = std::clamp(options.flameMerge, 0, 100);
    options.flameAmount = std::clamp(options.flameAmount, 0, 100);
    options_ = options;
}

void CampfireEngine::setSampleRate(uint32_t sampleRate) noexcept {
    if (sampleRate >= 8000 && sampleRate <= 768000) {
        sampleRate_.store(sampleRate, std::memory_order_release);
    }
}

void CampfireEngine::update(size_t sampleCount, float frameSeconds) noexcept {
    const float safeSeconds = std::isfinite(frameSeconds)
                                  ? std::clamp(frameSeconds, 1.0f / 240.0f, 1.0f / 10.0f)
                                  : 1.0f / 60.0f;
    const float frameScale = safeSeconds * 60.0f;
    const float previousBeat = beatLevel_;
    if (sampleCount > 0) {
        sampleCount_ = std::min(sampleCount, kMaxSamples);
        analyzeSamples(frameScale);
    } else {
        lowLevel_ *= std::pow(0.965f, frameScale);
        midLevel_ *= std::pow(0.955f, frameScale);
        highLevel_ *= std::pow(0.945f, frameScale);
        stereoLevel_ *= std::pow(0.96f, frameScale);
        lowAverage_ *= std::pow(0.985f, frameScale);
        beatLevel_ *= std::pow(0.84f, frameScale);
        activityLevel_ *= std::pow(0.965f, frameScale);
        signalLevel_ *= std::pow(0.80f, frameScale);
    }
    if (signalLevel_ > 0.018f) {
        quietSeconds_ = 0.0f;
    } else {
        quietSeconds_ = std::min(quietSeconds_ + safeSeconds, 3600.0f);
    }
    const float targetFireScale = quietSeconds_ >= 10.0f ? 0.34f : 1.0f;
    fireScale_ = frameFollow(fireScale_, targetFireScale, 0.16f, 0.035f, frameScale);
    time_ = std::fmod(time_ + safeSeconds, 4096.0f);
    // Integrate only the ignition clock so changing speed never skips a flame.
    const float rate = std::exp2((options_.flameSpeed - 50) / 50.0f);
    ignitionTime_ = std::fmod(ignitionTime_ + safeSeconds * rate, 4096.0f);
    const float starSpeed =
        static_cast<float>(options_.starSpeed) / 100.0f * 0.008f;
    starRotation_ = std::fmod(starRotation_ + safeSeconds * starSpeed, kPi * 2.0f);
    const float beatRise = std::max(0.0f, beatLevel_ - previousBeat);
    updateStarPulses(safeSeconds, beatRise);
    updateMeteor(safeSeconds);
    updateEmbers(safeSeconds, beatRise);
}

void CampfireEngine::reset(uint32_t ignitionSeed) noexcept {
    ignitionSeed_ = ignitionSeed;
    sampleCount_ = 0;
    lowFilter_ = 0.0f;
    midFilter_ = 0.0f;
    lowLevel_ = 0.0f;
    midLevel_ = 0.0f;
    highLevel_ = 0.0f;
    stereoLevel_ = 0.0f;
    lowAverage_ = 0.0f;
    beatLevel_ = 0.0f;
    activityLevel_ = 0.0f;
    signalLevel_ = 0.0f;
    emberSpawnAccumulator_ = 0.0f;
    quietSeconds_ = 0.0f;
    fireScale_ = 1.0f;
    time_ = 0.0f;
    ignitionTime_ = 0.0f;
    starRotation_ = 0.0f;
    meteorCountdown_ = 38.0f + hash01(0x71e3a95du ^ 0xb84f2d17u) * 44.0f;
    meteorAge_ = 0.0f;
    meteorLifetime_ = 1.0f;
    meteorStartX_ = 0.0f;
    meteorStartY_ = 0.0f;
    meteorVelocityX_ = 0.0f;
    meteorVelocityY_ = 0.0f;
    meteorActive_ = false;
    randomState_ = 0x71e3a95du;
    beatSerial_ = 0;
    meteorSerial_ = 0;
    embers_ = {};
    starPulses_ = {};
    starPulseDelays_ = {};
    starPendingPulses_ = {};
}

void CampfireEngine::analyzeSamples(float frameScale) noexcept {
    const float rate = static_cast<float>(sampleRate_.load(std::memory_order_acquire));
    const float lowCoefficient = 1.0f - std::exp(-2.0f * kPi * 170.0f / rate);
    const float midCoefficient = 1.0f - std::exp(-2.0f * kPi * 2100.0f / rate);
    double lowEnergy = 0.0;
    double midEnergy = 0.0;
    double highEnergy = 0.0;
    double sideEnergy = 0.0;
    for (size_t index = 0; index < sampleCount_; ++index) {
        const float left = finiteSample(left_[index]);
        const float right = finiteSample(right_[index]);
        const float mono = (left + right) * 0.5f;
        lowFilter_ += lowCoefficient * (mono - lowFilter_);
        midFilter_ += midCoefficient * (mono - midFilter_);
        const float low = lowFilter_;
        const float mid = midFilter_ - lowFilter_;
        const float high = mono - midFilter_;
        const float side = (left - right) * 0.5f;
        lowEnergy += static_cast<double>(low) * low;
        midEnergy += static_cast<double>(mid) * mid;
        highEnergy += static_cast<double>(high) * high;
        sideEnergy += static_cast<double>(side) * side;
    }
    const float divisor = static_cast<float>(std::max<size_t>(1, sampleCount_));
    const float lowTarget = clampUnit(std::sqrt(static_cast<float>(lowEnergy) / divisor) * 4.3f);
    const float midTarget = clampUnit(std::sqrt(static_cast<float>(midEnergy) / divisor) * 5.7f);
    const float highTarget =
        clampUnit(std::sqrt(static_cast<float>(highEnergy) / divisor) * 7.5f);
    const float sideTarget =
        clampUnit(std::sqrt(static_cast<float>(sideEnergy) / divisor) * 5.5f);
    const float previousAverage = lowAverage_;
    lowAverage_ = frameFollow(lowAverage_, lowTarget, 0.018f, 0.012f, frameScale);
    const float beatTarget = clampUnit(
        std::max(0.0f, lowTarget - previousAverage - 0.018f) * 4.8f +
        std::max(0.0f, lowTarget - lowLevel_) * 1.5f);
    beatLevel_ = frameFollow(beatLevel_, beatTarget, 0.66f, 0.095f, frameScale);
    const float activityTarget =
        clampUnit(lowTarget * 0.52f + midTarget * 0.30f + highTarget * 0.18f);
    signalLevel_ = std::max({lowTarget, midTarget, highTarget});
    activityLevel_ =
        frameFollow(activityLevel_, activityTarget, 0.14f, 0.035f, frameScale);
    lowLevel_ = frameFollow(lowLevel_, lowTarget, 0.20f, 0.045f, frameScale);
    midLevel_ = frameFollow(midLevel_, midTarget, 0.18f, 0.05f, frameScale);
    highLevel_ = frameFollow(highLevel_, highTarget, 0.16f, 0.055f, frameScale);
    stereoLevel_ = frameFollow(stereoLevel_, sideTarget, 0.16f, 0.05f, frameScale);
}

float CampfireEngine::nextRandom() noexcept {
    randomState_ ^= randomState_ << 13;
    randomState_ ^= randomState_ >> 17;
    randomState_ ^= randomState_ << 5;
    return static_cast<float>(randomState_ & 0x00ffffffu) / 16777215.0f;
}

void CampfireEngine::spawnEmber() noexcept {
    const auto found = std::find_if(embers_.begin(), embers_.end(),
                                    [](const EmberParticle& ember) {
                                        return !ember.active;
                                    });
    if (found == embers_.end()) return;
    found->age = 0.0f;
    found->lifetime = 1.35f + nextRandom() * 1.65f;
    found->origin =
        (nextRandom() - 0.5f) * (0.30f + activityLevel_ * 0.16f);
    found->drift =
        (nextRandom() - 0.5f) * (0.32f + stereoLevel_ * 0.08f);
    found->lift = 0.62f + nextRandom() * 0.58f;
    found->size = 0.72f + nextRandom() * 0.78f;
    found->phase = nextRandom() * kPi * 2.0f;
    found->heat = clampUnit(0.56f + highLevel_ * 0.30f + beatLevel_ * 0.48f);
    found->active = true;
}

void CampfireEngine::updateEmbers(float frameSeconds, float beatRise) noexcept {
    for (auto& ember : embers_) {
        if (!ember.active) continue;
        ember.age += frameSeconds;
        if (ember.age >= ember.lifetime) ember.active = false;
    }
    const float amountScale = static_cast<float>(options_.particleAmount) / 50.0f;
    const float awakeScale = 0.18f + fireScale_ * 0.82f;
    const float spawnRate = awakeScale *
        (1.8f + activityLevel_ * 5.0f + highLevel_ * 13.0f + beatLevel_ * 27.0f);
    emberSpawnAccumulator_ +=
        amountScale * (frameSeconds * spawnRate + beatRise * 11.0f);
    int spawned = 0;
    while (emberSpawnAccumulator_ >= 1.0f && spawned < 10) {
        spawnEmber();
        emberSpawnAccumulator_ -= 1.0f;
        ++spawned;
    }
    emberSpawnAccumulator_ = std::min(emberSpawnAccumulator_, 10.0f);
}

void CampfireEngine::updateStarPulses(float frameSeconds, float beatRise) noexcept {
    const float frameScale = frameSeconds * 60.0f;
    for (size_t star = 0; star < kStarCount; ++star) {
        if (starPulseDelays_[star] > 0.0f) {
            starPulseDelays_[star] -= frameSeconds;
            if (starPulseDelays_[star] <= 0.0f) {
                starPulses_[star] =
                    std::max(starPulses_[star], starPendingPulses_[star]);
                starPendingPulses_[star] = 0.0f;
            }
        } else {
            starPulses_[star] *= std::pow(0.88f, frameScale);
        }
    }
    if (beatRise < 0.045f) return;
    ++beatSerial_;
    for (size_t star = 0; star < kStarCount; ++star) {
        const auto index = static_cast<uint32_t>(star);
        const float selection =
            hash01(index * 83u + beatSerial_ * 409u + 0x7f4a7c15u);
        if (selection < 0.57f) continue;
        starPulseDelays_[star] =
            hash01(index * 113u + beatSerial_ * 271u + 17u) * 0.42f;
        starPendingPulses_[star] =
            std::max(starPendingPulses_[star],
                     clampUnit(beatLevel_ * (0.62f + selection * 0.38f)));
    }
}

void CampfireEngine::updateMeteor(float frameSeconds) noexcept {
    if (meteorActive_) {
        meteorAge_ += frameSeconds;
        if (meteorAge_ < meteorLifetime_) return;
        meteorActive_ = false;
        meteorAge_ = 0.0f;
        ++meteorSerial_;
        meteorCountdown_ =
            38.0f + hash01(meteorSerial_ * 313u + 0x4f1bbcdcu) * 44.0f;
        return;
    }

    meteorCountdown_ -= frameSeconds;
    if (meteorCountdown_ > 0.0f) return;
    meteorActive_ = true;
    meteorAge_ = 0.0f;
    meteorLifetime_ =
        0.92f + hash01(meteorSerial_ * 197u + 0x8d12e5a3u) * 0.48f;
    meteorStartX_ =
        0.04f + hash01(meteorSerial_ * 239u + 0x3b629c11u) * 0.46f;
    meteorStartY_ =
        0.06f + hash01(meteorSerial_ * 283u + 0xa174f35du) * 0.20f;
    meteorVelocityX_ =
        0.28f + hash01(meteorSerial_ * 337u + 0x672fa891u) * 0.13f;
    meteorVelocityY_ =
        0.20f + hash01(meteorSerial_ * 379u + 0xd5298e47u) * 0.11f;
}

void CampfireEngine::drawBackground(DrawList& output, float width, float height,
                                    float centerX, float baseY, float extent) const {
    const float glowScale = 0.24f + fireScale_ * 0.76f;
    output.addVerticalGradient(0.0f, 0.0f, width, height,
                               color(0x010308), color(0x0b0605));
    drawStars(output, width, height, baseY);
    output.addRadialGradientEllipse(
        centerX - extent * 0.58f, baseY - extent * 0.55f,
        extent * 1.16f, extent * 0.92f,
        color(0xff6a18, static_cast<uint8_t>(
                              (21.0f + lowLevel_ * 11.0f) * glowScale)),
        color(0x120503, 0));
    drawMeteor(output, width, std::min(baseY * 0.82f, height * 0.72f));
}

void CampfireEngine::drawStars(DrawList& output, float width, float height,
                               float baseY) const {
    const float scale = std::clamp(std::min(width, height) / 820.0f, 0.65f, 1.55f);
    const float skyHeight = std::min(baseY * 0.82f, height * 0.72f);
    const float speedSetting = static_cast<float>(options_.starSpeed) / 100.0f;
    const float brightnessSetting =
        static_cast<float>(options_.starBrightness) / 100.0f;
    const float responseSetting =
        static_cast<float>(options_.starResponse) / 100.0f;
    const float poleX = width * 0.70f;
    const float poleY = skyHeight * 1.16f;
    constexpr float ellipseScale = 0.58f;
    const float angularSpeed = speedSetting * 0.008f;
    const auto rotateFromInitial = [&](float initialX, float initialY,
                                       float angle) {
        const float dx = initialX - poleX;
        const float dy = (initialY - poleY) / ellipseScale;
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        return Point{poleX + dx * cosine - dy * sine,
                     poleY + (dx * sine + dy * cosine) * ellipseScale};
    };
    // Stars orbit a pole below the sky; without a per-star phase offset they all
    // share the same rotation angle and sweep past the horizon as one clump,
    // leaving the sky visibly empty while that clump glows near the ground.
    // Randomizing each star's phase keeps a steady number visible at all times.
    // The horizon fade then hides whatever's left below the fire line instead of
    // letting it glow on the ground.
    const float horizonY = skyHeight;
    const float fadeBand = std::max(1.0f, skyHeight * 0.08f);
    const auto horizonFade = [&](float y) {
        if (y >= horizonY) return 0.0f;
        if (y <= horizonY - fadeBand) return 1.0f;
        return (horizonY - y) / fadeBand;
    };
    for (uint32_t star = 0; star < static_cast<uint32_t>(kStarCount); ++star) {
        const float depth = hash01(star * 47u + 3u);
        const float initialX =
            width * (0.025f + hash01(star * 71u + 13u) * 0.95f);
        const float initialY =
            skyHeight * (0.035f + hash01(star * 97u + 31u) * 0.88f);
        const float phaseOffset = hash01(star * 151u + 61u) * kPi * 2.0f;
        const auto positionAt = [&](float secondsFromNow) {
            return rotateFromInitial(
                initialX, initialY,
                starRotation_ + phaseOffset + secondsFromNow * angularSpeed);
        };
        const Point position = positionAt(0.0f);
        const float horizonAlpha = horizonFade(position.y);
        if (horizonAlpha <= 0.0f) continue;
        const float naturalTwinkle =
            0.72f + 0.26f * std::sin(time_ * (0.48f + depth * 0.82f) +
                                     hash01(star * 19u + 7u) * kPi * 2.0f);
        const float responsePulse =
            starPulses_[star] * responseSetting;
        const float brightness =
            clampUnit(naturalTwinkle + responsePulse * 0.88f);
        const float radius = scale * (0.45f + depth * 0.95f) *
                             (1.0f + responsePulse * 0.38f);
        const float starAlpha = std::clamp(
            ((42.0f + brightnessSetting * 178.0f) * brightness +
                responsePulse * 95.0f) *
                horizonAlpha,
            0.0f, 255.0f);
        constexpr int trailSegments = 5;
        const float trailSeconds = 3.0f + speedSetting * 5.5f;
        Point previous = positionAt(-trailSeconds);
        for (int segment = 0; segment < trailSegments; ++segment) {
            const float progress =
                static_cast<float>(segment + 1) / trailSegments;
            const Point current =
                positionAt(-trailSeconds * (1.0f - progress));
            const float trailFade = horizonFade(current.y);
            if (trailFade > 0.0f) {
                const float trailAlpha =
                    starAlpha * (0.10f + progress * progress * 0.38f) * trailFade;
                output.addLine(previous.x, previous.y, current.x, current.y,
                               color(0xa9caff, static_cast<uint8_t>(trailAlpha)),
                               std::max(0.45f, radius * (0.34f + progress * 0.12f)), true);
            }
            previous = current;
        }
        output.addFillEllipse(
            position.x - radius * 2.8f, position.y - radius * 2.8f,
            radius * 5.6f, radius * 5.6f,
            color(0x9fc8ff,
                  static_cast<uint8_t>(starAlpha * (0.10f + responsePulse * 0.08f))));
        const uint32_t tint = depth > 0.78f ? 0xffe4bd : 0xd8e9ff;
        output.addFillEllipse(
            position.x - radius * 0.52f, position.y - radius * 0.52f,
            radius * 1.04f, radius * 1.04f,
            color(tint, static_cast<uint8_t>(starAlpha)));
    }
}

void CampfireEngine::drawMeteor(DrawList& output, float width,
                                float skyHeight) const {
    if (!meteorActive_ || meteorLifetime_ <= 0.0f) return;
    const float progress = clampUnit(meteorAge_ / meteorLifetime_);
    const float visibility =
        std::sin(progress * kPi) * (0.76f + 0.24f * (1.0f - progress));
    const float scale =
        std::clamp(std::min(width, skyHeight) / 760.0f, 0.72f, 1.65f);
    constexpr int segments = 8;
    const float trailSeconds = std::min(meteorAge_, 0.46f);
    Point previous{
        (meteorStartX_ + meteorVelocityX_ * (meteorAge_ - trailSeconds)) * width,
        (meteorStartY_ + meteorVelocityY_ * (meteorAge_ - trailSeconds)) * skyHeight,
    };
    for (int segment = 0; segment < segments; ++segment) {
        const float fraction = static_cast<float>(segment + 1) / segments;
        const float sampleAge = meteorAge_ - trailSeconds * (1.0f - fraction);
        const Point current{
            (meteorStartX_ + meteorVelocityX_ * sampleAge) * width,
            (meteorStartY_ + meteorVelocityY_ * sampleAge) * skyHeight,
        };
        const float alpha =
            visibility * (16.0f + fraction * fraction * 205.0f);
        output.addLine(previous.x, previous.y, current.x, current.y,
                       color(fraction > 0.72f ? 0xfff4cf : 0xb8d4ff,
                             static_cast<uint8_t>(alpha)),
                       scale * (0.55f + fraction * 1.10f), true);
        previous = current;
    }
    const float headRadius = scale * (1.15f + visibility * 0.75f);
    output.addFillEllipse(
        previous.x - headRadius * 2.4f, previous.y - headRadius * 2.4f,
        headRadius * 4.8f, headRadius * 4.8f,
        color(0xc9ddff, static_cast<uint8_t>(visibility * 52.0f)));
    output.addFillEllipse(
        previous.x - headRadius * 0.55f, previous.y - headRadius * 0.55f,
        headRadius * 1.10f, headRadius * 1.10f,
        color(0xfff8dc, static_cast<uint8_t>(visibility * 245.0f)));
}

void CampfireEngine::drawSmoke(DrawList& output, float centerX, float baseY,
                               float flameHeight, float extent) const {
    for (uint32_t puff = 0; puff < 7; ++puff) {
        const float seed = hash01(puff * 37u + 11u);
        const float life = cycle(seed + time_ * (0.035f + hash01(puff + 91u) * 0.018f));
        const float spread = extent * (0.015f + life * 0.12f);
        const float drift = std::sin(time_ * (0.34f + seed * 0.2f) + seed * 19.0f) *
                            extent * (0.025f + life * 0.07f);
        const float x = centerX + drift + (seed - 0.5f) * extent * 0.10f;
        const float y = baseY - flameHeight * (0.58f + life * 0.95f);
        const float diameter = spread * (1.25f + hash01(puff + 3u));
        const float fade = std::sin(life * kPi);
        output.addRadialGradientEllipse(
            x - diameter, y - diameter * 0.55f, diameter * 2.0f, diameter * 1.1f,
            color(0x6e5548, static_cast<uint8_t>(fade * (8.0f + midLevel_ * 5.0f))),
            color(0x221b19, 0));
    }
}

void CampfireEngine::drawFirePit(DrawList& output, float centerX, float baseY,
                                    float flameHeight, float extent) {
    const float yaw = options_.yawDegrees * (kPi / 180.0f);
    const float light = fireScale_ * (0.72f + 0.24f * smoothNoise(time_ * 5.0f, 73u)
                                      + 0.10f * beatLevel_);
    const float height = flameHeight / extent * fireScale_ * flameIntensity();
    output.addRadialGradientEllipse(centerX - extent * 0.32f, baseY - extent * 0.10f,
                                    extent * 0.64f, extent * 0.22f,
                                    color(0xe7490a, static_cast<uint8_t>(210 * light)),
                                    color(0x731b07, 0));
    output.addRadialGradientEllipse(centerX - extent * 0.24f, baseY - extent * height * 0.82f,
                                    extent * 0.48f, extent * height * 1.22f,
                                    color(0xff8a12, 92), color(0x742104, 0));

    // Match the client pixel grid, including fractional pit bounds. Bound
    // allocations for oversized off-screen requests (up to an 8K display).
    const float scale = std::min(extent, 4320.0f);
    const int cols = static_cast<int>(std::ceil(scale * 0.28f)) * 2;
    const int rows = static_cast<int>(std::ceil(scale * 0.76f));
    const float ratio = extent / scale;
    auto pixels = output.addBitmap(std::round(centerX - cols * ratio * 0.5f),
                                   std::round(baseY - (rows - scale * 0.12f) * ratio),
                                   cols * ratio, rows * ratio, cols, rows);
    const bool high = options_.highQuality;
    depth_.assign(high ? 0 : pixels.size(), -1000.0f);
    PitRaster frame{cols, rows, scale, pixels, depth_, {}, std::cos(yaw), std::sin(yaw)};
    const int pitRows = static_cast<int>(std::ceil(scale * 0.30f));
    const int solidRows = 2 * (high ? rows : pitRows);
    solidPixels_.assign(2 * cols * solidRows, 0u);
    solidDepth_.assign(solidPixels_.size(), -1000.0f);
    PitRaster pit{2 * cols, solidRows, scale * 2, solidPixels_, solidDepth_, {},
                  frame.cosine, frame.sine};
    const auto shade = [light](uint32_t base, float strength) {
        const float f = light * clampUnit(strength);
        return base + (static_cast<uint32_t>(f * 190) << 16) +
               (static_cast<uint32_t>(f * f * 110) << 8) + static_cast<uint32_t>(f * 23);
    };

    // One loose ring of stones. A broad, tilted top meets rounded shoulders.
    constexpr uint32_t stoneCount = 18;
    for (uint32_t i = 0; i < stoneCount; ++i) {
        const float angle = (i + 0.5f) * 2.0f * kPi / stoneCount;
        const float s = std::sin(angle), c = std::cos(angle);
        const float radius = 0.19f + hash01(i + 47u) * 0.022f;
        const float w = 0.030f + hash01(i + 17u) * 0.015f;
        const float thickness = 0.025f + hash01(i + 63u) * 0.012f;
        const float h = 0.021f + hash01(i + 31u) * 0.024f;
        const float tilt = 0.32f * (hash01(i + 76u) - 0.5f);
        const float crown = 0.42f + hash01(i + 53u) * 0.25f;
        const auto rock = [&](float x, float y, float z) {
            return pit.project((radius + z) * s + x * c, y, (radius + z) * c - x * s);
        };
        const int sides = 7 + static_cast<int>(i % 3);
        std::array<PitPoint, 9> foot{}, shoulder{}, top{};
        for (int j = 0; j < sides; ++j) {
            const float a = 2.0f * kPi * j / sides + i;
            const float r = 0.86f + 0.22f * hash01(73u * i + j);
            const float x = r * w * std::cos(a), z = r * thickness * std::sin(a);
            foot[j] = rock(x * 0.78f, 0, z * 0.78f);
            shoulder[j] = rock(x, h * (0.39f + 0.23f * hash01(i * 41u + j)), z);
            top[j] = rock(x * crown, h * (0.91f + tilt * x / w), z * crown);
        }
        const uint32_t base = i % 3 == 0 ? 0x211a1d : 0x16141a;
        const auto cap = shade(base, 0.48f + 0.24f * hash01(i + 51u));
        for (int j = 0; j < sides; ++j) {
            const int next = (j + 1) % sides;
            const float facing = -std::sin(2.0f * kPi * (j + 0.5f) / sides + i);
            if (j > 0 && next != 0) pit.triangle(top[0], top[j], top[next], cap);
            pit.triangle(top[j], top[next], shoulder[j], shade(base, 0.38f + 0.40f * facing));
            pit.triangle(shoulder[j], shoulder[next], top[next], shade(base, 0.32f + 0.43f * facing));
            pit.triangle(shoulder[j], shoulder[next], foot[j], shade(base, 0.09f + 0.61f * facing));
            pit.triangle(foot[j], foot[next], shoulder[next], shade(base, 0.04f + 0.50f * facing));
        }
    }

    // The cut ends and bark share vertices so the logs stay solid from behind.
    const auto log = [&](float x, float z, float rise) {
        const float r = std::sqrt(x * x + z * z);
        const auto edge = [&](int j, float t) {
            const float a = (j % 6) * kPi / 3.0f;
            const float side = 0.022f * std::cos(a) / r;
            const float length = 1.0f - t * 1.04f;
            return pit.project(x * length + side * z,
                               0.020f + rise * t + 0.022f * std::sin(a),
                               z * length - side * x);
        };
        for (int j = 0; j < 6; ++j) {
            const auto a = edge(j, 0), b = edge(j + 1, 0);
            const auto d = edge(j, 1), e = edge(j + 1, 1);
            const float warm = 0.46f + 0.32f * std::sin((j + 0.5f) * kPi / 3.0f);
            pit.triangle(a, b, d, shade(0x23100e, warm * 0.7f));
            pit.triangle(d, b, e, shade(0x30130c, warm));
            pit.triangle(a, b, edge(0, 0), 0x27120e);
            pit.triangle(d, e, edge(0, 1), shade(0x371407, 0.89f));
        }
    };
    log(-0.13f, -0.08f, 0.095f);
    log(0.14f, -0.06f, 0.13f);
    log(0.137f, 0.067f, 0.061f);
    log(-0.115f, 0.109f, 0.112f);

    // Stagger ignition over the fuel bed. Re-seed only at zero intensity
    // so a dying patch never jumps to its next location while visible.
    struct Patch {
        float x, z, radius, heat;
    };
    const auto ignition = [&](uint32_t id, float rate) {
        const float phase = (time_ + 1.0f) * rate + hash01(id);
        const auto seed = id * 7919u + static_cast<uint32_t>(phase) * 17u;
        const float delay = 0.17f * hash01(seed + 5u);
        const float duration = 0.64f + 0.19f * hash01(seed + 6u);
        const float age = clampUnit((cycle(phase) - delay) / duration);
        const float life = age < 1.0f ? std::sin(kPi * age) : 0.0f;
        return Patch{(hash01(seed + 1u) - 0.5f) * 0.218f,
                     (hash01(seed + 2u) - 0.5f) * 0.17f,
                     0.018f + 0.020f * hash01(seed + 3u),
                     life * life * (0.55f + 0.65f * hash01(seed + 4u))};
    };
    for (uint32_t i = 0; i < 24; ++i) {
        const auto spark = ignition(i + 251u, 0.39f + 0.83f * hash01(i + 9u));
        const float x = spark.x * 1.19f, z = spark.z * 1.45f;
        const float size = spark.radius * (0.31f * spark.heat);
        const auto a = pit.project(x - size, 0.003f, z);
        const auto b = pit.project(x, 0.006f, z - size);
        const auto c = pit.project(x + size, 0.003f, z);
        const auto d = pit.project(x, 0, z + size);
        const uint32_t coal = shade(0x392611, spark.heat * 1.35f);
        pit.triangle(a, b, c, coal);
        pit.triangle(c, d, a, coal);
    }

    if (!high) frame.resolve(pit);
    auto& flames = high ? pit : frame;
    heat_.resize(flames.pixels.size());
    flames.heat = heat_;
    if (!high) {
        openHeat_.resize(flames.pixels.size());
        flames.openHeat = openHeat_;
    }

    // Each site has its own clock. Pick a new position only while dark,
    // and let the last hot part rise clear of the fuel as the source dies.
    const auto ease = [](float t) {
        t = clampUnit(t);
        return t * t * (3.0f - 2.0f * t);
    };
    const int segments = high ? 72 : 18;
    // Overlapping short tongues sustain the fuel bed during lulls. Their
    // roots stay close enough to cover the centre from every camera angle.
    for (uint32_t i = 0; i < 3; ++i) {
        const auto seed = ignitionSeed_ + 127u * i;
        const float pulse = smoothNoise(ignitionTime_ * 2.1f, seed + 39u);
        const float angle = i * (2.0f * kPi / 3) + smoothNoise(ignitionTime_, seed);
        const float reach = height * (0.17f + 0.20f * pulse);
        const float width = (0.048f + 0.017f * pulse) * (0.73f + 0.27f * fireScale_);
        PitPoint previous{};
        float lastWidth = 0, lastHeat = 0;
        for (int j = 0; j <= segments; ++j) {
            const float t = static_cast<float>(j) / segments;
            const float flow = t * 1.6f - time_ * 2.8f;
            const float spread = 0.018f + t * 0.018f;
            const float x = spread * std::cos(angle) + t * 0.022f * fireNoise(static_cast<float>(i), flow);
            const float z = spread * std::sin(angle) + t * 0.022f * fireNoise(i + 7.0f, flow);
            const auto center = flames.project(x, -0.013f + (reach + 0.013f) * t, z);
            const float radius = width * std::pow(1.0f - t, 0.67f) *
                                 (0.85f + 0.25f * smoothNoise(flow, seed + 3u)) *
                                 (0.52f + 0.48f * ease(t * 5.0f));
            const float power = (0.25f + 0.12f * pulse) * (1.0f - 0.52f * t) * ease(t * 6.0f);
            if (j > 0) flames.flameSegment(previous, center, lastWidth, radius, lastHeat, power);
            previous = center;
            lastWidth = radius;
            lastHeat = power;
        }
    }

    // Keep the original nine ignition clocks stable when adding outer flames.
    const auto sites = static_cast<uint32_t>(options_.flameAmount <= 50
        ? 4 + options_.flameAmount / 10 : 9 + (options_.flameAmount - 50) / 5);
    for (uint32_t i = 0; i < sites; ++i) {
        const auto site = ignitionSeed_ + (i + 1) * 7919u;
        const float rate = 0.48f + 0.34f * hash01(ignitionSeed_ + 91u + i);
        const float phase = ignitionTime_ * rate + (i + 0.5f) / 9;
        const auto generation = static_cast<uint32_t>(phase);
        const auto seed = site + 31u * generation;
        const float age = cycle(phase) / (0.79f + 0.20f * hash01(seed));
        if (age >= 1) continue;
        // Offset successive births by a golden angle plus jitter so a site
        // cannot repeatedly light the same small patch of wood.
        const float angle = 2 * kPi * hash01(site + 17u) + generation * 2.399963f +
                            (hash01(seed + 1) - 0.5f) * 1.80f;
        const float distance = i < 9 ? 0.018f + 0.102f * hash01(seed + 2)
                                     : 0.066f + 0.069f * hash01(seed + 2);
        const float x = std::cos(angle) * distance;
        const float z = std::sin(angle) * distance;
        const float grow = ease(age / (0.19f + 0.21f * hash01(seed + 3)));
        const float fade = ease((age - 0.65f) / 0.35f);
        const float pulse = smoothNoise(time_ * 2.5f, seed + 4);
        const float strength = (0.83f + 0.24f * pulse) * grow * (1.0f - fade);
        const float reach = height * (1.10f - 2.6f * distance) * (0.83f + 0.24f * pulse) *
                            grow * (1.0f - 0.62f * fade);
        const float width = (0.064f - 0.26f * distance) * (0.54f + 0.46f * fireScale_) *
                            (0.57f + 0.47f * strength);
        const float base = 0.008f + height * 0.19f * fade * fade;

        // A neighbouring ignition starts later. Its top catches the local
        // updraft progressively until both tips follow the same 3D path.
        const float offset = angle + (hash01(seed + 5) < 0.5f ? -1.0f : 1.0f) *
                                       (1.65f + hash01(seed + 6));
        const float spacing = 0.064f + 0.035f * hash01(seed + 7);
        const float start = 0.07f + 0.29f * hash01(seed + 8);
        const float progress = (age - start) / (0.38f + 0.30f * hash01(seed + 9));
        const float catchUp = 0.12f + 0.48f * hash01(seed + 10);
        // Below the midpoint limit convergence. Above it, join earlier
        // and extend the shared path farther down the two flames.
        const float attraction = options_.flameMerge / 50.0f;
        const float extra = std::max(0.0f, attraction - 1.0f);
        const float duration = 0.26f + 0.30f * hash01(seed + 11);
        const float merge = clampUnit(attraction) * ease((progress - catchUp + extra * 0.36f) / duration);
        const float branch = ease(progress * 3.0f) * ease((1.0f - progress) * 3.4f);
        const float branchReach = 0.42f + 0.46f * hash01(seed + 12);
        const float offsetX = std::cos(offset), offsetZ = std::sin(offset);
        for (bool neighbour : {false, true}) {
            const float powerScale = strength * (neighbour ? branch : 1.0f);
            if (powerScale < 0.01f) continue;
            const float length = neighbour
                ? ease(progress * 2.75f) * (branchReach + (1.0f - branchReach) * merge)
                : 1.0f;
            PitPoint previous{};
            float lastWidth = 0, lastHeat = 0;
            for (int j = 0; j <= segments; ++j) {
                const float t = static_cast<float>(j) / segments;
                const float u = t * length;
                const float h = reach * u * (0.86f + 0.14f * u);
                const float flow = h / height * 3.7f - time_ * 3.2f;
                const float separation = neighbour ? spacing * (1.0f - merge * ease(t * (1.65f + extra * 1.4f))) : 0;
                const float px = x + offsetX * separation;
                const float pz = z + offsetZ * separation;
                const float bend = fireNoise(px * 12.0f + pz * 6.0f, flow);
                const float twist = fireNoise(pz * 12.0f - px * 6.0f + 8.2f, flow);
                const float eddy = smoothNoise(flow * 2.15f, seed + 307u) - 0.5f;
                const float drift = width * ease(u) * grow * fireScale_;
                const float pull = 1.0f - 0.32f * u;
                const auto center = flames.project(px * pull + drift * (bend + eddy * 0.53f),
                                                  base + h, pz * pull + drift * (twist - eddy * 0.46f));
                const float ripple = smoothNoise(flow * 1.6f, seed + 719u) - 0.5f;
                const float radius = width * (1.0f - 0.76f * fade) * std::pow(1.0f - t, 0.67f) *
                                     (0.90f + 0.38f * ripple + 0.15f * eddy) *
                                     clampUnit(0.50f + t * 5.5f) * (neighbour ? 0.71f : 1.0f);
                const float power = (0.73f - 0.44f * t) * powerScale * clampUnit(t * 12.0f);
                if (j > 0) flames.flameSegment(previous, center, lastWidth, radius, lastHeat, power);
                previous = center;
                lastWidth = radius;
                lastHeat = power;
            }
        }
    }

    flames.illuminate();
    // Rows above both the pit and the flames are still transparent.
    if (high) frame.resolve(pit, std::min(rows - pitRows, pit.heatTop / 2));
}

float CampfireEngine::flameIntensity() const noexcept {
    const float responseScale =
        static_cast<float>(options_.flameResponse) / 80.0f;
    return 1.0f + (lowLevel_ * 0.12f + midLevel_ * 0.04f + beatLevel_ * 0.22f) *
                      responseScale;
}

void CampfireEngine::drawEmbers(DrawList& output, float centerX, float baseY,
                                float flameHeight, float extent) const {
    const float yaw = options_.yawDegrees * kPi / 180.0f;
    const float intensityScale =
        0.25f + static_cast<float>(options_.particleIntensity) / 100.0f * 1.50f;
    for (const auto& ember : embers_) {
        if (!ember.active || ember.lifetime <= 0.0f) continue;
        const float life = clampUnit(ember.age / ember.lifetime);
        const float ignition = std::min(1.0f, life * 10.0f);
        const float fade = std::pow(std::max(0.0f, 1.0f - life), 0.62f);
        const float wave =
            std::sin(ember.phase + life * 8.0f) * 0.018f * life;
        const float horizontal = ember.origin + ember.drift * life + wave;
        const float depth = std::sin(ember.phase) * (0.06f + life * 0.08f);
        const float x = centerX + (horizontal * std::cos(yaw) + depth * std::sin(yaw)) * extent;
        const float y = baseY - flameHeight * (0.10f + ember.lift * life) +
                        (depth * std::cos(yaw) - horizontal * std::sin(yaw)) * extent * 0.32f;
        const float size = extent * 0.0031f * ember.size *
                           (0.72f + intensityScale * 0.28f) *
                           (1.0f + beatLevel_ * 0.10f);
        const float brightness =
            std::clamp(ignition * fade * (105.0f + ember.heat * 145.0f) *
                           intensityScale,
                       0.0f, 255.0f);
        const float previousX =
            x - (ember.drift + std::cos(ember.phase + life * 8.0f) * 0.018f) *
                    extent * 0.026f * std::cos(yaw);
        const float trailLength =
            size * (2.6f + ember.heat * 2.8f) * (0.72f + intensityScale * 0.28f);
        output.addLine(previousX, y + trailLength, x, y,
                       color(0xff7a17, static_cast<uint8_t>(brightness * 0.32f)),
                       std::max(0.65f, size * 0.38f), true);
        output.addFillEllipse(
            x - size * 1.5f, y - size * 1.9f, size * 3.0f, size * 3.8f,
            color(0xff6d15, static_cast<uint8_t>(brightness * 0.13f)));
        output.addFillEllipse(
            x - size * 0.36f, y - size * 0.78f, size * 0.72f, size * 1.56f,
            color(ember.heat > 0.78f ? 0xfff1ad : 0xffb12c,
                  static_cast<uint8_t>(brightness)));
    }
}

void CampfireEngine::buildFrame(float width, float height, DrawList& output) {
    output.reset();
    if (!std::isfinite(width) || !std::isfinite(height) ||
        width <= 0.0f || height <= 0.0f) {
        return;
    }
    const float extent = std::min(width, height);
    const float centerX = width * 0.5f;
    const float baseY = height * 0.76f;
    // Flames and embers rise from the fuel bed inside the stone ring, a little
    // below the background glow anchor.
    const float flameBaseY = baseY + extent * 0.05f;
    const float flameHeight = extent * 0.39f;
    drawBackground(output, width, height, centerX, baseY, extent);
    drawSmoke(output, centerX, flameBaseY, flameHeight * fireScale_, extent);
    drawFirePit(output, centerX, flameBaseY, flameHeight, extent);
    drawEmbers(output, centerX, flameBaseY, flameHeight, extent);
}

CampfireFrameInfo CampfireEngine::frameInfo() const noexcept {
    const float particleActivity =
        clampUnit(activityLevel_ * 0.35f + highLevel_ * 0.45f + beatLevel_ * 0.65f);
    return {lowLevel_, midLevel_, highLevel_, stereoLevel_, beatLevel_,
            particleActivity, flameIntensity(),
            fireScale_, quietSeconds_,
            meteorActive_ && meteorLifetime_ > 0.0f
                ? std::sin(clampUnit(meteorAge_ / meteorLifetime_) * kPi)
                : 0.0f};
}

} // namespace vizrack::builtin
