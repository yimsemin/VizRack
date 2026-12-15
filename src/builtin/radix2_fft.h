#pragma once

#include <cstddef>
#include <span>

namespace vizrack::builtin {

// In-place forward FFT. Input is in bit-reversed order and the twiddles
// contain size/2 samples of exp(-2 pi i k / size) for a power-of-two size.
inline void radix2Fft(std::span<float> real, std::span<float> imag,
                      std::span<const float> cosine, std::span<const float> sine) noexcept {
    const std::size_t size = real.size();
    for (std::size_t span = 2; span <= size; span *= 2) {
        const std::size_t half = span / 2;
        const std::size_t step = size / span;
        for (std::size_t base = 0; base < size; base += span) {
            for (std::size_t j = 0; j < half; ++j) {
                const std::size_t a = base + j;
                const std::size_t b = a + half;
                const float c = cosine[j * step];
                const float s = sine[j * step];
                const float re = real[b] * c - imag[b] * s;
                const float im = real[b] * s + imag[b] * c;
                real[b] = real[a] - re;
                imag[b] = imag[a] - im;
                real[a] += re;
                imag[a] += im;
            }
        }
    }
}

} // namespace vizrack::builtin
