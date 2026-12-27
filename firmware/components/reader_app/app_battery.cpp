// Battery & Usage management for Meta Page (matching Pico Page VietNam).
// - RAM-buffered sampling with low-SD-wear idle flush (30 min / charge-change / sleep / power-off / UI open)
// - 48h recent-window weighted remaining-time estimation + avg %/day
// - 7-day battery level chart + 24-hour Awake & Drain breakdown view

#include "app_impl.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

namespace pico_page {
namespace {

constexpr std::int64_t kLocalOffsetSeconds = 7 * 3600;  // UTC+7
constexpr std::int64_t kBackgroundFlushInterval = 1800; // 30 minutes
constexpr int kChartLeft = 104, kChartRight = 656, kChartTop = 446, kChartHeight = 160;
constexpr int kHourLeft = 78, kHourRight = 654;
constexpr int kAwakeTop = 368, kAwakeHeight = 188;
constexpr int kDrainTop = 678, kDrainHeight = 148;

int hour_x(int hour) { return kHourLeft + (kHourRight - kHourLeft) * hour / 24; }

std::tm utc_parts(std::int64_t seconds) {
    std::time_t t = static_cast<std::time_t>(seconds);
    std::tm parts{};
#ifdef _WIN32
    gmtime_s(&parts, &t);
#else
    gmtime_r(&t, &parts);
#endif
    return parts;
}

std::string format_volts(int millivolts) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%.2f V", static_cast<double>(millivolts) / 1000.0);
    return buf;
}

std::string format_one_decimal(double value) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.1f", value);
    return buf;
}

std::string format_duration_short(int seconds) {
    const int minutes = (seconds + 30) / 60;
    if (minutes >= 60 && minutes % 60 == 0) return std::to_string(minutes / 60) + "h";
    if (minutes >= 60) return std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
    return std::to_string(minutes) + "m";
}

}  // namespace

void ReaderApp::Impl::load_battery_caches() {
    if (!card_available || usb_prepared) return;
    if (!battery_loaded) {
        battery_loaded = true;
        std::string cached;
        if (store.load_cache(battery_history::cache_name, battery_history::cache_limit, cached) == StoreStatus::Ok) {
            battery_samples = battery_history::parse(cached);
        }
    }
    if (!usage_loaded) {
        usage_loaded = true;
        std::string cached;
        if (store.load_cache(usage_history::cache_name, usage_history::cache_limit, cached) == StoreStatus::Ok) {
            usage_days = usage_history::parse(cached);
        }
    }
}

void ReaderApp::Impl::poll_battery(bool idle) {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (now < provision::clock_floor || !card_available || usb_prepared) {
        usage_tracker.reset();
        return;
    }
    load_battery_caches();

    if (usage_tracker.tick(usage_days, now, kLocalOffsetSeconds)) {
        usage_dirty = true;
    }

    bool charge_changed = false;
    if (battery_percent) {
        if (!battery_samples.empty() && battery_samples.back().charging != battery_charging) {
            charge_changed = true;
        }
        if (battery_history::should_record(battery_samples, now, *battery_percent, battery_charging, false)) {
            battery_history::record(battery_samples, now, *battery_percent, battery_charging);
            battery_dirty = true;
        }
    }

    // Low-SD-wear idle flush policy: never write during page turns.
    if (!idle || display.busy() || content_loading || turned) return;
    if (battery_dirty && (charge_changed || battery_saved_at == 0 || now - battery_saved_at >= kBackgroundFlushInterval)) {
        if (store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples)) == StoreStatus::Ok) {
            battery_dirty = false;
            battery_saved_at = now;
        }
    }
    if (usage_dirty && (usage_saved_at == 0 || now - usage_saved_at >= kBackgroundFlushInterval)) {
        if (store.save_cache(usage_history::cache_name, usage_history::encode(usage_days)) == StoreStatus::Ok) {
            usage_dirty = false;
            usage_saved_at = now;
        }
    }
}

void ReaderApp::Impl::flush_battery_and_usage(bool record_now) {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    const bool clock_ok = now >= provision::clock_floor;
    if (card_available && !usb_prepared && clock_ok) {
        load_battery_caches();
        if (usage_tracker.tick(usage_days, now, kLocalOffsetSeconds)) {
            usage_dirty = true;
        }
        if (record_now && battery_percent &&
            battery_history::should_record(battery_samples, now, *battery_percent, battery_charging, true)) {
            battery_history::record(battery_samples, now, *battery_percent, battery_charging);
            battery_dirty = true;
        }
        if (battery_dirty) {
            if (store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples)) == StoreStatus::Ok) {
                battery_dirty = false;
                battery_saved_at = now;
            }
        }
        if (usage_dirty) {
            if (store.save_cache(usage_history::cache_name, usage_history::encode(usage_days)) == StoreStatus::Ok) {
                usage_dirty = false;
                usage_saved_at = now;
            }
        }
    }
    if (record_now) {
        usage_tracker.reset();
    }
}

void ReaderApp::Impl::flush_battery() {
    flush_battery_and_usage(true);
}

void ReaderApp::Impl::draw_standing_battery(int x, int y, int width, int height, int percent, std::uint8_t ink) {
    const int cap_w = width * 2 / 5;
    const int cap_h = std::max(6, height / 14);
    const int stroke = std::max(3, width / 14);
    canvas.fill_rect(x + (width - cap_w) / 2, y, cap_w, cap_h, ink);
    const int body_y = y + cap_h;
    const int body_h = height - cap_h;
    canvas.fill_rect(x, body_y, width, stroke, ink);
    canvas.fill_rect(x, body_y + body_h - stroke, width, stroke, ink);
    canvas.fill_rect(x, body_y, stroke, body_h, ink);
    canvas.fill_rect(x + width - stroke, body_y, stroke, body_h, ink);
    const int inner = body_h - 2 * stroke - 8;
    const int filled = inner * std::clamp(percent, 0, 100) / 100;
    if (filled > 0) {
        canvas.fill_rect(x + stroke + 4, body_y + body_h - stroke - 4 - filled,
                         width - 2 * stroke - 8, filled, ink);
    }
}

void ReaderApp::Impl::draw_battery() {
    view = View::BatterySettings;
    hits.clear();
    canvas.clear();
    header("Battery", Back, "Settings");

    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    const bool clock_ok = now >= provision::clock_floor;
    flush_battery_and_usage(false);

    // Hero summary card (exact Pico Page VietNam layout)
    constexpr int card_x = 24, card_y = 104, card_w = 636, card_h = 264;
    outline(card_x, card_y, card_w, card_h, 2, 1);

    const int percent = battery_percent.value_or(0);
    draw_standing_battery(card_x + 28, card_y + 26, 56, 102, percent, battery_percent ? 1 : 8);

    const std::string pct_str = battery_percent ? (std::to_string(percent) + "%") : std::string("--%");
    text(ui_bold, pct_str, card_x + 108, card_y + 20, 56, 260, 1, false);

    std::string state = battery_charging ? "Charging" : (battery_percent ? "Discharging" : "Battery unknown");
    if (battery_millivolts > 0) state += " · " + format_volts(battery_millivolts);
    text(ui, state, card_x + 108, card_y + 92, 23, 500, 3, false);

    canvas.fill_rect(card_x + 24, card_y + 144, card_w - 48, 1, 9);

    // Remaining time & average daily drain estimate
    const int est_y = card_y + 162;
    if (battery_charging) {
        text(ui_bold, "Charging — estimation paused", card_x + 24, est_y, 24, card_w - 48, 1, false);
        text(ui, "Remaining time resumes automatically after unplugging.", card_x + 24, est_y + 38, 20, card_w - 48, 3, false);
    } else if (battery_percent && clock_ok) {
        const auto est = battery_history::estimate(battery_samples, now, percent);
        if (est.ready) {
            const auto hours = est.remaining_seconds / 3600;
            const auto days = hours / 24;
            std::string headline;
            if (est.capped) {
                headline = "Est. > 30 days remaining";
            } else if (days > 0) {
                headline = "Est. ~" + std::to_string(days) + "d " + std::to_string(hours % 24) + "h remaining";
            } else {
                headline = "Est. ~" + std::to_string(std::max<std::int64_t>(1, hours)) + "h remaining";
            }
            text(ui_bold, headline, card_x + 24, est_y, 26, card_w - 48, 1, false);
            const std::string detail = "Avg " + format_one_decimal(est.drain_per_day) + "%/day · " +
                                       std::to_string(est.since_seconds / 3600) + "h since charge (-" +
                                       std::to_string(est.dropped) + "%)";
            text(ui, detail, card_x + 24, est_y + 42, 20, card_w - 48, 3, false);
        } else {
            text(ui_bold, "Collecting battery data...", card_x + 24, est_y, 24, card_w - 48, 1, false);
            text(ui, "Needs at least 4h & 3% drop since last charge to estimate.", card_x + 24, est_y + 38, 20, card_w - 48, 3, false);
        }
    } else {
        text(ui_bold, "Clock not synced yet", card_x + 24, est_y, 24, card_w - 48, 1, false);
        text(ui, "Connect Wi-Fi once so battery history can record timestamps.", card_x + 24, est_y + 38, 20, card_w - 48, 3, false);
    }

    // 7-day battery level chart
    text(ui, "7-DAY BATTERY LEVEL", 24, 396, 19, 636, 3, false);
    const int bottom = kChartTop + kChartHeight;
    const int width = kChartRight - kChartLeft;
    text(ui, "100%", 24, kChartTop - 12, 20, 76, 3, false);
    text(ui, "50%", 24, kChartTop + kChartHeight / 2 - 12, 20, 76, 3, false);
    text(ui, "0%", 24, bottom - 22, 20, 76, 3, false);
    canvas.line(kChartLeft, kChartTop, kChartRight, kChartTop, 12, 1);
    for (int x = kChartLeft; x < kChartRight; x += 12) {
        canvas.line(x, kChartTop + kChartHeight / 2, std::min(x + 5, kChartRight), kChartTop + kChartHeight / 2, 9, 1);
    }
    canvas.line(kChartLeft, bottom, kChartRight, bottom, 1, 2);

    if (clock_ok) {
        const std::int64_t local_now = now + kLocalOffsetSeconds;
        const std::int64_t today = usage_history::floor_div(local_now, 86400) * 86400;
        const std::int64_t start = today - 6 * 86400;
        const std::int64_t span = 7 * 86400;
        for (int day = 0; day < 7; ++day) {
            const int x0 = kChartLeft + width * day / 7;
            const int x1 = kChartLeft + width * (day + 1) / 7;
            if (day) canvas.line(x0, kChartTop, x0, bottom, 12, 1);
            const auto parts = utc_parts(start + day * 86400);
            center_font(day == 6 ? ui_bold : ui, std::to_string(parts.tm_mday),
                        x0, bottom + 10, x1 - x0, 20, day == 6 ? 1 : 3, false);
        }
        auto point = [&](const battery_history::Sample& sample, int& px, int& py) {
            px = kChartLeft + static_cast<int>(static_cast<double>(sample.time + kLocalOffsetSeconds - start) / span * width);
            py = bottom - sample.percent * kChartHeight / 100;
            return px >= kChartLeft && px <= kChartRight;
        };
        for (std::size_t i = 0; i < battery_samples.size(); ++i) {
            int x = 0, py = 0;
            if (!point(battery_samples[i], x, py)) continue;
            const std::uint8_t ink = battery_samples[i].charging ? 7 : 1;
            canvas.fill_rect(x - 3, py - 3, 7, 7, ink);
            if (i && battery_samples[i].time - battery_samples[i - 1].time <= 18 * battery_history::hour) {
                int px = 0, ppy = 0;
                if (point(battery_samples[i - 1], px, ppy)) {
                    canvas.line(px, ppy, x, py, ink, 3);
                }
            }
        }
        if (battery_samples.empty()) {
            center_font(ui, "No samples yet — recorded automatically while awake",
                        kChartLeft, kChartTop + kChartHeight / 2 - 12, width, 20, 3, false);
        }
    }

    // Legend under 7-day chart
    canvas.fill_rect(kChartLeft, bottom + 46, 12, 12, 1);
    text(ui, "Discharging", kChartLeft + 20, bottom + 40, 19, 140, 3, false);
    canvas.fill_rect(kChartLeft + 170, bottom + 46, 12, 12, 7);
    text(ui, "Charging", kChartLeft + 190, bottom + 40, 19, 140, 3, false);

    // Navigation rows: Hourly Usage & Drain + Power & Sleep shortcut
    constexpr int nav_y = 694;
    outline(24, nav_y, 636, 84, 2, 1);
    const int nav_mid = nav_y + 42;
    text(ui_bold, "Hourly Usage & Drain", 46, top_for_middle(ui_bold, 23, nav_mid - 12), 23, 480, 1, false);
    text(ui, "24-hour awake time and battery drop breakdown", 46, top_for_middle(ui, 18, nav_mid + 14), 18, 520, 3, false);
    text(ui_bold, "›", 626, top_for_middle(ui_bold, 28, nav_mid), 28, 24, 1, false);
    hits.push_back({24, nav_y, 636, 84, BatteryHourlyOpen});

    constexpr int pwr_y = 790;
    outline(24, pwr_y, 636, 80, 2, 1);
    const int pwr_mid = pwr_y + 40;
    text(ui_bold, "Power & Sleep", 46, top_for_middle(ui_bold, 23, pwr_mid - 12), 23, 480, 1, false);
    text(ui, "Sleep screen & auto power-off timers", 46, top_for_middle(ui, 18, pwr_mid + 14), 18, 520, 3, false);
    text(ui_bold, "›", 626, top_for_middle(ui_bold, 28, pwr_mid), 28, 24, 1, false);
    hits.push_back({24, pwr_y, 636, 80, BatteryPowerOpen});

    // Storage info & clear history
    const std::string stats_note = "Samples: " + std::to_string(battery_samples.size()) +
                                   "/" + std::to_string(battery_history::max_samples) +
                                   " · Flushed every 30m & before sleep/power-off.";
    text(ui, stats_note, 24, 888, 19, 636, 3, false);

    button(BatteryClearHistory, "Reset Battery History", 24, 964, 636, 76, false, 22, false);
    button(Back, "Back", 24, 1072, 636, 82, true, 24, true);
}

void ReaderApp::Impl::battery_control(int id) {
    if (id == BatteryHourlyOpen) {
        usage_day_back = 0;
        usage_hour = -1;
        draw_battery_hourly();
        overlay();
        return;
    }
    if (id == BatteryPowerOpen) {
        power_from_battery = true;
        control(PowerSettings);
        return;
    }
    if (id == BatteryClearHistory) {
        battery_samples.clear();
        usage_days.clear();
        usage_tracker.reset();
        battery_dirty = false;
        usage_dirty = false;
        battery_saved_at = 0;
        usage_saved_at = 0;
        if (card_available && !usb_prepared) {
            store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples));
            store.save_cache(usage_history::cache_name, usage_history::encode(usage_days));
        }
        draw_battery();
        overlay();
        return;
    }
}

void ReaderApp::Impl::draw_battery_hourly() {
    view = View::BatteryHourly;
    hits.clear();
    canvas.clear();
    header("Hourly Usage", Back, "Battery");

    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (now < provision::clock_floor) {
        text(ui, "Clock not synced yet — no hourly data available.", 24, 180, 24, 636, 3, false);
        button(Back, "Back", 24, 1072, 636, 82, true, 24, true);
        return;
    }
    flush_battery_and_usage(false);

    const std::int64_t local_now = now + kLocalOffsetSeconds;
    const std::int64_t today = usage_history::floor_div(local_now, usage_history::day_seconds);
    usage_day_back = std::clamp(usage_day_back, 0, usage_history::keep_days - 1);
    const std::int64_t day = today - usage_day_back;
    const int now_hour = usage_day_back == 0
        ? static_cast<int>((local_now - today * usage_history::day_seconds) / 3600)
        : 24;

    // Day selector row: ‹   Today · 27/12   ›
    {
        constexpr int cy = 112, bh = 68, bw = 82;
        if (usage_day_back < usage_history::keep_days - 1) {
            button(UsageDayPrev, "‹", 24, cy, bw, bh, false, 34, true);
        } else {
            outline(24, cy, bw, bh, 1, 10);
            center_font(ui, "‹", 24, top_for_middle(ui, 34, cy + bh / 2), bw, 34, 10, false);
        }
        if (usage_day_back > 0) {
            button(UsageDayNext, "›", 660 - bw, cy, bw, bh, false, 34, true);
        } else {
            outline(660 - bw, cy, bw, bh, 1, 10);
            center_font(ui, "›", 660 - bw, top_for_middle(ui, 34, cy + bh / 2), bw, 34, 10, false);
        }
        const auto parts = utc_parts(day * usage_history::day_seconds);
        std::string label = std::to_string(parts.tm_mday) + "/" + std::to_string(parts.tm_mon + 1);
        if (usage_day_back == 0) label = "Today · " + label;
        else if (usage_day_back == 1) label = "Yesterday · " + label;
        center_font(ui_bold, label, 24 + bw, top_for_middle(ui_bold, 26, cy + bh / 2), 636 - 2 * bw, 26, 1, false);
    }

    const auto* used = usage_history::find(usage_days, day);
    const auto drained = usage_history::drain(battery_samples, day, kLocalOffsetSeconds);
    int awake_total = 0;
    for (int h = 0; h < 24; ++h) {
        if (used) awake_total += used->seconds[static_cast<std::size_t>(h)];
    }

    // Summary card
    outline(24, 198, 636, 94, 2, 1);
    text(ui_bold, "Awake: " + format_duration_short(awake_total), 44, 214, 25, 320, 1, false);
    const std::string drain_str = drained.daily_known
        ? ("Total drain: ~" + std::to_string(static_cast<int>(drained.daily_total + 0.5)) + "%")
        : std::string("Total drain: --");
    text(ui, drain_str, 44, 252, 21, 590, 3, false);

    // Highlight selected hour column across both charts
    if (usage_hour >= 0 && usage_hour < 24) {
        const int x0 = hour_x(usage_hour), x1 = hour_x(usage_hour + 1);
        canvas.fill_rect(x0, kAwakeTop - 4, x1 - x0, kAwakeHeight + 4, 13);
        canvas.fill_rect(x0, kDrainTop - 4, x1 - x0, kDrainHeight + 4, 13);
    }

    auto draw_axis = [&](int top, int height, const std::string& top_label) {
        const int bottom = top + height;
        text(ui, top_label, 24, top - 12, 19, 50, 3, false);
        text(ui, "0", 24, bottom - 22, 19, 50, 3, false);
        for (int x = kHourLeft; x < kHourRight; x += 12) {
            canvas.line(x, top, std::min(x + 5, kHourRight), top, 10, 1);
        }
        canvas.line(kHourLeft, bottom, kHourRight, bottom, 1, 2);
        for (int h : {0, 6, 12, 18}) {
            const int x = hour_x(h);
            canvas.line(x, bottom, x, bottom + 7, 1, 2);
            const std::string lbl = std::to_string(h) + "h";
            text(ui, lbl, x - (h ? text_width(ui, lbl, 18) / 2 : 0), bottom + 10, 18, 56, 3, false);
        }
    };

    // Chart 1: Awake minutes per hour (0..60)
    text(ui, "AWAKE MINUTES PER HOUR", 24, kAwakeTop - 42, 19, 636, 3, false);
    draw_axis(kAwakeTop, kAwakeHeight, "60m");
    for (int h = 0; h < 24 && used; ++h) {
        const int seconds = used->seconds[static_cast<std::size_t>(h)];
        const int bh = (seconds * kAwakeHeight + 1800) / 3600;
        if (bh <= 0) continue;
        const int x0 = hour_x(h) + 3, x1 = hour_x(h + 1) - 3;
        canvas.fill_rect(x0, kAwakeTop + kAwakeHeight - bh, std::max(2, x1 - x0), bh, 1);
    }

    // Chart 2: Hourly battery drain (%)
    double top_value = 2.0;
    for (double v : drained.percent) top_value = std::max(top_value, v);
    const int scale = static_cast<int>(std::ceil(top_value));
    text(ui, "BATTERY DRAIN PER HOUR (%)", 24, kDrainTop - 42, 19, 636, 3, false);
    draw_axis(kDrainTop, kDrainHeight, std::to_string(scale) + "%");
    for (int h = 0; h < 24; ++h) {
        const double value = drained.percent[static_cast<std::size_t>(h)];
        const int bh = static_cast<int>(value * kDrainHeight / scale + 0.5);
        if (bh <= 0) continue;
        const int x0 = hour_x(h) + 3, x1 = hour_x(h + 1) - 3;
        canvas.fill_rect(x0, kDrainTop + kDrainHeight - bh, std::max(2, x1 - x0), bh, 4);
    }

    // Hitboxes for tapping any hour bar up to current hour
    for (int h = 0; h < 24 && h <= now_hour; ++h) {
        hits.push_back({hour_x(h), kAwakeTop - 16, hour_x(h + 1) - hour_x(h),
                        (kDrainTop + kDrainHeight + 44) - (kAwakeTop - 16), UsageHourBase + h});
    }

    // Detail bar at bottom
    constexpr int det_y = 890;
    if (usage_hour >= 0 && usage_hour < 24) {
        const auto idx = static_cast<std::size_t>(usage_hour);
        const std::string detail = std::to_string(usage_hour) + "h–" + std::to_string(usage_hour + 1) + "h: " +
                                   format_duration_short(used ? used->seconds[idx] : 0) + " awake · " +
                                   (drained.known[idx] ? (format_one_decimal(drained.percent[idx]) + "% drain")
                                                       : std::string("-- drain"));
        text(ui_bold, detail, 24, det_y, 24, 636, 1, false);
    } else {
        text(ui, "Tap any hour column to inspect awake time and drain.", 24, det_y, 21, 636, 3, false);
    }
    text(ui, "Sleep drain is averaged across sleep hours; Auto Power Off spans count in daily total.",
         24, det_y + 40, 19, 636, 3, false);

    button(Back, "Back", 24, 1072, 636, 82, true, 24, true);
}

void ReaderApp::Impl::battery_hourly_control(int id) {
    if (id == UsageDayPrev) {
        usage_day_back = std::min(usage_day_back + 1, usage_history::keep_days - 1);
        usage_hour = -1;
    } else if (id == UsageDayNext) {
        usage_day_back = std::max(usage_day_back - 1, 0);
        usage_hour = -1;
    } else if (id >= UsageHourBase && id < UsageHourBase + 24) {
        const int hour = id - UsageHourBase;
        usage_hour = (usage_hour == hour) ? -1 : hour;
    } else {
        return;
    }
    draw_battery_hourly();
    overlay();
}

}  // namespace pico_page
