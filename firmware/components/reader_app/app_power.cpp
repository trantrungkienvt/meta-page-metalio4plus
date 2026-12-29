#include "app_impl.h"
#include "default_sleep_cover.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <dirent.h>
#include <memory>
#include <new>
#include <random>
#include <sys/stat.h>
#include <unordered_map>

#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include "miniz.h"

namespace pico_page {
namespace {

constexpr int kSleepCoverWidth = 684;
constexpr int kSleepCoverHeight = 1040;
constexpr int kSleepCoverLowBatteryPercent = 20;
constexpr int kCollageThumbW = 168;
constexpr int kCollageThumbH = 240;
constexpr int kCollageMaxCovers = 15;

struct CollageBook {
    std::string rel_path;
    struct stat info{};
    std::size_t recent_rank = std::numeric_limits<std::size_t>::max();
};

bool is_collage_book_name(const std::string& name) {
    if (name.size() < 5) return false;
    auto ends_ci = [&](const char* ext, std::size_t len) {
        if (name.size() <= len) return false;
        const std::size_t off = name.size() - len;
        for (std::size_t i = 0; i < len; ++i) {
            char a = name[off + i], b = ext[i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (a != b) return false;
        }
        return true;
    };
    return ends_ci(".epub", 5) || ends_ci(".txt", 4);
}

void scan_collage_dir(const std::string& root, const std::string& rel_dir, int depth,
                      const std::unordered_map<std::string, std::size_t>& recent_rank,
                      std::vector<CollageBook>& out, std::size_t& total_count) {
    if (depth > 6 || total_count >= 500) return;
    const std::string full_dir = rel_dir.empty() ? root : (root + "/" + rel_dir);
    DIR* dir = opendir(full_dir.c_str());
    if (!dir) return;
    while (const auto* entry = readdir(dir)) {
        const char* name = entry->d_name;
        if (!name || name[0] == '.') continue;
        const std::string rel = rel_dir.empty() ? std::string(name) : (rel_dir + "/" + name);
        const std::string full = root + "/" + rel;
        struct stat st{};
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_collage_dir(root, rel, depth + 1, recent_rank, out, total_count);
        } else if (S_ISREG(st.st_mode) && is_collage_book_name(name)) {
            ++total_count;
            CollageBook item;
            item.rel_path = rel;
            item.info = st;
            if (const auto it = recent_rank.find(rel); it != recent_rank.end()) item.recent_rank = it->second;
            out.push_back(std::move(item));
            if (total_count >= 500) break;
        }
    }
    closedir(dir);
}

std::vector<std::uint8_t> synth_editorial_cover(const std::string& path) {
    std::uint32_t h = 2166136261u;
    for (unsigned char c : path) h = (h ^ c) * 16777619u;
    constexpr std::uint8_t kBgTones[6] = {3, 5, 7, 11, 13, 14};
    constexpr std::uint8_t kBandTones[6] = {7, 9, 11, 6, 8, 10};
    constexpr std::uint8_t kAccentTones[6] = {13, 14, 15, 2, 3, 2};
    const int style = static_cast<int>(h % 6u);
    const std::uint8_t bg = kBgTones[style];
    const std::uint8_t band = kBandTones[style];
    const std::uint8_t acc = kAccentTones[style];
    const int stride = (kCollageThumbW + 1) / 2;
    std::vector<std::uint8_t> pix(static_cast<std::size_t>(stride) * kCollageThumbH,
                                  static_cast<std::uint8_t>(bg | (bg << 4)));
    auto set_px = [&](int x, int y, std::uint8_t v) {
        if (x < 0 || x >= kCollageThumbW || y < 0 || y >= kCollageThumbH) return;
        auto& byte = pix[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x / 2)];
        if (x & 1) byte = static_cast<std::uint8_t>((byte & 0x0F) | ((v & 0x0F) << 4));
        else byte = static_cast<std::uint8_t>((byte & 0xF0) | (v & 0x0F));
    };
    // Subtle vertical spine groove
    for (int y = 10; y < kCollageThumbH - 10; ++y) {
        set_px(12, y, band);
        set_px(13, y, band);
    }
    // Editorial title lines & geometric band
    for (int y = 136; y < 194; ++y)
        for (int x = 22; x < kCollageThumbW - 18; ++x) set_px(x, y, band);
    for (int y = 44; y < 52; ++y)
        for (int x = 24; x < kCollageThumbW - 34; ++x) set_px(x, y, acc);
    for (int y = 62; y < 68; ++y)
        for (int x = 24; x < kCollageThumbW - 58; ++x) set_px(x, y, acc);
    for (int y = 84; y < 87; ++y)
        for (int x = 24; x < 76; ++x) set_px(x, y, acc);
    return pix;
}

inline std::uint8_t get_packed_px(const std::vector<std::uint8_t>& pix, int x, int y, int stride) {
    const auto b = pix[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x >> 1)];
    return static_cast<std::uint8_t>((x & 1) ? (b >> 4) : (b & 0x0F));
}

bool cover_border_is_pale(const std::vector<std::uint8_t>& pix) {
    const int stride = (kCollageThumbW + 1) / 2;
    int sum = 0, count = 0;
    for (int i = 0; i < 24; ++i) {
        const int x = i * (kCollageThumbW - 1) / 23;
        const int y = i * (kCollageThumbH - 1) / 23;
        sum += get_packed_px(pix, x, 1, stride);
        sum += get_packed_px(pix, x, kCollageThumbH - 2, stride);
        sum += get_packed_px(pix, 1, y, stride);
        sum += get_packed_px(pix, kCollageThumbW - 2, y, stride);
        count += 4;
    }
    return sum >= count * 12;
}

std::uint8_t canvas_get_px(const graphics::Canvas& canvas, int x, int y) {
    if (x < 0 || x >= canvas.width() || y < 0 || y >= canvas.height()) return 15;
    const auto b = canvas.data()[static_cast<std::size_t>(y) * canvas.stride() + static_cast<std::size_t>(x >> 1)];
    return static_cast<std::uint8_t>((x & 1) ? (b >> 4) : (b & 0x0F));
}

bool draw_default_sleep_cover(graphics::Canvas& canvas) {
    if (canvas.width() != kSleepCoverWidth || canvas.height() < kSleepCoverHeight) return false;
    std::unique_ptr<tinfl_decompressor> decoder(new (std::nothrow) tinfl_decompressor);
    if (!decoder) return false;
    tinfl_init(decoder.get());
    const std::size_t cover_bytes = std::size_t(canvas.stride()) * kSleepCoverHeight;
    std::size_t input_bytes = sizeof(kDefaultSleepCover);
    std::size_t output_bytes = cover_bytes;
    auto* pixels = canvas.data();
    const auto status = tinfl_decompress(decoder.get(), kDefaultSleepCover, &input_bytes,
        pixels, pixels, &output_bytes, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    if (status == TINFL_STATUS_DONE && input_bytes == sizeof(kDefaultSleepCover) && output_bytes == cover_bytes)
        return true;
    canvas.clear();
    return false;
}

}

void ReaderApp::Impl::prepare_custom_sleep(bool sleeping) {
    ContentJob::Request request;
    request.kind = ContentJob::Kind::LockScreen; request.root = root;
    request.sleep_image = settings.sleep_image; request.generation = counting_generation;
    request.sleep_overlay = settings.sleep_overlay;
    request.lock_screen_prepare = !sleeping; request.preview = sleeping;
    request.lock_screen_shown = custom_rotation_shown;
    if (!sleeping) {
        ++custom_prepare_attempts;
        custom_retry_at = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    }
    if (sleeping) {
        if (!custom_sleep_deadline) custom_sleep_deadline = std::chrono::steady_clock::now() + kLockScreenPrepareBudget;
        request.lock_screen_deadline = *custom_sleep_deadline;
        custom_sleep_attempted = true; custom_sleep_image.reset(); custom_notice.clear();
        custom_notice_pending = false; custom_rotation_name.clear();
        if (std::chrono::steady_clock::now() >= *custom_sleep_deadline) { custom_notice = tr("休眠图片准备超时"); return; }
    }
    if (sleeping && settings.sleep_overlay) {
#ifdef ESP_PLATFORM
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < 342U * 1216 + 768U * 1024 ||
            heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < 342U * 1216) {
            custom_notice = tr("图片准备内存不足"); return;
        }
#endif
        request.lock_background = std::make_shared<graphics::Canvas>(canvas);
        if (sleep_wait_footer && view == sleep_wait_view)
            std::memcpy(request.lock_background->data() + 342 * footer_top, sleep_wait_footer.get(), kSleepWaitFooterBytes);
        if (view == View::Reading) {
            const int top = reading_status_top();
            request.lock_background->fill_rect(0, top, 684, 1216 - top, 15);
        }
    }
    counting_job = std::make_unique<ContentJob>(std::move(request));
    if (!counting_job->start()) {
        counting_job.reset();
        if (sleeping) custom_notice = tr("休眠图片暂时无法准备");
    }
}

void ReaderApp::Impl::draw_power(const std::string& preview_notice) {
    view = View::PowerSettings;
    hits.clear(); canvas.clear(); header(tr("电源与休眠"), Back, tr("设置"));
    const bool en = settings.language == i18n::Language::English;
    text(ui, en ? "SLEEP SCREEN STYLE" : tr("休眠画面"), 24, 96, 19, 636, 3, false);

    const int style_actions[] = {SleepCover, SleepReading, SleepSimple, SleepCustom};
    const char* style_values[] = {"cover", "reading", "simple", "custom"};
    const char* style_labels[] = {tr("书籍封面"), tr("保留正文"), tr("简洁屏保"), tr("自定义图片")};
    for (int i = 0; i < 4; ++i) {
        const int x = 24 + (i % 2) * 324, y = 126 + (i / 2) * 64;
        const bool selected = draft.sleep_screen == style_values[i];
        button(style_actions[i], style_labels[i], x, y, 312, 54, selected, 22, selected);
    }
    const bool collage_selected = draft.sleep_screen == "collage";
    button(SleepCollage, en ? "Bookshelf collage" : "书架拼贴", 24, 254, 636, 54, collage_selected, 22, collage_selected);

    int timers_top = 384;
    if (draft.sleep_screen == "collage") {
        constexpr int cy = 324, row_h = 66;
        outline(24, cy, 636, row_h * 3, 2, 1);
        canvas.fill_rect(42, cy + row_h - 1, 600, 1, 9);
        canvas.fill_rect(42, cy + row_h * 2 - 1, 600, 1, 9);

        // Row 1: Collage layout (Grid | Stack | 35mm)
        const int mid0 = cy + row_h / 2;
        text(ui, en ? "Layout" : "拼贴样式", 42, top_for_middle(ui, 22, mid0), 22, 220, 1, false);
        constexpr int lsw = 330, lsh = 44, lsx = 642 - lsw, third = lsw / 3;
        const int lsy = mid0 - lsh / 2;
        const char* style_keys[3] = {"grid", "stack", "film"};
        const char* style_lbls[3] = {
            en ? "Grid" : "网格",
            en ? "Stack" : "层叠",
            en ? "35mm" : "胶片"
        };
        const int style_ids[3] = {SleepCollageStyleGrid, SleepCollageStyleStack, SleepCollageStyleFilm};
        const std::string active_style = (draft.collage_style == "stack" || draft.collage_style == "film")
            ? draft.collage_style : "grid";
        for (int i = 0; i < 3; ++i) {
            const int seg_x = lsx + i * third;
            const int seg_w = (i == 2) ? (lsw - third * 2) : third;
            const bool active = active_style == style_keys[i];
            if (active) canvas.fill_rect(seg_x, lsy, seg_w, lsh, 1);
            center_font(active ? ui_bold : ui, style_lbls[i], seg_x, top_for_middle(active ? ui_bold : ui, 19, mid0),
                        seg_w, 19, active ? 15 : 1, false);
            hits.push_back({seg_x, cy, seg_w, row_h, style_ids[i]});
        }
        outline(lsx, lsy, lsw, lsh, 2, 1);
        canvas.fill_rect(lsx + third, lsy, 2, lsh, 1);
        canvas.fill_rect(lsx + third * 2, lsy, 2, lsh, 1);

        // Row 2: Cover order (Recent | Random)
        const int mid1 = cy + row_h + row_h / 2;
        text(ui, en ? "Cover order" : "封面排序", 42, top_for_middle(ui, 22, mid1), 22, 300, 1, false);
        constexpr int sw = 244, sh = 44, sx = 642 - sw, half = sw / 2;
        const int sy = mid1 - sh / 2;
        const bool is_random = draft.collage_mode == "random";
        if (!is_random) {
            canvas.fill_rect(sx, sy, half, sh, 1);
            center_font(ui_bold, en ? "Recent" : "最近", sx, top_for_middle(ui_bold, 20, mid1), half, 20, 15, false);
            center_font(ui, en ? "Random" : "随机", sx + half, top_for_middle(ui, 20, mid1), half, 20, 1, false);
        } else {
            canvas.fill_rect(sx + half, sy, half, sh, 1);
            center_font(ui, en ? "Recent" : "最近", sx, top_for_middle(ui, 20, mid1), half, 20, 1, false);
            center_font(ui_bold, en ? "Random" : "随机", sx + half, top_for_middle(ui_bold, 20, mid1), half, 20, 15, false);
        }
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + half, sy, 2, sh, 1);
        hits.push_back({sx, cy + row_h, half, row_h, SleepCollageRecent});
        hits.push_back({sx + half, cy + row_h, half, row_h, SleepCollageRandom});

        // Row 3: Custom title (tap to edit)
        const int mid2 = cy + row_h * 2 + row_h / 2;
        text(ui, en ? "Title" : "标题文字", 42, top_for_middle(ui, 22, mid2), 22, 200, 1, false);
        const std::string title_val = draft.collage_title.empty()
            ? (en ? "Hidden" : "隐藏")
            : draft.collage_title;
        const std::string shown_title = title_val + " ›";
        const int tw = std::min(text_width(ui_bold, shown_title, 21) + 4, 360);
        text(draft.collage_title.empty() ? ui : ui_bold, shown_title, 642 - tw, top_for_middle(ui_bold, 21, mid2),
             21, tw, draft.collage_title.empty() ? 3 : 1, false);
        hits.push_back({24, cy + row_h * 2, 636, row_h, SleepCollageTitle});

        button(SleepCollagePreview, en ? "Preview collage" : "预览书架拼贴", 24, cy + row_h * 3 + 12, 636, 52, false, 21, false);
        timers_top = 606;
    } else if (draft.sleep_screen == "custom") {
        button(SleepChoose, tr("选择图片 / 轮播"), 24, 324, 312, 58, false, 21, false);
        button(SleepPreview, tr("预览"), 348, 324, 312, 58, false, 21, false);
        text(ui, draft.sleep_image.empty() ? tr("按文件名轮播") : draft.sleep_image, 24, 394, 19, 636, 3, false);
        value_row(SleepOverlay, tr("叠加当前画面"), tr("点按切换"), draft.sleep_overlay ? tr("开") : tr("关"), 424, 78, true, false);
        timers_top = 528;
    } else if (draft.sleep_screen == "cover") {
        note(tr("无可用封面时显示书名与作者。"), 326);
    } else if (draft.sleep_screen == "reading") {
        note(tr("保留当前正文，并显示休眠提示。"), 326);
    } else {
        note(tr("显示书名、阅读位置与唤醒提示。"), 326);
    }

    text(ui, en ? "POWER TIMERS" : "休眠与关机计时", 24, timers_top, 19, 636, 3, false);
    const int box_y = timers_top + 30;
    outline(24, box_y, 636, 184, 2, 1);
    canvas.fill_rect(42, box_y + 91, 600, 2, 9);

    auto draw_timer_row = [&](int ry, const char* title, const char* sub, const std::string& val, int less_id, int more_id) {
        const int mid = ry + 45;
        text(ui, title, 42, top_for_middle(ui, 24, mid - 14), 24, 310, 1, false);
        text(ui, sub, 42, top_for_middle(ui, 19, mid + 16), 19, 310, 3, false);
        constexpr int sx = 384, sw = 258, sh = 54, op_w = 54;
        const int sy = mid - sh / 2;
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + op_w, sy, 2, sh, 1);
        canvas.fill_rect(sx + sw - op_w, sy, 2, sh, 1);
        center_font(ui_bold, "−", sx, top_for_middle(ui_bold, 28, mid), op_w, 28, 1, false);
        center_font(ui_bold, val, sx + op_w, top_for_middle(ui_bold, 23, mid), sw - op_w * 2, 23, 1, false);
        center_font(ui_bold, "+", sx + sw - op_w, top_for_middle(ui_bold, 28, mid), op_w, 28, 1, false);
        hits.push_back({sx, ry, op_w + 10, 90, less_id});
        hits.push_back({sx + sw - op_w - 10, ry, op_w + 10, 90, more_id});
    };
    const std::string sleep_val = draft.auto_sleep_minutes
        ? (en ? (std::to_string(draft.auto_sleep_minutes) + " min") : trf("{minutes} 分钟", {{"minutes", std::to_string(draft.auto_sleep_minutes)}}))
        : std::string(tr("关闭"));
    const std::string off_val = draft.auto_power_off_minutes
        ? (en ? (std::to_string(draft.auto_power_off_minutes) + " min") : trf("{minutes} 分钟", {{"minutes", std::to_string(draft.auto_power_off_minutes)}}))
        : std::string(tr("关闭"));
    draw_timer_row(box_y, tr("自动休眠"), en ? "Light sleep (0 – 60 min)" : "轻度休眠 (0–60 分钟)", sleep_val, SleepLess, SleepMore);
    draw_timer_row(box_y + 92, en ? "Auto Power Off" : "自动关机", en ? "Shut down (0 – 360 min)" : "自动关机 (0–360 分钟)", off_val, PowerOffLess, PowerOffMore);

    note(preview_notice.empty() ? tr("按电源键唤醒；保存失败时不进入休眠。") : preview_notice,
         box_y + 202);
    button(PowerMenu, tr("关机 / 重启"), 24, 964, 636, 82, false, 24, false);
    button(Back, tr("取消"), 24, 1072, 310, 82, false, 24, false);
    button(PowerSave, tr("保存设置"), 350, 1072, 310, 82, true, 24, true);
}

void ReaderApp::Impl::draw_collage_sleep(const std::string &mode, const std::string &title, const std::string &style) {
    canvas.clear();
    std::unordered_map<std::string, std::size_t> recent_rank;
    std::string recent_err;
    const auto recents = store.load_recent_books(recent_err, {});
    for (std::size_t i = 0; i < recents.size(); ++i) {
        if (!recents[i].path.empty() && recent_rank.find(recents[i].path) == recent_rank.end())
            recent_rank[recents[i].path] = i;
    }

    std::vector<CollageBook> books;
    std::size_t total_books = 0;
    if (card_available) {
        for (const auto& lib_root : settings.library_roots) {
            scan_collage_dir(root, lib_root, 0, recent_rank, books, total_books);
        }
    }

    if (books.empty()) {
        outline(56, 56, 572, 1104, 3, 1);
        cover_title(title.empty() ? "Meta Page" : title, 112, 420, 460, 260, 64);
        text(ui, settings.language == i18n::Language::English ? "No books found in Library" : "书库暂无书籍",
             112, 720, 24, 460, 3, false);
        return;
    }

    if (mode == "random") {
        const std::uint32_t seed = static_cast<std::uint32_t>(std::time(nullptr)) ^ (++collage_random_seed * 2654435761u);
        std::mt19937 rng(seed);
        std::shuffle(books.begin(), books.end(), rng);
    } else {
        std::sort(books.begin(), books.end(), [](const CollageBook& a, const CollageBook& b) {
            if (a.recent_rank != b.recent_rank) return a.recent_rank < b.recent_rank;
            return a.rel_path < b.rel_path;
        });
    }

    // Shared helpers for Stack & 35mm Film styles
    constexpr int kBayer4[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
    };
    auto blit_cover_rect = [&](const std::vector<std::uint8_t>& pix, int src_w, int src_h,
                               int dx, int dy, int dw, int dh) {
        if (dw <= 0 || dh <= 0 || src_w <= 0 || src_h <= 0) return;
        const int s_stride = (src_w + 1) / 2;
        if (pix.size() < static_cast<std::size_t>(s_stride) * src_h) return;
        const int x0 = std::max(0, dx), x1 = std::min(684, dx + dw);
        const int y0 = std::max(0, dy), y1 = std::min(1216, dy + dh);
        for (int py = y0; py < y1; ++py) {
            const float sy = static_cast<float>(py - dy) * static_cast<float>(src_h - 1) / std::max(1, dh - 1);
            const int iy = std::clamp(static_cast<int>(sy), 0, src_h - 1);
            const int ny = std::min(iy + 1, src_h - 1);
            const float fy = sy - static_cast<float>(iy);
            for (int px = x0; px < x1; ++px) {
                const float sx = static_cast<float>(px - dx) * static_cast<float>(src_w - 1) / std::max(1, dw - 1);
                const int ix = std::clamp(static_cast<int>(sx), 0, src_w - 1);
                const int nx = std::min(ix + 1, src_w - 1);
                const float fx = sx - static_cast<float>(ix);
                const float a = get_packed_px(pix, ix, iy, s_stride) * (1.f - fx) +
                                get_packed_px(pix, nx, iy, s_stride) * fx;
                const float b = get_packed_px(pix, ix, ny, s_stride) * (1.f - fx) +
                                get_packed_px(pix, nx, ny, s_stride) * fx;
                const int g = std::clamp(static_cast<int>(a * (1.f - fy) + b * fy + 0.5f), 0, 15);
                canvas.pixel(px, py, static_cast<std::uint8_t>(g));
            }
        }
    };
    auto draw_rounded_fill = [&](int x, int y, int w, int h, int r, std::uint8_t color) {
        const int x0 = std::max(0, x), x1 = std::min(684, x + w);
        const int y0 = std::max(0, y), y1 = std::min(1216, y + h);
        const float rf = static_cast<float>(r);
        for (int py = y0; py < y1; ++py) {
            const float v = static_cast<float>(py - y) + 0.5f;
            const float cy = std::max(rf - v, v - (static_cast<float>(h) - rf));
            for (int px = x0; px < x1; ++px) {
                const float u = static_cast<float>(px - x) + 0.5f;
                const float cx = std::max(rf - u, u - (static_cast<float>(w) - rf));
                if (cx <= 0.f || cy <= 0.f || cx * cx + cy * cy <= rf * rf)
                    canvas.pixel(px, py, color);
            }
        }
    };
    auto draw_rect_shadow = [&](int x, int y, int w, int h, int ox, int oy, int spread) {
        const int sx = x + ox, sy = y + oy;
        const int x0 = std::max(0, sx - spread), x1 = std::min(684, sx + w + spread);
        const int y0 = std::max(0, sy - spread), y1 = std::min(1216, sy + h + spread);
        const float sp = static_cast<float>(spread);
        for (int py = y0; py < y1; ++py) {
            const float dy = py < sy ? static_cast<float>(sy - py) : (py >= sy + h ? static_cast<float>(py - (sy + h - 1)) : 0.f);
            for (int px = x0; px < x1; ++px) {
                const float dx = px < sx ? static_cast<float>(sx - px) : (px >= sx + w ? static_cast<float>(px - (sx + w - 1)) : 0.f);
                const float dist = std::sqrt(dx * dx + dy * dy);
                if (dist >= sp) continue;
                const float fade = dist <= 0.f ? 1.f : (sp - dist) / sp;
                const float tone_f = 15.f - 4.5f * fade * fade;
                const int lo = std::clamp(static_cast<int>(std::floor(tone_f)), 0, 15);
                const float frac = tone_f - static_cast<float>(lo);
                const std::uint8_t dithered = static_cast<std::uint8_t>(
                    std::min(15, lo + (frac * 16.f > static_cast<float>(kBayer4[py & 3][px & 3]) ? 1 : 0)));
                if (dithered < canvas_get_px(canvas, px, py)) canvas.pixel(px, py, dithered);
            }
        }
    };
    auto book_display_meta = [&](const std::string& rel_path) -> std::pair<std::string, std::string> {
        std::string btitle, bauthor;
        if (has_book() && rel_path == book_path) {
            btitle = document.metadata().title;
            bauthor = document.metadata().author;
        }
        if (btitle.empty() || bauthor.empty()) {
            const auto it = book_metadata.find(rel_path);
            if (it != book_metadata.end()) {
                if (btitle.empty()) btitle = it->second.title;
                if (bauthor.empty()) bauthor = it->second.author;
            }
        }
        if ((btitle.empty() || bauthor.empty()) && card_available && !txt_name(rel_path)) {
            Entry tmp;
            tmp.path = rel_path;
            const auto slash = rel_path.find_last_of('/');
            tmp.name = slash == std::string::npos ? rel_path : rel_path.substr(slash + 1);
            load_metadata(tmp);
            if (btitle.empty()) btitle = tmp.title;
            if (bauthor.empty()) bauthor = tmp.author;
        }
        if (btitle.empty()) {
            const auto slash = rel_path.find_last_of('/');
            btitle = slash == std::string::npos ? rel_path : rel_path.substr(slash + 1);
            const auto dot = btitle.find_last_of('.');
            if (dot != std::string::npos && dot > 0) btitle.resize(dot);
        }
        return {btitle, bauthor};
    };
    const bool hero_is_active = has_book() && books[0].rel_path == book_path;
    int hero_pct = -1;
    std::string hero_chapter;
    if (hero_is_active && page.end > page.start) {
        hero_pct = std::clamp(book_percent_value(page.start, page.end), 0, 100);
        hero_chapter = chapter_label();
    } else if (card_available) {
        const auto recalled = store.recalled_position(books[0].rel_path, settings.language);
        hero_chapter = recalled.first;
        if (!recalled.second.empty()) {
            char* endp = nullptr;
            const long parsed = std::strtol(recalled.second.c_str(), &endp, 10);
            if (endp != recalled.second.c_str() && parsed >= 0 && parsed <= 100)
                hero_pct = static_cast<int>(parsed);
        }
    }
    const bool en = settings.language == i18n::Language::English;
    const std::string brand = title.empty() ? "META PAGE" : title;

    if (style == "stack") {
        // Cascading Vinyl Sleeve / Book Stack v2 (5 overlapping orthogonal layers + full metadata & chapter)
        constexpr std::size_t kStackLayers = 5;
        const std::size_t count = std::min<std::size_t>(books.size(), kStackLayers);
        constexpr int kFrontW = 468, kFrontH = 516, kFrontX = (684 - kFrontW) / 2, kFrontY = 286;
        constexpr int kStepY = 50, kStepW = 44, kMat = 14;

        // Draw back sleeves from furthest (count-1) to 1
        for (int idx = static_cast<int>(count) - 1; idx >= 1; --idx) {
            const int cw = kFrontW - idx * kStepW;
            const int cx = (684 - cw) / 2;
            const int cy = kFrontY - idx * kStepY;
            const int ch = kStepY + 38;
            draw_rect_shadow(cx, cy, cw, ch, 0, 5, 10);
            canvas.fill_rect(cx, cy, cw, ch, 15);
            std::vector<std::uint8_t> pix;
            if (!txt_name(books[idx].rel_path))
                pix = cover_pixels(books[idx].rel_path, books[idx].info, kCollageThumbW, kCollageThumbH, true);
            if (pix.size() != static_cast<std::size_t>((kCollageThumbW + 1) / 2) * kCollageThumbH)
                pix = synth_editorial_cover(books[idx].rel_path);
            const int inner_w = cw - kMat * 2;
            const int full_inner_h = inner_w * 4 / 3;
            blit_cover_rect(pix, kCollageThumbW, kCollageThumbH, cx + kMat, cy + kMat, inner_w, full_inner_h);
            outline(cx, cy, cw, ch, 2, 1);
            outline(cx + kMat, cy + kMat, inner_w, std::max(8, ch - kMat), 1, 8);
        }

        // Draw front-most hero book card at higher resolution
        draw_rect_shadow(kFrontX, kFrontY, kFrontW, kFrontH, 0, 10, 14);
        canvas.fill_rect(kFrontX, kFrontY, kFrontW, kFrontH, 15);
        constexpr int kHeroW = 336, kHeroH = 448;
        std::vector<std::uint8_t> hero_pix;
        if (!txt_name(books[0].rel_path))
            hero_pix = cover_pixels(books[0].rel_path, books[0].info, kHeroW, kHeroH, true);
        if (hero_pix.size() == static_cast<std::size_t>((kHeroW + 1) / 2) * kHeroH) {
            blit_cover_rect(hero_pix, kHeroW, kHeroH, kFrontX + kMat, kFrontY + kMat,
                            kFrontW - kMat * 2, kFrontH - kMat * 2);
        } else {
            auto fallback_pix = synth_editorial_cover(books[0].rel_path);
            blit_cover_rect(fallback_pix, kCollageThumbW, kCollageThumbH, kFrontX + kMat, kFrontY + kMat,
                            kFrontW - kMat * 2, kFrontH - kMat * 2);
        }
        outline(kFrontX, kFrontY, kFrontW, kFrontH, 2, 1);
        outline(kFrontX + kMat, kFrontY + kMat, kFrontW - kMat * 2, kFrontH - kMat * 2, 1, 9);

        // Bottom Swiss Gallery Metadata & Reading Status Block
        const auto [btitle, bauthor] = book_display_meta(books[0].rel_path);
        int title_sz = 36;
        while (title_sz > 24 && text_width(ui_bold, btitle, title_sz) > 588) title_sz -= 2;
        center_font(ui_bold, btitle, 44, 836, 596, title_sz, 1, false);

        if (!bauthor.empty()) {
            int auth_sz = 21;
            while (auth_sz > 17 && text_width(ui, bauthor, auth_sz) > 556) auth_sz -= 1;
            center_font(ui, bauthor, 64, 888, 556, auth_sz, 5, false);
        }

        // Subtle hairline divider + currently reading chapter name
        canvas.fill_rect(252, 926, 180, 1, 10);
        if (!hero_chapter.empty()) {
            center_font(ui, hero_chapter, 54, 944, 576, 20, 3, false);
        }

        // Minimalist horizontal progress bar + %
        if (hero_pct >= 0) {
            constexpr int bar_x = 96, bar_w = 420, bar_y = 1002;
            canvas.fill_rect(bar_x, bar_y + 3, bar_w, 4, 11);
            const int fill_w = std::max(10, bar_w * hero_pct / 100);
            draw_rounded_fill(bar_x, bar_y, fill_w, 10, 5, 1);
            const std::string pct_str = std::to_string(hero_pct) + "%";
            text(ui_bold, pct_str, bar_x + bar_w + 18, top_for_middle(ui_bold, 21, bar_y + 5), 21, 72, 1, false);
        } else {
            canvas.fill_rect(192, 1006, 300, 2, 11);
        }

        // Pagination dots (● ○ ○ ○ ○)
        const int dots = static_cast<int>(count);
        constexpr int dot_step = 26, dot_r = 6;
        const int dots_w = (dots - 1) * dot_step;
        const int dot_start_x = (684 - dots_w) / 2;
        constexpr int dot_y = 1072;
        for (int i = 0; i < dots; ++i) {
            const int cx = dot_start_x + i * dot_step;
            for (int dy = -dot_r; dy <= dot_r; ++dy) {
                for (int dx = -dot_r; dx <= dot_r; ++dx) {
                    const int d2 = dx * dx + dy * dy;
                    if (i == 0) {
                        if (d2 <= dot_r * dot_r) canvas.pixel(cx + dx, dot_y + dy, 1);
                    } else {
                        if (d2 <= dot_r * dot_r && d2 >= (dot_r - 2) * (dot_r - 2))
                            canvas.pixel(cx + dx, dot_y + dy, 3);
                    }
                }
            }
        }

        const std::string footer_str = brand + "  ·  " + std::to_string(total_books) +
            (en ? (total_books == 1 ? " BOOK" : " BOOKS") : " 本");
        center_font(ui, footer_str, 40, 1134, 604, 19, 5, false);
        return;
    }

    if (style == "film") {
        // 35mm Film Contact Sheet (Dark-Mode E-Ink)
        canvas.clear(0);

        // Left & right white film sprocket holes
        for (int k = 0; k < 14; ++k) {
            const int sy = 22 + k * 84;
            draw_rounded_fill(22, sy, 34, 22, 5, 15);
            draw_rounded_fill(628, sy, 34, 22, 5, 15);
        }

        // Top film stock header marking
        const std::string stock_hdr = brand + " 400   ·   ISO 16G   ·   35MM";
        center_font(ui, stock_hdr, 76, 30, 532, 18, 12, false);

        // 2x3 film contact grid (6 library book covers)
        constexpr int kCols = 2, kRows = 3;
        constexpr int kFrameW = 226, kFrameH = 308, kGapX = 24, kGapY = 36;
        constexpr int kStartX = (684 - (kCols * kFrameW + kGapX)) / 2;
        constexpr int kStartY = 98;
        constexpr int kInset = 14;
        const std::size_t count = std::min<std::size_t>(books.size(), static_cast<std::size_t>(kCols * kRows));

        for (int i = 0; i < kCols * kRows; ++i) {
            const int r = i / kCols, c = i % kCols;
            const int fx = kStartX + c * (kFrameW + kGapX);
            const int fy = kStartY + r * (kFrameH + kGapY);

            // Film frame number in top rebate (pixel-drawn ▶ vertically centered with ASCII frame code)
            const int label_mid = fy - 12;
            for (int ty = 0; ty < 9; ++ty) {
                const int half = ty <= 4 ? ty : 8 - ty;
                for (int tx = 0; tx <= half; ++tx)
                    canvas.pixel(fx + 4 + tx, label_mid - 4 + ty, 11);
            }
            char fnum[16];
            std::snprintf(fnum, sizeof(fnum), "%02dA", i + 1);
            text(ui, fnum, fx + 14, top_for_middle(ui, 16, label_mid), 16, 100, 11, false);

            // Outer thin film frame border
            outline(fx, fy, kFrameW, kFrameH, 1, 9);

            const std::size_t bidx = static_cast<std::size_t>(i) % count;
            std::vector<std::uint8_t> pix;
            if (!txt_name(books[bidx].rel_path))
                pix = cover_pixels(books[bidx].rel_path, books[bidx].info, kCollageThumbW, kCollageThumbH, true);
            if (pix.size() != static_cast<std::size_t>((kCollageThumbW + 1) / 2) * kCollageThumbH)
                pix = synth_editorial_cover(books[bidx].rel_path);

            const int ix = fx + kInset, iy = fy + kInset;
            const int iw = kFrameW - kInset * 2, ih = kFrameH - kInset * 2;
            canvas.fill_rect(ix - 3, iy - 3, iw + 6, ih + 6, 14);
            blit_cover_rect(pix, kCollageThumbW, kCollageThumbH, ix, iy, iw, ih);

            if (i == 0) {
                // White 4-corner viewfinder crop brackets around featured book
                constexpr int pad = 7, arm = 24, th = 3;
                const int lx = fx - pad, rx = fx + kFrameW + pad;
                const int ty = fy - pad, by = fy + kFrameH + pad;
                canvas.fill_rect(lx, ty, arm, th, 15);
                canvas.fill_rect(lx, ty, th, arm, 15);
                canvas.fill_rect(rx - arm, ty, arm, th, 15);
                canvas.fill_rect(rx - th, ty, th, arm, 15);
                canvas.fill_rect(lx, by - th, arm, th, 15);
                canvas.fill_rect(lx, by - arm, th, arm, 15);
                canvas.fill_rect(rx - arm, by - th, arm, th, 15);
                canvas.fill_rect(rx - th, by - arm, th, arm, 15);

                // Inverted white pill badge at bottom of frame 0
                const std::string pill = hero_pct >= 0
                    ? (std::to_string(hero_pct) + "% · NOW READING")
                    : (en ? "NOW READING" : "正在阅读");
                const int pw = std::min(kFrameW - 12, std::max(140, text_width(ui_bold, pill, 15) + 22));
                const int ph = 28;
                const int px = fx + (kFrameW - pw) / 2;
                const int py = fy + kFrameH - ph / 2 - 4;
                draw_rounded_fill(px, py, pw, ph, 6, 15);
                center_font(ui_bold, pill, px, top_for_middle(ui_bold, 15, py + ph / 2), pw, 15, 0, false);
            }
        }

        const std::string roll_footer = "ROLL 01  ·  " + std::to_string(total_books) +
            (en ? (total_books == 1 ? " BOOK  ·  SLEEPING" : " BOOKS  ·  SLEEPING") : " 本  ·  休眠中");
        center_font(ui, roll_footer, 76, 1144, 532, 19, 13, false);
        return;
    }

    const std::size_t cover_count = std::min<std::size_t>(books.size(), kCollageMaxCovers);
    struct LoadedCover {
        std::vector<std::uint8_t> pixels;
        bool pale = false;
    };
    std::vector<LoadedCover> loaded;
    loaded.reserve(cover_count);
    for (std::size_t i = 0; i < cover_count; ++i) {
        LoadedCover lc;
        if (!txt_name(books[i].rel_path)) {
            lc.pixels = cover_pixels(books[i].rel_path, books[i].info, kCollageThumbW, kCollageThumbH, true);
        }
        if (lc.pixels.size() != static_cast<std::size_t>((kCollageThumbW + 1) / 2) * kCollageThumbH) {
            lc.pixels = synth_editorial_cover(books[i].rel_path);
        }
        lc.pale = cover_border_is_pale(lc.pixels);
        loaded.push_back(std::move(lc));
    }

    // 15-degree rotated bookshelf collage grid (matching kiikoread proportions on 684x1216)
    constexpr float kCoverW = 224.f, kCoverH = 320.f, kGap = 18.f, kRadius = 14.f;
    constexpr float kCos = 0.9659258263f, kSin = 0.2588190451f;
    constexpr int kRows = 5, kCols = 5;
    const int thumb_stride = (kCollageThumbW + 1) / 2;

    struct Tile { float x, y; std::size_t idx; };
    std::vector<Tile> tiles;
    tiles.reserve(kRows * kCols);
    std::size_t cursor = 0;
    const float grid_h = kRows * kCoverH + (kRows - 1) * kGap;
    for (int r = 0; r < kRows; ++r) {
        const float ty = -grid_h * 0.5f + r * (kCoverH + kGap);
        const float row_shift = (r & 1) ? -112.f : 0.f;
        const float start_x = -620.f + row_shift;
        for (int c = 0; c < kCols; ++c) {
            const float tx = start_x + c * (kCoverW + kGap);
            tiles.push_back({tx, ty, (cursor++) % loaded.size()});
        }
    }

    auto inside_rounded = [](float u, float v) -> bool {
        if (u < 0.f || v < 0.f || u >= kCoverW || v >= kCoverH) return false;
        const float cx = std::max(kRadius - u, u - (kCoverW - kRadius));
        const float cy = std::max(kRadius - v, v - (kCoverH - kRadius));
        return cx <= 0.f || cy <= 0.f || cx * cx + cy * cy <= kRadius * kRadius;
    };
    auto on_rounded_edge = [](float u, float v) -> bool {
        constexpr float inset = 1.6f;
        if (u < inset || v < inset || u >= kCoverW - inset || v >= kCoverH - inset) return true;
        const float cx = std::max(kRadius - u, u - (kCoverW - kRadius));
        const float cy = std::max(kRadius - v, v - (kCoverH - kRadius));
        return cx > 0.f && cy > 0.f && cx * cx + cy * cy >= (kRadius - inset) * (kRadius - inset);
    };

    // Pass 1: soft Bayer-dithered drop shadows behind each tile
    for (const auto& t : tiles) {
        const float x0 = 342.f + kCos * t.x - kSin * t.y + 4.f;
        const float y0 = 608.f + kSin * t.x + kCos * t.y + 7.f;
        constexpr float spread = 10.f;
        const int left = std::max(0, static_cast<int>(std::floor(x0 - kSin * kCoverH - spread)));
        const int right = std::min(684, static_cast<int>(std::ceil(x0 + kCos * kCoverW + spread)));
        const int top = std::max(0, static_cast<int>(std::floor(y0 - spread)));
        const int bottom = std::min(1216, static_cast<int>(std::ceil(y0 + kSin * kCoverW + kCos * kCoverH + spread)));
        if (left >= right || top >= bottom) continue;
        for (int py = top; py < bottom; ++py) {
            for (int px = left; px < right; ++px) {
                const float dx = px + 0.5f - x0, dy = py + 0.5f - y0;
                const float u = kCos * dx + kSin * dy;
                const float v = -kSin * dx + kCos * dy;
                const float qx = std::fabs(u - kCoverW * 0.5f) - (kCoverW * 0.5f - kRadius);
                const float qy = std::fabs(v - kCoverH * 0.5f) - (kCoverH * 0.5f - kRadius);
                const float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f);
                const float dist = std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.f) - kRadius;
                if (dist >= spread) continue;
                const float fade = dist <= 0.f ? 1.f : (spread - dist) / spread;
                const float tone_f = 15.f - 4.2f * fade * fade;
                const int lo = std::clamp(static_cast<int>(std::floor(tone_f)), 0, 15);
                const float frac = tone_f - static_cast<float>(lo);
                const std::uint8_t dithered = static_cast<std::uint8_t>(
                    std::min(15, lo + (frac * 16.f > static_cast<float>(kBayer4[py & 3][px & 3]) ? 1 : 0)));
                if (dithered < canvas_get_px(canvas, px, py)) canvas.pixel(px, py, dithered);
            }
        }
    }

    // Pass 2: rotated rounded-corner book covers
    for (const auto& t : tiles) {
        const float x0 = 342.f + kCos * t.x - kSin * t.y;
        const float y0 = 608.f + kSin * t.x + kCos * t.y;
        const int left = std::max(0, static_cast<int>(std::floor(x0 - kSin * kCoverH)));
        const int right = std::min(684, static_cast<int>(std::ceil(x0 + kCos * kCoverW)));
        const int top = std::max(0, static_cast<int>(std::floor(y0)));
        const int bottom = std::min(1216, static_cast<int>(std::ceil(y0 + kSin * kCoverW + kCos * kCoverH)));
        if (left >= right || top >= bottom) continue;
        const auto& cov = loaded[t.idx];
        for (int py = top; py < bottom; ++py) {
            for (int px = left; px < right; ++px) {
                const float dx = px + 0.5f - x0, dy = py + 0.5f - y0;
                const float u = kCos * dx + kSin * dy;
                const float v = -kSin * dx + kCos * dy;
                if (!inside_rounded(u, v)) continue;
                if (cov.pale && on_rounded_edge(u, v)) {
                    canvas.pixel(px, py, 9);
                    continue;
                }
                const float sx = u * (static_cast<float>(kCollageThumbW - 1) / kCoverW);
                const float sy = v * (static_cast<float>(kCollageThumbH - 1) / kCoverH);
                const int ix = std::clamp(static_cast<int>(sx), 0, kCollageThumbW - 1);
                const int iy = std::clamp(static_cast<int>(sy), 0, kCollageThumbH - 1);
                const int nx = std::min(ix + 1, kCollageThumbW - 1);
                const int ny = std::min(iy + 1, kCollageThumbH - 1);
                const float fx = sx - static_cast<float>(ix);
                const float fy = sy - static_cast<float>(iy);
                const float a = get_packed_px(cov.pixels, ix, iy, thumb_stride) * (1.f - fx) +
                                get_packed_px(cov.pixels, nx, iy, thumb_stride) * fx;
                const float b = get_packed_px(cov.pixels, ix, ny, thumb_stride) * (1.f - fx) +
                                get_packed_px(cov.pixels, nx, ny, thumb_stride) * fx;
                const int g = std::clamp(static_cast<int>(a * (1.f - fy) + b * fy + 0.5f), 0, 15);
                canvas.pixel(px, py, static_cast<std::uint8_t>(g));
            }
        }
    }

    // Pass 3: White-halo sticker captions (top-left custom title + bottom-right book count)
    auto draw_sticker = [&](const std::string& label, int x, int y, int size, int max_w, int halo_r) {
        static constexpr float kPi2 = 6.2831853f;
        for (int ring = 0; ring < 2; ++ring) {
            const float r = ring == 0 ? static_cast<float>(halo_r) : static_cast<float>(halo_r) * 0.52f;
            const int steps = ring == 0 ? 16 : 8;
            for (int k = 0; k < steps; ++k) {
                const float ang = kPi2 * static_cast<float>(k) / static_cast<float>(steps);
                const int ox = static_cast<int>(std::round(std::cos(ang) * r));
                const int oy = static_cast<int>(std::round(std::sin(ang) * r));
                text(ui_bold, label, x + ox, y + oy, size, max_w, 15, false);
            }
        }
        text(ui_bold, label, x, y, size, max_w, 1, false);
    };

    if (!title.empty()) {
        int title_sz = 54;
        while (title_sz > 32 && text_width(ui_bold, title, title_sz) > 600) title_sz -= 2;
        draw_sticker(title, 36, 40, title_sz, 612, 7);
    }

    const std::string count_num = std::to_string(total_books);
    const std::string count_unit = settings.language == i18n::Language::English
        ? (total_books == 1 ? " book" : " books") : " 本";
    const int num_sz = 92, unit_sz = 34;
    const int num_w = text_width(ui_bold, count_num, num_sz);
    const int unit_w = text_width(ui_bold, count_unit, unit_sz);
    const int total_w = num_w + unit_w;
    const int bx = std::max(24, 646 - total_w);
    const int num_y = 1074;
    const int unit_y = num_y + (num_sz - unit_sz) - 8;
    draw_sticker(count_num, bx, num_y, num_sz, num_w + 8, 8);
    draw_sticker(count_unit, bx + num_w, unit_y, unit_sz, unit_w + 8, 6);
}

void ReaderApp::Impl::draw_sleep(const std::string &sync_state) {
    sleep_wait_footer.reset();
    sleep_wait_restore_pending = false;
    hits.clear();
    if (card_available) load_fonts();
    if (settings.sleep_screen == "collage") {
        draw_collage_sleep(settings.collage_mode, settings.collage_title, settings.collage_style);
        view = View::Sleeping;
        return;
    }
    const bool show_book = sleep_screen_shows_book();
    if (show_book && !restore_confirmed_position()) return;
    const auto position = show_book ? confirmed_book_position() : std::string{};
    const char *resume_hint = sleep_onboarding ? tr("按电源键继续引导") : sleep_origin == Origin::Settings ? tr("按电源键返回设置") :
                              sleep_origin == Origin::Library || !card_available ? tr("按电源键返回书库") : tr("按电源键继续阅读");
    if (settings.sleep_screen == "custom" && custom_sleep_image) {
        canvas = *custom_sleep_image;
        custom_sleep_image.reset();
        view = View::Sleeping;
        return;
    }
    if (settings.sleep_screen == "simple" || settings.sleep_screen == "custom") {
        canvas.clear();
        text(tr("已休眠"), 72, 440, 40, 540, 1, true);
        text(resume_hint, 72, 512, 26, 540);
        canvas.line(72, 594, 612, 594, 1, 2);
        cover_title(show_book ? document.metadata().title : "Meta Page", 72, 626, 540, 140, 32);
        if (show_book) {
            const auto chapter = chapter_label();
            const auto suffix = " · " + position;
            const int chapter_width = std::max(0, 540 - text_width(suffix, 22));
            text(body, chapter, 72, 806, 22, chapter_width, 3);
            const int suffix_x = std::min(chapter_width, text_width(body, chapter, 22));
            text(suffix, 72 + suffix_x, 806, 22, 540 - suffix_x, 3);
        } else {
            text(tr("尚未打开书籍"), 72, 806, 22, 540, 3);
        }
        text(show_book ? trf("已保存 · {state}", {{"state", sync_state}}) : "", 72, 854, 22, 540, 3);
        view = View::Sleeping;
        return;
    }
    const bool cover_mode = settings.sleep_screen == "cover";
    const bool reading = show_book && settings.sleep_screen == "reading";
    if (reading) {
        load_fonts();
        if (!render_body(offset)) return;
        for (const auto &line : page.lines)
            if (line.top < 1088 && line.bottom > 1088)
                canvas.fill_rect(0, line.top, 684, line.bottom - line.top + 1, 15);
    } else {
        canvas.clear();
        bool covered = false;
        if (cover_mode) {
            const auto cover_book = sleep_cover_book_path();
            if (cover_book.empty()) {
                covered = draw_default_sleep_cover(canvas);
            } else if (async_content) {
                covered = bool(sleep_cover_image);
                if (covered) blit(sleep_cover_image->pixels(), 0, 0, kSleepCoverWidth, kSleepCoverHeight);
                sleep_cover_image.reset();
                if (!covered && !show_book) covered = draw_default_sleep_cover(canvas);
            } else {
                struct stat info{};
                std::vector<std::uint8_t> cover;
                if (safe_existing(root, cover_book) && stat((root + "/" + cover_book).c_str(), &info) == 0)
                    cover = cover_pixels(cover_book, info, kSleepCoverWidth, kSleepCoverHeight, true);
                covered = !cover.empty();
                if (covered) blit(cover, 0, 0, kSleepCoverWidth, kSleepCoverHeight);
                else if (!show_book) covered = draw_default_sleep_cover(canvas);
            }
        }
        if (!covered) {
            if (cover_mode) outline(56, 56, 572, 928, 3);
            cover_title(show_book ? document.metadata().title : "Meta Page", 112, 286, 460, 384, 76);
            canvas.fill_rect(112, 724, 96, 4, 1);
            text(show_book ? document.metadata().author : tr("个人阅读"), 112, 780, 28, 460);
        }
    }
    const int top = reading ? 1088 : kSleepCoverHeight;
    canvas.fill_rect(0, top, 684, 1216 - top, 1);
    text(tr("已休眠"), 36, top + 24, 30, 290, 15, true);
    if (cover_mode) {
        text(tr("按电源键唤醒"), 36, top + 72, 22, 290, 15);
        if (battery_percent && *battery_percent <= kSleepCoverLowBatteryPercent && !battery_charging)
            text(tr("电量低，请充电"), 36, top_for_middle(ui, 24, top + 126, true), 24, 290, 15, true);
        if (show_book) {
            const auto chapter_entry = current_toc();
            const auto &toc = document.toc();
            if ((!txt_name(book_path) || !document.metadata().txt_headings.empty()) &&
                chapter_entry < toc.size() && !toc[chapter_entry].label.empty())
                text(body, toc[chapter_entry].label, 364, top + 24, 22, 284, 15);
            text(pages_complete ? position : trf("已读 {percent}", {{"percent", position}}),
                 364, top + 72, 22, 284, 15);
            if (sync_state == tr("已上传")) text(tr("已同步到云端"), 364, top_for_middle(ui, 22, top + 126), 22, 284, 15);
        }
    } else {
        text(resume_hint, 36, top + 72, 22, 290, 15);
        text(show_book ? tr("已保存") : tr("尚未打开书籍"), 364, top + 24, 22, 284, 15);
        text(show_book ? sync_state : "", 364, top + 60, 22, 284, 15);
        if (!reading && show_book) text(position, 364, top + 106, 22, 284, 15);
    }
    view = View::Sleeping;
}

}
