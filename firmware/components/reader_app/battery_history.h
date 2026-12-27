#pragma once

// Battery history (7 days, up to 900 samples) and remaining-time estimation.
// Ported from Pico Page VietNam with low-SD-wear buffering, Auto Power Off
// endpoint awareness, and 48h recent-window weighted drain rate estimation.

#include <algorithm>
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
inline constexpr std::int64_t min_estimate_seconds = 4 * hour;
inline constexpr std::int64_t recent_window_seconds = 48 * hour;
inline constexpr int min_estimate_drop = 3;
inline constexpr std::int64_t max_display_remaining_seconds = 30 * 86400;

struct Sample {
    std::int64_t time = 0;  // Unix seconds (UTC)
    int percent = 0;
    bool charging = false;
};

inline bool should_record(const std::vector<Sample>& samples, std::int64_t now, int percent, bool charging,
                          bool force = false) {
    if (samples.empty()) return true;
    const auto& last = samples.back();
    if (now < last.time) return true;  // Clock moved backwards: restart cleanly
    if (charging != last.charging) return true;
    if (force) return (now - last.time >= 60) || (percent != last.percent);
    if (now - last.time >= hour) return true;
    const int moved = std::abs(percent - last.percent);
    return (moved >= 5 && now - last.time >= 300) || (moved >= 1 && now - last.time >= 600);
}

/** Appends a sample, drops entries older than 7 days or ahead of `now`. */
inline void record(std::vector<Sample>& samples, std::int64_t now, int percent, bool charging) {
    std::vector<Sample> kept;
    kept.reserve(samples.size() + 1);
    for (const auto& sample : samples) {
        if (sample.time <= now && now - sample.time <= keep_seconds) kept.push_back(sample);
    }
    kept.push_back({now, std::clamp(percent, 0, 100), charging});
    if (kept.size() > max_samples) {
        kept.erase(kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(kept.size() - max_samples));
    }
    samples = std::move(kept);
}

inline std::string encode(const std::vector<Sample>& samples) {
    std::string out = "pp-bat 1\n";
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
    if (!std::getline(input, line) || (line != "pp-bat 1" && line != "kp-pin 1" && line != "mp-bat 1")) return samples;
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
    bool capped = false;
    std::int64_t since_seconds = 0;  // Total time since last unplug
    int dropped = 0;                 // Total % dropped since last unplug
    double drain_per_day = 0.0;      // Recent-weighted %/day drain rate
    std::int64_t remaining_seconds = 0;
};

inline Estimate estimate(const std::vector<Sample>& samples, std::int64_t now, int percent) {
    Estimate result;
    if (samples.empty()) return result;
    std::size_t session_start = samples.size();
    for (std::size_t i = samples.size(); i-- > 0;) {
        if (samples[i].charging) break;
        session_start = i;
    }
    if (session_start >= samples.size()) return result;

    const auto& first = samples[session_start];
    result.since_seconds = now - first.time;
    result.dropped = first.percent - percent;
    if (result.since_seconds < min_estimate_seconds || result.dropped < min_estimate_drop) return result;

    std::size_t rate_start = session_start;
    const std::int64_t recent_cutoff = now - recent_window_seconds;
    for (std::size_t i = session_start; i < samples.size(); ++i) {
        if (samples[i].time >= recent_cutoff) {
            const std::int64_t span = now - samples[i].time;
            const int drop = samples[i].percent - percent;
            if (span >= 6 * hour && drop >= min_estimate_drop) {
                rate_start = i;
            }
            break;
        }
    }

    const std::int64_t rate_span = now - samples[rate_start].time;
    const int rate_drop = samples[rate_start].percent - percent;
    if (rate_span <= 0 || rate_drop <= 0) return result;

    result.ready = true;
    result.drain_per_day = static_cast<double>(rate_drop) * 86400.0 / static_cast<double>(rate_span);
    const double remaining = static_cast<double>(percent) * static_cast<double>(rate_span) / static_cast<double>(rate_drop);
    if (remaining > static_cast<double>(max_display_remaining_seconds)) {
        result.capped = true;
        result.remaining_seconds = max_display_remaining_seconds;
    } else {
        result.remaining_seconds = static_cast<std::int64_t>(remaining);
    }
    return result;
}

}  // namespace pico_page::battery_history
