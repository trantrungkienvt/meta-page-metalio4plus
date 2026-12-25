#pragma once

// 7-day battery history and remaining time estimator (RAM-buffered, flushed to SD only when idle or before sleep).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace pico_page::battery_history {

inline constexpr const char* cache_name = "battery-v1.txt";
inline constexpr std::size_t cache_limit = 24 * 1024;
inline constexpr std::int64_t keep_seconds = 7 * 86400;
inline constexpr std::size_t max_samples = 900;
inline constexpr std::int64_t hour = 3600;
inline constexpr std::int64_t min_estimate_seconds = 6 * hour;
inline constexpr int min_estimate_drop = 3;

struct Sample {
    std::int64_t time = 0;  // Unix timestamp (UTC)
    int percent = 0;
    bool charging = false;
};

inline bool should_record(const std::vector<Sample>& samples, std::int64_t now, int percent, bool charging) {
    if (samples.empty()) return true;
    const auto& last = samples.back();
    if (now < last.time) return true;  // Clock moved backward
    if (charging != last.charging) return true;
    if (now - last.time >= hour) return true;
    const int moved = std::abs(percent - last.percent);
    return (moved >= 5 && now - last.time >= 300) || (moved >= 1 && now - last.time >= 600);
}

inline void record(std::vector<Sample>& samples, std::int64_t now, int percent, bool charging) {
    std::vector<Sample> kept;
    kept.reserve(samples.size() + 1);
    for (const auto& sample : samples) {
        if (sample.time <= now && now - sample.time <= keep_seconds) kept.push_back(sample);
    }
    kept.push_back({now, percent, charging});
    if (kept.size() > max_samples) {
        kept.erase(kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(kept.size() - max_samples));
    }
    samples = std::move(kept);
}

inline std::string encode(const std::vector<Sample>& samples) {
    std::string out = "mp-bat 1\n";
    for (const auto& sample : samples) {
        out += std::to_string(sample.time) + " " + std::to_string(sample.percent) + " " +
               (sample.charging ? "1" : "0") + "\n";
    }
    return out;
}

inline std::vector<Sample> parse(const std::string& text) {
    std::vector<Sample> samples;
    std::istringstream input(text);
    std::string line;
    if (!std::getline(input, line) || (line != "mp-bat 1" && line != "kp-pin 1")) return samples;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        long long time = 0;
        int percent = -1, charging = -1;
        if (!(fields >> time >> percent >> charging)) continue;
        if (time <= 0 || percent < 0 || percent > 100 || (charging != 0 && charging != 1)) continue;
        if (!samples.empty() && time < samples.back().time) continue;
        samples.push_back({time, percent, charging == 1});
    }
    if (samples.size() > max_samples) {
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(samples.size() - max_samples));
    }
    return samples;
}

struct Estimate {
    bool ready = false;
    std::int64_t since_seconds = 0;
    int dropped = 0;
    std::int64_t remaining_seconds = 0;
};

inline Estimate estimate(const std::vector<Sample>& samples, std::int64_t now, int percent) {
    Estimate result;
    if (samples.empty()) return result;
    std::size_t start = samples.size();
    for (std::size_t i = samples.size(); i-- > 0;) {
        if (samples[i].charging) break;
        start = i;
    }
    if (start >= samples.size()) return result;
    const auto& first = samples[start];
    result.since_seconds = now - first.time;
    result.dropped = first.percent - percent;
    if (result.since_seconds < min_estimate_seconds || result.dropped < min_estimate_drop) return result;
    result.ready = true;
    result.remaining_seconds = static_cast<std::int64_t>(
        static_cast<double>(percent) * static_cast<double>(result.since_seconds) / static_cast<double>(result.dropped));
    return result;
}

}  // namespace pico_page::battery_history
