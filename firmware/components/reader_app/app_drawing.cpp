#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::text(const std::string &value, int x, int top, int size, int max_width,
          std::uint8_t gray, bool bold) {
    text(bold ? ui_bold : ui, value, x, top, size, max_width, gray, false);
}

void ReaderApp::Impl::text(graphics::Font& font, const std::string& value, int x, int top, int size,
          int max_width, std::uint8_t gray, bool bold) {
    const FontSizeRestore restore(font, &font == &body);
    if (!font.set_pixel_size(size))
        return;
    const int baseline = top + font.metrics().ascender;
    const auto scalars = decode_utf8(value);
    std::vector<int> widths;
    int total = 0;
    for (auto scalar : scalars) {
        const int width = font.advance(scalar);
        widths.push_back(width);
        total += width;
    }
    const int ellipsis = font.advance(U'…');
    const bool clipped = total > max_width;
    int used = 0;
    for (std::size_t i = 0; i < scalars.size(); ++i) {
        if (used + widths[i] > (clipped ? max_width - ellipsis : max_width)) {
            font.draw(canvas, U'…', x + used, baseline, gray, bold);
            break;
        }
        font.draw(canvas, scalars[i], x + used, baseline, gray, bold);
        used += widths[i];
    }
}

int ReaderApp::Impl::title_lines(const std::string &value, int x, int y, int width, int size, bool bold, int max_rows,
                std::uint8_t gray, bool draw, bool centered, int line_height_override) {
    return title_lines(bold ? ui_bold : ui, value, x, y, width, size, false, max_rows, gray, draw, centered, line_height_override);
}

int ReaderApp::Impl::title_lines(graphics::Font& font, const std::string &value, int x, int y, int width, int size,
                                bool bold, int max_rows, std::uint8_t gray, bool draw, bool centered,
                                int line_height_override) {
    const FontSizeRestore restore(font, &font == &body);
    if (!font.set_pixel_size(size)) return 0;
    const auto metrics = font.metrics();
    const int line_height = line_height_override > 0 ? line_height_override
        : (&font == &ui ? size + 8 : std::max(size + 8, metrics.ascender + metrics.descender));
    const auto scalars = decode_utf8(value);
    const auto closing = [](char32_t c) {
        return std::u32string_view(U"，。！？、：；）】》」』〉’”﹐﹑﹒﹔﹕﹖﹗﹚﹜﹞｡､｣,.!?;:)]}").find(c) != std::u32string_view::npos;
    };
    const auto opening = [](char32_t c) {
        return std::u32string_view(U"（【《「『〈‘“([{«").find(c) != std::u32string_view::npos;
    };
    std::size_t begin = 0;
    int rows = 0;
    for (; begin < scalars.size() && rows < max_rows; ++rows) {
        if (rows > 0) {
            while (begin < scalars.size() && scalars[begin] == U' ') ++begin;
            if (begin >= scalars.size()) break;
        }
        std::size_t end = begin;
        int used = 0;
        while (end < scalars.size()) {
            const int advance = font.advance(scalars[end]), run = run_width(font, scalars, end);
            if (end > begin && (used + advance > width ||
                (rows + 1 < max_rows && run <= width && used + run > width))) break;
            if (used + advance > width) break;
            used += advance;
            ++end;
        }
        const bool ellipsis = rows + 1 == max_rows && end < scalars.size();
        if (ellipsis) {
            const int mark = font.advance(U'…');
            while (end > begin && used + mark > width) used -= font.advance(scalars[--end]);
        } else if (end < scalars.size()) {
            while (end > begin + 1 && closing(scalars[end])) --end;
            while (end > begin + 1 && opening(scalars[end - 1])) --end;
        }
        std::size_t draw_end = end;
        if (!ellipsis) {
            while (draw_end > begin && scalars[draw_end - 1] == U' ') --draw_end;
        }
        int row_width = ellipsis ? font.advance(U'…') : 0;
        if (centered) for (auto i = begin; i < draw_end; ++i) row_width += font.advance(scalars[i]);
        int offset = centered ? std::max(0, (width - row_width) / 2) : 0;
        const int baseline = y + metrics.ascender + rows * line_height;
        for (auto i = begin; i < draw_end; ++i) {
            if (draw) font.draw(canvas, scalars[i], x + offset, baseline, gray, bold);
            offset += font.advance(scalars[i]);
        }
        if (ellipsis && draw) font.draw(canvas, U'…', x + offset, baseline, gray, bold);
        if (ellipsis || end == begin) { ++rows; break; }
        begin = end;
    }
    return rows ? metrics.ascender + metrics.descender + (rows - 1) * line_height : 0;
}

std::pair<std::uint64_t, std::uint64_t> ReaderApp::Impl::estimated_position(std::size_t index, const sync::PartPosition &at) const {
    const auto &spine = document.spine();
    const std::uint64_t size = at.part_scalars, end = std::min(at.offset, at.part_scalars);
    std::uint64_t read = 0, total = 0;
    for (std::size_t i = 0; i < spine.size(); ++i) {
        if (!spine[i].linear) continue;
        total += spine[i].bytes;
        if (i < index) read += spine[i].bytes;
        else if (i == index && size) {
            if (txt_name(book_path)) {
                const auto &offsets = document.metadata().txt_offsets;
                std::uint64_t begin = static_cast<std::uint64_t>(at.part) * kTxtPartBytes, span = kTxtPartBytes;
                if (at.part + 1 < offsets.size()) {
                    begin = offsets[at.part];
                    span = offsets[at.part + 1] - begin;
                }
                begin = std::min<std::uint64_t>(begin, spine[i].bytes);
                span = std::min<std::uint64_t>(span, spine[i].bytes - begin);
                read += begin + span * end / size;
                continue;
            }
            const std::uint64_t parts = at.part + (at.last_part ? 1 : 2);
            const std::uint64_t within = at.part * size + end;
            read += spine[i].bytes * within / (parts * size);
        }
    }
    return {read, total};
}

void ReaderApp::Impl::reading_header(bool panel) {
    canvas.fill_rect(0, 0, 684, 104, 15);
    const std::string back_word = panel ? tr("正文") : tr("书库");
    constexpr int back_font_px = 24;
    const int back_word_w = text_width(ui, back_word, back_font_px);
    const int divider_x = std::max(146, 54 + back_word_w + 22);
    // Crisp chevron '<'
    for (int t = 0; t < 2; ++t) {
        canvas.line(34 + t, 51, 46 + t, 39, 1, 2);
        canvas.line(34 + t, 51, 46 + t, 63, 1, 2);
    }
    text(ui, back_word, 56, top_for_middle(ui, back_font_px, 51), back_font_px, divider_x - 68, 1, false);
    canvas.fill_rect(divider_x, 22, 2, 58, 9);
    hits.push_back({0, 0, divider_x, 104, panel ? Back : Library});

    const bool tools_open = view == View::Tools;
    const int content_left = divider_x + 24;
    const int content_right = tools_open ? 592 : 660;
    const int content_w = std::max(0, content_right - content_left);

    const auto title = reading_footer::display_label(document.metadata().title);
    bool title_use_body = false;
    for (const auto scalar : decode_utf8(title)) {
        if (ui_bold.missing(scalar) && body.contains(scalar)) {
            title_use_body = true;
            break;
        }
    }
    auto& title_font = title_use_body ? body : ui_bold;
    text(title_font, title, content_left, top_for_middle(title_font, 29, 36), 29, content_w, 1, title_use_body);

    const std::string sub = chapter_label() + " · " + book_percent();
    bool sub_use_body = false;
    for (const auto scalar : decode_utf8(sub)) {
        if (ui.missing(scalar) && body.contains(scalar)) {
            sub_use_body = true;
            break;
        }
    }
    auto& sub_font = sub_use_body ? body : ui;
    text(sub_font, sub, content_left, top_for_middle(sub_font, 20, 72), 20, content_w, 3, false);

    if (tools_open) {
        const bool present = !page_bookmarks().empty();
        bookmark_ribbon(634, 32, 40, present);
        hits.push_back({592, 0, 92, 104, BookmarkToggle});
    }
    canvas.fill_rect(0, 102, 684, 2, 1);
}

void ReaderApp::Impl::tool_icon(int id, int cx, int cy) {
    if (id == Contents) {
        for (int y : {-10, 0, 10}) {
            canvas.fill_rect(cx - 16, cy + y - 2, 4, 4, 1);
            canvas.fill_rect(cx - 7, cy + y - 1, 23, 3, 1);
        }
    } else if (id == Typography) {
        center_font(ui_bold, "Aa", cx - 38, top_for_middle(ui_bold, 36, cy), 76, 36, 1, false);
    } else if (id == Sync) {
        // Two-arrow circular sync icon
        for (int y = -18; y <= 18; ++y) {
            for (int x = -18; x <= 18; ++x) {
                const int r2 = x * x + y * y;
                if (r2 < 182 || r2 > 272) continue;
                // Top arc: y <= -3, x from -14..+14; Bottom arc: y >= 3, x from -14..+14
                if ((y <= -3 && x >= -15 && x <= 15) || (y >= 3 && x >= -15 && x <= 15))
                    canvas.pixel(cx + x, cy + y, 1);
            }
        }
        // Top-left arrowhead (pointing down-left)
        canvas.line(cx - 15, cy - 4, cx - 15, cy - 14, 1, 3);
        canvas.line(cx - 15, cy - 4, cx - 5, cy - 5, 1, 3);
        // Bottom-right arrowhead (pointing up-right)
        canvas.line(cx + 15, cy + 4, cx + 15, cy + 14, 1, 3);
        canvas.line(cx + 15, cy + 4, cx + 5, cy + 5, 1, 3);
    } else if (id == Refresh) {
        // Half-filled contrast circle (right half filled black, left half outline)
        for (int y = -17; y <= 17; ++y) {
            for (int x = -17; x <= 17; ++x) {
                const int r2 = x * x + y * y;
                if (r2 <= 289 && (x >= 0 || r2 >= 196)) canvas.pixel(cx + x, cy + y, 1);
            }
        }
    } else {
        // Circular single-arrow reload icon
        for (int y = -18; y <= 18; ++y) {
            for (int x = -18; x <= 18; ++x) {
                const int r2 = x * x + y * y;
                if (r2 < 182 || r2 > 272) continue;
                // Open gap on upper-right side (x > 5 && y > -4 && y < 10)
                if (x > 6 && y >= -2 && y <= 10) continue;
                canvas.pixel(cx + x, cy + y, 1);
            }
        }
        // Arrowhead at top-right pointing clockwise
        canvas.line(cx + 13, cy - 5, cx + 13, cy - 15, 1, 3);
        canvas.line(cx + 13, cy - 5, cx + 3, cy - 6, 1, 3);
    }
}

}
