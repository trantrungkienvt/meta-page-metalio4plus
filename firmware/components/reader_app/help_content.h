#pragma once

#include <array>

namespace pico_page {
struct HelpSection {
    const char* title;
    const char* body;
};
struct HelpPage {
    const char* title;
    std::array<HelpSection, 3> sections;
};

inline constexpr std::array<HelpPage, 13> kHelpPages{{
    {"Getting Started", {{
        {"Adding books", "Copy EPUB or TXT files into Books/ on the microSD card (subfolders supported). Library automatically reads each EPUB's Title and Author from metadata. TXT supports UTF-8 and UTF-16 with BOM."},
        {"Opening & resuming", "Tap a book in Library to start reading, or tap a folder to browse inside. Reopening a book restores your last saved position; Continue Reading on top jumps straight back to your latest book."},
        {"Layout & frontlight", "Tap the top-center zone while reading to open the toolbar. Adjust font, size, line spacing, and warm/cool frontlight directly from the toolbar. Built-in Literata (OFL 1.1) supports English and Vietnamese out of the box."}
    }}},
    {"Buttons & Touch & Vibrate", {{
        {"Side & bottom keys", "Right side: AI (top) = Refresh, Vol+ = Prev, Vol- = Next, Power (bottom) = Sleep/Wake. Bottom chin touch keys: Orange dot = Refresh, Left pill = Prev, Right pill = Next. Customize all 6 keys independently in Settings > Controls & Touch & Vibrate."},
        {"3x3 touch & Vibrate", "The reading screen is divided into a 3x3 touch grid (top-center opens toolbar; other 8 zones turn page). Customize all 9 zones and toggle haptic Vibrate feedback ON/OFF in Settings > Controls & Touch & Vibrate."},
        {"Long-press actions", "Long-press a book in Library to view details, statistics, or reset/delete. Long-press an image while reading to zoom in (tap top-right for contrast, top-left to return). Long-press a word to look it up in installed StarDict dictionaries."}
    }}},
    {"Touch Zones", {{{"", ""}, {"", ""}, {"", ""}}}},
    {"Full-Screen Touch Demo", {{{"", ""}, {"", ""}, {"", ""}}}},
    {"Bookmarks & Footer", {{
        {"Add or remove bookmarks", "Open the reading toolbar and tap Add Bookmark in the top-right to mark the current page. Tap again to remove it. Up to 100 bookmarks are stored per book."},
        {"Jump to bookmarks", "Open Contents from the reading toolbar and switch to Bookmarks to jump to any saved mark. Bookmarks stay local on the microSD card inside the book's .metapage/ folder."},
        {"Reading footer", "Tap the bottom-left footer to cycle page number, percentage, chapter number, chapter title, or hidden. Tap the bottom-right footer to cycle battery, clock, or hidden."}
    }}},
    {"Refresh & Progress", {{
        {"Manual full refresh", "Press AI (top side button) anytime to run a full refresh and clear ghosting. You can also reassign AI, Vol+, or Vol- to Refresh in Settings > Controls & Touch & Vibrate."},
        {"Automatic refresh", "In Settings > Reading, choose Clean (full refresh every page), Balanced (symmetric GL16 with customizable interval 0–30 pages), or Fast (0–30 pages)."},
        {"Saving progress", "Reading progress saves automatically when you pause, exit a book, sleep, sync, or enter USB transfer. If an unsaved warning appears, check the microSD card and tap retry."}
    }}},
    {"USB Transfer & Fonts", {{
        {"USB file transfer", "Connect to a computer and open Settings > Wi-Fi & Transfer & File Explorer > Start USB Transfer. The microSD card mounts as Meta Page USB storage; reading and sync pause during transfer."},
        {"Safe ejection", "Always safely eject the microSD drive on your computer first, then tap Exit & Restart on the device. Never unplug while the computer is still writing files."},
        {"Custom fonts", "Copy extra TTF or OTF fonts into Fonts/ on the microSD card and restart (or upload via Wi-Fi Transfer without restarting), then select them in Layout."}
    }}},
    {"Wi-Fi, Transfer & File Explorer", {{
        {"On-demand Wi-Fi", "Wi-Fi stays off while reading to save battery and connects only during Sync, Wi-Fi Transfer, or Firmware Update. Supports 2.4 GHz networks (up to 5 saved networks)."},
        {"Wi-Fi file transfer", "Open Import or Settings > Wi-Fi & Transfer & File Explorer to add networks and transfer EPUB, TXT, fonts, or lock screens from your phone or PC via Wi-Fi or device hotspot."},
        {"File Explorer", "Open SD Card > File Explorer inside Wi-Fi & Transfer & File Explorer to browse all microSD folders, open EPUB/TXT directly, and delete files or folders (including hidden folders)."}
    }}},
    {"KOReader Sync", {{
        {"Matching EPUBs", "Use the exact same EPUB file and the same KOSync account on both devices. Configure your account in Settings > KOReader Sync. TXT files stay local only."},
        {"Check remote position", "Open the reading toolbar > Sync > Check Remote. When positions differ, choose Stay Here or Jump There — Meta Page never overwrites or jumps automatically."},
        {"Push local position", "Check remote first, then tap Push Local Position and confirm on screen to upload your current reading progress."}
    }}},
    {"Sleep, Wake & Power", {{
        {"Sleep & wake", "Short-press Power (bottom side button) to sleep or wake. Set Auto Sleep (0–60 min) and Auto Power Off (0–360 min) in Settings > Power & Sleep to save overnight battery."},
        {"Sleep screen", "Choose Book Cover, Keep Reading, Simple, or Custom PNG/JPEG images from LockScreens/. Book Cover also shows your latest book cover when sleeping from Library."},
        {"Restart & shutdown", "Long-press Power (bottom side button) to open the power menu, or use Settings > Power & Sleep. Progress is saved automatically before restarting or shutting down."}
    }}},
    {"Firmware Update (OTA)", {{
        {"Checking for updates", "Open Settings > Firmware Update > Check for Updates over Wi-Fi. Meta Page checks the official GitHub OTA manifest and displays release notes when a newer version is available."},
        {"Safe dual-slot OTA", "Keep battery above 20% or connect USB power during download and installation. Meta Page writes to the inactive 7 MiB OTA slot, verifies SHA-256, and automatically rolls back if a new build fails to boot."},
        {"Web Flasher", "For fresh installs or recovery from a PC, open trantrungkienvt.github.io/meta-page-metalio4plus in Chrome or Edge over USB."}
    }}},
    {"Reading Statistics", {{
        {"Viewing reading time", "Open Statistics from Library to view daily, monthly, and yearly reading activity. Long-press a book in Library and choose Book Statistics for per-book totals."},
        {"Active reading window", "Reading time counts pages viewed between the minimum (default 5s) and maximum (default 120s) dwell thresholds. Time pauses automatically when menus are open."},
        {"Managing data", "Adjust thresholds, pause tracking, or clear history in Statistics settings. Back up MetaPage/data/ and each book's .metapage/ folder to preserve records."}
    }}},
    {"Files & Troubleshooting", {{
        {"Backing up your card", "Keep MetaPage/ (settings, data, and rebuildable cache) and each book's matching <filename>.metapage/ folder when moving or backing up books."},
        {"Storage & cache", "Use Settings > Storage > Clear Cache to free space safely without touching your books, settings, bookmarks, or reading progress."},
        {"Reopening Help", "Open Settings > Help anytime offline. Swipe left/right or press Vol+ / Vol- to browse pages, AI to full-refresh, and tap top-left to go back."}
    }}},
}};
}
