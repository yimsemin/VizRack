#include "builtin/frequency_response.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <initializer_list>
#include <string>

namespace vizrack::builtin {
namespace {

std::string_view trim(std::string_view text) {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = text.find_first_not_of(whitespace);
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

void split(std::string_view line, char separator, std::vector<std::string_view>& cells) {
    cells.clear();
    while (!line.empty()) {
        const auto end = line.find(separator);
        auto cell = trim(line.substr(0, end));
        if (cell.size() >= 2 && cell.front() == '"' && cell.back() == '"') {
            cell = trim(cell.substr(1, cell.size() - 2));
        }
        cells.push_back(cell);
        if (end == line.npos) break;
        line.remove_prefix(end + 1);
        if (separator == ' ') line = trim(line);
    }
}

std::optional<double> number(std::string_view text, bool decimalComma) {
    if (text.starts_with('+')) text.remove_prefix(1);
    if (text.empty()) return std::nullopt;
    std::string decimal;
    if (decimalComma && text.find(',') != text.npos) {
        decimal.assign(text);
        std::replace(decimal.begin(), decimal.end(), ',', '.');
        text = decimal;
    }
    double result{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(result)) {
        return std::nullopt;
    }
    return result;
}

std::string headerKey(std::string_view cell) {
    std::string key;
    for (char ch : cell) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) key += ch;
    }
    return key;
}

std::optional<size_t> findColumn(const std::vector<std::string>& keys,
                                std::initializer_list<std::string_view> names) {
    for (auto name : names) {
        const auto found = std::find(keys.begin(), keys.end(), name);
        if (found != keys.end()) return static_cast<size_t>(found - keys.begin());
    }
    return std::nullopt;
}

std::optional<size_t> responseColumn(const std::vector<std::string>& keys,
                                     FrequencyResponseColumn column) {
    const auto generic = findColumn(keys, {"db", "leveldb", "amplitudedb", "gaindb", "gain"});
    switch (column) {
        case FrequencyResponseColumn::deviation:
            if (const auto error = findColumn(keys, {"error", "deviationdb", "deltadb",
                                                    "deviation", "delta", "errorsmoothed"})) {
                return error;
            }
            return generic;
        case FrequencyResponseColumn::target:
            if (const auto target = findColumn(keys, {"target", "targetdb"})) return target;
            break;
        case FrequencyResponseColumn::measurement:
            break;
    }
    if (const auto raw = findColumn(keys, {"raw", "spldb", "spl", "smoothed"})) return raw;
    return generic;
}

} // namespace

bool validFrequencyResponse(std::span<const FrequencyResponsePoint> points) noexcept {
    if (points.size() < 2) return false;
    double previousHz = 0.0;
    for (const auto& point : points) {
        if (!(point.hz > previousHz) || point.hz < 0.001 || point.hz > 1e6 ||
            !std::isfinite(point.db) || std::abs(point.db) > 300.0) {
            return false;
        }
        previousHz = point.hz;
    }
    return true;
}

std::vector<FrequencyResponsePoint> parseFrequencyResponse(std::string_view text,
                                                          FrequencyResponseColumn column) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    std::vector<FrequencyResponsePoint> points;
    std::vector<std::string_view> cells;
    char separator = '\0';
    size_t frequencyIndex = 0;
    size_t responseIndex = 1;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = trim(text.substr(0, end));
        text.remove_prefix(end == text.npos ? text.size() : end + 1);
        if (line.empty() || line.starts_with('*') || line.starts_with('#') || line.starts_with("//")) continue;
        const bool first = separator == '\0';
        if (first) {
            separator = line.find('\t') != line.npos ? '\t' : line.find(';') != line.npos ? ';' :
                        line.find(',') != line.npos ? ',' : ' ';
        }
        split(line, separator, cells);
        const bool decimalComma = separator == ';' || separator == '\t';
        if (first && !number(cells.front(), decimalComma)) {
            std::vector<std::string> keys;
            for (auto cell : cells) keys.push_back(headerKey(cell));
            const auto frequency = findColumn(keys, {"frequency", "frequencyhz", "freq", "freqhz", "hz"});
            const auto response = responseColumn(keys, column);
            if (!frequency || !response || *frequency == *response) return {};
            frequencyIndex = *frequency;
            responseIndex = *response;
            continue;
        }
        if (cells.size() <= std::max(frequencyIndex, responseIndex)) return {};
        // REW writes '?' for a missing SPL value.
        if (cells[responseIndex] == "?") continue;
        const auto hz = number(cells[frequencyIndex], decimalComma);
        const auto db = number(cells[responseIndex], decimalComma);
        if (!hz || !db) return {};
        if (*hz == 0.0) continue; // DC has no position on the log-frequency axis.
        points.push_back({*hz, *db});
    }
    std::sort(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.hz < b.hz; });
    if (!validFrequencyResponse(points)) return {};
    return points;
}

std::optional<double> frequencyResponseAt(std::span<const FrequencyResponsePoint> points,
                                          double hz) noexcept {
    if (points.empty() || !std::isfinite(hz) || hz < points.front().hz || hz > points.back().hz) {
        return std::nullopt;
    }
    const auto upper = std::lower_bound(points.begin(), points.end(), hz,
                                       [](const auto& point, double value) { return point.hz < value; });
    if (upper->hz == hz || upper == points.begin()) return upper->db;
    const auto lower = upper - 1;
    const double fraction = std::log1p((hz - lower->hz) / lower->hz) /
                            std::log1p((upper->hz - lower->hz) / lower->hz);
    return std::lerp(lower->db, upper->db, fraction);
}

} // namespace vizrack::builtin
