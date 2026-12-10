#include "app_impl.h"

namespace pico_page {

namespace {
constexpr const char* kPracticePages[] = {
    "清晨，窗外下起了小雨。她把椅子挪到窗边，翻开那本读了一半的书。雨声很轻，纸上的字也显得安静。",
    "读到一半，她停下来，想起前面某一章的情节。往回翻几页，答案就在那里，和记忆里的稍有不同。",
    "雨停的时候，书也读到了最后一页。她合上书，想了想明天要读什么。",
};
constexpr int kPracticePageCount = sizeof(kPracticePages) / sizeof(kPracticePages[0]);
constexpr const char* kToolPurposes[] = {
    "跳到任意章节。", "调整字号、行距、边距和字体。", "与 KOReader 同步阅读位置。", "设置多久全刷一次屏幕。", "立即全刷，清除残影。",
};
}

void ReaderApp::Impl::start_onboarding(bool from_help) {
    onboarding_from_help = from_help;
    message.clear();
    settings.language = i18n::Language::English;
    onboarding_step = OnboardingStep::Welcome;
    ui.open_fallback();
    draw_onboarding();
}

void ReaderApp::Impl::start_practice() {
    onboarding_step = OnboardingStep::Practice;
    onboarding_task = OnboardingTask::Next;
    onboarding_page = 0;
    onboarding_tool = 0;
    onboarding_tools_open = false;
}

void ReaderApp::Impl::finish_onboarding() {
    if (onboarding_from_help) {
        help_page = 0;
        draw_help();
    } else {
        if (card_available) {
            const auto snapshot = store.settings_snapshot();
            auto values = snapshot.config.settings;
            values.onboarding_done = true;
            values.onboarding_in_progress = false;
            std::string detail;
            if (store.apply_settings(snapshot, values, false, detail) == StoreStatus::Ok) {
                settings.onboarding_done = true;
                settings.onboarding_in_progress = false;
            }
        }
        draw_library();
    }
    overlay();
}

void ReaderApp::Impl::draw_turn_regions(int x, int y, int width, int height, int selected, std::uint8_t divider) {
    const int edges[] = {0, width * 205 / 684, width * 479 / 684, width};
    for (int i = 0; i < 3; ++i) {
        const int left = x + edges[i], w = edges[i + 1] - edges[i];
        canvas.fill_rect(left, y, w, height, selected == HelpPrevious + i ? 1 : 15);
        if (i) canvas.line(left, y, left, y + height - 1, divider, 2);
    }
}

void ReaderApp::Impl::draw_onboarding() {
    view = View::Onboarding;
    hits.clear(); canvas.clear();
    const bool welcome = onboarding_step == OnboardingStep::Welcome;
    const bool practice = onboarding_step == OnboardingStep::Practice;
    const std::string finish = onboarding_from_help ? tr("返回使用说明") : tr("进入书库");
    const auto primary = [&](int id, const std::string& label, int y) {
        button(id, label, 36, y, 612, 96, true, 30, true);
    };
    const auto link = [&](const std::string& label, int x, int y, int w) {
        center(label, x, y, w, 26);
        const int width = text_width(label, 26), left = x + (w - width) / 2;
        canvas.line(left, y + 35, left + width, y + 35, 1);
    };
    if (onboarding_step == OnboardingStep::Language) {
        header(tr("选择语言 / Language"), onboarding_from_help ? Back : 0, tr("使用说明"));
        const int description_bottom = draw_language_choices();
        if (!message.empty()) title_lines(message, 36, description_bottom + 16, 612, 24, false, 3, 3);
        primary(OnboardingNext, tr("继续"), 1080);
        return;
    }
    if (welcome) {
        if (onboarding_from_help) {
            text("‹ " + std::string(tr("使用说明")), 28, 32, 28, 220);
            hits.push_back({0, 0, 248, 104, Back});
        }
        text("Welcome to", 36, 224, 26, 612, 3);
        text("Meta Page", 36, 276, 72, 612, 1, true);
        text("Metalio E-Ink4-Plus · v" + firmware_version(), 36, 368, 24, 612, 3);
        title_lines("Take a minute to learn page turns, side keys, and the reading toolbar.", 36, 430, 612, 30, false, 2);
        canvas.fill_rect(36, 560, 612, 3, 1);
        const char* items[] = {
            "3x3 touch zones & swipe gestures",
            "Side keys (AI, Vol+, Vol-) & bottom touch keys",
            "Customize keys, zones & Vibrate in Controls & Touch & Vibrate",
        };
        for (int i = 0; i < 3; ++i) {
            text(std::to_string(i + 1), 36, 588 + i * 88, 26, 52, 1, true);
            text(items[i], 96, 588 + i * 88, 24, 552);
            canvas.fill_rect(36, 652 + i * 88, 612, 2, 12);
        }
        primary(OnboardingStart, "Start quick tour", 968);
        link(onboarding_from_help ? finish : "Skip to Library", 36, 1106, 612);
        hits.push_back({36, 1080, 612, 88, OnboardingFinish});
        return;
    }
    text(practice ? "1 / 2" : "2 / 2", 36, 32, 26);
    canvas.line(0, 103, 683, 103, 1, 3);
    if (practice) {
        draw_practice(finish);
        return;
    }
    text("Last step", 648 - text_width("Last step", 26), 32, 26, 200, 5);
    text("What's in the toolbar", 36, 144, 34, 612, 1, true);
    title_lines("Tap top-center while reading to open the toolbar; tap outside to close.", 36, 200, 612, 26, false, 3, 3);
    const int ids[] = {Contents, Typography, Sync, Refresh, FullRefresh};
    const char* names[] = {tr("目录"), tr("排版"), tr("同步"), tr("刷新模式"), tr("全刷")};
    outline(36, 360, 612, 136, 3);
    for (int i = 0; i < 5; ++i) {
        const int x = 36 + i * 612 / 5, right = 36 + (i + 1) * 612 / 5;
        if (i) canvas.line(x, 360, x, 495, 1, 2);
        tool_icon(ids[i], (x + right) / 2, 402);
        const auto label = ids[i] == Refresh && text_width(names[i], 20) > right - x - 16 ? tr("模式") : names[i];
        center(label, x, 442, right - x, i == 3 ? 20 : 22);
    }
    const char* labels[] = {tr("目录"), tr("排版"), tr("同步"), tr("全刷")};
    const char* descriptions[] = {tr("跳到任意章节"), tr("字号、行距、边距、字体"), tr("在其他设备上接着读"), tr("屏幕有残影时用")};
    int label_width = 96;
    for (const auto* label : labels) label_width = std::max(label_width, text_width(label, 26) + 20);
    for (int i = 0; i < 4; ++i) {
        const int y = 560 + i * 76;
        text(labels[i], 36, y + 18, 26, label_width - 12, 1, true);
        const int text_height = title_lines(descriptions[i], 36 + label_width, y, 612 - label_width, 26, false, 2, 1, false);
        title_lines(descriptions[i], 36 + label_width, y + (76 - text_height) / 2, 612 - label_width, 26);
        canvas.line(36, y + 75, 648, y + 75, 12);
    }
    center("Customize keys, 3x3 touch & Vibrate in Controls & Touch & Vibrate", 36, 1016, 612, 20, 3);
    primary(OnboardingFinish, finish, 1072);
}

void ReaderApp::Impl::draw_practice(const std::string& finish) {
    const auto label = onboarding_from_help ? finish : tr("跳过");
    const int label_width = text_width(label, 26);
    text(label, 648 - label_width, 32, 26);
    canvas.line(648 - label_width, 67, 648, 67, 1);
    hits.push_back({342, 0, 342, 104, OnboardingFinish});
    std::string title, hint;
    if (onboarding_tools_open && onboarding_tool) {
        const auto index = std::find(std::begin(kToolbarIds), std::end(kToolbarIds), onboarding_tool) - std::begin(kToolbarIds);
        title = tr(kToolbarLabels[index]);
        hint = trf("{purpose}练习中不会打开。", {{"purpose", tr(kToolPurposes[index])}});
    } else if (onboarding_tools_open) {
        title = tr("收起工具栏"); hint = tr("点工具栏以外的任意位置。");
    } else switch (onboarding_task) {
    case OnboardingTask::Next:
        title = "Next page";
        hint = "Tap any shaded zone (anywhere except top-center), swipe left, or press Vol-.";
        break;
    case OnboardingTask::Previous:
        title = "Previous page";
        hint = "Swipe right anywhere on the screen, or press Vol+ (volume up).";
        break;
    case OnboardingTask::OpenTools:
        title = "Open toolbar";
        hint = "Tap the top-center zone. Contents, layout, frontlight, and sync are inside.";
        break;
    default:
        title = "Practice complete";
        hint = "Keep testing the controls, or tap Next to continue.";
        break;
    }
    text(title, 36, 128, 34, 612, 1, true);
    title_lines(hint, 36, 184, 612, 26, false, 2, 3);
    canvas.line(0, 264, 683, 264, 1, 2);
    wrapped(tr(kPracticePages[onboarding_page]), 36, 304, 612, 30);
    if (onboarding_task <= OnboardingTask::OpenTools && !onboarding_tools_open) {
        const int gx = 162, gy = 688, gw = 360, gh = 336;
        if (onboarding_task == OnboardingTask::Previous) {
            // Previous page uses Swipe right or Vol+ (no tap zone on the 3x3 grid).
            outline(gx, gy + 72, gw, 168, 2, 1);
            center("Swipe right", gx, gy + 114, gw, 28, 1, true);
            center("or press Vol+ (volume up)", gx, gy + 162, gw, 22, 3);
        } else {
            outline(gx, gy, gw, gh, 2, 1);
            const bool tools_hl = onboarding_task == OnboardingTask::OpenTools;
            const bool next_hl = onboarding_task == OnboardingTask::Next;
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 3; ++c) {
                    const int cx = gx + gw * c / 3;
                    const int cy = gy + gh * r / 3;
                    const int cw = gw * (c + 1) / 3 - gw * c / 3;
                    const int ch = gh * (r + 1) / 3 - gh * r / 3;
                    const bool is_tools = (r == 0 && c == 1);
                    const bool hl = is_tools ? tools_hl : next_hl;
                    if (hl) canvas.fill_rect(cx + 2, cy + 2, cw - 3, ch - 3, 1);
                    if (is_tools)
                        center("Toolbar", cx, cy + ch / 2 - 12, cw, 22, hl ? 15 : 3, hl);
                    else if (r == 1 && c == 1)
                        center("Next ›", cx, cy + ch / 2 - 12, cw, 22, hl ? 15 : 5, hl);
                }
            }
            for (int i = 1; i < 3; ++i) {
                canvas.line(gx + gw * i / 3, gy, gx + gw * i / 3, gy + gh - 1, 10, 2);
                canvas.line(gx, gy + gh * i / 3, gx + gw - 1, gy + gh * i / 3, 10, 2);
            }
        }
    }
    canvas.line(0, 1064, 683, 1064, 1, 3);
    const bool last = onboarding_page + 1 == kPracticePageCount;
    if (onboarding_tools_open) draw_toolbar();
    else if (onboarding_task == OnboardingTask::Done) button(OnboardingNext, tr("下一步"), 36, 1088, 612, 96, true, 30, true);
    else {
        center(last ? tr("最后一页，再往后翻进入下一步") : trf("第 {page} / {total} 页", {{"page", std::to_string(onboarding_page + 1)}, {"total", std::to_string(kPracticePageCount)}}), 0, 1092, 684, 24, 3);
        center("AI Refresh · Vol+ Prev · Vol- Next", 0, 1144, 684, 22, 3);
    }
}

void ReaderApp::Impl::onboarding_input(const AppInput& input) {
    if (input.queued) return;
    if (!input.touch && input.event.input == Input::K2) { force_refresh(); return; }
    int hit_id = 0;
    if (input.touch)
        for (const auto& hit : hits) if (hit.contains(input.x, input.y)) { hit_id = hit.id; break; }
    if (onboarding_step == OnboardingStep::Language && (hit_id == LanguageSimplified || hit_id == LanguageTraditional || hit_id == LanguageEnglish)) {
        const auto language = hit_id == LanguageEnglish ? i18n::Language::English :
            hit_id == LanguageTraditional ? i18n::Language::TraditionalChinese : i18n::Language::SimplifiedChinese;
        const auto snapshot = store.settings_snapshot();
        if (language == settings.language && language == snapshot.config.settings.language && message.empty()) return;
        save_language(snapshot, language, !onboarding_from_help);
        draw_onboarding(); overlay(); return;
    }
    if (hit_id == OnboardingFinish) { finish_onboarding(); return; }
    const auto action = input.touch ? Action::None : map_input(Context::Reading, input.event.input);
    if (onboarding_step == OnboardingStep::Language) {
        if (onboarding_from_help && hit_id == Back) { finish_onboarding(); return; }
        if (hit_id != OnboardingNext && action != Action::NextPage) return;
        message.clear();
        onboarding_step = OnboardingStep::Welcome;
    } else if (onboarding_step == OnboardingStep::Welcome) {
        if (onboarding_from_help && hit_id == Back) { finish_onboarding(); return; }
        else if (hit_id == OnboardingStart || action == Action::NextPage) start_practice();
        else return;
    } else if (onboarding_step == OnboardingStep::Tools) {
        if (action == Action::NextPage) finish_onboarding();
        return;
    } else if (hit_id == OnboardingNext) {
        onboarding_step = OnboardingStep::Tools;
    } else if (onboarding_tools_open) {
        if (!input.touch || (!hit_id && input.y < 104) || (hit_id && hit_id == onboarding_tool)) return;
        onboarding_tool = hit_id;
        if (!hit_id) {
            onboarding_tools_open = false;
            if (onboarding_task == OnboardingTask::CloseTools) onboarding_task = OnboardingTask::Done;
        }
    } else {
        auto turn = action;
        if (input.touch && input.y >= 104) {
            const bool top_center = input.x >= 205 && input.x < 479 && input.y < 460;
            const bool diagram_tools = onboarding_task != OnboardingTask::Previous &&
                                       input.x >= 282 && input.x < 402 && input.y >= 688 && input.y < 800;
            if (top_center || diagram_tools) turn = Action::OpenTools;
            else turn = Action::NextPage;
        }
        if (turn == Action::OpenTools) {
            onboarding_tools_open = true;
            if (onboarding_task == OnboardingTask::OpenTools) onboarding_task = OnboardingTask::CloseTools;
        } else if (turn == Action::NextPage) {
            if (onboarding_page + 1 == kPracticePageCount) onboarding_step = OnboardingStep::Tools;
            else ++onboarding_page;
            if (onboarding_task == OnboardingTask::Next) onboarding_task = OnboardingTask::Previous;
        } else if (turn == Action::PreviousPage && onboarding_page > 0) {
            --onboarding_page;
            if (onboarding_task == OnboardingTask::Previous) onboarding_task = OnboardingTask::OpenTools;
        } else return;
    }
    draw_onboarding(); overlay();
}
}
