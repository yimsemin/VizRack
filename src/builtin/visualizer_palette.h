#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace vizrack::builtin {

struct VisualizerPalette {
    std::string_view name;
    uint32_t top{};
    uint32_t bottom{};
    uint32_t primary{};
    uint32_t secondary{};
    uint32_t tertiary{};
};

enum class PaletteId { hatsuneMiku, aurora, sunset, ocean, mono, ember, steelBlue, neon, icefield, count };

inline constexpr int kVisualizerPaletteCount = static_cast<int>(PaletteId::count);
inline constexpr std::array<VisualizerPalette, kVisualizerPaletteCount> kVisualizerPalettes{{
    {"HATSUNE MIKU", 0x060d18, 0x0c0519, 0x3aecd6, 0x6976ff, 0xf64daf},
    {"AURORA",      0x031713, 0x071126, 0x59f19b, 0x37b9ff, 0xb66cff},
    {"SUNSET",      0x210810, 0x10091f, 0xff5d73, 0xffa45b, 0xb36cff},
    {"OCEAN",       0x031522, 0x02080f, 0x35d7ff, 0x3176ff, 0x4ff0c8},
    {"MONO",        0x1f1f1f, 0x0a0a0a, 0xf5f5f5, 0xb2b2b2, 0x6b6b6b},
    {"EMBER",       0x1c0702, 0x080302, 0xffc04d, 0xff633d, 0xd83250},
    {"STEEL BLUE",  0x101725, 0x05070c, 0x9fc4ff, 0x59668a, 0xe6edf7},
    {"NEON",        0x1c0b33, 0x0a0414, 0x4bf5ff, 0x6b3bcf, 0xff5cb2},
    {"ICEFIELD",    0x0f2740, 0x040a12, 0xd0ecff, 0x40709e, 0x82d6ff},
}};

constexpr const VisualizerPalette& visualizerPalette(PaletteId id) noexcept {
    return kVisualizerPalettes[static_cast<std::size_t>(id)];
}

} // namespace vizrack::builtin
