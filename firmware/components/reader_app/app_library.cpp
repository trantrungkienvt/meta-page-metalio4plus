#include "app_impl.h"

namespace pico_page {
namespace {
constexpr RefreshRegion book_details_statistics_region{0, 760, 684, 96};

std::string format_progress_badge(const std::string& status) {
    const auto pos = status.find('%');
    if (pos == std::string::npos) return {};
    char* end = nullptr;
    const double val = std::strtod(status.c_str(), &end);
    if (end == status.c_str() || !std::isfinite(val)) return {};
    const int pct = std::clamp(static_cast<int>(std::round(val)), 0, 100);
    return std::to_string(pct) + "%";
}

std::pair<std::string, std::string> split_chapter_heading(const std::string& raw) {
    auto trim = [](std::string s) {
        std::size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
        return s.substr(a, b - a);
    };
    std::string label = trim(raw);
    if (const auto dot = label.find(" · "); dot != std::string::npos) {
        label = trim(label.substr(0, dot));
    }
    for (const char* sep : {": ", "：", " - ", " – ", " — ", ":"}) {
        const auto pos = label.find(sep);
        if (pos != std::string::npos && pos > 0 && pos + std::strlen(sep) < label.size()) {
            return {trim(label.substr(0, pos)), trim(label.substr(pos + std::strlen(sep)))};
        }
    }
    for (const char* prefix : {"Chương ", "CHƯƠNG ", "Chapter ", "CHAPTER ", "Hồi ", "HỒI "}) {
        const std::size_t plen = std::strlen(prefix);
        if (label.compare(0, plen, prefix) == 0) {
            std::size_t p = plen;
            while (p < label.size() && label[p] >= '0' && label[p] <= '9') ++p;
            if (p > plen && p < label.size() && label[p] == ' ') {
                const auto rest = trim(label.substr(p + 1));
                if (!rest.empty()) return {label.substr(0, p), rest};
            }
        }
    }
    return {{}, label};
}

std::string typographic_initials(const std::string& title) {
    const auto scalars = graphics::decode_utf8(title);
    std::string out;
    int words = 0;
    bool in_word = false;
    for (char32_t c : scalars) {
        const bool space = c == U' ' || c == U'\t' || c == U'\n' || c == U'\r' || c == 0x3000;
        if (space) {
            in_word = false;
            continue;
        }
        if (!in_word) {
            in_word = true;
            if (c < 0x80) out += static_cast<char>(c);
            else if (c < 0x800) {
                out += static_cast<char>(0xc0 | (c >> 6));
                out += static_cast<char>(0x80 | (c & 0x3f));
            } else if (c < 0x10000) {
                out += static_cast<char>(0xe0 | (c >> 12));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
                out += static_cast<char>(0x80 | (c & 0x3f));
            } else {
                out += static_cast<char>(0xf0 | (c >> 18));
                out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
                out += static_cast<char>(0x80 | (c & 0x3f));
            }
            if (++words >= 2) break;
        }
    }
    return out;
}

std::string library_date_label(std::time_t utc) {
    if (utc < provision::clock_floor) return {};
    const auto shifted = static_cast<std::time_t>(static_cast<std::int64_t>(utc) + 7 * 3600);
    std::tm tm{};
#if defined(_WIN32)
    if (gmtime_s(&tm, &shifted) != 0) return {};
#else
    if (!gmtime_r(&shifted, &tm)) return {};
#endif
    static constexpr const char* kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    char buf[24];
    const int wday = (tm.tm_wday >= 0 && tm.tm_wday < 7) ? tm.tm_wday : 0;
    std::snprintf(buf, sizeof(buf), "%s, %02d/%02d", kDays[wday], tm.tm_mday, tm.tm_mon + 1);
    return buf;
}

void draw_chevron(graphics::Canvas& canvas, int cx, int cy, int dir, int arm, int thickness, std::uint8_t gray) {
    const int tip_x = cx + dir * (arm / 2);
    const int back_x = cx - dir * (arm / 2);
    canvas.line(back_x, cy - arm, tip_x, cy, gray, thickness);
    canvas.line(tip_x, cy, back_x, cy + arm, gray, thickness);
}
}

const char* ReaderApp::Impl::library_scan_notice() const {
    switch (library_listing.status) {
    case LibraryScan::Limited: return tr("当前目录仅显示前 512 项，请分目录存放");
    case LibraryScan::Partial: return tr("部分文件读取失败，列表可能不完整");
    default: return "";
    }
}

ReaderApp::Impl::LibraryProblem ReaderApp::Impl::library_problem() const {
    if (!card_available) {
        switch (card_issue) {
        case CardIssue::NotInserted:
            return {tr("没有检测到 TF 卡"), tr("书籍、设置和阅读进度都保存在 TF 卡上。"), {tr("插入 TF 卡"), tr("重启设备")}, PowerMenu, tr("关机 / 重启")};
        case CardIssue::NoFilesystem:
            return {tr("无法识别 TF 卡"), tr("卡上没有可识别的文件系统。"), {tr("在电脑上检查这张卡"), tr("插回设备后重启")}, PowerMenu, tr("关机 / 重启")};
        case CardIssue::Unreadable:
            return {tr("TF 卡无法读取"), tr("挂载 TF 卡时出错。"), {tr("取出 TF 卡，重新插好"), tr("重启设备"), tr("仍然无法读取时，在电脑上检查这张卡")},
                    PowerMenu, tr("关机 / 重启")};
        case CardIssue::Removed: break;
        }
        return {tr("TF 卡已移除"), tr("重启后设备才能重新读取 TF 卡。"), {tr("插回 TF 卡"), tr("重启设备")}, PowerMenu, tr("关机 / 重启")};
    }
    const auto path = (folder.empty() ? library_home_root : folder) + "/";
    const auto name = std::string(ReaderSettings::default_library_root) + "/";
    switch (library_listing.status) {
    case LibraryScan::Missing:
        if (!folder.empty()) return {tr("文件夹已不存在"), trf("{path} 可能已被移动或删除。", {{"path", path}}), {}, Back, tr("返回上一级")};
        return {tr("找不到书库目录"), trf("设置文件指定的 {path} 不存在。", {{"path", path}}),
                {tr("在电脑上创建这个文件夹，或修改 MetaPage/settings.toml 中的 library.roots")}, UsbStart, tr("USB 连接电脑")};
    case LibraryScan::NotDirectory:
        return {tr("无法打开书库目录"), trf("{path} 是一个文件，不是文件夹。", {{"path", path.substr(0, path.size() - 1)}}),
                {tr("在电脑上重命名或移走这个文件")}, UsbStart, tr("USB 连接电脑")};
    case LibraryScan::NoMemory:
        return {tr("无法读取书库目录"), tr("设备内存不足"), {}, LibraryRetry, tr("重试")};
    case LibraryScan::CreateFailed:
        if (library_listing.create_full)
            return {tr("TF 卡已满"), trf("无法创建书库目录 {path}。", {{"path", name}}), {tr("在电脑上删除不需要的文件")}, UsbStart, tr("USB 连接电脑")};
        if (library_listing.create_denied)
            return {tr("无法创建书库目录"), tr("TF 卡拒绝写入，可能处于只读状态。"), {trf("在电脑上检查这张卡，或手动创建 {path}", {{"path", name}})}, 0, ""};
        return {tr("无法创建书库目录"), trf("创建 {path} 时出错。", {{"path", name}}), {tr("点下方「重试」"), tr("仍然失败时，在电脑上检查这张卡")}, LibraryRetry, tr("重试")};
    default:
        return {tr("无法读取书库目录"), trf("读取 {path} 时出错。", {{"path", path}}), {tr("点下方「重试」"), tr("仍然失败时，在电脑上检查这张卡")}, LibraryRetry, tr("重试")};
    }
}

void ReaderApp::Impl::draw_library_problem(int top) {
    const auto problem = library_problem();
    const int title_top = top == 104 ? 160 : top + 40;
    text(problem.title, 36, title_top, 40, 612, 1, true);
    int y = title_top + 62 + wrapped(problem.summary, 36, title_top + 62, 612, 26, true, 3) + 30;
    if (!problem.steps.empty()) canvas.line(24, y, 660, y, 1, 2);
    const bool numbered = problem.steps.size() > 1;
    const int step_left = numbered ? 88 : 36, step_width = 648 - step_left;
    for (std::size_t i = 0; i < problem.steps.size(); ++i) {
        const int height = std::max(88, wrapped(problem.steps[i], 0, 0, step_width, 26, false) + 48);
        if (numbered) text(std::to_string(i + 1), 36, y + 24, 26, 40, 1, true);
        wrapped(problem.steps[i], step_left, y + 24, step_width, 26);
        y += height;
        canvas.line(36, y - 1, 647, y - 1, 12, 2);
    }
    if (problem.action) button(problem.action, problem.action_label, 24, y + kSectionGap, 636, 96, false, 30);
}

void ReaderApp::Impl::adopt_library_listing(LibraryListing listing, const ReaderSettings& options) {
    library_listing = std::move(listing);
    library_listing_dirty = false;
    library_listing_refresh = LibraryListingRefresh::Scan;
    const auto& roots = options.library_roots;
    library_home_root = roots.size() == 1 ? roots.front() : "";
    folder_root = std::find(roots.begin(), roots.end(), folder) != roots.end();
    load_library_font(options.font);
    library_sort = options.library_sort;
    library_page = std::min(library_page, library_pages() - 1);
    const auto* fallback = tr("最近阅读记录无法读取，暂按书名排序");
    if (library_listing.history_error) message = fallback;
    else if (message == fallback) message.clear();
    if (library_listing.status != LibraryScan::Complete) message = library_scan_notice();
}

void ReaderApp::Impl::scan_library(LibraryScanMode mode) {
    if (message == library_scan_notice() || message == tr("最近阅读记录无法读取，暂按书名排序")) message.clear();
    const bool returning = mode == LibraryScanMode::ReturnFromReading;
    const bool reuse_entries = (returning || mode == LibraryScanMode::ReuseEntries) && controlled_storage &&
        (!library_listing_dirty || library_listing_refresh != LibraryListingRefresh::Scan) &&
        (library_listing.status == LibraryScan::Complete || library_listing.status == LibraryScan::Limited);
    library_listing_refresh = !reuse_entries ? LibraryListingRefresh::Scan :
        returning ? LibraryListingRefresh::ReorderVisible : LibraryListingRefresh::Reorder;
    if (reuse_entries && library_listing.history_error && library_sort == "recent")
        message = tr("最近阅读记录无法读取，暂按书名排序");
    if (reuse_entries || (mode == LibraryScanMode::Navigate && async_content && controlled_storage && card_available)) {
        cancel_covers();
        library_resume_position.reset();
    } else {
        invalidate_library_metadata();
    }
    if (!reuse_entries) library_listing = {};
    folder_root = std::find(settings.library_roots.begin(), settings.library_roots.end(), folder) != settings.library_roots.end();
    library_listing_dirty = card_available;
    if (!card_available) return;
    const auto& resume = has_book() ? book_path : last_book;
    if (async_content) {
        if (library_listing_refresh == LibraryListingRefresh::ReorderVisible) {
            app_detail::update_library_resume_omission(library_listing, resume, library_resume());
            library_listing.resume_opened_at = 0;
            const auto current = std::find_if(library_listing.entries.begin(), library_listing.entries.end(),
                                              [&](const auto& entry) { return entry.path == resume; });
            if (current != library_listing.entries.end()) {
                current->status.clear();
                current->described = false;
                current->opened_at = 0;
            }
            library_page = std::min(library_page, library_pages() - 1);
        }
        return;
    }
    const auto options = store.load_settings().settings;
    adopt_library_listing(scan_library_directory(store, root, options, folder, resume,
        {}, reuse_entries ? &library_listing : nullptr), options);
    query_library_stats_summary(store, library_today_day(),
        library_stats_day_ms, library_stats_week_ms, library_stats_month_ms);
}

bool ReaderApp::Impl::poll_library_scan(bool input_pending) {
    const bool library_visible = library_work_allowed();
    if (cover_job && cover_job->request.library_scan) {
        if (!library_visible) cancel_covers();
        if (!cover_job->done()) return true;
        const bool current = library_visible && cover_job->request.generation == cover_generation;
        if (current && (display.busy() || input_pending)) return true;
        auto job = std::move(cover_job);
        if (current) {
            auto& work = *job->request.library_scan;
            if (work.reuse_listing) {
                app_detail::order_library_listing(library_listing, work.settings, folder, work.resume, work.history);
                work.listing = std::move(library_listing);
            }
            if (work.listing.status == LibraryScan::NoMemory && !covers.empty()) {
                covers.clear();
                return true;
            }
            adopt_library_listing(std::move(work.listing), work.settings);
            if (work.stats_loaded) {
                library_stats_day_ms = work.stats_day_ms;
                library_stats_week_ms = work.stats_week_ms;
                library_stats_month_ms = work.stats_month_ms;
            }
            draw_library(); overlay();
        }
        return true;
    }
    if (!library_visible || !library_listing_dirty || cover_job) return false;
    if (input_pending || display.busy() || save_job || bookmark_job || foreground_job || pending_content || counting_job)
        return true;
    if (!async_content) {
        draw_library(); overlay();
        return true;
    }
    ContentJob::Request request;
    request.kind = ContentJob::Kind::LibraryScan;
    request.root = root;
    request.relative_path = folder;
    request.generation = cover_generation;
    request.library_scan = std::make_shared<LibraryScanWork>();
    auto& work = *request.library_scan;
    work.resume = has_book() ? book_path : last_book;
    work.reuse_listing = library_listing_refresh != LibraryListingRefresh::Scan;
    work.stats_today_day = library_today_day();
    cover_job = std::make_unique<ContentJob>(std::move(request));
    if (!cover_job->start()) {
        const auto failure = cover_job->start_failure();
#ifdef ESP_PLATFORM
        ESP_LOGW("app_library", "cover_job start failed: failure=%d", static_cast<int>(failure));
#endif
        cover_job.reset();
        if (library_listing_refresh == LibraryListingRefresh::ReorderVisible) {
            library_listing_dirty = false;
            library_listing_refresh = LibraryListingRefresh::Scan;
            return true;
        }
        library_listing = {};
        library_listing.status = failure == ContentJob::StartFailure::InternalMemory ?
            LibraryScan::NoMemory : LibraryScan::Unavailable;
        library_listing_dirty = false;
        library_listing_refresh = LibraryListingRefresh::Scan;
        draw_library(); overlay();
    }
    return true;
}

ContentJob::CoverSource& ReaderApp::Impl::request_library_item(const std::string& path) {
    const auto found = std::find_if(visible_requests.begin(), visible_requests.end(),
                                    [&](const auto& item) { return item.path == path; });
    if (found != visible_requests.end()) return *found;
    return visible_requests.emplace_back(ContentJob::CoverSource{path, false});
}

void ReaderApp::Impl::load_metadata(Entry &entry) {
    if (entry.directory || txt_name(entry.path) || entry.metadata_loaded) return;
    if (const auto found = book_metadata.find(entry.path); found != book_metadata.end()) {
        entry.title = found->second.title;
        entry.author = found->second.author;
        entry.metadata_loaded = true;
        return;
    }
    if (async_content) {
        const bool sd_idle = !save_job && !bookmark_job && !foreground_job && !counting_job && !cover_job;
        if (sd_idle) {
            struct stat info{};
            if (safe_existing(root, entry.path, &info) && S_ISREG(info.st_mode)) {
                std::string title, author;
                if (read_library_metadata(store, root, entry.path, info, title, author, false)) {
                    cache_book_metadata(entry.path, title, author);
                    entry.title = std::move(title);
                    entry.author = std::move(author);
                    entry.metadata_loaded = true;
                    return;
                }
            }
        }
        if (cover_attempts < kCoverAttempts) request_library_item(entry.path).metadata = true;
        else entry.metadata_loaded = true;
        return;
    }
    struct stat info{};
    if (safe_existing(root, entry.path, &info) && S_ISREG(info.st_mode)) {
        std::string title, author;
        if (read_library_metadata(store, root, entry.path, info, title, author, true)) {
            cache_book_metadata(entry.path, title, author);
            entry.title = std::move(title);
            entry.author = std::move(author);
        }
    }
    entry.metadata_loaded = true;
}

void ReaderApp::Impl::describe(Entry &entry) {
    if (entry.described) return;
    if (entry.directory) {
        entry.status = tr("文件夹");
    } else if (async_content) {
        if (cover_attempts < kCoverAttempts) {
            auto& request = request_library_item(entry.path);
            request.status = true;
            request.recently_opened = entry.recent_rank < RecentBook::limit;
        } else entry.status = tr("位置未知");
        return;
    } else {
        LibraryItemDetails item;
        read_library_labels(store, root, entry.path, settings.language, true, false, entry.recent_rank < RecentBook::limit, item);
        entry.status = std::move(item.status);
    }
    entry.described = true;
}

ReaderApp::Impl::Cover ReaderApp::Impl::draw_cover(const Entry &entry, int x, int y, bool decode,
                                                   int width, int height) {
    if (entry.directory || txt_name(entry.path)) return Cover::None;
    auto found = std::find_if(covers.begin(), covers.end(), [&](const auto &cover) {
        return cover.path == entry.path;
    });
    if (async_content) {
        if (found == covers.end()) {
            const bool sd_idle = !save_job && !bookmark_job && !foreground_job && !counting_job && !cover_job;
            if (sd_idle) {
                struct stat info{};
                if (safe_existing(root, entry.path, &info) && S_ISREG(info.st_mode)) {
                    const auto cached = cover_entry(entry.path, info, kLibraryCoverWidth, kLibraryCoverHeight, true);
                    std::vector<std::uint8_t> pixels;
                    if (cached_cover(cached, pixels)) {
                        if (std::all_of(pixels.begin(), pixels.end(), [](auto byte) { return byte == 0xff; })) pixels = {};
                        if (covers.size() == kCoverSlots) covers.erase(covers.begin());
                        covers.push_back({entry.path, info.st_size, info.st_mtime, std::move(pixels)});
                        found = covers.end() - 1;
                    }
                }
            }
            if (found == covers.end()) {
                if (cover_attempts >= kCoverAttempts) return Cover::None;
                request_library_item(entry.path).cover = true;
                return Cover::Undecoded;
            }
        }
    } else {
        struct stat info{};
        if (!safe_existing(root, entry.path, &info)) return Cover::None;
        if (found != covers.end() && (found->size != info.st_size || found->modified != info.st_mtime)) {
            covers.erase(found);
            found = covers.end();
        }
        if (found == covers.end()) {
            const auto cached = cover_entry(entry.path, info, kLibraryCoverWidth, kLibraryCoverHeight, true);
            std::vector<std::uint8_t> pixels;
            if (!cached_cover(cached, pixels)) {
                if (!decode) return Cover::Undecoded;
                auto decoded = decode_cover(entry.path, cached, kLibraryCoverWidth, kLibraryCoverHeight, true);
                if (!decoded) return Cover::None;
                pixels = std::move(*decoded);
            }
            if (std::all_of(pixels.begin(), pixels.end(), [](auto byte) { return byte == 0xff; })) pixels = {};
            if (covers.size() == kCoverSlots) covers.erase(covers.begin());
            covers.push_back({entry.path, info.st_size, info.st_mtime, std::move(pixels)});
            found = covers.end() - 1;
        }
    }
    std::rotate(found, found + 1, covers.end());
    const auto& pixels = covers.back().pixels;
    if (pixels.empty()) return Cover::None;
    if (width == kLibraryCoverWidth && height == kLibraryCoverHeight)
        blit(pixels, x, y, width, height);
    else blit_reduced(pixels, kLibraryCoverWidth, kLibraryCoverHeight, x, y, width, height);
    return Cover::Drawn;
}

void ReaderApp::Impl::draw_library(bool decode, bool keep_cover_attempts) {
    if (!chapter_session_in_library || !card_available) release_chapter_session();
    if (async_content) {
        if (!controlled_storage && !keep_cover_attempts) invalidate_library_metadata();
        else cancel_covers();
    }
    if (!keep_cover_attempts) {
        cover_attempts = 0; cover_retry_after = {};
        cover_notice.clear();
    }
    decode = decode || display.busy();
    bool undecoded = false;
    view = View::Library;
    if (!async_content && library_listing_dirty && library_work_allowed()) scan_library();
    if (library_pages() <= 1) library_page_chooser_open = false;
    hits.clear();
    canvas.clear();

    // Top tabs: [0, 0, 684, 80], bottom rule 2px at y=78
    constexpr int tabs_h = 80;
    constexpr int tab_w = 171;
    constexpr int tab_mid = 39;
    canvas.fill_rect(0, tabs_h - 2, 684, 2, 1);
    if (folder.empty()) {
        center_font(ui_bold, tr("书库"), 0, top_for_middle(ui_bold, 28, tab_mid), tab_w, 28, 1, false);
        canvas.fill_rect(24, tabs_h - 8, tab_w - 48, 6, 1);
        if (card_available) {
            center_font(ui, statistics_entry(false), tab_w, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
            hits.push_back({tab_w, 0, tab_w, tabs_h, StatisticsOpen});
            center_font(ui, tr("导入"), tab_w * 2, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
            hits.push_back({tab_w * 2, 0, tab_w, tabs_h, Import});
        }
        center_font(ui, tr("设置"), tab_w * 3, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
        hits.push_back({tab_w * 3, 0, tab_w, tabs_h, Settings});
    } else {
        const auto slash = folder.find_last_of('/');
        const auto parent = slash == std::string::npos ? "" : folder.substr(0, slash);
        const bool parent_is_library = folder_root || parent.empty() || parent == library_home_root;
        const std::string back_label = std::string("‹ ") + (parent_is_library ? std::string(tr("书库")) : basename(parent));
        const int back_w = std::min(text_width(ui, back_label, 24), 160);
        text(ui, back_label, 24, top_for_middle(ui, 24, tab_mid), 24, back_w, 1, false);
        const int title_x = 24 + back_w + 18;
        const int title_avail = std::max(40, tab_w * 2 - title_x - 12);
        text(ui_bold, basename(folder), title_x, top_for_middle(ui_bold, 26, tab_mid), 26, title_avail, 1, false);
        hits.push_back({0, 0, tab_w * 2, tabs_h, Back});
        if (card_available) {
            center_font(ui, tr("导入"), tab_w * 2, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
            hits.push_back({tab_w * 2, 0, tab_w, tabs_h, Import});
        }
        center_font(ui, tr("设置"), tab_w * 3, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
        hits.push_back({tab_w * 3, 0, tab_w, tabs_h, Settings});
    }

    if (library_listing_dirty && card_available && library_listing_refresh != LibraryListingRefresh::ReorderVisible) {
        draw_library_footer(tr("正在读取书库目录…"));
        return;
    }

    const bool reading = card_available && library_resume();
    auto draw_typographic_cover = [&](const std::string& label, int cx, int cy, int cw, int ch) {
        canvas.fill_rect(cx, cy, cw, ch, 3);
        if (cw < 120) {
            const auto init = typographic_initials(label);
            center_font(ui, init, cx + 4, top_for_middle(ui, 20, cy + ch / 2), cw - 8, 20, 15, false);
        } else {
            const int tw = cw - 16;
            const int th = title_lines(ui, label, cx + 8, cy, tw, 20, false, 4, 15, false, true, 25);
            title_lines(ui, label, cx + 8, cy + std::max(8, (ch - th) / 2), tw, 20, false, 4, 15, true, true, 25);
        }
    };

    auto draw_stats_bar = [&](int y) {
        constexpr int stats_x = 26, stats_h = 64;
        constexpr int col_w[3] = {192, 207, 233};
        const int col_x[3] = {stats_x, stats_x + col_w[0], stats_x + col_w[0] + col_w[1]};
        const std::uint64_t mins[3] = {
            library_stats_day_ms / 60000ULL,
            library_stats_week_ms / 60000ULL,
            library_stats_month_ms / 60000ULL,
        };
        const bool en = settings.language == i18n::Language::English;
        const char* prefixes[3] = {en ? "Day: " : "今日 ", en ? "Week: " : "本周 ", en ? "Month: " : "本月 "};
        const char* suffix = en ? " mins" : " 分钟";
        const int mid_y = y + stats_h / 2;
        for (int c = 0; c < 3; ++c) {
            if (c > 0) canvas.fill_rect(col_x[c], y + 15, 2, 34, 1);
            const std::string num = std::to_string(mins[c]);
            const int pw = text_width(ui, prefixes[c], 20);
            const int nw = text_width(ui_bold, num, 24);
            const int sw = text_width(ui, suffix, 20);
            const int total_w = pw + nw + sw;
            int dx = col_x[c] + std::max(4, (col_w[c] - total_w) / 2);
            ui.set_pixel_size(20);
            const int reg_asc = ui.metrics().ascender;
            ui_bold.set_pixel_size(24);
            const int bold_top = top_for_middle(ui_bold, 24, mid_y);
            const int baseline = bold_top + ui_bold.metrics().ascender;
            const int reg_top = baseline - reg_asc;
            text(ui, prefixes[c], dx, reg_top, 20, pw + 2, 1, false);
            dx += pw;
            text(ui_bold, num, dx, bold_top, 24, nw + 2, 1, false);
            dx += nw;
            text(ui, suffix, dx, reg_top, 20, sw + 2, 1, false);
        }
        hits.push_back({24, y - 2, 636, stats_h + 4, StatisticsOpen});
    };

    if (!card_available || library_scan_failed() || (library_listing.entries.empty() && !library_listing.omitted_entry)) {
        if (card_available && !library_scan_failed() && folder.empty() && !reading) {
            draw_first_use();
            draw_library_footer(library_listing.status == LibraryScan::Complete ? notice() : library_scan_notice());
            return;
        }
        const int top = 104;
        const int y = top + 120;
        if (!card_available || library_scan_failed()) {
            draw_library_problem(top);
        } else {
            text(ui_bold, folder.empty() ? tr("书库里还没有书") : tr("这个文件夹是空的"), 36, y, 40, 612, 1, false);
            const int height = wrapped(folder.empty() ? trf("把 EPUB 或 TXT 放入{path}，或使用「导入」。", {{"path", library_location()}})
                                                      : tr("用「导入」把 EPUB 或 TXT 复制到 TF 卡，或返回上一级。"), 36, y + 76, 612, 28);
            button(Import, tr("导入"), 24, y + 104 + height, 636, 96);
        }
        draw_library_footer(library_listing.status == LibraryScan::Complete ? notice() : library_scan_notice());
        schedule_library_details();
        return;
    }

    // Panel: Continue reading (when reading) + Stats bar
    if (reading) {
        outline(24, 94, 636, 368, 2, 1);
        canvas.fill_rect(26, 394, 632, 2, 1);
        const auto recent = has_book() ? book_path : last_book;
        Entry resume_entry{recent, basename(recent), false};
        if (has_book() && !document.metadata().title.empty()) {
            resume_entry.title = document.metadata().title;
            resume_entry.author = document.metadata().author;
            resume_entry.metadata_loaded = true;
        } else {
            load_metadata(resume_entry);
        }
        const auto resume_title = entry_title(resume_entry);
        constexpr int rcx = 32, rcy = 102, rcw = 214, rch = 286;
        const auto cover = draw_cover(resume_entry, rcx, rcy, decode, rcw, rch);
        undecoded = undecoded || cover == Cover::Undecoded;
        if (cover != Cover::Drawn) draw_typographic_cover(resume_title, rcx, rcy, rcw, rch);
        outline(rcx, rcy, rcw, rch, 2, 1);

        std::string raw_chapter, resume_pct;
        if (has_book() && page.end > page.start) {
            raw_chapter = chapter_label();
            resume_pct = book_percent();
        } else if (!has_book()) {
            if (async_content) {
                if (library_resume_position) raw_chapter = *library_resume_position;
                else if (cover_attempts < kCoverAttempts) request_library_item(last_book).position = true;
            } else {
                const auto recalled = store.recalled_position(last_book, settings.language);
                raw_chapter = recalled.first;
                resume_pct = recalled.second;
            }
        }
        auto [chap_num, chap_title] = split_chapter_heading(raw_chapter);
        if (chap_num.empty() && !resume_pct.empty()) chap_num = resume_pct;
        if (chap_num.empty() && chap_title.empty()) chap_title = tr("打开后恢复已保存的位置");

        constexpr int text_x = 264;
        constexpr int text_w = 344;
        const int one_line_h = title_lines(ui_bold, resume_title, 0, 0, text_w, 36, false, 1, 1, false, false, 48);
        const int title_h = title_lines(ui_bold, resume_title, 0, 0, text_w, 36, false, 2, 1, false, false, 48);
        const bool title_wraps = title_h > one_line_h;
        const bool show_author = !title_wraps && !resume_entry.author.empty();
        const int chap_max_rows = title_wraps ? 1 : 2;
        const int chap_title_h = chap_title.empty() ? 0 :
            title_lines(ui, chap_title, 0, 0, text_w, 24, false, chap_max_rows, 1, false, false, 33);

        int block_h = 28 + 8 + title_h;
        if (show_author) block_h += 3 + 32;
        block_h += 18 + 1 + 12;
        if (!chap_num.empty()) block_h += 28;
        block_h += chap_title_h;

        int ty = 96 + std::max(10, (298 - block_h) / 2);
        const std::string resume_lbl = settings.language == i18n::Language::English
            ? std::string("CONTINUE READING") : std::string(tr("继续阅读"));
        if (settings.language == i18n::Language::English) {
            ui.set_pixel_size(20);
            const int base = ty + ui.metrics().ascender;
            int lx = text_x;
            for (char ch : resume_lbl) {
                ui.draw(canvas, static_cast<char32_t>(static_cast<unsigned char>(ch)), lx, base, 1, false);
                lx += ui.advance(static_cast<char32_t>(static_cast<unsigned char>(ch))) + 1;
            }
        } else {
            text(ui, resume_lbl, text_x, ty, 20, text_w, 1, false);
        }
        ty += 28 + 8;
        title_lines(ui_bold, resume_title, text_x, ty, text_w, 36, false, 2, 1, true, false, 48);
        ty += title_h;
        if (show_author) {
            ty += 3;
            text(ui, resume_entry.author, text_x, ty, 24, text_w, 1, false);
            ty += 32;
        }
        ty += 18;
        canvas.fill_rect(text_x, ty, text_w, 1, 8);
        ty += 13;
        if (!chap_num.empty()) {
            text(ui, chap_num, text_x, ty, 20, text_w, 1, false);
            ty += 28;
        }
        if (!chap_title.empty()) {
            title_lines(ui, chap_title, text_x, ty, text_w, 24, false, chap_max_rows, 1, true, false, 33);
        }
        draw_chevron(canvas, 636, 245, 1, 8, 2, 1);
        hits.push_back({24, 94, 636, 302, Tools});
        draw_stats_bar(396);
    } else {
        outline(24, 94, 636, 68, 2, 1);
        draw_stats_bar(96);
    }

    // Toolbar: [24, 162/462, 636, 86]
    const int toolbar_y = reading ? 462 : 162;
    constexpr int toolbar_h = 86;
    const int toolbar_mid = toolbar_y + toolbar_h / 2;
    const int btn_y = toolbar_y + 11;
    constexpr int btn_h = 64;

    const auto size = library_page_size(), begin = library_begin();
    const auto end = std::min(begin + size, library_listing.entries.size());
    const auto folders = library_listing.folder_count;
    const auto books = library_listing.entries.size() - folders;
    std::string count;
    if (settings.language == i18n::Language::English) {
        count = (reading ? "More books: " : "Books: ") + std::to_string(books);
        if (folders) count += " · " + std::to_string(folders) + (folders == 1 ? " folder" : " folders");
    } else {
        const bool show_book_count = books || library_listing.omitted_entry;
        const bool mixed_count = folders && show_book_count;
        if (show_book_count)
            count = library_listing.omitted_entry
                ? (mixed_count ? trf("另有 {count} 本", {{"count", std::to_string(books)}})
                               : trf("另有 {count} 本书", {{"count", std::to_string(books)}}))
                : (mixed_count ? trf("{count} 本", {{"count", std::to_string(books)}})
                               : trf("{count} 本书", {{"count", std::to_string(books)}}));
        if (folders)
            count += (count.empty() ? "" : " · ") + trf("{count} 个文件夹", {{"count", std::to_string(folders)}});
    }
    text(ui, count, 24, top_for_middle(ui, 24, toolbar_mid), 24, 268, 1, false);

    // Sort button [300, btn_y, 162, 64]
    const bool sort_recent = library_sort == "recent" && library_listing.recent;
    const bool sort_desc = library_sort == "name_desc";
    const char* sort_text = sort_recent ? "Recent" : "Title";
    {
        constexpr int bx = 300, bw = 162;
        outline(bx, btn_y, bw, btn_h, 2, 1);
        hits.push_back({bx, toolbar_y, bw, toolbar_h, LibrarySort});
        const int tw = text_width(ui, sort_text, 24);
        const int icon_w = 12;
        const int gap = 10;
        const int sx = bx + (bw - (tw + gap + icon_w)) / 2;
        const int mid_y = btn_y + btn_h / 2;
        text(ui, sort_text, sx, top_for_middle(ui, 24, mid_y), 24, tw + 4, 1, false);
        const int ax = sx + tw + gap + 6;
        if (sort_recent || sort_desc) {
            canvas.line(ax, mid_y - 7, ax, mid_y + 7, 1, 2);
            canvas.line(ax - 4, mid_y + 3, ax, mid_y + 7, 1, 2);
            canvas.line(ax + 4, mid_y + 3, ax, mid_y + 7, 1, 2);
        } else {
            canvas.line(ax, mid_y - 7, ax, mid_y + 7, 1, 2);
            canvas.line(ax - 4, mid_y - 3, ax, mid_y - 7, 1, 2);
            canvas.line(ax + 4, mid_y - 3, ax, mid_y - 7, 1, 2);
        }
    }

    // List [476, btn_y, 92, 64] & Grid [568, btn_y, 92, 64]
    auto draw_toggle = [&](int id, const char* label, int bx, bool active, bool skip_left_border) {
        if (active) {
            canvas.fill_rect(bx, btn_y, 92, btn_h, 1);
            center_font(ui_bold, label, bx, top_for_middle(ui_bold, 24, btn_y + btn_h / 2), 92, 24, 15, false);
        } else {
            outline(bx, btn_y, 92, btn_h, 2, 1);
            if (skip_left_border) canvas.fill_rect(bx, btn_y + 2, 2, btn_h - 4, 15);
            center_font(ui, label, bx, top_for_middle(ui, 24, btn_y + btn_h / 2), 92, 24, 1, false);
        }
        hits.push_back({bx, toolbar_y, 92, toolbar_h, id});
    };
    draw_toggle(LibraryList, tr("列表"), 476, !library_grid, false);
    draw_toggle(LibraryGrid, tr("卡片"), 568, library_grid, !library_grid);

    // Books area top rule: [24, 248/548, 636, 2]
    const int books_top = reading ? 548 : 248;
    canvas.fill_rect(24, books_top, 636, 2, 1);

    if (library_grid) {
        static constexpr int grid_x[3] = {24, 260, 496};
        static constexpr int start_y[3] = {259, 547, 835};
        static constexpr int reading_y[2] = {556, 838};
        constexpr int cw = 164, ch = 218;
        for (std::size_t i = begin; i < end; ++i) {
            auto& entry = library_listing.entries[i];
            describe(entry);
            load_metadata(entry);
            const auto label = entry_title(entry);
            const std::size_t slot = i - begin;
            const int gx = grid_x[slot % 3];
            const int gy = reading ? reading_y[slot / 3] : start_y[slot / 3];
            if (entry.directory) {
                canvas.fill_rect(gx, gy, 76, 2, 1);
                canvas.fill_rect(gx, gy, 2, 20, 1);
                canvas.fill_rect(gx + 74, gy, 2, 20, 1);
                outline(gx, gy + 20, cw, ch - 20, 2, 1);
                center_font(ui, tr("文件夹"), gx + 8, top_for_middle(ui, 20, gy + 20 + (ch - 20) / 2), cw - 16, 20, 3, false);
            } else {
                const auto cover = draw_cover(entry, gx, gy, decode, cw, ch);
                undecoded = undecoded || cover == Cover::Undecoded;
                if (cover != Cover::Drawn) draw_typographic_cover(label, gx, gy, cw, ch);
                outline(gx, gy, cw, ch, 2, 1);
                const auto badge = format_progress_badge(entry.status);
                if (!badge.empty()) {
                    constexpr int bw = 68, bh = 36;
                    const int bx = gx + cw - bw;
                    const int by = gy + ch - bh;
                    canvas.fill_rect(bx - 2, by - 2, bw + 2, 2, 15);
                    canvas.fill_rect(bx - 2, by, 2, bh, 15);
                    canvas.fill_rect(bx, by, bw, bh, 1);
                    center_font(ui_bold, badge, bx, top_for_middle(ui_bold, 20, by + bh / 2), bw, 20, 15, false);
                }
            }
            title_lines(ui_bold, label, gx, gy + ch + 4, cw, 20, false, 2, 1, true, true, 26);
            hits.push_back({gx, gy, cw, ch + 4 + 52, EntryBase + static_cast<int>(i)});
        }
    } else {
        static constexpr int start_edges[9] = {250, 359, 467, 576, 684, 793, 901, 1010, 1118};
        static constexpr int reading_edges[5] = {550, 692, 834, 976, 1118};
        const int cw = reading ? 90 : 66;
        const int ch = reading ? 120 : 88;
        const int title_x = reading ? 132 : 108;
        constexpr int content_right = 660;
        for (std::size_t i = begin; i < end; ++i) {
            auto& entry = library_listing.entries[i];
            describe(entry);
            load_metadata(entry);
            const auto label = entry_title(entry);
            const std::size_t slot = i - begin;
            const int y0 = reading ? reading_edges[slot] : start_edges[slot];
            const int y1 = reading ? reading_edges[slot + 1] : start_edges[slot + 1];
            const int row_h = y1 - y0;
            const int row_mid = (y0 + y1) / 2;
            if (slot > 0) canvas.fill_rect(24, y0, 636, 2, 9);
            const int cy = row_mid - ch / 2;
            if (entry.directory) {
                canvas.fill_rect(24, cy, cw / 2, 2, 1);
                canvas.fill_rect(24, cy, 2, 12, 1);
                canvas.fill_rect(24 + cw / 2 - 2, cy, 2, 12, 1);
                outline(24, cy + 12, cw, ch - 12, 2, 1);
            } else {
                const auto cover = draw_cover(entry, 24, cy, decode, cw, ch);
                undecoded = undecoded || cover == Cover::Undecoded;
                if (cover != Cover::Drawn) draw_typographic_cover(label, 24, cy, cw, ch);
                outline(24, cy, cw, ch, 2, 1);
            }

            const auto badge = entry.directory ? std::string{} : format_progress_badge(entry.status);
            const auto date = (!entry.directory && library_listing.recent) ? recent_date(entry.opened_at) : std::string{};
            int right_reserved = 0;
            if (entry.directory) {
                const std::string dir_lbl = std::string(tr("文件夹")) + " ›";
                const int dw = std::min(text_width(ui, dir_lbl, 20), 140);
                text(ui, dir_lbl, content_right - dw, top_for_middle(ui, 20, row_mid), 20, dw, 1, false);
                right_reserved = dw + 16;
            } else if (!badge.empty() || !date.empty()) {
                const int dw = date.empty() ? 0 : std::min(text_width(ui, date, 20), 120);
                const int bw = badge.empty() ? 0 : std::min(text_width(ui_bold, badge, 24), 100);
                const int col_w = std::max(dw, bw);
                if (!date.empty() && !badge.empty()) {
                    text(ui, date, content_right - dw, top_for_middle(ui, 20, row_mid - 15), 20, dw, 1, false);
                    text(ui_bold, badge, content_right - bw, top_for_middle(ui_bold, 24, row_mid + 16), 24, bw, 1, false);
                } else if (!badge.empty()) {
                    text(ui_bold, badge, content_right - bw, top_for_middle(ui_bold, 24, row_mid), 24, bw, 1, false);
                } else {
                    text(ui, date, content_right - dw, top_for_middle(ui, 20, row_mid), 20, dw, 1, false);
                }
                right_reserved = col_w + 18;
            }

            const int title_w = std::max(80, content_right - title_x - right_reserved);
            const int title_max_rows = reading ? 2 : 1;
            const int th = title_lines(ui_bold, label, 0, 0, title_w, 28, false, title_max_rows, 1, false, false, 36);
            const bool has_author = !entry.directory && !entry.author.empty();
            const int total_h = th + (has_author ? 4 + 26 : 0);
            const int ty = row_mid - total_h / 2;
            title_lines(ui_bold, label, title_x, ty, title_w, 28, false, title_max_rows, 1, true, false, 36);
            if (has_author) {
                text(ui, entry.author, title_x, ty + th + 4, 20, title_w, 1, false);
            }
            hits.push_back({24, y0, 636, row_h, EntryBase + static_cast<int>(i)});
        }
    }

    draw_library_footer(library_listing.status != LibraryScan::Complete ? library_scan_notice()
                        : undecoded ? tr("正在生成封面…") : notice());
    if (library_page_chooser_open) draw_library_page_chooser();
    if (async_content) schedule_library_details();
    else if (undecoded)
        deferred = [this] {
            if (view != View::Library) return;
            draw_library(true);
            overlay();
        };
}

void ReaderApp::Impl::draw_library_battery() {
    constexpr int bx_area = 418, by_area = 1126, bw_area = 150, bh_area = 90;
    canvas.fill_rect(bx_area, by_area, bw_area, bh_area, 15);
    const int mid_y = by_area + bh_area / 2;
    const std::string pct = battery_percent ? (std::to_string(*battery_percent) + "%") : std::string{};
    constexpr int icon_w = 49, icon_h = 26;
    constexpr int gap = 10;
    const int tw = pct.empty() ? 0 : text_width(ui, pct, 24);
    const int total_w = (tw ? tw + gap : 0) + ((battery_percent || battery_charging) ? icon_w : 0);
    if (!total_w) return;
    int x = bx_area + std::max(0, (bw_area - total_w) / 2);
    if (!pct.empty()) {
        text(ui, pct, x, top_for_middle(ui, 24, mid_y), 24, tw + 2, 1, false);
        x += tw + gap;
    }
    if (battery_percent || battery_charging) {
        const int iy = mid_y - icon_h / 2;
        outline(x + 1, iy + 1, 42, 24, 3, 1);
        canvas.fill_rect(x + 44, iy + 7, 5, 12, 1);
        if (battery_charging) {
            static constexpr std::uint8_t bolt[] = {0x0C, 0x18, 0x30, 0x7E, 0x7E, 0x0C, 0x18, 0x30};
            for (int row = 0; row < 8; ++row)
                for (int col = 0; col < 8; ++col)
                    if (bolt[row] & (1U << (7 - col)))
                        canvas.fill_rect(x + 15 + col * 2, iy + 5 + row * 2, 2, 2, 1);
        } else if (battery_percent) {
            constexpr int inner_w = 32;
            const int fill_w = std::clamp((*battery_percent * inner_w + 50) / 100, 0, inner_w);
            if (fill_w > 0) canvas.fill_rect(x + 6, iy + 6, fill_w, 14, 1);
        }
    }
}

void ReaderApp::Impl::draw_library_footer(const std::string&) {
    constexpr int fy = 1124, fh = 92;
    constexpr int col_y = 1126, col_h = 90, mid_y = 1171;
    canvas.fill_rect(0, fy, 684, fh, 15);
    canvas.fill_rect(24, fy, 636, 2, 1);

    const std::size_t pages = library_listing.entries.empty() ? 0 : library_pages();
    const bool multi = pages > 1;

    // Col 0: Prev [24, 1126, 92, 90]
    if (multi) {
        draw_chevron(canvas, 68, mid_y, -1, 13, 4, 1);
        canvas.fill_rect(115, col_y + 23, 1, 44, 8);
        hits.push_back({24, col_y, 92, col_h, Prev});
    }

    // Col 1: Clock & Date [116, 1126, 150, 90]
    const std::time_t now = std::time(nullptr);
    const auto clk = reading_footer::clock(now, 7 * 60);
    const auto date = library_date_label(now);
    if (!date.empty()) {
        center_font(ui, clk, 116, top_for_middle(ui, 28, mid_y - 16), 150, 28, 1, false);
        center_font(ui, date, 116, top_for_middle(ui, 20, mid_y + 18), 150, 20, 1, false);
    } else {
        center_font(ui, clk, 116, top_for_middle(ui, 28, mid_y), 150, 28, 1, false);
    }

    // Col 2: Page Jump [266, 1126, 152, 90]
    if (pages > 0) {
        const std::string cur_s = std::to_string(library_page + 1);
        const std::string tot_s = " / " + std::to_string(pages);
        const int cw = text_width(ui_bold, cur_s, 28);
        const int tw = text_width(ui, tot_s, 24);
        const int num_x = 266 + std::max(0, (152 - (cw + tw)) / 2);
        const int num_mid = multi ? (mid_y - 10) : mid_y;
        ui_bold.set_pixel_size(28);
        const int bold_top = top_for_middle(ui_bold, 28, num_mid);
        const int baseline = bold_top + ui_bold.metrics().ascender;
        ui.set_pixel_size(24);
        const int reg_top = baseline - ui.metrics().ascender;
        text(ui_bold, cur_s, num_x, bold_top, 28, cw + 2, 1, false);
        text(ui, tot_s, num_x + cw, reg_top, 24, tw + 2, 1, false);

        if (multi) {
            constexpr int bar_w = 104, bar_h = 7, gap = 5;
            const int bar_x = 266 + (152 - bar_w) / 2;
            const int bar_y = col_y + 67;
            const std::size_t ticks = std::min<std::size_t>(pages, 9);
            const std::size_t active_tick = pages <= 9 ? library_page
                : std::min<std::size_t>(ticks - 1, (library_page * ticks) / pages);
            const int total_gaps = static_cast<int>(ticks - 1) * gap;
            const int tick_w = std::max(4, (bar_w - total_gaps) / static_cast<int>(ticks));
            const int actual_w = tick_w * static_cast<int>(ticks) + total_gaps;
            int tx = bar_x + (bar_w - actual_w) / 2;
            for (std::size_t t = 0; t < ticks; ++t) {
                if (t == active_tick) canvas.fill_rect(tx, bar_y, tick_w, bar_h, 1);
                else outline(tx, bar_y, tick_w, bar_h, 1, 1);
                tx += tick_w + gap;
            }
            hits.push_back({266, col_y, 152, col_h, LibraryJump});
        }
    }

    // Col 3: Battery [418, 1126, 150, 90]
    draw_library_battery();

    // Col 4: Next [568, 1126, 92, 90]
    if (multi) {
        canvas.fill_rect(568, col_y + 23, 1, 44, 8);
        draw_chevron(canvas, 616, mid_y, 1, 13, 4, 1);
        hits.push_back({568, col_y, 92, col_h, Next});
    }
}

void ReaderApp::Impl::draw_library_page_chooser() {
    const std::size_t pages = library_pages();
    if (pages <= 1) return;
    constexpr int dx = 24, dw = 636, pad_x = 22, pad_top = 12, pad_bot = 24;
    constexpr int header_h = 68, btn_h = 86, gap = 12;
    const int dh = pad_top + header_h + gap + btn_h + pad_bot;
    const int dy = 1124 - dh;
    canvas.fill_rect(dx, dy, dw, dh, 15);
    outline(dx, dy, dw, dh, 3, 1);

    // Replace underlying hits inside dialog bounds
    hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Hit& h) {
        return h.y + h.h > dy && h.y < dy + dh;
    }), hits.end());

    const std::string title = settings.language == i18n::Language::English ? "Go to page" : tr("跳转页面");
    const std::string close_lbl = settings.language == i18n::Language::English ? "Close" : tr("关闭");
    text(ui, title, dx + pad_x, top_for_middle(ui, 24, dy + pad_top + header_h / 2), 24, 380, 1, false);
    const int close_w = std::max(100, text_width(ui, close_lbl, 24) + 36);
    center_font(ui, close_lbl, dx + dw - pad_x - close_w, top_for_middle(ui, 24, dy + pad_top + header_h / 2), close_w, 24, 1, false);
    hits.push_back({dx + dw - pad_x - close_w, dy + pad_top, close_w, header_h, LibraryJumpClose});

    // Show up to 6 page choices (centered window around current page if pages > 6)
    const std::size_t max_btns = 6;
    std::size_t start_p = 0;
    std::size_t count = pages;
    if (pages > max_btns) {
        count = max_btns;
        if (library_page > max_btns / 2) start_p = library_page - max_btns / 2;
        if (start_p + count > pages) start_p = pages - count;
    }
    const int inner_w = dw - pad_x * 2;
    const int btn_w = (inner_w - gap * static_cast<int>(count - 1)) / static_cast<int>(count);
    const int by = dy + pad_top + header_h + gap;
    int bx = dx + pad_x;
    for (std::size_t k = 0; k < count; ++k) {
        const std::size_t p = start_p + k;
        const bool active = p == library_page;
        const std::string lbl = std::to_string(p + 1);
        if (active) {
            canvas.fill_rect(bx, by, btn_w, btn_h, 1);
            center_font(ui_bold, lbl, bx, top_for_middle(ui_bold, 24, by + btn_h / 2), btn_w, 24, 15, false);
        } else {
            outline(bx, by, btn_w, btn_h, 2, 1);
            center_font(ui, lbl, bx, top_for_middle(ui, 24, by + btn_h / 2), btn_w, 24, 1, false);
        }
        hits.push_back({bx, by, btn_w, btn_h, LibraryJumpPageBase + static_cast<int>(p)});
        bx += btn_w + gap;
    }
}

void ReaderApp::Impl::schedule_library_details() {
    if (visible_requests.empty()) return;
    auto& request = pending_covers.emplace();
    request.kind = ContentJob::Kind::LibraryCovers;
    request.root = root;
    request.generation = cover_generation;
    request.covers = std::move(visible_requests);
    request.library_language = settings.language;
}

void ReaderApp::Impl::inspect_book(const std::string &path, bool keep_message) {
    if (!keep_message) message.clear();
    ++detail_generation;
    detail_statistics_ms.reset();
    detail_statistics_due = true;
    detail_path = path; detail_metadata = {}; detail_progress = {}; detail_cover.reset();
    detail_position.clear(); detail_error.clear(); detail_size.reset();
    if (async_content && safe_existing(root, path)) {
        abandon_content(); invalidate_counting(); release_counting();
        begin_open(path, ContentJob::Kind::Inspect); return;
    }
    struct stat st{};
    if (!safe_existing(root, path) || stat((root + "/" + path).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        detail_error = tr("原文件不可用，请检查 TF 卡。");
    } else {
        detail_size = st.st_size;
        EpubDocument inspected;
        if (inspected.open(root + "/" + path, detail_error)) {
            const auto *source = &inspected;
            detail_metadata = source->metadata();
            detail_progress = store.load_progress(path, detail_metadata.book_id, revision_for(path, detail_metadata));
            if (detail_progress.record) {
                const auto &anchor = detail_progress.record->anchor;
                for (const auto &item : source->toc())
                    if (item.resource == anchor.resource) { detail_position = item.label; break; }
                if (detail_position.empty()) detail_position = tr("已保存阅读位置");
            }
        }
    }
    draw_details();
}

void ReaderApp::Impl::draw_detail_statistics_row() {
    const bool no_records = detail_statistics_ms && !*detail_statistics_ms;
    const auto value = no_records ? std::string(tr("暂无记录")) :
        detail_statistics_ms ? statistics_duration(*detail_statistics_ms) : std::string{};
    value_row(StatisticsOpenBook, statistics_entry(true), "", value,
              book_details_statistics_region.y, book_details_statistics_region.height,
              false, true, false, true, no_records ? 3 : 1);
}

void ReaderApp::Impl::redraw_detail_statistics_row() {
    detail_statistics_redraw = false;
    const auto& region = book_details_statistics_region;
    canvas.fill_rect(region.x, region.y, region.width, region.height, 15);
    hits.erase(std::remove_if(hits.begin(), hits.end(), [](const Hit& hit) {
        return hit.id == StatisticsOpenBook;
    }), hits.end());
    draw_detail_statistics_row();
    display.present({{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay,
                     RefreshIntent::Content, region});
}

void ReaderApp::Impl::draw_details() {
    view = View::BookDetails;
    detail_statistics_redraw = false;
    hits.clear(); canvas.clear(); header(tr("书籍详情"), Back, tr("书库"));
    const auto title = detail_metadata.title.empty() ? basename(detail_path) : detail_metadata.title;
    struct stat info{};
    std::vector<std::uint8_t> cover;
    if (async_content) { if (detail_cover) cover = detail_cover->pixels(); }
    else if (detail_error.empty() && stat((root + "/" + detail_path).c_str(), &info) == 0)
        cover = cover_pixels(detail_path, info, 120, 160, false);
    const bool covered = !cover.empty();
    // Hero book card [24, 98, 636, 254]
    outline(24, 98, 636, 254, 2, 1);
    constexpr int cx = 42, cy = 116, cw = 164, ch = 218;
    if (covered) blit_reduced(cover, 120, 160, cx, cy, cw, ch);
    else {
        canvas.fill_rect(cx, cy, cw, ch, 3);
        const int th = title_lines(ui_bold, title, cx + 10, cy, cw - 20, 22, false, 4, 15, false, true, 28);
        title_lines(ui_bold, title, cx + 10, cy + std::max(10, (ch - th) / 2), cw - 20, 22, false, 4, 15, true, true, 28);
    }
    outline(cx, cy, cw, ch, 2, 1);
    constexpr int tx = 224, tw = 418;
    int tsize = 32;
    while (tsize > 24 && title_lines(ui_bold, title, 0, 0, tw, tsize, false, 2, 1, false, false, tsize + 10) > 96) tsize -= 2;
    const int title_h = title_lines(ui_bold, title, tx, 120, tw, tsize, false, 2, 1, true, false, tsize + 10);
    const std::string author = detail_metadata.author.empty() ? std::string(tr("作者未知")) : detail_metadata.author;
    text(ui, author, tx, 120 + title_h + 6, 22, tw, 3, false);
    const int div_y = std::max(216, 120 + title_h + 44);
    canvas.fill_rect(tx, div_y, tw, 1, 8);
    const auto progress = detail_progress.record ? detail_position :
        (detail_progress.status == StoreStatus::Missing || detail_progress.status == StoreStatus::Cleared)
        ? tr("尚无本地阅读记录") : tr("阅读记录无法验证");
    const auto sync = txt_name(detail_path) ? tr("仅本地") :
        detail_path == book_path && detail_metadata.book_id == document.metadata().book_id ? sync_badge() : tr("打开书籍后检查");
    const std::string sz = detail_size ? file_size(*detail_size) : std::string(tr("未知"));
    text(ui, std::string(tr("进度")) + ": " + progress, tx, div_y + 14, 20, tw, 1, false);
    text(ui, std::string(tr("同步")) + ": " + sync, tx, div_y + 44, 20, tw, 1, false);
    text(ui, std::string(tr("原书占用")) + ": " + sz, tx, div_y + 74, 20, tw, 1, false);

    if (detail_error.empty()) button(DetailOpen, detail_progress.record ? tr("继续阅读") : tr("打开书籍"), 24, 376, 636, 82, true, 26, true);
    else wrapped(trf("无法打开：{reason}。", {{"reason", reason(detail_error, tr("无法解析文件内容"))}}), 24, 384, 636, 24);

    canvas.fill_rect(24, 756, 636, 2, 1);
    if (detail_error.empty()) draw_detail_statistics_row();
    if (detail_error.empty()) button(DetailReset, tr("清除本地阅读进度"), 24, 884, 636, 82, false, 24, false);
    button(DetailDelete, tr("删除原书文件"), 24, 984, 636, 82, false, 24, false);
    footer_bar(notice());
}

void ReaderApp::Impl::manage_book() {
    if (!bookmark_io_ready()) return;
    if (detail_path == book_path) {
        cancel_sync();
        session.open("", "", writer);
        document.close(); book_path.clear(); release_author_fonts(); clear_inline_image_cache(); release(chapter); page = {};
        links.clear(); clear_page_history(); link_return.reset(); confirmed_link_return.reset();
        sync_return = confirmed_sync_return = false;
        last_recorded.clear();
    }
    abandon_content(); foreground_job.reset(); stop_covers(); clear_prefetch();
    stop_counting_job();
    identities.clear();
    rtc_book_identity_clear();
    font_identity.clear(); font_scan.reset(); effective_font.clear();
    const auto result = store.manage_book(management_snapshot, delete_original, detail_metadata.book_id, revision_for(detail_path, detail_metadata));
    if (result != StoreStatus::Ok) {
        error(result == StoreStatus::ExternalChange ? tr("文件已被外部修改，操作未执行。请重新打开书籍详情。") :
              tr("操作未完成，请检查 TF 卡并重新打开详情核实文件状态。"));
        return;
    }
    if (acknowledged_record && acknowledged_record->book_id == detail_metadata.book_id) acknowledged_record.reset();
    if (unconfirmed_upload && unconfirmed_upload->record.book_id == detail_metadata.book_id) unconfirmed_upload.reset();
    covers.erase(std::remove_if(covers.begin(), covers.end(), [&](const auto& cover) { return cover.path == detail_path; }), covers.end());
    if (delete_original) {
        if (last_book == detail_path) last_book.clear();
        message = tr("原书已删除，阅读记录保留");
        scan_library(); draw_library();
    } else {
        store.save_cache(FileStore::position_cache_name(detail_path), "");
        if (last_book == detail_path) library_resume_position.reset();
        for (auto& entry : library_listing.entries) {
            if (entry.path == detail_path) { entry.described = false; entry.status.clear(); break; }
        }
        message = tr("本地进度已清除，远端记录未修改");
        inspect_book(detail_path, true);
    }
    overlay();
}

}
