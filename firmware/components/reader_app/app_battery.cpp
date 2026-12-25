#include "app_impl.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>

namespace pico_page {
namespace {

constexpr int kChartLeft = 104, kChartRight = 648, kChartTop = 486, kChartHeight = 190;
constexpr std::int64_t kBatteryFlushIntervalSec = 1800;  // 30 minutes idle flush

std::string format_volts(int millivolts) {
    const int hundredths = (millivolts + 5) / 10;
    std::string out = std::to_string(hundredths / 100) + ".";
    const int rest = hundredths % 100;
    if (rest < 10) out += "0";
    return out + std::to_string(rest) + " V";
}

}  // namespace

void ReaderApp::Impl::load_battery_history() {
    if (battery_loaded || !card_available || usb_prepared) return;
    battery_loaded = true;
    std::string cached;
    if (store.load_cache(battery_history::cache_name, battery_history::cache_limit, cached) == StoreStatus::Ok) {
        battery_samples = battery_history::parse(cached);
        if (!battery_samples.empty()) {
            battery_saved_at = battery_samples.back().time;
            battery_saved_percent = battery_samples.back().percent;
            battery_saved_charging = battery_samples.back().charging;
        }
    }
}

void ReaderApp::Impl::poll_battery(bool idle) {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (now < provision::clock_floor || !card_available || usb_prepared || !battery_percent) return;
    load_battery_history();
    if (battery_history::should_record(battery_samples, now, *battery_percent, battery_charging)) {
        battery_history::record(battery_samples, now, *battery_percent, battery_charging);
        battery_dirty = true;
    }
    // Only touch SD card when device is idle (never during page turns) and only when
    // charging state changed, >=30 min elapsed, or >=5% moved since last SD flush.
    if (!battery_dirty || !idle || display.busy() || content_loading || turned) return;
    const bool charge_toggled = battery_saved_at == 0 || battery_charging != battery_saved_charging;
    const bool time_due = now - battery_saved_at >= kBatteryFlushIntervalSec;
    const bool pct_due = std::abs(*battery_percent - battery_saved_percent) >= 5;
    if (charge_toggled || time_due || pct_due) {
        flush_battery();
    }
}

void ReaderApp::Impl::flush_battery() {
    if (!battery_dirty || !card_available || usb_prepared) return;
    if (store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples)) == StoreStatus::Ok) {
        battery_dirty = false;
        if (!battery_samples.empty()) {
            battery_saved_at = battery_samples.back().time;
            battery_saved_percent = battery_samples.back().percent;
            battery_saved_charging = battery_samples.back().charging;
        }
    }
}

void ReaderApp::Impl::draw_standing_battery(int x, int y, int width, int height, int percent, std::uint8_t ink) {
    const int cap_w = width * 2 / 5, cap_h = std::max(6, height / 14), stroke = std::max(4, width / 12);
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
    const bool en = settings.language == i18n::Language::English;
    header(en ? "Battery" : "电池管理", Back, tr("设置"));
    load_battery_history();

    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    const bool clock_ok = now >= provision::clock_floor;

    // Top Hero Card: standing battery + large % + charging status & real voltage
    outline(24, 104, 636, 168, 2, 1);
    const int pct = battery_percent.value_or(0);
    draw_standing_battery(48, 130, 64, 116, pct, battery_percent ? 1 : 8);
    text(ui_bold, battery_percent ? (std::to_string(pct) + "%") : "--%", 140, 124, 68, 300, 1, false);
    std::string state = battery_charging
        ? (en ? "Charging" : "充电中")
        : (battery_percent ? (en ? "Discharging" : "未充电") : (en ? "Unknown" : "电量未知"));
    if (battery_millivolts > 0) state += "  ·  " + format_volts(battery_millivolts);
    text(ui, state, 140, 214, 22, 496, 3, false);

    // Remaining time estimate card
    outline(24, 288, 636, 126, 2, 1);
    text(ui, en ? "ESTIMATED REMAINING" : "预计剩余续航", 44, 302, 18, 596, 4, false);
    if (battery_charging) {
        text(ui_bold, en ? "Charging — estimate pauses while plugged in" : "正在充电，暂不估算",
             44, 338, 22, 596, 1, false);
    } else if (battery_percent && clock_ok) {
        const auto est = battery_history::estimate(battery_samples, now, pct);
        if (est.ready) {
            const auto hours = est.remaining_seconds / 3600;
            const auto days = hours / 24;
            const std::string main_est = days
                ? (en ? ("~" + std::to_string(days) + "d " + std::to_string(hours % 24) + "h remaining")
                      : ("预计还能用约 " + std::to_string(days) + " 天 " + std::to_string(hours % 24) + " 小时"))
                : (en ? ("~" + std::to_string(std::max<std::int64_t>(1, hours)) + "h remaining")
                      : ("预计还能用约 " + std::to_string(std::max<std::int64_t>(1, hours)) + " 小时"));
            const std::string sub_est = en
                ? ("Dropped " + std::to_string(est.dropped) + "% over " + std::to_string(est.since_seconds / 3600) + "h since last charge")
                : ("自上次充电：" + std::to_string(est.since_seconds / 3600) + " 小时内下降 " + std::to_string(est.dropped) + "%");
            text(ui_bold, main_est, 44, 334, 24, 596, 1, false);
            text(ui, sub_est, 44, 372, 19, 596, 3, false);
        } else {
            text(ui, en ? "Collecting data (needs 6h+ & ≥3% drop after unplug)" : "数据不足（拔电后需满 6 小时且下降 ≥3%）",
                 44, 342, 20, 596, 3, false);
        }
    } else {
        text(ui, en ? "Sync clock via Wi-Fi to enable battery estimates" : "连接 Wi-Fi 校准时间后可记录并估算续航",
             44, 342, 20, 596, 3, false);
    }

    // 7-Day Battery History Chart
    text(ui, en ? "7-DAY BATTERY HISTORY" : "近 7 天电量曲线", 24, 440, 19, 636, 3, false);
    const int bottom = kChartTop + kChartHeight;
    const int width = kChartRight - kChartLeft;
    text(ui, "100%", 24, kChartTop - 10, 18, 74, 3, false);
    text(ui, "50%", 24, kChartTop + kChartHeight / 2 - 10, 18, 74, 4, false);
    text(ui, "0%", 24, bottom - 14, 18, 74, 3, false);
    canvas.line(kChartLeft, kChartTop, kChartRight, kChartTop, 11, 1);
    for (int x = kChartLeft; x < kChartRight; x += 12) {
        canvas.line(x, kChartTop + kChartHeight / 2, std::min(x + 5, kChartRight), kChartTop + kChartHeight / 2, 9, 1);
    }
    canvas.line(kChartLeft, bottom, kChartRight, bottom, 1, 2);

    if (clock_ok) {
        constexpr std::int64_t tz_off = 7 * 3600;
        const std::int64_t local_now = now + tz_off;
        const std::int64_t today = (local_now / 86400) * 86400;
        const std::int64_t start = today - 6 * 86400;
        const std::int64_t span = 7 * 86400;
        for (int day = 0; day < 7; ++day) {
            const int x0 = kChartLeft + width * day / 7;
            const int x1 = kChartLeft + width * (day + 1) / 7;
            if (day) canvas.line(x0, kChartTop, x0, bottom, 12, 1);
            const std::time_t t = static_cast<std::time_t>(start + day * 86400);
            std::tm parts{};
#ifdef _WIN32
            gmtime_s(&parts, &t);
#else
            gmtime_r(&t, &parts);
#endif
            center_font(day == 6 ? ui_bold : ui, std::to_string(parts.tm_mday),
                        x0, bottom + 10, x1 - x0, 19, day == 6 ? 1 : 3, false);
        }
        auto point = [&](const battery_history::Sample& s, int& px, int& py) {
            px = kChartLeft + static_cast<int>(static_cast<double>(s.time + tz_off - start) / static_cast<double>(span) * width);
            py = bottom - s.percent * kChartHeight / 100;
            return px >= kChartLeft && px <= kChartRight;
        };
        for (std::size_t i = 0; i < battery_samples.size(); ++i) {
            int x = 0, py = 0;
            if (!point(battery_samples[i], x, py)) continue;
            const std::uint8_t ink = battery_samples[i].charging ? 7 : 1;
            canvas.fill_rect(x - 3, py - 3, 7, 7, ink);
            if (i && battery_samples[i].time - battery_samples[i - 1].time <= 3 * battery_history::hour) {
                int px = 0, ppy = 0;
                if (point(battery_samples[i - 1], px, ppy)) canvas.line(px, ppy, x, py, ink, 3);
            }
        }
        if (battery_samples.empty()) {
            center_font(ui, en ? "No samples yet — records while awake" : "暂无记录，亮屏期间自动记录",
                        kChartLeft + 8, kChartTop + kChartHeight / 2 - 12, width - 16, 19, 4, false);
        }
    } else {
        center_font(ui, en ? "Clock not synced" : "时间未校准",
                    kChartLeft + 8, kChartTop + kChartHeight / 2 - 12, width - 16, 20, 4, false);
    }

    // Legend under chart
    canvas.fill_rect(kChartLeft, bottom + 46, 18, 4, 1);
    text(ui, en ? "Discharge" : "放电", kChartLeft + 26, bottom + 37, 17, 140, 3, false);
    canvas.fill_rect(kChartLeft + 170, bottom + 46, 18, 4, 7);
    text(ui, en ? "Charging" : "充电", kChartLeft + 196, bottom + 37, 17, 140, 3, false);

    // Shortcut to Power & Sleep + Clear history button
    settings_row(BatteryPowerOpen, tr("电源与休眠"),
                 en ? "Sleep screen & auto power-off timers" : "休眠画面与自动休眠/关机计时",
                 778, 9, 86);
    button(BatteryClearHistory, en ? "Clear battery history" : "清除电量历史记录",
           24, 892, 636, 68, false, 21, false);

    note(en ? "Samples buffer in RAM and flush to SD only when idle or before sleep."
            : "电量样本缓存在内存中，仅在空闲或休眠前写入 SD 卡，不影响翻页速度。",
         990);
}

void ReaderApp::Impl::battery_control(int id) {
    if (id == BatteryPowerOpen) {
        power_from_battery = true;
        control(PowerSettings);
        return;
    }
    if (id == BatteryClearHistory) {
        battery_samples.clear();
        battery_dirty = false;
        battery_saved_at = 0;
        if (card_available && !usb_prepared) {
            store.save_cache(battery_history::cache_name, battery_history::encode(battery_samples));
        }
        draw_battery();
        overlay();
        return;
    }
}

}  // namespace pico_page
