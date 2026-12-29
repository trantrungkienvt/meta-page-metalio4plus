#include "app_impl.h"

namespace pico_page {

bool ReaderApp::Impl::open(std::string path) {
    if (display.busy() || !card_available) return false;
    footnote_popup_open = false;
    reset_contents_jump();
    pause_statistics();
    statistics_flush_requested = statistics_collector.pending_count() != 0;
    auto library_session = chapter_session_in_library && view == View::Library && path == book_path
        ? std::move(chapter_session) : nullptr;
    const auto library_stream_bytes = chapter_stream_bytes;
    abandon_content();
    invalidate_counting();
    if (counting_job) counting_job->cancel();
    remote_anchor.reset();
    refresh_badge_config();
    clear_body_cache();
    clear_prefetch();
    if (!safe_existing(root, path)) {
        error(tr("书籍路径无效或包含符号链接"));
        return false;
    }
    if (has_book()) {
        if (async_content) { remember_position(); schedule_save(); }
        else if (!persist()) { error(message); return false; }
        else remember_position();
    }
    save_pages();
    if (async_content) {
        if (library_session) {
            chapter_session = std::move(library_session);
            chapter_stream_bytes = library_stream_bytes;
        }
        return begin_open(path);
    }
    std::string detail;
    if (!open_document(path, detail)) {
        book_path.clear();
        session.open("", "", writer);
        open_failed(detail, path);
        return false;
    }
    return finish_open(path);
}

bool ReaderApp::Impl::finish_open(const std::string& path, ContentJob::Result* loaded) {
    std::string detail;
    cancel_sync();
    link_return.reset();
    confirmed_link_return.reset();
    sync_return = confirmed_sync_return = false;
    book_path = path;
    author_fonts.clear(); author_fonts_released = false; author_fonts_stable = true;
    last_book = path;
    last_recorded.clear();
    recent_save_failed = false;
    const auto configuration = loaded ? loaded->configuration : store.load_settings(path);
    settings = configuration.settings;
    load_fonts();
    clear_page_history();
    reset_pages();
    load_bookmarks(loaded ? &loaded->bookmarks : nullptr);
    contents_bookmarks = false;
    const auto restored =
        loaded ? loaded->progress : store.load_progress(path, document.metadata().book_id, revision_for(path, document.metadata()));
    open_statistics_book();
    session.open(document.metadata().book_id, revision_for(path, document.metadata()), writer, restored.record);
    if (restored.status != StoreStatus::Ok && restored.status != StoreStatus::Missing && restored.status != StoreStatus::Cleared) {
        error(tr("原进度读取失败。为保护阅读记录，已停止打开本书。原书和进度文件都没有被修改。"), path);
        return false;
    }
    chapter_index = 0;
    offset = 0;
    message.clear();
    if (!configuration.diagnostics.empty())
        message = trf("{problem}，本次使用默认值；原文件未修改", {{"problem", settings_file_problem(configuration.diagnostics)}});
    else if (!bookmarks_usable())
        message = bookmarks.status == StoreStatus::IdentityMismatch ? tr("书签与当前原书不符，未使用；原文件已保留")
                                                                    : tr("书签文件无法读取，已保留原文件；阅读进度不受影响");
    else if (font_fallback)
        message = builtin_body ? tr(kBuiltinFontNotice) : tr(kFallbackFontNotice);
    else if (weight_unavailable)
        message = tr(kWeightUnavailableNotice);
    if (restored.status != StoreStatus::Ok && restored.status != StoreStatus::Missing && restored.status != StoreStatus::Cleared)
        message = tr("原进度无法读取，未覆盖原记录");
    if (loaded) {
        adopt_chapter_cache(std::move(loaded->content_cache));
        chapter = std::move(loaded->chapter);
        author_fonts = std::move(loaded->author_fonts); author_fonts_stable = loaded->author_fonts_stable;
        chapter_index = loaded->chapter_index;
        offset = loaded->offset;
    } else if (restored.record) {
        if (!document.chapter_index_for(restored.record->anchor.resource, chapter_index) ||
            !load_anchored_content(store, document, chapter_index, chapter, detail, reading_detail(),
                                   restored.record->anchor, restored_offset)) {
            error(memory_error(detail) ? chapter_error(detail) : tr("保存的位置无法映射，请保留进度文件并检查原书"));
            return false;
        }
        offset = restored_offset;
        author_fonts = prepare_embedded_fonts(store, document, chapter, author_fonts_stable);
    } else {
        std::size_t first = 0;
        while (first + 1 < document.spine().size() && !document.spine()[first].linear)
            ++first;
        if (!load_chapter(first))
            return false;
    }
    return show_page(offset);
}

void ReaderApp::Impl::draw_progress_bar(int x, int y, int width, int height, double fraction) {
    if (width <= 0 || height <= 0) return;
    const double clamped = std::clamp(fraction, 0.0, 1.0);
    canvas.fill_rect(x, y, width, height, 13);
    if (height >= 4) outline(x, y, width, height, 1, 5);
    const int fill = static_cast<int>(std::lround(clamped * width));
    if (fill > 0) canvas.fill_rect(x, y, fill, height, 1);
}

void ReaderApp::Impl::draw_reading_header_bar() {
    if (settings.fullscreen_reading || link_return) return;
    if (settings.header_mode == "none" && settings.header_clock == "none") return;
    canvas.fill_rect(0, 0, 684, 42, 15);
    const int left_pad = std::max(24, settings.margin_x_px);
    const int right_pad = left_pad;
    int title_left = left_pad;
    int title_right = 684 - right_pad;
    if (bookmarked(page.start, page.end)) title_right = std::min(title_right, bookmark_cell_left - 8);
    constexpr int header_font_px = 21;
    constexpr int header_mid_y = 21;
    const int header_y = top_for_middle(ui, header_font_px, header_mid_y);
    if (settings.header_clock != "none") {
        const auto clk = reading_footer::clock(std::time(nullptr), 7 * 60);
        const int cw = text_width(clk, header_font_px);
        if (settings.header_clock == "left") {
            text(clk, title_left, header_y, header_font_px, cw, 2);
            title_left += cw + 16;
        } else if (settings.header_clock == "right") {
            text(clk, title_right - cw, header_y, header_font_px, cw, 2);
            title_right -= cw + 16;
        }
    }
    if (settings.header_mode != "none" && title_right > title_left + 40) {
        std::string title;
        if (settings.header_mode == "book") {
            title = document.metadata().title.empty() ? basename(book_path) : document.metadata().title;
        } else {
            title = chapter_label();
            if (title.empty()) title = document.metadata().title.empty() ? basename(book_path) : document.metadata().title;
        }
        text(body, title, title_left, top_for_middle(body, header_font_px, header_mid_y), header_font_px, title_right - title_left, 2);
    }
}

void ReaderApp::Impl::footer() {
    if (settings.fullscreen_reading) {
        canvas.fill_rect(0, fullscreen_notice_top, 684, 1216 - fullscreen_notice_top, 15);
        const auto& status = notice();
        if (!status.empty()) text(status, 36, top_for_middle(ui, 18, 1204), 18, 612, 3);
        return;
    }
    const bool has_footer_text = settings.footer_position != "none" || settings.footer_battery != "none";
    const int bar_h = settings.progress_bar_thickness == "thin" ? 3 : settings.progress_bar_thickness == "thick" ? 10 : 6;
    const int bar_y = 1216 - bar_h - 4;
    if (!has_footer_text && notice().empty()) {
        if (settings.progress_bar != "none") {
            const int strip_top = bar_y - 4;
            canvas.fill_rect(0, strip_top, 684, 1216 - strip_top, 15);
            double frac = 0.0;
            if (settings.progress_bar == "chapter") {
                frac = chapter.text.empty() ? 0.0 : static_cast<double>(page.end) / static_cast<double>(chapter.text.size());
            } else {
                if (const auto current = current_page(); current && total_pages() > 0)
                    frac = static_cast<double>(current) / static_cast<double>(total_pages());
                else
                    frac = estimated_fraction(page.end);
            }
            draw_progress_bar(16, bar_y, 684 - 32, bar_h, frac);
        }
        return;
    }
    canvas.fill_rect(0, footer_top, 684, 1216 - footer_top, 15);
    const int left_pad = std::max(24, settings.margin_x_px);
    const int footer_mid_y = settings.progress_bar != "none" ? (bar_y - 15) : 1195;
    constexpr int footer_font_px = 22;
    const int text_y = top_for_middle(ui, footer_font_px, footer_mid_y);
    std::string left_text;
    bool use_body_font = false;
    if (!notice().empty()) {
        left_text = message;
    } else if (settings.footer_position == "pages_percent") {
        const auto current = current_page();
        const double frac = (current && total_pages() > 0)
            ? static_cast<double>(current) / static_cast<double>(total_pages())
            : estimated_fraction(page.end);
        const auto pct = reading_footer::percent(frac, current || pages_complete);
        if (current) left_text = std::to_string(current) + " / " + std::to_string(total_pages()) + " · " + pct;
        else if (pages_complete) left_text = std::to_string(total_pages()) + " p · " + pct;
        else if (const auto est = estimated_pages(); est.second > 0)
            left_text = "~" + std::to_string(est.first) + " / " + std::to_string(est.second) + " · " + pct;
        else left_text = pct;
    } else if (settings.footer_position == "pages") {
        footer_position = reading_footer::Position::Pages;
        left_text = footer_position_text();
    } else if (settings.footer_position == "percent") {
        footer_position = reading_footer::Position::Percent;
        left_text = footer_position_text();
    } else if (settings.footer_position == "chapters") {
        footer_position = reading_footer::Position::Chapters;
        left_text = footer_position_text();
    } else if (settings.footer_position == "chapter_name") {
        footer_position = reading_footer::Position::ChapterName;
        left_text = footer_position_text();
        use_body_font = true;
    }
    if (!left_text.empty()) {
        text(use_body_font ? body : ui, left_text, left_pad,
             use_body_font ? top_for_middle(body, footer_font_px, footer_mid_y) : text_y,
             footer_font_px, 440, 2);
    }
    footer_charging = battery_charging;
    const int right_edge = 684 - left_pad;
    if (settings.footer_battery == "clock") {
        const auto clk = reading_footer::clock(std::time(nullptr), 7 * 60);
        const int cw = text_width(clk, footer_font_px);
        text(clk, right_edge - cw, text_y, footer_font_px, cw, 2);
    } else if (settings.footer_battery == "percent") {
        if (battery_percent) {
            const auto pct = std::to_string(*battery_percent) + "%";
            const int bw = text_width(pct, footer_font_px);
            text(pct, right_edge - bw, text_y, footer_font_px, bw, 2);
        } else if (battery_charging) {
            draw_battery_icon(right_edge - 18, footer_mid_y);
        }
    } else if (settings.footer_battery == "icon") {
        draw_battery_icon(right_edge - 18, footer_mid_y);
    } else if (settings.footer_battery == "both") {
        if (battery_percent) {
            const auto pct = std::to_string(*battery_percent) + "%";
            const int bw = text_width(pct, footer_font_px);
            text(pct, right_edge - 44 - bw, text_y, footer_font_px, bw, 2);
        }
        draw_battery_icon(right_edge - 18, footer_mid_y);
    }
    if (settings.progress_bar != "none") {
        double frac = 0.0;
        if (settings.progress_bar == "chapter") {
            frac = chapter.text.empty() ? 0.0 : static_cast<double>(page.end) / static_cast<double>(chapter.text.size());
        } else {
            if (const auto current = current_page(); current && total_pages() > 0)
                frac = static_cast<double>(current) / static_cast<double>(total_pages());
            else
                frac = estimated_fraction(page.end);
        }
        draw_progress_bar(16, bar_y, 684 - 32, bar_h, frac);
    }
}

void ReaderApp::Impl::draw_battery_icon(int center_x, int center_y) {
    if (!battery_charging && !battery_percent) return;
    constexpr int width = 32, height = 16, terminal_width = 3;
    const int x = center_x - (width + terminal_width) / 2, y = center_y - height / 2;
    outline(x, y, width, height, 2, 2);
    canvas.fill_rect(x + width, center_y - 3, terminal_width, 6, 2);
    if (battery_charging) {
        static constexpr std::uint8_t bolt[] = {0x0C, 0x18, 0x30, 0x7E, 0x7E, 0x0C, 0x18, 0x30};
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                if (bolt[row] & (1U << (7 - col))) canvas.pixel(x + (width - 8) / 2 + col, y + 4 + row, 2);
    } else {
        const int inner_w = width - 8;
        const int fill_w = std::clamp((*battery_percent * inner_w + 50) / 100, 0, inner_w);
        if (fill_w > 0) canvas.fill_rect(x + 4, y + 4, fill_w, height - 8, 2);
    }
}

void ReaderApp::Impl::reclaim_caches() {
#ifdef ESP_PLATFORM
    constexpr std::size_t minimum_free_psram_bytes = 1024U * 1024;
#endif
    if (chapter_session_in_library) {
        bool release_parked_session = view != View::Library || !card_available;
#ifdef ESP_PLATFORM
        release_parked_session |= heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < minimum_free_psram_bytes;
#endif
        PP_HOST_WORK(release_parked_session |= host_work::memory_pressure;)
        if (release_parked_session) { release_chapter_session(); ++cache_evictions; }
        return;
    }
    if (view != View::Reading || display.busy() || content_loading ||
        (counting_job && (counting_job->request.kind == ContentJob::Kind::SleepCover || counting_job->request.kind == ContentJob::Kind::LockScreen))) return;
    auto page_bytes = page_index_bytes();
    const auto pressure = [&] {
        if (cache_usage(page_bytes).retained > cache_target) return true;
        PP_HOST_WORK(if (host_work::memory_pressure) return true;)
#ifdef ESP_PLATFORM
        return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < minimum_free_psram_bytes ||
               heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < 512U * 1024;
#else
        return false;
#endif
    };
    if (!pressure()) return;
    if (prepared_chapter && prepared_chapter->request.chapter_session != chapter_session) {
        prepared_chapter.reset(); ++cache_evictions;
        if (!pressure()) return;
    }
    if (counting_job && counting_job->request.chapter_prefetch &&
        counting_job->request.chapter_session != chapter_session) {
        chapter_prefetch_cancelled_for_pressure = true;
        counting_job->cancel();
        return;
    }
    if (chapter_session) {
        release_chapter_session(); ++cache_evictions;
        if (!pressure()) return;
    }
    if (prepared_chapter) {
        prepared_chapter.reset(); ++cache_evictions;
        if (!pressure()) return;
    }
    if (recent_chapter_cache) {
        recent_chapter_cache.reset(); recent_cache_write_needed = false; ++cache_evictions;
        if (!pressure()) return;
    }
    if (chapter_cache) {
        chapter_cache.reset(); chapter_cache_write_needed = false; ++cache_evictions;
        if (!pressure()) return;
    }
    for (auto& item : identities) {
        if (item.second.book_index) { item.second.book_index.reset(); ++cache_evictions; }
    }
    if (!pressure()) return;
    if (yield_counting_session()) { defer_counting(); return; }
    const StageTimer timer{"cache_reclaim"};
    if (!covers.empty()) { covers.clear(); ++cache_evictions; }
    bool dropped = false;
    constexpr std::size_t pressure_check_bytes = 16 * 1024;
    std::size_t reclaimed_since_check = pressure_check_bytes;
    for (std::size_t i = chapter_pages.size(); i-- > 0;) {
        PP_HOST_WORK(host_work::add(host_work::ReclaimVisits);)
        if (i == chapter_index || chapter_pages[i].empty()) continue;
        // ESP-IDF walks the heap to find the largest free block.
        if (reclaimed_since_check >= pressure_check_bytes) {
            if (!pressure()) break;
            reclaimed_since_check = 0;
        }
        const auto bytes = chapter_page_bytes(chapter_pages[i]);
        reclaimed_since_check += bytes;
        page_bytes -= bytes;
        decltype(chapter_pages)::value_type().swap(chapter_pages[i]);
        counted[i] = !document.spine()[i].linear; counted_live[i] = false;
        dropped = true; ++cache_evictions;
    }
    if (dropped) {
        invalidate_counting(); release_counting(); counting_index = not_counting;
        defer_counting(); pages_cache_pending = pages_dirty = false;
        pages_complete = std::find(counted.begin(), counted.end(), false) == counted.end();
    }
    if (pressure() && (next_page || next_bitmap)) {
        clear_prefetch(); prefetch_done = true; ++cache_evictions;
    }
    if (pressure()) {
        if (counting_job && counting_job->request.generation == counting_generation) {
            invalidate_counting(); release_counting(); counting_index = not_counting;
        }
        const auto before = ui.cached_glyph_bytes() + body.cached_glyph_bytes() + library_font.cached_glyph_bytes();
        library_font.trim_glyph_cache(0); ui.trim_glyph_cache(128U * 1024); body.trim_glyph_cache(256U * 1024);
        if (ui.cached_glyph_bytes() + body.cached_glyph_bytes() + library_font.cached_glyph_bytes() < before) ++cache_evictions;
        defer_counting();
    }
}

void ReaderApp::Impl::count_pages(const std::function<bool()>& stop) {
    const StageTimer timer{"count_slice"};
    if (stop && stop()) return;
    const auto &spine = document.spine();
    counting_blocked = not_counting;
    if (async_content && font_identity.empty() && !pages_cache_disabled && (font_scan_turn || pages_complete)) {
        if (!counting_job) {
            if (!font_scan) font_scan = std::make_shared<FileDigest>(body_font_path());
            ContentJob::Request request;
            request.font = body_font_path();
        request.fallback_fonts = settings.fallback_fonts; request.kind = ContentJob::Kind::FontIdentity;
            request.font_scan = font_scan;
            request.generation = counting_generation;
            counting_job = std::make_unique<ContentJob>(std::move(request));
            if (!counting_job->start()) { counting_job.reset(); defer_counting(); }
            else font_scan_turn = false;
        }
        return;
    }
    if (async_content && !font_identity.empty() && !pages_cache_disabled && (pages_cache_pending || pages_dirty)) {
        if (counting_job) return;
#ifdef ESP_PLATFORM
        if (!pages_cache_pending && !chapter_memory_available(2 * page_index_bytes() + 64U * 1024)) {
            if (yield_counting_session()) return;
            pages_cache_disabled = true; pages_cache_pending = pages_dirty = false;
            return;
        }
#endif
        ContentJob::Request request;
        request.kind = pages_cache_pending ? ContentJob::Kind::PageCacheRead : ContentJob::Kind::PageCacheWrite;
        request.root = root; request.cache_name = pages_name; request.cache_header = pages_header;
        request.generation = counting_generation;
        if (pages_cache_pending) request.page_linear = page_linearity(spine);
        else request.page_cache = PageCache{chapter_pages, counted};
        counting_job = std::make_unique<ContentJob>(std::move(request));
        if (!counting_job->start()) {
            counting_job.reset(); pages_cache_disabled = true; pages_cache_pending = pages_dirty = false;
        }
        return;
    }
    if (pages_complete) return;
    if (counting_index == not_counting) {
        auto next = static_cast<std::size_t>(std::find(counted.begin(), counted.end(), false) - counted.begin());
        if (chapter_index < spine.size() && !counted[chapter_index] && chapter.resource == spine[chapter_index].resource)
            next = chapter_index;
        counting_index = next;
        counting_part = 0;
        counting_offset = 0;
        chapter_pages[next].clear();
        if (!add_counting_part()) return;
    }
    if (async_content) {
        if (counting_job) return;
        font_scan_turn = true;
        const bool part_loaded = counting_session && counting_session->loaded &&
            counting_session->chapter_index == counting_index && counting_session->part == counting_part;
        if (!part_loaded) {
            release_counting();
            if (!counting_memory(spine[counting_index].bytes)) { counting_session.reset(); defer_counting(); return; }
        }
        ContentJob::Request request;
        request.root = root; request.path = root + "/" + book_path;
        request.font = body_font_path();
        request.fallback_fonts = settings.fallback_fonts;
        request.identity = document.metadata(); request.layout = reading_layout(settings);
        request.book_index = verified_reader_index();
        request.generation = counting_generation; request.chapter = counting_index;
        request.part = counting_part; request.offset = counting_offset;
        request.cache_counted_chapter = !recent_chapter_cache && request.layout.original_epub &&
            chapter.last_part && counting_part == 0 && counting_index == chapter_index + 1 &&
            spine[counting_index].linear && !prepared_chapter;
        if (!counting_session) counting_session = std::make_shared<PaginationSession>();
        request.session = counting_session;
        counting_job = std::make_unique<ContentJob>(std::move(request));
        if (!counting_job->start()) { counting_job.reset(); defer_counting(); }
        return;
    }
    const bool in_place = counting_index == chapter_index && counting_part == chapter.part &&
                          chapter.resource == spine[counting_index].resource;
    if (in_place) release_counting();
    else if (!counting_loaded || counting_chapter.part != counting_part ||
             counting_chapter.resource != spine[counting_index].resource) {
        release_counting();
        if (!counting_memory(spine[counting_index].bytes)) {
            defer_counting();
            return;
        }
        std::string detail;
        const StageTimer load_timer{"chapter_counting"};
        if (load_content(store, document, counting_index, counting_chapter, detail, reading_detail() == ChapterLoad::Original ? ChapterLoad::Original : ChapterLoad::Layout, counting_part, stop)) {
            bool stable;
            counting_fonts = prepare_embedded_fonts(store, document, counting_chapter, stable, stop);
            if (stop && stop()) return;
            if (!stable) { pages_failed = true; return; }
            counting_loaded = true;
        } else if (detail == kChapterCancelled)
            return;
        else if (memory_error(detail))
            defer_counting();
        else if (detail.find("limit") != std::string::npos) {
            chapter_pages[counting_index].assign(1, {});
            finish_counting();
        } else
            pages_failed = true;
        return;
    }
    const Chapter &source = in_place ? chapter : counting_chapter;
    const auto spec = reading_layout(settings);
    if (source.author_style_fallback) { pages_failed = true; return; }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(15);
    do {
        if (stop && stop()) return;
        const auto start = pico_page::readable_offset(source, counting_offset, spec.original_epub);
        if (start >= source.text.size()) {
            if (source.last_part) {
                finish_counting();
                return;
            }
            ++counting_part;
            counting_offset = 0;
            if (!add_counting_part()) return;
            release_counting();
            return;
        }
        const auto planned = plan_page(source, start, spec, false, stop);
        if (planned.error == "Layout cancelled") return;
        if (!planned.error.empty() || planned.end <= planned.start) {
            pages_failed = true;
            release_counting();
            return;
        }
        if (!reserve_page_starts(chapter_pages[counting_index][counting_part], 1)) return;
        chapter_pages[counting_index][counting_part].push_back(static_cast<std::uint32_t>(planned.start));
        counting_offset = planned.end;
    } while (std::chrono::steady_clock::now() < deadline);
}

void ReaderApp::Impl::draw_reading_lines(graphics::Canvas& target, const graphics::Page& planned,
                                         const graphics::LayoutSpec& spec) const {
    if (!spec.reading_line) return;
    const int dash = spec.reading_line == 1 ? 19 : 2;
    const int period = spec.reading_line == 1 ? 31 : 13;
    const int edge = spec.left;
    const int bound = spec.left + spec.width;
    const int max_guide_y = std::min(1214, spec.top + spec.height - 2);
    const int body_px = body.pixel_size();
    const int body_desc = body_px > 0 ? body.metrics().descender : 0;
    struct Exclusion { int x0, x1, y0, y1; };
    std::vector<Exclusion> dropcaps;
    const int drop_threshold = std::max(spec.font_px + 10, spec.font_px * 5 / 4);
    for (const auto& g : planned.glyphs) {
        if (g.font_px >= drop_threshold && g.advance > 0 &&
            g.scalar != U' ' && g.scalar != U'\t' && g.scalar != U'\u3000') {
            int dx0 = g.x - 4;
            if (dx0 < edge + spec.width / 3) dx0 = edge;
            dropcaps.push_back({dx0, g.x + g.advance + 8,
                                g.baseline - g.font_px, g.baseline + g.font_px / 3 + 4});
        }
    }
    for (const auto& line : planned.lines) {
        int drop_left_limit = edge;
        for (const auto& dc : dropcaps) {
            if (dc.x0 == edge && line.bottom > dc.y0 && line.top < dc.y1) {
                drop_left_limit = std::max(drop_left_limit, dc.x1);
            }
        }
        int ink_left = bound, ink_right = edge;
        int line_font_px = 0;
        for (const auto& g : planned.glyphs) {
            if (g.index < line.start || g.index >= line.end) continue;
            if (g.font_px >= drop_threshold) continue;
            if (g.scalar == U' ' || g.scalar == U'\t' || g.scalar == U'\u3000' || g.advance <= 0) continue;
            if (g.x < drop_left_limit) continue;
            ink_left = std::min(ink_left, g.x);
            ink_right = std::max(ink_right, g.x + g.advance);
            line_font_px = std::max(line_font_px, g.font_px);
        }
        if (ink_left >= ink_right) continue;
        const int x0 = spec.reading_line_full ? edge : std::max(edge, ink_left);
        const int x1 = spec.reading_line_full ? bound : std::min(bound, ink_right);
        if (x1 <= x0) continue;
        if (line_font_px <= 0) line_font_px = spec.font_px;
        const int desc = (body_px > 0 && body_desc > 0)
            ? (body_desc * line_font_px + body_px / 2) / body_px
            : std::max(4, (line_font_px + 2) / 4);
        const int raw_y = line.baseline + std::max(4, desc + 1);
        const int guide_y = std::min(raw_y, max_guide_y);
        if (guide_y <= line.baseline + 2) continue;
        for (int pos = edge; pos < x1; pos += period) {
            int a = std::max(pos, x0);
            int b = std::min(pos + dash, x1);
            if (b <= a) continue;
            for (const auto& dc : dropcaps) {
                if (guide_y + 2 <= dc.y0 || guide_y >= dc.y1) continue;
                if (b <= dc.x0 || a >= dc.x1) continue;
                if (a < dc.x0 && b > dc.x1) {
                    target.fill_rect(a, guide_y, dc.x0 - a, 2, 4);
                    a = dc.x1;
                } else if (a < dc.x0) {
                    b = dc.x0;
                } else if (b > dc.x1) {
                    a = dc.x1;
                } else {
                    a = b;
                }
                if (b <= a) break;
            }
            if (b > a) target.fill_rect(a, guide_y, b - a, 2, 4);
        }
    }
}

bool ReaderApp::Impl::draw_page_content(const graphics::Page& planned, const graphics::LayoutSpec& spec, bool progressive,
                                         const graphics::AuthorFonts* fonts) {
    const StageTimer timer{"page_draw", 0};
    const auto render_text_and_guides = [&]() {
        const bool ok = graphics::render_page(canvas, body, planned, 0, {}, fonts);
        if (ok) draw_reading_lines(canvas, planned, spec);
        return ok;
    };
    if (!planned.images.empty()) {
        if (image_prepared) {
            if (prepared_image && prepared_image_error.empty()) canvas = *prepared_image;
            for (const auto& box : planned.images)
                if (!prepared_image || !prepared_image_error.empty() ||
                    std::find(prepared_image_failures.begin(), prepared_image_failures.end(), box.begin) != prepared_image_failures.end())
                    draw_image_error(box);
            return render_text_and_guides();
        }
        if (async_content && progressive) {
            const auto& bid = document.metadata().book_id;
            bool any_missing = false;
            for (const auto& box : planned.images) {
                if (const auto* cached = find_inline_image_cache(bid, box.resource, box.width, box.height)) {
                    blit(cached->pixels, box.x, box.y, box.width, box.height);
                } else {
                    any_missing = true;
                    outline(box.x, box.y + 12, box.width, box.height - 24, 2);
                    center(tr("正在准备图片…"), box.x + 8, box.y + box.height / 2 - 14, box.width - 16, 24, 3);
                }
            }
            body_images_pending = any_missing;
            return render_text_and_guides();
        }
        const auto cache_name = spec.original_epub && view == View::Typography ? std::string{} :
            page_image_cache_key(document.metadata().book_id, planned, spec);
        const bool cacheable = !cache_name.empty();
        if (cacheable && body_cache_room()) {
            std::string cached;
            if (store.load_cache(cache_name, canvas.pixels().size() + 32, cached) == StoreStatus::Ok &&
                cached.size() == canvas.pixels().size() + 32) {
                const auto digest = cached.substr(cached.size() - 32);
                cached.resize(cached.size() - 32);
                if (md5_hex(cached) == digest) {
                    std::memcpy(canvas.data(), cached.data(), cached.size());
                    return render_text_and_guides();
                }
            }
        }
        bool all_drawn = true;
        for (const auto& box : planned.images) {
            if (async_content) { draw_image_error(box); all_drawn = false; continue; }
            std::vector<std::uint8_t> encoded;
            std::string detail;
            if (box.resource.empty() || !document.read_image(box.resource, encoded, detail) ||
                !graphics::render_image(canvas, encoded, box.x, box.y, box.width, box.height, detail)) {
                draw_image_error(box);
                all_drawn = false;
            }
        }
        if (cacheable && all_drawn && body_cache_room()) {
                std::string pixels(reinterpret_cast<const char*>(canvas.data()), canvas.pixels().size());
                pixels += md5_hex(pixels);
                store.save_cache(cache_name, pixels);
        }
    }
    return render_text_and_guides();
}

bool ReaderApp::Impl::render_body(std::size_t start) {
    const StageTimer timer{"body_draw"};
    const auto spec = reading_layout(settings, link_return.has_value());
    const bool cached_page_marked = bookmarked(page.start, page.end);
    if (body_reusable(start, spec) && (!settings.fullscreen_reading || body_bookmarked == cached_page_marked)) {
        canvas = *body_canvas;
        if (body_bookmarked != cached_page_marked) {
            canvas.fill_rect(bookmark_cell_left + 38, 0, 24, 44, 15);
            if (cached_page_marked) bookmark_ribbon(bookmark_cell_left + 50, 0, 44, true);
            *body_canvas = canvas;
            body_bookmarked = cached_page_marked;
        }
        links = body_links;
        offset = page.start;
        footer();
        return true;
    }
    const bool same_spec = same_layout(next_spec, spec);
    const bool prefetched = next_page && same_spec && next_page->start == readable_offset(start);
    auto candidate = prefetched ? std::move(*next_page) : plan_page(start, spec);
    auto bitmap = prefetched ? std::move(next_bitmap) : nullptr;
    clear_prefetch();
    if (!candidate.error.empty() || candidate.end <= candidate.start) {
        error(trf("本页无法排版。{reason}。", {{"reason", reason(candidate.error)}}));
        return false;
    }
    const bool missing = std::any_of(candidate.glyphs.begin(), candidate.glyphs.end(),
        [this](const auto &glyph) { return !glyph.font_slot && body.missing(glyph.scalar); });
    if (missing) message = tr(kMissingNotice);
    else if (message == tr(kMissingNotice)) message.clear();
    body_images_pending = false;
    if (bitmap) {
        canvas = std::move(*bitmap);
        ++bitmap_hits;
    } else {
        canvas.clear();
        if (!draw_page_content(candidate, spec, true, spec.embedded_fonts ? &author_fonts : nullptr)) {
#ifdef ESP_PLATFORM
            ESP_LOGW("reader_app", "Body rendering failed: font=%s size_px=%d weight=%s chapter=%u part=%u start=%u; %s",
                     effective_font.c_str(), body.pixel_size(), settings.font_weight.c_str(),
                     static_cast<unsigned>(chapter_index), static_cast<unsigned>(chapter.part),
                     static_cast<unsigned>(candidate.start), body.error().c_str());
#endif
            error(trf("正文绘制失败。{reason}。", {{"reason", reason(body.error(), tr("绘制失败原因未记录（F00）"))}}));
            return false;
        }
    }
    page = std::move(candidate);
#if defined(ESP_PLATFORM) && defined(CONFIG_PICO_PAGE_DIAGNOSTIC_CONSOLE)
    if (spec.original_epub) {
        const auto embedded = std::count_if(page.glyphs.begin(), page.glyphs.end(),
            [](const auto& glyph) { return glyph.font_slot != 0; });
        ESP_LOGI("epub_font", "page_glyphs=%u embedded_glyphs=%u stable=%d",
            static_cast<unsigned>(page.glyphs.size()), static_cast<unsigned>(embedded), author_fonts_stable);
    }
#endif
    offset = page.start;
    draw_reading_header_bar();
    footer();
    links.clear();
    for (std::size_t i = 0; i < chapter.links.size(); ++i) {
        const auto &link = chapter.links[i];
        if (link.end <= page.start || link.begin >= page.end)
            continue;
        for (const auto &line : page.lines) {
            int left = 684, right = 0;
            for (const auto &glyph : page.glyphs)
                if (glyph.index >= line.start && glyph.index < line.end &&
                    glyph.index >= link.begin && glyph.index < link.end) {
                    left = std::min(left, glyph.x);
                    right = std::max(right, glyph.x + glyph.advance);
                }
            if (right > left) {
                canvas.line(left, line.bottom, right, line.bottom, 3);
                links.push_back({left, line.top, right - left, line.bottom - line.top + 2,
                                 LinkBase + static_cast<int>(i)});
            }
        }
    }
    if (link_return) {
        canvas.fill_rect(0, 0, 684, 104, 15);
        text(tr("‹ 返回原位置"), 28, 30, 28, 612);
        canvas.line(0, 102, 683, 102, 1, 3);
        links.push_back({0, 0, 684, 104, LinkReturn});
    }
    const bool marked = bookmarked(page.start, page.end);
    if (marked) bookmark_ribbon(bookmark_cell_left + 50, 0, page_bookmark_height(), true);
    if (body_cache_room()) {
        body_canvas = canvas; body_spec = spec; body_links = links;
        body_bookmarked = marked;
    }
    else clear_body_cache();
    return true;
}

bool ReaderApp::Impl::show_page(std::size_t start, bool reverse_page_effect, PageTurnOrigin origin) {
    footnote_popup_open = false;
    const auto spec = reading_layout(settings, link_return.has_value());
    const bool reused = body_reusable(start, spec);
    const bool hit = next_page && next_bitmap && next_page->start == readable_offset(start) && same_layout(next_spec, spec);
    const StageTimer timer{hit ? "body_prepare_hit" : reused ? "body_prepare_reuse" : "body_prepare_miss", 0};
    if (display.busy())
        return false;
    pause_statistics();
    load_fonts();
    if (inline_image_pending) {
        const auto& request = pending_content ? *pending_content : foreground_job->request;
        if (request.offset != readable_offset(start) || request.chapter != chapter_index ||
            request.part != chapter.part || !same_layout(request.layout, spec)) abandon_content();
    }
    if (settings.original_epub) {
        if (!author_fonts_stable && !pages_failed) {
            reset_pages();
            pages_failed = true;
            clear_page_history();
        }
        if (chapter.author_style_fallback) {
            if (!pages_failed) { reset_pages(); pages_failed = true; }
            message = tr("原书样式不可用，本段使用基本排版");
        }
        start = restore_readable_offset(chapter, start);
    }
    if (!render_body(start))
        return false;
    Anchor anchor;
    std::size_t p = page.start;
    while (p < page.end && !chapter.anchor_at(static_cast<std::uint32_t>(p), anchor))
        ++p;
    if (p == page.end) {
        error(tr("本页没有可保存的来源位置"));
        return false;
    }
    view = View::Reading;
    hits.clear();
    const auto token = session.request_page(
        anchor, (settings.refresh_preset == "clear" ||
                 (refresh_interval(settings) > 0 &&
                  body_updates >= static_cast<unsigned>(refresh_interval(settings))))
                    ? RefreshIntent::FullClean
                    : RefreshIntent::Content, reverse_page_effect, origin);
    inline_image_after = std::chrono::steady_clock::time_point::max();
    if (!session.layout_ready(token))
        return false;
    return true;
}

void ReaderApp::Impl::open_book_finished() {
    finished_next_book.clear();
    finished_next_title.clear();
    finished_reading_ms.reset();
    if (card_available && !book_path.empty()) {
        // Find the next supported book alphabetically in the same folder
        const auto slash = book_path.find_last_of('/');
        const std::string dir = slash == std::string::npos ? std::string{} : book_path.substr(0, slash);
        const std::string current_name = basename(book_path);
        const std::string full_dir = dir.empty() ? root : (root + "/" + dir);
        if (DIR* d = opendir(full_dir.c_str())) {
            std::vector<std::string> siblings;
            while (const auto* ent = readdir(d)) {
                const std::string name = ent->d_name;
                if (name.empty() || name[0] == '.') continue;
                std::string lower = name;
                for (char& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
                const bool is_book =
                    (lower.size() > 5 && lower.substr(lower.size() - 5) == ".epub") ||
                    (lower.size() > 4 && lower.substr(lower.size() - 4) == ".txt");
                if (!is_book) continue;
                struct stat st{};
                if (stat((full_dir + "/" + name).c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
                    siblings.push_back(name);
                }
            }
            closedir(d);
            std::sort(siblings.begin(), siblings.end(), [](const std::string& a, const std::string& b) {
                const std::size_t n = std::min(a.size(), b.size());
                for (std::size_t i = 0; i < n; ++i) {
                    const unsigned char ca = static_cast<unsigned char>(a[i]);
                    const unsigned char cb = static_cast<unsigned char>(b[i]);
                    const unsigned char la = (ca >= 'A' && ca <= 'Z') ? static_cast<unsigned char>(ca + 32) : ca;
                    const unsigned char lb = (cb >= 'A' && cb <= 'Z') ? static_cast<unsigned char>(cb + 32) : cb;
                    if (la != lb) return la < lb;
                }
                return a.size() < b.size();
            });
            for (std::size_t i = 0; i + 1 < siblings.size(); ++i) {
                if (siblings[i] == current_name) {
                    finished_next_book = dir.empty() ? siblings[i + 1] : (dir + "/" + siblings[i + 1]);
                    break;
                }
            }
        }
        // Resolve metadata title ("Title - Author") for the next book (fallback to filename without extension)
        if (!finished_next_book.empty()) {
            if (!txt_name(finished_next_book)) {
                EpubDocument next_doc;
                std::string next_err;
                if (next_doc.open(root + "/" + finished_next_book, next_err) && !next_doc.metadata().title.empty()) {
                    finished_next_title = next_doc.metadata().title;
                    if (!next_doc.metadata().author.empty()) {
                        finished_next_title += " - " + next_doc.metadata().author;
                    }
                }
            }
            if (finished_next_title.empty()) {
                finished_next_title = basename(finished_next_book);
                const auto dot = finished_next_title.find_last_of('.');
                if (dot != std::string::npos && dot > 0) finished_next_title.resize(dot);
            }
        }
        // Query total reading time for this book
        std::uint64_t total_ms = 0;
        const StatisticsBookSource src{book_path, document.metadata().book_id, {}, -1,
                                       revision_for(book_path, document.metadata())};
        if (store.statistics_total_ms(src, total_ms) == StoreStatus::Ok && total_ms > 0) {
            finished_reading_ms = total_ms;
        }
    }
    draw_book_finished();
    overlay();
}

void ReaderApp::Impl::draw_book_finished() {
    view = View::BookFinished;
    hits.clear();
    canvas.clear();
    const bool en = settings.language == i18n::Language::English;
    header(en ? "Finished · 100%" : "阅读完成 · 100%", Back, en ? "Last Page" : "返回末页");

    const std::string title = document.metadata().title.empty()
        ? basename(book_path) : document.metadata().title;
    const std::string author = document.metadata().author.empty()
        ? std::string(en ? "Unknown author" : tr("作者未知")) : document.metadata().author;

    // Large Centered Book Cover [177, 108, 330, 440] (native high-res decode + crop fill)
    constexpr int cw = 330, ch = 440, cx = (684 - cw) / 2, cy = 108;
    struct stat info{};
    std::vector<std::uint8_t> cover;
    if (card_available && !book_path.empty() && stat((root + "/" + book_path).c_str(), &info) == 0) {
        cover = cover_pixels(book_path, info, cw, ch, true);
    }
    if (!cover.empty()) {
        blit_reduced(cover, cw, ch, cx, cy, cw, ch);
    } else {
        canvas.fill_rect(cx, cy, cw, ch, 3);
        const int th = title_lines(ui_bold, title, cx + 20, cy, cw - 40, 26, false, 5, 15, false, true, 36);
        title_lines(ui_bold, title, cx + 20, cy + std::max(20, (ch - th) / 2), cw - 40, 26, false, 5, 15, true, true, 36);
    }
    outline(cx, cy, cw, ch, 2, 1);

    // Title & Author
    constexpr int tx = 36, tw = 612, title_y = cy + ch + 26;
    int tsize = 32;
    while (tsize > 24 && title_lines(ui_bold, title, 0, 0, tw, tsize, false, 2, 1, false, true, tsize + 8) > 84) {
        tsize -= 2;
    }
    const int title_h = title_lines(ui_bold, title, tx, title_y, tw, tsize, false, 2, 1, true, true, tsize + 8);
    const int author_y = title_y + title_h + 8;
    center_font(ui, author, tx, author_y, tw, 22, 3, false);

    // Decorative short rule
    const int rule_y = author_y + 38;
    canvas.fill_rect(292, rule_y, 100, 2, 5);

    // 3-Column Stats Box (snug above buttons)
    const int sy = std::min(770, rule_y + 22);
    constexpr int sx = 24, sw = 636, sh = 108, col_w = sw / 3;
    outline(sx, sy, sw, sh, 2, 1);
    canvas.fill_rect(sx + col_w, sy + 18, 2, sh - 36, 8);
    canvas.fill_rect(sx + 2 * col_w, sy + 18, 2, sh - 36, 8);

    const std::string time_val = finished_reading_ms ? statistics_duration(*finished_reading_ms) : std::string("--");
    std::string pages_val = "--";
    if (const auto total = total_pages(); total > 0) {
        pages_val = std::to_string(total);
    }
    auto draw_stat_col = [&](int col, const std::string& val, const char* lbl) {
        const int col_x = sx + col * col_w;
        center_font(ui_bold, val, col_x + 8, top_for_middle(ui_bold, 28, sy + 38), col_w - 16, 28, 1, false);
        center_font(ui, lbl, col_x + 8, top_for_middle(ui, 19, sy + 78), col_w - 16, 19, 3, false);
    };
    draw_stat_col(0, time_val, en ? "Time read" : "阅读时长");
    draw_stat_col(1, pages_val, en ? "Pages" : "总页数");
    draw_stat_col(2, "100%", en ? "Completed" : "已完成");

    // Action Buttons
    if (!finished_next_book.empty()) {
        const std::string& next_title = finished_next_title;
        constexpr int ny = 906, nh = 82;
        outline(24, ny, 636, nh, 2, 1);
        text(ui, en ? "NEXT BOOK" : "下一本", 44, ny + 14, 16, 200, 3, false);
        text(ui_bold, next_title, 44, ny + 40, 23, 560, 1, false);
        text(ui_bold, "›", 628, top_for_middle(ui_bold, 28, ny + nh / 2), 28, 24, 1, false);
        hits.push_back({24, ny, 636, nh, FinishedNextBook});
    }
    button(Library, en ? "Back to Library" : tr("返回书库"), 24, 1004, 636, 84, true, 25, true);
    footer_bar(en ? "Tap Last Page or press Prev to return" : "点按返回末页或上一页键可回到最后一页");
}

void ReaderApp::Impl::turn(bool forward, PageTurnOrigin origin) {
    if (!has_book())
        return;
    turned = true;
    if (message == tr(kBuiltinFontNotice) || message == tr(kFallbackFontNotice) || message == tr(kWeightUnavailableNotice)) message.clear();
    if (forward) {
        const auto next_offset = readable_offset(page.end);
        if (next_offset < chapter.text.size()) {
            expire_sync_return();
            show_page(next_offset, false, origin);
        } else if (!chapter.last_part) {
            expire_sync_return();
            const auto next = chapter.part + 1;
            if (async_content) { begin_chapter(chapter_index, next, ContentJob::Target::Start, 0, origin); return; }
            change_part(chapter_index, [this, next, origin] {
                if (load_chapter(chapter_index, next)) show_page(0, false, origin);
            });
        } else {
            auto next = chapter_index + 1;
            while (next < document.spine().size() && !document.spine()[next].linear)
                ++next;
            if (next < document.spine().size()) {
                expire_sync_return();
                if (async_content) { begin_chapter(next, 0, ContentJob::Target::Start, 0, origin); return; }
                if (load_chapter(next)) show_page(0, false, origin);
            } else {
                open_book_finished();
            }
        }
    } else {
        if (offset == readable_offset(0)) {
            if (chapter.part > 0) {
                expire_sync_return();
                const auto previous = chapter.part - 1;
                if (async_content) { begin_chapter(chapter_index, previous, ContentJob::Target::End, 0, origin); return; }
                change_part(chapter_index, [this, previous, origin] {
                    if (load_chapter(chapter_index, previous)) show_page_before(chapter.text.size(), origin);
                });
                return;
            }
            if (chapter_index == 0)
                return;
            auto previous_chapter = chapter_index - 1;
            while (previous_chapter > 0 && !document.spine()[previous_chapter].linear)
                --previous_chapter;
            if (!document.spine()[previous_chapter].linear)
                return;
            expire_sync_return();
            if (async_content) { begin_chapter(previous_chapter, kLastChapterPart, ContentJob::Target::End, 0, origin); return; }
            if (document.spine()[previous_chapter].bytes > announced_bytes) {
                defer(tr("正在排版…"), [this, previous_chapter, origin] {
                    if (load_chapter(previous_chapter, kLastChapterPart)) show_page_before(chapter.text.size(), origin);
                });
                return;
            }
            if (!load_chapter(previous_chapter, kLastChapterPart))
                return;
            turn_back_to(chapter.text.size(), origin);
        } else {
            expire_sync_return();
            turn_back_to(offset, origin);
        }
    }
}

namespace {

void append_utf8_scalar(std::string& out, char32_t c) {
    if (c < 0x80) {
        out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (c >> 6)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (c >> 12)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else if (c <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (c >> 18)));
        out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    }
}

std::string extract_footnote_paragraph(const Chapter& source, std::uint32_t pos) {
    if (pos >= source.text.size()) return {};
    std::size_t i = pos;
    while (i < source.text.size() &&
           (source.text[i] == U' ' || source.text[i] == U'\t' || source.text[i] == U'\r' ||
            source.text[i] == U'\n' || source.text[i] == 0x00A0 || source.text[i] == 0x3000)) {
        ++i;
    }
    auto collect_line = [&](std::size_t& cursor) {
        std::u32string line;
        bool last_space = false;
        while (cursor < source.text.size()) {
            const char32_t c = source.text[cursor++];
            if (c == U'\n') break;
            if (c == U'\r' || c == 0xFFFC) continue;
            if (c == U' ' || c == U'\t' || c == 0x00A0) {
                if (!line.empty() && !last_space) { line.push_back(U' '); last_space = true; }
                continue;
            }
            line.push_back(c);
            last_space = false;
        }
        while (!line.empty() && line.back() == U' ') line.pop_back();
        return line;
    };
    std::u32string result = collect_line(i);
    if (result.size() <= 12 && i < source.text.size()) {
        while (i < source.text.size() && (source.text[i] == U'\n' || source.text[i] == U'\r' || source.text[i] == U' '))
            ++i;
        auto second = collect_line(i);
        if (!second.empty()) {
            if (!result.empty()) result.push_back(U' ');
            result += second;
        }
    }
    std::string utf8;
    utf8.reserve(result.size() * 2);
    for (char32_t c : result) append_utf8_scalar(utf8, c);
    return utf8;
}

std::vector<std::u32string> wrap_footnote_lines(graphics::Font& font, const std::u32string& scalars,
                                                int max_width, std::size_t max_lines) {
    std::vector<std::u32string> lines;
    std::u32string current;
    int used = 0;
    auto is_latin_word = [](char32_t c) {
        return c > U' ' && c < 0x2E80 && c != U'—' && c != U'–';
    };
    std::size_t i = 0;
    while (i < scalars.size()) {
        if (scalars[i] == U' ') {
            if (!current.empty()) {
                const int adv = font.advance(U' ');
                if (used + adv <= max_width) {
                    current.push_back(U' ');
                    used += adv;
                }
            }
            ++i;
            continue;
        }
        std::size_t end = i + 1;
        if (is_latin_word(scalars[i])) {
            while (end < scalars.size() && is_latin_word(scalars[end])) ++end;
        }
        int token_w = 0;
        for (std::size_t k = i; k < end; ++k) token_w += font.advance(scalars[k]);
        if (!current.empty() && used + token_w > max_width) {
            while (!current.empty() && current.back() == U' ') current.pop_back();
            lines.push_back(std::move(current));
            current.clear();
            used = 0;
            if (lines.size() >= max_lines) break;
        }
        if (token_w > max_width) {
            for (std::size_t k = i; k < end; ++k) {
                const int adv = font.advance(scalars[k]);
                if (!current.empty() && used + adv > max_width) {
                    lines.push_back(std::move(current));
                    current.clear();
                    used = 0;
                    if (lines.size() >= max_lines) break;
                }
                current.push_back(scalars[k]);
                used += adv;
            }
            if (lines.size() >= max_lines) break;
        } else {
            for (std::size_t k = i; k < end; ++k) current.push_back(scalars[k]);
            used += token_w;
        }
        i = end;
    }
    if (!current.empty() && lines.size() < max_lines) {
        while (!current.empty() && current.back() == U' ') current.pop_back();
        if (!current.empty()) lines.push_back(std::move(current));
    }
    if (i < scalars.size() && !lines.empty()) {
        auto& last = lines.back();
        while (last.size() > 2 && last.back() == U' ') last.pop_back();
        if (last.size() > 3) last.resize(last.size() - 2);
        last.push_back(0x2026);
    }
    return lines;
}

} // namespace

bool ReaderApp::Impl::try_open_footnote_popup(std::size_t target_chapter, const std::string& fragment,
                                              const Hit& anchor) {
    if (fragment.empty() && target_chapter == chapter_index) return false;
    Chapter loaded;
    const Chapter* source = nullptr;
    std::uint32_t pos = 0;
    if (!fragment.empty() && target_chapter == chapter_index && chapter.fragment_offset(fragment, pos)) {
        source = &chapter;
    } else {
        std::string detail;
        const auto holds = [&](const Chapter& part) {
            if (fragment.empty()) return part.part == 0;
            std::uint32_t ignored = 0;
            return part.fragment_offset(fragment, ignored);
        };
        const std::string full_path = book_path.empty() ? std::string() : (root + "/" + book_path);
        EpubDocument local_doc;
        bool loaded_ok = false;
        if (async_content) {
            if (chapter_session && chapter_session->path == full_path && chapter_session.use_count() == 1) {
                loaded_ok = find_content(store, chapter_session->document, target_chapter, loaded, detail,
                                         reading_detail(), holds);
            }
            if (!loaded_ok && !full_path.empty() &&
                (local_doc.open_verified(full_path, document.metadata(), detail, {}, verified_reader_index()) ||
                 local_doc.open(full_path, detail))) {
                loaded_ok = find_content(store, local_doc, target_chapter, loaded, detail, reading_detail(), holds);
            }
        } else {
            loaded_ok = find_content(store, document, target_chapter, loaded, detail, reading_detail(), holds);
        }
        if (loaded_ok) {
            if (fragment.empty()) {
                if (loaded.last_part && !loaded.text.empty() && loaded.text.size() <= 1200) {
                    pos = 0;
                    source = &loaded;
                }
            } else if (loaded.fragment_offset(fragment, pos)) {
                source = &loaded;
            }
        }
    }
    if (!source) return false;
    std::string note_text = extract_footnote_paragraph(*source, pos);
    if (note_text.empty()) return false;
    footnote_popup_open = true;
    footnote_text = std::move(note_text);
    footnote_chapter = target_chapter;
    footnote_fragment = fragment;
    last_link_hit = anchor;
    draw_footnote_popup();
    overlay();
    return true;
}

void ReaderApp::Impl::draw_footnote_popup() {
    if (!footnote_popup_open) return;
    if (!render_body(offset)) return;
    constexpr int card_x = 28;
    constexpr int card_w = 628;
    constexpr int pad_x = 28;
    constexpr int pad_top = 24;
    constexpr int pad_bottom = 24;
    constexpr int text_w = card_w - 2 * pad_x;
    constexpr int pointer_h = 14;
    constexpr int pointer_half = 12;
    constexpr int gap = 6;
    const int font_px = std::clamp(settings.font_size_px - 4, 24, 30);

    const FontSizeRestore restore(body, true);
    if (!body.set_pixel_size(font_px)) return;
    const auto metrics = body.metrics();
    const int line_h = std::max(metrics.ascender + metrics.descender + 6, static_cast<int>(std::lround(font_px * 1.38)));

    const auto scalars = decode_utf8(footnote_text);
    const int anchor_top = last_link_hit.y;
    const int anchor_bottom = last_link_hit.y + last_link_hit.h;
    const int anchor_cx = last_link_hit.x + last_link_hit.w / 2;
    const int space_above = std::max(0, anchor_top - pointer_h - gap - 48);
    const int space_below = std::max(0, 1168 - (anchor_bottom + pointer_h + gap));
    const int max_card_h = std::clamp(std::max(space_above, space_below), 160, 660);
    const std::size_t max_lines = static_cast<std::size_t>(std::max(2, (max_card_h - pad_top - pad_bottom - 44) / line_h));
    const auto lines = wrap_footnote_lines(body, scalars, text_w, max_lines);
    if (lines.empty()) return;

    int last_line_w = 0;
    for (char32_t c : lines.back()) last_line_w += body.advance(c);
    const bool extra_btn_row = last_line_w > text_w - 76;
    const int text_block_h = static_cast<int>(lines.size()) * line_h;
    const int card_h = std::max(112, pad_top + text_block_h + (extra_btn_row ? 44 : 0) + pad_bottom);

    bool place_above = anchor_top - pointer_h - gap - card_h >= 48;
    if (!place_above && anchor_bottom + pointer_h + gap + card_h > 1168) {
        place_above = space_above >= space_below;
    }
    int card_y = place_above ? (anchor_top - pointer_h - gap - card_h) : (anchor_bottom + pointer_h + gap);
    card_y = std::clamp(card_y, 48, 1168 - card_h);

    // Subtle drop shadow + white card + crisp 2px border
    canvas.fill_rect(card_x + 5, card_y + 5, card_w, card_h, 11);
    canvas.fill_rect(card_x, card_y, card_w, card_h, 15);
    outline(card_x, card_y, card_w, card_h, 2, 2);

    // Triangular pointer toward the tapped footnote link
    const int px = std::clamp(anchor_cx, card_x + 36, card_x + card_w - 36);
    if (place_above && card_y + card_h + pointer_h <= 1200) {
        const int base_y = card_y + card_h - 2;
        for (int dy = 0; dy <= pointer_h; ++dy) {
            const int half = pointer_half * (pointer_h - dy) / pointer_h;
            if (half > 0) canvas.fill_rect(px - half, base_y + dy, 2 * half + 1, 1, 15);
        }
        canvas.line(px - pointer_half, base_y + 1, px, base_y + pointer_h, 2, 2);
        canvas.line(px + pointer_half, base_y + 1, px, base_y + pointer_h, 2, 2);
    } else if (!place_above && card_y - pointer_h >= 16) {
        const int base_y = card_y + 1;
        for (int dy = 0; dy <= pointer_h; ++dy) {
            const int half = pointer_half * (pointer_h - dy) / pointer_h;
            if (half > 0) canvas.fill_rect(px - half, base_y - dy, 2 * half + 1, 1, 15);
        }
        canvas.line(px - pointer_half, base_y - 1, px, base_y - pointer_h, 2, 2);
        canvas.line(px + pointer_half, base_y - 1, px, base_y - pointer_h, 2, 2);
    }

    // Draw wrapped footnote text in pure black, justified on all lines except the last
    for (std::size_t row = 0; row < lines.size(); ++row) {
        const auto& ln = lines[row];
        int line_w = 0;
        int space_gaps = 0;
        for (char32_t c : ln) {
            line_w += body.advance(c);
            if (c == U' ') ++space_gaps;
        }
        const bool justify_row = (row + 1 < lines.size()) && space_gaps > 0;
        const int extra = justify_row ? std::max(0, text_w - line_w) : 0;
        const bool apply_justify = justify_row && extra > 0 && extra <= text_w / 3;
        int x = card_x + pad_x;
        int gap_idx = 0;
        const int baseline = card_y + pad_top + static_cast<int>(row) * line_h + metrics.ascender;
        for (char32_t c : ln) {
            body.draw(canvas, c, x, baseline, 0);
            x += body.advance(c);
            if (apply_justify && c == U' ') {
                x += extra * (gap_idx + 1) / space_gaps - extra * gap_idx / space_gaps;
                ++gap_idx;
            }
        }
    }

    // Bottom-right circular jump-to-footnote button with diagonal arrow
    constexpr int btn_r = 24;
    const int btn_cx = card_x + card_w - 20 - btn_r;
    const int btn_cy = card_y + card_h - 18 - btn_r;
    for (int dy = -btn_r; dy <= btn_r; ++dy) {
        for (int dx = -btn_r; dx <= btn_r; ++dx) {
            const int r2 = dx * dx + dy * dy;
            if (r2 <= btn_r * btn_r && r2 >= (btn_r - 2) * (btn_r - 2)) {
                canvas.pixel(btn_cx + dx, btn_cy + dy, 2);
            }
        }
    }
    canvas.line(btn_cx - 8, btn_cy + 8, btn_cx + 8, btn_cy - 8, 1, 2);
    canvas.line(btn_cx - 1, btn_cy - 8, btn_cx + 8, btn_cy - 8, 1, 2);
    canvas.line(btn_cx + 8, btn_cy - 8, btn_cx + 8, btn_cy + 1, 1, 2);

    footnote_box = {card_x, card_y, card_w, card_h, 0};
    footnote_jump_hit = {btn_cx - 38, btn_cy - 38, 76, 76, 0};
}

void ReaderApp::Impl::close_footnote_popup(bool redraw) {
    if (!footnote_popup_open) return;
    footnote_popup_open = false;
    footnote_text.clear();
    footnote_fragment.clear();
    if (redraw && view == View::Reading && has_book()) {
        render_body(offset);
        overlay();
    }
}

}
