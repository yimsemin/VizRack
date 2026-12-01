#include "core/audio_ring.h"

#include <algorithm>

namespace vizrack {

size_t StereoFrameRing::nextPowerOfTwo(size_t value) {
    size_t result = 1;
    while (result < value) {
        result <<= 1;
    }
    return result;
}

StereoFrameRing::StereoFrameRing(size_t capacityFrames)
    : capacityFrames_(nextPowerOfTwo(std::max<size_t>(capacityFrames, 2))),
      mask_(capacityFrames_ - 1),
      frames_(capacityFrames_) {}

void StereoFrameRing::beginStream(uint32_t sampleRate) noexcept {
    ++nextInputIndex_;
    sampleRate_ = sampleRate;
}

size_t StereoFrameRing::pushInterleaved(const float* stereo, size_t frames) noexcept {
    if (!stereo || frames == 0) {
        return 0;
    }
    const uint64_t write = write_.load(std::memory_order_relaxed);
    const uint64_t read = read_.load(std::memory_order_acquire);
    const size_t free = capacityFrames_ - static_cast<size_t>(write - read);
    const size_t accepted = std::min(frames, free);
    for (size_t i = 0; i < accepted; ++i) {
        auto& frame = frames_[static_cast<size_t>((write + i) & mask_)];
        frame = {stereo[i * 2], stereo[i * 2 + 1], nextInputIndex_ + i, sampleRate_};
    }
    nextInputIndex_ += frames;
    write_.store(write + accepted, std::memory_order_release);
    dropped_.fetch_add(frames - accepted, std::memory_order_relaxed);
    return accepted;
}

size_t StereoFrameRing::popPlanar(float* left, float* right, size_t maxFrames) noexcept {
    if (!left || !right || maxFrames == 0) {
        return 0;
    }
    const uint64_t read = read_.load(std::memory_order_relaxed);
    const uint64_t write = write_.load(std::memory_order_acquire);
    const size_t count = std::min(maxFrames, static_cast<size_t>(write - read));
    for (size_t i = 0; i < count; ++i) {
        const auto& frame = frames_[static_cast<size_t>((read + i) & mask_)];
        left[i] = frame.left;
        right[i] = frame.right;
    }
    read_.store(read + count, std::memory_order_release);
    return count;
}

StereoFrameRing::AudioBatch StereoFrameRing::popLatestPlanar(float* left, float* right,
                                                            size_t maxFrames) noexcept {
    if (!left || !right || maxFrames == 0) return {};
    const uint64_t read = read_.load(std::memory_order_relaxed);
    const uint64_t write = write_.load(std::memory_order_acquire);
    if (read == write) return {};

    const uint64_t earliest = write - std::min<uint64_t>(write - read, maxFrames);
    const auto& last = frames_[static_cast<size_t>((write - 1) & mask_)];
    uint64_t start = write - 1;
    uint64_t firstIndex = last.inputIndex;
    while (start > earliest) {
        const auto& preceding = frames_[static_cast<size_t>((start - 1) & mask_)];
        if (preceding.inputIndex + 1 != firstIndex) break;
        firstIndex = preceding.inputIndex;
        --start;
    }
    const AudioBatch result{static_cast<size_t>(write - start), last.sampleRate,
                            start != read || firstIndex != nextExpectedIndex_};
    for (size_t i = 0; i < result.count; ++i) {
        const auto& frame = frames_[static_cast<size_t>((start + i) & mask_)];
        left[i] = frame.left;
        right[i] = frame.right;
    }
    nextExpectedIndex_ = last.inputIndex + 1;
    dropped_.fetch_add(start - read, std::memory_order_relaxed);
    read_.store(write, std::memory_order_release);
    return result;
}

size_t StereoFrameRing::available() const noexcept {
    const uint64_t write = write_.load(std::memory_order_acquire);
    const uint64_t read = read_.load(std::memory_order_acquire);
    return static_cast<size_t>(write - read);
}

void StereoFrameRing::discardOlderThan(size_t framesToKeep) noexcept {
    const uint64_t write = write_.load(std::memory_order_acquire);
    const uint64_t read = read_.load(std::memory_order_relaxed);
    const uint64_t count = write - read;
    if (count > framesToKeep) {
        const uint64_t discard = count - framesToKeep;
        read_.store(read + discard, std::memory_order_release);
        dropped_.fetch_add(discard, std::memory_order_relaxed);
    }
}

} // namespace vizrack
