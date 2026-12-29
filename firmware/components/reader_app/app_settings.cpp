#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::load_library_font(const std::string& path) {
    if (controlled_storage && body.valid() && !font_fallback && effective_font == path && effective_weight == "regular") {
        library_font.close();
        library_font_path = path; library_uses_body = true; library_font_reload = false;
        return;
    }
    if (library_font_path == path && controlled_storage && !library_font_reload && !library_uses_body &&
        !library_font.has_io_error()) return;
    library_uses_body = false; library_font_reload = false;
    library_font_path = path;
    if (!library_font.open(root + "/" + path)) {
        library_font.close();
    } else if (card_available) {
        library_font.open_cjk_fallbacks(graphics::Font::resolve_cjk_fallback_paths(root, settings.fallback_fonts));
    }
}

void ReaderApp::Impl::load_fonts(const ReaderSettings *preview) {
    const auto &selected = preview ? *preview : settings;
    const auto cjk_fallbacks = card_available
        ? graphics::Font::resolve_cjk_fallback_paths(root, selected.fallback_fonts)
        : std::vector<std::string>{};
    ui.open_cjk_fallbacks(cjk_fallbacks);
    ui_bold.open_cjk_fallbacks(cjk_fallbacks);
    const bool author_weight = selected.original_epub && !txt_name(book_path);
    const std::string weight = author_weight ? "regular" : selected.font_weight;
    const auto resolved = author_weight ? selected.font : weight_font(selected);
    weight_unavailable = weight == "light" && !light_available(selected);
    const auto tag = weight == "bold" ? "-Bold." : weight == "medium" ? "-Medium." : weight == "light" ? "-Light." : "-Regular.";
    const bool native_weight = resolved.find(tag) != std::string::npos;
    const bool weighted_base = resolved.find("-Bold.") != std::string::npos || resolved.find("-Medium.") != std::string::npos || resolved.find("-Light.") != std::string::npos;
    weight_unavailable = weight_unavailable || (weight != "regular" && !native_weight && weighted_base);
    body.set_synthetic_weight(native_weight || weight_unavailable ? 0 : weight == "bold" ? 2 : weight == "medium" ? 1 : 0);
    if (effective_font == resolved && body.valid() && controlled_storage) {
        body.open_cjk_fallbacks(cjk_fallbacks);
        if (effective_weight != weight) { clear_body_cache(); clear_prefetch(); }
        effective_weight = weight;
        if (!library_font_path.empty()) load_library_font(library_font_path);
        return;
    }
    const bool replacing_failed_font = !preview && has_book() && !effective_font.empty() && !body.valid();
    clear_body_cache();
    clear_prefetch();
    font_identity.clear();
    font_scan.reset();
    font_fallback = false;
    builtin_body = false;
    const std::string path = root + "/" + resolved;
    if (!body.open(path)) {
        body.open_fallback();
        builtin_body = true;
        font_fallback = resolved != "Fonts/Literata.ttf";
    }
    body.open_cjk_fallbacks(cjk_fallbacks);
    if (!builtin_body) {
        body.cache_reading_tables([](std::size_t bytes) {
#ifdef ESP_PLATFORM
            return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= bytes + 1536U * 1024 &&
                   heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >= bytes;
#else
            static_cast<void>(bytes);
            return true;
#endif
        });
    }
    effective_font = resolved;
    effective_weight = weight;
    if (replacing_failed_font) {
        clear_page_history();
        reset_pages();
    }
    if (!library_font_path.empty()) load_library_font(library_font_path);
}

void ReaderApp::Impl::draw_font_picker() {
    const bool unavailable = font_fallback || weight_unavailable;
    canvas.fill_rect(0, 278, 684, 938, 15);
    const auto count = trf("共 {count} 款", {{"count", std::to_string(fonts.size())}});
    text(ui_bold, tr("选择字体"), 24, 294, 28, 420, 1, false);
    const int cw = text_width(ui, count, 21);
    text(ui, count, 660 - cw, 300, 21, cw + 2, 3, false);

    constexpr std::size_t picker_per_screen = 7;
    const auto pages = std::max<std::size_t>(1, (fonts.size() + picker_per_screen - 1) / picker_per_screen);
    font_picker_page = std::min(font_picker_page, pages - 1);
    const int list_y = 342;
    constexpr int row_h = 88;
    for (std::size_t row = 0; row < picker_per_screen; ++row) {
        const auto index = font_picker_page * picker_per_screen + row;
        if (index >= fonts.size()) break;
        const int y = list_y + static_cast<int>(row) * row_h;
        const auto& path = fonts[index];
        const bool current = path == edit_snapshot.config.settings.font;
        const bool selected = path == draft.font;
        auto name = font_name(path);
        if (name != basename(path)) {
            if (path.find("-Light.") != std::string::npos) name += tr(" · 细");
            else if (path.find("-Medium.") != std::string::npos) name += tr(" · 中粗");
            else if (path.find("-Bold.") != std::string::npos) name += tr(" · 粗");
        }
        if (selected) canvas.fill_rect(24, y, 636, row_h - 2, 1);
        const std::uint8_t ink = selected ? 15 : 1;
        text(selected ? ui_bold : ui, name, 42, top_for_middle(selected ? ui_bold : ui, 24, y + row_h / 2), 24, 460, ink, false);
        if (current) {
            const std::string cur = tr("当前使用");
            const int curw = text_width(ui, cur, 19);
            text(ui, cur, 642 - curw, top_for_middle(ui, 19, y + row_h / 2), 19, curw + 2, selected ? 15 : 3, false);
        }
        if (!selected) canvas.fill_rect(24, y + row_h - 2, 636, 1, 9);
        hits.push_back({24, y, 636, row_h, FontEntryBase + static_cast<int>(index)});
    }
    if (pages > 1) {
        constexpr int py = 1004, ph = 72;
        button(Prev, "‹ " + std::string(tr("上一页")), 24, py, 200, ph, false, 22, false);
        center_font(ui_bold, std::to_string(font_picker_page + 1) + " / " + std::to_string(pages), 224, top_for_middle(ui_bold, 22, py + ph / 2), 236, 22, 1, false);
        button(Next, std::string(tr("下一页")) + " ›", 460, py, 200, ph, false, 22, false);
    }
    button(FontCancel, tr("取消"), 24, 1106, 308, 82, false, 24, false);
    if (!unavailable) button(FontAccept, tr("选用此字体"), 352, 1106, 308, 82, true, 24, true);
    else { outline(352, 1106, 308, 82, 2, 9); center_font(ui, tr("选用此字体"), 352, top_for_middle(ui, 24, 1147), 308, 24, 6, false); }
}

void ReaderApp::Impl::font_picker_control(int id) {
    if (id == FontCancel || id == Back) cancel_font_picker();
    else if (id == FontAccept) {
        if (font_fallback || weight_unavailable) return;
        font_picker_open = false;
        draw_typography();
    } else if (id == Prev || id == Next) {
        const auto pages = std::max<std::size_t>(1, (fonts.size() + 6) / 7);
        if (pages < 2) return;
        font_picker_page = id == Next ? (font_picker_page + 1) % pages : (font_picker_page + pages - 1) % pages;
        draw_typography();
    } else if (id >= FontEntryBase && id < FontAccept) {
        const auto index = static_cast<std::size_t>(id - FontEntryBase);
        if (index >= fonts.size() || draft.font == fonts[index]) return;
        draft.font = fonts[index];
        draft.font_weight = "regular";
        reset_overrides = false;
        draw_typography();
    } else return;
    overlay();
}


void ReaderApp::Impl::change_epub_layout() {
    if (txt_name(book_path)) return;
    draft.original_epub = !draft.original_epub;
    reset_overrides = false;
    typography_preview.reset();
    typography_preview_failed = false;
    if (draft.original_epub == settings.original_epub) { draw_typography(); return; }

    Anchor anchor;
    if (!chapter.anchor_at(static_cast<std::uint32_t>(offset), anchor)) {
        typography_preview_failed = true;
        draw_typography(false);
        return;
    }
    if (!async_content) {
        Chapter preview;
        std::uint32_t position = 0;
        std::string detail;
        TypographyPreview prepared;
        const auto holds = [&](const Chapter& candidate) { return candidate.offset_for(anchor, position); };
        if (find_content(store, document, chapter_index, preview, detail,
                         draft.original_epub ? ChapterLoad::Original : ChapterLoad::Reading, holds, {}, &prepared.cache)) {
            prepared.fonts = prepare_embedded_fonts(store, document, preview, prepared.fonts_stable);
            prepared.chapter = std::move(preview);
            typography_preview = std::move(prepared);
            typography_preview_offset = position;
        } else typography_preview_failed = true;
        draw_typography();
        return;
    }
    auto reader = std::move(chapter_session);
    const auto reader_bytes = chapter_stream_bytes;
    abandon_content();
    yield_counting_session();
    release_counting();
    chapter_session = reader ? std::move(reader) : std::make_shared<ChapterSession>();
    chapter_stream_bytes = reader_bytes;
    ContentJob::Request request;
    request.kind = ContentJob::Kind::Chapter; request.target = ContentJob::Target::Anchor;
    request.root = root; request.path = root + "/" + book_path; request.identity = document.metadata();
    request.book_index = verified_reader_index();
    request.chapter = chapter_index; request.anchor = std::move(anchor);
    request.chapter_session = chapter_session;
    request.layout.original_epub = draft.original_epub; request.preview = true;
    request.generation = foreground_generation;
    pending_content = std::move(request);
    loading(tr("正在准备排版预览…"));
    clear_body_cache();
    covers.clear();
    trim_glyph_caches_for_free_memory(2U * 1024 * 1024);
}

void ReaderApp::Impl::draw_typography(bool prepare_images) {
    view = View::Typography;
    hits.clear();
    canvas.clear();
    load_fonts(&draft);
    const auto spec = reading_layout(draft, false);
    const bool mode_changed = draft.original_epub != settings.original_epub;
    const bool preview_ready = !mode_changed || typography_preview.has_value();
    const Chapter& source = typography_preview && mode_changed ? typography_preview->chapter : chapter;
    auto start = mode_changed ? typography_preview_offset : offset;
    if (preview_ready && spec.original_epub) start = restore_readable_offset(source, start);
    const bool reuse_body = !mode_changed && body_reusable(start, spec);
    const auto preview = reuse_body ? page : !preview_ready ? graphics::Page{} : plan_page(source, start, spec);
    if (reuse_body) {
        canvas = *body_canvas;
    } else if (!preview_ready) {
        text(ui, typography_preview_failed ? tr("排版预览无法准备") : tr("排版预览尚未就绪"), 44, 150, 24, 596, 3, false);
    } else if (!prepare_images && !preview.images.empty()) {
        text(ui, tr("预览暂不可用"), 44, 150, 24, 596, 3, false);
    } else if (async_content && !image_prepared && preview.error.empty() && !preview.images.empty()) {
        begin_image(start, preview, true);
        text(ui, tr("正在准备图片…"), 44, 150, 24, 400, 3, false);
        button(Dismiss, tr("取消"), 480, 140, 160, 56, false, 22, false);
        loading_cancel = hits.back();
    } else {
        if (!preview.error.empty() || !draw_page_content(preview, spec, false, spec.embedded_fonts ? &fonts_for(source) : nullptr))
            text(ui, tr("预览暂不可用"), 44, 150, 24, 596, 3, false);
    }

    // Borderless full-width live book preview maximized to fixed height across both layouts & Reading line states
    const int pv_text_top = 84;
    const bool show_line_span = draft.reading_line != "off";
    const int pv_text_bottom = font_picker_open ? 268 : 426;
    for (const auto& line : preview.lines) {
        if ((line.top < pv_text_top && line.bottom > pv_text_top) ||
            (line.top < pv_text_bottom && line.bottom > pv_text_bottom)) {
            canvas.fill_rect(0, line.top, 684, line.bottom - line.top + 1, 15);
        }
    }
    canvas.fill_rect(0, 0, 684, pv_text_top, 15);
    canvas.fill_rect(0, pv_text_bottom, 684, 1216 - pv_text_bottom, 15);
    canvas.fill_rect(0, pv_text_bottom, 684, 2, 1);

    const bool changed = typography_changed();
    const bool txt = txt_name(book_path);
    const bool en = settings.language == i18n::Language::English;

    if (font_picker_open) {
        header(tr("选择字体"), FontCancel, tr("排版"));
        draw_font_picker();
        return;
    }
    draw_reading_tabs(Typography);

    const bool layout_mode_changed = mode_changed || draft.txt_reflow != settings.txt_reflow;
    const bool mode_preview_valid = !layout_mode_changed || (preview_ready && preview.error.empty() && preview.end > preview.start);
    const bool can_apply = !font_fallback && !weight_unavailable && mode_preview_valid;

    // Mode segmented bar at fixed Y across both Publisher/Uniform and Reading line On/Off
    constexpr int seg_y = 436, seg_h = 46, half = 318;
    const char* left_mode = txt ? tr("保留换行") : tr("原书排版");
    const char* right_mode = txt ? tr("重排段落") : tr("统一排版");
    const bool left_active = txt ? !draft.txt_reflow : draft.original_epub;
    const int seg_mid = seg_y + seg_h / 2;
    if (left_active) {
        canvas.fill_rect(24, seg_y, half, seg_h, 1);
        center_font(ui_bold, left_mode, 24, top_for_middle(ui_bold, 22, seg_mid), half, 22, 15, false);
        center_font(ui, right_mode, 24 + half, top_for_middle(ui, 22, seg_mid), half, 22, 1, false);
    } else {
        canvas.fill_rect(24 + half, seg_y, half, seg_h, 1);
        center_font(ui, left_mode, 24, top_for_middle(ui, 22, seg_mid), half, 22, 1, false);
        center_font(ui_bold, right_mode, 24 + half, top_for_middle(ui_bold, 22, seg_mid), half, 22, 15, false);
    }
    outline(24, seg_y, 636, seg_h, 2, 1);
    canvas.fill_rect(24 + half, seg_y, 2, seg_h, 1);
    hits.push_back({24, seg_y, half, seg_h, txt ? TxtKeepLineBreaks : EpubLayoutOriginal});
    hits.push_back({24 + half, seg_y, half, seg_h, txt ? TxtReflowParagraphs : EpubLayoutUnified});

    // Editorial setting rows
    auto stepper_row = [&](int y, int h, const std::string& label, const std::string& sub,
                           const std::string& value, int less_id, int more_id, bool can_less, bool can_more) {
        const int mid = y + h / 2;
        if (sub.empty()) {
            text(ui, label, 24, top_for_middle(ui, 23, mid), 23, 356, 1, false);
        } else {
            text(ui, label, 24, top_for_middle(ui, 23, mid - 14), 23, 356, 1, false);
            text(ui, sub, 24, top_for_middle(ui, 16, mid + 14), 16, 366, 3, false);
        }
        constexpr int sx = 402, sw = 258, btn = 52;
        const int sh = std::min(48, h - 14);
        const int sy = mid - sh / 2;
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + btn, sy, 2, sh, 1);
        canvas.fill_rect(sx + sw - btn, sy, 2, sh, 1);
        center_font(ui_bold, "−", sx, top_for_middle(ui_bold, 26, mid), btn, 26, can_less ? 1 : 6, false);
        center_font(ui_bold, value, sx + btn, top_for_middle(ui_bold, 21, mid), sw - 2 * btn, 21, 1, false);
        center_font(ui_bold, "+", sx + sw - btn, top_for_middle(ui_bold, 26, mid), btn, 26, can_more ? 1 : 6, false);
        if (can_less) hits.push_back({sx, y, btn, h, less_id});
        if (can_more) hits.push_back({sx + sw - btn, y, btn, h, more_id});
        canvas.fill_rect(24, y + h - 1, 636, 1, 9);
    };

    auto toggle_row = [&](int y, int h, const std::string& label, const char* left_lbl, const char* right_lbl,
                          bool right_active, int id) {
        const int mid = y + h / 2;
        text(ui, label, 24, top_for_middle(ui, 23, mid), 23, 356, 1, false);
        constexpr int sx = 402, sw = 258, hw = 129;
        const int sh = std::min(48, h - 14);
        const int sy = mid - sh / 2;
        if (!right_active) {
            canvas.fill_rect(sx, sy, hw, sh, 1);
            center_font(ui_bold, left_lbl, sx, top_for_middle(ui_bold, 20, mid), hw, 20, 15, false);
            center_font(ui, right_lbl, sx + hw, top_for_middle(ui, 20, mid), hw, 20, 1, false);
        } else {
            canvas.fill_rect(sx + hw, sy, hw, sh, 1);
            center_font(ui, left_lbl, sx, top_for_middle(ui, 20, mid), hw, 20, 1, false);
            center_font(ui_bold, right_lbl, sx + hw, top_for_middle(ui_bold, 20, mid), hw, 20, 15, false);
        }
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + hw, sy, 2, sh, 1);
        hits.push_back({sx, y, sw, h, id});
        canvas.fill_rect(24, y + h - 1, 636, 1, 9);
    };

    auto reading_line_row = [&](int ry, int h) {
        const int mid = ry + h / 2;
        text(ui, en ? "Reading line" : "阅读线", 24, top_for_middle(ui, 23, mid), 23, 356, 1, false);
        constexpr int sx = 402, sw = 258, seg = 86;
        const int sh = std::min(48, h - 14);
        const int sy = mid - sh / 2;
        const char* keys[3] = {"off", "dash", "dot"};
        const char* lbls[3] = {
            en ? "Off" : "关",
            en ? "Dash" : "虚线",
            en ? "Dot" : "点线"
        };
        const int ids[3] = {ReadingLineOff, ReadingLineDash, ReadingLineDot};
        const std::string active_rl = (draft.reading_line == "dash" || draft.reading_line == "dot")
            ? draft.reading_line : "off";
        for (int i = 0; i < 3; ++i) {
            const int x0 = sx + i * seg;
            const bool active = active_rl == keys[i];
            if (active) canvas.fill_rect(x0, sy, seg, sh, 1);
            center_font(active ? ui_bold : ui, lbls[i], x0, top_for_middle(active ? ui_bold : ui, 19, mid),
                        seg, 19, active ? 15 : 1, false);
            hits.push_back({x0, ry, seg, h, ids[i]});
        }
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + seg, sy, 2, sh, 1);
        canvas.fill_rect(sx + seg * 2, sy, 2, sh, 1);
        canvas.fill_rect(24, ry + h - 1, 636, 1, 9);
    };

    int y = seg_y + seg_h + 8;
    // Row 1: Font Family
    {
        const int h = spec.original_epub ? 60 : 52, mid = y + h / 2;
        text(ui, tr("字体"), 24, top_for_middle(ui, 23, mid), 23, 240, 1, false);
        const std::string fn = font_name(draft.font) + " ›";
        const int fw = std::min(text_width(ui_bold, fn, 22), 360);
        text(ui_bold, fn, 660 - fw, top_for_middle(ui_bold, 22, mid), 22, fw + 2, 1, false);
        canvas.fill_rect(24, y + h - 1, 636, 1, 9);
        hits.push_back({24, y, 636, h, FontChoice});
        y += h;
    }

    const bool lightest_weight = draft.font_weight == (light_available(draft) ? "light" : "regular");
    if (spec.original_epub) {
        toggle_row(y, 60, en ? "Embedded fonts" : "书内嵌字体", "On", "Off", !draft.embedded_fonts, EmbeddedFontsToggle);
        y += 60;
        const int adjustment = std::clamp(draft.original_weight_adjustment, -1, 3);
        const char* orig_weight_label =
            adjustment < 0 ? tr("稍细") :
            adjustment == 0 ? tr("按原书") :
            adjustment == 1 ? tr("稍粗") :
            adjustment == 2 ? (en ? "Bold" : "更粗") : (en ? "Heavy" : "特粗");
        stepper_row(y, 74, tr("字重"), en ? "5 levels: Lighter · Book · Medium · Bold · Heavy" : "5 档：稍细 · 原书 · 稍粗 · 更粗 · 特粗",
                    orig_weight_label, OriginalWeightLess, OriginalWeightMore, adjustment > -1, adjustment < 3);
        y += 74;
        stepper_row(y, 62, tr("字号"), "", std::to_string(draft.font_size_px) + " px",
                    FontSizeLess, FontSizeMore, draft.font_size_px > 28, draft.font_size_px < 56);
        y += 62;
        stepper_row(y, 62, tr("行距"), "", decimal(draft.line_height) + "×",
                    LineHeightLess, LineHeightMore, draft.line_height > 1.20001, draft.line_height < 1.79999);
        y += 62;
        stepper_row(y, 62, tr("页边距"), "", std::to_string(draft.margin_x_px) + " px",
                    MarginLess, MarginMore, draft.margin_x_px > 0, draft.margin_x_px < 52);
        y += 62;
        toggle_row(y, 62, en ? "Header & Footer" : "页眉与页脚", "On", "Off", draft.fullscreen_reading, FullscreenToggle);
        y += 62;
        reading_line_row(y, 62);
        y += 62;
        if (show_line_span) {
            toggle_row(y, 62, en ? "Line span" : "线条范围", en ? "Text" : "跟随文字", en ? "Full" : "整行",
                       draft.reading_line_full, ReadingLineSpanToggle);
            y += 62;
        }
        text(ui, en ? "Paragraph gap and indent follow the book" : "段距和首行缩进跟随原书样式", 24, y + 8, 18, 636, 3, false);
    } else {
        constexpr int rh = 54;
        stepper_row(y, rh, tr("字重"), "", weight_name(draft.font_weight),
                    FontWeightLess, FontWeightMore, !lightest_weight, draft.font_weight != "bold");
        y += rh;
        stepper_row(y, rh, tr("字号"), "", std::to_string(draft.font_size_px) + " px",
                    FontSizeLess, FontSizeMore, draft.font_size_px > 28, draft.font_size_px < 56);
        y += rh;
        stepper_row(y, rh, tr("行距"), "", decimal(draft.line_height) + "×",
                    LineHeightLess, LineHeightMore, draft.line_height > 1.20001, draft.line_height < 1.79999);
        y += rh;
        stepper_row(y, rh, tr("页边距"), "", std::to_string(draft.margin_x_px) + " px",
                    MarginLess, MarginMore, draft.margin_x_px > 0, draft.margin_x_px < 52);
        y += rh;
        stepper_row(y, rh, tr("段距"), "", decimal(draft.paragraph_gap_lines) + tr(" 行"),
                    GapLess, GapMore, draft.paragraph_gap_lines > 0.00001, draft.paragraph_gap_lines < 0.99999);
        y += rh;
        stepper_row(y, rh, tr("首行缩进"), "", std::to_string(draft.indent_chars) + tr(" 字"),
                    IndentLess, IndentMore, draft.indent_chars > 0, draft.indent_chars < 2);
        y += rh;
        toggle_row(y, rh, tr("对齐"), tr("左对齐"), tr("两端对齐"), draft.justify, AlignmentToggle);
        y += rh;
        toggle_row(y, rh, en ? "Header & Footer" : "页眉与页脚", "On", "Off", draft.fullscreen_reading, FullscreenToggle);
        y += rh;
        reading_line_row(y, rh);
        y += rh;
        if (show_line_span) {
            toggle_row(y, rh, en ? "Line span" : "线条范围", en ? "Text" : "跟随文字", en ? "Full" : "整行",
                       draft.reading_line_full, ReadingLineSpanToggle);
            y += rh;
        }
    }

    if (font_fallback || weight_unavailable) {
        text(ui, weight_unavailable && !font_fallback ? tr(kWeightUnavailableNotice) : tr("所选字体不可用，预览使用替代字体。"),
             24, 1066, 19, 636, 3, false);
    } else if (preview_ready && spec.original_epub && source.author_style_fallback) {
        text(ui, tr("原书样式不可用，本段使用基本排版"), 24, 1066, 19, 636, 3, false);
    }

    // Bottom 3-button action bar with subtle top divider [24, 1114, 636, 72]
    canvas.fill_rect(24, 1094, 636, 2, 9);
    constexpr int ay = 1114, ah = 72;
    constexpr int w1 = 132, w2 = 236, w3 = 244, gap = 12;
    constexpr int x1 = 24, x2 = x1 + w1 + gap, x3 = x2 + w2 + gap;
    button(Defaults, tr("恢复默认"), x1, ay, w1, ah, false, 21, false);
    if (!font_fallback && !weight_unavailable && !mode_changed && draft.txt_reflow == settings.txt_reflow)
        button(Scope, tr("设为阅读默认"), x2, ay, w2, ah, false, 20, false);
    else {
        outline(x2, ay, w2, ah, 1, 9);
        center_font(ui, tr("设为阅读默认"), x2, top_for_middle(ui, 20, ay + ah / 2), w2, 20, 6, false);
    }
    if (!can_apply) {
        outline(x3, ay, w3, ah, 1, 9);
        center_font(ui, tr("无法应用"), x3, top_for_middle(ui, 21, ay + ah / 2), w3, 21, 6, false);
    } else if (changed) {
        button(Apply, tr("应用到此书"), x3, ay, w3, ah, true, 21, true);
    } else {
        button(Back, tr("完成"), x3, ay, w3, ah, true, 21, true);
    }
}

void ReaderApp::Impl::draw_reading_settings() {
    view = View::Refresh;
    hits.clear(); canvas.clear(); header(tr("阅读"), Back, tr("设置"));
    const auto &values = edit_snapshot.config.settings;
    const bool en = settings.language == i18n::Language::English;

    // E-Ink Refresh Mode segmented bar [24, 130, 636, 60]
    text(ui, en ? "E-INK REFRESH MODE" : tr("刷新"), 24, 98, 19, 636, 3, false);
    const std::array<const char*, 3> mode_labels{{tr("清晰"), tr("均衡"), tr("快速")}};
    const std::array<const char*, 3> presets{{"clear", "balanced", "fast"}};
    for (int i = 0; i < 3; ++i) {
        const int bx = 24 + i * 212;
        const bool selected = values.refresh_preset == presets[i];
        if (selected) {
            canvas.fill_rect(bx, 130, 212, 60, 1);
            center_font(ui_bold, mode_labels[i], bx, top_for_middle(ui_bold, 22, 160), 212, 22, 15, false);
        } else {
            center_font(ui, mode_labels[i], bx, top_for_middle(ui, 22, 160), 212, 22, 1, false);
        }
        hits.push_back({bx, 130, 212, 60, RefreshClear + i});
    }
    outline(24, 130, 636, 60, 2, 1);
    canvas.fill_rect(236, 130, 2, 60, 1);
    canvas.fill_rect(448, 130, 2, 60, 1);

    // Refresh Interval, Page Effects & Anti-aliasing card [24, 204, 636, 228]
    outline(24, 204, 636, 228, 2, 1);
    canvas.fill_rect(42, 279, 600, 2, 9);
    canvas.fill_rect(42, 355, 600, 2, 9);
    const auto card_row = [&](int id, const std::string& title, const std::string& sub, const std::string& val, int ry, int rh = 76) {
        const int mid = ry + rh / 2;
        text(ui, title, 42, top_for_middle(ui, 23, sub.empty() ? mid : mid - 12), 23, 350, 1, false);
        if (!sub.empty()) text(ui, sub, 42, top_for_middle(ui, 17, mid + 14), 17, 390, 3, false);
        const std::string shown = id ? (val + " ›") : val;
        const int vw = std::min(text_width(ui_bold, shown, 22), 240);
        text(ui_bold, shown, 640 - vw, top_for_middle(ui_bold, 22, mid), 22, vw + 2, 1, false);
        if (id) hits.push_back({24, ry, 636, rh, id});
    };
    if (values.refresh_preset == "clear")
        card_row(0, tr("自动全刷间隔"), en ? "Pages before full GC16 clear" : "", tr("每页"), 204, 76);
    else
        card_row(RefreshInterval, tr("自动全刷间隔"), en ? "Pages before full GC16 clear" : "", refresh_interval_label(values), 204, 76);
    for (const auto& option : page_effect_choices) {
        if (option.effect == page_effect)
            card_row(PageEffects, tr("翻页效果"), en ? "Off, Ripple, Diagonal, Touch" : "", tr(option.title), 280, 76);
    }
    {
        constexpr int ry = 356, rh = 76;
        const int mid = ry + rh / 2;
        text(ui, en ? "Anti-aliasing" : "字体抗锯齿", 42, top_for_middle(ui, 23, mid - 12), 23, 350, 1, false);
        text(ui, en ? "Off = 1-bit fast DU (~2x faster)" : "关闭 = 1-bit 快速 DU (翻页快约 2 倍)",
             42, top_for_middle(ui, 17, mid + 14), 17, 420, 3, false);
        constexpr int tx = 492, ty = ry + 16, tw = 148, th = 44, hw = tw / 2;
        const bool aa = settings.anti_aliasing;
        if (aa) {
            canvas.fill_rect(tx, ty, hw, th, 1);
            center_font(ui_bold, en ? "On" : "开", tx, top_for_middle(ui_bold, 20, ty + th / 2), hw, 20, 15, false);
            center_font(ui, en ? "Off" : "关", tx + hw, top_for_middle(ui, 20, ty + th / 2), hw, 20, 1, false);
        } else {
            center_font(ui, en ? "On" : "开", tx, top_for_middle(ui, 20, ty + th / 2), hw, 20, 1, false);
            canvas.fill_rect(tx + hw, ty, hw, th, 1);
            center_font(ui_bold, en ? "Off" : "关", tx + hw, top_for_middle(ui_bold, 20, ty + th / 2), hw, 20, 15, false);
        }
        outline(tx, ty, tw, th, 2, 1);
        canvas.fill_rect(tx + hw, ty, 2, th, 1);
        hits.push_back({24, ry, 636, rh, AntiAliasingToggle});
    }

    // Panel VCOM Calibration card [24, 480, 636, 192]
    text(ui, en ? "PANEL VCOM CALIBRATION" : "PANEL VCOM", 24, 452, 19, 636, 3, false);
    {
        constexpr int cy = 480, ch = 192;
        outline(24, cy, 636, ch, 2, 1);
        const int vcom = effective_panel_vcom_mv();
        const bool is_custom = settings.panel_vcom_mv > 0;
        text(ui, en ? "Panel Voltage" : "面板电压", 42, top_for_middle(ui, 22, cy + 28), 22, 240, 1, false);
        const std::string readback_sub = factory_vcom_detected
            ? ((en ? "Readback: -" : "读取值: -") + std::to_string(factory_vcom_mv) + " mV (" + factory_vcom_source + ")")
            : ((en ? "Default: -" : "默认: -") + std::to_string(factory_vcom_mv) + " mV" +
               (factory_vcom_source.empty() || factory_vcom_source == "default" ? "" : (" · " + factory_vcom_source)));
        text(ui, readback_sub, 42, top_for_middle(ui, 16, cy + 54), 16, 470, 3, false);
        const std::string vcom_label = "-" + std::to_string(vcom) + " mV";
        const int vw = text_width(ui_bold, vcom_label, 28);
        text(ui_bold, vcom_label, 520 - vw, top_for_middle(ui_bold, 28, cy + 36), 28, vw + 2, 1, false);
        if (is_custom) button(VcomReset, "Reset", 536, cy + 16, 104, 40, false, 20, false);
        else {
            outline(536, cy + 16, 104, 40, 1, 9);
            center_font(ui, "Auto", 536, top_for_middle(ui, 20, cy + 36), 104, 20, 6, false);
        }

        constexpr int slider_x = 112, slider_y = cy + 76, slider_w = 460, slider_h = 52;
        if (vcom > 1000) button(VcomDown, "−", 42, slider_y, 58, slider_h, false, 28, true);
        else { outline(42, slider_y, 58, slider_h, 2, 9); center_font(ui, "−", 42, top_for_middle(ui, 28, slider_y + slider_h / 2), 58, 28, 6, false); }

        canvas.fill_rect(slider_x, slider_y, slider_w, slider_h, 15);
        const int inner_w = slider_w - 4;
        const int fill_w = std::clamp((vcom - 1000) * inner_w / 2000, 0, inner_w);
        if (fill_w > 0) canvas.fill_rect(slider_x + 2, slider_y + 2, fill_w, slider_h - 4, 12);
        // Factory/readback VCOM reference marker on the slider track
        const int ref_x = slider_x + 2 + std::clamp((factory_vcom_mv - 1000) * inner_w / 2000, 0, inner_w - 2);
        canvas.fill_rect(ref_x, slider_y + 4, 2, slider_h - 8, 1);
        outline(slider_x, slider_y, slider_w, slider_h, 2, 1);
        hits.push_back({slider_x, slider_y, slider_w, slider_h, VcomSlider});

        if (vcom < 3000) button(VcomUp, "+", 584, slider_y, 58, slider_h, false, 28, true);
        else { outline(584, slider_y, 58, slider_h, 2, 9); center_font(ui, "+", 584, top_for_middle(ui, 28, slider_y + slider_h / 2), 58, 28, 6, false); }

        text(ui, en ? "-1000 mV (Lighter)" : "-1000 mV (浅)", 42, top_for_middle(ui, 18, cy + 160), 18, 210, 3, false);
        if (panel_vcom_read) {
            button(VcomRead, en ? "Read VCOM" : "读取 VCOM", 264, cy + 141, 156, 38, false, 18, false);
        }
        const std::string dark_lbl = en ? "-3000 mV (Darker)" : "-3000 mV (深)";
        const int dw = text_width(ui, dark_lbl, 18);
        text(ui, dark_lbl, 642 - dw, top_for_middle(ui, 18, cy + 160), 18, dw + 2, 3, false);
    }

    // Typography Defaults & Offline Dictionaries card [24, 720, 636, 156]
    text(ui, en ? "TYPOGRAPHY & DICTIONARIES" : tr("排版"), 24, 692, 19, 636, 3, false);
    outline(24, 720, 636, 156, 2, 1);
    canvas.fill_rect(42, 797, 600, 2, 9);
    {
        const int mid = 720 + 39;
        text(ui_bold, tr("默认排版"), 42, top_for_middle(ui_bold, 24, mid - 13), 24, 380, 1, false);
        text(ui, typography_summary(values), 42, top_for_middle(ui, 18, mid + 15), 18, 440, 3, false);
        if (has_book()) {
            text(ui, "›", 632, top_for_middle(ui, 28, mid), 28, 24, 1, false);
            hits.push_back({24, 720, 636, 78, Typography});
        } else {
            const std::string hint = tr("打开书后可调整");
            const int hw = std::min(text_width(ui, hint, 19), 200);
            text(ui, hint, 642 - hw, top_for_middle(ui, 19, mid), 19, hw + 2, 3, false);
        }
    }
    card_row(DictionaryOpen, tr("离线词典"), en ? "StarDict lookup while reading" : "",
             trf("已启用 {count} 套", {{"count", std::to_string(settings.dictionary_enabled.size())}}), 798, 78);

    // Display Alignment card [24, 924, 636, 80]
    text(ui, en ? "DISPLAY ALIGNMENT" : "屏幕对齐", 24, 896, 19, 636, 3, false);
    outline(24, 924, 636, 80, 2, 1);
    {
        const int ox = std::clamp(settings.screen_offset_x, -24, 24);
        const int oy = std::clamp(settings.screen_offset_y, -24, 24);
        std::string align_val;
        if (ox == 0 && oy == 0) {
            align_val = "0, 0 px";
        } else {
            const std::string hx = ox == 0 ? "0" : ((ox > 0 ? "R" : "L") + std::to_string(std::abs(ox)));
            const std::string vy = oy == 0 ? "0" : ((oy > 0 ? "D" : "U") + std::to_string(std::abs(oy)));
            align_val = hx + ", " + vy + " px";
        }
        card_row(ScreenAlignOpen, en ? "Screen alignment" : "屏幕边缘校准",
                 en ? "Shift display to match glass bezel" : "微调画面位置以对齐玻璃边框",
                 align_val, 924, 80);
    }

    button(FullRefresh, tr("立即全刷"), 24, 1080, 636, 82, false, 26, false);
}

void ReaderApp::Impl::draw_screen_alignment() {
    view = View::ScreenAlignment;
    hits.clear();
    canvas.clear();
    const bool en = settings.language == i18n::Language::English;

    // 4-edge stepped pixel ruler (1..20 px staircase on every edge, inspired by Metalio margin calibration)
    // so the user can directly read the exact pixel count hidden by the glass bezel on all 4 sides.
    {
        // Corner concentric calibration marks (2, 6, 10, 14, 18 px from each corner)
        for (int d = 2; d <= 18; d += 4) {
            const int len = 46 - d;
            // Top-left
            canvas.fill_rect(d, d, len, 1, 1);
            canvas.fill_rect(d, d, 1, len, 1);
            // Top-right
            canvas.fill_rect(684 - d - len, d, len, 1, 1);
            canvas.fill_rect(684 - 1 - d, d, 1, len, 1);
            // Bottom-left
            canvas.fill_rect(d, 1216 - 1 - d, len, 1, 1);
            canvas.fill_rect(d, 1216 - d - len, 1, len, 1);
            // Bottom-right
            canvas.fill_rect(684 - d - len, 1216 - 1 - d, len, 1, 1);
            canvas.fill_rect(684 - 1 - d, 1216 - d - len, 1, len, 1);
        }

        // Top & Bottom stepped rulers: 20 steps (1..20 px tall), 27 px wide each (x = 72..612)
        constexpr int h_steps = 20, h_step_w = 27, h_start_x = 72;
        for (int k = 1; k <= h_steps; ++k) {
            const int sx = h_start_x + (k - 1) * h_step_w;
            const std::string lbl = std::to_string(k);
            // Top edge: filled black bar of height k from y=0, tick line to y=24, label below
            canvas.fill_rect(sx + 1, 0, h_step_w - 2, k, 1);
            canvas.fill_rect(sx, 0, 1, 24, 6);
            center_font(ui, lbl, sx, 28, h_step_w, 15, 2, false);
            // Bottom edge: mirrored filled black bar of height k from y=1216-k
            canvas.fill_rect(sx + 1, 1216 - k, h_step_w - 2, k, 1);
            canvas.fill_rect(sx, 1216 - 24, 1, 24, 6);
            center_font(ui, lbl, sx, 1216 - 46, h_step_w, 15, 2, false);
        }
        canvas.fill_rect(h_start_x + h_steps * h_step_w, 0, 1, 24, 6);
        canvas.fill_rect(h_start_x + h_steps * h_step_w, 1216 - 24, 1, 24, 6);

        // Left & Right stepped rulers: 20 steps (1..20 px wide), 52 px tall each (y = 88..1128)
        constexpr int v_steps = 20, v_step_h = 52, v_start_y = 88;
        for (int k = 1; k <= v_steps; ++k) {
            const int sy = v_start_y + (k - 1) * v_step_h;
            const std::string lbl = std::to_string(k);
            const int ly = top_for_middle(ui, 15, sy + v_step_h / 2);
            // Left edge: filled black bar of width k from x=0, tick line to x=24, label to right
            canvas.fill_rect(0, sy + 1, k, v_step_h - 2, 1);
            canvas.fill_rect(0, sy, 24, 1, 6);
            text(ui, lbl, 28, ly, 15, 26, 2, false);
            // Right edge: mirrored filled black bar of width k from x=684-k
            canvas.fill_rect(684 - k, sy + 1, k, v_step_h - 2, 1);
            canvas.fill_rect(684 - 24, sy, 24, 1, 6);
            const int lw = text_width(ui, lbl, 15);
            text(ui, lbl, 684 - 28 - lw, ly, 15, lw + 2, 2, false);
        }
        canvas.fill_rect(0, v_start_y + v_steps * v_step_h, 24, 1, 6);
        canvas.fill_rect(684 - 24, v_start_y + v_steps * v_step_h, 24, 1, 6);

        // Inner boundary frame separating ruler strip from control panel
        outline(60, 60, 684 - 120, 1216 - 120, 1, 7);
    }

    // Header inside frame
    text(ui_bold, en ? "Screen alignment" : "屏幕边缘校准", 84, 90, 30, 390, 1, false);
    const std::string range_tag = "±24 px";
    const int rw = text_width(ui, range_tag, 20);
    text(ui, range_tag, 600 - rw, top_for_middle(ui, 20, 108), 20, rw + 2, 3, false);
    canvas.fill_rect(84, 144, 516, 2, 9);

    // Instruction box
    outline(84, 168, 516, 86, 1, 7);
    text(ui, en ? "Compare the edge ruler numbers against" : "对照四周阶梯刻度与玻璃边框，",
         102, 184, 19, 480, 2, false);
    text(ui, en ? "opposite glass borders and nudge until equal." : "微调至左右、上下露出的刻度一致。",
         102, 214, 19, 480, 2, false);

    // Sharp geometric arrow helper (100% font-independent)
    const auto draw_arrow = [&](int cx, int cy, int dir, std::uint8_t shade) {
        // dir: 0=Up, 1=Down, 2=Left, 3=Right
        constexpr int h = 9;
        for (int i = 0; i < h; ++i) {
            if (dir == 0) canvas.fill_rect(cx - i, cy - h / 2 + i, 2 * i + 1, 1, shade);
            else if (dir == 1) canvas.fill_rect(cx - i, cy + h / 2 - i, 2 * i + 1, 1, shade);
            else if (dir == 2) canvas.fill_rect(cx - h / 2 + i, cy - i, 1, 2 * i + 1, shade);
            else canvas.fill_rect(cx + h / 2 - i, cy - i, 1, 2 * i + 1, shade);
        }
    };
    const auto dpad_btn = [&](int id, int x, int y, int w, int h, int dir, const char* label, bool enabled) {
        outline(x, y, w, h, 2, enabled ? 1 : 9);
        const std::uint8_t shade = enabled ? 1 : 7;
        draw_arrow(x + w / 2, y + 32, dir, shade);
        center_font(ui_bold, label, x, top_for_middle(ui_bold, 21, y + 68), w, 21, shade, false);
        if (enabled) hits.push_back({x, y, w, h, id});
    };

    const int ox = std::clamp(align_draft_x, -24, 24);
    const int oy = std::clamp(align_draft_y, -24, 24);

    // 4-way D-pad centered at x = 342
    dpad_btn(ScreenAlignUp,    270, 290, 144, 96, 0, en ? "Up" : "上",    oy > -24);
    dpad_btn(ScreenAlignLeft,  106, 404, 144, 96, 2, en ? "Left" : "左",  ox > -24);
    dpad_btn(ScreenAlignRight, 434, 404, 144, 96, 3, en ? "Right" : "右", ox < 24);
    dpad_btn(ScreenAlignDown,  270, 518, 144, 96, 1, en ? "Down" : "下",  oy < 24);
    // Center step badge
    outline(270, 404, 144, 96, 1, 10);
    center_font(ui_bold, "1 px", 270, top_for_middle(ui_bold, 21, 440), 144, 21, 3, false);
    center_font(ui, en ? "per tap" : "每步", 270, top_for_middle(ui, 17, 470), 144, 17, 4, false);

    // Live Horizontal / Vertical readout card
    outline(84, 656, 516, 118, 2, 1);
    canvas.fill_rect(342, 672, 2, 86, 9);
    const std::string h_val = ox == 0
        ? "0 px"
        : (ox > 0 ? (en ? "Right " : "右 ") : (en ? "Left " : "左 ")) + std::to_string(std::abs(ox)) + " px";
    const std::string v_val = oy == 0
        ? "0 px"
        : (oy > 0 ? (en ? "Down " : "下 ") : (en ? "Up " : "上 ")) + std::to_string(std::abs(oy)) + " px";
    center_font(ui, en ? "Horizontal" : "水平", 84, top_for_middle(ui, 19, 690), 258, 19, 3, false);
    center_font(ui_bold, h_val, 84, top_for_middle(ui_bold, 26, 736), 258, 26, 1, false);
    center_font(ui, en ? "Vertical" : "垂直", 342, top_for_middle(ui, 19, 690), 258, 19, 3, false);
    center_font(ui_bold, v_val, 342, top_for_middle(ui_bold, 26, 736), 258, 26, 1, false);

    center_font(ui, en ? "Each tap shifts 1 px · Live preview" : "每次点击移动 1 px · 实时生效预览",
                84, 796, 516, 18, 3, false);

    // Reset to default button
    if (ox != 0 || oy != 0) {
        button(ScreenAlignReset, en ? "Reset to default (0, 0)" : "恢复默认 (0, 0)", 142, 846, 400, 68, false, 21, false);
    } else {
        outline(142, 846, 400, 68, 1, 9);
        center_font(ui, en ? "Reset to default (0, 0)" : "恢复默认 (0, 0)", 142, top_for_middle(ui, 21, 880), 400, 21, 6, false);
    }

    // Bottom Cancel / Save buttons
    button(ScreenAlignCancel, en ? "Cancel" : tr("取消"), 84, 1036, 246, 80, false, 23, false);
    button(ScreenAlignSave, en ? "Save" : tr("保存"), 354, 1036, 246, 80, true, 23, false);
}

void ReaderApp::Impl::draw_settings() {
    if (!bookmark_io_ready()) return;
    view = View::Settings;
    hits.clear(); canvas.clear(); draw_top_tabs(3);
    const auto cfg = store.load_settings();
    const auto &values = cfg.settings;
    sync::Config account;
    std::string detail;
    const bool configured = sync::load_config(root, account, detail);
    std::uint64_t card_total = 0, card_free = 0;
    const bool measured = store.card_space(card_total, card_free);
    int y = 92;
    const int row_pitch = 80;
    const auto row = [&](int id, const std::string& title, const std::string& value) {
        settings_row(id, title, value, y, 9, row_pitch);
        y += row_pitch;
    };
    const auto wifi = wifi_summary();
    row(Import,
        settings.language == i18n::Language::English
            ? "Wi-Fi & Transfer & File Explorer"
            : (std::string(tr("网络与传输")) + " · File Explorer"),
        (wifi.rfind("Wi-Fi", 0) == 0 || wifi.rfind(tr("设备热点"), 0) == 0 ? wifi : "Wi-Fi " + wifi) + " · " +
        (std::time(nullptr) >= provision::clock_floor ? tr("时间已校准") : tr("时间未校准")));
    row(SyncSettings, tr("KOReader 同步"), configured ? server_name(account) + " · " + account.username : tr("未配置"));
    row(ControlsSettings, "Controls & Touch & Vibrate", "AI/Vol · Bottom keys · 3x3 touch · Vibrate");
    const std::string sb_summary = values.fullscreen_reading
        ? "Off (Fullscreen reading)"
        : std::string(values.header_mode == "book" ? "Book" : values.header_mode == "chapter" ? "Chapter" : "No header") +
          " · " + (values.progress_bar == "book" ? "Book bar" : values.progress_bar == "chapter" ? "Chapter bar" : "No bar");
    row(StatusBarSettings, "Header & Footer", sb_summary);
    row(Refresh, tr("阅读"), trf("{font} {size} · 行距 {spacing} · {refresh}刷新",
        {{"font", font_name(values.font)}, {"size", std::to_string(values.font_size_px)},
         {"spacing", compact(values.line_height)}, {"refresh", refresh_name(values)}}));
    row(InputSettings, tr("书库"), trf("{view}视图 · 文件夹{order}",
        {{"view", values.library_view == "grid" ? tr("卡片") : tr("列表")},
         {"order", values.library_folders == "first" ? tr("置顶") : tr("跟随最近")}}));
    const auto sleep = values.sleep_screen == "reading" ? std::string(tr("休眠保留正文")) : values.sleep_screen == "cover"
        ? std::string(tr("休眠显示封面")) : trf("休眠显示{screen}", {{"screen", sleep_name(values)}});
    row(PowerSettings, tr("电源与休眠"), sleep + " · " +
        (values.auto_sleep_minutes ? trf("{minutes} 分钟后休眠", {{"minutes", std::to_string(values.auto_sleep_minutes)}}) : tr("不自动休眠")));
    row(StorageSettings, tr("存储"), measured ? trf("可用 {size}", {{"size", file_size(card_free)}}) : tr("可用空间未知"));
    const auto minor = [&](int id, const std::string& title, const std::string& value, bool bold, int top) {
        const int value_width = std::min(260, text_width(bold ? ui_bold : ui, value, 22));
        const int mid = top + 32;
        text(ui, title, 24, top_for_middle(ui, 24, mid), 24, value.empty() ? 580 : 628 - value_width - 16 - 24, 1, false);
        if (!value.empty()) text(bold ? ui_bold : ui, value, 632 - value_width, top_for_middle(bold ? ui_bold : ui, 22, mid), 22, value_width, bold ? 1 : 3, false);
        text(ui, "›", 642, top_for_middle(ui, 28, mid), 28, 24, 1, false);
        canvas.fill_rect(24, top + 62, 636, 2, 9);
        hits.push_back({24, top, 636, 64, id});
    };
    const bool en_set = settings.language == i18n::Language::English;
    std::string bat_summary = battery_percent ? (std::to_string(*battery_percent) + "%") : "--%";
    if (battery_charging) bat_summary += en_set ? " · Charging" : " · 充电中";
    else if (battery_millivolts > 0) {
        const int h = (battery_millivolts + 5) / 10;
        const int r = h % 100;
        bat_summary += " · " + std::to_string(h / 100) + "." + (r < 10 ? "0" : "") + std::to_string(r) + "V";
    }
    minor(BatterySettings, en_set ? "Battery" : "电池管理", bat_summary, false, y + 4);
    const std::string dl_fonts_summary = settings.fallback_fonts.empty()
        ? "ZH · JA · KO"
        : std::to_string(settings.fallback_fonts.size()) + " fallback active";
    minor(DownloadFontsOpen, "Download Fonts", dl_fonts_summary, false, y + 68);
    const auto offer = update_offer();
    const bool newer = offer == update::Offer::Newer || offer == update::Offer::NewerSchema;
    const auto status = !update_layout_supported ? std::string(tr("需要重装"))
        : update_check.stage != CheckStage::None ? std::string(tr("检查失败"))
        : !update_state.manifest ? std::string(tr("检查更新"))
        : offer == update::Offer::Current || offer == update::Offer::Skipped ? std::string(tr("已是最新"))
        : offer == update::Offer::Development ? std::string(tr("开发构建")) : tr("新版本 ") + update_state.manifest->version;
    minor(UpdateOpen, tr("固件更新"), status, newer && update_check.stage == CheckStage::None, y + 132);
    minor(Help, tr("使用说明"), "", false, y + 196);
    minor(About, tr("关于"), "", false, y + 260);
    if (session.needs_save()) {
        footer_bar(tr("进度尚未保存 · 点此重试"));
        hits.push_back({0, footer_zone, 684, 96, SaveRetry});
    } else footer_bar(cfg.diagnostics.empty() ? notice() : settings_file_problem(cfg.diagnostics) + tr("，请检查后重新打开。"));
}

bool ReaderApp::Impl::save_language(const SettingsSnapshot& snapshot, i18n::Language language, bool onboarding_pending) {
    auto values = snapshot.config.settings;
    values.language = language;
    if (onboarding_pending && !values.onboarding_done) values.onboarding_in_progress = true;
    std::string detail;
    if (store.apply_settings(snapshot, values, false, detail) != StoreStatus::Ok) {
        message = view == View::Onboarding ? tr("语言设置未保存，请检查 TF 卡后重试。") :
            tr("语言设置未保存，请检查 TF 卡后重新打开设置。");
        return false;
    }
    settings.language = values.language;
    settings.onboarding_in_progress = values.onboarding_in_progress;
    clear_library_labels();
    message.clear(); cover_notice.clear();
    return true;
}

void ReaderApp::Impl::draw_language_settings() {
    view = View::LanguageSettings;
    hits.clear(); canvas.clear(); header(tr("语言"), Back, tr("设置"));
    draw_language_choices();
    footer_bar(notice());
}

bool ReaderApp::Impl::save_controls_settings(const ReaderSettings& values) {
    if (!card_available) {
        settings.key_vol_up = values.key_vol_up;
        settings.key_ai = values.key_ai;
        settings.key_vol_down = values.key_vol_down;
        settings.touch_orange = values.touch_orange;
        settings.touch_left = values.touch_left;
        settings.touch_right = values.touch_right;
        settings.touch_zones = values.touch_zones;
        settings.vibrate_enabled = values.vibrate_enabled;
        return true;
    }
    const auto snapshot = store.settings_snapshot();
    auto next = snapshot.config.settings;
    next.key_vol_up = values.key_vol_up;
    next.key_ai = values.key_ai;
    next.key_vol_down = values.key_vol_down;
    next.touch_orange = values.touch_orange;
    next.touch_left = values.touch_left;
    next.touch_right = values.touch_right;
    next.touch_zones = values.touch_zones;
    next.vibrate_enabled = values.vibrate_enabled;
    next.double_tap_action = values.double_tap_action;
    next.double_tap_sensitivity = values.double_tap_sensitivity;
    std::string detail;
    if (store.apply_settings(snapshot, next, false, detail) != StoreStatus::Ok) {
        message = "Could not save control settings.";
        return false;
    }
    settings.key_vol_up = next.key_vol_up;
    settings.key_ai = next.key_ai;
    settings.key_vol_down = next.key_vol_down;
    settings.touch_orange = next.touch_orange;
    settings.touch_left = next.touch_left;
    settings.touch_right = next.touch_right;
    settings.touch_zones = next.touch_zones;
    settings.vibrate_enabled = next.vibrate_enabled;
    settings.double_tap_action = next.double_tap_action;
    settings.double_tap_sensitivity = next.double_tap_sensitivity;
    return true;
}

void ReaderApp::Impl::draw_controls_settings() {
    view = View::ControlsSettings;
    hits.clear();
    canvas.clear();
    header("Controls & Touch", Back, tr("设置"));

    const auto action_label = [](const std::string& a) -> const char* {
        if (a == "prev") return "Prev";
        if (a == "refresh") return "Refresh";
        if (a == "tools") return "Tools";
        if (a == "library") return "Library";
        if (a == "frontlight") return "Frontlight";
        if (a == "none") return "None";
        return "Next";
    };
    const auto dtap_label = [](const std::string& a) -> const char* {
        if (a == "next") return "Back Tap · Next";
        if (a == "prev") return "Back Tap · Prev";
        if (a == "flick_lr") return "Flick · L:Next R:Prev";
        if (a == "flick_rl") return "Flick · L:Prev R:Next";
        if (a == "flick_next") return "Flick · Any -> Next";
        return "None";
    };
    const auto sens_label = [](const std::string& a) -> const char* {
        if (a == "soft") return "Soft";
        if (a == "firm") return "Firm";
        return "Normal";
    };
    const auto key_card = [&](int id, const char* name, const std::string& act, int x, int y, int w, int h) {
        const bool is_tools = act == "tools";
        const bool is_none = act == "none";
        if (is_tools) canvas.fill_rect(x, y, w, h, 13);
        outline(x, y, w, h, 2, 1);
        center_font(ui, name, x, top_for_middle(ui, 18, y + 21), w, 18, 3, false);
        const std::string lbl = std::string(action_label(act)) + " ›";
        center_font(is_none ? ui : ui_bold, lbl, x, top_for_middle(is_none ? ui : ui_bold, 22, y + 50), w, 22, is_none ? 4 : 1, false);
        hits.push_back({x, y, w, h, id});
    };
    const auto ctrl_row = [&](int id, const char* label, const char* val, int y, bool dimmed = false) {
        constexpr int h = 58;
        outline(24, y, 636, h, 2, dimmed ? 8 : 1);
        text(ui, label, 42, top_for_middle(ui, 21, y + h / 2), 21, 300, dimmed ? 5 : 1, false);
        const std::string vstr = std::string(val) + " ›";
        const int vw = text_width(ui_bold, vstr, 20);
        text(ui_bold, vstr, 642 - vw, top_for_middle(ui_bold, 20, y + h / 2), 20, vw + 2, dimmed ? 5 : 1, false);
        if (!dimmed) hits.push_back({24, y, 636, h, id});
    };

    text(ui, "SIDE HARDWARE BUTTONS", 24, 96, 18, 636, 3, false);
    key_card(ControlKeyAi,      "AI (Top)",   settings.key_ai,       24,  122, 204, 74);
    key_card(ControlKeyVolUp,   "Vol+",       settings.key_vol_up,   240, 122, 204, 74);
    key_card(ControlKeyVolDown, "Vol-",       settings.key_vol_down, 456, 122, 204, 74);

    text(ui, "BOTTOM TOUCH KEYS", 24, 210, 18, 636, 3, false);
    key_card(ControlTouchOrange, "Orange Dot", settings.touch_orange, 24,  236, 204, 74);
    key_card(ControlTouchLeft,   "Left Pill",  settings.touch_left,   240, 236, 204, 74);
    key_card(ControlTouchRight,  "Right Pill", settings.touch_right,  456, 236, 204, 74);

    text(ui, "MOTION GESTURE (READING)", 24, 324, 18, 636, 3, false);
    ctrl_row(ControlDoubleTapAction, "Motion Gesture", dtap_label(settings.double_tap_action), 350);
    ctrl_row(ControlDoubleTapSensitivity, "Motion Sensitivity", sens_label(settings.double_tap_sensitivity), 414,
             settings.double_tap_action == "none");

    text(ui, "READING TAP ZONES · TAP ANY CELL TO CHOOSE", 24, 488, 18, 636, 3, false);
    constexpr int gx = 24, gy = 514, gw = 636, gh = 330;
    static constexpr const char* kZoneNames[9] = {
        "TOP-LEFT", "TOP-MID", "TOP-RIGHT",
        "MID-LEFT", "CENTER",  "MID-RIGHT",
        "BOT-LEFT", "BOT-MID", "BOT-RIGHT",
    };
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const int idx = r * 3 + c;
            const int cx = gx + gw * c / 3;
            const int cy = gy + gh * r / 3;
            const int cw = gw * (c + 1) / 3 - gw * c / 3;
            const int ch = gh * (r + 1) / 3 - gh * r / 3;
            const bool fixed_top_mid = (idx == 1);
            const std::string act = fixed_top_mid ? std::string("tools") : settings.touch_zones[static_cast<std::size_t>(idx)];
            const bool is_tools = act == "tools";
            const bool is_none = act == "none";
            if (is_tools) canvas.fill_rect(cx + 2, cy + 2, cw - 3, ch - 3, 13);
            center_font(ui, kZoneNames[idx], cx, top_for_middle(ui, 16, cy + ch / 2 - 18), cw, 16, 4, false);
            const std::string lbl = fixed_top_mid ? std::string("Tools") : (std::string(action_label(act)) + " ›");
            center_font(is_none ? ui : ui_bold, lbl, cx, top_for_middle(is_none ? ui : ui_bold, 23, cy + ch / 2 + 12), cw, 23, is_none ? 4 : 1, false);
            hits.push_back({cx, cy, cw, ch, ControlTouchZone0 + idx});
        }
    }
    for (int i = 1; i < 3; ++i) {
        const int vx = gx + gw * i / 3;
        for (int y = gy + 4; y < gy + gh - 4; y += 12) canvas.fill_rect(vx, y, 1, 6, 8);
        const int hy = gy + gh * i / 3;
        for (int x = gx + 4; x < gx + gw - 4; x += 12) canvas.fill_rect(x, hy, 6, 1, 8);
    }
    outline(gx, gy, gw, gh, 2, 1);

    // Haptic Vibration card
    constexpr int vy = 862, vh = 80;
    outline(24, vy, 636, vh, 2, 1);
    text(ui_bold, "Haptic Vibration", 42, top_for_middle(ui_bold, 23, vy + 26), 23, 440, 1, false);
    text(ui, "Tactile click on button & touch press", 42, top_for_middle(ui, 18, vy + 55), 18, 440, 3, false);
    constexpr int sw_x = 548, sw_y = vy + 16, sw_w = 94, sw_h = 48;
    if (settings.vibrate_enabled) {
        canvas.fill_rect(sw_x, sw_y, sw_w, sw_h, 1);
        center_font(ui_bold, "ON", sw_x, top_for_middle(ui_bold, 20, sw_y + sw_h / 2), sw_w, 20, 15, false);
    } else {
        outline(sw_x, sw_y, sw_w, sw_h, 2, 1);
        center_font(ui_bold, "OFF", sw_x, top_for_middle(ui_bold, 20, sw_y + sw_h / 2), sw_w, 20, 1, false);
    }
    hits.push_back({24, vy, 636, vh, ControlVibrateToggle});

    button(ControlResetDefaults, "Reset Controls to Defaults", 24, 960, 636, 70, false, 23, false);
    if (!message.empty()) footer_bar(message);

    if (controls_dropdown != 0) {
        struct DropOpt { const char* val; const char* lbl; };
        std::vector<DropOpt> opts;
        const char* title = "";
        std::string cur;
        if (controls_dropdown == ControlKeyAi) {
            title = "AI (Top)"; cur = settings.key_ai;
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"frontlight", "Frontlight"}, {"none", "None"}};
        } else if (controls_dropdown == ControlKeyVolUp) {
            title = "Vol+"; cur = settings.key_vol_up;
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"none", "None"}};
        } else if (controls_dropdown == ControlKeyVolDown) {
            title = "Vol-"; cur = settings.key_vol_down;
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"none", "None"}};
        } else if (controls_dropdown == ControlTouchOrange) {
            title = "Orange Dot"; cur = settings.touch_orange;
            opts = {{"refresh", "Refresh"}, {"library", "Library"}, {"tools", "Tools"}, {"next", "Next"}, {"prev", "Prev"}, {"none", "None"}};
        } else if (controls_dropdown == ControlTouchLeft) {
            title = "Left Pill"; cur = settings.touch_left;
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"none", "None"}};
        } else if (controls_dropdown == ControlTouchRight) {
            title = "Right Pill"; cur = settings.touch_right;
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"none", "None"}};
        } else if (controls_dropdown == ControlDoubleTapAction) {
            title = "Motion Gesture (Reading)"; cur = settings.double_tap_action;
            opts = {
                {"none", "None (Off)"},
                {"next", "Back Double-Tap · Next"},
                {"prev", "Back Double-Tap · Prev"},
                {"flick_lr", "Wrist Flick · L:Next / R:Prev"},
                {"flick_rl", "Wrist Flick · L:Prev / R:Next"},
                {"flick_next", "Wrist Flick · Any -> Next"},
            };
        } else if (controls_dropdown == ControlDoubleTapSensitivity) {
            title = "Motion Sensitivity"; cur = settings.double_tap_sensitivity;
            opts = {{"soft", "Soft (Light)"}, {"normal", "Normal (Default)"}, {"firm", "Firm (Strong)"}};
        } else if (controls_dropdown >= ControlTouchZone0 && controls_dropdown <= ControlTouchZone8 && controls_dropdown != ControlTouchZone1) {
            const int idx = controls_dropdown - ControlTouchZone0;
            title = kZoneNames[idx];
            cur = settings.touch_zones[static_cast<std::size_t>(idx)];
            opts = {{"next", "Next"}, {"prev", "Prev"}, {"refresh", "Refresh"}, {"tools", "Tools"}, {"none", "None"}};
        }
        if (!opts.empty()) {
            hits.clear();
            constexpr int mx = 62, mw = 560, hdr_h = 74, opt_h = 72, pad_b = 14;
            const int mh = hdr_h + static_cast<int>(opts.size()) * opt_h + pad_b;
            const int my = std::max(120, (1216 - mh) / 2);
            canvas.fill_rect(mx, my, mw, mh, 15);
            outline(mx, my, mw, mh, 3, 1);
            text(ui_bold, title, mx + 24, top_for_middle(ui_bold, 25, my + hdr_h / 2), 25, mw - 96, 1, false);
            const int xcx = mx + mw - 36, xcy = my + hdr_h / 2;
            canvas.line(xcx - 9, xcy - 9, xcx + 9, xcy + 9, 1, 2);
            canvas.line(xcx - 9, xcy + 9, xcx + 9, xcy - 9, 1, 2);
            hits.push_back({mx + mw - 72, my, 72, hdr_h, ControlsDropdownClose});
            canvas.fill_rect(mx, my + hdr_h - 2, mw, 2, 1);
            int oy = my + hdr_h;
            for (std::size_t i = 0; i < opts.size(); ++i) {
                const bool active = cur == opts[i].val;
                if (active) canvas.fill_rect(mx + 12, oy + 6, mw - 24, opt_h - 12, 1);
                text(active ? ui_bold : ui, opts[i].lbl, mx + 28,
                     top_for_middle(active ? ui_bold : ui, 23, oy + opt_h / 2),
                     23, mw - 96, active ? 15 : 1, false);
                if (active) {
                    const int ckx = mx + mw - 42, cky = oy + opt_h / 2;
                    canvas.line(ckx - 8, cky, ckx - 2, cky + 6, 15, 3);
                    canvas.line(ckx - 2, cky + 6, ckx + 10, cky - 7, 15, 3);
                }
                if (!active && i + 1 < opts.size()) canvas.fill_rect(mx + 20, oy + opt_h - 1, mw - 40, 1, 9);
                hits.push_back({mx, oy, mw, opt_h, ControlsDropdownOptionBase + static_cast<int>(i)});
                oy += opt_h;
            }
            hits.push_back({0, 0, 684, my, ControlsDropdownClose});
            hits.push_back({0, my + mh, 684, 1216 - (my + mh), ControlsDropdownClose});
            hits.push_back({0, my, mx, mh, ControlsDropdownClose});
            hits.push_back({mx + mw, my, 684 - (mx + mw), mh, ControlsDropdownClose});
        }
    }
}

bool ReaderApp::Impl::save_status_bar_settings(const ReaderSettings& values) {
    const auto apply_mem = [&] {
        settings.fullscreen_reading = values.fullscreen_reading;
        settings.header_mode = values.header_mode;
        settings.header_clock = values.header_clock;
        settings.footer_position = values.footer_position;
        settings.footer_battery = values.footer_battery;
        settings.progress_bar = values.progress_bar;
        settings.progress_bar_thickness = values.progress_bar_thickness;
        clear_body_cache();
        clear_prefetch();
        clear_page_history();
        reset_pages();
    };
    if (!card_available) {
        apply_mem();
        return true;
    }
    const auto snapshot = store.settings_snapshot();
    auto next = snapshot.config.settings;
    next.fullscreen_reading = values.fullscreen_reading;
    next.header_mode = values.header_mode;
    next.header_clock = values.header_clock;
    next.footer_position = values.footer_position;
    next.footer_battery = values.footer_battery;
    next.progress_bar = values.progress_bar;
    next.progress_bar_thickness = values.progress_bar_thickness;
    std::string detail;
    if (store.apply_settings(snapshot, next, false, detail) != StoreStatus::Ok) {
        message = "Could not save header & footer settings.";
        return false;
    }
    apply_mem();
    return true;
}

void ReaderApp::Impl::draw_status_bar_settings() {
    view = View::StatusBarSettings;
    hits.clear();
    canvas.clear();
    header("Header & Footer", Back, tr("设置"));

    const auto header_label = [](const std::string& v) -> const char* {
        if (v == "book") return "Book title";
        if (v == "chapter") return "Chapter title";
        return "Off";
    };
    const auto clock_label = [](const std::string& v) -> const char* {
        if (v == "right") return "Right";
        if (v == "left") return "Left";
        return "Off";
    };
    const auto footer_pos_label = [](const std::string& v) -> const char* {
        if (v == "pages_percent") return "Pages & %";
        if (v == "pages") return "Pages";
        if (v == "percent") return "Percent";
        if (v == "chapters") return "Chapters";
        if (v == "chapter_name") return "Chapter title";
        return "Off";
    };
    const auto footer_bat_label = [](const std::string& v) -> const char* {
        if (v == "both") return "Icon & %";
        if (v == "icon") return "Icon only";
        if (v == "percent") return "Percent only";
        if (v == "clock") return "Clock";
        return "Off";
    };
    const auto bar_label = [](const std::string& v) -> const char* {
        if (v == "book") return "Book progress";
        if (v == "chapter") return "Chapter progress";
        return "Off";
    };
    const auto thick_label = [](const std::string& v) -> const char* {
        if (v == "thin") return "Thin (3 px)";
        if (v == "thick") return "Thick (10 px)";
        return "Normal (6 px)";
    };

    const auto sb_row = [&](int id, const char* label, const char* value, int y) {
        const int mid = y + 36;
        text(ui, label, 24, top_for_middle(ui, 24, mid), 24, 340, 1, false);
        const std::string shown = std::string(value) + " ›";
        const int vw = std::min(280, text_width(ui_bold, shown, 22));
        text(ui_bold, shown, 660 - vw, top_for_middle(ui_bold, 22, mid), 22, vw + 2, 1, false);
        canvas.fill_rect(24, y + 70, 636, 2, 9);
        hits.push_back({24, y, 636, 72, id});
    };

    int y = 96;
    sb_row(StatusBarReadingToggle,    "Reading header & footer", settings.fullscreen_reading ? "Off (Fullscreen)" : "On", y); y += 72;
    sb_row(StatusBarHeaderMode,       "Header title",            header_label(settings.header_mode), y); y += 72;
    sb_row(StatusBarHeaderClock,      "Header clock",            clock_label(settings.header_clock), y); y += 72;
    sb_row(StatusBarFooterPosition,   "Footer progress",         footer_pos_label(settings.footer_position), y); y += 72;
    sb_row(StatusBarFooterBattery,    "Footer right",            footer_bat_label(settings.footer_battery), y); y += 72;
    sb_row(StatusBarProgressBar,      "Progress bar",            bar_label(settings.progress_bar), y); y += 72;
    sb_row(StatusBarProgressThickness,"Progress bar thickness",  thick_label(settings.progress_bar_thickness), y); y += 72;

    // Live Reading Preview Box
    text(ui, "LIVE READING PREVIEW", 24, 622, 19, 636, 3, false);
    const int px = 24, py = 652, pw = 636, ph = 326;
    outline(px, py, pw, ph, 2, 1);

    if (settings.fullscreen_reading) {
        text("A light rain began outside that morning.", px + 24, py + 40, 24, pw - 48, 1);
        text("She moved her chair to the window and",    px + 24, py + 82, 24, pw - 48, 1);
        text("opened her half-read book. Fullscreen",    px + 24, py + 124, 24, pw - 48, 1);
        text("mode hides header, footer & progress bar.", px + 24, py + 166, 24, pw - 48, 3);
    } else {
        // Preview Header
        int body_y = py + 18;
        if (settings.header_mode != "none" || settings.header_clock != "none") {
            const std::string clock_str = "14:30";
            const int cw = text_width(clock_str, 20);
            const int hy = top_for_middle(ui, 20, py + 17);
            int title_left = px + 20, title_right = px + pw - 20;
            if (settings.header_clock == "left") {
                text(clock_str, px + 20, hy, 20, cw, 2);
                title_left += cw + 16;
            } else if (settings.header_clock == "right") {
                text(clock_str, px + pw - 20 - cw, hy, 20, cw, 2);
                title_right -= cw + 16;
            }
            if (settings.header_mode != "none" && title_right > title_left) {
                const char* title = settings.header_mode == "book" ? "The Quiet Window" : "Chapter 4: Rain";
                text(title, title_left, hy, 20, title_right - title_left, 2);
            }
            canvas.line(px + 16, py + 34, px + pw - 17, py + 34, 12, 1);
            body_y = py + 46;
        }
        // Sample reading lines
        text("A light rain began outside that morning.", px + 24, body_y,       24, pw - 48, 0);
        text("She moved her chair to the window and",    px + 24, body_y + 40,  24, pw - 48, 0);
        text("opened her half-read book.",               px + 24, body_y + 80,  24, pw - 48, 0);

        // Preview Footer (snugly above progress bar)
        const int bar_h = settings.progress_bar_thickness == "thin" ? 3 : settings.progress_bar_thickness == "thick" ? 10 : 6;
        const int bar_y = py + ph - bar_h - 6;
        const int footer_mid_y = settings.progress_bar != "none" ? (bar_y - 16) : (py + ph - 20);
        const int fy = top_for_middle(ui, 22, footer_mid_y);
        std::string pos_str;
        if (settings.footer_position == "pages_percent") pos_str = "128 / 200 · 64%";
        else if (settings.footer_position == "pages") pos_str = "128 / 200";
        else if (settings.footer_position == "percent") pos_str = "64%";
        else if (settings.footer_position == "chapters") pos_str = "Ch 4 / 10";
        else if (settings.footer_position == "chapter_name") pos_str = "Chapter 4: Rain";
        if (!pos_str.empty()) text(pos_str, px + 20, fy, 22, 340, 2);

        if (settings.footer_battery == "clock") {
            const int cw = text_width("14:30", 22);
            text("14:30", px + pw - 20 - cw, fy, 22, cw, 2);
        } else if (settings.footer_battery == "percent") {
            const int bw = text_width("84%", 22);
            text("84%", px + pw - 20 - bw, fy, 22, bw, 2);
        } else if (settings.footer_battery == "icon") {
            const auto saved_pct = battery_percent;
            const auto saved_chg = battery_charging;
            battery_percent = 84; battery_charging = false;
            draw_battery_icon(px + pw - 38, footer_mid_y);
            battery_percent = saved_pct; battery_charging = saved_chg;
        } else if (settings.footer_battery == "both") {
            const int bw = text_width("84%", 22);
            text("84%", px + pw - 64 - bw, fy, 22, bw, 2);
            const auto saved_pct = battery_percent;
            const auto saved_chg = battery_charging;
            battery_percent = 84; battery_charging = false;
            draw_battery_icon(px + pw - 38, footer_mid_y);
            battery_percent = saved_pct; battery_charging = saved_chg;
        }

        // Preview Progress Bar (at the very bottom of the frame)
        if (settings.progress_bar != "none") {
            const double frac = settings.progress_bar == "chapter" ? 0.42 : 0.64;
            draw_progress_bar(px + 12, bar_y, pw - 24, bar_h, frac);
        }
    }

    button(StatusBarResetDefaults, "Reset to Defaults", 24, 1004, 636, 76, false, 24, false);
    if (!message.empty()) footer_bar(message);

    if (status_bar_dropdown != 0) {
        struct DropOpt { const char* val; const char* lbl; };
        std::vector<DropOpt> opts;
        const char* title = "";
        std::string cur;
        if (status_bar_dropdown == StatusBarHeaderMode) {
            title = "Header title"; cur = settings.header_mode;
            opts = {{"chapter", "Chapter title"}, {"book", "Book title"}, {"none", "Off"}};
        } else if (status_bar_dropdown == StatusBarHeaderClock) {
            title = "Header clock"; cur = settings.header_clock;
            opts = {{"right", "Right"}, {"left", "Left"}, {"none", "Off"}};
        } else if (status_bar_dropdown == StatusBarFooterPosition) {
            title = "Footer progress"; cur = settings.footer_position;
            opts = {{"pages_percent", "Pages & %"}, {"pages", "Pages"}, {"percent", "Percent"},
                    {"chapters", "Chapters"}, {"chapter_name", "Chapter title"}, {"none", "Off"}};
        } else if (status_bar_dropdown == StatusBarFooterBattery) {
            title = "Footer right"; cur = settings.footer_battery;
            opts = {{"both", "Icon & %"}, {"icon", "Icon only"}, {"percent", "Percent only"},
                    {"clock", "Clock"}, {"none", "Off"}};
        } else if (status_bar_dropdown == StatusBarProgressBar) {
            title = "Progress bar"; cur = settings.progress_bar;
            opts = {{"book", "Book progress"}, {"chapter", "Chapter progress"}, {"none", "Off"}};
        } else if (status_bar_dropdown == StatusBarProgressThickness) {
            title = "Progress bar thickness"; cur = settings.progress_bar_thickness;
            opts = {{"thin", "Thin (3 px)"}, {"normal", "Normal (6 px)"}, {"thick", "Thick (10 px)"}};
        }
        if (!opts.empty()) {
            hits.clear();
            constexpr int mx = 62, mw = 560, hdr_h = 74, opt_h = 72, pad_b = 14;
            const int mh = hdr_h + static_cast<int>(opts.size()) * opt_h + pad_b;
            const int my = std::max(120, (1216 - mh) / 2);
            canvas.fill_rect(mx, my, mw, mh, 15);
            outline(mx, my, mw, mh, 3, 1);
            text(ui_bold, title, mx + 24, top_for_middle(ui_bold, 25, my + hdr_h / 2), 25, mw - 96, 1, false);
            // Vector close 'X'
            const int xcx = mx + mw - 36, xcy = my + hdr_h / 2;
            canvas.line(xcx - 9, xcy - 9, xcx + 9, xcy + 9, 1, 2);
            canvas.line(xcx - 9, xcy + 9, xcx + 9, xcy - 9, 1, 2);
            hits.push_back({mx + mw - 72, my, 72, hdr_h, StatusBarDropdownClose});
            canvas.fill_rect(mx, my + hdr_h - 2, mw, 2, 1);
            int oy = my + hdr_h;
            for (std::size_t i = 0; i < opts.size(); ++i) {
                const bool active = cur == opts[i].val;
                if (active) canvas.fill_rect(mx + 12, oy + 6, mw - 24, opt_h - 12, 1);
                text(active ? ui_bold : ui, opts[i].lbl, mx + 28,
                     top_for_middle(active ? ui_bold : ui, 23, oy + opt_h / 2),
                     23, mw - 96, active ? 15 : 1, false);
                if (active) {
                    const int ckx = mx + mw - 42, cky = oy + opt_h / 2;
                    canvas.line(ckx - 8, cky, ckx - 2, cky + 6, 15, 3);
                    canvas.line(ckx - 2, cky + 6, ckx + 10, cky - 7, 15, 3);
                }
                if (!active && i + 1 < opts.size()) canvas.fill_rect(mx + 20, oy + opt_h - 1, mw - 40, 1, 9);
                hits.push_back({mx, oy, mw, opt_h, StatusBarDropdownOptionBase + static_cast<int>(i)});
                oy += opt_h;
            }
            hits.push_back({0, 0, 684, my, StatusBarDropdownClose});
            hits.push_back({0, my + mh, 684, 1216 - (my + mh), StatusBarDropdownClose});
            hits.push_back({0, my, mx, mh, StatusBarDropdownClose});
            hits.push_back({mx + mw, my, 684 - (mx + mw), mh, StatusBarDropdownClose});
        }
    }
}

void ReaderApp::Impl::draw_help_demo() {
    const bool full = help_page == 3;
    if (full) {
        constexpr int dx = 24, dy = 96, dw = 636, dh = 1014;
        help_regions(dx, dy, dw, dh);
        const int col_w = dw / 3;
        const auto tools_ink = help_zone == HelpTools ? 15 : 1;
        const auto next_ink = (help_zone == HelpNext || help_zone == HelpPrevious) ? 15 : 1;
        center_font(ui_bold, "Toolbar", dx + col_w, dy + 148, col_w, 25, tools_ink, false);
        center_font(ui_bold, "Next", dx, dy + 148, col_w, 24, next_ink, false);
        center_font(ui_bold, "Next", dx + 2 * col_w, dy + 148, col_w, 24, next_ink, false);
        center_font(ui_bold, "Next page", dx, dy + 420, dw, 26, next_ink, false);

        canvas.fill_rect(dx + 24, dy + 540, dw - 48, 178, 15);
        outline(dx + 24, dy + 540, dw - 48, 178, 2, 1);
        center_font(ui_bold, "Interactive Demo · Safe to tap", dx + 36, dy + 564, dw - 72, 23, 1, false);
        center_font(ui, "Top-center opens tools · other zones turn page", dx + 36, dy + 612, dw - 72, 20, 3, false);
        center_font(ui, "Customize in Settings > Controls & Touch", dx + 36, dy + 658, dw - 72, 20, 3, false);

        const int foot_y = dy + dh * footer_top / 1216;
        const int dev_x = dx + dw * reading_footer::device_left / 684;
        const char* positions[] = {tr("第 12 / 340 页"), "3.53%", tr("第 2 / 10 章"), tr("第一章 从一页开始"), ""};
        text(ui, positions[help_position], dx + 18, top_for_middle(ui, 22, foot_y + (dy + dh - foot_y) / 2),
             22, dev_x - dx - 28, help_zone == HelpPosition ? 15 : 1, false);
        const char* devices[] = {"84%", "12:00", ""};
        center_font(ui, devices[help_device], dev_x, top_for_middle(ui, 22, foot_y + (dy + dh - foot_y) / 2),
                    dx + dw - dev_x, 22, help_zone == HelpDevice ? 15 : 1, false);
        footer_bar("", help_page, kHelpPages.size());
        return;
    }
    // Metalio E-Ink 4 Plus hardware bezel + screen diagram
    constexpr int bx = 24, by = 248, bw = 278, bh = 516;
    outline(bx, by, bw, bh, 2, 1);
    help_regions(bx + 14, by + 16, bw - 28, 438);
    // Right-side hardware buttons: AI (top), Vol+/Vol- (middle rocker), Power (bottom)
    const bool hl_ai = help_key == HelpKey2;
    const bool hl_vol = help_key == HelpKey1;
    const bool hl_bot = help_key == HelpKey3;
    canvas.fill_rect(bx + bw, by + 76, 8, 46, hl_ai ? 1 : 9);
    outline(bx + bw, by + 76, 8, 46, 1, 1);
    canvas.fill_rect(bx + bw, by + 150, 8, 108, hl_vol ? 1 : 9);
    outline(bx + bw, by + 150, 8, 108, 1, 1);
    canvas.fill_rect(bx + bw, by + 286, 8, 40, hl_ai ? 1 : 9);
    outline(bx + bw, by + 286, 8, 40, 1, 1);
    // Bottom chin capacitive touch keys: Orange Dot (left), Left Pill & Right Pill (right)
    const int chin_y = by + 484;
    for (int dy = -12; dy <= 12; ++dy) {
        for (int dx = -12; dx <= 12; ++dx) {
            const int r2 = dx * dx + dy * dy;
            if (r2 <= 144 && (hl_bot || r2 >= 100)) canvas.pixel(bx + 36 + dx, chin_y + dy, 1);
        }
    }
    if (hl_bot) {
        canvas.fill_rect(bx + 144, chin_y - 9, 52, 18, 1);
        canvas.fill_rect(bx + 206, chin_y - 9, 52, 18, 1);
    } else {
        canvas.fill_rect(bx + 144, chin_y - 9, 52, 18, 12);
        canvas.fill_rect(bx + 206, chin_y - 9, 52, 18, 12);
        outline(bx + 144, chin_y - 9, 52, 18, 2, 1);
        outline(bx + 206, chin_y - 9, 52, 18, 2, 1);
    }

    const char* labels[] = {"Top-center: Open tools", "Other 8 zones: Next page", "Swipe L/R: Prev / Next", "Footer left: Progress", "Footer right: Status"};
    const int ids[] = {HelpTools, HelpNext, HelpPrevious, HelpPosition, HelpDevice};
    for (int i = 0; i < 5; ++i) {
        const int id = ids[i], y = 268 + i * 94;
        const bool active = help_zone == id;
        if (active) canvas.fill_rect(330, y, 330, 72, 1);
        text(active ? ui_bold : ui, labels[i], 344, top_for_middle(active ? ui_bold : ui, 23, y + 36), 23, 304, active ? 15 : 1, false);
        hits.push_back({330, y, 330, 88, id});
    }
    text(ui, "Metalio E-Ink 4 Plus · Tap diagram, row or key group", 24, 782, 19, 636, 3, false);
    const char* key_labels[] = {"Vol+ / Vol-", "AI & Power", "Bottom Keys"};
    for (int i = 0; i < 3; ++i) {
        const int x = 24 + i * 212;
        const bool selected = help_key == HelpKey1 + i;
        if (selected) canvas.fill_rect(x, 822, 212, 72, 1);
        center_font(selected ? ui_bold : ui, key_labels[i], x, top_for_middle(selected ? ui_bold : ui, 22, 858), 212, 22, selected ? 15 : 1, false);
        hits.push_back({x, 822, 212, 72, HelpKey1 + i});
    }
    outline(24, 822, 636, 72, 2, 1);
    canvas.fill_rect(236, 822, 2, 72, 1);
    canvas.fill_rect(448, 822, 2, 72, 1);
    const char* description = help_key == HelpKey2
        ? "Top-right AI key: Full Refresh (customizable incl. Frontlight toggle). Bottom-right Power: short press Sleep/Wake, long press Shut down."
        : help_key == HelpKey1
        ? "Right-side rocker: Vol+ (upper) Previous page, Vol- (lower) Next page; also turns pages in lists."
        : "Bottom chin touch keys: Orange Dot (Refresh / Library), Left Pill (Prev), Right Pill (Next). All customizable with Vibrate.";
    const int desc_h = wrapped(description, 24, 910, 636, 21);
    title_lines("Customize AI, Vol+/Vol-, Orange Dot, Pills, 3x3 touch & Vibrate in Settings > Controls & Touch.",
                24, 910 + desc_h + 12, 636, 19, false, 2, 3);
    footer_bar("", help_page, kHelpPages.size());
}

void ReaderApp::Impl::begin_storage(bool clear_cache) {
    abandon_content();
    if (counting_job) counting_job->cancel();
    counting_session.reset(); font_scan.reset();
    clear_prefetch();
    if (clear_cache) {
        release_author_fonts();
        invalidate_library_metadata(); clear_library_labels(); dictionary_session.reset();
        custom_prepare_finished = false; custom_prepare_attempts = 0; custom_sleep_image.reset();
    }
    storage_usage = {};
    storage_usage.roots = settings.library_roots;
    message.clear();
    ContentJob::Request request;
    request.kind = clear_cache ? ContentJob::Kind::ClearCache : ContentJob::Kind::StorageScan;
    request.root = root; request.generation = foreground_generation;
    pending_content = std::move(request);
    draw_storage();
    loading(clear_cache ? tr("正在清理缓存…") : tr("正在统计存储空间…"));
}

void ReaderApp::Impl::draw_storage() {
    view = View::StorageSettings;
    hits.clear(); canvas.clear(); header(tr("存储"), Back, tr("设置"));
    const auto& roots = storage_usage.roots;
    const auto size = [this](const std::optional<std::uint64_t> &bytes) { return bytes ? file_size(*bytes) : std::string(tr("未知")); };
    auto info_line = [&](const char* lbl, const std::string& val, int ry, bool bold_val, bool rule) {
        const int mid = ry + 37;
        text(ui, lbl, 42, top_for_middle(ui, 22, mid), 22, 320, 1, false);
        auto& vf = bold_val ? ui_bold : ui;
        const int vw = std::min(text_width(vf, val, 22), 280);
        text(vf, val, 642 - vw, top_for_middle(vf, 22, mid), 22, vw + 2, bold_val ? 1 : 3, false);
        if (rule) canvas.fill_rect(42, ry + 72, 600, 2, 9);
    };
    text(ui, tr("TF 卡"), 24, 98, 19, 636, 3, false);
    outline(24, 130, 636, 222, 2, 1);
    info_line(tr("书籍原文件"), size(storage_usage.books), 130, false, true);
    info_line(tr("缓存（可重建）"), size(storage_usage.cache), 204, false, true);
    info_line(tr("可用空间"), size(storage_usage.available), 278, true, false);

    text(ui, tr("文件位置"), 24, 376, 19, 636, 3, false);
    outline(24, 408, 636, 296, 2, 1);
    info_line(tr("书籍与文章"), roots.size() == 1 ? roots.front() + "/" : tr("多个目录（见设置文件）"), 408, false, true);
    info_line(tr("自行添加的字体"), "Fonts/", 482, false, true);
    info_line(tr("设备设置"), "MetaPage/settings.toml", 556, false, true);
    info_line(tr("阅读进度"), "MetaPage/books/", 630, false, false);

    const std::string notes[] = {notice().empty() ? tr("文章可放扫描目录下的 Articles/；保留 MetaPage/。") : message,
        tr("保留书籍、设置和阅读进度。"), tr("清理后首次开书或查词可能较慢。")};
    int note_top = 736;
    for (const auto& value : notes) note_top += std::max(34, wrapped(value, 24, note_top, 636, 21, true, 3)) + 8;
    button(ClearCache, tr("清理全部缓存"), 24, 1080, 636, 82, false, 24, false);
}

}
