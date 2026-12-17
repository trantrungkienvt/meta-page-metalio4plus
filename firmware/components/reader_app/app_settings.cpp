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
    canvas.fill_rect(0, 500, 684, 716, 15);
    canvas.line(0, 500, 683, 500, 1, 2);
    text(tr("预览 · 尚未应用"), 36, 514, 24, 350, 3);
    const auto label = font_name(draft.font);
    const auto width = std::min(220, text_width(label, 24));
    text(label, 648 - width, 514, 24, width, 3);
    canvas.line(0, 550, 683, 550, 1, 2);
    text(tr("选择字体"), 36, 576, 32, 350, 1, true);
    const auto count = trf("共 {count} 款", {{"count", std::to_string(fonts.size())}});
    text(count, 648 - text_width(count, 24), 582, 24, 220);
    const auto pages = std::max<std::size_t>(1, (fonts.size() + fonts_per_screen - 1) / fonts_per_screen);
    font_picker_page = std::min(font_picker_page, pages - 1);
    for (std::size_t row = 0; row < fonts_per_screen; ++row) {
        const auto index = font_picker_page * fonts_per_screen + row;
        if (index >= fonts.size()) break;
        const int y = 624 + static_cast<int>(row) * 90;
        const auto& path = fonts[index];
        const bool current = path == edit_snapshot.config.settings.font;
        auto name = font_name(path);
        if (name != basename(path)) {
            if (path.find("-Light.") != std::string::npos) name += tr(" · 细");
            else if (path.find("-Medium.") != std::string::npos) name += tr(" · 中粗");
            else if (path.find("-Bold.") != std::string::npos) name += tr(" · 粗");
        }
        file_choice(FontEntryBase + static_cast<int>(index), name, "", y, path == draft.font, current ? tr("当前使用") : nullptr);
    }
    constexpr int pagination_top = 1008, pagination_height = 88, page_number_size = 24;
    const int page_number_top = top_for_middle(ui, page_number_size, pagination_top + pagination_height / 2);
    if (font_picker_page) button(Prev, tr("上一页"), 36, pagination_top, 216, pagination_height);
    else disabled_button(tr("上一页"), 36, pagination_top, 216, pagination_height);
    center(std::to_string(font_picker_page + 1) + " / " + std::to_string(pages), 252, page_number_top, 180, page_number_size);
    if (font_picker_page + 1 < pages) button(Next, tr("下一页"), 432, pagination_top, 216, pagination_height);
    else disabled_button(tr("下一页"), 432, pagination_top, 216, pagination_height);
    button(FontCancel, tr("取消"), 24, 1104, 312, 96);
    if (!unavailable) button(FontAccept, tr("选用此字体"), 348, 1104, 312, 96, true);
    else disabled_button(tr("选用此字体"), 348, 1104, 312, 96);
}

void ReaderApp::Impl::font_picker_control(int id) {
    if (id == FontCancel || id == Back) cancel_font_picker();
    else if (id == FontAccept) {
        if (font_fallback || weight_unavailable) return;
        font_picker_open = false;
        draw_typography();
    } else if (id == Prev || id == Next) {
        const auto pages = (fonts.size() + fonts_per_screen - 1) / fonts_per_screen;
        if (id == Prev && font_picker_page) --font_picker_page;
        else if (id == Next && font_picker_page + 1 < pages) ++font_picker_page;
        else return;
        hits.clear();
        draw_font_picker();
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
        text(typography_preview_failed ? tr("排版预览无法准备") : tr("排版预览尚未就绪"), 36, 96, 28);
    } else if (!prepare_images && !preview.images.empty()) {
        text(tr("预览暂不可用"), 36, 96, 28);
    } else if (async_content && !image_prepared && preview.error.empty() && !preview.images.empty()) {
        begin_image(start, preview, true);
        text(tr("正在准备图片…"), 36, 300, 26, 400, 3);
        button(Dismiss, tr("取消"), 262, 368, 160, 64, false, 24);
        loading_cancel = hits.back();
    } else {
        if (!preview.error.empty() || !draw_page_content(preview, spec, false, &fonts_for(source)))
            text(tr("预览暂不可用"), 36, 96, 28);
        else if (!draft.fullscreen_reading) {
            const bool saved_fs = settings.fullscreen_reading;
            settings.fullscreen_reading = false;
            draw_reading_header_bar();
            settings.fullscreen_reading = saved_fs;
        }
    }
    const int panel_top = font_picker_open ? 500 : typography_strip_top();
    for (const auto& line : preview.lines)
        if (line.top < panel_top && line.bottom > panel_top) canvas.fill_rect(0, line.top, 684, panel_top - line.top, 15);
    if (font_picker_open) {
        if (font_fallback || weight_unavailable) {
            int clear_top = 430;
            for (const auto& line : preview.lines)
                if (line.top < clear_top && line.bottom > 430) clear_top = line.top;
            canvas.fill_rect(0, clear_top, 684, 500 - clear_top, 15);
            note(font_fallback ? tr("所选字体不可用，预览使用替代字体。") : tr(kWeightUnavailableNotice), 446);
        }
        draw_font_picker();
        return;
    }
    const bool changed = typography_changed();
    const bool txt = txt_name(book_path);
    canvas.fill_rect(0, panel_top, 684, 1216 - panel_top, 15);
    tabs(typography_tabs_top(), Typography);
    canvas.fill_rect(24, panel_top + 5, 636, 44, 15);
    const int strip_text_top = top_for_middle(ui, 24, panel_top + panel_strip / 2);
    text(changed ? tr("预览 · 尚未应用") : tr("当前排版 · 此书"), 36, strip_text_top, 24, 340, 3);
    constexpr int defaults_left = 420, defaults_width = 96;
    text(tr("恢复默认"), defaults_left, strip_text_top, 24, defaults_width);
    hits.insert(hits.begin(), {defaults_left - 20, panel_top, defaults_width + 40, panel_strip, Defaults});
    text(changed ? tr("放弃修改") : tr("收起"), changed ? 540 : 600, strip_text_top, 24, 120);

    const int style_top = typography_style_top();
    if (txt) {
        panel_choice_card(TxtKeepLineBreaks, tr("保留换行"), panel_card_left, style_top, !draft.txt_reflow);
        panel_choice_card(TxtReflowParagraphs, tr("重排段落"), panel_card_right, style_top, draft.txt_reflow);
    } else {
        panel_choice_card(EpubLayoutOriginal, tr("原书排版"), panel_card_left, style_top, draft.original_epub);
        panel_choice_card(EpubLayoutUnified, tr("统一排版"), panel_card_right, style_top, !draft.original_epub);
    }

    constexpr int card_width = panel_card_width, zone_width = 64;
    const int card_height = typography_card_height;
    const auto card_text = [&](int x, int y, const std::string& label, const std::string& value, int width) {
        text(label, x + 20, top_for_middle(ui, 24, y + 28), 24, width, 3);
        text(value, x + 20, top_for_middle(ui, 28, y + 60), 28, width, 1, true);
    };
    const auto zone_divider = [&](int x, int y) { canvas.fill_rect(x, y, 2, card_height, 1); };
    const auto stepper_card = [&](int x, int y, const std::string& label, const std::string& value,
                                  int less_id, int more_id, bool can_less, bool can_more) {
        outline(x, y, card_width, card_height, 2);
        card_text(x, y, label, value, card_width - 2 * zone_width - 28);
        const int less_x = x + card_width - 2 * zone_width, more_x = x + card_width - zone_width;
        zone_divider(less_x, y);
        zone_divider(more_x, y);
        const int glyph_top = top_for_middle(ui, 40, y + card_height / 2);
        center("−", less_x, glyph_top, zone_width, 40, can_less ? 1 : 5);
        center("+", more_x, glyph_top, zone_width, 40, can_more ? 1 : 5);
        if (can_less) hits.push_back({less_x, y, zone_width, card_height, less_id});
        if (can_more) hits.push_back({more_x, y, zone_width, card_height, more_id});
    };
    const auto toggle_card = [&](int x, int y, int width, int id, const char* label, const char* value) {
        outline(x, y, width, card_height, 2);
        if (width == card_width) {
            const std::string hint = tr("点按切换");
            const int hint_width = text_width(hint, 20);
            card_text(x, y, label, value, width - hint_width - 56);
            text(hint, x + width - 20 - hint_width, top_for_middle(ui, 20, y + card_height / 2), 20, hint_width, 3);
        } else {
            center(label, x + 8, top_for_middle(ui, 24, y + 28), width - 16, 24, 3);
            center(value, x + 8, top_for_middle(ui, 26, y + 60), width - 16, 26, 1, true);
        }
        hits.push_back({x, y, width, card_height, id});
    };
    const bool lightest_weight = draft.font_weight == (light_available(draft) ? "light" : "regular");
    const auto size_card = [&](int x, int y) {
        stepper_card(x, y, tr("字号"), std::to_string(draft.font_size_px) + " px", FontSizeLess, FontSizeMore,
                     draft.font_size_px > 28, draft.font_size_px < 56);
    };
    const auto margin_card = [&](int x, int y) {
        stepper_card(x, y, tr("页边距"), std::to_string(draft.margin_x_px) + " px", MarginLess, MarginMore,
                     draft.margin_x_px > 0, draft.margin_x_px < 52);
    };
    constexpr int left = panel_card_left, right = panel_card_right;
    const int pitch = typography_card_pitch;
    const int row = typography_cards_top();
    panel_navigation_card(FontChoice, tr("字体"), font_name(draft.font), left, row, card_width);
    size_card(right, row);
    const auto bars_label = draft.fullscreen_reading ? "Off" : "On";
    if (spec.original_epub) {
        margin_card(left, row + pitch);
        toggle_card(right, row + pitch, card_width, FullscreenToggle, "Header & Footer", bars_label);
        const int adjustment = std::clamp(draft.original_weight_adjustment, -1, 3);
        const char* orig_weight_label =
            adjustment < 0 ? tr("稍细") :
            adjustment == 0 ? tr("按原书") :
            adjustment == 1 ? tr("稍粗") :
            adjustment == 2 ? (settings.language == i18n::Language::English ? "Bold" : "更粗") :
                              (settings.language == i18n::Language::English ? "Heavy" : "特粗");
        stepper_card(left, row + 2 * pitch, tr("字重"),
                     orig_weight_label,
                     OriginalWeightLess, OriginalWeightMore, adjustment > -1, adjustment < 3);
        stepper_card(right, row + 2 * pitch, tr("行距"), decimal(draft.line_height), LineHeightLess, LineHeightMore,
                     draft.line_height > 1.20001, draft.line_height < 1.79999);
        text("Paragraph gap and indent follow the book", 36, top_for_middle(ui, 24, 1098), 24, 612, 3);
    } else {
        stepper_card(left, row + pitch, tr("字重"), weight_name(draft.font_weight), FontWeightLess, FontWeightMore,
                     !lightest_weight, draft.font_weight != "bold");
        stepper_card(right, row + pitch, tr("行距"), decimal(draft.line_height), LineHeightLess, LineHeightMore,
                     draft.line_height > 1.20001, draft.line_height < 1.79999);
        margin_card(left, row + 2 * pitch);
        stepper_card(right, row + 2 * pitch, tr("段距"), decimal(draft.paragraph_gap_lines) + tr(" 行"), GapLess, GapMore,
                     draft.paragraph_gap_lines > 0.00001, draft.paragraph_gap_lines < 0.99999);
        stepper_card(left, row + 3 * pitch, tr("首行缩进"), std::to_string(draft.indent_chars) + tr(" 字"), IndentLess, IndentMore,
                     draft.indent_chars > 0, draft.indent_chars < 2);
        constexpr int fullscreen_width = 168, toggle_gap = 12;
        toggle_card(right, row + 3 * pitch, fullscreen_width, FullscreenToggle, "Status bar", bars_label);
        toggle_card(right + fullscreen_width + toggle_gap, row + 3 * pitch,
                    card_width - fullscreen_width - toggle_gap, AlignmentToggle, tr("对齐"),
                    draft.justify ? tr("两端对齐") : tr("左对齐"));
    }

    const int actions_top = typography_actions_top, action_height = typography_action_height;
    if (!font_fallback && !weight_unavailable && !mode_changed && draft.txt_reflow == settings.txt_reflow)
        button(Scope, tr("设为阅读默认"), left, actions_top, card_width, action_height);
    else disabled_button(tr("设为阅读默认"), left, actions_top, card_width, action_height);
    const bool layout_mode_changed = mode_changed || draft.txt_reflow != settings.txt_reflow;
    const bool mode_preview_valid = !layout_mode_changed || (preview_ready && preview.error.empty() && preview.end > preview.start);
    if (font_fallback || weight_unavailable || !mode_preview_valid) disabled_button(tr("无法应用"), right, actions_top, card_width, action_height);
    else if (changed) button(Apply, tr("应用到此书"), right, actions_top, card_width, action_height, true);
    else button(Back, tr("完成"), right, actions_top, card_width, action_height);
    if (preview_ready && spec.original_epub && source.author_style_fallback)
        note(tr("原书样式不可用，本段使用基本排版"), panel_top - 40);
    if (font_fallback || weight_unavailable) {
        canvas.fill_rect(24, panel_top - 70, 636, 58, 15);
        note(weight_unavailable && !font_fallback ? tr(kWeightUnavailableNotice) : tr("所选字体不可用，预览使用替代字体。"), panel_top - 60);
    }
}

void ReaderApp::Impl::draw_reading_settings() {
    view = View::Refresh;
    hits.clear(); canvas.clear(); header(tr("阅读"), Back, tr("设置"));
    const auto &values = edit_snapshot.config.settings;
    text(tr("阅读默认值 · 单本书的调整不受影响"), 36, 118, 24, 612, 5);
    text(tr("排版"), 36, 178, 24, 612, 5);
    canvas.line(36, 218, 647, 218, 12, 2);
    text(tr("默认排版"), 36, 232, 28, 440);
    text(typography_summary(values), 36, 274, 24, 440, 3);
    if (has_book()) {
        text("›", 636, 248, 28, 24);
        hits.push_back({24, 218, 636, 102, Typography});
    } else text(tr("打开书后可调整"), 648 - text_width(tr("打开书后可调整"), 24), 252, 24, 200, 3);
    canvas.line(36, 320, 647, 320, 12, 2);
    text(tr("刷新"), 36, 342, 24, 612, 5);
    const std::array<std::pair<const char*, const char*>, 3> modes{{
        {tr("清晰"), tr("每页执行全刷，减少残影")}, {tr("均衡"), tr("灰阶更新，定期全刷")}, {tr("快速"), tr("优先响应速度，可能更易留痕")}}};
    const std::array<const char*, 3> presets{{"clear", "balanced", "fast"}};
    for (int i = 0; i < 3; ++i) {
        const int y = 378 + i * 90;
        const bool selected = values.refresh_preset == presets[i];
        for (int row = -14; row <= 14; ++row)
            for (int col = -14; col <= 14; ++col) {
                const int radius = row * row + col * col;
                if ((radius <= 196 && radius >= 121) || (selected && radius <= 42)) canvas.pixel(51 + col, y + 45 + row, 1);
            }
        text(modes[i].first, 88, y + 10, 28, 540, 1, selected);
        text(modes[i].second, 88, y + 48, 23, 540, 3);
        canvas.line(36, y + 89, 647, y + 89, 12, 2);
        hits.push_back({24, y, 636, 90, RefreshClear + i});
    }
    const auto value_line = [&](int id, const std::string& title, const std::string& value, int y) {
        text(title, 36, y + 18, 28, 360);
        text(value, 648 - text_width(value, 24), y + 20, 24, 280, 3);
        canvas.line(36, y + 71, 647, y + 71, 12, 2);
        if (id) hits.push_back({24, y, 636, 72, id});
    };
    if (values.refresh_preset == "clear") value_line(0, tr("自动全刷间隔"), tr("每页"), 648);
    else value_line(RefreshInterval, tr("自动全刷间隔"), refresh_interval_label(values) + " ›", 648);
    for (const auto& option : page_effect_choices) {
        if (option.effect == page_effect)
            value_line(PageEffects, tr("翻页效果"), std::string(tr(option.title)) + " ›", 720);
    }
    // Panel VCOM slider (-1000 mV .. -3000 mV, step 50 mV) with -/+ buttons and Reset (1200 mV).
    {
        constexpr int vy = 796;
        constexpr int slider_x = 106, slider_y = 858, slider_w = 472, slider_h = 52;
        const int vcom = std::clamp(settings.panel_vcom_mv, 1000, 3000);
        text("Panel VCOM", 36, vy + 14, 28, 360);
        if (vcom != 1200) button(VcomReset, "Reset", 536, vy + 8, 112, 40, false, 22);
        else disabled_button("Reset", 536, vy + 8, 112, 40);

        if (vcom > 1000) button(VcomDown, "-", 36, slider_y, 60, slider_h, false, 30);
        else disabled_button("-", 36, slider_y, 60, slider_h);

        canvas.fill_rect(slider_x, slider_y, slider_w, slider_h, 15);
        const int inner_w = slider_w - 4;
        const int fill_w = std::clamp((vcom - 1000) * inner_w / 2000, 0, inner_w);
        if (fill_w > 0) {
            canvas.fill_rect(slider_x + 2, slider_y + 2, fill_w, slider_h - 4, 11);
            if (fill_w < inner_w) {
                canvas.fill_rect(slider_x + 2 + fill_w - 1, slider_y + 2, 2, slider_h - 4, 5);
            }
        }
        outline(slider_x, slider_y, slider_w, slider_h, 2, 1);
        const std::string vcom_label = "-" + std::to_string(vcom) + " mV";
        center(vcom_label, slider_x, top_for_middle(ui, 24, slider_y + slider_h / 2), slider_w, 24, 0, true);
        hits.push_back({slider_x, slider_y, slider_w, slider_h, VcomSlider});

        if (vcom < 3000) button(VcomUp, "+", 588, slider_y, 60, slider_h, false, 30);
        else disabled_button("+", 588, slider_y, 60, slider_h);

        canvas.line(36, 927, 647, 927, 12, 2);
    }
    value_line(DictionaryOpen, tr("离线词典"), trf("已启用 {count} 套 ›", {{"count", std::to_string(settings.dictionary_enabled.size())}}), 928);
    button(FullRefresh, tr("立即全刷"), 24, 1080, 636, 96);
}

void ReaderApp::Impl::draw_settings() {
    if (!bookmark_io_ready()) return;
    view = View::Settings;
    hits.clear(); canvas.clear(); header(tr("设置"), Back, tr("书库"));
    const auto cfg = store.load_settings();
    const auto &values = cfg.settings;
    sync::Config account;
    std::string detail;
    const bool configured = sync::load_config(root, account, detail);
    std::uint64_t card_total = 0, card_free = 0;
    const bool measured = store.card_space(card_total, card_free);
    int y = 112;
    const int row_pitch = 85;
    const auto row = [&](int id, const std::string& title, const std::string& value) {
        settings_row(id, title, value, y, 12, row_pitch);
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
        const int value_width = std::min(260, text_width(value, 24));
        text(title, 36, top + 14, 28, value.empty() ? 554 : 628 - value_width - 16 - 36);
        if (!value.empty()) text(value, 628 - value_width, top + 17, 24, value_width, bold ? 1 : 3, bold);
        text("›", 636, top + 13, 28, 24);
        canvas.line(36, top + 67, 647, top + 67, 12, 2);
        hits.push_back({24, top, 636, 68, id});
    };
    const std::string dl_fonts_summary = settings.fallback_fonts.empty()
        ? "ZH · JA · KO"
        : std::to_string(settings.fallback_fonts.size()) + " fallback active";
    minor(DownloadFontsOpen, "Download Fonts", dl_fonts_summary, false, y + 6);
    const auto offer = update_offer();
    const bool newer = offer == update::Offer::Newer || offer == update::Offer::NewerSchema;
    const auto status = !update_layout_supported ? std::string(tr("需要重装"))
        : update_check.stage != CheckStage::None ? std::string(tr("检查失败"))
        : !update_state.manifest ? std::string(tr("检查更新"))
        : offer == update::Offer::Current || offer == update::Offer::Skipped ? std::string(tr("已是最新"))
        : offer == update::Offer::Development ? std::string(tr("开发构建")) : tr("新版本 ") + update_state.manifest->version;
    minor(UpdateOpen, tr("固件更新"), status, newer && update_check.stage == CheckStage::None, y + 74);
    minor(Help, tr("使用说明"), "", false, y + 142);
    minor(About, tr("关于"), "", false, y + 210);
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
    return true;
}

void ReaderApp::Impl::draw_controls_settings() {
    view = View::ControlsSettings;
    hits.clear();
    canvas.clear();
    header("Controls & Touch & Vibrate", Back, tr("设置"));

    const auto action_label = [](const std::string& a) -> const char* {
        if (a == "prev") return "Prev";
        if (a == "refresh") return "Refresh";
        if (a == "tools") return "Tools";
        if (a == "library") return "Library";
        return "Next";
    };
    const auto key_card = [&](int id, const char* name, const std::string& act, int x, int y, int w, int h) {
        const bool is_tools = act == "tools";
        if (is_tools) canvas.fill_rect(x, y, w, h, 1);
        outline(x, y, w, h, 2, 1);
        center(name, x, y + 12, w, 20, is_tools ? 15 : 3);
        center(action_label(act), x, y + 40, w, 26, is_tools ? 15 : 1, true);
        hits.push_back({x, y, w, h, id});
    };

    text("Side Hardware Buttons (Reading)", 36, 118, 22, 612, 3);
    key_card(ControlKeyAi,      "AI (Top)",   settings.key_ai,       36,  150, 196, 80);
    key_card(ControlKeyVolUp,   "Vol+",       settings.key_vol_up,   244, 150, 196, 80);
    key_card(ControlKeyVolDown, "Vol-",       settings.key_vol_down, 452, 150, 196, 80);

    text("Bottom Touch Keys (Reading)", 36, 250, 22, 612, 3);
    key_card(ControlTouchOrange, "Orange dot", settings.touch_orange, 36,  282, 196, 80);
    key_card(ControlTouchLeft,   "Left pill",  settings.touch_left,   244, 282, 196, 80);
    key_card(ControlTouchRight,  "Right pill", settings.touch_right,  452, 282, 196, 80);

    text("Reading Touch Zones (3x3)", 36, 376, 22, 612, 3);
    text("Tap any button or cell to cycle: Next · Prev · Refresh · Tools", 36, 404, 21, 612, 3);

    const int gx = 72, gy = 438, gw = 540, gh = 414;
    outline(gx, gy, gw, gh, 2, 1);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const int idx = r * 3 + c;
            const int cx = gx + gw * c / 3;
            const int cy = gy + gh * r / 3;
            const int cw = gw * (c + 1) / 3 - gw * c / 3;
            const int ch = gh * (r + 1) / 3 - gh * r / 3;
            const auto& act = settings.touch_zones[static_cast<std::size_t>(idx)];
            const bool is_tools = act == "tools";
            if (is_tools) canvas.fill_rect(cx + 2, cy + 2, cw - 3, ch - 3, 1);
            center(action_label(act), cx, cy + ch / 2 - 14, cw, 28, is_tools ? 15 : 1, is_tools || act == "refresh");
            hits.push_back({cx, cy, cw, ch, ControlTouchZone0 + idx});
        }
    }
    for (int i = 1; i < 3; ++i) {
        canvas.line(gx + gw * i / 3, gy, gx + gw * i / 3, gy + gh - 1, 10, 2);
        canvas.line(gx, gy + gh * i / 3, gx + gw - 1, gy + gh * i / 3, 10, 2);
    }

    // Vibrate toggle row right below Reading Touch Zones
    const int vy = 876, vh = 88;
    canvas.line(36, vy, 647, vy, 12, 2);
    text("Vibrate", 36, vy + 14, 28, 420, 1, true);
    text("Haptic feedback on button & tap", 36, vy + 50, 22, 420, 3);
    const int sw_x = 508, sw_y = vy + 18, sw_w = 140, sw_h = 52;
    if (settings.vibrate_enabled) {
        canvas.fill_rect(sw_x, sw_y, sw_w, sw_h, 1);
        center("ON", sw_x, top_for_middle(ui, 24, sw_y + sw_h / 2), sw_w, 24, 15, true);
    } else {
        outline(sw_x, sw_y, sw_w, sw_h, 2, 1);
        center("OFF", sw_x, top_for_middle(ui, 24, sw_y + sw_h / 2), sw_w, 24, 1, true);
    }
    hits.push_back({24, vy, 636, vh, ControlVibrateToggle});
    canvas.line(36, vy + vh, 647, vy + vh, 12, 2);

    button(ControlResetDefaults, "Reset to defaults", 36, 988, 612, 80, false, 26);
    footer_bar(message.empty() ? "Tap any button or grid cell to customize" : message);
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
        text(label, 36, y + 20, 26, 340, 1);
        const int vw = std::min(260, text_width(value, 24));
        text(value, 648 - vw, y + 22, 24, vw, 1, true);
        canvas.line(36, y + 71, 647, y + 71, 12, 2);
        hits.push_back({24, y, 636, 72, id});
    };

    int y = 112;
    sb_row(StatusBarReadingToggle,    "Reading header & footer", settings.fullscreen_reading ? "Off (Fullscreen)" : "On", y); y += 72;
    sb_row(StatusBarHeaderMode,       "Header title",            header_label(settings.header_mode), y); y += 72;
    sb_row(StatusBarHeaderClock,      "Header clock",            clock_label(settings.header_clock), y); y += 72;
    sb_row(StatusBarFooterPosition,   "Footer progress",         footer_pos_label(settings.footer_position), y); y += 72;
    sb_row(StatusBarFooterBattery,    "Footer right",            footer_bat_label(settings.footer_battery), y); y += 72;
    sb_row(StatusBarProgressBar,      "Progress bar",            bar_label(settings.progress_bar), y); y += 72;
    sb_row(StatusBarProgressThickness,"Progress bar thickness",  thick_label(settings.progress_bar_thickness), y); y += 72;

    // Live Reading Preview Box (y = 634..984)
    text("Live Reading Preview", 36, 628, 22, 612, 3);
    const int px = 36, py = 660, pw = 612, ph = 326;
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

    button(StatusBarResetDefaults, "Reset to defaults", 36, 1004, 612, 80, false, 26);
    footer_bar(message.empty() ? "Tap any row to cycle · Preview updates live" : message);
}

void ReaderApp::Impl::draw_help_demo() {
    const bool full = help_page == 3;
    if (full) {
        hits.clear();
        hits.push_back({0, 1016, 228, 112, Prev});
        hits.push_back({228, 1016, 228, 112, FullRefresh});
        hits.push_back({456, 1016, 228, 112, Next});
        help_regions(0, 0, 684, 1216);
        const auto tools_ink = help_zone == HelpTools ? 15 : 1;
        const auto next_ink = (help_zone == HelpNext || help_zone == HelpPrevious) ? 15 : 1;
        center("Toolbar", 228, 186, 228, 28, tools_ink, true);
        center("Next", 0, 186, 228, 26, next_ink, true);
        center("Next", 456, 186, 228, 26, next_ink, true);
        center("Next page", 0, 486, 684, 28, next_ink, true);
        center("Vol+ Prev", 0, 1024, 228, 22, next_ink);
        center("AI Refresh", 228, 1024, 228, 22, next_ink);
        center("Vol- Next", 456, 1024, 228, 22, next_ink);
        canvas.fill_rect(24, 620, 636, 196, 15); outline(24, 620, 636, 196);
        center("Interactive Demo · Reading position unchanged", 36, 646, 612, 24, 1, true);
        center("Default: top-center opens tools, rest turns next", 36, 700, 612, 22);
        center("Customize all 9 zones in Controls & Touch & Vibrate", 36, 754, 612, 22);
        const char* positions[] = {tr("第 12 / 340 页"), "3.53%", tr("第 2 / 10 章"), tr("第一章 从一页开始"), ""};
        text(positions[help_position], 36, 1154, 24, 476, help_zone == HelpPosition ? 15 : 1);
        const char* devices[] = {"84%", "12:00", ""};
        center(devices[help_device], 540, 1154, 144, 24, help_zone == HelpDevice ? 15 : 1);
        return;
    }
    help_regions(36, 276, 274, 486);
    const char* labels[] = {"Top-center: Open tools", "Other 8 zones: Next page", "Swipe L/R: Prev / Next", "Footer left: Position", "Footer right: Status"};
    const int ids[] = {HelpTools, HelpNext, HelpPrevious, HelpPosition, HelpDevice};
    for (int i = 0; i < 5; ++i) {
        const int id = ids[i], y = 290 + i * 88;
        const bool active = help_zone == id;
        if (active) canvas.fill_rect(330, y, 330, 72, 1);
        text(labels[i], 342, y + 22, 24, 306, active ? 15 : 1);
        hits.push_back({330, y, 330, 88, id});
    }
    text("Tap diagram or row · Customize in Controls & Touch & Vibrate", 36, 786, 21, 612, 3);
    const char* key_labels[] = {"Vol+ (Up)", "AI (Top)", "Vol- (Down)"};
    for (int i = 0; i < 3; ++i) {
        const int x = 24 + i * 212;
        const bool selected = help_key == HelpKey1 + i;
        if (selected) canvas.fill_rect(x, 842, 212, 88, 1);
        center(key_labels[i], x, 869, 212, 24, selected ? 15 : 1, selected);
        hits.push_back({x, 842, 212, 88, HelpKey1 + i});
    }
    outline(24, 842, 636, 88);
    canvas.fill_rect(236, 842, 2, 88, 1);
    canvas.fill_rect(448, 842, 2, 88, 1);
    const char* description = help_key == HelpKey2
        ? "AI (top side) & Orange dot (bottom-left): Default Full Refresh. Customizable in Controls & Touch & Vibrate."
        : help_key == HelpKey1
        ? "Vol+ & Left pill (bottom): Default Previous page while reading; previous screen in lists."
        : "Vol- & Right pill (bottom): Default Next page while reading; next screen in lists.";
    wrapped(description, 36, 942, 612, 24);
    title_lines("Customize AI, Vol+, Vol-, Orange dot, Left/Right pills, 3x3 touch & Vibrate in Settings > Controls & Touch & Vibrate.", 36, 1030, 612, 22, false, 2, 3);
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
    text(tr("TF 卡"), 36, 128, 22, 612, 3);
    value_row(0, tr("书籍原文件"), "", size(storage_usage.books), 164, 70);
    value_row(0, tr("缓存（可重建）"), "", size(storage_usage.cache), 234, 70);
    value_row(0, tr("可用空间"), "", size(storage_usage.available), 304, 70, true);
    text(tr("文件位置"), 36, 402, 22, 612, 3);
    value_row(0, tr("书籍与文章"), "", roots.size() == 1 ? roots.front() + "/" : tr("多个目录（见设置文件）"), 438, 70);
    value_row(0, tr("自行添加的字体"), "", "Fonts/", 508, 70);
    value_row(0, tr("设备设置"), "", "MetaPage/settings.toml", 578, 70);
    value_row(0, tr("阅读进度"), "", "MetaPage/books/", 648, 70);
    const std::string notes[] = {notice().empty() ? tr("文章可放扫描目录下的 Articles/；保留 MetaPage/。") : message,
        tr("保留书籍、设置和阅读进度。"), tr("清理后首次开书或查词可能较慢。")};
    int notes_height = 0;
    for (const auto& value : notes) notes_height += std::max(38, wrapped(value, 36, 0, 612, 24, false));
    int note_top = std::min(950, 1064 - notes_height);
    for (const auto& value : notes) note_top += std::max(38, wrapped(value, 36, note_top, 612, 24));
    button(ClearCache, tr("清理全部缓存"), 24, 1080, 636, 96);
}

}
