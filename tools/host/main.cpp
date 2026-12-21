#include "pico_page/app.h"
#include <SDL.h>
#include <curl/curl.h>
#include <future>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace pico_page;
namespace {
void usage() {
    std::cout
        << "Meta Page --card DIRECTORY [--book Books/file.epub|Books/file.txt] [--script FILE] [--headless]\n"
           "Keys: Left/1=K1, R/2=K2 full refresh, Right/3=K3, Escape=K2, Space=sleep/wake.\n"
           "Mouse: right-drag selects text; left-drag adjusts selection handles. Release looks up the selection.\n"
           "Script: k1 | k2 | k3 | tap X Y | hold X Y | capture FILE.bmp | sleep | wake | open PATH | count\n";
}
struct Response {
    std::uint64_t id = 0;
    int status = 0;
    std::string body, error;
};
Response perform(NetworkOperation operation) {
    Response out;
    out.id = operation.id;
    if (operation.cancelled->load()) {
        out.error = "已取消";
        return out;
    }
    auto *curl = curl_easy_init();
    if (!curl) {
        out.error = "HTTP 初始化失败";
        return out;
    }
    const auto &request = operation.request;
    curl_slist *headers = nullptr;
    for (const auto &item : request.headers)
        headers = curl_slist_append(headers, (item.first + ": " + item.second).c_str());
    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(
        curl, CURLOPT_XFERINFOFUNCTION,
        +[](void *data, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int {
            return static_cast<std::atomic_bool *>(data)->load() ? 1 : 0;
        });
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, operation.cancelled.get());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    if (!request.body.empty()) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
    }
    curl_easy_setopt(
        curl, CURLOPT_WRITEFUNCTION,
        +[](char *data, size_t size, size_t count, void *opaque) -> size_t {
            auto &body = *static_cast<std::string *>(opaque);
            const size_t bytes = size * count;
            if (bytes > 32768 - body.size())
                return 0;
            body.append(data, bytes);
            return bytes;
        });
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out.body);
    const auto result = curl_easy_perform(curl);
    if (result != CURLE_OK) {
        out.error = "连接失败或响应超出限制；上传结果可能尚未确认";
        out.body.clear();
    } else {
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        out.status = static_cast<int>(status);
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return out;
}
struct FontDownloadProgressState {
    std::atomic<std::uint32_t> bytes{0};
    std::atomic<std::uint32_t> total{0};
};
struct FontDownloadResponse {
    std::uint64_t id = 0;
    bool ok = false;
    std::string body, error;
};
FontDownloadResponse perform_font_download(FontDownloadOperation op,
                                           std::shared_ptr<FontDownloadProgressState> progress) {
    FontDownloadResponse out;
    out.id = op.id;
    if (op.cancelled && op.cancelled->load()) {
        out.error = "Download cancelled";
        return out;
    }
    auto *curl = curl_easy_init();
    if (!curl) {
        out.error = "HTTP init failed";
        return out;
    }
    curl_easy_setopt(curl, CURLOPT_URL, op.url.c_str());
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, op.kind == FontDownloadOperation::Kind::Catalog ? 20L : 180L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    struct ProgressCtx {
        network::Hold cancelled;
        std::shared_ptr<FontDownloadProgressState> progress;
        std::uint32_t expected_size = 0;
    };
    ProgressCtx pctx{op.cancelled, progress, op.expected_size};
    curl_easy_setopt(
        curl, CURLOPT_XFERINFOFUNCTION,
        +[](void *data, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) -> int {
            auto *ctx = static_cast<ProgressCtx *>(data);
            if (ctx->progress) {
                const auto total = dltotal > 0 ? static_cast<std::uint32_t>(dltotal) : ctx->expected_size;
                ctx->progress->total.store(total, std::memory_order_relaxed);
                ctx->progress->bytes.store(dlnow > 0 ? static_cast<std::uint32_t>(dlnow) : 0, std::memory_order_relaxed);
            }
            return (ctx->cancelled && ctx->cancelled->load()) ? 1 : 0;
        });
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &pctx);

    if (op.kind == FontDownloadOperation::Kind::Catalog) {
        curl_easy_setopt(
            curl, CURLOPT_WRITEFUNCTION,
            +[](char *data, size_t size, size_t count, void *opaque) -> size_t {
                auto &body = *static_cast<std::string *>(opaque);
                const size_t bytes = size * count;
                if (bytes > 65536 - body.size()) return 0;
                body.append(data, bytes);
                return bytes;
            });
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out.body);
        const auto result = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (result == CURLE_OK && status == 200) {
            out.ok = true;
        } else {
            out.body.clear();
            out.error = (op.cancelled && op.cancelled->load()) ? "Download cancelled" : "Could not load font catalog";
        }
    } else {
        const std::string tmp = op.destination_path + ".tmp";
        FILE *file = std::fopen(tmp.c_str(), "wb");
        if (!file) {
            out.error = "Cannot write to Fonts folder";
            curl_easy_cleanup(curl);
            return out;
        }
        curl_easy_setopt(
            curl, CURLOPT_WRITEFUNCTION,
            +[](char *data, size_t size, size_t count, void *opaque) -> size_t {
                return std::fwrite(data, size, count, static_cast<FILE *>(opaque));
            });
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, file);
        const auto result = curl_easy_perform(curl);
        const bool closed = std::fclose(file) == 0;
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (result == CURLE_OK && status == 200 && closed) {
            std::remove(op.destination_path.c_str());
            if (std::rename(tmp.c_str(), op.destination_path.c_str()) == 0) {
                out.ok = true;
            } else {
                std::remove(tmp.c_str());
                out.error = "Could not save font file";
            }
        } else {
            std::remove(tmp.c_str());
            out.error = (op.cancelled && op.cancelled->load()) ? "Download cancelled" : "Font download failed";
        }
    }
    curl_easy_cleanup(curl);
    return out;
}
struct Host {
    ReaderApp app;
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    std::vector<std::uint32_t> rgba = std::vector<std::uint32_t>(684 * 1216);
    std::uint64_t sequence = 0;
    std::size_t frames = 0;
    std::future<Response> network;
    std::future<FontDownloadResponse> font_download;
    std::uint64_t font_download_id = 0;
    std::shared_ptr<FontDownloadProgressState> font_progress;
    explicit Host(std::string root) : app(std::move(root)) {}
    ~Host() {
        if (texture)
            SDL_DestroyTexture(texture);
        if (renderer)
            SDL_DestroyRenderer(renderer);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
    bool init(bool headless) {
        if (!headless) {
            if (SDL_Init(SDL_INIT_VIDEO) != 0)
                return false;
            window = SDL_CreateWindow("Meta Page", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      456, 811, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
            if (!window)
                return false;
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
            if (!renderer)
                return false;
            SDL_RenderSetLogicalSize(renderer, 684, 1216);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                        SDL_TEXTUREACCESS_STREAMING, 684, 1216);
            if (!texture)
                return false;
        }
        app.set_panel_vcom_info(1850, "BT slot 470", true);
        app.set_panel_vcom_read_handler([]() -> ReaderApp::PanelVcomReadResult {
            std::printf("panel_vcom_read -> -1850 mV (BT slot 470)\n");
            return {1850, "BT slot 470", true};
        });
        app.set_panel_vcom_handler([](int mv) {
            std::printf("panel_vcom=-%d mV\n", mv);
        });
        app.set_screen_offset_handler([this](int x, int y) {
            screen_offset_x = std::clamp(x, -24, 24);
            screen_offset_y = std::clamp(y, -24, 24);
            std::printf("screen_offset=(%d, %d)\n", screen_offset_x, screen_offset_y);
            if (renderer && texture && !app.pending_frame()) {
                pixels();
                SDL_UpdateTexture(texture, nullptr, rgba.data(), 684 * 4);
                SDL_RenderClear(renderer);
                SDL_RenderCopy(renderer, texture, nullptr, nullptr);
                SDL_RenderPresent(renderer);
            }
        });
        app.set_frontlight_handler(true, [this](bool enabled, int brightness, int warmth) {
            fl_enabled = enabled;
            fl_brightness = std::clamp(brightness, 0, 100);
            fl_warmth = std::clamp(warmth, 0, 100);
            std::printf("frontlight enabled=%d brightness=%d warmth=%d\n", enabled ? 1 : 0, fl_brightness, fl_warmth);
            if (window) {
                char title[96];
                if (fl_enabled && fl_brightness > 0)
                    std::snprintf(title, sizeof(title), "Meta Page  |  Light %d%%  Warm %d%%", fl_brightness, fl_warmth);
                else
                    std::snprintf(title, sizeof(title), "Meta Page  |  Light OFF");
                SDL_SetWindowTitle(window, title);
            }
            if (renderer && texture && !app.pending_frame()) {
                pixels();
                SDL_UpdateTexture(texture, nullptr, rgba.data(), 684 * 4);
                SDL_RenderClear(renderer);
                SDL_RenderCopy(renderer, texture, nullptr, nullptr);
                SDL_RenderPresent(renderer);
            }
        });
        app.set_battery(100, false, false);
        if (!app.initialize())
            return false;
        return flush();
    }
    bool fl_enabled = false;
    int fl_brightness = 40;
    int fl_warmth = 50;
    int screen_offset_x = 0;
    int screen_offset_y = 0;
    std::vector<std::uint32_t> prev_rgba;
    bool has_prev_rgba = false;
    void pixels() {
        const auto &c = app.canvas();
        double base = 0.78;
        double lift = 0.0;
        double r_mul = 0.98, g_mul = 0.99, b_mul = 0.96;
        if (fl_enabled && fl_brightness > 0) {
            const double eff_b = (fl_brightness <= 50)
                ? (fl_brightness * 0.20 / 50.0)
                : (0.20 + (fl_brightness - 50) * 0.80 / 50.0);
            const double w = fl_warmth / 100.0;
            base = 0.76 + 0.24 * eff_b;
            lift = 16.0 * eff_b;
            // Constant-luminance cool (0%) -> neutral (50%) -> warm amber (100%)
            r_mul = 0.91 + 0.09 * w;
            g_mul = 0.97 - 0.10 * w;
            b_mul = 1.00 - 0.34 * w;
        }
        const auto clamp_u8 = [](double v) -> std::uint32_t {
            if (v < 0.0) return 0u;
            if (v > 255.0) return 255u;
            return static_cast<std::uint32_t>(v + 0.5);
        };
        const double bg_v = (c.pixel(12, 12) <= 2 && c.pixel(670, 1202) <= 2) ? 0.0 : 255.0;
        for (int y = 0; y < 1216; ++y)
            for (int x = 0; x < 684; ++x) {
                const int sx = x - screen_offset_x;
                const int sy = y - screen_offset_y;
                const double v = (sx >= 0 && sx < 684 && sy >= 0 && sy < 1216)
                    ? static_cast<double>(c.pixel(sx, sy) * 17U)
                    : bg_v;
                const auto r = clamp_u8(v * base * r_mul + lift * r_mul);
                const auto g = clamp_u8(v * base * g_mul + lift * g_mul);
                const auto b = clamp_u8(v * base * b_mul + lift * b_mul);
                rgba[y * 684 + x] = 0xff000000U | (r << 16) | (g << 8) | b;
            }
    }
    bool flush() {
        unsigned loops = 0;
        while (app.pending_frame()) {
            if (++loops > 4) {
                std::cerr << "Repeated presentation failure\n";
                return false;
            }
            const auto frame = *app.pending_frame();
            pixels();
            bool okay = true;
            if (renderer) {
                const bool animate = has_prev_rgba && prev_rgba.size() == rgba.size() &&
                    frame.purpose == FramePurpose::Body && frame.refresh != RefreshIntent::FullClean &&
                    app.page_effect() != PageEffect::Off;
                if (animate) {
                    std::vector<std::uint32_t> blend(rgba.size());
                    constexpr int steps = 10;
                    const auto effect = app.page_effect();
                    for (int step = 1; step < steps; ++step) {
                        const double progress = static_cast<double>(step) / static_cast<double>(steps);
                        for (int y = 0; y < 1216; ++y) {
                            const double ny = static_cast<double>(y) / 1216.0;
                            for (int x = 0; x < 684; ++x) {
                                const double nx = static_cast<double>(x) / 684.0;
                                double metric = 0.0;
                                if (effect == PageEffect::Ripple) {
                                    metric = frame.reverse_page_effect ? nx : (1.0 - nx);
                                } else if (effect == PageEffect::Diagonal) {
                                    metric = frame.reverse_page_effect
                                        ? 0.5 * (nx + (1.0 - ny))
                                        : 0.5 * ((1.0 - nx) + ny);
                                } else {
                                    if (frame.page_turn_origin == PageTurnOrigin::Top) metric = ny;
                                    else if (frame.page_turn_origin == PageTurnOrigin::Bottom) metric = 1.0 - ny;
                                    else metric = std::abs(ny - 0.5) * 2.0;
                                }
                                const std::size_t idx = static_cast<std::size_t>(y) * 684 + static_cast<std::size_t>(x);
                                blend[idx] = (metric <= progress) ? rgba[idx] : prev_rgba[idx];
                            }
                        }
                        SDL_UpdateTexture(texture, nullptr, blend.data(), 684 * 4);
                        SDL_RenderClear(renderer);
                        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
                        SDL_RenderPresent(renderer);
                        SDL_Delay(22);
                    }
                }
                okay = SDL_UpdateTexture(texture, nullptr, rgba.data(), 684 * 4) == 0 &&
                       SDL_RenderClear(renderer) == 0 &&
                       SDL_RenderCopy(renderer, texture, nullptr, nullptr) == 0;
                if (okay) {
                    SDL_RenderPresent(renderer);
                    prev_rgba = rgba;
                    has_prev_rgba = true;
                }
            }
            app.complete_frame(okay);
            ++frames;
            std::cout << "frame " << frames << " "
                      << (frame.refresh == RefreshIntent::FullClean ? "full" : "content")
                      << " view=" << static_cast<int>(app.view())
                      << " saved=" << (app.saved_record() ? app.saved_record()->local_revision : 0)
                      << "\n";
            if (!okay)
                return false;
            if (!app.pending_frame() && app.save_due())
                app.save_progress();
        }
        return true;
    }
    const char* preview_notice(const char* simplified, const char* traditional, const char* english) const {
        switch (app.language()) {
        case i18n::Language::TraditionalChinese: return traditional;
        case i18n::Language::English: return english;
        default: return simplified;
        }
    }
    void answer_wifi(const WifiOperation& wifi) {
        if (wifi.kind == WifiOperation::Kind::Clock) {
            app.complete_wifi(wifi.id, {}, preview_notice("桌面预览不校准设备时间，请在真机操作。", "桌面預覽不校準設備時間，請在真機操作。", "The desktop preview cannot set the device clock. Use your Read Pico."), LinkFailure::Other);
            return;
        }
        network::release(wifi.cancelled);
        if (wifi.kind == WifiOperation::Kind::Scan)
            app.complete_wifi(wifi.id, {{"Preview-2.4", -48, false}, {"Preview-Open", -67, true}}, "");
        else app.complete_wifi(wifi.id, {}, preview_notice("桌面预览不操作设备 Wi-Fi，请在真机连接。", "桌面預覽不操作設備 Wi-Fi，請在真機連接。", "The desktop preview cannot connect device Wi-Fi. Use your Read Pico."), LinkFailure::Other);
    }
    void answer_update() {
        const auto update = app.take_update_request();
        if (!update) return;
        network::release(update->cancelled);
        app.complete_update(update->id, UpdateFailure::Link, 0, "", preview_notice("桌面预览不检查固件更新，请在真机上操作。", "桌面預覽不檢查韌體更新，請在真機上操作。", "The desktop preview cannot check firmware updates. Use your Read Pico."));
    }
    void poll_network() {
        if (const auto wifi = app.take_wifi_request()) {
            answer_wifi(*wifi);
            flush();
        }
        answer_update();
        flush();
        if (network.valid() &&
            network.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            auto response = network.get();
            app.complete_network(response.id, response.status, response.body, response.error);
            flush();
        }
        if (!network.valid()) {
            auto request = app.take_network_request();
            if (request)
                network = std::async(std::launch::async, perform, std::move(*request));
        }
        if (font_download.valid()) {
            if (font_progress) {
                app.font_download_progress(font_download_id,
                                           font_progress->bytes.load(std::memory_order_relaxed),
                                           font_progress->total.load(std::memory_order_relaxed));
                flush();
            }
            if (font_download.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
                auto response = font_download.get();
                font_progress.reset();
                app.complete_font_download(response.id, response.ok, response.body, response.error);
                flush();
            }
        }
        if (!font_download.valid()) {
            if (auto req = app.take_font_download_request()) {
                font_download_id = req->id;
                font_progress = std::make_shared<FontDownloadProgressState>();
                font_download = std::async(std::launch::async, perform_font_download, std::move(*req), font_progress);
            }
        }
    }
    bool poll_portal() {
        const auto action = app.take_portal_action();
        if (action == PortalAction::Upload || action == PortalAction::UploadStation) {
            const bool station = action == PortalAction::UploadStation;
            if (!app.prepare_portal(station))
                app.show_portal({PortalPhase::Closed, "", "", "", preview_notice("无法开启传书，请稍后重试。", "無法開啟傳書，請稍後重試。", "Cannot start file transfer. Try again later."), "", 0, "", app.portal_generation()});
            else if (flush() && station)
                app.show_portal({PortalPhase::Waiting, "", "", "http://192.168.1.23/preview", "", "home-preview", 0, "", app.portal_generation()});
            else if (flush())
                app.show_portal({PortalPhase::Waiting, "MetaPage-PREVIEW", "preview0", "http://192.168.4.1", "", "", 0, "", app.portal_generation()});
        } else if (action == PortalAction::Stop)
            app.show_portal({PortalPhase::Closed, "", "", "", preview_notice("桌面预览不提供设备热点。", "桌面預覽不提供設備熱點。", "The desktop preview does not provide a device hotspot."), "", 0, "", app.portal_generation()});
        return flush();
    }
    bool gesture(Input key, bool touch = false, int x = 0, int y = 0, bool hold = false) {
        ++sequence;
        app.input({{sequence, Phase::Begin, key}, touch, x, y, false, hold});
        app.input({{sequence, Phase::End, key}, touch, x, y, false, hold});
        if (app.keyboard_visible()) app.poll_background();
        if (!flush()) return false;
        if (const auto wifi = app.take_wifi_request()) answer_wifi(*wifi);
        if (!flush()) return false;
        answer_update();
        return flush() && poll_portal();
    }
    bool scripted_gesture(Input key, bool touch = false, int x = 0, int y = 0, bool hold = false) {
        if (!gesture(key, touch, x, y, hold)) return false;
        while (app.content_busy() || std::string(app.background_state()) == "sleep-cover") {
            app.poll_background();
            if (!flush()) return false;
            SDL_Delay(1);
        }
        return flush() && poll_portal();
    }
    bool capture(const std::string &path) {
        pixels();
        auto *surface = SDL_CreateRGBSurfaceWithFormatFrom(rgba.data(), 684, 1216, 32, 684 * 4,
                                                           SDL_PIXELFORMAT_ARGB8888);
        if (!surface)
            return false;
        const bool okay = SDL_SaveBMP(surface, path.c_str()) == 0;
        SDL_FreeSurface(surface);
        return okay;
    }
    bool sleep() {
        if (!app.begin_sleep() || !flush()) { app.cancel_sleep(); return false; }
        while (!app.prepare_sleep()) {
            if (!app.sleep_pending()) { app.cancel_sleep(); return false; }
            app.poll_background();
            if (app.pending_frame() && !flush()) return false;
            SDL_Delay(1);
        }
        return flush();
    }
    bool command(const std::string &line) {
        std::istringstream input(line);
        std::string command;
        input >> command;
        if (command.empty() || command[0] == '#')
            return true;
        if (command == "k1")
            return scripted_gesture(Input::K1);
        if (command == "k2")
            return scripted_gesture(Input::K2);
        if (command == "k3")
            return scripted_gesture(Input::K3);
        if (command == "tap" || command == "hold") {
            int x, y;
            if (!(input >> x >> y))
                return false;
            return scripted_gesture(Input::TouchCenter, true, x, y, command == "hold");
        }
        if (command == "capture") {
            std::string path;
            std::getline(input >> std::ws, path);
            return capture(path);
        }
        if (command == "open") {
            std::string path;
            std::getline(input >> std::ws, path);
            return app.open_book(path) && flush();
        }
        if (command == "count") {
            while (app.background_due())
                app.background_step();
            return true;
        }
        if (command == "sleep")
            return sleep();
        if (command == "wake") {
            app.wake();
            return flush();
        }
        std::cerr << "Unknown script command: " << command << "\n";
        return false;
    }
};
}
int main(int argc, char **argv) {
    std::string root = ".local/card", book, script;
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help") {
            usage();
            return 0;
        }
        if (arg == "--headless")
            headless = true;
        else if ((arg == "--card" || arg == "--book" || arg == "--script") && i + 1 < argc) {
            auto value = argv[++i];
            if (arg == "--card")
                root = value;
            else if (arg == "--book")
                book = value;
            else
                script = value;
        } else {
            usage();
            return 2;
        }
    }
    if (headless && script.empty() && book.empty()) {
        std::cerr << "Headless run requires a book or script\n";
        return 2;
    }
    std::error_code path_error;
    root = std::filesystem::canonical(root, path_error).string();
    if (path_error) {
        std::cerr << "Cannot access card directory\n";
        return 1;
    }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    Host host(root);
    if (!host.init(headless)) {
        std::cerr << "Initialization failed: " << SDL_GetError() << "\n";
        return 1;
    }
    {
        int secs = 0, pct = -1;
        const auto power = SDL_GetPowerInfo(&secs, &pct);
        const bool charging = power == SDL_POWERSTATE_CHARGING;
        host.app.set_battery(pct >= 0 && pct <= 100 ? pct : 84, charging, false);
    }
    if (!book.empty() && (!host.app.open_book(book) || !host.flush())) {
        std::cerr << host.app.status() << "\n";
        return 1;
    }
    if (!script.empty()) {
        std::ifstream file(script);
        if (!file) {
            std::cerr << "Cannot open script\n";
            return 1;
        }
        std::string line;
        while (std::getline(file, line))
            if (!host.command(line)) {
                std::cerr << "Failed: " << line << "; " << host.app.status() << "\n";
                return 1;
            }
    }
    if (headless)
        return 0;
    bool running = true, sleep_requested = false;
    std::uint64_t mouse_sequence = 0;
    Uint8 mouse_button = 0;
    const auto contact = [&](Phase phase, int x = 0, int y = 0, bool hold = false, bool deferred = false) {
        AppInput input{{mouse_sequence, phase, Input::TouchCenter}, true, x, y, deferred, hold};
        input.continuous = true;
        host.app.input(input);
        if (phase == Phase::End || phase == Phase::Cancel) { mouse_sequence = 0; mouse_button = 0; }
    };
    while (running) {
        host.poll_network();
        host.app.poll_background();
        host.poll_portal();
        if (sleep_requested) {
            const bool ready = host.app.prepare_sleep();
            if (ready || !host.app.sleep_pending()) {
                sleep_requested = false;
                if (!ready) host.app.cancel_sleep();
            }
        }
        host.flush();
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, host.app.background_due() ? 1 : 50)) {
            if (!sleep_requested) host.app.background_step();
            continue;
        }
        if (sleep_requested && (event.type == SDL_KEYDOWN || event.type == SDL_MOUSEBUTTONDOWN ||
                                event.type == SDL_MOUSEBUTTONUP || event.type == SDL_MOUSEMOTION)) {
            if (event.type != SDL_KEYDOWN || (event.key.keysym.sym != SDLK_SPACE && event.key.keysym.sym != SDLK_RIGHT) || event.key.repeat) continue;
            host.app.cancel_sleep();
            sleep_requested = false;
            continue;
        }
        if (event.type == SDL_QUIT) {
            host.app.save_progress();
            running = false;
        } else if (event.type == SDL_WINDOWEVENT &&
                   (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                    event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
            SDL_RenderClear(host.renderer);
            SDL_RenderCopy(host.renderer, host.texture, nullptr, nullptr);
            SDL_RenderPresent(host.renderer);
        } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST && mouse_sequence) {
            contact(Phase::Cancel);
        } else if (event.type == SDL_MOUSEMOTION && mouse_sequence) {
            contact(Phase::Move, std::clamp(event.motion.x - host.screen_offset_x, 0, 683),
                    std::clamp(event.motion.y - host.screen_offset_y, 0, 1215));
        } else if (event.type == SDL_MOUSEBUTTONUP && mouse_sequence && event.button.button == mouse_button) {
            contact(Phase::End, std::clamp(event.button.x - host.screen_offset_x, 0, 683),
                    std::clamp(event.button.y - host.screen_offset_y, 0, 1215));
        } else if (event.type == SDL_MOUSEBUTTONDOWN && !mouse_sequence &&
                   (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
            const int lx = std::clamp(event.button.x - host.screen_offset_x, 0, 683);
            const int ly = std::clamp(event.button.y - host.screen_offset_y, 0, 1215);
            const bool hold = event.button.button == SDL_BUTTON_RIGHT;
            if ((hold && host.app.view() == View::Reading && host.app.can_long_press_at(lx, ly)) ||
                host.app.can_drag_selection_at(lx, ly)) {
                mouse_sequence = ++host.sequence; mouse_button = event.button.button;
                contact(Phase::Begin, lx, ly, hold);
            } else host.gesture(Input::TouchCenter, true, lx, ly, hold);
        }
        else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
            switch (event.key.keysym.sym) {
            case SDLK_UP:
            case SDLK_1:
                host.gesture(Input::K1);  // Vol+
                break;
            case SDLK_LEFT:
            case SDLK_r:
            case SDLK_2:
            case SDLK_ESCAPE:
                host.gesture(Input::K2);  // AI (Top)
                break;
            case SDLK_DOWN:
            case SDLK_3:
                host.gesture(Input::K3);  // Vol-
                break;
            case SDLK_COMMA:
                host.gesture(Input::TouchOrange);  // Orange dot
                break;
            case SDLK_PERIOD:
                host.gesture(Input::TouchLeft);    // Left pill
                break;
            case SDLK_SLASH:
                host.gesture(Input::TouchRight);   // Right pill
                break;
            case SDLK_RIGHT:
            case SDLK_SPACE:  // Power
                if (mouse_sequence) contact(Phase::Cancel, 0, 0, false, true);
                if (host.app.view() == View::Sleeping)
                    host.app.wake();
                else
                    sleep_requested = host.app.begin_sleep();
                if (!host.flush() && sleep_requested) {
                    host.app.cancel_sleep();
                    sleep_requested = false;
                }
                break;
            default:
                break;
            }
        }
    }
    return 0;
}
