#include "app_impl.h"

#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>

namespace pico_page {
namespace {
constexpr const char* kFontCatalogUrl =
    "https://trantrungkienvt.github.io/meta-page-metalio4plus/fonts/catalog.json";
constexpr const char* kFontBaseUrl =
    "https://trantrungkienvt.github.io/meta-page-metalio4plus/fonts/";
constexpr std::size_t kMaxFallbackFonts = 6;
constexpr std::size_t kFontsPerPage = 4;

bool font_file_exists(const std::string& path) {
    struct stat info{};
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0;
}

std::string extract_json_string(const std::string& obj, const char* key) {
    const std::string needle = std::string("\"") + key + "\"";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return {};
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = obj.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    ++pos;
    std::string out;
    while (pos < obj.size()) {
        const char ch = obj[pos++];
        if (ch == '\\' && pos < obj.size()) {
            const char esc = obj[pos++];
            if (esc == '"' || esc == '\\' || esc == '/') out.push_back(esc);
            else if (esc == 'n') out.push_back(' ');
            else out.push_back(esc);
            continue;
        }
        if (ch == '"') break;
        out.push_back(ch);
    }
    return out;
}

std::uint32_t extract_json_uint(const std::string& obj, const char* key) {
    const std::string needle = std::string("\"") + key + "\"";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return 0;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return 0;
    ++pos;
    while (pos < obj.size() && (obj[pos] == ' ' || obj[pos] == '\t' || obj[pos] == '\r' || obj[pos] == '\n')) ++pos;
    unsigned long val = 0;
    while (pos < obj.size() && obj[pos] >= '0' && obj[pos] <= '9') {
        val = val * 10 + static_cast<unsigned long>(obj[pos++] - '0');
    }
    return static_cast<std::uint32_t>(val);
}

bool safe_font_filename(const std::string& name) {
    if (name.size() < 5 || name.size() > 120 || name.front() == '.') return false;
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
        name.find("..") != std::string::npos) return false;
    auto ext = name.substr(name.size() - 4);
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext == ".ttf" || ext == ".otf";
}
}  // namespace

void ReaderApp::Impl::ensure_default_font_catalog() {
    if (!font_catalog.empty()) return;
    font_catalog = {
        {"cjk-zh", "LXGW WenKai Mini", "Chinese (GB2312)", "6,800+ CJK chars, compact for E-Ink",
         "LXGWWenKai-Mini.ttf", std::string(kFontBaseUrl) + "LXGWWenKai-Mini.ttf", 3497660U},
        {"cjk-ja", "Shippori Mincho Mini", "Japanese (JIS-1)", "Kana + 3,000 Kanji, book serif",
         "ShipporiMincho-Mini.ttf", std::string(kFontBaseUrl) + "ShipporiMincho-Mini.ttf", 1519524U},
        {"cjk-ko", "Gowun Batang Mini", "Korean (KS X 1001)", "2,350 Hangul syllables, book serif",
         "GowunBatang-Mini.ttf", std::string(kFontBaseUrl) + "GowunBatang-Mini.ttf", 1526040U},
    };
}

void ReaderApp::Impl::open_download_fonts() {
    ensure_default_font_catalog();
    font_catalog_page = 0;
#ifdef ESP_PLATFORM
    std::string problem;
    const bool has_wifi = wifi_enabled() && !wifi_targets(problem).networks.empty();
    if (!has_wifi) {
        font_download_status = wifi_enabled()
            ? "No saved Wi-Fi. Open Wi-Fi Settings to connect."
            : "Wi-Fi is turned off. Open Wi-Fi Settings to enable.";
        draw_download_fonts();
        overlay();
        return;
    }
#endif
    if (!font_catalog_loaded && !font_download_running) {
        start_font_catalog_fetch();
    } else {
        draw_download_fonts();
        overlay();
    }
}

void ReaderApp::Impl::start_font_catalog_fetch() {
    if (font_download_running) return;
    ensure_default_font_catalog();
    std::string problem;
    auto targets = wifi_targets(problem);
#ifdef ESP_PLATFORM
    if (!wifi_enabled() || targets.networks.empty()) {
        font_download_status = wifi_enabled()
            ? "No saved Wi-Fi. Open Wi-Fi Settings to connect."
            : "Wi-Fi is turned off. Open Wi-Fi Settings to enable.";
        draw_download_fonts();
        overlay();
        return;
    }
#endif
    font_download_cancelled = std::make_shared<std::atomic_bool>(false);
    FontDownloadOperation op;
    op.kind = FontDownloadOperation::Kind::Catalog;
    op.id = ++font_download_id;
    op.url = kFontCatalogUrl;
    op.targets = std::move(targets);
    op.cancelled = font_download_cancelled;
    font_download_queued = std::move(op);
    font_download_running = true;
    font_catalog_fetching = true;
    font_download_active_file.clear();
    font_download_bytes = 0;
    font_download_total = 0;
    font_download_last_percent = -1;
    font_download_status = "Refreshing font catalog...";
    draw_download_fonts();
    overlay();
}

void ReaderApp::Impl::start_font_file_download(std::size_t index) {
    if (font_download_running || index >= font_catalog.size() || !card_available) return;
    std::string problem;
    auto targets = wifi_targets(problem);
#ifdef ESP_PLATFORM
    if (!wifi_enabled() || targets.networks.empty()) {
        font_download_status = wifi_enabled()
            ? "No saved Wi-Fi. Open Wi-Fi Settings to connect."
            : "Wi-Fi is turned off. Open Wi-Fi Settings to enable.";
        draw_download_fonts();
        overlay();
        return;
    }
#endif
    const auto& entry = font_catalog[index];
    if (!safe_font_filename(entry.file) || entry.url.rfind("https://", 0) != 0) {
        font_download_status = "Invalid font entry";
        draw_download_fonts();
        overlay();
        return;
    }
    int err = 0;
    store.create_top_level_directory("Fonts", err);
    font_download_cancelled = std::make_shared<std::atomic_bool>(false);
    FontDownloadOperation op;
    op.kind = FontDownloadOperation::Kind::File;
    op.id = ++font_download_id;
    op.url = entry.url;
    op.destination_path = root + "/Fonts/" + entry.file;
    op.expected_size = entry.size;
    op.targets = std::move(targets);
    op.cancelled = font_download_cancelled;
    font_download_queued = std::move(op);
    font_download_running = true;
    font_catalog_fetching = false;
    font_download_active_file = entry.file;
    font_download_bytes = 0;
    font_download_total = entry.size;
    font_download_last_percent = 0;
    font_download_status = "Downloading " + entry.name + "...";
    draw_download_fonts();
    overlay();
}

void ReaderApp::Impl::cancel_font_download() {
    if (!font_download_running) return;
    if (font_download_cancelled) font_download_cancelled->store(true, std::memory_order_release);
    if (font_download_queued) {
        font_download_queued.reset();
        font_download_running = false;
        font_catalog_fetching = false;
        font_download_active_file.clear();
        font_download_status = "Download cancelled";
    } else {
        font_download_status = "Cancelling...";
    }
    draw_download_fonts();
    overlay();
}

void ReaderApp::Impl::toggle_fallback_font(std::size_t index) {
    if (index >= font_catalog.size() || !card_available) return;
    const auto& entry = font_catalog[index];
    const std::string rel = "Fonts/" + entry.file;
    if (!font_file_exists(root + "/" + rel)) {
        font_download_status = "Download the font first";
        draw_download_fonts();
        overlay();
        return;
    }
    const auto snap = store.settings_snapshot();
    auto values = snap.config.settings;
    auto& list = values.fallback_fonts;
    const auto it = std::find(list.begin(), list.end(), rel);
    if (it != list.end()) {
        list.erase(it);
        font_download_status = "Removed " + entry.name + " from fallback";
    } else {
        if (list.size() >= kMaxFallbackFonts) {
            font_download_status = "Maximum 6 fallback fonts active at once";
            draw_download_fonts();
            overlay();
            return;
        }
        list.push_back(rel);
        font_download_status = "Added " + entry.name + " to fallback";
    }
    std::string detail;
    if (store.apply_settings(snap, values, false, detail) == StoreStatus::Ok) {
        settings.fallback_fonts = values.fallback_fonts;
        load_fonts();
    } else {
        font_download_status = "Could not save fallback setting";
    }
    draw_download_fonts();
    overlay();
}

void ReaderApp::Impl::delete_downloaded_font(std::size_t index) {
    if (index >= font_catalog.size() || !card_available || font_download_running) return;
    const auto& entry = font_catalog[index];
    const std::string rel = "Fonts/" + entry.file;
    const std::string full = root + "/" + rel;

    // Remove from fallback_fonts and close font handles before deleting file.
    const auto snap = store.settings_snapshot();
    auto values = snap.config.settings;
    auto& list = values.fallback_fonts;
    const auto it = std::find(list.begin(), list.end(), rel);
    if (it != list.end()) {
        list.erase(it);
        std::string detail;
        if (store.apply_settings(snap, values, false, detail) == StoreStatus::Ok) {
            settings.fallback_fonts = values.fallback_fonts;
        }
    }
    ui.close_cjk_fallback();
    body.close_cjk_fallback();
    library_font.close_cjk_fallback();
    if (effective_font == rel) {
        body.close();
        effective_font.clear();
    }
    std::remove(full.c_str());
    scan_fonts();
    load_fonts();
    font_download_status = "Deleted " + entry.name;
    draw_download_fonts();
    overlay();
}

void ReaderApp::Impl::draw_download_fonts() {
    ensure_default_font_catalog();
    view = View::DownloadFonts;
    hits.clear();
    canvas.clear();
    header("Download Fonts", Back, tr("设置"));

    // Intro box explaining "Set as Fallback" right at the top.
    constexpr int intro_top = 112;
    constexpr int intro_h = 152;
    canvas.fill_rect(24, intro_top, 636, intro_h, 15);
    canvas.line(24, intro_top, 659, intro_top, 1, 2);
    canvas.line(24, intro_top + intro_h - 1, 659, intro_top + intro_h - 1, 1, 2);
    canvas.line(24, intro_top, 24, intro_top + intro_h - 1, 1, 2);
    canvas.line(659, intro_top, 659, intro_top + intro_h - 1, 1, 2);
    text("About \"Set as Fallback\"", 40, intro_top + 10, 24, 604, 1, true);
    text("Auto-renders missing Chinese / Japanese / Korean chars", 40, intro_top + 46, 20, 604, 3);
    text("while keeping your main font. Enable up to 6 at once.", 40, intro_top + 74, 20, 604, 3);
    const std::string active_info = "Active fallbacks: " + std::to_string(settings.fallback_fonts.size()) + " / 6";
    text(active_info, 40, intro_top + 112, 21, 604, 1, true);

    const std::size_t total_pages = std::max<std::size_t>(1, (font_catalog.size() + kFontsPerPage - 1) / kFontsPerPage);
    font_catalog_page = std::min(font_catalog_page, total_pages - 1);
    const std::size_t start_idx = font_catalog_page * kFontsPerPage;
    const std::size_t end_idx = std::min(font_catalog.size(), start_idx + kFontsPerPage);

    int y = intro_top + intro_h + 14;
    constexpr int card_h = 182;
    constexpr int card_gap = 12;
    for (std::size_t idx = start_idx; idx < end_idx; ++idx) {
        const auto& entry = font_catalog[idx];
        const std::string rel = "Fonts/" + entry.file;
        const bool installed = card_available && font_file_exists(root + "/" + rel);
        const bool is_fallback = std::find(settings.fallback_fonts.begin(), settings.fallback_fonts.end(), rel) !=
                                 settings.fallback_fonts.end();
        const bool is_downloading = font_download_running && !font_catalog_fetching &&
                                    font_download_active_file == entry.file;

        canvas.line(24, y, 659, y, 10, 2);
        canvas.line(24, y + card_h - 1, 659, y + card_h - 1, 10, 2);
        canvas.line(24, y, 24, y + card_h - 1, 10, 2);
        canvas.line(659, y, 659, y + card_h - 1, 10, 2);

        const std::string size_str = entry.size ? file_size(entry.size) : "";
        const int size_w = size_str.empty() ? 0 : text_width(size_str, 22);
        text(entry.name, 40, y + 14, 28, 604 - size_w - 12, 1, true);
        if (!size_str.empty()) text(size_str, 644 - size_w, y + 18, 22, size_w, 3);

        const std::string sub = entry.lang + (entry.desc.empty() ? "" : " · " + entry.desc);
        text(sub, 40, y + 54, 22, 604, 3);

        const int btn_y = y + 100;
        constexpr int btn_h = 62;
        if (is_downloading) {
            const int pct = font_download_total > 0
                ? static_cast<int>(std::min<std::uint64_t>(100, 100ULL * font_download_bytes / font_download_total))
                : 0;
            // Progress bar
            canvas.fill_rect(40, btn_y + 18, 412, 26, 13);
            if (pct > 0) canvas.fill_rect(40, btn_y + 18, 412 * pct / 100, 26, 1);
            const std::string prog = std::to_string(pct) + "%";
            text(prog, 464, btn_y + 18, 22, 54, 1, true);
            button(DownloadFontsCancel, "Cancel", 524, btn_y, 120, btn_h);
        } else if (installed) {
            button(DownloadFontsFallbackBase + static_cast<int>(idx),
                   is_fallback ? "Fallback: ON" : "Set as Fallback",
                   40, btn_y, 444, btn_h, is_fallback);
            if (font_download_running) disabled_button("Delete", 498, btn_y, 146, btn_h);
            else button(DownloadFontsDeleteBase + static_cast<int>(idx), "Delete", 498, btn_y, 146, btn_h);
        } else {
            if (font_download_running || !card_available)
                disabled_button("Download", 40, btn_y, 604, btn_h);
            else
                button(DownloadFontsGetBase + static_cast<int>(idx), "Download", 40, btn_y, 604, btn_h, true);
        }
        y += card_h + card_gap;
    }

    // Bottom status & controls
#ifdef ESP_PLATFORM
    std::string wifi_problem;
    const bool has_wifi = wifi_enabled() && !wifi_targets(wifi_problem).networks.empty();
#else
    const bool has_wifi = true;
#endif
    const int bottom_y = 1072;
    if (!font_download_status.empty()) {
        text(font_download_status, 36, bottom_y, 22, 612, 3);
    }
    const int bar_y = 1112;
    constexpr int bar_h = 76;
    if (!has_wifi && !font_download_running) {
        button(WifiSettings, wifi_enabled() ? "Wi-Fi Settings >" : "Turn on Wi-Fi >", 24, bar_y, 636, bar_h);
    } else if (total_pages > 1) {
        if (font_catalog_page > 0) button(DownloadFontsPrevPage, "< Prev", 24, bar_y, 140, bar_h);
        else disabled_button("< Prev", 24, bar_y, 140, bar_h);
        if (font_download_running) disabled_button("Refresh", 178, bar_y, 328, bar_h);
        else button(DownloadFontsRefresh, "Refresh catalog", 178, bar_y, 328, bar_h);
        if (font_catalog_page + 1 < total_pages) button(DownloadFontsNextPage, "Next >", 520, bar_y, 140, bar_h);
        else disabled_button("Next >", 520, bar_y, 140, bar_h);
    } else {
        if (font_download_running) disabled_button("Refreshing...", 24, bar_y, 636, bar_h);
        else button(DownloadFontsRefresh, "Refresh catalog", 24, bar_y, 636, bar_h);
    }
}

std::optional<FontDownloadOperation> ReaderApp::take_font_download_request() {
    if (impl_->display.busy() || !impl_->font_download_queued) return std::nullopt;
    auto op = std::move(*impl_->font_download_queued);
    impl_->font_download_queued.reset();
    return op;
}

void ReaderApp::font_download_progress(std::uint64_t id, std::uint32_t bytes, std::uint32_t total) {
    if (!impl_->font_download_running || id != impl_->font_download_id) return;
    impl_->font_download_bytes = bytes;
    if (total > 0) impl_->font_download_total = total;
    const int pct = impl_->font_download_total > 0
        ? static_cast<int>(std::min<std::uint64_t>(100, 100ULL * bytes / impl_->font_download_total))
        : 0;
    if (pct >= impl_->font_download_last_percent + 5 || pct == 100) {
        impl_->font_download_last_percent = pct;
        if (impl_->view == View::DownloadFonts && !impl_->display.busy()) {
            impl_->draw_download_fonts();
            impl_->overlay();
        }
    }
}

void ReaderApp::complete_font_download(std::uint64_t id, bool ok, const std::string& body, const std::string& error) {
    if (id != impl_->font_download_id) return;
    const bool was_catalog = impl_->font_catalog_fetching;
    const std::string active_file = impl_->font_download_active_file;
    impl_->font_download_running = false;
    impl_->font_catalog_fetching = false;
    impl_->font_download_active_file.clear();
    impl_->font_download_queued.reset();
    impl_->font_download_cancelled.reset();

    if (was_catalog) {
        if (ok && !body.empty()) {
            std::vector<Impl::FontCatalogEntry> parsed;
            const auto arr_pos = body.find("\"fonts\"");
            std::size_t pos = arr_pos == std::string::npos ? 0 : arr_pos;
            while ((pos = body.find('{', pos)) != std::string::npos) {
                const auto end = body.find('}', pos);
                if (end == std::string::npos) break;
                const std::string obj = body.substr(pos, end - pos + 1);
                pos = end + 1;
                Impl::FontCatalogEntry item;
                item.id = extract_json_string(obj, "id");
                item.name = extract_json_string(obj, "name");
                item.lang = extract_json_string(obj, "lang");
                item.desc = extract_json_string(obj, "desc");
                item.file = extract_json_string(obj, "file");
                item.url = extract_json_string(obj, "url");
                item.size = extract_json_uint(obj, "size");
                if (!item.name.empty() && safe_font_filename(item.file) && item.url.rfind("https://", 0) == 0) {
                    parsed.push_back(std::move(item));
                }
            }
            if (!parsed.empty()) {
                impl_->font_catalog = std::move(parsed);
                impl_->font_catalog_loaded = true;
                impl_->font_download_status = "Catalog updated (" + std::to_string(impl_->font_catalog.size()) + " fonts)";
            } else {
                impl_->font_download_status = "Using built-in font catalog";
            }
        } else {
            impl_->font_download_status = error.empty() ? "Offline · showing default catalog" : impl_->tr(error.c_str());
        }
    } else {
        if (ok) {
            impl_->scan_fonts();
            impl_->font_download_status = "Downloaded " + active_file;
        } else {
            impl_->font_download_status = error.empty() ? "Download failed" : impl_->tr(error.c_str());
        }
    }
    if (impl_->view == View::DownloadFonts) {
        impl_->draw_download_fonts();
        impl_->overlay();
    }
}

bool ReaderApp::font_download_busy() const {
    return impl_->font_download_running || impl_->font_download_queued.has_value();
}

}  // namespace pico_page
