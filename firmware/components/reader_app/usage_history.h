#pragma once

// Hourly awake usage and battery drain statistics (7-day rolling window).
// Ported from Pico Page VietNam with Auto Power Off long-span support.

#include "battery_history.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace pico_page::usage_history {

inline constexpr const char* cache_name = "usage-v1.txt";
inline constexpr std::size_t cache_limit = 8 * 1024;
inline constexpr std::int64_t day_seconds = 86400;
inline constexpr std::int64_t max_gap = 180;
inline constexpr int keep_days = 7;
inline constexpr std::int64_t max_hourly_segment = 12 * 3600;
inline constexpr std::int64_t max_daily_segment = 72 * 3600;

struct Day {
    std::int64_t day = 0;           // Local days since 1970-01-01
    std::array<int, 24> seconds{};  // Awake seconds per local hour (0..23)
};

inline std::int64_t floor_div(std::int64_t a, std::int64_t b) {
    return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0);
}

inline void prune(std::vector<Day>& days, std::int64_t today) {
    std::vector<Day> kept;
    for (const auto& day : days) {
        if (day.day <= today && today - day.day < keep_days) kept.push_back(day);
    }
    days = std::move(kept);
}

inline Day& day_slot(std::vector<Day>& days, std::int64_t day) {
    for (auto& item : days) {
        if (item.day == day) return item;
    }
    Day fresh;
    fresh.day = day;
    std::size_t at = 0;
    while (at < days.size() && days[at].day < day) ++at;
    days.insert(days.begin() + static_cast<std::ptrdiff_t>(at), fresh);
    for (auto& item : days) {
        if (item.day == day) return item;
    }
    return days.back();
}

inline void add_awake(std::vector<Day>& days, std::int64_t local_from, std::int64_t local_to) {
    if (local_to <= local_from) return;
    std::int64_t t = local_from;
    while (t < local_to) {
        const std::int64_t hour_start = floor_div(t, 3600) * 3600;
        const std::int64_t end = std::min(local_to, hour_start + 3600);
        const std::int64_t day = floor_div(hour_start, day_seconds);
        const int hour = static_cast<int>((hour_start - day * day_seconds) / 3600);
        auto& slot = day_slot(days, day).seconds[static_cast<std::size_t>(hour)];
        slot = static_cast<int>(std::min<std::int64_t>(3600, slot + (end - t)));
        t = end;
    }
    prune(days, floor_div(local_to - 1, day_seconds));
}

struct Tracker {
    std::int64_t last = 0;
    bool tick(std::vector<Day>& days, std::int64_t now, std::int64_t offset_seconds) {
        if (last == 0 || now < last) {
            last = now;
            return false;
        }
        const std::int64_t gap = now - last;
        if (gap == 0) return false;
        last = now;
        if (gap > max_gap) return false;
        add_awake(days, now - gap + offset_seconds, now + offset_seconds);
        return true;
    }
    void reset() { last = 0; }
};

inline std::string encode(const std::vector<Day>& days) {
    std::string out = "pp-use 1\n";
    for (const auto& day : days) {
        out += std::to_string(day.day);
        for (int value : day.seconds) out += " " + std::to_string(value);
        out += "\n";
    }
    return out;
}

inline std::vector<Day> parse(const std::string& text) {
    std::vector<Day> days;
    std::istringstream input(text);
    std::string line;
    if (!std::getline(input, line) || (line != "pp-use 1" && line != "kp-dung 1")) return days;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        Day day;
        long long number = 0;
        if (!(fields >> number) || number <= 0) continue;
        day.day = number;
        bool ok = true;
        for (auto& value : day.seconds) {
            if (!(fields >> value) || value < 0 || value > 3600) {
                ok = false;
                break;
            }
        }
        if (!ok) continue;
        bool duplicate = false;
        for (const auto& item : days) duplicate = duplicate || item.day == day.day;
        if (!duplicate) days.push_back(day);
    }
    std::vector<Day> sorted;
    for (const auto& day : days) {
        std::size_t at = 0;
        while (at < sorted.size() && sorted[at].day < day.day) ++at;
        sorted.insert(sorted.begin() + static_cast<std::ptrdiff_t>(at), day);
    }
    while (sorted.size() > static_cast<std::size_t>(keep_days)) sorted.erase(sorted.begin());
    return sorted;
}

inline const Day* find(const std::vector<Day>& days, std::int64_t day) {
    for (const auto& item : days) {
        if (item.day == day) return &item;
    }
    return nullptr;
}

struct HourlyDrain {
    std::array<double, 24> percent{};
    std::array<bool, 24> known{};
    double daily_total = 0.0;
    bool daily_known = false;
};

inline HourlyDrain drain(const std::vector<battery_history::Sample>& samples, std::int64_t day,
                         std::int64_t offset_seconds) {
    HourlyDrain out;
    const std::int64_t day_start = day * day_seconds;
    const std::int64_t day_end = day_start + day_seconds;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        const auto& a = samples[i - 1];
        const auto& b = samples[i];
        if (a.charging || b.charging) continue;
        const std::int64_t span = b.time - a.time;
        if (span <= 0 || span > max_daily_segment) continue;
        const double fall = static_cast<double>(a.percent - b.percent);
        const std::int64_t from = a.time + offset_seconds;
        const std::int64_t to = b.time + offset_seconds;
        const std::int64_t day_lo = std::max(from, day_start);
        const std::int64_t day_hi = std::min(to, day_end);
        if (day_hi > day_lo) {
            out.daily_known = true;
            if (fall > 0) {
                out.daily_total += fall * static_cast<double>(day_hi - day_lo) / static_cast<double>(span);
            }
        }
        if (span > max_hourly_segment) continue;
        for (int h = 0; h < 24; ++h) {
            const std::int64_t hs = day_start + h * 3600;
            const std::int64_t he = hs + 3600;
            const std::int64_t lo = std::max(from, hs);
            const std::int64_t hi = std::min(to, he);
            if (hi <= lo) continue;
            out.known[static_cast<std::size_t>(h)] = true;
            if (fall > 0) {
                out.percent[static_cast<std::size_t>(h)] += fall * static_cast<double>(hi - lo) / static_cast<double>(span);
            }
        }
    }
    return out;
}

}  // namespace pico_page::usage_history
