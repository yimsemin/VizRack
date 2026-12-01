#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vizrack {

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // Intentional cache-line padding around producer/consumer indices.
#endif
class StereoFrameRing {
public:
    struct AudioBatch {
        size_t count{};
        uint32_t sampleRate{};
        bool discontinuous{};
    };

    explicit StereoFrameRing(size_t capacityFrames);

    // Producer only. Even a same-rate reconnect starts a new stream.
    void beginStream(uint32_t sampleRate) noexcept;
    size_t pushInterleaved(const float* stereo, size_t frames) noexcept;
    size_t popPlanar(float* left, float* right, size_t maxFrames) noexcept;
    // Consumer only. Keep the latest bounded, contiguous suffix of the ring.
    AudioBatch popLatestPlanar(float* left, float* right, size_t maxFrames) noexcept;
    size_t available() const noexcept;
    size_t capacity() const noexcept { return capacityFrames_; }
    uint64_t droppedFrames() const noexcept { return dropped_.load(std::memory_order_relaxed); }
    void discardOlderThan(size_t framesToKeep) noexcept;

private:
    struct Frame {
        float left{};
        float right{};
        uint64_t inputIndex{};
        uint32_t sampleRate{};
    };

    static size_t nextPowerOfTwo(size_t value);

    size_t capacityFrames_{};
    size_t mask_{};
    std::vector<Frame> frames_;
    alignas(64) std::atomic<uint64_t> write_{0};
    alignas(64) std::atomic<uint64_t> read_{0};
    std::atomic<uint64_t> dropped_{0};
    uint64_t nextInputIndex_{};
    uint64_t nextExpectedIndex_{};
    uint32_t sampleRate_{48000};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace vizrack
