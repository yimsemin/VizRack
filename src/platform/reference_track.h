#pragma once

#include "builtin/cumulative_spectrum_engine.h"

#include <filesystem>
#include <stop_token>

namespace vizrack {

enum class ReferenceTrackStatus { loaded, unavailable, unreadable, noSpectrum, cancelled };

struct ReferenceTrackResult {
    ReferenceTrackStatus status{ReferenceTrackStatus::unreadable};
    builtin::CumulativeSpectrumEngine::BandPowers powers{};
};

ReferenceTrackResult analyzeReferenceTrack(const std::filesystem::path& path,
                                           std::stop_token stop = {});

} // namespace vizrack
