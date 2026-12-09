#include "rtc_clock.h"
#include "pico_page/clock_time.h"
#include "boards/common/rtc/pcf8563/pcf8563.h"
#include "esp_log.h"

#include <atomic>
#include <ctime>
#ifdef ESP_PLATFORM
#include "esp_sntp.h"
#endif

namespace pico_page::platform::rtc_clock {
namespace {
constexpr char tag[] = "metalio_clock";
std::atomic<bool> pending{false};
std::atomic<std::uint32_t> synchronized_at{0};
std::atomic<bool> defer_sample{false};
std::atomic<std::uint32_t> sample_seconds{0};
std::atomic<std::uint32_t> sample_microseconds{0};

std::int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

std::int64_t tm_to_utc_epoch(const struct tm& t) {
    const std::int64_t days = days_from_civil(t.tm_year + 1900,
                                              static_cast<unsigned>(t.tm_mon + 1),
                                              static_cast<unsigned>(t.tm_mday));
    return days * 86400LL + t.tm_hour * 3600LL + t.tm_min * 60LL + t.tm_sec;
}

bool apply(const timeval& time) {
    if (settimeofday(&time, nullptr) != 0) return false;
    synchronized_at.store(static_cast<std::uint32_t>(time.tv_sec));
    pending.store(true);
    return true;
}

bool read_rtc_utc(std::int64_t& unix_sec) {
    auto& rtc = Pcf8563::GetInstance();
    if (!rtc.IsReady()) return false;
    struct tm t{};
    bool valid = false;
    if (!rtc.GetTime(t, &valid) || !valid) return false;
    const std::int64_t epoch = tm_to_utc_epoch(t);
    if (!clock_time::valid(epoch)) return false;
    unix_sec = epoch;
    return true;
}
}

void restore() {
    std::int64_t unix_sec = ::time(nullptr);
    if (unix_sec < clock_time::floor) {
        std::int64_t rtc_sec = 0;
        if (read_rtc_utc(rtc_sec)) {
            timeval time{static_cast<time_t>(rtc_sec), 0};
            if (settimeofday(&time, nullptr) == 0) {
                unix_sec = rtc_sec;
                ESP_LOGI(tag, "System clock restored from PCF8563 (%lld)", static_cast<long long>(unix_sec));
            }
        }
    }
#ifdef PICO_PAGE_BUILD_EPOCH
    constexpr std::int64_t kBuildEpoch = PICO_PAGE_BUILD_EPOCH;
    if (clock_time::valid(kBuildEpoch) && unix_sec < kBuildEpoch) {
        timeval build_time{static_cast<time_t>(kBuildEpoch), 0};
        if (settimeofday(&build_time, nullptr) == 0) {
            pending.store(true);
            persist();
            ESP_LOGI(tag, "System clock & PCF8563 initialized from PC build time (%lld)",
                     static_cast<long long>(kBuildEpoch));
        }
    }
#endif
}

void begin_sntp(bool defer_update) {
    sample_seconds.store(0);
    defer_sample.store(defer_update);
}

bool has_sample() { return sample_seconds.load() != 0; }

bool apply_sample() {
    if (!defer_sample.load()) return false;
    const auto seconds = sample_seconds.load();
    if (!seconds || !apply({static_cast<time_t>(seconds), static_cast<suseconds_t>(sample_microseconds.load())}))
        return false;
    defer_sample.store(false);
    return true;
}

std::int64_t take_synchronized_at() { return synchronized_at.exchange(0); }

static void receive_sntp_sample(const timeval* time) {
    if (!time || !clock_time::valid(time->tv_sec) || time->tv_usec < 0 || time->tv_usec >= 1'000'000) return;
    if (defer_sample.load()) {
        if (has_sample()) return;
        sample_microseconds.store(static_cast<std::uint32_t>(time->tv_usec));
    } else if (!apply(*time)) {
        return;
    }
    sample_seconds.store(static_cast<std::uint32_t>(time->tv_sec));
}

void persist() {
    if (!pending.exchange(false)) return;
    auto& rtc = Pcf8563::GetInstance();
    if (!rtc.IsReady()) {
        ESP_LOGW(tag, "PCF8563 not ready; RTC write skipped");
        return;
    }
    const auto now = ::time(nullptr);
    if (!clock_time::valid(now)) {
        ESP_LOGW(tag, "System clock outside RTC range; RTC write skipped");
        return;
    }
    struct tm utc{};
    if (!gmtime_r(&now, &utc) || !rtc.SetTime(utc)) {
        ESP_LOGW(tag, "PCF8563 write failed; system clock remains available");
        return;
    }
    std::int64_t readback = 0;
    if (!read_rtc_utc(readback) || readback < now || readback - now >= 5) {
        ESP_LOGW(tag, "PCF8563 readback differs from submitted time");
        return;
    }
    ESP_LOGI(tag, "Network time saved to PCF8563");
}
}

extern "C" void sntp_sync_time(timeval* time) {
    pico_page::platform::rtc_clock::receive_sntp_sample(time);
}
