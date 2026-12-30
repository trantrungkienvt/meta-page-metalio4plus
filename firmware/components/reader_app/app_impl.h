#pragma once

#include "content_cache.h"
#include "pico_page/i18n.h"
#include "content_job.h"
#include "library_listing.h"
#include "chapter_jump.h"
#include "help_content.h"
#include "font_error_message.h"
#include "reading_footer.h"
#include "pico_page/stage_timer.h"
#include "pico_page/host_work_probe.h"
#include "pico_page/app.h"
#include "battery_history.h"
#include "usage_history.h"
#include "pico_page/document.h"
#include "pico_page/provision.h"
#include "pico_page/store.h"
#include "pico_page/update.h"
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <functional>
#include <map>
#include <set>
#include <sys/stat.h>
#include <utility>
#ifdef ESP_PLATFORM
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#endif

namespace pico_page {
void rtc_book_identity_save(const std::string& path, off_t size, time_t modified, ino_t inode,
                            const DocumentMetadata& metadata);
void rtc_book_identity_clear();
bool rtc_book_identity_load(std::string& path_out, off_t& size_out, time_t& mod_out, ino_t& ino_out,
                            DocumentMetadata& meta_out);
namespace app_detail {
using graphics::decode_utf8;
inline constexpr int footer_top = 1172, toolbar_top = 1080;
inline constexpr int fullscreen_margin_y_px = 16;
inline constexpr int fullscreen_notice_top = 1216 - fullscreen_margin_y_px + 2;
inline constexpr std::size_t kSleepWaitFooterBytes = 342U * (1216U - footer_top);
inline constexpr char kProjectHome[] = "trantrungkienvt.github.io/meta-page-metalio4plus";
inline constexpr int viewer_left = 24, viewer_top = 104, viewer_width = 636, viewer_height = 1088;
inline constexpr int viewer_toolbar_height = 96, viewer_action_left = 456;
inline constexpr int viewer_contrast_levels = 3;
inline constexpr auto inline_image_delay = std::chrono::milliseconds(250);
inline constexpr auto dictionary_loading_panel_delay = std::chrono::milliseconds(500);
inline constexpr std::size_t kMaxScannedFonts = 256;
inline constexpr std::size_t kMaxFontChoices = kMaxScannedFonts + 1;
inline constexpr const char* kSleepFallbackNotice = "本次使用简洁屏保";
inline constexpr const char *content_revision = "epub-native-v1";
struct FontSizeRestore {
    graphics::Font* font;
    int pixels;
    FontSizeRestore(graphics::Font& value, bool restore)
        : font(restore ? &value : nullptr), pixels(value.pixel_size()) {}
    ~FontSizeRestore() { if (font && pixels > 0 && font->pixel_size() != pixels) font->set_pixel_size(pixels); }
};

struct Hit {
    int x, y, w, h, id;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};
enum Control {
    Back = 1,
    Library,
    Tools,
    Contents,
    Typography,
    Refresh,
    FullRefresh,
    Settings,
    Import,
    Sync,
    Prev,
    Next,
    FontSize,
    LineHeight,
    Margin,
    Apply,
    Scope,
    FontChoice,
    FontWeight,
    Gap,
    Indent,
    Defaults,
    FullscreenToggle, EmbeddedFontsToggle, ReadingLineOff, ReadingLineDash, ReadingLineDot, ReadingLineSpanToggle,
    AlignmentToggle,
    OriginalWeightLess,
    OriginalWeightMore,
    EpubLayoutUnified,
    EpubLayoutOriginal,
    TxtKeepLineBreaks,
    TxtReflowParagraphs,
    FontSizeLess,
    FontSizeMore,
    FontWeightLess,
    FontWeightMore,
    LineHeightLess,
    LineHeightMore,
    MarginLess,
    MarginMore,
    GapLess,
    GapMore,
    IndentLess,
    IndentMore,
    RefreshClear,
    RefreshBalanced,
    RefreshFast,
    SaveRetry,
    LibraryRetry,
    Dismiss,
    LinkReturn,
    SyncCheck,
    SyncJump,
    SyncUpload,
    SyncConfirm,
    UsbStart,
    UsbExit,
    UsbExitConfirm,
    UsbCancel,
    LibrarySort, LibraryFolders,
    LibraryList,
    LibraryGrid,
    RefreshAccept,
    RefreshInterval,
    PageEffects, EffectOff, EffectRipple, EffectDiagonal, EffectTouchPosition,
    IntervalLess,
    IntervalMore,
    IntervalSave,
    PowerSettings,
    BatterySettings,
    BatteryPowerOpen,
    BatteryClearHistory,
    StorageSettings,
    InputSettings,
    LanguageSettings, LanguageSimplified, LanguageTraditional, LanguageEnglish,
    SleepCover,
    SleepReading,
    SleepSimple,
    SleepLess,
    SleepMore,
    PowerOffLess,
    PowerOffMore,
    PowerSave,
    ClearCache,
    DetailOpen,
    DetailReset,
    DetailDelete,
    ManageConfirm,
    SyncSettings,
    LibraryView,
    WifiUpload,
    WifiUploadStation,
    PortalStop,
    WifiSettings,
    WifiToggle,
    Help, About, OnboardingReplay, OnboardingStart, OnboardingNext, OnboardingFinish,
    HelpPrevious, HelpTools, HelpNext, HelpPosition, HelpDevice,
    HelpKey1, HelpKey2, HelpKey3, ResumeDetails,
    SyncCancel,
    Retry,
    PowerMenu,
    PowerShutdown,
    PowerRestart,
    PowerCancel,
    PowerForce,
    BookmarkToggle,
    ContentsToc,
    ContentsBookmarks,
    ControlsSettings, ControlKeyVolUp, ControlKeyAi, ControlKeyVolDown,
    ControlTouchOrange, ControlTouchLeft, ControlTouchRight, ControlResetDefaults,
    ControlTouchZone0, ControlTouchZone1, ControlTouchZone2,
    ControlTouchZone3, ControlTouchZone4, ControlTouchZone5,
    ControlTouchZone6, ControlTouchZone7, ControlTouchZone8,
    ControlVibrateToggle, ControlDoubleTapAction, ControlDoubleTapSensitivity,
    StatusBarSettings, StatusBarReadingToggle, StatusBarHeaderMode, StatusBarHeaderClock,
    StatusBarFooterPosition, StatusBarFooterBattery, StatusBarProgressBar,
    StatusBarProgressThickness, StatusBarResetDefaults,
    FinishedNextBook,
    EntryBase = 256,
    TocBase = 1000,
    TocToggleBase = 10000,
    LinkBase = 20000,
    DetailBase = 30000,
    BookmarkBase = 40000,
    WifiConnect = 50000, WifiDisconnect, WifiManage, WifiForget, WifiForgetConfirm,
    WifiModeOpen, WifiModeAuto, WifiAdd, WifiRescan, WifiManualName, WifiUpdatePassword,
    WifiJoinCancel, WifiJoinRetry, WifiJoinEdit, WifiJoinList, WifiJoinDone,
    SyncEnable, SyncOnceAuto, SyncAccount, SyncStay, ContinueOffline,
    AccountEndpoint, AccountUser, AccountPassword, AccountVerify, AccountCancel, AccountRemove, AccountRemoveConfirm,
    EntryClear, EntryMask, EntryDefault,
    WifiClock, WifiClockCancel, SyncClockEnable, SyncSubProgress, SyncSubClock,
    WifiSavedBase = 50100, WifiModeBase = 50200, WifiNearbyBase = 50300,
    SleepCustom = 51000, SleepRotation, SleepChoose, SleepRefresh, SleepOverlay, SleepPreview,
    SleepCollage, SleepCollageRecent, SleepCollageRandom, SleepCollageTitle, SleepCollagePreview,
    SleepCollageStyleGrid, SleepCollageStyleStack, SleepCollageStyleFilm,
    LockScreenBase = 52000,
    UpdateOpen = 53000, UpdateCheck, UpdateNotes, UpdateStart, UpdateConfirm, UpdateCancel,
    UpdateRetry, UpdateLater, UpdateRestart, UpdateDismiss, UpdateChannelStable, UpdateChannelBeta,
    FontEntryBase = 54000, FontAccept = 54300, FontCancel,
    DictionaryOpen = 55000, DictionaryScan, DictionaryClose, DictionaryExpand, DictionaryRetry,
    DictionarySources, DictionaryNextEntry, DictionaryStart = 55008, DictionaryEnd, DictionaryManage,
    FrontlightToggle = 56000, FrontlightBrightDown, FrontlightBrightUp,
    FrontlightWarmDown, FrontlightWarmUp,
    FrontlightCoolPreset, FrontlightNeutralPreset, FrontlightWarmPreset,
    DarkModeToggle, AntiAliasingToggle, FrontlightBrightSlider, FrontlightWarmSlider,
    DictionaryPreviousSource, DictionaryNextSource,
    DictionaryStartPrevious, DictionaryStartNext, DictionaryEndPrevious, DictionaryEndNext,
    DictionaryToggleBase = 56000, DictionaryUpBase = 56100, DictionaryDownBase = 56200, DictionarySourceBase = 56400,
    StatisticsOpen = 57000, StatisticsOpenBook, StatisticsCalendar, StatisticsBooks, StatisticsSettings,
    StatisticsUnknown, StatisticsToggle, StatisticsMinDown, StatisticsMinUp,
    StatisticsMaxDown, StatisticsMaxUp, StatisticsApply, StatisticsClear, StatisticsConfirm, StatisticsRetry,
    StatisticsMonthBase = 57100, StatisticsDayBase = 57200, StatisticsBookBase = 57300,
    ContentsJumpOpen = 58000, ContentsJumpBack, ContentsJumpChapter, ContentsJumpPercent,
    ContentsJumpMinus, ContentsJumpPlus, ContentsJumpLocate, ContentsJumpGo, ContentsJumpClear, ContentsJumpBackspace,
    ContentsJumpDigit0, ContentsJumpDigit1, ContentsJumpDigit2, ContentsJumpDigit3, ContentsJumpDigit4,
    ContentsJumpDigit5, ContentsJumpDigit6, ContentsJumpDigit7, ContentsJumpDigit8, ContentsJumpDigit9,
    FileExplorerOpen = 59000, FileExplorerUp, FileExplorerRefresh, FileExplorerDeleteCancel, FileExplorerDeleteConfirm,
    FileExplorerActionClose, FileExplorerRename, FileExplorerCopy, FileExplorerMove, FileExplorerDeleteOpen,
    FileExplorerPaste, FileExplorerClipboardCancel, FileExplorerNewFolder,
    FileExplorerRowBase = 59100, FileExplorerDelBase = 59500,
    DownloadFontsOpen = 60000, DownloadFontsRefresh, DownloadFontsCancel,
    DownloadFontsPrevPage, DownloadFontsNextPage,
    DownloadFontsGetBase = 60100, DownloadFontsFallbackBase = 60200, DownloadFontsDeleteBase = 60300,
    VcomDown = 60400, VcomUp, VcomSlider, VcomReset, VcomRead,
    ScreenAlignOpen = 60420, ScreenAlignUp, ScreenAlignDown, ScreenAlignLeft, ScreenAlignRight,
    ScreenAlignReset, ScreenAlignSave, ScreenAlignCancel,
    LibraryJump = 60450, LibraryJumpClose, LibraryJumpPageBase = 60500,
    StatusBarDropdownClose = 62000, StatusBarDropdownOptionBase = 62010,
    ControlsDropdownClose = 62020, ControlsDropdownOptionBase = 62025,
    BatteryHourlyOpen = 62040, UsageDayPrev, UsageDayNext, UsageHourBase = 62050
};
static_assert(ContentsBookmarks < EntryBase);
struct PageEffectChoice {
    PageEffect effect;
    const char* title;
    const char* description;
};
inline constexpr PageEffectChoice page_effect_choices[] = {
    {PageEffect::Off, "关闭", "沿用当前刷新模式"},
    {PageEffect::Ripple, "水波纹", "条带依次展开，翻页可能更慢"},
    {PageEffect::Diagonal, "斜掠", "从页角斜向展开，翻页可能更慢"},
    {PageEffect::TouchPosition, "随点按位置", "上下斜掠，中部和按键水平展开"},
};
static_assert(std::size(page_effect_choices) == EffectTouchPosition - EffectOff + 1);
inline std::string basename(const std::string &path) {
    const auto i = path.find_last_of('/');
    return path.substr(i == std::string::npos ? 0 : i + 1);
}
inline bool txt_name(std::string name) {
    for (auto &c : name)
        if (c >= 'A' && c <= 'Z') c += 32;
    return name.size() > 4 && name.substr(name.size() - 4) == ".txt";
}
inline const char* revision_for(const std::string& path, const DocumentMetadata& metadata) {
    return txt_name(path) ? txt_content_revision(metadata.txt_encoding) : content_revision;
}
inline std::string snippet(std::u32string_view text, std::size_t limit) {
    std::string result;
    std::size_t count = 0;
    bool space = false;
    for (char32_t c : text) {
        if (count == limit) break;
        if (c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) continue;
        if (c < 0x20 || c == 0x7f || c == U' ' || c == 0x3000 || c == 0x2028 || c == 0x2029 || c == 0xa0) {
            space = !result.empty();
            continue;
        }
        if (space) { result += ' '; ++count; space = false; if (count == limit) break; }
        if (c < 0x80) result += static_cast<char>(c);
        else if (c < 0x800) { result += static_cast<char>(0xc0 | (c >> 6)); result += static_cast<char>(0x80 | (c & 0x3f)); }
        else if (c < 0x10000) {
            result += static_cast<char>(0xe0 | (c >> 12)); result += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
            result += static_cast<char>(0x80 | (c & 0x3f));
        } else {
            result += static_cast<char>(0xf0 | (c >> 18)); result += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
            result += static_cast<char>(0x80 | ((c >> 6) & 0x3f)); result += static_cast<char>(0x80 | (c & 0x3f));
        }
        ++count;
    }
    return result;
}
}
using namespace app_detail;

struct ReaderApp::Impl final : DisplayBackend {
    std::string root, writer, book_path, folder, message, last_book;
    FileStore store;
    bool controlled_storage = false;
    struct VerifiedFile {
        off_t size;
        time_t modified;
        ino_t inode;
        DocumentMetadata identity;
        EpubDocument::VerifiedIndex book_index;
        std::uint64_t touched = 0;
    };
    static constexpr std::size_t kIdentityCacheSlots = 32;
#ifdef CONFIG_IDF_TARGET_ESP32S31
    static constexpr std::size_t kBookIndexCacheSlots = 8;
#else
    static constexpr std::size_t kBookIndexCacheSlots = 4;
#endif
    static constexpr std::size_t kBookIndexMaxEntries = 1024;
    std::uint64_t identity_touch = 0;
    std::map<std::string, VerifiedFile> identities;
    void clear_runtime_caches();
    void cache_verified_file(const std::string& path, off_t size, time_t modified, ino_t inode,
                             const EpubDocument& loaded) {
        auto index = loaded.spine().size() + loaded.toc().size() <= kBookIndexMaxEntries
            ? loaded.verified_epub_index() : EpubDocument::VerifiedIndex{};
        if (identities.size() >= kIdentityCacheSlots && !identities.count(path)) {
            auto oldest = std::min_element(identities.begin(), identities.end(),
                [](const auto& a, const auto& b) { return a.second.touched < b.second.touched; });
            if (oldest != identities.end()) identities.erase(oldest);
        }
        identities[path] = {size, modified, inode, loaded.metadata(), std::move(index), ++identity_touch};
        if (!txt_name(path)) {
            rtc_book_identity_save(path, size, modified, inode, loaded.metadata());
        }
        std::size_t retained_indexes = 0;
        for (const auto& item : identities) if (item.second.book_index) ++retained_indexes;
        while (retained_indexes > kBookIndexCacheSlots) {
            auto oldest = identities.end();
            for (auto it = identities.begin(); it != identities.end(); ++it) {
                if (!it->second.book_index) continue;
                if (oldest == identities.end() || it->second.touched < oldest->second.touched) oldest = it;
            }
            if (oldest == identities.end()) break;
            oldest->second.book_index.reset();
            --retained_indexes;
        }
    }
    bool open_document(const std::string& path, std::string& error) {
        struct stat before{}, after{};
        const auto full = root + "/" + path;
        const bool stat_ok = stat(full.c_str(), &before) == 0;
        const auto found = identities.find(path);
        const bool reuse = controlled_storage && stat_ok && found != identities.end() &&
            found->second.size == before.st_size && found->second.modified == before.st_mtime &&
            found->second.inode == before.st_ino;
        auto cached_index = reuse && found->second.book_index ? found->second.book_index :
            (path == book_path ? verified_reader_index() : EpubDocument::VerifiedIndex{});
        const bool opened = reuse ? document.open_verified(full, found->second.identity, error, {}, std::move(cached_index)) :
            document.open(full, error, {}, path == book_path ? document.book_index() : EpubDocument::VerifiedIndex{});
        if (!opened) { identities.erase(path); return false; }
        if (controlled_storage && stat_ok && stat(full.c_str(), &after) == 0 &&
            before.st_size == after.st_size && before.st_mtime == after.st_mtime && before.st_ino == after.st_ino) {
            cache_verified_file(path, after.st_size, after.st_mtime, after.st_ino, document);
        }
        return true;
    }
    graphics::Canvas canvas;
    graphics::Font ui, body;
    graphics::Font ui_bold{256U * 1024, 2048};
    graphics::Font library_font{128U * 1024, 1024};
    std::string library_font_path;
    bool library_uses_body = false, library_font_reload = true;
    Display display{*this};
    Session session{display};
    ReadingStatistics statistics_collector;
    StatisticsOptions statistics_options;
    std::shared_ptr<const StatisticsReport> statistics_report;
    StoreStatus statistics_status = StoreStatus::Ok;
    std::uint64_t statistics_resolved_id = 0;
    bool statistics_loading = false, statistics_save_failed = false;
    bool statistics_redraw = false, statistics_running = false, statistics_flush_requested = false;
    bool statistics_resume_open = false, statistics_confirmed = false;
    bool statistics_serial_transfer = false, statistics_lost_on_handoff = false, statistics_sleep_flushed = false;
    std::uint64_t statistics_writer = 0, statistics_mount = 1, statistics_generation = 0;
    std::uint64_t statistics_book = 0, statistics_session = 0, statistics_layout = 0, statistics_revision = 0;
    std::uint64_t statistics_next_sample_ms = 0, statistics_retry_ms = 0, statistics_commit_after_ms = 0;
    std::map<std::uint64_t, StatisticsBookSource> statistics_sources;
    std::shared_ptr<StatisticsWork> statistics_pending;
    std::optional<std::pair<View, int>> statistics_waiting_control;
    StatisticsQuery statistics_last_query;
    std::optional<StatisticsBookSource> statistics_lookup;
#ifndef ESP_PLATFORM
    std::function<StatisticsClock()> statistics_test_clock;
#endif
    std::uint64_t statistics_milliseconds() const;
    void defer_statistics_commit() { statistics_commit_after_ms = statistics_milliseconds() + background_idle_ms; }
    StatisticsClock statistics_now() const;
    void adopt_statistics_options(StatisticsOptions options);
    void open_statistics_book();
    bool statistics_body_visible() const;
    void pause_statistics();
    void resume_statistics();
    void confirm_statistics_body(const Frame& frame);
    void run_statistics(bool allow_start, bool idle);
    bool statistics_worker_idle();
    bool flush_statistics_for_handoff();
    void start_statistics_work(std::shared_ptr<StatisticsWork> work);
    void retire_statistics_mount();
    void complete_statistics_work(StatisticsWork& work);
    std::shared_ptr<StatisticsWork> statistics_batch();
    void request_statistics(StatisticsQuery query, std::optional<StatisticsBookSource> lookup = {});
    void cancel_statistics_query();
    std::optional<StatisticsWork::Kind> statistics_mutation() const;
    bool statistics_mutating() const { return statistics_mutation().has_value(); }
    void save_statistics_options(StatisticsOptions options);
    void clear_statistics(std::uint64_t book_id);
    void redraw_statistics_when_ready();

    InputRouter router;
    EpubDocument document;
    EpubDocument::VerifiedIndex verified_reader_index() const {
        const auto found = identities.find(book_path);
        if (!controlled_storage || found == identities.end() ||
            found->second.identity.book_id != document.metadata().book_id) return {};
        return document.verified_epub_index();
    }
    Chapter chapter;
    graphics::AuthorFonts author_fonts, counting_fonts;
    bool author_fonts_stable = true, author_fonts_released = false;
    void release_author_fonts() {
        author_fonts_released |= !author_fonts.faces.empty();
        author_fonts.clear();
        typography_preview.reset();
    }
    graphics::Page page;
    std::optional<graphics::Canvas> body_canvas;
    bool body_bookmarked = false;
    std::unique_ptr<graphics::Canvas> viewer_original;
    bool image_viewing = false;
    int image_contrast_level = 0;
    graphics::LayoutSpec body_spec;
    std::vector<Hit> body_links;
    void clear_body_cache() {
        body_canvas.reset(); body_links.clear(); viewer_original.reset();
        image_viewing = false; image_contrast_level = 0;
    }
    static bool same_layout(const graphics::LayoutSpec& a, const graphics::LayoutSpec& b) {
        return a.left == b.left && a.top == b.top && a.width == b.width && a.height == b.height &&
               a.font_px == b.font_px && a.line_height == b.line_height &&
               a.indent_chars == b.indent_chars && a.paragraph_gap == b.paragraph_gap && a.justify == b.justify &&
               a.original_weight_adjustment == b.original_weight_adjustment &&
               a.original_epub == b.original_epub && a.embedded_fonts == b.embedded_fonts &&
               a.reading_line == b.reading_line && a.reading_line_full == b.reading_line_full && a.txt_reflow == b.txt_reflow &&
               a.bleed_to_screen_top == b.bleed_to_screen_top;
    }
    static bool body_cache_room() {
#ifdef ESP_PLATFORM
        return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 1536U * 1024 &&
               heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > 416U * 1024;
#else
        return true;
#endif
    }
    std::optional<graphics::Page> next_page;
    std::unique_ptr<graphics::Canvas> next_bitmap;
    std::uint64_t bitmap_hits = 0;
    graphics::LayoutSpec next_spec;
    std::size_t warm_cursor = 0;
    bool prefetch_done = false;
    void clear_prefetch() {
        next_bitmap.reset();
        next_page.reset();
        warm_cursor = 0;
        prefetch_done = false;
    }
    bool prefetch_due(bool allow_unsaved = false) const {
        return !sleep_cover_deadline && !power_menu_wait && (allow_unsaved || !session.needs_save()) && view == View::Reading && !image_viewing && has_book() && card_available && !usb_prepared &&
               !display.busy() && !deferred && !save_job && !bookmark_job && !foreground_job && !pending_content && !body_images_pending && !prefetch_done;
    }
    void prepare_next(const std::function<bool()>& stop);
    ReaderSettings settings, draft;
    struct TypographyPreview {
        Chapter chapter;
        graphics::AuthorFonts fonts;
        bool fonts_stable = true;
        ContentCacheEntry cache;
    };
    std::optional<TypographyPreview> typography_preview;
    std::size_t typography_preview_offset = 0;
    bool typography_preview_failed = false;
    enum class OnboardingStep { Language, Welcome, Practice, Tools };
    enum class OnboardingTask { Next, Previous, OpenTools, CloseTools, Done };
    OnboardingStep onboarding_step = OnboardingStep::Language;
    OnboardingTask onboarding_task = OnboardingTask::Next;
    int onboarding_page = 0, onboarding_tool = 0;
    bool onboarding_from_help = false, onboarding_tools_open = false;
    bool sleep_onboarding = false, error_onboarding_help = false;
    void draw_onboarding();
    void draw_practice(const std::string& finish);
    void start_onboarding(bool from_help);
    void start_practice();
    void finish_onboarding();
    void onboarding_input(const AppInput& input);
    void draw_turn_regions(int x, int y, int width, int height, int selected, std::uint8_t divider = 1);
    std::size_t help_page = 0;
    int help_zone = HelpTools, help_key = HelpKey2, help_position = 0, help_device = 0;
    SettingsSnapshot edit_snapshot;
    View view = View::Library;
    std::optional<graphics::Canvas> power_return_canvas;
    std::vector<Hit> power_return_hits;
    View power_return_view = View::Library;
    std::optional<View> power_menu_wait;
    std::string power_return_message;
    PowerAction power_selected = PowerAction::None;
    PowerRequest power_request;
    bool power_save_failed = false;
    bool power_progress_saved = false, power_reading = false;
    void draw_power_menu() {
        view = View::PowerMenu;
        hits.clear(); canvas.clear();
        constexpr int cx = 24, cw = 636, pad = 28;
        if (!power_save_failed) {
            const std::string desc = tr("菜单出现后松开电源键。选择后保存本地阅读位置，不等待云端同步。");
            const int desc_h = wrapped(desc, cx + pad, 0, cw - pad * 2, 22, false, 3);
            const int ch = 114 + desc_h + 18 + 24 + 82 + 18 + 82 + 18 + 82 + 28;
            const int cy = (1216 - ch) / 2;
            outline(cx, cy, cw, ch, 3, 1);
            const std::string lbl = settings.language == i18n::Language::English ? "POWER MENU" : tr("电源");
            text(ui, lbl, cx + pad, cy + 28, 20, 320, 3, false);
            const auto clk = reading_footer::clock(std::time(nullptr), 7 * 60);
            const std::string meta = battery_percent ? (clk + " · " + std::to_string(*battery_percent) + "%") : clk;
            const int mw = text_width(ui, meta, 20);
            text(ui, meta, cx + cw - pad - mw, cy + 28, 20, mw + 4, 3, false);
            text(ui_bold, tr("关机或重启"), cx + pad, cy + 62, 34, cw - pad * 2, 1, false);
            wrapped(desc, cx + pad, cy + 114, cw - pad * 2, 22, true, 3);
            const int rule_y = cy + 114 + desc_h + 18;
            canvas.fill_rect(cx + pad, rule_y, cw - pad * 2, 2, 1);
            button(PowerShutdown, tr("关机"), cx + pad, rule_y + 24, cw - pad * 2, 82, true, 26, true);
            button(PowerRestart, tr("重启"), cx + pad, rule_y + 124, cw - pad * 2, 82, false, 26, false);
            button(PowerCancel, tr("取消"), cx + pad, rule_y + 224, cw - pad * 2, 82, false, 26, false);
        } else {
            const bool restart = power_selected == PowerAction::Restart;
            constexpr int cy = 260, ch = 560;
            outline(cx, cy, cw, ch, 3, 1);
            text(ui_bold, tr("本地保存未完成"), cx + pad, cy + 36, 32, cw - pad * 2, 1, false);
            wrapped(message, cx + pad, cy + 96, cw - pad * 2, 24);
            wrapped(tr("继续可能丢失最后一段阅读进度。"), cx + pad, cy + 220, cw - pad * 2, 24);
            button(PowerCancel, tr("返回"), cx + pad, cy + ch - 116, (cw - pad * 2 - 16) / 2, 84, true, 26, true);
            danger_button(PowerForce, restart ? tr("仍然重启") : tr("仍然关机"),
                          cx + pad + (cw - pad * 2 - 16) / 2 + 16, cy + ch - 116, (cw - pad * 2 - 16) / 2, 84);
        }
    }
    void close_power_menu() {
        if (!power_return_canvas) return;
        canvas = std::move(*power_return_canvas); power_return_canvas.reset();
        hits = std::move(power_return_hits); view = power_return_view;
        message = power_return_message; power_selected = PowerAction::None;
        power_save_failed = false; power_request = {};
        if (view == View::Library) draw_library();
        overlay();
    }
    std::string power_saved_note() const {
        if (!power_reading) return "";
        return power_progress_saved ? tr("阅读位置已保存。") : tr("阅读位置没有完整保存。");
    }
    void draw_power_off(const std::string& detail, bool manual = false) {
        view = View::PowerOff;
        message = detail;
        hits.clear(); canvas.clear(); header(tr("电源"), 0);
        text(manual ? tr("请手动关机") : power_selected == PowerAction::Restart ? tr("正在重启") : tr("已关机"),
             36, 240, 40, 612, 1, true);
        wrapped(detail, 36, 360, 612, 28);
    }
    enum class Origin : std::uint8_t { Reading, Library, Settings };
    Origin error_origin = Origin::Library, sleep_origin = Origin::Library, loading_origin = Origin::Library;
    bool sleep_destination_captured = false;
    bool usb_prepared = false, usb_active = false, usb_confirm = false;
    UsbTransferAction usb_action = UsbTransferAction::None;
    std::optional<View> usb_request_view;
    WifiStatus wifi_status;
    network::Hold manual_hold, sync_hold, wifi_hold, account_hold;
    std::optional<WifiTargets> manual_target, sleep_wifi_target;
    std::optional<WifiOperation> wifi_request;
    std::uint64_t wifi_sequence = 0, wifi_worker = 0;
    WifiOperation::Kind wifi_kind = WifiOperation::Kind::Connect;
    std::vector<provision::SavedWifi> wifi_saved;
    std::vector<provision::NearbyWifi> wifi_nearby;
    std::string pinned_wifi_ssid, wifi_notice, wifi_choice, pending_wifi_record;
    std::int64_t last_clock_sync_at = 0, pending_clock_sync_at = 0;
    enum class ClockFeedback { Idle, Success, Cancelled, Failed };
    ClockFeedback clock_feedback = ClockFeedback::Idle;
    std::string clock_notice;
    bool clock_from_sync = false;
    enum class WifiPage { Home, Mode, Saved, Detail, Forget, Add, Joining, JoinFailed, Joined };
    WifiPage wifi_page = WifiPage::Home, wifi_entry_page = WifiPage::Home;
    enum class PresentedWifiAction { Other, Disconnect, ReplacedDisconnect };
    PresentedWifiAction presented_wifi_action = PresentedWifiAction::Other;
    bool wifi_from_sync = false, wifi_from_transfer = false, wifi_scanned = false, account_from_sync = false;
    std::size_t wifi_add_page = 0;
    provision::WifiCredentials join_draft;
    bool join_manual = false, join_open = false, join_secured = false;
    bool join_link = false;
    WifiPage join_origin = WifiPage::Add;
    LinkFailure join_failure = LinkFailure::None;
    std::string join_error;
    bool join_unsaved = false;
    struct TextEntry {
        enum class Field { None, WifiPassword, WifiName, Endpoint, Username, Password, CollageTitle, FileRename, NewFolder };
        Field field = Field::None;
        std::string value;
        bool masked = false, shift = false;
        enum class Layer { Letters, Digits, Symbols };
        Layer layer = Layer::Letters;
        bool field_dirty = false, keys_dirty = false;
        bool enter_key_drawn_enabled = true;
    } entry;
    struct AccountDraft {
        std::string endpoint, username, password;
        bool had_saved_config = false;
        bool changed = false;
        enum class Check { None, Accepted, Rejected } check = Check::None;
    } account;
    enum class AccountPage { Form, Verifying, Remove };
    AccountPage account_page = AccountPage::Form;
    std::optional<sync::Config> account_check;
    std::string account_notice;
    PortalAction portal_action = PortalAction::None;
    PortalStatus portal;
    bool portal_closing = false;
    bool portal_live = false, portal_requested = false, portal_open_wifi = false;
    std::uint64_t portal_generation = 0;
    View portal_request_view = View::Import;
    bool portal_station = false;
    bool portal_ready_received = false;
    std::optional<Frame> pending;
    std::optional<NetworkOperation> network_request;
    std::shared_ptr<std::atomic_bool> network_cancel;
    std::optional<Anchor> remote_anchor;
    std::optional<sync::PartPosition> remote_place;
    struct UploadSnapshot {
        ReadingRecord record;
        std::string xpointer;
    };
    std::optional<UploadSnapshot> outgoing_upload, unconfirmed_upload;
    std::optional<ReadingRecord> acknowledged_record;
    sync::Config acknowledged_config, uncertain_config;
    enum class SyncState { Unchecked, NoRecord, Same, Different, Unmapped, Uploaded, Uncertain,
                           Unauthorized, Failed, LinkFailed, ConfigChanged, Uploading, Confirming, Comparing, MissingUpload };
    SyncState sync_state = SyncState::Unchecked;
    enum class SyncSubtab { Progress, Clock };
    SyncSubtab sync_subtab = SyncSubtab::Progress;
    double remote_fraction = -1;
    std::string remote_device;
    bool sync_link_pinned = false;
    std::string sync_link_name;
    sync::Config sync_config, badge_config;
    bool badge_configured = false, tools_save_pending = false;
    void refresh_badge_config() {
        std::string detail;
        badge_configured = sync::load_config(root, badge_config, detail);
    }
    std::uint64_t network_sequence = 0, active_network = 0;
    std::uint64_t network_worker_id = 0;
    int network_after_cancel = 0;
    bool network_closing_upload = false;
    View network_return_view = View::Sync;
    bool sync_checked = false;
    std::string sync_status;
    LibraryListing library_listing;
    enum class LibraryListingRefresh { Scan, Reorder, ReorderVisible };
    bool library_listing_dirty = false;
    LibraryListingRefresh library_listing_refresh = LibraryListingRefresh::Scan;
    struct CoverThumbnail {
        std::string path;
        off_t size;
        time_t modified;
        std::vector<std::uint8_t> pixels;
    };
#ifdef CONFIG_IDF_TARGET_ESP32S31
    static constexpr std::size_t kCoverSlots = 96;
#else
    static constexpr std::size_t kCoverSlots = 64;
#endif
    std::vector<CoverThumbnail> covers;
    struct CachedInlineImage {
        std::string book_id;
        std::string resource;
        int width = 0, height = 0;
        std::vector<std::uint8_t> pixels; // 4-bit packed: ((width + 1) / 2) * height
    };
#ifdef CONFIG_IDF_TARGET_ESP32S31
    static constexpr std::size_t kInlineImageCacheMaxBytes = 2U * 1024 * 1024;
#else
    static constexpr std::size_t kInlineImageCacheMaxBytes = 1U * 1024 * 1024;
#endif
    std::vector<CachedInlineImage> inline_image_cache;
    std::size_t inline_image_cache_bytes = 0;

    void clear_inline_image_cache() {
        inline_image_cache.clear();
        inline_image_cache_bytes = 0;
    }

    const CachedInlineImage* find_inline_image_cache(const std::string& book_id, const std::string& resource,
                                                     int width, int height) {
        if (book_id.empty() || resource.empty() || width <= 0 || height <= 0) return nullptr;
        for (std::size_t i = 0; i < inline_image_cache.size(); ++i) {
            const auto& item = inline_image_cache[i];
            if (item.width == width && item.height == height &&
                item.resource == resource && item.book_id == book_id) {
                if (i + 1 < inline_image_cache.size()) {
                    CachedInlineImage hit = std::move(inline_image_cache[i]);
                    inline_image_cache.erase(inline_image_cache.begin() + static_cast<std::ptrdiff_t>(i));
                    inline_image_cache.push_back(std::move(hit));
                }
                return &inline_image_cache.back();
            }
        }
        return nullptr;
    }

    void store_inline_image_cache(const std::string& book_id, const std::string& resource,
                                  int width, int height, const graphics::Canvas& src, int bx, int by) {
        if (book_id.empty() || resource.empty() || width <= 0 || height <= 0 ||
            bx < 0 || by < 0 || bx + width > src.width() || by + height > src.height()) return;
        const std::size_t stride = static_cast<std::size_t>((width + 1) / 2);
        const std::size_t bytes = stride * static_cast<std::size_t>(height);
        if (bytes == 0 || bytes > kInlineImageCacheMaxBytes / 2) return;
        // Remove existing duplicate if any
        for (std::size_t i = 0; i < inline_image_cache.size(); ++i) {
            const auto& item = inline_image_cache[i];
            if (item.width == width && item.height == height &&
                item.resource == resource && item.book_id == book_id) {
                inline_image_cache_bytes -= item.pixels.size();
                inline_image_cache.erase(inline_image_cache.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        while (!inline_image_cache.empty() && inline_image_cache_bytes + bytes > kInlineImageCacheMaxBytes) {
            inline_image_cache_bytes -= inline_image_cache.front().pixels.size();
            inline_image_cache.erase(inline_image_cache.begin());
        }
        CachedInlineImage entry;
        entry.book_id = book_id;
        entry.resource = resource;
        entry.width = width;
        entry.height = height;
        entry.pixels.assign(bytes, 0xFF);
        for (int row = 0; row < height; ++row) {
            std::uint8_t* dst_row = entry.pixels.data() + static_cast<std::size_t>(row) * stride;
            for (int col = 0; col < width; ++col) {
                const std::uint8_t g = src.pixel(bx + col, by + row) & 0x0F;
                if (col & 1) dst_row[col >> 1] = static_cast<std::uint8_t>((dst_row[col >> 1] & 0x0F) | (g << 4));
                else dst_row[col >> 1] = static_cast<std::uint8_t>((dst_row[col >> 1] & 0xF0) | g);
            }
        }
        inline_image_cache_bytes += entry.pixels.size();
        inline_image_cache.push_back(std::move(entry));
    }
    std::unique_ptr<ContentJob> cover_job;
    std::optional<ContentJob::Request> pending_covers;
    std::vector<ContentJob::CoverSource> visible_requests;
    std::optional<std::string> library_resume_position;
    std::uint64_t library_stats_day_ms = 0;
    std::uint64_t library_stats_week_ms = 0;
    std::uint64_t library_stats_month_ms = 0;
    bool library_page_chooser_open = false;
    int library_today_day() const {
        const auto utc = statistics_now().unix_seconds;
        constexpr auto calendar_end_utc = static_cast<std::int64_t>(statistics_day_limit) * 86400 - 7 * 3600;
        return utc && *utc >= 0 && *utc < calendar_end_utc
            ? static_cast<int>((*utc + 7 * 3600) / 86400) : -1;
    }
    ContentJob::CoverSource& request_library_item(const std::string& path);
    void clear_library_labels() {
        library_resume_position.reset();
        for (auto& entry : library_listing.entries) {
            entry.described = false;
            entry.status.clear();
        }
    }
    struct CachedBookMeta { std::string title, author; };
    std::map<std::string, CachedBookMeta> book_metadata;
    void cache_book_metadata(const std::string& path, const std::string& title, const std::string& author) {
        if (book_metadata.size() >= 128 && !book_metadata.count(path)) book_metadata.erase(book_metadata.begin());
        book_metadata[path] = {title, author};
    }
    void invalidate_library_metadata() {
        cancel_covers();
        covers.clear();
        book_metadata.clear();
        library_resume_position.reset();
    }
    std::uint64_t cover_generation = 0;
    static constexpr unsigned kCoverAttempts = 3;
    unsigned cover_attempts = 0;
    std::string cover_notice;
    std::chrono::steady_clock::time_point cover_retry_after{};
    void cancel_covers() {
        ++cover_generation; pending_covers.reset(); visible_requests.clear();
        if (cover_job) cover_job->cancel();
    }
    void stop_covers() { cancel_covers(); cover_job.reset(); }
    void poll_covers(bool input_pending);
    void schedule_library_details();
    std::vector<Hit> hits, links;
    std::optional<Anchor> link_return, confirmed_link_return;
    sync::PartPosition confirmed_page_end;
    bool sync_return = false, confirmed_sync_return = false;
    struct PageBoundary {
        std::size_t chapter, start, end;
        std::uint32_t part;
        bool return_bar, part_end, last_part;
    };
    std::vector<PageBoundary> page_history, computed_pages;
    void clear_page_history() { page_history.clear(); computed_pages.clear(); }
    void record_boundary(std::vector<PageBoundary>& entries, std::size_t start, std::size_t end) {
        const auto next = readable_offset(end);
        for (const auto& entry : entries)
            if (entry.chapter == chapter_index && entry.part == chapter.part &&
                entry.return_bar == link_return.has_value() && entry.start == start && entry.end == next) return;
        if (entries.size() == 64) entries.erase(entries.begin());
        entries.push_back({chapter_index, start, next, chapter.part, link_return.has_value(),
                           next == chapter.text.size(), chapter.last_part});
    }
    std::size_t chapter_index = 0, offset = 0, library_page = 0, toc_page = 0;
    std::vector<std::size_t> toc_starts, toc_visible;
    std::set<std::size_t> toc_collapsed;
    bool toc_locate_current = false, library_grid = true;
    std::string library_sort = "recent";
    BookmarkList bookmarks;
    bool contents_bookmarks = false;
    bool contents_jump_open = false, contents_jump_percent = false;
    bool contents_jump_accepts_queued_keys = false;
    std::string contents_jump_input;
    std::optional<std::size_t> contents_jump_current, contents_jump_located;
    std::optional<chapter_jump::EpubTocIndex> contents_jump_epub_index;
    int contents_jump_current_percent = 0, contents_jump_located_percent = -1;
    struct ContentsJumpPreview {
        std::optional<std::size_t> target_toc, current_toc;
        std::optional<chapter_jump::Position> target_position;
        std::uint64_t value = 0, minimum = 0, maximum = 0;
        int current_percent = 0, target_percent = 0;
        bool out_of_range = false, can_step_down = false, can_step_up = false;
        bool can_jump = false, same_position = false;
    };
    std::size_t bookmark_page = 0;
    mutable std::vector<std::uint32_t> bookmark_offsets;
    mutable std::string bookmark_offsets_resource;
    mutable std::uint32_t bookmark_offsets_part = 0;
    mutable std::uint64_t bookmark_offsets_version = 0;
    std::uint64_t bookmark_version = 1;
    bool bookmarks_usable() const {
        return bookmarks.status == StoreStatus::Ok || bookmarks.status == StoreStatus::Missing;
    }
    void load_bookmarks(BookmarkList* loaded = nullptr) {
        bookmarks = loaded ? std::move(*loaded) :
            store.load_bookmarks(book_path, document.metadata().book_id, revision_for(book_path, document.metadata()));
        ++bookmark_version;
        bookmark_page = 0;
    }
    bool bookmarked(std::size_t start, std::size_t end) const {
        if (!bookmarks_usable() || bookmarks.bookmarks.empty()) return false;
        if (bookmark_offsets_version != bookmark_version || bookmark_offsets_resource != chapter.resource ||
            bookmark_offsets_part != chapter.part) {
            bookmark_offsets.clear();
            for (const auto& bookmark : bookmarks.bookmarks) {
                std::uint32_t position;
                if (chapter.offset_for(bookmark.anchor, position)) bookmark_offsets.push_back(position);
            }
            std::sort(bookmark_offsets.begin(), bookmark_offsets.end());
            bookmark_offsets_version = bookmark_version;
            bookmark_offsets_resource = chapter.resource;
            bookmark_offsets_part = chapter.part;
        }
        const auto first = std::lower_bound(bookmark_offsets.begin(), bookmark_offsets.end(), start);
        return first != bookmark_offsets.end() && *first < end;
    }
    std::vector<std::size_t> page_bookmarks() const {
        std::vector<std::size_t> found;
        if (!bookmarks_usable()) return found;
        for (std::size_t i = 0; i < bookmarks.bookmarks.size(); ++i) {
            std::uint32_t position;
            if (chapter.offset_for(bookmarks.bookmarks[i].anchor, position) && position >= page.start && position < page.end)
                found.push_back(i);
        }
        return found;
    }
    void bookmark_ribbon(int cx, int top, int height, bool filled) {
        constexpr int half = 12, notch = 12;
        for (int y = 0; y < height; ++y) {
            const int cut = y < height - notch ? -1 : y - (height - notch);
            for (int x = -half; x < half; ++x) {
                const bool inside = cut < 0 || x < -cut || x >= cut;
                const bool edge = y < 3 || x < -half + 3 || x >= half - 3 ||
                                  (cut >= 0 && ((x >= -cut - 3 && x < -cut) || (x >= cut && x < cut + 3)));
                if (inside && (filled || edge)) canvas.pixel(cx + x, top + y, 1);
            }
        }
    }
    std::string bookmark_problem() const {
        switch (bookmarks.status) {
        case StoreStatus::Ok: case StoreStatus::Missing: return {};
        case StoreStatus::IdentityMismatch:
            return tr("书签文件与当前原书不符，未使用其中的书签。原文件已保留；本书加书签时，旧文件改名后保留在同一目录。");
        case StoreStatus::Invalid:
            return tr("书签文件无法读取，已保留原文件，暂不能添加或删除书签。阅读进度不受影响。");
        case StoreStatus::UnsupportedVersion:
            return tr("书签文件由较新的固件写入，本固件无法读取，原文件未修改。阅读进度不受影响。");
        default:
            return tr("书签文件读取失败，请检查 TF 卡后重新打开本书。阅读进度不受影响。");
        }
    }
    std::unique_ptr<ContentJob> bookmark_job;
    bool bookmark_adding = false;
    void toggle_bookmark();
    void poll_bookmark(bool redraw = true) {
        if (!bookmark_job || !async_content) return;
        if (!bookmark_job->started()) {
            if ((save_job && save_job->started()) || counting_job || cover_job ||
                (foreground_job && foreground_job->started() && !foreground_job->done())) return;
            if (!bookmark_job->start()) {
                bookmark_job->result.bookmark_status = StoreStatus::IoError;
                if (!finish_bookmark(redraw) && !redraw) { bookmark_drain_failed = true; bookmark_drain_message = message; }
            }
            return;
        }
        if (!bookmark_job->done() || (redraw && display.busy())) return;
        finish_bookmark(redraw);
    }
    bool bookmark_drain_failed = false;
    std::string bookmark_drain_message;
    std::string bookmark_error;
    void wait_for_foreground() {
        if (!foreground_job || !foreground_job->started()) return;
        foreground_job->resume();
        foreground_job->wait();
    }
    void drain_bookmark() {
        if (!bookmark_job) return;
        if (!bookmark_job->started()) {
            stop_covers(); clear_prefetch(); stop_counting_job();
            wait_for_foreground();
            if (save_job && save_job->started()) { save_job->wait(); poll_save(); }
            poll_bookmark(false);
        }
        if (bookmark_job) {
            bookmark_job->wait();
            if (!finish_bookmark(false)) { bookmark_drain_failed = true; bookmark_drain_message = message; }
        }
    }
    bool bookmark_io_ready() {
        drain_bookmark();
        if (!bookmark_drain_failed) return true;
        bookmark_drain_failed = false;
        bookmark_error.clear();
        error(bookmark_drain_message);
        return false;
    }
    bool finish_bookmark(bool redraw);
    std::string library_home_root;
    bool folder_root = false;
    bool library_scan_failed() const {
        return library_listing.status != LibraryScan::Complete && library_listing.status != LibraryScan::Limited &&
               library_listing.status != LibraryScan::Partial;
    }
    const char* library_scan_notice() const;
    struct LibraryProblem {
        std::string title, summary;
        std::vector<std::string> steps;
        int action = 0;
        const char* action_label = "";
    };
    LibraryProblem library_problem() const;
    void draw_library_problem(int top);
    CardIssue card_issue = CardIssue::Removed;
    reading_footer::Position footer_position = reading_footer::Position::Pages;
    reading_footer::Device footer_device = reading_footer::Device::Battery;
    bool footer_charging = false;
    PageEffect page_effect = PageEffect::Off;
    bool refresh_from_settings = false, import_from_settings = false, help_from_settings = false, typography_from_settings = false;
    Origin origin_for(View source) const;
    const char *return_label(Origin origin) const {
        if (view == View::Error && error_onboarding_help) return tr("返回使用说明");
        switch (origin) {
        case Origin::Reading: return card_available ? tr("恢复阅读") : tr("返回书库");
        case Origin::Library: return tr("返回书库");
        case Origin::Settings: return tr("返回设置");
        }
        return tr("返回书库");
    }
    void return_to_origin(Origin origin, bool full = false) {
        if (view == View::Error && error_onboarding_help) {
            error_onboarding_help = false; help_page = 0; draw_help(); overlay(full); return;
        }
        if (origin == Origin::Reading && has_book()) { recover_body(); return; }
        if (origin == Origin::Settings) {
            draft = {}; edit_snapshot = {}; reset_overrides = false;
            leave_join(WifiPage::Home);
            std::fill(account.password.begin(), account.password.end(), '\0');
            account = {}; entry = {};
            draw_settings();
        } else draw_library();
        overlay(full);
    }
    std::string detail_path, detail_position, detail_error;
    BookSnapshot management_snapshot;
    bool delete_original = false, drawing_error = false;
    DocumentMetadata detail_metadata;
    std::unique_ptr<graphics::Canvas> detail_cover;
    ProgressResult detail_progress;
    std::optional<std::uint64_t> detail_size;
    std::uint64_t detail_generation = 0;
    std::optional<std::uint64_t> detail_statistics_ms;
    bool detail_statistics_due = false, detail_statistics_redraw = false;
    std::optional<int> battery_percent;
    int battery_millivolts = 0;
    bool battery_loaded = false, battery_dirty = false, battery_saved_charging = false, power_from_battery = false;
    bool usage_loaded = false, usage_dirty = false;
    std::int64_t battery_saved_at = 0, usage_saved_at = 0;
    int battery_saved_percent = -1;
    std::vector<battery_history::Sample> battery_samples;
    std::vector<usage_history::Day> usage_days;
    usage_history::Tracker usage_tracker;
    int usage_day_back = 0, usage_hour = -1;
    std::uint64_t ui_sequence = 0;
    bool book_scope = true, card_available = true, font_fallback = false, builtin_body = false, weight_unavailable = false,
         reset_overrides = false;
    unsigned body_updates = 0;
    std::string effective_font, effective_weight, last_recorded;
    std::vector<std::string> fonts;
    static constexpr std::size_t fonts_per_screen = 4;
    bool font_picker_open = false, font_entry_reset = false;
    std::size_t font_picker_page = 0;
    std::string font_entry, font_entry_weight;
    std::function<void()> deferred;
    bool save_failed = false, notice_shown = false;
    bool turned = false;
    bool footnote_popup_open = false;
    std::string footnote_text;
    std::size_t footnote_chapter = 0;
    std::string footnote_fragment;
    Hit last_link_hit{};
    Hit footnote_box{};
    Hit footnote_jump_hit{};
    bool try_open_footnote_popup(std::size_t target_chapter, const std::string& fragment, const Hit& anchor);
    void draw_footnote_popup();
    void close_footnote_popup(bool redraw = true);
    struct ExplorerItem { std::string name; std::string rel_path; std::uint64_t size = 0; bool is_dir = false; };
    std::string explorer_dir;
    std::vector<ExplorerItem> explorer_items;
    std::size_t explorer_page = 0;
    std::optional<ExplorerItem> explorer_delete_target;
    std::optional<ExplorerItem> explorer_action_target;
    struct ExplorerClipboard {
        ExplorerItem item;
        bool is_move = false;
    };
    std::optional<ExplorerClipboard> explorer_clipboard;
    std::string explorer_rename_ext;
    void explorer_commit_rename(const std::string& new_stem);
    void explorer_commit_new_folder(const std::string& folder_name);
    void scan_explorer();
    void draw_explorer();
    void explorer_control(int id);
    static constexpr const char *kFallbackFontNotice = "所选字体不可用，已使用替代字体";
    static constexpr const char *kWeightUnavailableNotice = "所选字重不可用，保留字体原有字重";
    static constexpr const char *kBuiltinFontNotice = "未找到正文字体，已使用内置字体";
    static constexpr const char *kMissingNotice = "部分字符无法显示，可在排版中更换字体";
    static constexpr const char *kSaveFailed = "进度未保存，请检查 TF 卡后重试";
    static constexpr std::size_t not_counting = static_cast<std::size_t>(-1);
    static constexpr std::size_t max_pages_bytes = kPageIndexBytes;
    PageIndices chapter_pages;
    std::vector<bool> counted;
    std::vector<bool> counted_live;
    std::string pages_name, pages_header, font_identity;
    std::shared_ptr<FileDigest> font_scan;
    bool font_scan_turn = true, pages_cache_disabled = false;
    std::string body_font_path() const {
        return builtin_body ? "" : root + "/" + effective_font;
    }
    Chapter counting_chapter;
    bool async_content = false;
    std::uint64_t counting_generation = 0;
    std::shared_ptr<PaginationSession> counting_session;
    void invalidate_counting() { ++counting_generation; counting_session.reset(); }
    bool yield_counting_session() {
        if (!counting_session) return false;
        if (counting_job && counting_job->request.session) counting_job->cancel();
        counting_session.reset();
        return true;
    }
    std::unique_ptr<ContentJob> counting_job;
    std::unique_ptr<ContentJob> foreground_job;
    unsigned mapping_start_attempts = 0;
    std::chrono::steady_clock::time_point mapping_start_retry{};
    std::optional<ContentJob::Request> pending_content;
    std::shared_ptr<DictionarySession> dictionary_session;
    std::chrono::steady_clock::time_point dictionary_panel_due{}, dictionary_slow_due{};
    bool dictionary_slow = false;
    std::vector<DictionaryItem> dictionary_items;
    std::vector<DictionaryItem> dictionary_failed_sources;
    std::size_t dictionary_list_page = 0, dictionary_source = 0, dictionary_entry = 0, dictionary_entry_base = 0;
    bool dictionary_list_complete = true, dictionary_full = false, dictionary_search_all = true;
    bool dictionary_missing_glyphs = false, dictionary_omitted_fields = false;
    bool dictionary_previous_exhausted = false, dictionary_next_exhausted = false;
    int dictionary_retry_direction = 0;
    std::size_t dictionary_layout_anchor = 0, dictionary_picker_page = 0;
    bool dictionary_choosing = false, dictionary_settings_from_lookup = false, dictionary_settings_changed = false;
    std::string dictionary_return_notice, dictionary_settings_source;
    int dictionary_page_move = 0;
    int dictionary_touch_y = 0;
    std::string dictionary_notice, dictionary_headword, dictionary_name, dictionary_matched_word;
    dictionary::Selection dictionary_selection;
    dictionary::Selection dictionary_contact_anchor;
    std::uint64_t dictionary_contact = 0;
    std::size_t dictionary_trigger = 0;
    int dictionary_drag_dx = 0, dictionary_drag_dy = 0;
    bool dictionary_selecting = false, dictionary_manual = false;
    bool dictionary_selection_dirty = false, dictionary_query_pending = false, dictionary_close_pending = false;
    std::vector<dictionary::Candidate> dictionary_candidates;
    std::vector<dictionary::Entry> dictionary_entries;
    bool dictionary_more_entries = false, dictionary_page_end = true;
    std::shared_ptr<const std::vector<dictionary::Field>> dictionary_definition;
    std::vector<dictionary::TextCursor> dictionary_pages;
    dictionary::TextCursor dictionary_next;
    std::uint32_t dictionary_page_number = 0;
    graphics::Page dictionary_page;
    void queue_dictionary(ContentJob::Request request);
    void open_dictionary_settings(bool from_lookup = false);
    void leave_dictionary_settings();
    void draw_dictionary_sources();
    void cancel_dictionary_sources();
    void select_dictionary(std::size_t source);
    void navigate_dictionary(int direction);
    void draw_dictionary_settings();
    void begin_dictionary(int x, int y, bool selecting = false);
    bool dictionary_contact_input(const AppInput& input, bool accepted);
    void submit_dictionary_selection();
    void flush_dictionary_selection();
    void reset_dictionary_contact();
    void query_dictionary(bool retry = false, bool defer_panel = false);
    void poll_dictionary_panel();
    void page_dictionary(int movement = 0, bool redraw = true);
    void draw_dictionary();
    void finish_dictionary(ContentJob& job);
    void dictionary_control(int id, bool by_scalar = false);
    void close_dictionary();
    std::optional<dictionary::Selection> dictionary_range_step(int id, bool by_scalar) const;
    std::pair<int, int> dictionary_bounds(bool full) const;
    graphics::LayoutSpec dictionary_layout(bool full) const;
    std::shared_ptr<const ContentCacheEntry> chapter_cache, recent_chapter_cache;
    bool chapter_cache_write_needed = false, recent_cache_write_needed = false;
    void adopt_chapter_cache(ContentCacheEntry entry) {
        if (entry.bytes.empty()) return;
        chapter_cache_write_needed = !entry.from_disk;
        chapter_cache = std::make_shared<ContentCacheEntry>(std::move(entry));
    }
    std::unique_ptr<ContentJob> prepared_chapter;
    std::shared_ptr<ChapterSession> chapter_session;
    std::size_t chapter_stream_bytes = 0;
    static constexpr std::size_t maximum_library_chapter_stream_bytes = 1024U * 1024;
    bool chapter_session_in_library = false;
    bool has_original_next_part() const {
        return chapter_session && chapter_session.use_count() == 1 && !chapter.last_part &&
            reading_detail() == ChapterLoad::Original &&
            chapter_session->document.has_chapter_stream(chapter_index, ChapterLoad::Original, chapter.part + 1);
    }
    void cancel_chapter_prefetch() {
        if (counting_job && counting_job->request.chapter_prefetch) counting_job->cancel();
        prepared_chapter.reset();
    }
    void release_chapter_session() {
        cancel_chapter_prefetch();
        chapter_session.reset(); chapter_stream_bytes = 0; chapter_session_in_library = false;
    }
    std::uint64_t chapter_prefetch_hits = 0;
    std::size_t prepared_chapter_size_bytes = 0;
    bool chapter_prefetch_attempted = false;
    bool chapter_prefetch_cancelled_for_pressure = false;
    bool chapter_prefetch_due(bool allow_unsaved = false) const;
    void prepare_chapter();
    void finish_chapter(ContentJob& job, PageTurnOrigin origin);
    std::optional<std::chrono::steady_clock::time_point> chapter_feedback_after;
    std::unique_ptr<graphics::Canvas> prepared_image;
    std::vector<std::size_t> prepared_image_failures;
    std::uint64_t foreground_generation = 0;
    PP_DIAGNOSTIC(std::uint64_t diagnostic_session = 0, diagnostic_layout = 0;)
    bool content_loading = false, image_prepared = false;
    bool inline_image_pending = false, body_images_pending = false;
    std::chrono::steady_clock::time_point inline_image_after = std::chrono::steady_clock::time_point::max();
    std::string prepared_image_error;
    enum class ChapterCacheRetention { Discard, Keep };
    void abandon_content(ChapterCacheRetention cache_retention = ChapterCacheRetention::Discard) {
        cancel_covers();
        ++foreground_generation;
        if (foreground_job) foreground_job->cancel();
        pending_content.reset();
        if (cache_retention == ChapterCacheRetention::Discard) {
            chapter_cache.reset(); recent_chapter_cache.reset();
            chapter_cache_write_needed = recent_cache_write_needed = false;
        }
        chapter_prefetch_attempted = false;
        release_chapter_session();
        chapter_feedback_after.reset();
        content_loading = image_prepared = false;
        inline_image_pending = false;
        prepared_image.reset();
        prepared_image_failures.clear();
    }
    Hit loading_cancel{};
    void loading(const std::string &status) {
        loading_origin = origin_for(view);
        const bool panel = view == View::Tools || view == View::Contents || view == View::Typography ||
                           view == View::Refresh || view == View::Sync || view == View::Confirmation;
        const bool footer_only = !panel && view != View::Error;
        if (panel && body_canvas) canvas = *body_canvas;
        else if (panel || view == View::Error) canvas.fill_rect(0, 104, 684, 1112, 15);
        const int top = view == View::StorageSettings ? 1080 :
            panel || view == View::Reading || view == View::Error ? footer_top : footer_zone;
        content_loading = true;
        view = View::Loading;
        hits.clear();
        canvas.fill_rect(0, top, 684, 1216 - top, 15);
        if (top == footer_zone) canvas.line(0, top, 683, top, 1, 2);
        text(status, 36, 1156, 24, 400, 3);
        button(Dismiss, tr("取消"), 488, 1140, 160, 64, false, 24);
        loading_cancel = hits.back();
        if (footer_only)
            display.present({{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay, RefreshIntent::Content,
                             RefreshRegion{0, top, 684, 1216 - top}});
        else overlay();
    }
    void close_image_viewer() {
        viewer_original.reset();
        image_viewing = false; image_contrast_level = 0;
        view = View::Reading;
        if (body_canvas && body_bookmarked != bookmarked(page.start, page.end) && render_body(offset)) { overlay(); return; }
        if (body_canvas) canvas = *body_canvas;
        links = body_links;
        overlay();
    }
    void draw_image_viewer(bool full = false);
    const graphics::ImageBox* image_at(int x, int y) const {
        if (view != View::Reading || image_viewing || content_loading || display.busy() ||
            pending || !card_available || usb_prepared || y >= reading_touch_bottom())
            return nullptr;
        for (const auto& link : links)
            if (link.contains(x, y)) return nullptr;
        for (const auto& box : page.images)
            if (!box.resource.empty() && x >= box.x && x < box.x + box.width &&
                y >= box.y && y < box.y + box.height)
                return &box;
        return nullptr;
    }
    void trim_glyph_caches_for_free_memory(std::size_t required_free_bytes) {
#ifdef ESP_PLATFORM
        for (auto* font : {&library_font, &body, &ui}) {
            const auto available = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
            if (available >= required_free_bytes) return;
            const auto cached = font->cached_glyph_bytes();
            font->trim_glyph_cache(cached - std::min(cached, required_free_bytes - available), font->cached_glyphs());
            if (font->cached_glyph_bytes() < cached) ++cache_evictions;
        }
#else
        static_cast<void>(required_free_bytes);
#endif
    }
    void make_room_for_cold_image() {
        trim_glyph_caches_for_free_memory(ContentJob::cold_image_memory_required_bytes + 256U * 1024);
    }
    void begin_image_viewer(const graphics::ImageBox& box) {
        if (!body_canvas && !body_cache_room()) {
            message = tr("内存不足，无法查看图片");
            footer(); overlay();
            return;
        }
        body_canvas = canvas;
        body_spec = reading_layout(settings, link_return.has_value());
        body_links = links;
        body_bookmarked = bookmarked(page.start, page.end);
        abandon_content();
        release_counting(); clear_prefetch(); make_room_for_cold_image();
        ContentJob::Request request;
        request.kind = ContentJob::Kind::ImageViewer;
        request.root = root; request.path = root + "/" + book_path; request.identity = document.metadata();
        request.page.images.push_back({box.begin, viewer_left, viewer_top, viewer_width, viewer_height, box.resource});
        request.image_resource = box.resource;
        request.generation = foreground_generation;
        request.chapter = chapter_index; request.part = chapter.part;
        pending_content = std::move(request);
        loading(tr("正在查看图片…"));
    }
    bool begin_image(std::size_t start, const graphics::Page& planned, bool preview = false, bool progressive = false);
    bool begin_open(const std::string& path, ContentJob::Kind kind = ContentJob::Kind::Open) {
        cancel_sync();
        ContentJob::Request request;
        request.kind = kind;
        if (kind == ContentJob::Kind::Open) {
            if (!chapter_session) chapter_session = std::make_shared<ChapterSession>();
            request.chapter_session = chapter_session;
        } else if (chapter_session_in_library) release_chapter_session();
        request.root = root; request.relative_path = path; request.path = root + "/" + path;
        request.generation = foreground_generation;
        struct stat info{};
        const auto found = identities.find(path);
        if (controlled_storage && found != identities.end() && stat(request.path.c_str(), &info) == 0 &&
            found->second.size == info.st_size && found->second.modified == info.st_mtime && found->second.inode == info.st_ino) {
            request.identity = found->second.identity;
            if (kind == ContentJob::Kind::Open) {
                if (found->second.book_index) request.book_index = found->second.book_index;
                else if (path == book_path) request.book_index = verified_reader_index();
            }
        } else if (kind == ContentJob::Kind::Open && path == book_path) {
            request.book_index = document.book_index();
        }
        request.content_revision = revision_for(path, request.identity);
        if (kind == ContentJob::Kind::Inspect && stat(request.path.c_str(), &info) == 0) {
            const auto cover = cover_entry(path, info, 120, 160, false);
            request.cache_name = cover.name; request.cache_header = cover.header;
            request.layout.width = 120; request.layout.height = 160;
        }
        pending_content = std::move(request);
        clear_prefetch(); covers.clear();
        if (kind == ContentJob::Kind::Open && view == View::Library) {
            loading_origin = Origin::Library;
            content_loading = true; view = View::Loading; hits.clear(); loading_cancel = {};
            chapter_feedback_after = std::chrono::steady_clock::now() + std::chrono::milliseconds(350);
        } else loading(tr("正在准备书籍…"));
        if (kind == ContentJob::Kind::Open) { clear_body_cache(); release_author_fonts(); release(chapter); page = {}; }
        return true;
    }
    bool begin_chapter(std::size_t index, std::uint32_t part, ContentJob::Target target,
                       std::size_t position = 0, PageTurnOrigin origin = PageTurnOrigin::Middle,
                       const Anchor& anchor = {}, const std::string& fragment = "");
    bool begin_seek(const Anchor& anchor) {
        std::size_t index;
        if (!document.chapter_index_for(anchor.resource, index)) { error(tr("目标位置不在正文中")); return false; }
        return begin_chapter(index, 0, ContentJob::Target::Anchor, 0, PageTurnOrigin::Middle, anchor);
    }
    void complete_inline_image(const ContentJob& job);
    void poll_content(bool allow_inline = true);

    void stop_counting_job() {
        sleep_cover_deadline.reset();
        if (counting_job) {
            counting_job->cancel();
            if (counting_job->request.kind == ContentJob::Kind::ReadingStatistics) {
                counting_job->wait();
                poll_counting_job();
            } else counting_job.reset();
        }
        counting_session.reset();
        font_scan.reset();
    }
    void poll_counting_job();
    std::size_t counting_index = not_counting, counting_offset = 0;
    std::uint32_t counting_part = 0;
    std::size_t counting_blocked = not_counting;
    std::chrono::steady_clock::time_point counting_retry{};
    void defer_counting() {
        counting_blocked = chapter_index;
        counting_retry = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    }
    bool counting_loaded = false;
    std::optional<std::chrono::steady_clock::time_point> sleep_cover_deadline;
    bool sleep_waiting_for_cover = false;
    std::unique_ptr<graphics::Canvas> sleep_cover_image;
    bool sleep_screen_shows_book() const {
        return card_available && has_book();
    }
    std::string sleep_cover_book_path() const {
        if (!card_available) return {};
        if (has_book()) return book_path;
        if (!last_book.empty()) return last_book;
        return {};
    }
    void prepare_sleep_cover() {
        if (counting_job) return;
        sleep_cover_image.reset();
        const auto target = sleep_cover_book_path();
        if (target.empty()) return;
        struct stat info{};
        if (stat((root + "/" + target).c_str(), &info) != 0) return;
        const auto cover = cover_entry(target, info, 684, 1040, true);
        ContentJob::Request request;
        request.kind = ContentJob::Kind::SleepCover; request.root = root; request.path = root + "/" + target;
        request.cache_name = cover.name; request.cache_header = cover.header; request.cover_crop = true;
        request.layout.width = 684; request.layout.height = 1040; request.generation = counting_generation;
        counting_job = std::make_unique<ContentJob>(std::move(request));
        if (!counting_job->start()) counting_job.reset();
    }
    bool pages_complete = false, pages_failed = false, pages_dirty = false, pages_cache_pending = false;

    Impl(std::string card, std::string id)
        : root(std::move(card)), writer(std::move(id)), store(root) {}
    bool start(const Frame &frame) override {
        PP_DIAGNOSTIC(
            if (frame.purpose == FramePurpose::Body) {
                diagnostic_session = frame.token.session;
                diagnostic_layout = frame.token.layout;
            }
        )
        pause_statistics();
        if (frame.purpose == FramePurpose::Body) statistics_confirmed = false;
        if (statistics_collector.pending_count() && (view != View::Reading || image_viewing || content_loading))
            statistics_flush_requested = true;
        pending = frame;
        return true;
    }
    bool has_book() const {
        return !book_path.empty();
    }
    std::unique_ptr<ContentJob> save_job;
    std::optional<SaveRequest> saving_request;
    bool save_error_pending = false, recent_save_failed = false;
    void poll_save();
    void discard_unstarted_saves() {
        if (save_job && !save_job->started()) {
            if (saving_request) session.saved(*saving_request, false);
            saving_request.reset();
            save_job.reset();
        }
        if (bookmark_job && !bookmark_job->started()) {
            finish_bookmark(false);
            bookmark_drain_failed = true;
            bookmark_drain_message = message;
        }
        pending_position.reset();
    }
    void drain_save() {
        drain_bookmark();
        if (!save_job) return;
        stop_covers(); clear_prefetch(); stop_counting_job();
        wait_for_foreground();
        poll_save();
        if (save_job) { save_job->wait(); poll_save(); }
    }
    void schedule_save() {
        if (!card_available) return;
        if (!async_content) { if (!persist()) error(message); return; }
        if (save_job) return;
        saving_request = session.request_save();
        if (!saving_request && (!session.visible_record() || last_recorded == book_path || recent_save_failed)) return;
        if (cover_job && cover_job->request.generation == cover_generation) {
            ++cover_generation;
            if (cover_job->request.kind == ContentJob::Kind::LibraryCovers) {
                pending_covers = cover_job->request;
                pending_covers->generation = cover_generation;
            }
            cover_job->cancel();
        }
        ContentJob::Request request;
        request.kind = ContentJob::Kind::SaveProgress; request.root = root; request.relative_path = book_path;
        request.record = saving_request ? saving_request->record : *session.visible_record();
        if (!saving_request) request.progress_save_policy = ProgressSavePolicy::ReuseConfirmed;
        request.save_last_book = !recent_save_failed && last_recorded != book_path;
        save_job = std::make_unique<ContentJob>(std::move(request));
        if (counting_job) counting_job->cancel();
        poll_save();
    }
    bool persist() {
        drain_save();
        save_error_pending = false;
        const bool bookmark_stored = !std::exchange(bookmark_drain_failed, false);
        if (!bookmark_stored) message = bookmark_drain_message;
        if (!card_available) return !session.needs_save() && bookmark_stored;
        auto request = session.request_save();
        if (!request)
            return !session.needs_save() && bookmark_stored;
        const StageTimer timer{"progress_commit", 0};
        const auto result = store.save_progress(book_path, request->record);
        const bool okay =
            result.status == StoreStatus::Ok && result.record && *result.record == request->record;
        session.saved(*request, okay);
        save_failed = !okay;
        if (okay) defer_statistics_commit();
        else message = tr(kSaveFailed);
        return okay && bookmark_stored;
    }
    const char* tr(const char* source) const { return i18n::text(settings.language, source); }
    std::string trf(const char* source, std::initializer_list<i18n::Argument> arguments) const {
        return i18n::format(settings.language, source, arguments);
    }
    void text(const std::string &value, int x, int top, int size = 28, int max_width = 612,
              std::uint8_t gray = 1, bool bold = false);
    void text(graphics::Font& font, const std::string& value, int x, int top, int size = 28,
              int max_width = 612, std::uint8_t gray = 1, bool bold = false);
    static bool word_scalar(char32_t c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= 0x00C0 && c <= 0x02AF) || (c >= 0x0300 && c <= 0x036F) ||
               (c >= 0x0370 && c <= 0x052F) || (c >= 0x1E00 && c <= 0x1EFF) ||
               c == '.' || c == '_' || c == '-' || c == '/' || c == '%' || c == '\'' ||
               c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}' ||
               c == '"' || c == U'“' || c == U'”' || c == U'‘' || c == U'’' ||
               c == U'«' || c == U'»';
    }
    static int run_width(graphics::Font& font, const std::u32string &scalars, std::size_t index) {
        if (!word_scalar(scalars[index]) || (index && word_scalar(scalars[index - 1]))) return 0;
        int width = 0;
        for (; index < scalars.size() && word_scalar(scalars[index]); ++index) width += font.advance(scalars[index]);
        return width;
    }
    int wrapped(const std::string &value, int x, int top, int width, int size = 26,
                bool draw = true, std::uint8_t gray = 1) {
        return wrapped(ui, value, x, top, width, size, draw, gray);
    }
    int wrapped(graphics::Font& font, const std::string &value, int x, int top, int width, int size = 26,
                bool draw = true, std::uint8_t gray = 1) {
        const FontSizeRestore restore(font, &font == &body);
        if (!font.set_pixel_size(size)) return 0;
        const auto metrics = font.metrics();
        const int line = metrics.ascender + metrics.descender + 2;
        const auto scalars = decode_utf8(value);
        int used = 0, rows = 1;
        for (std::size_t i = 0; i < scalars.size(); ++i) {
            const int advance = font.advance(scalars[i]), run = run_width(font, scalars, i);
            const bool closing = std::u32string_view(U"，。、；：！？）」』”’》").find(scalars[i]) != std::u32string_view::npos;
            if (used && !closing && (used + advance > width || (run <= width && used + run > width))) {
                used = 0;
                ++rows;
            }
            if (!used && rows > 1 && scalars[i] == U' ') continue;
            if (draw)
                font.draw(canvas, scalars[i], x + used, top + (rows - 1) * line + metrics.ascender, gray);
            used += advance;
        }
        return rows * line;
    }
    int text_width(const std::string &value, int size) { return text_width(ui, value, size); }
    int text_width(graphics::Font& font, const std::string &value, int size) {
        const FontSizeRestore restore(font, &font == &body);
        if (!font.set_pixel_size(size)) return 0;
        int length = 0;
        for (auto c : decode_utf8(value))
            length += font.advance(c);
        return length;
    }
    int top_for_middle(graphics::Font& font, int size, int middle, bool bold = false) {
        const FontSizeRestore restore(font, &font == &body);
        if (!font.set_pixel_size(size)) return middle - size / 2;
        int above = 0, rows = 0;
        if (!font.ink_rows(font.contains(U'中') ? U'中' : U'H', above, rows, bold) || !rows) return middle - size / 2;
        return middle + above - rows / 2 - font.metrics().ascender;
    }
    void center(const std::string &value, int x, int top, int w, int size = 28,
                std::uint8_t gray = 1, bool bold = false) {
        text(value, x + std::max(0, (w - text_width(value, size)) / 2), top, size, w, gray, bold);
    }
    void center_font(graphics::Font& font, const std::string &value, int x, int top, int w, int size,
                     std::uint8_t gray = 1, bool bold = false) {
        text(font, value, x + std::max(0, (w - text_width(font, value, size)) / 2), top, size, w, gray, bold);
    }
    void value_row(int id, const std::string &title, const std::string &description,
                   const std::string &value, int y, int height = 104, bool bold_value = false, bool opens = true,
                   bool disabled = false, bool bottom_rule = true, std::uint8_t value_gray = 1) {
        const auto shown = !id || !opens || disabled ? value : value.empty() ? "›" : value + " ›";
        auto& vf = bold_value ? ui_bold : ui;
        const int value_width = std::min(text_width(vf, shown, 22), 400);
        const int title_width = 636 - value_width - 16;
        const std::uint8_t gray = disabled ? 5 : 1;
        const int mid = y + height / 2;
        if (description.empty()) {
            if (text_width(ui, title, 26) > title_width && height >= 88) {
                const int text_height = title_lines(ui, title, 24, y, title_width, 26, false, 2, gray, false);
                title_lines(ui, title, 24, y + (height - text_height) / 2, title_width, 26, false, 2, gray, true);
            } else text(ui, title, 24, top_for_middle(ui, 26, mid), 26, title_width, gray, false);
        } else {
            text(ui_bold, title, 24, top_for_middle(ui_bold, 24, mid - 14), 24, title_width, gray, false);
            text(ui, description, 24, top_for_middle(ui, 19, mid + 16), 19, title_width, disabled ? 5 : 3, false);
        }
        text(vf, shown, 660 - value_width, top_for_middle(vf, 22, mid), 22, value_width + 2,
             disabled ? gray : value_gray, false);
        if (bottom_rule) canvas.fill_rect(24, y + height - 2, 636, 2, 9);
        if (id && !disabled) hits.push_back({24, y, 636, height, id});
    }
    void outline(int x, int y, int w, int h, int weight = 2, std::uint8_t gray = 1) {
        canvas.fill_rect(x, y, w, weight, gray);
        canvas.fill_rect(x, y + h - weight, w, weight, gray);
        canvas.fill_rect(x, y, weight, h, gray);
        canvas.fill_rect(x + w - weight, y, weight, h, gray);
    }
    void button_label(const std::string& title, int x, int y, int width, int height, int size,
                      std::uint8_t gray, bool bold = false) {
        auto& f = bold ? ui_bold : ui;
        if (text_width(f, title, size) > width - 24) {
            const int text_height = title_lines(f, title, x + 12, y, width - 24, size, false, 2, gray, false);
            if (text_height <= height - 12) {
                title_lines(f, title, x + 12, y + (height - text_height) / 2, width - 24, size, false, 2, gray, true, true);
                return;
            }
            const int line_pitch = size + 8;
            if (height >= size + line_pitch + 8) {
                const int first_middle = y + (height - line_pitch) / 2;
                title_lines(f, title, x + 12, top_for_middle(f, size, first_middle), width - 24, size, false, 2,
                            gray, true, true);
                return;
            }
        }
        center_font(f, title, x, top_for_middle(f, size, y + height / 2), width, size, gray, false);
    }
    void button(int id, const std::string &title, int x, int y, int w, int h = 88,
                bool selected = false, int size = 28, bool bold = false) {
        if (selected)
            canvas.fill_rect(x, y, w, h, 1);
        else
            outline(x, y, w, h);
        button_label(title, x, y, w, h, size, selected ? 15 : 1, bold || selected);
        hits.push_back({x, y, w, h, id});
    }
    void draw_top_tabs(int active_tab) {
        constexpr int tabs_h = 80, tab_w = 171, tab_mid = 39;
        canvas.fill_rect(0, 0, 684, tabs_h, 15);
        canvas.fill_rect(0, tabs_h - 2, 684, 2, 1);
        const char* labels[4] = {tr("书库"), statistics_entry(false), tr("导入"), tr("设置")};
        const int ids[4] = {Library, StatisticsOpen, Import, Settings};
        for (int i = 0; i < 4; ++i) {
            const int x = i * tab_w;
            if (i == active_tab) {
                center_font(ui_bold, labels[i], x, top_for_middle(ui_bold, 28, tab_mid), tab_w, 28, 1, false);
                canvas.fill_rect(x + 24, tabs_h - 8, tab_w - 48, 6, 1);
            } else {
                const bool enabled = (i == 0 || i == 3 || card_available);
                if (enabled) {
                    center_font(ui, labels[i], x, top_for_middle(ui, 24, tab_mid), tab_w, 24, 1, false);
                    hits.push_back({x, 0, tab_w, tabs_h, ids[i]});
                }
            }
        }
    }
    void header(const std::string &title, int back = Back, const std::string &parent = {}, int right_edge = 660,
                graphics::Font* title_font = nullptr, graphics::Font* parent_font = nullptr) {
        constexpr int hdr_h = 80, hdr_mid = 39;
        canvas.fill_rect(0, 0, 684, hdr_h, 15);
        int left = 24;
        if (back) {
            const auto label = "‹ " + (parent.empty() ? std::string(tr("书库")) : parent);
            auto& font = parent_font ? *parent_font : ui;
            const int width = std::min(text_width(font, label, 24), 220);
            text(font, label, 24, top_for_middle(font, 24, hdr_mid), 24, width, 1, false);
            const int div_x = 24 + width + 18;
            canvas.fill_rect(div_x, 20, 2, 40, 9);
            hits.push_back({0, 0, div_x, hdr_h, back});
            left = div_x + 20;
        }
        auto& tfont = title_font ? *title_font : ui_bold;
        const int avail = std::max(40, right_edge - left);
        int tsize = 28;
        while (tsize > 20 && text_width(tfont, title, tsize) > avail) tsize -= 2;
        text(tfont, title, left, top_for_middle(tfont, tsize, hdr_mid), tsize, avail, 1, false);
        canvas.fill_rect(0, hdr_h - 2, 684, 2, 1);
    }
    void disabled_button(const std::string &label, int x, int y, int w, int h = 88, int size = 28) {
        button_label(label, x, y, w, h, size, 5);
    }
    void danger_button(int id, const std::string &label, int x, int y, int w, int h = 96) {
        outline(x, y, w, h);
        button_label(label, x, y, w, h, 28, 1);
        hits.push_back({x, y, w, h, id});
    }
    const std::string &current_notice() const {
        return view == View::Library && !cover_notice.empty() ? cover_notice : message;
    }
    const std::string &notice() {
        notice_shown = notice_shown || !current_notice().empty();
        return current_notice();
    }
    static constexpr int footer_zone = 1120;
    void footer_bar(const std::string &hint, std::size_t index = 0, std::size_t total = 1) {
        if (total > 1) {
            constexpr int fy = 1130, fh = 86, mid_y = 1173;
            canvas.fill_rect(0, fy, 684, fh, 15);
            canvas.fill_rect(24, fy, 636, 2, 1);
            text(ui, tr("‹ 上一屏"), 24, top_for_middle(ui, 24, mid_y), 24, 180, 1, false);
            hits.push_back({0, fy, 200, fh, Prev});
            const std::string nxt = tr("下一屏 ›");
            const int nw = std::min(text_width(ui, nxt, 24), 180);
            text(ui, nxt, 660 - nw, top_for_middle(ui, 24, mid_y), 24, nw + 2, 1, false);
            hits.push_back({484, fy, 200, fh, Next});
            if (!hint.empty()) {
                center_font(ui, hint, 200, top_for_middle(ui, 22, mid_y), 284, 22, 1, false);
            } else {
                const std::string cur_s = std::to_string(index + 1);
                const std::string tot_s = " / " + std::to_string(total);
                const int cw = text_width(ui_bold, cur_s, 28);
                const int tw = text_width(ui, tot_s, 24);
                const int num_x = 342 - (cw + tw) / 2;
                ui_bold.set_pixel_size(28);
                const int bold_top = top_for_middle(ui_bold, 28, mid_y - 10);
                const int baseline = bold_top + ui_bold.metrics().ascender;
                ui.set_pixel_size(24);
                const int reg_top = baseline - ui.metrics().ascender;
                text(ui_bold, cur_s, num_x, bold_top, 28, cw + 2, 1, false);
                text(ui, tot_s, num_x + cw, reg_top, 24, tw + 2, 1, false);
                constexpr int bar_w = 112, bar_h = 7, gap = 5;
                const std::size_t ticks = std::min<std::size_t>(total, 8);
                const std::size_t active_tick = total <= 8 ? index : std::min<std::size_t>(ticks - 1, (index * ticks) / total);
                const int total_gaps = static_cast<int>(ticks - 1) * gap;
                const int tick_w = std::max(4, (bar_w - total_gaps) / static_cast<int>(ticks));
                const int actual_w = tick_w * static_cast<int>(ticks) + total_gaps;
                int tx = 342 - actual_w / 2;
                for (std::size_t t = 0; t < ticks; ++t) {
                    if (t == active_tick) canvas.fill_rect(tx, fy + 67, tick_w, bar_h, 1);
                    else outline(tx, fy + 67, tick_w, bar_h, 1, 1);
                    tx += tick_w + gap;
                }
            }
            return;
        }
        constexpr int width = 684, height = 96, size = 24;
        canvas.fill_rect(0, footer_zone, width, height, 15);
        if (hint.empty()) return;
        canvas.fill_rect(24, footer_zone, 636, 2, 1);
        if (text_width(ui, hint, size) <= 636) text(ui, hint, 24, top_for_middle(ui, size, footer_zone + height / 2), size, 636, 1, false);
        else {
            const int text_height = title_lines(ui, hint, 24, 0, 636, size, false, 2, 1, false);
            title_lines(ui, hint, 24, footer_zone + (height - text_height) / 2, 636, size, false, 2, 1, true);
        }
    }
    void footer_bar(const std::string &previous, const std::string &middle, const std::string &next, bool center_hint = false) {
        constexpr int width = 684, height = 96, side_width = 205, next_left = width - side_width, size = 24;
        canvas.fill_rect(0, footer_zone, width, height, 15);
        canvas.line(0, footer_zone, width - 1, footer_zone, 1, 2);
        const bool library = view == View::Library;
        const int text_top = library || view == View::Statistics
            ? top_for_middle(ui, size, footer_zone + height / 2) : footer_zone + 34;
        for (int x : {side_width, next_left}) canvas.line(x, footer_zone, x, footer_zone + height - 1, 1, 2);
        if (!previous.empty()) {
            if (library) center(previous, 0, text_top, side_width, size);
            else text(previous, 36, text_top, size, 160);
            hits.push_back({0, footer_zone, side_width, height, Prev});
        }
        if (!next.empty()) {
            if (library) center(next, next_left, text_top, side_width, size);
            else text(next, 648 - std::min(text_width(next, size), 160), text_top, size, 160);
            hits.push_back({next_left, footer_zone, side_width, height, Next});
        }
        if (center_hint) center(middle, side_width + 8, text_top, next_left - side_width - 16, size);
        else center(middle, side_width, text_top, next_left - side_width, size, 3);
    }
    int title_lines(const std::string &value, int x, int y, int width, int size, bool bold = false, int max_rows = 2,
                    std::uint8_t gray = 1, bool draw = true, bool centered = false, int line_height_override = 0);
    int title_lines(graphics::Font& font, const std::string &value, int x, int y, int width, int size,
                    bool bold = false, int max_rows = 2, std::uint8_t gray = 1, bool draw = true, bool centered = false,
                    int line_height_override = 0);
    bool typography_changed() const {
        const auto &applied = edit_snapshot.config.settings;
        return reset_overrides || draft.original_epub != applied.original_epub || draft.embedded_fonts != applied.embedded_fonts ||
            draft.reading_line != applied.reading_line || draft.reading_line_full != applied.reading_line_full || draft.txt_reflow != applied.txt_reflow ||
            draft.original_weight_adjustment != applied.original_weight_adjustment || draft.justify != applied.justify ||
            draft.fullscreen_reading != applied.fullscreen_reading || draft.font != applied.font || draft.font_weight != applied.font_weight || draft.font_size_px != applied.font_size_px ||
            draft.line_height != applied.line_height || draft.margin_x_px != applied.margin_x_px ||
            draft.paragraph_gap_lines != applied.paragraph_gap_lines || draft.indent_chars != applied.indent_chars;
    }
    std::string chapter_label() const {
        if (txt_name(book_path) && document.metadata().txt_headings.empty()) return tr("正文");
        if (!document.metadata().txt_headings.empty()) {
            const auto current = current_toc();
            return current < document.toc().size() ?
                reading_footer::chapter_label(document.toc()[current].label, current) : tr("正文");
        }
        for (const auto &item : document.toc())
            if (item.resource == chapter.resource && !item.label.empty()) return reading_footer::chapter_label(item.label, chapter_index);
        return trf("第 {chapter} 章", {{"chapter", std::to_string(chapter_index + 1)}});
    }
    std::uint32_t total_pages() const {
        std::size_t total = 0;
        for (const auto &item : chapter_pages)
            for (const auto &starts : item) total += starts.size();
        return static_cast<std::uint32_t>(total);
    }
    std::uint32_t current_page() const {
        return current_page(page.start);
    }
    std::uint32_t current_page(std::size_t start) const {
        return counted_page(chapter_index, chapter.part, start);
    }
    std::uint32_t counted_page(std::size_t index, std::uint32_t in_part, std::size_t start) const {
        const auto &spine = document.spine();
        if (!pages_complete || index >= spine.size() || !spine[index].linear) return 0;
        const auto &parts = chapter_pages[index];
        if (in_part >= parts.size() || parts[in_part].empty()) return 0;
        std::size_t before = 0;
        for (std::size_t i = 0; i < index; ++i)
            for (const auto &starts : chapter_pages[i]) before += starts.size();
        for (std::uint32_t part = 0; part < in_part; ++part) before += parts[part].size();
        const auto &starts = parts[in_part];
        const auto within = std::upper_bound(starts.begin(), starts.end(), static_cast<std::uint32_t>(start)) - starts.begin();
        return static_cast<std::uint32_t>(before + std::max<std::ptrdiff_t>(1, within));
    }
    std::pair<std::uint64_t, std::uint64_t> estimated_position(std::size_t end) const {
        return estimated_position(chapter_index, loaded_part(end));
    }
    sync::PartPosition loaded_part(std::size_t offset) const {
        return {chapter.part, static_cast<std::uint32_t>(offset), static_cast<std::uint32_t>(chapter.text.size()),
                chapter.last_part};
    }
    std::pair<std::uint64_t, std::uint64_t> estimated_position(std::size_t index, const sync::PartPosition &at) const;
    double estimated_fraction(std::size_t end) const {
        const auto [read, total] = estimated_position(end);
        return total ? static_cast<double>(read) / total : 0;
    }
    int book_percent_value(std::size_t start, std::size_t end) const {
        return book_percent_value(chapter_index, loaded_part(end), start);
    }
    int book_percent_value(std::size_t index, const sync::PartPosition &at, std::size_t start) const {
        if (const auto current = counted_page(index, at.part, start))
            return static_cast<int>(static_cast<std::uint64_t>(current) * 100 / total_pages());
        const auto [read, total] = estimated_position(index, at);
        return total ? static_cast<int>(read * 100 / total) : 0;
    }
    std::string book_percent(std::size_t start, std::size_t end) const {
        return std::to_string(book_percent_value(start, end)) + "%";
    }
    std::string book_percent() const {
        return book_percent(page.start, page.end);
    }
    std::string confirmed_book_position() const {
        const auto end = session.visible_record() ? confirmed_page_end : loaded_part(offset);
        const auto percent = std::to_string(book_percent_value(chapter_index, end, offset)) + "%";
        if (const auto current = counted_page(chapter_index, end.part, offset))
            return std::to_string(current) + " / " + std::to_string(total_pages()) + " · " + percent;
        if (pages_complete) return trf("共 {count} 页 · {percent}", {{"count", std::to_string(total_pages())}, {"percent", percent}});
        return percent;
    }
    std::pair<std::size_t, std::size_t> estimated_pages() const {
        const auto& spine = document.spine();
        std::uint64_t total_bytes = 0, counted_bytes = 0;
        std::size_t counted_pages = 0;
        for (std::size_t i = 0; i < spine.size(); ++i) {
            if (!spine[i].linear) continue;
            total_bytes += spine[i].bytes;
            if (i < counted.size() && counted[i] && i < chapter_pages.size() && spine[i].bytes > 0) {
                std::size_t ch_pages = 0;
                for (const auto& part : chapter_pages[i]) ch_pages += part.size();
                if (ch_pages > 0) {
                    counted_bytes += spine[i].bytes;
                    counted_pages += ch_pages;
                }
            }
        }
        if (total_bytes == 0) return {0, 0};
        double bytes_per_page = 0.0;
        if (counted_pages > 0 && counted_bytes > 0) {
            bytes_per_page = static_cast<double>(counted_bytes) / static_cast<double>(counted_pages);
        } else {
            const double font_scale = 30.0 / std::max(16, settings.font_size_px);
            const double line_scale = 1.5 / std::max(1.0, settings.line_height);
            bytes_per_page = std::clamp(1400.0 * font_scale * font_scale * line_scale, 350.0, 6000.0);
        }
        const auto est_total = std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(static_cast<double>(total_bytes) / bytes_per_page)));
        const double frac = estimated_fraction(page.end);
        const auto est_cur = std::clamp<std::size_t>(
            static_cast<std::size_t>(std::llround(frac * static_cast<double>(est_total))), 1, est_total);
        return {est_cur, est_total};
    }
    std::string footer_position_text() const {
        switch (footer_position) {
        case reading_footer::Position::Hidden:
            return {};
        case reading_footer::Position::Chapters:
            if (!document.metadata().txt_headings.empty()) {
                const auto current = current_toc();
                const auto total = std::to_string(document.toc().size());
                return current < document.toc().size() ?
                    trf("第 {chapter} 章 / 共 {total} 章", {{"chapter", std::to_string(current + 1)}, {"total", total}}) : trf("正文 · 共 {total} 章", {{"total", total}});
            }
            return trf("第 {chapter} 章 / 共 {total} 章", {{"chapter", std::to_string(chapter_index + 1)}, {"total", std::to_string(document.spine().size())}});
        case reading_footer::Position::ChapterName:
            return chapter_label();
        case reading_footer::Position::Percent:
            if (const auto current = current_page())
                return reading_footer::percent(static_cast<double>(current) / total_pages());
            return reading_footer::percent(estimated_fraction(page.end), pages_complete);
        case reading_footer::Position::Pages:
            if (const auto current = current_page())
                return std::to_string(current) + " / " + std::to_string(total_pages());
            if (pages_complete) return trf("共 {count} 页", {{"count", std::to_string(total_pages())}});
            if (const auto est = estimated_pages(); est.second > 0)
                return "~" + std::to_string(est.first) + " / " + std::to_string(est.second);
            if (pages_failed) return tr("页数未知");
            return counting_blocked == chapter_index ? tr("等待统计页数") : tr("正在统计页数");
        }
        return {};
    }
    bool needs_confirmation(const sync::Config& config) const {
        return unconfirmed_upload && unconfirmed_upload->record.book_id == document.metadata().book_id &&
               same_account(config, uncertain_config);
    }
    std::string sync_badge() const {
        if (txt_name(book_path)) return tr("仅本地");
        if (session.needs_save()) return tr("尚未保存");
        if (active_network) return tr("同步中");
        if (!badge_configured) return tr("未配置");
        const auto& config = badge_config;
        if (needs_confirmation(config)) return tr("同步未完成");
        if (acknowledged_record && session.saved_record() && *acknowledged_record == *session.saved_record() && same_account(config, acknowledged_config))
            return tr("已同步");
        return tr("待上传");
    }
    void reading_header(bool panel = false);
    static constexpr int bookmark_cell_left = 584;
    static constexpr int panel_strip = 56;
    static constexpr int typography_card_height = 88, typography_card_pitch = 100;
    static constexpr int typography_actions_top = 1128, typography_action_height = 72;
    static constexpr int panel_card_left = 24, panel_card_right = 348, panel_card_width = 312;
    int typography_card_rows() const { return txt_name(book_path) || !draft.original_epub ? 4 : 3; }
    int typography_cards_top() const {
        const int last_row_top = txt_name(book_path) || !draft.original_epub ? 1024 : 980;
        return last_row_top - (typography_card_rows() - 1) * typography_card_pitch;
    }
    int typography_style_top() const { return typography_cards_top() - 16 - 72; }
    int typography_tabs_top() const {
        return typography_style_top() - 16 - 100;
    }
    int typography_strip_top() const { return typography_tabs_top() - panel_strip; }
    void draw_reading_tabs(int active) {
        constexpr int tab_h = 80, back_w = 84, tab_w = 150;
        const int ids[] = {Contents, Typography, Sync, Refresh};
        const char* names[] = {tr("目录"), tr("排版"), tr("同步"), tr("模式")};
        canvas.fill_rect(0, 0, 684, tab_h, 15);
        center_font(ui, "‹", 0, top_for_middle(ui, 34, 38), back_w, 34, 1, false);
        canvas.fill_rect(back_w, 22, 2, 36, 9);
        hits.push_back({0, 0, back_w, tab_h, Back});
        for (int i = 0; i < 4; ++i) {
            const int x = back_w + i * tab_w;
            const bool is_active = ids[i] == active;
            auto& f = is_active ? ui_bold : ui;
            center_font(f, names[i], x, top_for_middle(f, 23, 38), tab_w, 23, is_active ? 1 : 3, false);
            if (is_active) canvas.fill_rect(x + 22, tab_h - 8, tab_w - 44, 6, 1);
            hits.push_back({x, 0, tab_w, tab_h, ids[i]});
        }
        canvas.fill_rect(0, tab_h - 2, 684, 2, 1);
    }
    void tabs(int top, int active) {
        const int ids[] = {Contents, Typography, Sync, Refresh};
        const char *names[] = {tr("目录"), tr("排版"), tr("同步"), tr("刷新模式")};
        canvas.fill_rect(0, top - panel_strip, 684, panel_strip + 100, 15);
        canvas.line(0, top - panel_strip, 683, top - panel_strip, 1, 3);
        const auto collapse_label = tr("收起");
        const int collapse_width = text_width(collapse_label, 24);
        text(collapse_label, 622 - collapse_width, top_for_middle(ui, 24, top - panel_strip / 2), 24, collapse_width, 3);
        canvas.line(634, top - 32, 641, top - 25, 3, 2);
        canvas.line(641, top - 25, 648, top - 32, 3, 2);
        hits.push_back({0, top - panel_strip, 684, panel_strip, Back});
        for (int i = 0; i < 4; ++i) {
            const int x = i * 171;
            if (ids[i] == active) canvas.fill_rect(x + 40, top + 86, 171 - 80, 3, 1);
            const auto label = ids[i] == Refresh && text_width(names[i], 28) > 155 ? tr("模式") : names[i];
            center(label, x, top_for_middle(ui, 28, top + 50), 171, 28, 1, ids[i] == active);
            hits.push_back({x, top, 171, 100, ids[i]});
        }
        canvas.line(0, top, 683, top, 1, 2);
        canvas.line(0, top + 99, 683, top + 99, 1, 2);
    }
    void tool_icon(int id, int cx, int cy);
    void note(const std::string &value, int y = 1020) {
        text(value, 36, y, 24, 612, 3);
    }
    void force_refresh() {
        const auto &visible = session.visible_record();
        display.present({{"ui", 0, 0, ++ui_sequence}, visible ? visible->anchor : Anchor{},
                         FramePurpose::ManualRefresh, RefreshIntent::FullClean});
    }
    void overlay(bool full = false) {
        display.present({{"ui", 0, 0, ++ui_sequence},
                         {},
                         FramePurpose::Overlay,
                         full ? RefreshIntent::FullClean : RefreshIntent::Content});
    }
    void defer(const std::string &status, std::function<void()> work) {
        if (display.busy())
            return;
        if (view == View::Reading) {
            canvas.fill_rect(0, footer_top, 684, 1216 - footer_top, 15);
            text(status, 36, top_for_middle(ui, 22, footer_top + (1216 - footer_top) / 2), 22, 612, 3);
        } else footer_bar(status);
        deferred = std::move(work);
        overlay();
    }
    static bool has_reading_header(const ReaderSettings& cfg) {
        return !cfg.fullscreen_reading && (cfg.header_mode != "none" || cfg.header_clock != "none");
    }
    int page_bookmark_height() const { return has_reading_header(settings) ? 38 : (fullscreen_margin_y_px - 2); }
    int reading_touch_bottom() const { return settings.fullscreen_reading ? 1216 : footer_top; }
    int reading_status_top() const { return settings.fullscreen_reading ? fullscreen_notice_top : footer_top; }
    static int reading_top(const ReaderSettings& cfg) {
        return has_reading_header(cfg) ? 46 : fullscreen_margin_y_px;
    }
    static int reading_bottom(const ReaderSettings& cfg) {
        if (cfg.fullscreen_reading) return 1216 - fullscreen_margin_y_px;
        const bool has_footer_text = cfg.footer_position != "none" || cfg.footer_battery != "none";
        const bool has_bar = cfg.progress_bar != "none";
        const int bar_h = cfg.progress_bar_thickness == "thin" ? 3 : cfg.progress_bar_thickness == "thick" ? 10 : 6;
        if (has_footer_text) {
            if (has_bar) {
                const int bar_y = 1216 - bar_h - 4;
                const int footer_mid_y = bar_y - 15;
                return std::min(footer_top - 2, footer_mid_y - 25);
            }
            return footer_top - 2;
        }
        if (has_bar) {
            return 1216 - bar_h - 14;
        }
        return 1216 - fullscreen_margin_y_px;
    }
    graphics::LayoutSpec reading_layout(const ReaderSettings& cfg, bool return_bar = false) {
        const int bottom = reading_bottom(cfg);
        auto spec = layout(cfg, return_bar ? 144 : reading_top(cfg), bottom);
        spec.bleed_to_screen_top = !has_reading_header(cfg) && !return_bar;
        return spec;
    }
    graphics::LayoutSpec layout(const ReaderSettings &cfg, int top, int bottom) {
        graphics::LayoutSpec spec;
        spec.left = cfg.margin_x_px;
        spec.top = top;
        spec.width = 684 - 2 * spec.left;
        spec.height = bottom - top;
        spec.font_px = cfg.font_size_px;
        spec.original_epub = cfg.original_epub && !txt_name(book_path);
        spec.embedded_fonts = spec.original_epub && cfg.embedded_fonts;
        spec.reading_line = cfg.reading_line == "dash" ? 1 : (cfg.reading_line == "dot" ? 2 : 0);
        spec.reading_line_full = cfg.reading_line_full;
        spec.original_weight_adjustment = spec.original_epub ? cfg.original_weight_adjustment : 0;
        spec.justify = !spec.original_epub && cfg.justify;
        spec.limit_english_justification = spec.justify;
        spec.txt_reflow = cfg.txt_reflow && txt_name(book_path);
        body.set_pixel_size(spec.font_px);
        spec.indent_chars = cfg.indent_chars;
        spec.paragraph_gap = static_cast<int>(
            std::lround(cfg.paragraph_gap_lines * cfg.font_size_px * cfg.line_height));
        spec.line_height = std::max(static_cast<int>(std::lround(cfg.line_height * spec.font_px)),
                                    spec.font_px);
        return spec;
    }
    void load_fonts(const ReaderSettings *preview = nullptr);
    void load_library_font(const std::string& path);
    graphics::Font& library_text_font() {
        auto& font = library_uses_body ? body : library_font;
        return font.valid() ? font : ui;
    }
    void scan_fonts() {
        fonts.clear();
        DIR *dir = opendir((root + "/Fonts").c_str());
        if (dir) {
            for (int visited = 0; visited < 2048 && fonts.size() < kMaxScannedFonts; ++visited) {
                const auto *item = readdir(dir);
                if (!item) break;
                const std::string name = item->d_name;
                if (name.size() <= 4 || name.front() == '.') continue;
                auto extension = name.substr(name.size() - 4);
                for (auto &c : extension) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (extension == ".ttf" || extension == ".otf") {
                    std::string lower = name;
                    for (auto &c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                    if (lower == "fallback.ttf" || lower == "fallback.otf") continue;
                    fonts.push_back("Fonts/" + name);
                }
            }
            closedir(dir);
            std::sort(fonts.begin(), fonts.end());
        }
        if (std::find(fonts.begin(), fonts.end(), "Fonts/Literata.ttf") == fonts.end())
            fonts.insert(fonts.begin(), "Fonts/Literata.ttf");
        if (std::find(fonts.begin(), fonts.end(), settings.font) == fonts.end())
            fonts.push_back(settings.font);
    }
    bool initialize(bool resume_last_book = false) {
        const bool first_boot = store.needs_onboarding();
        last_clock_sync_at = store.last_clock_sync();
        refresh_badge_config();
        if (!ui.open_fallback() || !ui_bold.open_fallback_bold()) return false;
        const auto configuration = store.load_settings();
        settings = configuration.settings;
        apply_frontlight();
        apply_panel_vcom();
        apply_screen_offset();
        if (!configuration.diagnostics.empty()) settings.statistics.enabled = false;
        adopt_statistics_options(settings.statistics);
        library_grid = settings.library_view == "grid";
        library_sort = settings.library_sort;
        std::string detail;
        const auto recent = store.load_last_book(detail);
        if (recent) {
            last_book = *recent;
            last_recorded = *recent;
        }
        scan_fonts();
        load_fonts();
        {
            std::string rtc_path;
            off_t rtc_size = 0;
            time_t rtc_mod = 0;
            ino_t rtc_ino = 0;
            DocumentMetadata rtc_meta;
            if (controlled_storage && rtc_book_identity_load(rtc_path, rtc_size, rtc_mod, rtc_ino, rtc_meta)) {
                identities[rtc_path] = {rtc_size, rtc_mod, rtc_ino, std::move(rtc_meta), {}, ++identity_touch};
            }
        }
        const bool fast_resume = resume_last_book && !first_boot && card_available && !last_book.empty();
        if (fast_resume) {
            // Defer full SD library scan (~1-2.5s) until user actually returns to Library.
            library_listing_dirty = true;
            library_listing_refresh = LibraryListingRefresh::Scan;
            if (open(last_book)) {
                // Keep lock screen visible while EPUB loads instead of burning ~1s on a Loading full-clear.
                if (chapter_feedback_after) {
                    chapter_feedback_after = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
                }
                update_boot();
                return true;
            }
        }
        if (card_available) {
            adopt_library_listing(scan_library_directory(store, root, settings, folder, last_book), settings);
            for (const auto* directory : {"Fonts", "LockScreens", "Dictionaries"}) {
                int error_number = 0;
                store.create_top_level_directory(directory, error_number);
            }
        }
        draw_library();
        update_boot();
        if (first_boot && view == View::Library) start_onboarding(false);
        overlay(true);
        return true;
    }
    enum class LibraryScanMode { Reload, Navigate, ReuseEntries, ReturnFromReading };
    void scan_library(LibraryScanMode mode = LibraryScanMode::Reload);
    void adopt_library_listing(LibraryListing listing, const ReaderSettings& options);
    bool library_work_allowed() const {
        return view == View::Library && card_available && !usb_prepared && !portal_live &&
               !statistics_serial_transfer && !sleep_destination_captured;
    }
    bool poll_library_scan(bool input_pending);
    static constexpr int library_list_row_height = 110;
    bool library_resume() const { return (folder.empty() || folder_root) && (has_book() || !last_book.empty()); }
    std::size_t library_page_size() const {
        if (library_resume()) return library_grid ? 6 : 4;
        return library_grid ? 9 : 8;
    }
    std::size_t library_begin() const { return library_page * library_page_size(); }
    std::size_t library_pages() const {
        const auto size = library_page_size();
        return library_listing.entries.empty() ? 1 : 1 + (library_listing.entries.size() - 1) / size;
    }
    std::string recent_date(std::int64_t utc) const {
        const auto now = static_cast<std::int64_t>(std::time(nullptr));
        if (now < provision::clock_floor || utc < provision::clock_floor || utc > now) return "";
        const auto days = (now + 7 * 3600) / 86400 - (utc + 7 * 3600) / 86400;
        if (days == 0) return tr("今天");
        if (days == 1) return tr("昨天");
        if (days < 30) return trf("{count} 天前", {{"count", std::to_string(days)}});
        const auto shifted = static_cast<std::time_t>(utc + 7 * 3600);
        std::tm date{};
        if (!gmtime_r(&shifted, &date)) return "";
        char value[12]; std::strftime(value, sizeof(value), "%m-%d", &date); return value;
    }
    static std::string entry_title(const Entry &entry) {
        if (!entry.directory && !entry.title.empty()) return entry.title;
        return entry.directory ? entry.name : entry.name.substr(0, entry.name.size() - (txt_name(entry.name) ? 4 : 5));
    }
    void load_metadata(Entry &entry);
    struct PendingPosition {
        std::string name, bytes, book_id;
        Anchor anchor;
    };
    std::optional<PendingPosition> pending_position;
    void remember_position() {
        if (!has_book() || !card_available || !session.visible_record() || page.end <= page.start) return;
        const auto name = FileStore::position_cache_name(book_path);
        auto bytes = store.encode_cached_position(book_path, *session.visible_record(), chapter_label(), book_percent(), settings.language);
        if (bytes.empty()) return;
        if (session.needs_save()) {
            pending_position = PendingPosition{name, std::move(bytes), document.metadata().book_id, session.visible_record()->anchor};
            return;
        }
        pending_position.reset();
        store.save_cache(name, bytes);
    }
    void describe(Entry &entry);
    bool cached_cover(const CoverEntry &entry, std::vector<std::uint8_t> &pixels) {
        std::string cached;
        if (store.load_cache(entry.name, entry.header.size() + entry.bytes, cached) != StoreStatus::Ok ||
            cached.compare(0, entry.header.size(), entry.header) != 0 ||
            cached.size() != entry.header.size() + entry.bytes)
            return false;
        pixels.assign(cached.begin() + static_cast<std::ptrdiff_t>(entry.header.size()), cached.end());
        return true;
    }
    std::optional<std::vector<std::uint8_t>> decode_cover(const std::string &relative, const CoverEntry &entry,
                                           int width, int height, bool crop) {
        const auto identity = sha256_file(root + "/" + relative);
        if (identity.empty()) return std::nullopt;
        graphics::Canvas thumbnail(width, height);
        std::vector<std::uint8_t> encoded;
        std::string detail;
        ContentFailureKind failure_kind;
        const bool read = EpubDocument::read_cover(root + "/" + relative, encoded, detail, {}, &failure_kind);
        const bool loaded = read &&
            graphics::render_image(thumbnail, encoded, 0, 0, width, height, detail, crop, {}, &failure_kind);
        if (!loaded && !content_failure_is_permanent(failure_kind)) return std::nullopt;
        if (!loaded && sha256_file(root + "/" + relative) != identity) return std::nullopt;
        store.save_cache(entry.name, loaded ? entry.header + std::string(thumbnail.pixels().begin(), thumbnail.pixels().end())
                                           : entry.header + cover_failure_payload(identity, failure_kind));
        return loaded ? thumbnail.pixels() : std::vector<std::uint8_t>{};
    }
    std::vector<std::uint8_t> cover_pixels(const std::string &relative, const struct stat &info,
                                           int width, int height, bool crop) {
        const auto entry = cover_entry(relative, info, width, height, crop);
        std::vector<std::uint8_t> pixels;
        return cached_cover(entry, pixels) ? pixels : decode_cover(relative, entry, width, height, crop).value_or(std::vector<std::uint8_t>{});
    }
    void blit(const std::vector<std::uint8_t> &pixels, int x, int y, int width, int height) {
        const int stride = (width + 1) / 2;
        for (int row = 0; row < height; ++row)
            for (int column = 0; column < width; ++column) {
                const auto packed = pixels[row * stride + column / 2];
                canvas.pixel(x + column, y + row, column % 2 ? packed >> 4 : packed & 15);
            }
    }
    static constexpr int kRowCoverWidth = 59, kRowCoverHeight = 80;
    static constexpr int kContinueCoverWidth = 96, kContinueCoverHeight = 128;
    void blit_reduced(const std::vector<std::uint8_t> &pixels, int source_width, int source_height,
                      int x, int y, int width, int height) {
        const int stride = (source_width + 1) / 2;
        for (int row = 0; row < height; ++row) {
            const int top = std::min(source_height - 1, row * source_height / height);
            const int bottom = std::min(source_height, std::max(top + 1, (row + 1) * source_height / height));
            for (int column = 0; column < width; ++column) {
                const int left = std::min(source_width - 1, column * source_width / width);
                const int right = std::min(source_width, std::max(left + 1, (column + 1) * source_width / width));
                int sum = 0;
                for (int v = top; v < bottom; ++v)
                    for (int u = left; u < right; ++u) {
                        const auto packed = pixels[v * stride + u / 2];
                        sum += u % 2 ? packed >> 4 : packed & 15;
                    }
                canvas.pixel(x + column, y + row, static_cast<std::uint8_t>(sum / ((bottom - top) * (right - left))));
            }
        }
    }
    enum class Cover { Drawn, None, Undecoded };
    Cover draw_cover(const Entry &entry, int x, int y, bool decode,
                     int width = kLibraryCoverWidth, int height = kLibraryCoverHeight);
    std::string library_location() const {
        return library_home_root.empty() ? tr("已设置的书库目录") : " " + library_home_root + "/";
    }
    std::string direct_copy_hint() {
        auto path = library_home_root;
        bool cut = false;
        const auto line = [&] { return tr("拷到卡上 ") + std::string(cut ? "…/" : "") + path + tr("/，插回后重启设备"); };
        for (auto slash = path.find('/'); text_width(line(), 22) > 554 && slash != std::string::npos; slash = path.find('/')) {
            path.erase(0, slash + 1);
            cut = true;
        }
        return path.empty() || text_width(line(), 22) > 554 ? tr("拷到卡上已设置的书库目录，插回后重启设备") : line();
    }
    static constexpr int kSectionGap = 56;
    void draw_first_use() {
        text(tr("书库里还没有书"), 36, 160, 40, 612, 1, true);
        text(tr("选一种方式放入 EPUB 或 TXT"), 36, 222, 26, 612, 3);
        canvas.line(24, 288, 660, 288, 1, 2);
        settings_row(UsbStart, tr("USB 连接电脑"), tr("电脑直接管理 TF 卡，退出时重启"), 288, 1);
        settings_row(WifiUpload, tr("Wi-Fi 传书"), tr("经设备热点，手机扫码上传，不需要路由器"), 420, 1);
        settings_row(0, tr("直接放入 TF 卡"), direct_copy_hint(), 552, 1);
        button(Help, tr("查看使用说明"), 24, 684 + kSectionGap, 636, 96, false, 30);
        wrapped("Built-in Literata (OFL 1.1) supports English and Vietnamese out of the box. You can also place extra TTF or OTF fonts in Fonts/ on the microSD card and select them in Layout.", 36, 684 + kSectionGap + 96 + 40, 612, 22, true, 3);
    }
    void draw_library(bool decode = false, bool keep_cover_attempts = false);
    bool open(std::string path);
    bool finish_open(const std::string& path, ContentJob::Result* loaded = nullptr);
    bool restore_confirmed_position() {
        const auto record =
            session.visible_record() ? session.visible_record() : session.saved_record();
        if (!record) {
            draw_library();
            overlay();
            return false;
        }
        std::uint32_t position;
        if (!seek(record->anchor, position, tr("已显示位置无法恢复")))
            return false;
        offset = position;
        return true;
    }
    bool recover_body() {
        if (!card_available) {
            draw_library(); overlay();
            return false;
        }
        const auto record = session.visible_record() ? session.visible_record() : session.saved_record();
        std::uint32_t position;
        if (async_content && record && (author_fonts_released || !chapter.offset_for(record->anchor, position)))
            return begin_seek(record->anchor);
        if (author_fonts_released && !async_content) {
            author_fonts = prepare_embedded_fonts(store, document, chapter, author_fonts_stable);
            author_fonts_released = false;
        }
        return restore_confirmed_position() && show_page(offset);
    }
    std::uint32_t restored_offset = 0;
    static bool memory_error(const std::string &detail) {
        return detail.rfind(kChapterMemoryError, 0) == 0;
    }
    std::string chapter_error(const std::string &detail) const {
        return memory_error(detail) ? tr("本章内容过大，设备内存不足，无法显示。") : trf("章节读取失败。{reason}。", {{"reason", reason(detail, tr("无法解析文件内容"))}});
    }
    bool load_with(std::size_t index, const std::function<bool(Chapter &, std::string &)> &load,
                   const std::string &missing = "") {
        clear_body_cache();
        clear_prefetch();
        std::string detail;
        Chapter candidate;
        bool loaded = load(candidate, detail);
        if (!loaded && memory_error(detail) && !chapter.text.empty()) {
            release(chapter);
            loaded = load(candidate, detail);
        }
        if (!loaded) {
            error(!missing.empty() && detail.rfind("Chapter part is not available", 0) == 0 ? missing : chapter_error(detail));
            return false;
        }
        chapter = std::move(candidate);
        author_fonts = prepare_embedded_fonts(store, document, chapter, author_fonts_stable);
        author_fonts_released = false;
        chapter_index = index;
        offset = 0;
        return true;
    }
    ChapterLoad reading_detail() const {
        return settings.original_epub && !txt_name(book_path) ? ChapterLoad::Original : ChapterLoad::Reading;
    }
    bool load_chapter(std::size_t index, std::uint32_t part = 0) {
        const StageTimer timer{"chapter_reading", 0};
        return load_with(index, [&](Chapter &loaded, std::string &detail) {
            return load_content(store, document, index, loaded, detail, reading_detail(), part);
        });
    }
    bool seek(const Anchor &anchor, std::uint32_t &position, const std::string &missing) {
        std::size_t index;
        if (!document.chapter_index_for(anchor.resource, index)) {
            error(missing);
            return false;
        }
        if (index == chapter_index && chapter.resource == anchor.resource && chapter.offset_for(anchor, position))
            return true;
        return load_with(index, [&](Chapter &loaded, std::string &detail) {
            return load_anchored_content(store, document, index, loaded, detail, reading_detail(), anchor, position);
        }, missing);
    }
    bool seek_fragment(std::size_t index, const std::string &fragment, std::uint32_t &position,
                       const std::string &missing) {
        position = 0;
        if (fragment.empty()) return load_chapter(index);
        const auto holds = [&](const Chapter &part) {
            std::uint32_t ignored;
            return part.fragment_offset(fragment, ignored);
        };
        if (!load_with(index, [&](Chapter &loaded, std::string &detail) {
                return find_content(store, document, index, loaded, detail, reading_detail(), holds);
            }, missing) || !chapter.fragment_offset(fragment, position))
            return false;
        if (position >= chapter.text.size() && !chapter.last_part) {
            position = 0;
            return load_chapter(index, chapter.part + 1);
        }
        return true;
    }
    void footer();
    void draw_battery_icon(int center_x, int center_y);
    void draw_library_battery();
    void draw_library_footer(const std::string& hint = {});
    void draw_library_page_chooser();
    std::size_t readable_offset(std::size_t start) const {
        return pico_page::readable_offset(chapter, start, settings.original_epub);
    }
    const DocumentImage* image_at(std::size_t start) const {
        return pico_page::image_at(chapter, start);
    }
    graphics::Page plan_page(std::size_t start, const graphics::LayoutSpec& spec) {
        return plan_page(chapter, start, spec);
    }
    graphics::Page plan_page(const Chapter &source, std::size_t start, const graphics::LayoutSpec& spec,
                             bool collect = true, const std::function<bool()>& stop = {}) {
        const StageTimer timer{"page_layout", 0};
        return plan_content(body, source, start, spec, collect, stop, spec.embedded_fonts ? &fonts_for(source) : nullptr);
    }
    const graphics::AuthorFonts& fonts_for(const Chapter& source) const {
        if (typography_preview && &source == &typography_preview->chapter) return typography_preview->fonts;
        return &source == &counting_chapter ? counting_fonts : author_fonts;
    }

    void reset_pages(bool keep_prepared_frames = false) {
        invalidate_counting();
        if (!keep_prepared_frames) { clear_body_cache(); clear_prefetch(); }
        const auto &spine = document.spine();
        chapter_pages.assign(spine.size(), {});
        counted.assign(spine.size(), false);
        counted_live.assign(spine.size(), false);
        for (std::size_t i = 0; i < spine.size(); ++i) counted[i] = !spine[i].linear;
        counting_index = counting_blocked = not_counting;
        release_counting();
        pages_failed = pages_dirty = pages_cache_pending = false;
        pages_cache_disabled = false;
        font_scan_turn = true;
        pages_complete = std::find(counted.begin(), counted.end(), false) == counted.end();
        pages_name.clear();
        if (reading_detail() == ChapterLoad::Original && !author_fonts_stable) { pages_cache_disabled = true; return; }
        if (builtin_body) font_identity = graphics::Font::fallback_identity();
        if (!async_content && font_identity.empty()) font_identity = sha256_file(body_font_path());
        if (!font_identity.empty()) load_pages_cache();
    }
    void load_pages_cache() {
        const auto& spine = document.spine();
        struct stat book {}, font {};
        const std::string font_file = builtin_body ? "" : font_fallback ? "Fonts/LXGWWenKai-Regular.ttf" : effective_font;
        if (stat((root + "/" + book_path).c_str(), &book) != 0 ||
            (!font_file.empty() && stat((root + "/" + font_file).c_str(), &font) != 0)) {
            pages_cache_disabled = true;
            return;
        }
        const auto spec = reading_layout(settings);
        char name[32], geometry[160];
        std::snprintf(name, sizeof(name), "%s/%016llx", spec.original_epub ? "pages-original" : "pages", path_hash(book_path));
        std::snprintf(geometry, sizeof(geometry), "%lld %lld\n%lld %lld\n%d %d %d %d %d %d %d %d %d %d %zu\n",
                      static_cast<long long>(book.st_size), static_cast<long long>(book.st_mtime),
                      static_cast<long long>(font.st_size), static_cast<long long>(font.st_mtime),
                      spec.left, spec.top, spec.width, spec.height, spec.font_px, spec.line_height,
                      spec.indent_chars, spec.paragraph_gap, spec.bleed_to_screen_top, spec.txt_reflow, spine.size());
        pages_name = name;
        const auto revision = spec.original_epub ? (spec.embedded_fonts ? ":original-pagination-v8\n" : ":original-pagination-v8-noemb\n") :
            txt_name(book_path) ? ":txt-pagination-v8\n" : ":pagination-v7\n";
        pages_header = std::string("PPPAGES3\n") + revision_for(book_path, document.metadata()) + revision + book_path + "\n" + font_file + "\n" + geometry +
            document.metadata().book_id + "\n" + font_identity + "\n";
        if (spec.justify) pages_header += "justify\n";
        if (async_content) { pages_cache_pending = true; return; }
        if (auto cached = read_page_cache(store, pages_name, pages_header, spine)) adopt_pages(std::move(*cached));
    }
    void adopt_pages(PageCache cached) {
        std::size_t combined = page_index_bytes() + cached.pages.capacity() * sizeof(PageIndices::value_type);
        for (const auto& parts : cached.pages) {
            combined += parts.capacity() * sizeof(std::vector<std::uint32_t>);
            for (const auto& starts : parts) combined += starts.capacity() * sizeof(std::uint32_t);
        }
        if (combined > max_pages_bytes) return;
        for (std::size_t i = 0; i < counted.size(); ++i) {
            if (counted[i] || (i == counting_index && !cached.counted[i])) {
                cached.pages[i] = std::move(chapter_pages[i]);
                cached.counted[i] = counted[i];
            }
        }
        chapter_pages = std::move(cached.pages); counted = std::move(cached.counted);
        counted_live = counted;
        if (counting_index != not_counting && counted[counting_index]) {
            release_counting(); counting_index = not_counting;
        }
        pages_complete = std::find(counted.begin(), counted.end(), false) == counted.end();
    }

    static std::size_t chapter_page_bytes(const PageIndices::value_type& parts) {
        PP_HOST_WORK(host_work::add(host_work::PageIndexVisits);)
        std::size_t bytes = parts.capacity() * sizeof(std::vector<std::uint32_t>);
        for (const auto& starts : parts) {
            PP_HOST_WORK(host_work::add(host_work::PageIndexVisits);)
            bytes += starts.capacity() * sizeof(std::uint32_t);
        }
        return bytes;
    }
    std::size_t page_index_bytes() const {
        std::size_t bytes = chapter_pages.capacity() * sizeof(decltype(chapter_pages)::value_type);
        for (const auto& parts : chapter_pages) bytes += chapter_page_bytes(parts);
        return bytes;
    }
    bool add_counting_part() {
        auto& parts = chapter_pages[counting_index];
        if (parts.size() == parts.capacity()) {
            const auto bytes = page_index_bytes();
            const auto unit = sizeof(std::vector<std::uint32_t>);
            if (bytes > max_pages_bytes || max_pages_bytes - bytes < unit) {
                pages_failed = true; release_counting(); return false;
            }
            const auto desired = std::max<std::size_t>(1, parts.capacity() * 2);
            parts.reserve(std::min(desired, parts.capacity() + (max_pages_bytes - bytes) / unit));
        }
        parts.emplace_back();
        return true;
    }
    bool reserve_page_starts(std::vector<std::uint32_t>& starts, std::size_t extra) {
        const auto bytes = page_index_bytes();
        const auto required = starts.size() + extra;
        const auto growth = required > starts.capacity() ? required - starts.capacity() : 0;
        if (bytes > max_pages_bytes || growth > (max_pages_bytes - bytes) / sizeof(std::uint32_t)) {
            pages_failed = true;
            release_counting();
            return false;
        }
        if (growth) {
            const auto spare = (max_pages_bytes - bytes) / sizeof(std::uint32_t);
            const auto desired = std::max<std::size_t>(required, std::max<std::size_t>(64, starts.capacity() * 2));
            starts.reserve(std::min(desired, starts.capacity() + spare));
        }
        return true;
    }
    void save_pages() {
        if (!card_available || async_content || !pages_dirty || pages_name.empty() || pages_cache_disabled) return;
        if (!write_page_cache(store, pages_name, pages_header, chapter_pages, counted)) pages_cache_disabled = true;
        pages_dirty = false;
    }
#ifdef CONFIG_IDF_TARGET_ESP32S31
    static constexpr std::size_t cache_target = 8U * 1024 * 1024;
#else
    static constexpr std::size_t cache_target = 4U * 1024 * 1024;
#endif
    std::uint64_t cache_evictions = 0;
    CacheUsage cache_usage(std::size_t page_index_size) const {
        CacheUsage usage;
        usage.body_bitmap = body_canvas ? body_canvas->pixels().capacity() : 0;
        if (next_page) usage.next_layout = next_page->glyphs.capacity() * sizeof(graphics::PositionedGlyph) +
            next_page->lines.capacity() * sizeof(graphics::TextLine);
        usage.next_bitmap = next_bitmap ? next_bitmap->pixels().capacity() : 0;
        usage.bitmap_hits = bitmap_hits;
        usage.next_chapter = prepared_chapter ? prepared_chapter_size_bytes : 0;
        usage.chapter_prefetch_hits = chapter_prefetch_hits;
        usage.chapter_stream = chapter_session ? chapter_stream_bytes : 0;
        usage.page_index = page_index_size;
        for (const auto& cover : covers) usage.cover_pixels += cover.pixels.capacity();
        usage.cover_pixels += inline_image_cache_bytes;
        if (detail_cover) usage.cover_pixels += detail_cover->pixels().capacity();
        if (custom_sleep_image) usage.cover_pixels += custom_sleep_image->pixels().capacity();
        if (sleep_cover_image) usage.cover_pixels += sleep_cover_image->pixels().capacity();
        usage.cover_pixels += sleep_wait_footer ? kSleepWaitFooterBytes : 0;
        usage.ui_glyph_bytes = ui.cached_glyph_bytes(); usage.body_glyph_bytes = body.cached_glyph_bytes();
        usage.ui_glyphs = ui.cached_glyphs(); usage.body_glyphs = body.cached_glyphs();
        usage.ui_advances = ui.cached_advances(); usage.body_advances = body.cached_advances();
        for (const auto& face : author_fonts.faces) if (face) {
            usage.body_glyph_bytes += face->cached_glyph_bytes();
            usage.body_glyphs += face->cached_glyphs();
            usage.body_advances += face->cached_advances();
        }
        usage.library_glyph_bytes = library_font.cached_glyph_bytes();
        usage.library_glyphs = library_font.cached_glyphs(); usage.library_advances = library_font.cached_advances();
        usage.evictions = cache_evictions; usage.target = cache_target;
        usage.retained = (chapter_cache ? chapter_cache->bytes.capacity() : 0) +
            (recent_chapter_cache ? recent_chapter_cache->bytes.capacity() : 0) + usage.next_chapter + usage.chapter_stream +
            usage.body_bitmap + usage.next_layout + usage.next_bitmap +
            usage.page_index + usage.cover_pixels + usage.ui_glyph_bytes + usage.body_glyph_bytes + usage.library_glyph_bytes +
            (usage.ui_advances + usage.body_advances + usage.library_advances) * (sizeof(std::uint64_t) + sizeof(int));
        return usage;
    }
    CacheUsage cache_usage() const { return cache_usage(page_index_bytes()); }
    void reclaim_caches();
    bool background_content_ready(bool allow_unsaved = false) const {
        return !sleep_cover_deadline && !power_menu_wait && (allow_unsaved || !session.needs_save()) && view == View::Reading && !image_viewing && has_book() && card_available && !usb_prepared &&
               !display.busy() && !deferred && !save_job && !bookmark_job && !foreground_job && !pending_content && !body_images_pending &&
               !cover_job && !pending_covers;
    }
    bool chapter_cache_due() const {
        return chapter_cache_write_needed && chapter_cache && background_content_ready() && !counting_job;
    }
    void write_chapter_cache() {
        ContentJob::Request request;
        request.kind = ContentJob::Kind::ContentCacheWrite;
        request.root = root; request.generation = counting_generation;
        request.content_cache = chapter_cache;
        chapter_cache_write_needed = false;
        counting_job = std::make_unique<ContentJob>(std::move(request));
        if (!counting_job->start()) counting_job.reset();
    }
    bool counting_due() const {
        return background_content_ready() &&
               (!pages_complete || (!pages_cache_disabled && (pages_cache_pending || pages_dirty || (async_content && font_identity.empty())))) && !pages_failed &&
               (counting_blocked != chapter_index || std::chrono::steady_clock::now() >= counting_retry);
    }
    void release_counting() {
        if (counting_job) counting_job->cancel();
        else if (counting_session) {
            release(counting_session->chapter); counting_session->author_fonts.clear(); counting_session->loaded = false;
        }
        release(counting_chapter);
        counting_fonts.clear();
        counting_loaded = false;
    }
    static bool counting_memory(std::uint32_t bytes) {
#ifdef ESP_PLATFORM
        const std::size_t text = 4U * (std::min<std::uint32_t>(bytes, 2 * kChapterPartScalars) + 1024);
        return heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >= text + 64U * 1024 &&
               heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= text + 1408U * 1024;
#else
        static_cast<void>(bytes);
        return true;
#endif
    }
    void finish_counting() {
        counted[counting_index] = true;
        counted_live[counting_index] = true;
        counting_index = not_counting;
        release_counting();
        pages_dirty = true;
        pages_complete = std::find(counted.begin(), counted.end(), false) == counted.end();
        if (pages_complete && !async_content) save_pages();
    }
    void count_pages(const std::function<bool()>& stop);
    void draw_image_error(const graphics::ImageBox& box) {
        outline(box.x, box.y + 12, box.width, box.height - 24, 2);
        center(tr("图片无法显示"), box.x + 8, box.y + box.height / 2 - 14, box.width - 16, 28);
    }
    void draw_reading_lines(graphics::Canvas& target, const graphics::Page& planned, const graphics::LayoutSpec& spec) const;
    bool draw_page_content(const graphics::Page& planned, const graphics::LayoutSpec& spec, bool progressive = false,
                           const graphics::AuthorFonts* fonts = nullptr);
    bool body_reusable(std::size_t start, const graphics::LayoutSpec& spec) const {
        return body_canvas && start == page.start && same_layout(body_spec, spec);
    }
    bool render_body(std::size_t start);
    bool show_page(std::size_t start, bool reverse_page_effect = false, PageTurnOrigin origin = PageTurnOrigin::Middle);
    void remember_page() {
        confirmed_page_end = loaded_part(page.end);
        if (author_fonts_stable) record_boundary(page_history, page.start, page.end);
    }
    std::optional<std::size_t> previous_page(std::size_t limit) const {
        for (const auto* entries : {&page_history, &computed_pages})
            for (auto i = entries->rbegin(); i != entries->rend(); ++i)
                if (i->chapter == chapter_index && i->part == chapter.part &&
                    i->return_bar == link_return.has_value() && i->end == limit && i->start < limit)
                    return i->start;
        if (link_return || chapter_index >= counted_live.size() || !counted_live[chapter_index] ||
            chapter.part >= chapter_pages[chapter_index].size()) return std::nullopt;
        const auto& starts = chapter_pages[chapter_index][chapter.part];
        const auto i = std::lower_bound(starts.begin(), starts.end(), limit);
        if (i == starts.begin() || (limit != chapter.text.size() && (i == starts.end() || *i != limit)))
            return std::nullopt;
        return *std::prev(i);
    }
    bool paginate(std::size_t limit, std::size_t &previous) {
        if (const auto cached = previous_page(limit)) { previous = *cached; return true; }
        const auto spec = reading_layout(settings, link_return.has_value());
        std::size_t start = 0;
        previous = 0;
        while (start < limit) {
            const auto planned = plan_page(chapter, start, spec, false);
            if (planned.start >= limit)
                break;
            if (planned.end <= start || !planned.error.empty())
                return false;
            record_boundary(computed_pages, planned.start, planned.end);
            previous = planned.start;
            start = planned.end;
        }
        return true;
    }
    void show_page_before(std::size_t limit, PageTurnOrigin origin) {
        std::size_t previous = 0;
        if (!paginate(limit, previous)) {
            error(tr("上一页无法排版"));
            return;
        }
        show_page(previous, true, origin);
    }
    void turn_back_to(std::size_t limit, PageTurnOrigin origin) {
        if (const auto cached = previous_page(limit)) { show_page(*cached, true, origin); return; }
        if (async_content) { begin_chapter(chapter_index, chapter.part, ContentJob::Target::Before, limit, origin); return; }
        constexpr std::size_t announced_scalars = 10000;
        if (limit > announced_scalars)
            defer(tr("正在排版…"), [this, limit, origin] { show_page_before(limit, origin); });
        else
            show_page_before(limit, origin);
    }
    static constexpr std::uint32_t announced_bytes = 150000;
    void change_part(std::size_t index, std::function<void()> work) {
        if (document.spine()[index].bytes > announced_bytes) defer(tr("正在排版…"), std::move(work));
        else work();
    }
    Action queued_page_turn(const AppInput& input) const;
    void turn(bool forward, PageTurnOrigin origin);
    void expire_sync_return() {
        if (!sync_return) return;
        link_return.reset();
        sync_return = false;
    }
    static constexpr int kToolbarIds[] = {Contents, Typography, Sync, Refresh, FullRefresh};
    static constexpr const char* kToolbarLabels[] = {"目录", "排版", "同步", "刷新模式", "全刷"};
    void draw_toolbar();
    void draw_tools();
    void draw_frontlight_bar();
    std::size_t current_toc() const {
        const auto &toc = document.toc();
        std::size_t current = toc.size();
        const auto& txt_headings = document.metadata().txt_headings;
        if (!txt_headings.empty()) {
            const auto next = std::upper_bound(txt_headings.begin(), txt_headings.end(),
                std::make_pair(chapter.part, offset), [](const auto& position, const TxtHeading& heading) {
                    return position.first < heading.part ||
                        (position.first == heading.part && position.second < heading.offset);
                });
            return next == txt_headings.begin() ? toc.size() : static_cast<std::size_t>(next - txt_headings.begin() - 1);
        }
        std::uint32_t best = 0;
        for (std::size_t i = 0; i < toc.size(); ++i) {
            if (toc[i].resource != chapter.resource) continue;
            std::uint32_t target = 0;
            if (!toc[i].fragment.empty() && !chapter.fragment_offset(toc[i].fragment, target)) continue;
            if (target <= offset && (current == toc.size() || target >= best)) { current = i; best = target; }
        }
        return current;
    }
    bool toc_parent(std::size_t index) const {
        const auto &toc = document.toc();
        return index + 1 < toc.size() && toc[index+1].depth > toc[index].depth;
    }
    int toc_percent(std::size_t index) const {
        const auto &toc = document.toc();
        const auto &spine = document.spine();
        const auto& txt_headings = document.metadata().txt_headings;
        if (index < txt_headings.size()) {
            const auto& heading = txt_headings[index];
            return spine.empty() || !spine[0].bytes ? -1 :
                static_cast<int>(static_cast<std::uint64_t>(heading.byte_offset) * 100 / spine[0].bytes);
        }
        std::size_t target;
        if (!document.chapter_index_for(toc[index].resource, target) || target >= spine.size()) return -1;
        if (!toc[index].fragment.empty())
            for (std::size_t i = 0; i < index; ++i)
                if (toc[i].resource == toc[index].resource) return -1;
        std::uint64_t before = 0, total = 0;
        for (std::size_t i = 0; i < spine.size(); ++i) {
            if (!spine[i].linear) continue;
            std::uint64_t weight = spine[i].bytes;
            if (pages_complete) {
                weight = 0;
                for (const auto &starts : chapter_pages[i]) weight += starts.size();
            }
            total += weight;
            if (i < target) before += weight;
        }
        return total ? static_cast<int>(before * 100 / total) : -1;
    }
    static constexpr int contents_top = 350, contents_switch_height = 88, bookmark_row = 112;
    static constexpr std::size_t bookmarks_per_screen =
        (footer_zone - contents_top - 100 - contents_switch_height) / bookmark_row;
    std::size_t contents_jump_toc_count() const { return document.has_chapter_toc() ? document.toc().size() : 0; }
    int contents_jump_entry_percent(std::size_t index) const;
    bool at_toc_target(std::size_t index) const;
    ContentsJumpPreview contents_jump_preview() const;
    void reset_contents_jump();
    void contents_jump_control(int id);
    void jump_to_toc(std::size_t index, bool reversible);
    void jump_to_position(const chapter_jump::Position& position);
    void show_source_byte_jump(std::size_t start);
    void contents_switch(int top);
    void draw_contents_jump(int top);
    void draw_bookmarks(int list_top);
    void draw_contents();
    void draw_font_picker();
    void cancel_font_picker() {
        abandon_content();
        draft.font = font_entry;
        draft.font_weight = font_entry_weight;
        reset_overrides = font_entry_reset;
        font_picker_open = false;
        draw_typography(false);
    }
    void font_picker_control(int id);
    void draw_typography(bool prepare_images = true);
    void change_epub_layout();
    std::string weight_name(const std::string &weight) const {
        return weight == "light" ? tr("细") : weight == "medium" ? tr("中粗") : weight == "bold" ? tr("粗") : tr("常规");
    }
    std::string weight_font(const ReaderSettings &values) const {
        if (values.font_weight == "regular") return values.font;
        const auto dot = values.font.find_last_of('.');
        const auto dash = values.font.find_last_of('-');
        if (dot == std::string::npos || dash == std::string::npos || dash > dot) return values.font;
        const auto suffix = values.font.substr(dash + 1, dot - dash - 1);
        if (suffix != "Regular" && suffix != "Light" && suffix != "Medium" && suffix != "Bold") return values.font;
        const auto weight = values.font_weight == "light" && values.font_size_px >= 34 ? "Light" : values.font_weight == "medium" ? "Medium" :
                            values.font_weight == "bold" ? "Bold" : "Regular";
        const auto path = values.font.substr(0, dash + 1) + weight + values.font.substr(dot);
        if (std::find(fonts.begin(), fonts.end(), path) != fonts.end()) return path;
        if (values.font_weight == "medium" || values.font_weight == "bold") {
            const auto regular = values.font.substr(0, dash + 1) + "Regular" + values.font.substr(dot);
            if (std::find(fonts.begin(), fonts.end(), regular) != fonts.end()) return regular;
        }
        return values.font;
    }
    bool light_available(const ReaderSettings &values) const {
        auto light = values; light.font_weight = "light";
        return values.font_size_px >= 34 && (weight_font(light) != values.font || values.font.find("-Light.") != std::string::npos);
    }
    std::string font_name(const std::string &font) const {
        return font == "Fonts/Literata.ttf"                 ? "Literata"
               : font.find("WenKai") != std::string::npos   ? tr("文楷")
               : font.find("NotoSans") != std::string::npos ? tr("思源黑体")
                                                            : basename(font);
    }
    static std::string decimal(double value) {
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.2f", value);
        return buf;
    }
    static std::string compact(double value) {
        auto shown = decimal(value);
        shown.erase(shown.find_last_not_of('0') + 1);
        if (shown.back() == '.') shown.pop_back();
        return shown;
    }
    std::string refresh_name(const ReaderSettings &values) const {
        return values.refresh_preset == "clear" ? tr("清晰") : values.refresh_preset == "fast" ? tr("快速") : tr("均衡");
    }
    std::string sleep_name(const ReaderSettings &values) const {
        if (values.sleep_screen == "collage") return settings.language == i18n::Language::English ? "Bookshelf collage" : "书架拼贴";
        return values.sleep_screen == "custom" ? tr("自定义图片") : values.sleep_screen == "reading" ? tr("保留正文") : values.sleep_screen == "simple" ? tr("简洁屏保") : tr("书籍封面");
    }
    static int refresh_interval(const ReaderSettings &values) {
        return values.refresh_preset == "fast" ? values.fast_full_refresh_pages : values.balanced_full_refresh_pages;
    }
    std::string refresh_interval_label(const ReaderSettings &values) const {
        const auto pages = refresh_interval(values);
        if (pages == 1) return tr("每页");
        return pages == 0 ? tr("不自动全刷") : trf("每 {count} 页", {{"count", std::to_string(pages)}});
    }

    int draw_language_choices() {
        choice(LanguageEnglish, i18n::language_name(i18n::Language::English), "", 160, true);
        return 312 + wrapped(tr("只更改界面语言，书籍正文、书名和文件名保持原文。"), 36, 312, 612, 24);
    }
    void choice_mark(int cx, int cy, bool selected, std::uint8_t gray = 1) {
        for (int row = -18; row <= 18; ++row)
            for (int col = -18; col <= 18; ++col) {
                const int radius = row * row + col * col;
                if ((radius <= 324 && radius >= 225) || (selected && radius <= 100))
                    canvas.pixel(cx + col, cy + row, gray);
            }
    }
    void panel_choice_card(int id, const char* label, int x, int y, bool selected, bool bold = false) {
        constexpr int height = 72, mark_size = 36, gap = 14;
        const auto gray = static_cast<std::uint8_t>(id ? 1 : 5);
        outline(x, y, panel_card_width, height, 2, gray);
        const int label_width = text_width(label, 28);
        const int mark_left = x + (panel_card_width - mark_size - gap - label_width) / 2;
        choice_mark(mark_left + mark_size / 2, y + height / 2, selected, gray);
        text(label, mark_left + mark_size + gap, top_for_middle(ui, 28, y + height / 2, bold),
             28, label_width + 4, gray, bold);
        if (id) hits.push_back({x, y, panel_card_width, height, id});
    }
    void panel_navigation_card(int id, const std::string& label, const std::string& value,
                               int x, int y, int width) {
        constexpr int zone_width = 64, height = typography_card_height;
        const auto gray = static_cast<std::uint8_t>(id ? 1 : 5);
        outline(x, y, width, height, 2, gray);
        const int divider = x + width - zone_width;
        canvas.fill_rect(divider, y, 2, height, gray);
        text(label, x + 20, top_for_middle(ui, 24, y + 28), 24, width - zone_width - 28, id ? 3 : 5);
        text(value, x + 20, top_for_middle(ui, 28, y + 60, true), 28, width - zone_width - 28, gray, true);
        center("›", divider, top_for_middle(ui, 32, y + height / 2), zone_width, 32, gray);
        if (id) hits.push_back({x, y, width, height, id});
    }
    void choice(int id, const std::string &title, const std::string &description, int y, bool selected,
                bool pending_choice = false, bool show_save_state = true) {
        const bool single_line = description.empty();
        const int middle = y + (single_line ? 58 : 48);
        choice_mark(62, middle, selected);
        const int title_width = selected && show_save_state
            ? std::min(426, 648 - text_width(pending_choice ? tr("待保存") : tr("当前"), 24) - 16 - 102) : 540;
        text(title, 102, single_line ? top_for_middle(ui, 28, middle, true) : y + 16, 28, title_width, 1, true);
        if (!single_line) text(description, 102, y + 65, 24, 540, 3);
        if (selected && show_save_state) {
            const auto state = pending_choice ? tr("待保存") : tr("当前");
            if (single_line) {
                const int width = text_width(state, 24);
                text(state, 648 - width, top_for_middle(ui, 24, middle), 24, width);
            } else center(state, 540, y + 20, 108, 24);
        }
        hits.push_back({24, y, 636, 116, id});
    }
    void file_choice(int id, const std::string &name, const std::string &description, int y, bool selected,
                     const char *state = nullptr) {
        const int height = description.empty() ? 90 : 116;
        const int name_width = state ? 444 : 552;
        if (description.empty()) {
            const bool multiline = text_width(name, 28) > name_width;
            title_lines(name, 36, y + (multiline ? 10 : 28), name_width, 28, false, 2);
        } else {
            text(name, 36, y + 18, 28, name_width);
            text(description, 36, y + 62, 24, name_width, 3);
        }
        if (state) text(state, 500, y + height / 2 - 13, 24, 100, 3);
        for (int dy = -18; dy <= 18; ++dy)
            for (int dx = -18; dx <= 18; ++dx) {
                const int radius = dx * dx + dy * dy;
                if ((radius <= 324 && radius >= 256) || (selected && radius <= 144))
                    canvas.pixel(624 + dx, y + height / 2 + dy, 1);
            }
        canvas.line(36, y + height - 1, 648, y + height - 1, 12, 2);
        hits.push_back({24, y, 636, height, id});
    }
    bool panel_background(int top, bool live = true) {
        hits.clear();
        if (has_book()) {
            load_fonts();
            if (!render_body(offset)) return false;
            for (const auto &line : page.lines)
                if ((line.top < 104 && line.bottom > 104) || (line.top < top && line.bottom > top))
                    canvas.fill_rect(0, line.top, 684, line.bottom - line.top + 1, 15);
            if (live) reading_header(true);
            else header(document.metadata().title, 0, "", 660, &body);
        } else {
            canvas.clear();
            header(tr("阅读"), Back, tr("设置"));
        }
        canvas.fill_rect(0, top, 684, 1216 - top, 15);
        return true;
    }
    void draw_reading_settings();
    void draw_refresh() {
        if (refresh_from_settings) { draw_reading_settings(); return; }
        view = View::Refresh;
        hits.clear();
        canvas.clear();
        draw_reading_tabs(Refresh);
        const auto &values = edit_snapshot.config.settings;
        const bool en = settings.language == i18n::Language::English;

        text(ui, en ? "E-INK REFRESH MODE" : tr("刷新"), 24, 102, 19, 636, 3, false);
        const std::array<const char*, 3> mode_labels{{tr("清晰"), tr("均衡"), tr("快速")}};
        const std::array<const char*, 3> presets{{"clear", "balanced", "fast"}};
        const std::array<const char*, 3> descs{{
            tr("每页执行全刷，减少残影"),
            tr("灰阶更新，定期全刷"),
            tr("优先响应速度，可能更易留痕")
        }};
        int active_idx = 1;
        for (int i = 0; i < 3; ++i) {
            const int bx = 24 + i * 212;
            const bool selected = values.refresh_preset == presets[i];
            if (selected) {
                active_idx = i;
                canvas.fill_rect(bx, 134, 212, 62, 1);
                center_font(ui_bold, mode_labels[i], bx, top_for_middle(ui_bold, 22, 165), 212, 22, 15, false);
            } else {
                center_font(ui, mode_labels[i], bx, top_for_middle(ui, 22, 165), 212, 22, 1, false);
            }
            hits.push_back({bx, 134, 212, 62, RefreshClear + i});
        }
        outline(24, 134, 636, 62, 2, 1);
        canvas.fill_rect(236, 134, 2, 62, 1);
        canvas.fill_rect(448, 134, 2, 62, 1);

        // Active mode description card [24, 212, 636, 84]
        outline(24, 212, 636, 84, 2, 1);
        text(ui_bold, mode_labels[active_idx], 42, 226, 22, 596, 1, false);
        text(ui, descs[active_idx], 42, 258, 20, 596, 3, false);

        // Refresh Options card [24, 344, 636, 264]
        text(ui, en ? "REFRESH OPTIONS" : "刷新选项", 24, 316, 19, 636, 3, false);
        outline(24, 344, 636, 264, 2, 1);
        canvas.fill_rect(42, 431, 600, 2, 9);
        canvas.fill_rect(42, 519, 600, 2, 9);
        {
            const int mid = 344 + 44;
            text(ui_bold, tr("自动全刷间隔"), 42, top_for_middle(ui_bold, 23, mid), 23, 340, 1, false);
            const std::string val = values.refresh_preset == "clear"
                ? std::string(en ? "Every page" : "每页")
                : refresh_interval_label(values) + " ›";
            const int vw = text_width(ui, val, 21);
            text(ui, val, 642 - vw, top_for_middle(ui, 21, mid), 21, vw + 2, values.refresh_preset == "clear" ? 3 : 1, false);
            if (values.refresh_preset != "clear") hits.push_back({24, 344, 636, 88, RefreshInterval});
        }
        {
            const int mid = 432 + 44;
            text(ui_bold, tr("翻页效果"), 42, top_for_middle(ui_bold, 23, mid), 23, 340, 1, false);
            std::string eff_lbl = tr(page_effect_choices[0].title);
            for (const auto& option : page_effect_choices)
                if (option.effect == page_effect) { eff_lbl = tr(option.title); break; }
            const std::string eff = eff_lbl + " ›";
            const int ew = text_width(ui, eff, 21);
            text(ui, eff, 642 - ew, top_for_middle(ui, 21, mid), 21, ew + 2, 1, false);
            hits.push_back({24, 432, 636, 88, PageEffects});
        }
        {
            const int mid = 520 + 44;
            text(ui_bold, en ? "Anti-aliasing" : "字体抗锯齿", 42, top_for_middle(ui_bold, 23, mid - 13), 23, 380, 1, false);
            text(ui, en ? "Off = 1-bit fast DU (~2x faster)" : "关闭启用 1-bit 快速 DU 翻页", 42, top_for_middle(ui, 18, mid + 15), 18, 410, 3, false);
            constexpr int sw = 148, sh = 46, sx = 642 - sw, half = sw / 2;
            const int sy = mid - sh / 2;
            if (settings.anti_aliasing) {
                canvas.fill_rect(sx, sy, half, sh, 1);
                center_font(ui_bold, en ? "On" : "开", sx, top_for_middle(ui_bold, 20, mid), half, 20, 15, false);
                center_font(ui, en ? "Off" : "关", sx + half, top_for_middle(ui, 20, mid), half, 20, 1, false);
            } else {
                canvas.fill_rect(sx + half, sy, half, sh, 1);
                center_font(ui, en ? "On" : "开", sx, top_for_middle(ui, 20, mid), half, 20, 1, false);
                center_font(ui_bold, en ? "Off" : "关", sx + half, top_for_middle(ui_bold, 20, mid), half, 20, 15, false);
            }
            outline(sx, sy, sw, sh, 2, 1);
            canvas.fill_rect(sx + half, sy, 2, sh, 1);
            hits.push_back({24, 520, 636, 88, AntiAliasingToggle});
        }

        button(FullRefresh, tr("立即全刷"), 24, 1094, 636, 84, true, 24, true);
    }
    void draw_page_effects() {
        view = View::PageEffects;
        hits.clear(); canvas.clear(); header(tr("翻页效果"), Back, refresh_from_settings ? tr("阅读") : tr("刷新"));
        text(ui, tr("实验功能 · 本次启动有效"), 24, 102, 19, 636, 3, false);
        const int count = static_cast<int>(std::size(page_effect_choices));
        constexpr int card_y = 132, row_h = 112;
        outline(24, card_y, 636, count * row_h, 2, 1);
        for (int index = 0; index < count; ++index) {
            const auto& option = page_effect_choices[index];
            const bool selected = page_effect == option.effect;
            const int ry = card_y + index * row_h;
            if (selected) canvas.fill_rect(26, ry + 2, 632, row_h - 4, 1);
            const std::uint8_t title_ink = selected ? 15 : 1;
            const std::uint8_t sub_ink = selected ? 15 : 3;
            text(ui_bold, tr(option.title), 42, ry + 18, 24, 540, title_ink, false);
            title_lines(ui, tr(option.description), 42, ry + 54, 540, 19, false, 2, sub_ink);
            if (selected) {
                const int ckx = 626, cky = ry + row_h / 2;
                canvas.line(ckx - 8, cky, ckx - 2, cky + 6, 15, 3);
                canvas.line(ckx - 2, cky + 6, ckx + 10, cky - 7, 15, 3);
            }
            if (index + 1 < count && !selected && page_effect != page_effect_choices[index + 1].effect) {
                canvas.fill_rect(42, ry + row_h - 1, 600, 1, 9);
            }
            hits.push_back({24, ry, 636, row_h, EffectOff + index});
        }
        int ny = card_y + count * row_h + 28;
        ny += wrapped(tr("仅用于正文非全刷更新。清晰模式每页全刷，不播放效果。"), 24, ny, 636, 20, true, 3) + 14;
        wrapped(tr("效果、残影和灰阶均待真机验证。按全刷键可清理当前画面。"), 24, ny, 636, 20, true, 3);
    }
    void draw_refresh_confirm() {
        draw_refresh();
        if (view == View::Error) return;
        view = View::RefreshConfirm;
        hits.clear();
        const bool en = settings.language == i18n::Language::English;
        const std::string body_text = en
            ? "Fast mode prioritizes speed and may reduce gray levels or leave more ghosting. Press the refresh key anytime for a full refresh."
            : tr("快速模式可能减少灰阶或更易留下残影。可随时按 K2 全刷当前画面。");
        const std::string note_text = tr("确认前保留当前刷新模式。");
        constexpr int cx = 24, cw = 636, pad = 28;
        const int inner_w = cw - pad * 2;
        const int body_h = wrapped(body_text, cx + pad, 0, inner_w, 22, false, 1);
        const int note_h = wrapped(note_text, cx + pad, 0, inner_w, 19, false, 3);
        const int ch = 26 + 26 + 44 + 14 + body_h + 14 + note_h + 24 + 74 + 28;
        const int cy = 1216 - ch - 36;
        hits.push_back({0, 0, 684, cy, Back});
        canvas.fill_rect(cx, cy, cw, ch, 15);
        outline(cx, cy, cw, ch, 3, 1);
        text(ui, en ? "FAST REFRESH" : tr("刷新"), cx + pad, cy + 26, 18, inner_w, 3, false);
        text(ui_bold, tr("改用快速刷新？"), cx + pad, cy + 52, 30, inner_w, 1, false);
        canvas.fill_rect(cx + pad, cy + 96, inner_w, 2, 1);
        const int by = cy + 112;
        wrapped(body_text, cx + pad, by, inner_w, 22, true, 1);
        const int ny = by + body_h + 14;
        wrapped(note_text, cx + pad, ny, inner_w, 19, true, 3);
        const int btn_y = ny + note_h + 24;
        const int btn_w = (inner_w - 14) / 2;
        button(Back, trf("保持{mode}", {{"mode", refresh_name(edit_snapshot.config.settings)}}),
               cx + pad, btn_y, btn_w, 74, false, 22, false);
        button(RefreshAccept, tr("改用快速"), cx + pad + btn_w + 14, btn_y, btn_w, 74, true, 22, true);
    }
    void draw_interval() {
        view = View::RefreshInterval;
        hits.clear(); canvas.clear(); header(tr("自动全刷间隔"), Back, refresh_from_settings ? tr("阅读") : tr("刷新"));
        text(ui, trf("{mode}模式", {{"mode", refresh_name(draft)}}), 24, 102, 19, 636, 3, false);
        outline(24, 132, 636, 210, 2, 1);
        wrapped(tr("间隔越短，清理残影越频繁。此设置不影响 K2 手动全刷。"), 42, 152, 600, 21, true, 3);
        constexpr int sx = 42, sy = 250, sw = 600, sh = 64, btn = 86;
        outline(sx, sy, sw, sh, 2, 1);
        canvas.fill_rect(sx + btn, sy, 2, sh, 1);
        canvas.fill_rect(sx + sw - btn, sy, 2, sh, 1);
        const int mid = sy + sh / 2;
        center_font(ui_bold, "−", sx, top_for_middle(ui_bold, 32, mid), btn, 32, 1, false);
        center_font(ui_bold, refresh_interval_label(draft), sx + btn, top_for_middle(ui_bold, 25, mid), sw - 2 * btn, 25, 1, false);
        center_font(ui_bold, "+", sx + sw - btn, top_for_middle(ui_bold, 32, mid), btn, 32, 1, false);
        hits.push_back({sx, sy, btn, sh, IntervalLess});
        hits.push_back({sx + sw - btn, sy, btn, sh, IntervalMore});
        wrapped(tr("可设为 0 至 30 页，0 表示不自动全刷。"), 24, 362, 636, 20, true, 3);
        button(Back, tr("取消"), 24, 1094, 308, 82, false, 24, false);
        button(IntervalSave, tr("保存间隔"), 352, 1094, 308, 82, true, 24, true);
    }
    static constexpr int settings_pitch = 104;
    void settings_row(int id, const std::string &title, const std::string &value, int y, std::uint8_t rule = 9,
                      int height = 132) {
        const int mid = y + height / 2;
        text(ui_bold, title, 24, top_for_middle(ui_bold, 26, mid - 15), 26, 590, 1, false);
        text(ui, value, 24, top_for_middle(ui, 20, mid + 17), 20, 590, 3, false);
        canvas.fill_rect(24, y + height - 2, 636, 2, rule);
        if (!id) return;
        text(ui, "›", 642, top_for_middle(ui, 28, mid), 28, 24, 1, false);
        hits.push_back({24, y, 636, height, id});
    }
    bool wifi_enabled() const {
        if (portal_live || network_worker_id || update_worker_id) return true;
        if (bookmark_job) return false;
        const auto cfg = store.load_settings();
        return cfg.diagnostics.empty() && cfg.settings.wifi_enabled;
    }
    std::string quoted_name(const std::string& name) const {
        return settings.language == i18n::Language::English ? "\"" + name + "\"" : "「" + name + "」";
    }
    bool wifi_online() const {
        return wifi_status.phase == WifiPhase::Connected || wifi_status.phase == WifiPhase::Clock ||
               wifi_status.phase == WifiPhase::Request;
    }
    std::string wifi_summary() const {
        if (!wifi_enabled()) return tr("Wi-Fi 已关闭");
        if (portal_live && !portal_station) return portal_closing ? tr("正在结束…") : tr("设备热点已开启");
        switch (wifi_status.phase) {
        case WifiPhase::Connecting:
            return wifi_status.ssid.empty() ? tr("正在连接…") : trf("正在连接{network}", {{"network", quoted_name(wifi_status.ssid)}});
        case WifiPhase::Clock:
        case WifiPhase::Request:
        case WifiPhase::Connected: return trf("已连接{network}", {{"network", quoted_name(wifi_status.ssid)}});
        case WifiPhase::Hotspot: return tr("设备热点已开启");
        case WifiPhase::Closing: return tr("正在结束…");
        default: return tr("未连接");
        }
    }
    std::string network_label(std::string_view pinned_ssid) const {
        if (wifi_online()) return trf("已连接{network}", {{"network", quoted_name(wifi_status.ssid)}});
        return pinned_ssid.empty() ? tr("自动") : tr("指定 ") + std::string(pinned_ssid);
    }
    std::string network_label() const {
        if (wifi_online()) return network_label("");
        std::optional<provision::SavedWifi> pinned;
        std::string detail;
        if (!provision::load_selected_network(root, pinned, detail)) return tr("配置无效");
        return network_label(pinned ? pinned->ssid : "");
    }
    WifiTargets wifi_targets(std::string& problem, bool automatic = false) const {
        WifiTargets targets;
        std::vector<provision::SavedWifi> saved;
        std::optional<provision::SavedWifi> pinned;
        std::string detail;
        if (!provision::load_networks(root, saved, detail) || !provision::load_selected_network(root, pinned, detail))
            problem = tr("网络配置无效，请检查 MetaPage/network.toml。");
        else if (saved.empty()) problem = tr("还没有保存 Wi-Fi 网络，请先在 Wi-Fi 设置中添加。");
        else if (pinned && !automatic) targets.networks.push_back(*pinned);
        else {
            targets.automatic = true;
            targets.networks.assign(saved.begin(), saved.end());
        }
        return targets;
    }
    void wifi_link(int y) {
        text(tr("Wi-Fi 状态 ›"), 432, y, 24, 216);
        hits.push_back({420, y - 12, 240, 52, WifiSettings});
    }
    void draw_wifi();
    bool clock_running() const { return wifi_worker && wifi_kind == WifiOperation::Kind::Clock; }
    void start_clock_sync();
    bool wifi_free(bool allow_link = false) {
        if (wifi_worker || portal_live || active_network) wifi_notice = tr("请先结束当前任务。");
        else if (!wifi_enabled()) wifi_notice = tr("请先打开 Wi-Fi。");
        else if (!allow_link && (network::live(manual_hold) || wifi_online())) wifi_notice = tr("请先断开 Wi-Fi。");
        else return true;
        return false;
    }
    void start_wifi(WifiOperation::Kind kind, WifiTargets targets, network::Hold& hold) {
        network::release(hold);
        hold = std::make_shared<std::atomic_bool>(false);
        wifi_worker = ++wifi_sequence;
        if (&hold == &manual_hold) manual_target = targets;
        wifi_kind = kind;
        if (kind == WifiOperation::Kind::Clock) clock_from_sync = view == View::Sync;
        wifi_request = WifiOperation{kind, wifi_worker, std::move(targets), hold};
        wifi_notice.clear();
    }
    void connect_wifi() {
        std::string problem;
        if (wifi_free(true)) {
            auto targets = wifi_targets(problem);
            if (targets.networks.empty()) wifi_notice = problem;
            else start_wifi(WifiOperation::Kind::Connect, std::move(targets), manual_hold);
        }
        draw_wifi(); overlay();
    }
    void scan_wifi() {
        if (wifi_free()) {
            wifi_page = WifiPage::Add;
            wifi_nearby.clear();
            wifi_scanned = false;
            wifi_add_page = 0;
            start_wifi(WifiOperation::Kind::Scan, {}, wifi_hold);
        }
        draw_wifi(); overlay();
    }
    void join_wifi() {
        entry.field = TextEntry::Field::None;
        join_unsaved = false;
        join_failure = LinkFailure::Other;
        wifi_page = WifiPage::JoinFailed;
        if (!provision::valid_wifi(join_draft)) join_error = tr("网络名称或密码的格式不正确。");
        else if (!wifi_free()) join_error = std::exchange(wifi_notice, std::string());
        else {
            WifiTargets targets;
            targets.networks.push_back(join_draft);
            start_wifi(WifiOperation::Kind::Join, std::move(targets), wifi_hold);
            join_link = true;
            wifi_page = WifiPage::Joining;
        }
        draw_wifi(); overlay();
    }
    void leave_join(WifiPage page) {
        std::fill(join_draft.password.begin(), join_draft.password.end(), '\0');
        join_draft = {};
        entry = {};
        wifi_page = page;
    }
    void join_complete(const std::string& error, LinkFailure failure) {
        join_unsaved = false;
        if (!error.empty()) {
            join_error = error; join_failure = failure == LinkFailure::None ? LinkFailure::Other : failure;
            wifi_page = WifiPage::JoinFailed;
            return;
        }
        std::string detail;
        if (!provision::save_network_edit(root, join_draft, false, std::time(nullptr), detail)) {
            join_error.clear(); join_failure = LinkFailure::Other; join_unsaved = true;
            wifi_page = WifiPage::JoinFailed;
            return;
        }
        refresh_badge_config();
        std::fill(join_draft.password.begin(), join_draft.password.end(), '\0');
        join_draft.password.clear();
        wifi_page = WifiPage::Joined;
    }

    static constexpr int keyboard_top = 796;
    static constexpr RefreshRegion entry_field_region{0, 104, 684, 416}, entry_keys_region{0, keyboard_top, 684, 1216 - keyboard_top};
    enum class KeyKind { Character, Shift, Backspace, Letters, Digits, Symbols, Enter };
    struct Key {
        std::string label, text;
        KeyKind kind;
        int x, y, w, h;
    };
    bool entry_url() const { return entry.field == TextEntry::Field::Endpoint; }
    bool entry_secret() const {
        return entry.field == TextEntry::Field::WifiPassword || entry.field == TextEntry::Field::Password;
    }
    std::size_t entry_limit() const {
        switch (entry.field) {
        case TextEntry::Field::WifiName: return 32;
        case TextEntry::Field::WifiPassword: return 64;
        case TextEntry::Field::Endpoint: return 1024;
        case TextEntry::Field::CollageTitle: return 40;
        case TextEntry::Field::FileRename:
        case TextEntry::Field::NewFolder: return 80;
        default: return 256;
        }
    }
    bool entry_ready() const {
        if (entry.field == TextEntry::Field::WifiPassword)
            return entry.value.empty() ? !join_secured
                                       : entry.value.size() >= 8 && provision::valid_wifi({"-", entry.value});
        if (entry.field == TextEntry::Field::WifiName ||
            entry.field == TextEntry::Field::FileRename ||
            entry.field == TextEntry::Field::NewFolder) return !entry.value.empty();
        return true;
    }
    std::vector<Key> keyboard() const;
    void draw_entry();
    void open_entry(TextEntry::Field field, const std::string& value) {
        entry = {};
        entry.field = field;
        entry.value = value;
        draw_entry(); overlay();
    }
    bool key_input(const AppInput& input);
    void flush_entry() {
        if (view != View::TextEntry || display.busy() || (!entry.field_dirty && !entry.keys_dirty)) return;
        const bool field = entry.field_dirty, keys = entry.keys_dirty || entry.enter_key_drawn_enabled != entry_ready();
        draw_entry();
        display.present({{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay, RefreshIntent::Content,
                         field && keys ? RefreshRegion{0, 104, 684, 1112} : field ? entry_field_region : entry_keys_region});
    }
    void entry_done();
    enum class UpdatePage { Home, Checking, Notes, Schema, Downloading, Failed, Ready, Result };
    struct NoteLine {
        std::u32string text;
        std::vector<bool> bold;
        int size = 26, indent = 0, gap = 0;
        bool bullet = false;
        std::size_t block_rows = 0;
    };
    update::State update_state;
    UpdatePage update_page = UpdatePage::Home, notes_return = UpdatePage::Home;
    std::optional<UpdateOperation> update_request;
    network::Hold update_hold;
    std::uint64_t update_sequence = 0, update_request_id = 0, update_worker_id = 0;
    bool update_cancelling = false, update_ready = false, update_rolled_back = false, battery_charging = false;
    bool update_layout_supported = true;
    bool frontlight_supported = false;
    ReaderApp::FrontlightApply frontlight_apply;
    ReaderApp::PanelVcomApply panel_vcom_apply;
    ReaderApp::PanelVcomRead panel_vcom_read;
    int factory_vcom_mv = 1200;
    std::string factory_vcom_source = "default";
    bool factory_vcom_detected = false;
    ReaderApp::ScreenOffsetApply screen_offset_apply;
    int align_draft_x = 0, align_draft_y = 0;
    mutable graphics::Canvas dark_canvas{0, 0};
    int active_slider = 0;  // 0=none, 1=bright, 2=warm, 3=vcom
    bool slider_contact_input(const AppInput& input);
    void apply_frontlight() const {
        if (frontlight_supported && frontlight_apply) {
            frontlight_apply(settings.frontlight_enabled, settings.frontlight_brightness, settings.frontlight_warmth);
        }
    }
    int effective_panel_vcom_mv() const {
        return settings.panel_vcom_mv > 0
            ? std::clamp(settings.panel_vcom_mv, 1000, 3000)
            : std::clamp(factory_vcom_mv, 1000, 3000);
    }
    void apply_panel_vcom() const {
        if (panel_vcom_apply) {
            panel_vcom_apply(effective_panel_vcom_mv());
        }
    }
    void apply_screen_offset() const {
        apply_screen_offset(settings.screen_offset_x, settings.screen_offset_y);
    }
    void apply_screen_offset(int x, int y) const {
        if (screen_offset_apply) {
            screen_offset_apply(std::clamp(x, -24, 24), std::clamp(y, -24, 24));
        }
    }
    void save_screen_offset() {
        if (!card_available) return;
        const auto snapshot = store.settings_snapshot();
        auto values = snapshot.config.settings;
        values.screen_offset_x = std::clamp(settings.screen_offset_x, -24, 24);
        values.screen_offset_y = std::clamp(settings.screen_offset_y, -24, 24);
        std::string detail;
        if (store.apply_settings(snapshot, values, false, detail) == StoreStatus::Ok) {
            edit_snapshot = store.settings_snapshot();
        }
    }
    void draw_screen_alignment();
    void save_panel_vcom() {
        if (!card_available) return;
        const auto snapshot = store.settings_snapshot();
        auto values = snapshot.config.settings;
        values.panel_vcom_mv = settings.panel_vcom_mv > 0 ? std::clamp(settings.panel_vcom_mv, 1000, 3000) : 0;
        std::string detail;
        if (store.apply_settings(snapshot, values, false, detail) == StoreStatus::Ok) {
            edit_snapshot = store.settings_snapshot();
        }
    }
    void save_frontlight() {
        if (!card_available) return;
        const auto snapshot = store.settings_snapshot();
        auto values = snapshot.config.settings;
        values.frontlight_enabled = settings.frontlight_enabled;
        values.frontlight_brightness = settings.frontlight_brightness;
        values.frontlight_warmth = settings.frontlight_warmth;
        values.dark_mode = settings.dark_mode;
        values.anti_aliasing = settings.anti_aliasing;
        std::string detail;
        store.apply_settings(snapshot, values, false, detail);
    }
    bool update_fresh = false;
    bool update_confirming = false;
    UpdateFailure update_failure = UpdateFailure::None;
    enum class CheckStage : std::uint8_t { None, Wifi, Internet, Server };
    struct CheckResult {
        CheckStage stage = CheckStage::None;
        std::string ssid, note, body;
    };
    CheckResult update_check;
    std::uint32_t update_bytes = 0;
    int update_step = 0;
    std::string update_notice, update_from, update_to, running_version = firmware_version();
    std::vector<NoteLine> note_lines;
    std::vector<std::size_t> note_starts;
    std::size_t note_page = 0;
    static constexpr int notes_top = 132, notes_first_top = 184, notes_bottom = 984;
    void load_update_state() {
        std::string cached;
        update_state = {};
        update_fresh = false;
        if (update_layout_supported && card_available && store.load_cache(update::state_cache, update::state_limit, cached) == StoreStatus::Ok)
            update::decode_state(cached, update_state);
    }
    bool save_update_state() {
        const auto encoded = update::encode_state(update_state);
        return card_available && !encoded.empty() && store.save_cache(update::state_cache, encoded) == StoreStatus::Ok;
    }
    update::Offer update_offer() const {
        return update_layout_supported && update_state.manifest
            ? update::evaluate(*update_state.manifest, running_version, update_state.skipped) : update::Offer::Current;
    }
    static bool update_installable(update::Offer offer) {
        return offer == update::Offer::Newer || offer == update::Offer::NewerSchema || offer == update::Offer::Development;
    }
    bool update_waiting() const { return update_request || update_worker_id; }
    std::string update_battery_block() const {
        if (battery_charging || (battery_percent && *battery_percent >= 20)) return {};
        return battery_percent ? trf("电量 {percent}%。充电或电量到 20% 以上再安装。", {{"percent", std::to_string(*battery_percent)}})
                               : tr("电量未知。请确认设备正在充电后再安装。");
    }
    std::string update_block() const {
        if (const auto battery = update_battery_block(); !battery.empty()) return battery;
        if (active_network || portal_live || wifi_worker || content_loading || foreground_job || save_job || bookmark_job)
            return tr("请先结束正在进行的同步、传书或书籍加载。");
        return {};
    }
    static int note_line_height(int size) { return size * 31 / 20; }
    void layout_notes(const std::string& markdown, bool truncated, int first_top);
    void draw_note_lines(std::size_t screen, int top, int bottom = 0) {
        const auto begin = note_starts[screen];
        const auto end = screen + 1 < note_starts.size() ? note_starts[screen + 1] : note_lines.size();
        int y = top;
        for (auto i = begin; i < end; ++i) {
            const auto& line = note_lines[i];
            if (i != begin && line.block_rows) y += line.gap;
            if (bottom && y + note_line_height(line.size) > bottom) { text("…", 36, y, 24, 612, 3); return; }
            ui.set_pixel_size(line.size);
            const int baseline = y + ui.metrics().ascender;
            if (line.bullet && line.block_rows) ui.draw(canvas, ui.contains(U'•') ? U'•' : U'·', 36, baseline, 1);
            int x = 36 + line.indent;
            for (std::size_t k = 0; k < line.text.size(); ++k) {
                ui.draw(canvas, line.text[k], x, baseline, 1, line.bold[k]);
                x += ui.advance(line.text[k]);
            }
            y += note_line_height(line.size);
        }
        if (bottom && end < note_lines.size()) text("…", 36, y, 24, 612, 3);
    }
    std::string update_stage(const std::string& version) const {
        return version.find("-beta.") != std::string::npos ? tr("测试版") : version.find("-rc.") != std::string::npos ? tr("候选版") : tr("正式版");
    }
    std::string update_checked() const {
        const auto day = recent_date(update_state.checked_at);
        const auto shifted = static_cast<std::time_t>(update_state.checked_at + 7 * 3600);
        std::tm time{};
        if (day.empty() || !gmtime_r(&shifted, &time)) return tr("上次检查时间未知");
        char value[8];
        std::strftime(value, sizeof(value), "%H:%M", &time);
        return tr("上次检查 ") + day + " " + value;
    }
    void update_head(const std::string& label, const std::string& version, const std::string& detail = "") {
        text(label, 36, 136, 24, 612, 3);
        text(version, 36, 176, version.size() > 18 ? 32 : 44, 612, 1, true);
        if (!detail.empty()) text(detail, 36, 244, 24, 612, 3);
    }
    void update_steps(int active) {
        static constexpr const char* names[] = {"1 下载", "2 校验", "3 重启"};
        outline(36, 452, 612, 72);
        for (int i = 0; i < 3; ++i) {
            const int x = 36 + i * 204;
            if (i) canvas.line(x, 452, x, 523, 1, 2);
            if (i == active) outline(x, 452, 204, 72, 5);
            center(std::string(tr(names[i])) + (i >= active ? "" : ui.contains(U'✓') ? " ✓" : tr(" 完成")), x, 474, 204, 24,
                   i == active ? 1 : 3, i == active);
        }
    }
    int update_sheet(int top, const std::string& title) {
        hits.clear();
        canvas.fill_rect(0, top, 684, 1216 - top, 15);
        canvas.line(0, top, 683, top, 1, 3);
        canvas.fill_rect(36, top + 36, 48, 48, 1);
        center("!", 36, top + 42, 48, 32, 15, true);
        text(title, 100, top + 42, 32, 548, 1, true);
        return top + 112;
    }
    void update_install_button(int y, update::Offer offer) {
        const auto label = offer == update::Offer::Development ? tr("换成发布构建") : tr("下载并安装");
        if (update_installable(offer) && update_block().empty())
            button(UpdateStart, label, 24, y, 636, 96, offer != update::Offer::Development);
        else {
            disabled_button(label, 24, y, 636, 96);
            if (update_installable(offer)) {
                outline(24, y, 636, 96);
                hits.push_back({24, y, 636, 96, UpdateStart});
            }
        }
    }
    enum class CellState : std::uint8_t { Done, Active, Failed, Waiting };
    void check_cell(int x, int y, const char* label, CellState state, const std::string& value, const std::string& note = "") {
        static constexpr int w = 196, h = 176;
        const std::uint8_t ink = state == CellState::Waiting ? 5 : 1;
        outline(x, y, w, h, state == CellState::Failed ? 3 : 2, ink);
        if (state == CellState::Failed) {
            canvas.fill_rect(x + w - 44, y + 14, 30, 30, 1);
            center("!", x + w - 44, y + 14, 30, 24, 15, true);
        }
        text(label, x + 20, y + 20, 24, state == CellState::Failed ? w - 72 : w - 40, ink);
        text(value, x + 20, y + 68, 28, w - 40, ink, true);
        if (!note.empty()) text(note, x + 20, y + 126, 24, w - 40, ink);
    }
    void check_cells(int y, CheckStage failed, const std::string& ssid, const std::string& note) {
        const bool wifi = failed == CheckStage::Wifi, internet = failed == CheckStage::Internet;
        check_cell(36, y, "Wi-Fi", wifi ? CellState::Failed : CellState::Done, wifi ? tr("未连接") : tr("已连接"), wifi ? note : ssid);
        if (wifi) check_cell(244, y, tr("互联网"), CellState::Waiting, tr("未进行"));
        else check_cell(244, y, tr("互联网"), internet ? CellState::Failed : CellState::Done, internet ? note : tr("正常"));
        if (failed != CheckStage::Server) check_cell(452, y, tr("更新服务器"), CellState::Waiting, tr("未进行"));
        else check_cell(452, y, tr("更新服务器"), CellState::Failed, tr("异常"), note);
    }
    std::string update_checked_at() const {
        const auto checked = update_checked();
        return checked.rfind(tr("上次检查 "), 0) == 0 ? checked.substr(std::string(tr("上次检查 ")).size()) : "";
    }
    void draw_update_home(update::Offer offer, int preview_bottom = 700);
    void draw_update();

    struct FontCatalogEntry {
        std::string id, name, lang, desc, file, url;
        std::uint32_t size = 0;
    };
    std::vector<FontCatalogEntry> font_catalog;
    std::size_t font_catalog_page = 0;
    bool font_catalog_loaded = false;
    bool font_catalog_fetching = false;
    std::string font_download_status;
    std::string font_download_active_file;
    std::uint32_t font_download_bytes = 0;
    std::uint32_t font_download_total = 0;
    int font_download_last_percent = -1;
    std::uint64_t font_download_id = 0;
    std::optional<FontDownloadOperation> font_download_queued;
    network::Hold font_download_cancelled;
    bool font_download_running = false;
    void ensure_default_font_catalog();
    void open_download_fonts();
    void draw_download_fonts();
    void start_font_catalog_fetch();
    void start_font_file_download(std::size_t index);
    void cancel_font_download();
    void toggle_fallback_font(std::size_t index);
    void delete_downloaded_font(std::size_t index);
    void update_begin(UpdateOperation::Kind kind);
    std::string update_manifest_url() const {
        std::string url = update::manifest_url;
        if (settings.update_channel == "beta") {
            const auto pos = url.rfind("/manifest.json");
            if (pos != std::string::npos) url.replace(pos, 14, "/manifest-beta.json");
        }
        return url;
    }
    void update_cancel() {
        network::release(update_hold);
        update_confirming = false;
        if (update_request) {
            update_request.reset();
            update_request_id = 0;
            update_page = UpdatePage::Home;
        } else if (update_worker_id) update_cancelling = true;
    }
    void update_progress(std::uint64_t id, std::uint32_t bytes) {
        if (!id || id != update_worker_id || id != update_request_id || update_cancelling || display.busy() ||
            view != View::Update || update_page != UpdatePage::Downloading || !update_state.manifest) return;
        const auto total = update_state.manifest->size;
        const int step = bytes >= total ? 21 : static_cast<int>(20ull * bytes / total);
        if (step == update_step) return;
        update_step = step;
        update_bytes = bytes;
        draw_update();
        display.present({{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay, RefreshIntent::Content,
                         step == 21 ? std::nullopt : std::optional<RefreshRegion>(RefreshRegion{0, 300, 684, 124})});
    }
    void update_complete(std::uint64_t id, UpdateFailure failure, int status, const std::string& body, const std::string& detail,
                         LinkFailure link, const std::string& ssid);
    void update_boot() {
        load_update_state();
        if (update_state.pending_to.empty()) return;
        update_from = update_state.pending_from;
        update_to = update_state.pending_to;
        update_rolled_back = running_version != update_to;
        update_page = UpdatePage::Result;
        note_lines.clear(); note_page = 0;
        draw_update();
    }
    void update_open() {
        if (view != View::Settings || !bookmark_io_ready()) return;
        message.clear(); update_notice.clear();
        if (update_check.stage != CheckStage::None) update_notice = update_check.body;
        if (!update_waiting()) {
            if (!update_ready && !update_fresh) load_update_state();
            update_page = UpdatePage::Home;
            note_lines.clear(); note_page = 0;
        }
        draw_update(); overlay();
    }
    bool update_control(int id);
    void draw_installing() {
        view = View::PowerOff;
        hits.clear(); canvas.clear();
        text(tr("正在安装"), 72, 430, 24, 540, 3);
        text(update_to, 72, 474, update_to.size() > 18 ? 34 : 48, 540, 1, true);
        canvas.line(72, 566, 611, 566, 1, 3);
        text(tr("请勿断电"), 72, 598, 34, 540, 1, true);
        wrapped(tr("屏幕会停在这一页，直到新固件画出首屏。如果安装没有完成，设备会自动回到原来的版本。"), 72, 664, 540, 26);
    }
    void draw_settings();
    void draw_language_settings();
    int controls_dropdown = 0;
    void draw_controls_settings();
    bool save_controls_settings(const ReaderSettings& values);
    int status_bar_dropdown = 0;
    void draw_status_bar_settings();
    bool save_status_bar_settings(const ReaderSettings& values);
    void draw_reading_header_bar();
    void draw_progress_bar(int x, int y, int width, int height, double fraction);
    void execute_reading_action(const std::string& action, PageTurnOrigin origin) {
        if (action == "none") return;
        if (action == "frontlight") {
            if (frontlight_supported) {
                settings.frontlight_enabled = !settings.frontlight_enabled;
                if (settings.frontlight_enabled && settings.frontlight_brightness == 0)
                    settings.frontlight_brightness = 30;
                apply_frontlight();
                save_frontlight();
            }
        } else if (action == "library") {
            control(Library);
        } else if (action == "tools") {
            draw_tools();
            overlay();
        } else if (action == "refresh") {
            force_refresh();
        } else if (action == "prev") {
            turn(false, origin);
        } else {
            turn(true, origin);
        }
    }
    bool save_language(const SettingsSnapshot& snapshot, i18n::Language language, bool onboarding_pending = false);
    void draw_about() {
        view = View::About;
        hits.clear(); canvas.clear(); header(tr("关于"), Back, tr("设置"));
        outline(24, 98, 636, 404, 2, 1);
        text(ui_bold, "Meta Page", 44, 118, 38, 596, 1, false);
        text(ui, "Reading firmware for Metalio E-Ink 4 Plus", 44, 170, 21, 596, 3, false);
        canvas.fill_rect(44, 212, 596, 2, 1);
        auto about_row = [&](const char* lbl, const std::string& val, int ry, bool rule) {
            const int mid = ry + 35;
            const int vw = std::min(text_width(ui_bold, val, 21), 390);
            const int lw = std::max(160, 596 - vw - 16);
            text(ui, lbl, 44, top_for_middle(ui, 21, mid), 21, lw, 3, false);
            text(ui_bold, val, 640 - vw, top_for_middle(ui_bold, 21, mid), 21, vw + 2, 1, false);
            if (rule) canvas.fill_rect(44, ry + 68, 596, 2, 9);
        };
        about_row(tr("版本"), firmware_version(), 218, true);
        about_row(tr("硬件"), hardware_name(), 284, true);
        about_row(tr("作者"), "kientran", 350, true);
        text(ui, tr("项目主页"), 44, 426, 19, 596, 3, false);
        text(ui_bold, kProjectHome, 44, 454, 21, 596, 1, false);

        outline(24, 524, 636, 260, 2, 1);
        graphics::draw_qr(canvas, std::string("https://") + kProjectHome, 44, 542, 224);
        text(ui_bold, tr("扫码打开项目主页"), 292, 586, 26, 348, 1, false);
        wrapped(tr("查看介绍和字体下载。"), 292, 632, 348, 21, true, 3);

        text(ui, tr("第三方组件"), 24, 810, 19, 636, 3, false);
        outline(24, 840, 636, 144, 2, 1);
        about_row(tr("epdiy 显示驱动"), "LGPL-3.0-or-later", 842, true);
        about_row(tr("内置正文字体"), "OFL 1.1", 912, false);
        text(ui, tr("GPL-3.0+ · 含 ESP-IDF 链接许可"), 24, 1004, 20, 636, 3, false);
        if (!notice().empty()) footer_bar(notice());
    }
    void help_regions(int x, int y, int width, int height) {
        const int col1 = width * 228 / 684, col2 = width * 456 / 684;
        const int menu_h = height * 405 / 1216, foot = height * footer_top / 1216;
        const int device = width * reading_footer::device_left / 684;
        const bool next_selected = help_zone == HelpNext || help_zone == HelpPrevious;
        canvas.fill_rect(x, y, width, foot, next_selected ? 1 : 15);
        canvas.fill_rect(x + col1, y, col2 - col1, menu_h, help_zone == HelpTools ? 1 : 15);
        canvas.line(x + col1, y, x + col1, y + menu_h, 9, 2);
        canvas.line(x + col2, y, x + col2, y + menu_h, 9, 2);
        canvas.line(x + col1, y + menu_h, x + col2, y + menu_h, 9, 2);
        const std::array<Hit, 6> zones{{{x + col1, y, col2 - col1, menu_h, HelpTools},
            {x, y, col1, menu_h, HelpNext},
            {x + col2, y, width - col2, menu_h, HelpNext},
            {x, y + menu_h, width, foot - menu_h, HelpNext},
            {x, y + foot, device, height - foot, HelpPosition},
            {x + device, y + foot, width - device, height - foot, HelpDevice}}};
        for (const auto& zone : zones) {
            const bool hidden = help_page == 3 && ((zone.id == HelpPosition && help_position == 4) ||
                (zone.id == HelpDevice && help_device == 2));
            if (zone.id >= HelpPosition)
                canvas.fill_rect(zone.x, zone.y, zone.w, zone.h, zone.id == help_zone && !hidden ? 1 : 15);
            hits.push_back(zone);
        }
        canvas.line(x, y + foot, x + width, y + foot, 9, 2);
        canvas.line(x + device, y + foot, x + device, y + height, 9, 2);
        outline(x, y, width, height);
    }
    void draw_help_demo();
    void draw_help() {
        view = View::Help;
        hits.clear(); canvas.clear(); header(tr("使用说明"), Back, help_from_settings ? tr("设置") : tr("书库"));
        const auto& page = kHelpPages[help_page];
        if (help_page == 3) { draw_help_demo(); return; }
        text(tr(page.title), 36, 144, 34, 612, 1, true);
        text("Meta Page · " + firmware_version(), 36, 204, 22, 612, 3);
        if (help_page == 2) { draw_help_demo(); return; }
        int body_height = 0;
        for (const auto& section : page.sections) body_height += wrapped(tr(section.body), 36, 0, 612, 26, false);
        const int bottom = help_page == 0 ? 980 : help_page == 1 ? 1034 : 1100;
        const bool compact_sections = 276 + body_height + static_cast<int>(page.sections.size()) * 84 - 36 > bottom;
        const int title_height = compact_sections ? 40 : 48, section_gap = compact_sections ? 12 : 36;
        int y = compact_sections ? 244 : 276;
        for (const auto& section : page.sections) {
            text(tr(section.title), 36, y, 28, 612, 1, true);
            y += title_height;
            y += wrapped(tr(section.body), 36, y, 612, 26);
            y += section_gap;
        }
        if (help_page == 0) {
            value_row(OnboardingReplay, tr("重新观看开机引导"), "", "", 1000, 82);
        }
        if (help_page == 1) text(tr("下一屏可直接点按试一试"), 36, 1058, 24, 612, 3);
        footer_bar("", help_page, kHelpPages.size());
    }
    std::vector<std::string> lock_screens;
    std::size_t lock_screen_page = 0;
    std::string lock_screen_error, custom_notice;
    std::string custom_rotation_name, custom_rotation_shown;
    std::chrono::steady_clock::time_point custom_retry_at{};
    std::optional<std::chrono::steady_clock::time_point> custom_sleep_deadline;
    std::unique_ptr<std::uint8_t, decltype(&std::free)> sleep_wait_footer{nullptr, &std::free};
    bool sleep_wait_restore_pending = false;
    View sleep_wait_view = View::Library;
    static constexpr unsigned kCustomPrepareAttempts = 3;
    unsigned custom_prepare_attempts = 0;
    bool custom_prepare_finished = false, custom_sleep_attempted = false, custom_notice_pending = false;
    std::unique_ptr<graphics::Canvas> custom_sleep_image;
    void list_lock_screens() {
        abandon_content();
        if (counting_job) counting_job->cancel();
        if (cover_job) cover_job->cancel();
        ContentJob::Request request;
        request.kind = ContentJob::Kind::LockScreenList;
        request.root = root; request.generation = foreground_generation;
        pending_content = std::move(request);
        loading(tr("正在读取休眠图片"));
    }
    void preview_lock_screen() {
#ifdef ESP_PLATFORM
        if (draft.sleep_overlay && (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < 342U * 1216 + 768U * 1024 ||
            heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < 342U * 1216)) {
            draw_power(tr("预览内存不足，请稍后重试。")); overlay(); return;
        }
#endif
        abandon_content();
        if (counting_job) counting_job->cancel();
        if (cover_job) cover_job->cancel();
        ContentJob::Request request;
        request.kind = ContentJob::Kind::LockScreenPreview; request.root = root;
        request.sleep_image = draft.sleep_image; request.sleep_overlay = draft.sleep_overlay;
        request.generation = foreground_generation;
        if (draft.sleep_overlay) request.lock_background = std::make_shared<graphics::Canvas>(canvas);
        pending_content = std::move(request);
        loading(tr("正在准备图片预览"));
    }
    void draw_lock_screens() {
        view = View::LockScreens;
        hits.clear(); canvas.clear(); header(tr("自定义休眠图片"), Back, tr("休眠"));
        const bool pending = draft.sleep_image != edit_snapshot.config.settings.sleep_image ||
                             draft.sleep_screen != edit_snapshot.config.settings.sleep_screen;
        const char* state = pending ? tr("待保存") : tr("当前");
        file_choice(SleepRotation, tr("按文件名轮播"), tr("每次休眠使用下一张图片"), 120, draft.sleep_image.empty(),
                    draft.sleep_image.empty() ? state : nullptr);
        text("LockScreens/ · PNG / JPEG", 36, 262, 24, 612, 3);
        const auto pages = std::max<std::size_t>(1, (lock_screens.size() + 5) / 6);
        lock_screen_page = std::min(lock_screen_page, pages - 1);
        for (std::size_t i = lock_screen_page * 6; i < lock_screens.size() && i < (lock_screen_page + 1) * 6; ++i) {
            const bool selected = draft.sleep_image == lock_screens[i];
            file_choice(LockScreenBase + static_cast<int>(i), lock_screens[i], "", 300 + static_cast<int>(i % 6) * 90,
                        selected, selected ? state : nullptr);
        }
        if (lock_screens.empty()) note(lock_screen_error.empty() ? tr("请将图片放入 TF 卡 LockScreens/ 目录。") : lock_screen_error, 380);
        button(SleepRefresh, tr("重新读取"), 36, 980, 280, 88);
        button(Back, tr("完成"), 340, 980, 308, 88, true);
        footer_bar(tr("返回后保存设置"), lock_screen_page, pages);
    }
    bool cancel_custom_preparation() {
        if (!counting_job || counting_job->request.kind != ContentJob::Kind::LockScreen || counting_job->done()) return false;
        counting_job->cancel();
        return true;
    }
    void present_sleep_wait_footer() {
        display.present({{"ui", 0, 0, ++ui_sequence}, {}, FramePurpose::Overlay,
            RefreshIntent::Content, RefreshRegion{0, footer_top, 684, 1216 - footer_top}});
    }
    void restore_sleep_wait() {
        if (view != sleep_wait_view) {
            sleep_wait_footer.reset();
            sleep_wait_restore_pending = false;
            return;
        }
        if (!sleep_wait_footer || display.busy()) return;
        if ((view == View::Sync && sync_subtab == SyncSubtab::Clock) ||
            (view == View::WifiSettings && wifi_kind == WifiOperation::Kind::Clock)) {
            sleep_wait_footer.reset();
            sleep_wait_restore_pending = false;
            if (view == View::Sync) draw_sync();
            else draw_wifi();
            overlay();
            return;
        }
        std::memcpy(canvas.data() + 342 * footer_top, sleep_wait_footer.get(), kSleepWaitFooterBytes);
        sleep_wait_footer.reset();
        present_sleep_wait_footer();
    }
    void show_sleep_wait() {
        if (display.busy() || sleep_wait_footer) return;
#ifdef ESP_PLATFORM
        if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < kSleepWaitFooterBytes + 64U * 1024) return;
#endif
        sleep_wait_footer.reset(static_cast<std::uint8_t*>(std::malloc(kSleepWaitFooterBytes)));
        if (!sleep_wait_footer) return;
        sleep_wait_view = view;
        std::memcpy(sleep_wait_footer.get(), canvas.data() + 342 * footer_top, kSleepWaitFooterBytes);
        canvas.fill_rect(0, footer_top, 684, 1216 - footer_top, 15);
        text(tr("正在准备休眠，按电源键取消"), 36, top_for_middle(ui, 22, footer_top + (1216 - footer_top) / 2), 22, 612, 1);
        present_sleep_wait_footer();
    }
    bool custom_prepare_due() const {
        return settings.sleep_screen == "custom" && !custom_prepare_finished &&
               custom_prepare_attempts < kCustomPrepareAttempts &&
               std::chrono::steady_clock::now() >= custom_retry_at && card_available && !usb_prepared &&
               !portal_live && !portal_requested && usb_action != UsbTransferAction::Start &&
               !sleep_cover_deadline && !power_menu_wait && !active_network && !network_worker_id &&
               !display.busy() && !content_loading && !foreground_job && !pending_content && !counting_job &&
               !body_images_pending && !inline_image_pending && !session.needs_save() && !save_job && !bookmark_job && !cover_job &&
               (view == View::Library || view == View::Reading || view == View::Settings || view == View::PowerSettings);
    }
    void prepare_custom_sleep(bool sleeping);
    void draw_power(const std::string& preview_notice = {});
    static std::string server_name(const sync::Config &account) {
        const auto scheme = account.endpoint.find("://");
        return scheme == std::string::npos ? account.endpoint : account.endpoint.substr(scheme + 3);
    }
    std::string typography_summary(const ReaderSettings &values) const {
        return font_name(values.font) + tr(" · 字号 ") + std::to_string(values.font_size_px) + tr(" · 行距 ") + compact(values.line_height);
    }
    const char *hardware_name() const {
#ifdef ESP_PLATFORM
        return "Metalio 4 Plus";
#else
        return tr("桌面预览");
#endif
    }
    static std::string firmware_version() {
#ifdef ESP_PLATFORM
        return esp_app_get_description()->version;
#else
        return PICO_PAGE_VERSION;
#endif
    }
    StorageUsage storage_usage;
    void begin_storage(bool clear_cache = false);
    void draw_storage();
    void draw_input_settings() {
        if (!bookmark_io_ready()) return;
        view = View::InputSettings;
        hits.clear(); canvas.clear(); header(tr("书库"), Back, tr("设置"));
        const auto values = store.load_settings().settings;
        text(ui, settings.language == i18n::Language::English ? "LIBRARY PREFERENCES" : "书库偏好", 24, 98, 19, 636, 3, false);
        outline(24, 130, 636, 200, 2, 1);
        canvas.fill_rect(42, 229, 600, 2, 9);
        auto lib_row = [&](int id, const char* title, const char* sub, const char* val, int ry) {
            const int mid = ry + 50;
            text(ui_bold, title, 42, top_for_middle(ui_bold, 24, mid - 14), 24, 420, 1, false);
            text(ui, sub, 42, top_for_middle(ui, 19, mid + 16), 19, 420, 3, false);
            const int pw = std::max(108, text_width(ui_bold, val, 20) + 32);
            const int px = 642 - pw;
            outline(px, mid - 24, pw, 48, 2, 1);
            center_font(ui_bold, val, px, top_for_middle(ui_bold, 20, mid), pw, 20, 1, false);
            hits.push_back({24, ry, 636, 100, id});
        };
        lib_row(LibraryView, tr("书库默认视图"), tr("点按切换"), values.library_view == "grid" ? tr("卡片") : tr("列表"), 130);
        lib_row(LibraryFolders, tr("书库文件夹"), tr("最近阅读排序时生效"), values.library_folders == "first" ? tr("置顶") : tr("跟随最近"), 230);
        if (!notice().empty()) footer_bar(notice());
    }
    void open_account() {
        sync::Config saved;
        std::string detail;
        std::fill(account.password.begin(), account.password.end(), '\0');
        account = {};
        account.had_saved_config = sync::load_config(root, saved, detail);
        account.endpoint = account.had_saved_config ? saved.endpoint : provision::default_endpoint;
        account.username = saved.username;
        account_page = AccountPage::Form;
        account_notice.clear();
    }
    bool account_config(sync::Config& next) const {
        sync::Config saved;
        std::string detail;
        const bool had = sync::load_config(root, saved, detail);
        next = had ? saved : sync::Config{};
        next.endpoint = account.endpoint;
        next.username = account.username;
        if (!account.password.empty()) next.userkey = md5_hex(account.password);
        else if (!had || saved.username != account.username) next.userkey.clear();
        if (next.device_id.empty()) next.device_id = writer;
        return sync::valid_config(next);
    }
    void draw_sync_settings();
    const char* account_kept() const {
        return !account.had_saved_config ? tr("账户没有保存。") : account.changed ? tr("修改没有保存，原来的账户保留。") : tr("原来的账户保留。");
    }
    void verify_account();
    void cancel_account() {
        if (!account_check) return;
        network::release(account_hold);
        if (network_cancel) network_cancel->store(true);
        active_network = 0;
        network_request.reset();
        account_check.reset();
        account_page = AccountPage::Form;
    }
    void account_complete(int status, const std::string& failure, LinkFailure link) {
        const auto checked = *std::exchange(account_check, std::nullopt);
        network::release(account_hold);
        active_network = 0;
        account_page = AccountPage::Form;
        std::string detail;
        if (!failure.empty()) account_notice = trf("{failure}{account}", {{"failure", link != LinkFailure::None ? failure : tr("没有连上同步服务器。")}, {"account", account_kept()}});
        else if (status == 401 || status == 403) {
            account.check = AccountDraft::Check::Rejected;
            account_notice = account.had_saved_config && !account.changed ? tr("服务器拒绝了已保存的账户，账户或密码不正确。")
                                                               : trf("账户或密码不正确。{account}", {{"account", account_kept()}});
        }
        else if (status != 200) account_notice = trf("同步服务返回 HTTP {status}，无法确认账户。{account}", {{"status", std::to_string(status)}, {"account", account_kept()}});
        else if (store.save_private("sync.toml", provision::sync_toml(checked), detail) != StoreStatus::Ok)
            account_notice = tr("账户已通过验证，但没有写入 TF 卡。请检查 TF 卡。");
        else {
            open_account();
            account.check = AccountDraft::Check::Accepted;
            refresh_badge_config();
            account_notice = tr("账户已验证并保存。");
        }
        if (view == View::SyncSettings && !display.busy()) { draw_sync_settings(); overlay(); }
    }
    static std::string file_size(std::uint64_t bytes) {
        if (bytes < 1024) return std::to_string(bytes) + " B";
        if (bytes < 1024 * 1024) return std::to_string((bytes + 1023) / 1024) + " KiB";
        char value[40];
        if (bytes < 1024ULL * 1024 * 1024) std::snprintf(value, sizeof(value), "%.1f MiB", bytes / 1048576.0);
        else std::snprintf(value, sizeof(value), "%.1f GiB", bytes / 1073741824.0);
        return value;
    }
    void inspect_book(const std::string &path, bool keep_message = false);
    void draw_details();
    void confirm_page(const std::string &origin, const std::string &question, const std::string &object,
                      const std::string &path, const std::string &consequence) {
        hits.clear(); canvas.clear(); header(origin, 0);
        text(question, 36, 160, 32, 612, 1, true);
        int y = 244;
        if (!object.empty()) {
            title_lines(library_text_font(), object, 36, y, 612, 30);
            y += std::min(wrapped(library_text_font(), object, 0, 0, 612, 30, false), 80) + 4;
            title_lines(library_text_font(), path, 36, y, 612, 22, false, 2, 3);
            y += std::min(wrapped(library_text_font(), path, 0, 0, 612, 22, false), 64) + 28;
        }
        wrapped(consequence, 36, y, 612, 28);
    }
    void confirm_management(bool remove) {
        if (!persist()) { error(message); return; }
        EpubDocument inspected;
        std::string detail;
        if (!remove && (!inspected.open(root + "/" + detail_path, detail) ||
                        inspected.metadata().book_id != detail_metadata.book_id)) {
            error(tr("原书已变化，请重新打开详情。")); return;
        }
        if (store.book_snapshot(detail_path, management_snapshot) != StoreStatus::Ok) {
            error(tr("无法读取文件状态，请检查 TF 卡后重新打开详情。")); return;
        }
        delete_original = remove;
        view = View::BookManagement;
        confirm_page(tr("书籍管理"), remove ? tr("删除这本书？") : tr("清除本地进度？"),
                     detail_metadata.title.empty() ? basename(detail_path) : detail_metadata.title, detail_path,
                     remove ? tr("将删除 TF 卡中的原书文件。阅读记录和排版设置会保留；把同一本书放回原文件夹并使用原文件名，即可恢复。服务器上的记录不受影响。")
                            : tr("将清除本书在本机的阅读位置及其备份，下次打开从头开始。原书和排版设置会保留。服务器上的记录不受影响。"));
        button(Back, tr("取消"), 24, 1080, 306, 96, true);
        danger_button(ManageConfirm, remove ? tr("删除原书") : tr("清除进度"), 354, 1080, 306);
    }
    void manage_book();
    void draw_detail_statistics_row();
    void redraw_detail_statistics_row();
    void cover_title(const std::string &title, int x, int top, int width, int height, int initial_size) {
        const auto content = decode_utf8(title);
        graphics::LayoutSpec spec;
        spec.left = x; spec.top = top; spec.width = width; spec.height = height;
        spec.indent_chars = 0;
        graphics::Page title_page;
        for (int size = initial_size; size >= 28; size -= 2) {
            body.set_pixel_size(size);
            spec.font_px = size;
            spec.line_height = std::max(size * 5 / 4, body.metrics().ascender + body.metrics().descender);
            title_page = graphics::layout_page(body, content, 0, spec);
            if (title_page.end == content.size()) break;
        }
        graphics::render_page(canvas, body, title_page);
    }
    std::uint32_t collage_random_seed = 0;
    void draw_collage_sleep(const std::string &mode, const std::string &title, const std::string &style);
    void draw_sleep(const std::string &sync_state);
    void load_battery_caches();
    void poll_battery(bool idle);
    void flush_battery_and_usage(bool record_now);
    void flush_battery();
    void draw_standing_battery(int x, int y, int width, int height, int percent, std::uint8_t ink);
    std::string finished_next_book;
    std::string finished_next_title;
    std::optional<std::uint64_t> finished_reading_ms;
    void open_book_finished();
    void draw_book_finished();
    void draw_battery();
    void battery_control(int id);
    void draw_battery_hourly();
    void battery_hourly_control(int id);
    void entry_row(int id, const std::string &title, const std::string &subtitle, const std::string &value,
                   int y, int height) {
        const auto shown = value.empty() ? std::string("›") : value + " ›";
        const int value_width = std::min(text_width(ui, shown, 22), 280);
        const int title_width = 636 - value_width - 16;
        const int mid = y + height / 2;
        if (subtitle.empty())
            text(ui_bold, title, 24, top_for_middle(ui_bold, 26, mid), 26, title_width, 1, false);
        else {
            text(ui_bold, title, 24, top_for_middle(ui_bold, 26, mid - 15), 26, title_width, 1, false);
            text(ui, subtitle, 24, top_for_middle(ui, 20, mid + 17), 20, title_width, 3, false);
        }
        text(ui, shown, 660 - value_width, top_for_middle(ui, 22, mid), 22, value_width, 1, false);
        canvas.fill_rect(24, y + height - 2, 636, 2, 9);
        hits.push_back({24, y, 636, height, id});
    }
    void draw_import();
    int upload_summary(int y, int title_size) {
        const bool any = portal.saved_books > 0;
        text(portal_closing ? tr("正在结束…") : portal.phase == PortalPhase::Receiving ? tr("正在接收 / 保存…") : any ? trf("已保存 {count} 个文件", {{"count", std::to_string(portal.saved_books)}}) : tr("等待手机上传"),
             36, y, title_size, 612, 1, true);
        if (!portal_closing) {
            if (any) {
                text(tr("最近：") + portal.latest_book, 36, y + title_size + 22, 24, 612, 3);
                return y + title_size + 56 + wrapped(tr("逐个结果见浏览器。"), 36, y + title_size + 56, 612, 24, true, 3);
            } else
                return y + title_size + 22 + wrapped(tr("逐个结果见浏览器。结束后书库和字体列表会更新。"), 36, y + title_size + 22, 612, 24, true, 3);
        }
        return y + title_size;
    }
    int portal_summary_line = 0;
    void draw_portal();
    void draw_usb() {
        view = View::UsbTransfer;
        hits.clear();
        canvas.clear();
        if (usb_confirm) {
            header(tr("USB 文件传输中"), 0);
            constexpr int cx = 24, cy = 280, cw = 636, ch = 460, pad = 28;
            outline(cx, cy, cw, ch, 3, 1);
            text(ui_bold, tr("退出 USB 传输？"), cx + pad, cy + 36, 32, cw - pad * 2, 1, false);
            canvas.fill_rect(cx + pad, cy + 92, cw - pad * 2, 2, 1);
            wrapped(tr("请先在电脑上安全弹出设备。确认后设备会重启，并回到书库。"), cx + pad, cy + 120, cw - pad * 2, 24);
            button(UsbCancel, tr("取消"), cx + pad, cy + ch - 114, 282, 82, false, 24, false);
            button(UsbExitConfirm, tr("退出并重启"), cx + pad + 298, cy + ch - 114, 282, 82, true, 24, true);
        } else {
            header(tr("USB 文件传输"), 0);
            constexpr int cx = 24, cy = 220, cw = 636, ch = 580, pad = 28;
            outline(cx, cy, cw, ch, 2, 1);
            center_font(ui, "USB MASS STORAGE", cx + pad, cy + 36, cw - pad * 2, 20, 3, false);
            center_font(ui_bold, usb_active ? tr("USB 文件传输已开启") : tr("USB 文件传输未开启"),
                        cx + pad, cy + 74, cw - pad * 2, 32, 1, false);
            canvas.fill_rect(cx + pad, cy + 132, cw - pad * 2, 2, 1);
            const int height = wrapped(usb_active ? tr("用数据线连接电脑后，TF 卡会显示为可移动磁盘。传输期间设备暂停阅读和同步。完成后先在电脑上安全弹出，再退出并重启。")
                                                  : tr("传输期间设备暂停阅读和同步。完成后先在电脑上安全弹出，再退出并重启。"),
                                       cx + pad, cy + 158, cw - pad * 2, 24);
            int notice_y = cy + 180 + height;
            if (!message.empty()) notice_y += wrapped(message, cx + pad, notice_y, cw - pad * 2, 22) + 10;
            if (statistics_lost_on_handoff)
                wrapped(tr("部分阅读时长未保存"), cx + pad, notice_y, cw - pad * 2, 22);
            button(UsbExit, tr("退出并重启"), cx + pad, cy + ch - 114, cw - pad * 2, 82, true, 26, true);
        }
    }
    static bool same_account(const sync::Config &a, const sync::Config &b) {
        return a.endpoint == b.endpoint && a.username == b.username && a.userkey == b.userkey &&
               a.device_id == b.device_id && a.dom_version == b.dom_version;
    }
    bool upload_dispatched() const {
        return sync_state == SyncState::Confirming || (outgoing_upload && network_worker_id == active_network && active_network);
    }
    void clear_sync_acknowledgement() {
        if (acknowledged_record && acknowledged_record->book_id == document.metadata().book_id &&
            same_account(sync_config, acknowledged_config)) acknowledged_record.reset();
    }
    void remember_upload() {
        unconfirmed_upload = std::exchange(outgoing_upload, std::nullopt);
        uncertain_config = sync_config;
        clear_sync_acknowledgement();
    }
    void cancel_sync() {
        network::release(sync_hold);
        cancel_account();
        if (sync_state == SyncState::Comparing) clear_sync_acknowledgement();
        if (outgoing_upload && upload_dispatched()) remember_upload();
        if (network_cancel)
            network_cancel->store(true);
        active_network = 0;
        network_request.reset();
        remote_anchor.reset();
        remote_place.reset();
        outgoing_upload.reset();
        sync_checked = false;
        sync_state = SyncState::Unchecked;
        remote_fraction = -1;
        remote_device.clear();
    }
    std::string anchor_label(const Anchor& anchor) const {
        for (const auto& item : document.toc())
            if (item.resource == anchor.resource) return item.label;
        return basename(anchor.resource);
    }
    static std::string percent_text(double fraction) {
        return std::to_string(static_cast<int>(std::lround(std::clamp(fraction, 0., 1.) * 100))) + "%";
    }
    std::string local_position() const { return chapter_label() + " · " + book_percent(); }
    bool remote_chapter(std::size_t& index) const {
        const auto& spine = document.spine();
        return remote_anchor && remote_place && document.chapter_index_for(remote_anchor->resource, index) &&
               spine[index].linear && chapter_index < spine.size() && spine[chapter_index].linear;
    }
    std::string remote_book_percent() const {
        std::size_t index;
        if (!remote_chapter(index)) return {};
        return std::to_string(book_percent_value(index, *remote_place, remote_place->offset)) + "%";
    }
    std::string remote_position() const {
        if (remote_anchor) {
            const auto percent = remote_book_percent();
            return anchor_label(*remote_anchor) + (percent.empty() ? "" : " · " + percent);
        }
        return remote_fraction >= 0 ? tr("约 ") + percent_text(remote_fraction) : tr("位置未知");
    }
    int further() const {
        std::size_t index;
        if (!remote_chapter(index)) return 0;
        if (index != chapter_index) return index > chapter_index ? 1 : -1;
        if (remote_place->part != chapter.part) return remote_place->part > chapter.part ? 1 : -1;
        return remote_place->offset >= page.end ? 1 : remote_place->offset < page.start ? -1 : 0;
    }
    void sync_cancelled() {
        const bool sent = upload_dispatched();
        cancel_sync();
        sync_status = sent ? tr("已取消。已发出的上传仍可能生效。") : tr("已取消。本机位置没有改动。");
    }
    void draw_network_closing() {
        const bool account_page_waiting = network_return_view == View::SyncSettings;
        view = View::NetworkClosing;
        hits.clear(); canvas.clear(); header(account_page_waiting ? tr("KOReader 同步") : tr("同步"), 0);
        note(account_page_waiting ? tr("正在结束验证…") : tr("正在结束同步…"), 246);
        wrapped(account_page_waiting ? trf("网络任务正在结束。{account}", {{"account", account_kept()}})
                : network_closing_upload ? tr("网络任务正在结束。已发出的上传仍可能生效，下次同步需重新检查远端。")
                : tr("网络任务正在结束。本机位置没有改动。"), 36, 336, 612, 26);
        button(ContinueOffline, return_label(origin_for(view)), 24, 1080, 636, 96);
    }
    void wait_network(int next_control) {
        network_after_cancel = next_control;
        network_return_view = view;
        network_closing_upload = upload_dispatched();
        sync_cancelled();
        draw_network_closing(); overlay();
    }
    struct SyncAction { int id; const char* label; bool primary = false; };
    void sync_actions(SyncAction left, SyncAction right);
    void sync_information_card(const std::string& label, const std::string& value, const std::string& detail,
                               int x, int width, graphics::Font& value_font, int value_size = 28);
    void sync_hint(const std::string& hint, std::uint8_t gray = 3);
    void draw_sync_progress(bool enabled, bool saved_network, const std::string& network_problem);
    void draw_sync_clock(std::time_t now, bool enabled, bool saved_network, const std::string& network_problem,
                         const std::string& network_name);
    void draw_sync_comparison();
    void draw_sync();
    void start_sync_query(bool automatic);
    void check_sync(bool automatic = false);
    void confirm_upload() {
        const bool replaces = sync_state == SyncState::Different || sync_state == SyncState::Unmapped;
        const auto local = local_position();
        const auto remote = remote_position();
        const auto device = remote_device.empty() ? std::string(tr("其他设备")) : remote_device + " ";
        if (!panel_background(752, false)) return;
        view = View::Confirmation;
        canvas.line(0, 752, 683, 752, 1, 3);
        if (replaces) {
            text(tr("用本机位置替换远端？"), 36, 786, 32, 612, 1, true);
            text(tr("本机　") + local, 36, 852, 26, 612);
            text(tr("远端　") + remote + (remote_device.empty() ? "" : "（" + remote_device + "）"), 36, 896, 26, 612);
            wrapped(trf("替换后，{device}下次同步会回到 {position}。", {{"device", device}, {"position", book_percent()}}), 36, 952, 612, 24, true, 3);
            button(Back, tr("取消"), 24, 1080, 306, 96, true);
            button(SyncConfirm, tr("替换"), 354, 1080, 306, 96);
        } else {
            text(tr("上传本机位置？"), 36, 786, 32, 612, 1, true);
            wrapped(trf("{position} 将保存到服务器。其他设备下次同步会收到这个位置。", {{"position", local}}), 36, 852, 612, 26);
            button(Back, tr("取消"), 24, 1080, 306, 96);
            button(SyncConfirm, tr("上传"), 354, 1080, 306, 96, true);
        }
    }
    void begin_mapping(ContentJob::Kind kind, const std::string& xpointer = "") {
        abandon_content(); invalidate_counting(); release_counting(); clear_prefetch();
        ContentJob::Request request;
        request.kind = kind; request.path = root + "/" + book_path; request.identity = document.metadata();
        request.dom_version = sync_config.dom_version; request.xpointer = xpointer;
        if (kind == ContentJob::Kind::MapUpload) request.record = session.saved_record();
        request.generation = foreground_generation;
        pending_content = std::move(request); content_loading = true;
#ifdef CONFIG_PICO_PAGE_LEGACY_PERF_LOG
        ESP_LOGI("reader_sync", "mapping kind=%s", kind == ContentJob::Kind::MapDownload ? "download" : "upload");
#endif
        draw_sync();
        if (view != View::Sync) { abandon_content(); return; }
        loading_origin = origin_for(view);
        view = View::Loading;
        overlay();
    }
    void accept_remote_mapping(const Anchor& candidate, const sync::PartPosition& place, const std::string& detail) {
        sync_status.clear();
        remote_place.reset();
        const bool confirming = needs_confirmation(sync_config);
        if (detail.empty()) {
            remote_anchor = candidate;
            if (session.saved_record() && session.saved_record()->anchor == candidate) {
                network::release(sync_hold);
                remote_anchor.reset(); sync_state = SyncState::Same;
                if (confirming && unconfirmed_upload->record == *session.saved_record()) {
                    acknowledged_record = unconfirmed_upload->record;
                    acknowledged_config = sync_config;
                    sync_state = SyncState::Uploaded;
                }
            } else {
                clear_sync_acknowledgement();
                remote_place = place; sync_state = SyncState::Different;
                if (confirming) sync_status = tr("云端进度与本机不同，本机位置未改变。");
            }
        } else {
            clear_sync_acknowledgement();
            remote_anchor.reset(); sync_state = SyncState::Unmapped;
            log_mapping_failure("Download", detail);
            if (memory_error(detail)) sync_status = tr("设备内存不足，暂时无法定位远端位置，没有跳转。");
            else if (detail == sync::kLongSourceNode)
                sync_status = tr("这一章含有超长文本节点，暂时无法准确换算位置，没有跳转。");
            else if (outside_mapping(detail))
                sync_status = tr("远端位置所在的章节含有表格等暂不支持的内容，无法换算成本机位置，没有跳转。");
        }
        if (confirming) unconfirmed_upload.reset();
    }
    static bool outside_mapping(const std::string& detail) {
        return detail == sync::kUnsupportedStructure || detail == sync::kUnresolvedVisibility || detail == sync::kLongSourceNode;
    }
    static void log_mapping_failure([[maybe_unused]] const char* direction, [[maybe_unused]] const std::string& detail) {
#ifdef ESP_PLATFORM
        ESP_LOGW("reader_sync", "%s mapping failed: %s", direction, detail.c_str());
#endif
    }
    void upload_mapping_failed(const std::string& detail) {
        log_mapping_failure("Upload", detail);
        sync_status = memory_error(detail) ? tr("设备内存不足，暂时无法计算上传位置。") :
            detail == sync::kLongSourceNode ? tr("这一章含有超长文本节点，暂时无法准确换算位置，没有上传。") :
            outside_mapping(detail) ? tr("这一章含有表格等暂不支持的内容，无法换算成 KOReader 的位置，没有上传。") :
            tr("这个位置暂时不能上传。");
    }
    void upload();
    void send_upload(const ReadingRecord& record, const std::string& xpointer, double progress_fraction);
    void network_complete(std::uint64_t id, int status, const std::string &bytes,
                          const std::string &failure, LinkFailure link);
    std::string reason(const std::string &detail, const char *fallback = "操作失败") const {
        if (auto message = font_error_message(detail, settings.language); !message.empty()) {
#ifdef ESP_PLATFORM
            ESP_LOGW("reader_app", "Font failure: %s", detail.c_str());
#endif
            return message;
        }
        std::string lower = detail;
        for (auto &c : lower) if (c >= 'A' && c <= 'Z') c += 32;
        const auto has = [&](const char *word) { return lower.find(word) != std::string::npos; };
        if (lower == "missing epub mimetype") return tr("EPUB 缺少格式标识");
        if (lower == "epub mimetype exceeds limit") return tr("EPUB 格式标识过长");
        if (lower == "cannot read epub mimetype") return tr("EPUB 格式标识读取失败");
        if (lower == "invalid epub mimetype") return tr("EPUB 格式标识不正确");
        if (has("memory") || has("alloc")) return tr("设备内存不足");
        if (has("changed")) return tr("文件在读取过程中发生了变化");
        if (has("unsupported") || has("requires") || has("exactly") || has("not retained")) return tr("内容结构暂不支持");
        if (has("unavailable") || has("no longer") || has("cannot be read") || has("read failed") ||
            has("cannot open") || has("cannot seek") || has("cannot hash") || has("cannot read"))
            return tr("文件无法读取，请检查 TF 卡");
        if (detail.find(": ") == std::string::npos &&
            std::any_of(detail.begin(), detail.end(), [](unsigned char c) { return c >= 0x80; })) {
            const std::string stop = "。";
            const bool ended = detail.size() >= stop.size() && detail.compare(detail.size() - stop.size(), stop.size(), stop) == 0;
            std::string translated = tr(detail.c_str());
            if (ended) {
                if (translated.size() >= stop.size() && translated.compare(translated.size() - stop.size(), stop.size(), stop) == 0)
                    translated.resize(translated.size() - stop.size());
                else if (!translated.empty() && translated.back() == '.') translated.pop_back();
            }
            return translated;
        }
        return tr(fallback);
    }
    std::string retry_path;
    void error(const std::string &text_in, const std::string &retry = "", bool repeatable = true);
    void open_failed(const std::string& detail, const std::string& path) {
        const auto cause = reason(detail, tr("无法解析文件内容"));
        const bool transient = cause == tr("设备内存不足") || cause == tr("文件在读取过程中发生了变化") ||
                               cause == tr("文件无法读取，请检查 TF 卡") || cause == tr("EPUB 格式标识读取失败");
        error(cause + tr("。原书没有被修改。"), path, transient);
    }
    std::string settings_file_problem(const std::vector<ConfigDiagnostic>& diagnostics) const {
        for (const auto& diagnostic : diagnostics)
            if (diagnostic.status == StoreStatus::IoError) return tr("设置文件无法读取");
        for (const auto& diagnostic : diagnostics)
            if (diagnostic.status == StoreStatus::UnsupportedVersion) return tr("设置文件来自较新的固件");
        return tr("设置文件内容有误");
    }
    void back();
    bool begin_settings_edit(bool global = false) {
        if (!bookmark_io_ready()) return false;
        auto snapshot = store.settings_snapshot(global ? "" : book_path);
        if (!snapshot.config.diagnostics.empty()) {
            error(settings_file_problem(snapshot.config.diagnostics) + tr("。原文件未修改，请在电脑上检查后重新打开设置。"));
            return false;
        }
        edit_snapshot = std::move(snapshot);
        return true;
    }
    void wifi_control(int id);
    void control(int id, PageTurnOrigin turn_origin = PageTurnOrigin::Middle);
    void apply_typography();
    void apply_refresh(int id);
    void save_refresh(const ReaderSettings &values);
    Context context() const {
        switch (view) {
        case View::Reading:
            return Context::Reading;
        case View::Tools:
            return Context::Tools;
        case View::Contents:
        case View::Help:
        case View::Update:
        case View::DictionarySettings:
            return Context::Contents;
        case View::Typography:
            return Context::Typography;
        case View::Confirmation:
            return Context::Confirmation;
        case View::Sleeping:
            return Context::Sleeping;
        case View::Library:
            return folder.empty() ? Context::LibraryRoot : Context::Library;
        default:
            return Context::Tools;
        }
    }
    enum class StatisticsPage { Overview, Year, Month, Day, Books, Book, Settings, ClearBook, ClearAll };
    struct StatisticsCacheEntry {
        StatisticsQuery query;
        std::shared_ptr<const StatisticsReport> report;
    };
    struct StatisticsBrowseCache {
        StatisticsCacheEntry overview, year, month, list;
    } statistics_browse;
    StatisticsPage statistics_page = StatisticsPage::Overview, statistics_book_parent = StatisticsPage::Books;
    bool statistics_from_details = false;
    int statistics_today = -1, statistics_year = 1970, statistics_month = 1, statistics_day = -1;
    unsigned statistics_list_page = 0;
    std::uint64_t statistics_book_id = 0;
    std::string statistics_book_title, statistics_book_path;
    StatisticsOptions statistics_draft;
    const char* statistics_entry(bool book) const;
    void open_statistics(bool book);
    void load_statistics_page();
    bool statistics_cache_available() const;
    StatisticsCacheEntry* statistics_cache_entry();
    std::shared_ptr<const StatisticsReport> find_statistics_report(const StatisticsQuery& query);
    const StatisticsReport& statistics_data() const;
    const StatisticsBook* statistics_list_row(unsigned index) const;
    void draw_statistics();
    void draw_statistics_overview();
    void draw_statistics_calendar();
    void draw_statistics_books();
    void draw_statistics_settings();
    void statistics_control(int id);
    void statistics_back();
    bool draw_statistics_status_footer();
    void draw_statistics_data_management(bool all);
    std::string statistics_duration(std::uint64_t duration_ms) const;
    void input(const AppInput &input);
};

}
