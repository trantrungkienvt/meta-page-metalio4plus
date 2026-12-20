#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::toggle_bookmark() {
    const auto &visible = session.visible_record();
    if (!card_available || view != View::Tools || !has_book() || !visible || bookmark_job) return;
    if (!bookmarks_usable() && bookmarks.status != StoreStatus::IdentityMismatch) {
        message = bookmarks.status == StoreStatus::UnsupportedVersion
                      ? tr("书签文件版本较新，无法修改；原文件未修改")
                      : tr("书签文件无法读取，暂不能修改；原文件未修改");
        draw_tools(); overlay(); return;
    }
    ContentJob::Request request;
    request.kind = ContentJob::Kind::SaveBookmarks;
    request.root = root; request.relative_path = book_path; request.identity = document.metadata();
    request.content_revision = revision_for(book_path, document.metadata());
    request.bookmark_base = bookmarks;
    request.bookmarks = bookmarks_usable() ? bookmarks.bookmarks : std::vector<Bookmark>{};
    request.bookmark_next = bookmarks_usable() ? bookmarks.next_sequence : 1;
    const auto present = page_bookmarks();
    bookmark_adding = present.empty();
    auto &list = request.bookmarks;
    if (bookmark_adding) {
        if (list.size() >= kMaxBookmarks) {
            message = tr("书签已达 ") + std::to_string(kMaxBookmarks) + tr(" 个，请先删除不需要的书签");
            draw_tools(); overlay(); return;
        }
        Bookmark bookmark;
        bookmark.sequence = request.bookmark_next++;
        bookmark.anchor = visible->anchor;
        bookmark.chapter = snippet(decode_utf8(chapter_label()), 40);
        const auto start = std::min(page.start, chapter.text.size());
        bookmark.excerpt = snippet(std::u32string_view(chapter.text).substr(start, std::min<std::size_t>(page.end, chapter.text.size()) - start), 40);
        bookmark.percent = book_percent_value(page.start, page.end);
        list.push_back(std::move(bookmark));
    } else {
        for (auto i = present.rbegin(); i != present.rend(); ++i) list.erase(list.begin() + static_cast<std::ptrdiff_t>(*i));
    }
    bookmark_job = std::make_unique<ContentJob>(std::move(request));
    if (!async_content) {
        auto &job = *bookmark_job;
        FileStore direct(root);
        job.result.bookmark_status = direct.save_bookmarks(book_path, job.request.identity.book_id, job.request.content_revision,
                                                           *job.request.bookmark_base, job.request.bookmarks, job.request.bookmark_next,
                                                           job.result.bookmarks);
        if (job.result.bookmark_status == StoreStatus::ExternalChange)
            job.result.bookmarks = direct.load_bookmarks(book_path, job.request.identity.book_id, job.request.content_revision);
        finish_bookmark(true);
        return;
    }
    if (counting_job) counting_job->cancel();
    message = bookmark_adding ? tr("正在保存书签…") : tr("正在删除书签…");
    draw_tools(); overlay();
    poll_bookmark();
}

bool ReaderApp::Impl::finish_bookmark(bool redraw) {
    auto job = std::move(bookmark_job);
    const auto status = job->result.bookmark_status;
    if (job->request.relative_path != book_path || job->request.identity.book_id != document.metadata().book_id)
        return status == StoreStatus::Ok;
    if (status == StoreStatus::Ok) bookmark_drain_failed = false;
    if (status == StoreStatus::Ok || status == StoreStatus::ExternalChange) {
        bookmarks = std::move(job->result.bookmarks);
        ++bookmark_version;
    }
    if (status == StoreStatus::Ok) message = bookmark_adding ? tr("已加书签") : tr("已删除本页书签");
    else if (status == StoreStatus::ExternalChange) message = tr("书签文件已在别处修改，已重新读取，请核对当前书签");
    else message = bookmark_adding ? tr("书签未保存，请检查 TF 卡后重试") : tr("书签未删除，请检查 TF 卡后重试");
    if (redraw) {
        if (view == View::Tools) { draw_tools(); overlay(); }
        else if (view == View::Contents && status == StoreStatus::Ok) { draw_contents(); overlay(); }
        else if (view == View::Reading && !image_viewing && render_body(offset)) overlay();
        else if (status != StoreStatus::Ok) bookmark_error = message;
    }
    return status == StoreStatus::Ok;
}

void ReaderApp::Impl::draw_toolbar() {
    canvas.fill_rect(0, toolbar_top, 684, 136, 15);
    canvas.fill_rect(0, toolbar_top, 684, 2, 1);
    for (int i = 0; i < 5; ++i) {
        const int x = i * 137, width = std::min(137, 684 - x);
        tool_icon(kToolbarIds[i], x + 68, 1126);
        const auto label = kToolbarIds[i] == Refresh && text_width(ui, tr(kToolbarLabels[i]), 22) > width - 12
            ? tr("模式") : tr(kToolbarLabels[i]);
        center_font(ui, label, x, 1164, width, 22, 1, false);
        hits.push_back({x, toolbar_top, width, 136, kToolbarIds[i]});
    }
}

void ReaderApp::Impl::draw_frontlight_bar() {
    constexpr int bar_top = 858;
    constexpr int slider_x = 96, slider_w = 492, slider_h = 52;
    constexpr int minus_x = 24, plus_x = 600, step_w = 60;
    constexpr int bright_y = 872, warm_y = 934;
    constexpr int toggle_y = 1004, toggle_h = 56, toggle_w = 310;

    canvas.fill_rect(0, bar_top, 684, toolbar_top - bar_top, 15);
    canvas.fill_rect(0, bar_top, 684, 2, 1);

    const bool on = settings.frontlight_enabled;
    const bool dark = settings.dark_mode;
    const int bright = std::clamp(settings.frontlight_brightness, 0, 100);
    const int warm = std::clamp(settings.frontlight_warmth, 0, 100);

    const auto draw_slider_row = [&](int down_id, int slider_id, int up_id,
                                     const std::string& label, int pct, int y) {
        button(down_id, "−", minus_x, y, step_w, slider_h, false, 28, true);

        canvas.fill_rect(slider_x, y, slider_w, slider_h, 15);
        const int inner_w = slider_w - 4;
        const int fill_w = std::clamp(pct * inner_w / 100, 0, inner_w);
        if (fill_w > 0) canvas.fill_rect(slider_x + 2, y + 2, fill_w, slider_h - 4, 12);
        outline(slider_x, y, slider_w, slider_h, 2, 1);
        center_font(ui_bold, label, slider_x, top_for_middle(ui_bold, 22, y + slider_h / 2), slider_w, 22, 1, false);
        hits.push_back({slider_x, y, slider_w, slider_h, slider_id});

        button(up_id, "+", plus_x, y, step_w, slider_h, false, 28, true);
    };

    draw_slider_row(FrontlightBrightDown, FrontlightBrightSlider, FrontlightBrightUp,
                    "Brightness · " + std::to_string(bright) + "%", bright, bright_y);
    draw_slider_row(FrontlightWarmDown, FrontlightWarmSlider, FrontlightWarmUp,
                    "Warmth · " + std::to_string(warm) + "%", warm, warm_y);

    const std::string power_label = on ? "Frontlight: ON" : "Frontlight: OFF";
    const std::string dark_label = dark ? "Dark Mode: ON" : "Dark Mode: OFF";
    button(FrontlightToggle, power_label, 24, toggle_y, toggle_w, toggle_h, on, 22, on);
    button(DarkModeToggle, dark_label, 350, toggle_y, toggle_w, toggle_h, dark, 22, dark);
}

void ReaderApp::Impl::draw_tools() {
    typography_preview.reset();
    tools_save_pending = session.needs_save();
    view = View::Tools;
    hits.clear();
    load_fonts();
    if (!render_body(offset)) return;
    const int bottom_bar_top = frontlight_supported ? 858 : toolbar_top;
    for (const auto &line : page.lines)
        if ((line.top < 104 && line.bottom > 104) || (line.top < bottom_bar_top && line.bottom > bottom_bar_top))
            canvas.fill_rect(0, line.top, 684, line.bottom - line.top + 1, 15);
    reading_header();
    if (frontlight_supported) draw_frontlight_bar();
    draw_toolbar();
    if (!notice().empty()) {
        const int notice_top = bottom_bar_top - 68;
        canvas.fill_rect(24, notice_top, 636, 56, 15);
        note(message, notice_top + 12);
    }
    hits.push_back({0, 104, 684, bottom_bar_top - 104, Dismiss});
}

void ReaderApp::Impl::draw_bookmarks(int list_top) {
    constexpr int row = bookmark_row;
    const int list_height = footer_zone - list_top;
    const auto per_page = std::max<std::size_t>(1, static_cast<std::size_t>(list_height / row));
    const auto &items = bookmarks.bookmarks;
    const auto problem = bookmark_problem();
    if (!problem.empty() || items.empty()) {
        outline(24, list_top + 16, 636, 136, 2, 1);
        wrapped(problem.empty() ? tr("还没有书签。在正文工具页点右上角的「加书签」，可标记当前页。") : problem,
                44, list_top + 44, 596, 22, true, 3);
        footer_bar("");
        return;
    }
    const auto pages = (items.size() + per_page - 1) / per_page;
    bookmark_page = std::min(bookmark_page, pages - 1);
    const auto present = page_bookmarks();
    int y = list_top;
    for (auto i = bookmark_page * per_page; i < std::min(items.size(), (bookmark_page + 1) * per_page); ++i) {
        const auto &item = items[i];
        const bool selected = std::find(present.begin(), present.end(), i) != present.end();
        const std::uint8_t ink = selected ? 15 : 1;
        if (selected) canvas.fill_rect(0, y, 684, row, 1);
        const auto position = selected ? std::string(tr("本页")) : item.percent >= 0 ? std::to_string(item.percent) + "%" : std::string();
        const int width = text_width(selected ? ui_bold : ui, position, 21);
        title_lines(item.chapter.empty() ? (selected ? ui_bold : ui) : body,
                    item.chapter.empty() ? tr("书签 ") + std::to_string(item.sequence) : item.chapter,
                    24, y + 16, 616 - width - 16, 24, selected, 1, ink);
        text(selected ? ui_bold : ui, position, 660 - width, y + 18, 21, width + 2, selected ? 15 : 3, false);
        title_lines(item.excerpt.empty() ? ui : body, item.excerpt.empty() ? tr("（本页没有文字）") : item.excerpt,
                    24, y + 58, 636, 20, false, 1, selected ? 15 : 3);
        if (!selected) canvas.fill_rect(24, y + row - 1, 636, 1, 9);
        hits.push_back({0, y, 684, row, BookmarkBase + static_cast<int>(i)});
        y += row;
    }
    footer_bar("", bookmark_page, pages);
}

void ReaderApp::Impl::contents_switch(int top) {
    constexpr int seg_h = 54;
    const auto toc_cnt = contents_jump_toc_count();
    const std::string toc_lbl = toc_cnt
        ? std::string(tr("目录")) + " (" + std::to_string(toc_cnt) + ")"
        : std::string(tr("目录"));
    const std::string bm_lbl = bookmarks_usable() && !bookmarks.bookmarks.empty()
        ? std::string(tr("书签")) + " (" + std::to_string(bookmarks.bookmarks.size()) + ")"
        : std::string(tr("书签"));

    const int mid = top + seg_h / 2;
    const int seg_w = contents_bookmarks ? 636 : 444;
    const int w1 = contents_bookmarks ? 318 : 244;
    const int w2 = seg_w - w1;
    if (!contents_bookmarks) {
        canvas.fill_rect(24, top, w1, seg_h, 1);
        center_font(ui_bold, toc_lbl, 24, top_for_middle(ui_bold, 21, mid), w1, 21, 15, false);
        center_font(ui, bm_lbl, 24 + w1, top_for_middle(ui, 21, mid), w2, 21, 1, false);
    } else {
        canvas.fill_rect(24 + w1, top, w2, seg_h, 1);
        center_font(ui, toc_lbl, 24, top_for_middle(ui, 21, mid), w1, 21, 1, false);
        center_font(ui_bold, bm_lbl, 24 + w1, top_for_middle(ui_bold, 21, mid), w2, 21, 15, false);
    }
    outline(24, top, seg_w, seg_h, 2, 1);
    canvas.fill_rect(24 + w1, top, 2, seg_h, 1);
    hits.push_back({24, top, w1, seg_h, ContentsToc});
    hits.push_back({24 + w1, top, w2, seg_h, ContentsBookmarks});

    if (!contents_bookmarks) {
        constexpr int jx = 480, jw = 180;
        outline(jx, top, jw, seg_h, 2, 1);
        center_font(ui_bold, tr("快速跳转 ›"), jx, top_for_middle(ui_bold, 20, mid), jw, 20, 1, false);
        hits.push_back({jx, top, jw, seg_h, ContentsJumpOpen});
    }
}

void ReaderApp::Impl::draw_contents_jump(int) {
    hits.clear();
    canvas.clear();
    const auto preview = contents_jump_preview();
    const auto count = contents_jump_toc_count();
    const auto current_percent = std::to_string(preview.current_percent) + "%";

    header(tr("快速跳转"), ContentsJumpBack, tr("目录"), 520);
    if (count) {
        const auto status = trf("共 {count} 项", {{"count", std::to_string(count)}});
        const int sw = text_width(ui, status, 21);
        text(ui, status, 660 - sw, top_for_middle(ui, 21, 39), 21, sw + 2, 3, false);
    }

    constexpr int left = 24, width = 636;
    constexpr int mode_top = 98, mode_h = 58, half = 318;
    if (count) {
        const int mid = mode_top + mode_h / 2;
        if (!contents_jump_percent) {
            canvas.fill_rect(left, mode_top, half, mode_h, 1);
            center_font(ui_bold, tr("按目录序号"), left, top_for_middle(ui_bold, 22, mid), half, 22, 15, false);
            center_font(ui, tr("按百分比"), left + half, top_for_middle(ui, 22, mid), half, 22, 1, false);
        } else {
            canvas.fill_rect(left + half, mode_top, half, mode_h, 1);
            center_font(ui, tr("按目录序号"), left, top_for_middle(ui, 22, mid), half, 22, 1, false);
            center_font(ui_bold, tr("按百分比"), left + half, top_for_middle(ui_bold, 22, mid), half, 22, 15, false);
        }
        outline(left, mode_top, width, mode_h, 2, 1);
        canvas.fill_rect(left + half, mode_top, 2, mode_h, 1);
        hits.push_back({left, mode_top, half, mode_h, ContentsJumpChapter});
        hits.push_back({left + half, mode_top, half, mode_h, ContentsJumpPercent});
    } else {
        text(ui, tr("本书未提供目录，将按全书进度跳转"), left, top_for_middle(ui, 22, mode_top + mode_h / 2), 22, width, 3, false);
    }

    constexpr int card_top = 180, input_height = 102, preview_height = 100, card_height = input_height + preview_height;
    constexpr int step_width = 82, input_middle = card_top + input_height / 2, preview_top = card_top + input_height;
    constexpr int step_left = left + width - 2 * step_width, inset = 22, readout_left = left + inset;
    constexpr int preview_width = width - 2 * inset;
    const bool has_input = !contents_jump_input.empty();
    const std::string unit = contents_jump_percent ? "%" : "";
    const auto minimum = std::to_string(preview.minimum) + unit, maximum = std::to_string(preview.maximum) + unit;
    const auto prompt = trf("输入 {min} – {max}", {{"min", minimum}, {"max", maximum}});
    if (has_input) {
        text(ui, prompt, readout_left, card_top + 14, 18, step_left - readout_left - 16, 3, false);
        const auto val = contents_jump_input + unit;
        const int vw = std::min(text_width(ui_bold, val, 36), step_left - readout_left - 28);
        const int val_mid = card_top + 68;
        text(ui_bold, val, readout_left, top_for_middle(ui_bold, 36, val_mid), 36, vw + 4, 1, false);
        canvas.fill_rect(readout_left + vw + 6, val_mid - 15, 2, 30, 1);
    } else {
        text(ui, prompt, readout_left, top_for_middle(ui, 25, input_middle), 25, step_left - readout_left - 20, 3, false);
    }
    const auto step = [&](int action, const char* label, int x, bool enabled) {
        canvas.fill_rect(x, card_top, 2, input_height, 1);
        if (enabled) hits.push_back({x, card_top, step_width, input_height, action});
        center_font(ui_bold, label, x, top_for_middle(ui_bold, 34, input_middle), step_width, 34, enabled ? 1 : 6, false);
    };
    step(ContentsJumpMinus, "−", step_left, preview.can_step_down);
    step(ContentsJumpPlus, "+", step_left + step_width, preview.can_step_up);
    canvas.fill_rect(left, preview_top, width, 2, 1);
    outline(left, card_top, width, card_height, preview.out_of_range ? 3 : 2, 1);

    constexpr int preview_middle = preview_top + 32, detail_middle = preview_top + 70;
    std::string detail;
    if (preview.out_of_range) {
        constexpr int badge = 26;
        canvas.fill_rect(readout_left, preview_middle - badge / 2, badge, badge, 1);
        center_font(ui_bold, "!", readout_left, top_for_middle(ui_bold, 19, preview_middle), badge, 19, 15, false);
        const auto error = trf("超出范围，请输入 {min} – {max}", {{"min", minimum}, {"max", maximum}});
        text(ui_bold, error, readout_left + badge + 12, top_for_middle(ui_bold, 22, preview_middle), 22, preview_width - badge - 12, 1, false);
        detail = tr("点按「退格」修改，或点按「清空」重新输入");
    } else if (!has_input) {
        const auto current_label = tr("当前 · ");
        const int label_width = text_width(ui, current_label, 22);
        text(ui, current_label, readout_left, top_for_middle(ui, 22, preview_middle), 22, label_width, 3, false);
        auto& font = !count && txt_name(book_path) ? ui : body;
        const int label_left = readout_left + label_width;
        text(font, chapter_label(), label_left, top_for_middle(font, 22, preview_middle), 22, preview_width - label_width, 1, false);
        detail = preview.current_toc
            ? trf("第 {number} 项 · {percent}", {{"number", std::to_string(*preview.current_toc + 1)}, {"percent", current_percent}})
            : trf("已读 {percent}", {{"percent", current_percent}});
    } else if (preview.target_toc) {
        const auto target = *preview.target_toc;
        const auto ordinal = target + 1;
        const auto current = preview.current_toc ? *preview.current_toc + 1 : 0;
        std::string distance;
        if (ordinal == current) distance = tr("当前所在章节");
        else if (ordinal > current) distance = trf("向后 {count} 项", {{"count", std::to_string(ordinal - current)}});
        else distance = trf("向前 {count} 项", {{"count", std::to_string(current - ordinal)}});
        text(body, document.toc()[target].label, readout_left, top_for_middle(body, 23, preview_middle), 23, preview_width, 1, true);
        const auto number = std::to_string(ordinal);
        detail = preview.target_percent < 0
            ? trf("第 {number} 项 · {percent}", {{"number", number}, {"percent", distance}})
            : trf("第 {number} 项 · 约 {percent} · {distance}",
                  {{"number", number}, {"percent", std::to_string(preview.target_percent) + "%"}, {"distance", distance}});
    } else if (preview.target_position) {
        const auto target = trf("全书约 {percent} 处", {{"percent", std::to_string(preview.target_percent) + "%"}});
        text(ui_bold, target, readout_left, top_for_middle(ui_bold, 23, preview_middle), 23, preview_width, 1, false);
        detail = tr("当前 · ") + trf("已读 {percent}", {{"percent", current_percent}});
    } else detail = tr("目标位置不在正文中");
    text(ui, detail, readout_left, top_for_middle(ui, 20, detail_middle), 20, preview_width, 3, false);

    // Unified framed keypad card [24, 408, 636, 616] (4 rows x 154 px, 3 cols x 212 px)
    constexpr int pad_top = 408, col_w = 212, row_h = 154, pad_h = row_h * 4;
    outline(left, pad_top, width, pad_h, 2, 1);
    for (int r = 1; r < 4; ++r) canvas.fill_rect(left + 2, pad_top + r * row_h, width - 4, 2, 9);
    for (int c = 1; c < 3; ++c) canvas.fill_rect(left + c * col_w, pad_top + 2, 2, pad_h - 4, 9);
    constexpr int keys[] = {ContentsJumpDigit0 + 1, ContentsJumpDigit0 + 2, ContentsJumpDigit0 + 3,
                            ContentsJumpDigit0 + 4, ContentsJumpDigit0 + 5, ContentsJumpDigit0 + 6,
                            ContentsJumpDigit0 + 7, ContentsJumpDigit0 + 8, ContentsJumpDigit0 + 9,
                            ContentsJumpClear, ContentsJumpDigit0, ContentsJumpBackspace};
    for (int index = 0; index < 12; ++index) {
        const int row = index / 3, col = index % 3;
        const int x = left + col * col_w, y = pad_top + row * row_h, action = keys[index];
        const bool digit = action >= ContentsJumpDigit0 && action <= ContentsJumpDigit9;
        const auto label = digit ? std::to_string(action - ContentsJumpDigit0)
                                 : action == ContentsJumpClear ? tr("清空") : tr("退格");
        if (!digit && !has_input) {
            center_font(ui, label, x, top_for_middle(ui, 22, y + row_h / 2), col_w, 22, 6, false);
            continue;
        }
        if (digit) center_font(ui_bold, label, x, top_for_middle(ui_bold, 38, y + row_h / 2), col_w, 38, 1, false);
        else center_font(ui, label, x, top_for_middle(ui, 22, y + row_h / 2), col_w, 22, 1, false);
        hits.push_back({x, y, col_w, row_h, action});
    }

    // Symmetrical 50/50 bottom action bar directly aligned below keypad [24, 1054, 636, 86]
    constexpr int action_top = 1054, action_height = 86;
    int jump_left = left, jump_width = width;
    if (count) {
        constexpr int loc_w = 310, gap = 16;
        jump_left = left + loc_w + gap;
        jump_width = width - loc_w - gap;
        if (preview.target_toc) {
            button(ContentsJumpLocate, tr("在目录中查看"), left, action_top, loc_w, action_height, false, 22, true);
        } else {
            canvas.fill_rect(left, action_top, loc_w, action_height, 14);
            outline(left, action_top, loc_w, action_height, 2, 9);
            center_font(ui, tr("在目录中查看"), left, top_for_middle(ui, 22, action_top + action_height / 2), loc_w, 22, 5, false);
        }
    }
    const auto jump = preview.same_position ? tr("已在当前位置")
                        : contents_jump_percent ? tr("跳到此位置") : tr("跳到此章");
    if (preview.can_jump) {
        button(ContentsJumpGo, jump, jump_left, action_top, jump_width, action_height, true, 23, true);
    } else {
        canvas.fill_rect(jump_left, action_top, jump_width, action_height, 14);
        outline(jump_left, action_top, jump_width, action_height, 2, 9);
        center_font(ui, jump, jump_left, top_for_middle(ui, 23, action_top + action_height / 2), jump_width, 23, 5, false);
    }
}

void ReaderApp::Impl::draw_contents() {
    view = View::Contents;
    if (contents_jump_open) { draw_contents_jump(0); return; }
    hits.clear();
    canvas.clear();
    draw_reading_tabs(Contents);
    contents_switch(96);
    const int list_top = 166, list_height = footer_zone - list_top;
    if (contents_bookmarks) { draw_bookmarks(list_top); return; }
    const auto &toc = document.toc();
    toc_visible.clear();
    toc_starts = {0};
    if (!contents_jump_toc_count()) {
        outline(24, list_top + 16, 636, 136, 2, 1);
        title_lines(tr("本书未提供目录。可点按右上角「快速跳转」按全书进度定位，或收起面板继续阅读。"),
                    44, list_top + 44, 596, 22, false, 3, 3);
        toc_page = 0;
        toc_locate_current = false;
        return;
    }
    const auto current = current_toc();
    const auto focus = contents_jump_located.value_or(toc_locate_current ? current : toc.size());
    const auto target_label = !contents_jump_located ? std::string{} : contents_jump_located_percent < 0 ? tr("目标")
        : trf("目标 · {percent}", {{"percent", std::to_string(contents_jump_located_percent) + "%"}});
    auto title_width = [&](std::size_t index) {
        int width = 490;
        if (index != current && contents_jump_located == index)
            width = std::min(width, 616 - text_width(target_label, 21));
        return width - std::min<int>(toc[index].depth, 3) * 32 - (toc_parent(index) ? 84 : 0);
    };
    auto title_height = [&](std::size_t index) {
        return title_lines(body, toc[index].label, 0, 0, title_width(index), toc[index].depth ? 22 : 25,
                           false, 2, 1, false);
    };
    constexpr int minimum_row = 86;
    auto row_height = [&](std::size_t index) {
        return std::max(minimum_row, title_height(index) + 28);
    };
    int used = 0;
    for (std::size_t i = 0; i < toc.size(); ++i) {
        const int height = row_height(i);
        if (used && used + height > list_height) { toc_starts.push_back(toc_visible.size()); used = 0; }
        if (i == focus) toc_page = toc_starts.size() - 1;
        toc_visible.push_back(i);
        used += height;
        if (toc_collapsed.count(i)) {
            const auto depth = toc[i].depth;
            while (i + 1 < toc.size() && toc[i+1].depth > depth) ++i;
        }
    }
    toc_locate_current = false;
    toc_page = std::min(toc_page, toc_starts.size() - 1);
    const auto begin = toc_starts[toc_page];
    const auto end = toc_page + 1 < toc_starts.size() ? toc_starts[toc_page+1] : toc_visible.size();
    int natural_height = 0;
    for (auto row = begin; row < end; ++row) natural_height += row_height(toc_visible[row]);
    const int spare = list_height - natural_height, rows = static_cast<int>(end - begin);
    const int stretch = spare > 0 && spare < minimum_row ? spare : 0;
    const bool paged = toc_starts.size() > 1;
    int y = list_top;
    for (std::size_t row = begin; row < end; ++row) {
        const auto i = toc_visible[row];
        const auto &item = toc[i];
        const int position_in_screen = static_cast<int>(row - begin);
        const int h = row_height(i) + stretch / rows + (position_in_screen < stretch % rows ? 1 : 0);
        const int indent = std::min<int>(item.depth, 3) * 32;
        const bool selected = i == current, parent = toc_parent(i), located = !selected && contents_jump_located == i;
        const std::uint8_t ink = selected ? 15 : 1;
        if (selected) canvas.fill_rect(0, y, 684, h, 1);
        if (located) canvas.fill_rect(0, y, 8, h, 1);
        title_lines(body, item.label, 24 + indent, y + (h - title_height(i)) / 2, title_width(i),
                    item.depth ? 22 : 25, selected, 2, ink);
        const int percent = toc_percent(i);
        const auto position = selected ? book_percent() : located ? target_label :
                              percent < 0 ? std::string() : std::to_string(percent) + "%";
        const int right = parent ? 564 : 660;
        const int width = text_width(selected ? ui_bold : ui, position, 21);
        text(selected ? ui_bold : ui, position, right - width,
             top_for_middle(selected ? ui_bold : ui, 21, y + h / 2),
             21, width + 2, selected ? 15 : located ? 1 : 3, false);
        if (parent) {
            std::size_t count = 0;
            for (auto j = i + 1; j < toc.size() && toc[j].depth > item.depth; ++j) ++count;
            canvas.fill_rect(574, y + 12, 2, h - 24, selected ? 15 : 9);
            const int cx = 594, cy = y + h / 2;
            if (toc_collapsed.count(i)) {
                canvas.line(cx - 3, cy - 6, cx + 3, cy, ink, 3);
                canvas.line(cx + 3, cy, cx - 3, cy + 6, ink, 3);
            } else {
                canvas.line(cx - 6, cy - 3, cx, cy + 3, ink, 3);
                canvas.line(cx, cy + 3, cx + 6, cy - 3, ink, 3);
            }
            center_font(selected ? ui_bold : ui, std::to_string(count), 608, top_for_middle(ui, 22, cy), 52, 22, ink, false);
            hits.push_back({574, y, 110, h, TocToggleBase + static_cast<int>(i)});
        }
        if (!selected && !(paged && y + h >= footer_zone - 2)) canvas.fill_rect(24, y + h - 1, 636, 1, 9);
        hits.push_back({0, y, parent ? 574 : 684, h, TocBase + static_cast<int>(i)});
        y += h;
    }
    footer_bar("", toc_page, toc_starts.size());
}

}
