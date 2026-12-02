#pragma once

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace vizrack::builtin {

enum class FrequencyResponseColumn { measurement, target, deviation };

struct FrequencyResponsePoint {
    double hz;
    double db;
};

// Reads numeric TXT and CSV exports, returning an empty curve on invalid data.
std::vector<FrequencyResponsePoint> parseFrequencyResponse(std::string_view text,
                                                          FrequencyResponseColumn column);
bool validFrequencyResponse(std::span<const FrequencyResponsePoint> points) noexcept;
std::optional<double> frequencyResponseAt(std::span<const FrequencyResponsePoint> points,
                                          double hz) noexcept;

} // namespace vizrack::builtin
