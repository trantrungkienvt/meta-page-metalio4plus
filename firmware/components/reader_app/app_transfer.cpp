#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::draw_import() {
    if (!bookmark_io_ready()) return;
    view = View::Import;
    hits.clear();
    canvas.clear();
    header(settings.language == i18n::Language::English
               ? "Wi-Fi & Transfer & File Explorer"
               : (std::string(tr("网络与传输")) + " · File Explorer"),
           Back, import_from_settings ? tr("设置") : tr("书库"));
    text(tr("USB 文件传输"), 36, 140, 24, 612, 3);
    const int usb = wrapped(tr("电脑可直接管理 TF 卡。传输期间暂停阅读和同步，退出时会重启。"), 36, 180, 612, 30);
    button(UsbStart, tr("开启 USB 传输"), 24, 204 + usb, 636, 96, false, 30);
    int y = 340 + usb;
    canvas.line(36, y, 647, y, 12, 2);
    text("Wi-Fi", 36, y + 36, 24, 612, 3);
    y += 76;
    std::vector<provision::SavedWifi> networks;
    std::string detail;
    const bool readable = provision::load_networks(root, networks, detail);
    if (!wifi_enabled()) {
        wrapped(tr("Wi-Fi 已关闭。打开后可以传书和同步。"), 36, y + 12, 612, 26);
        button(WifiSettings, tr("Wi-Fi 设置"), 24, y + 104, 636, 84);
        y += 208;
    } else if (readable && !networks.empty()) {
        entry_row(WifiSettings, tr("Wi-Fi 设置"), trf("已保存 {count} 个网络", {{"count", std::to_string(networks.size())}}), network_label(), y, 100);
        text(tr("Wi-Fi 传书"), 36, y + 112, 24, 612, 3);
        entry_row(WifiUploadStation, tr("经已保存的 Wi-Fi 传书"), tr("手机连同一网络，传书时仍能上网"), "", y + 144, 102);
        entry_row(WifiUpload, tr("经设备热点传书"), tr("不需要路由器，手机暂时无法访问互联网"), "", y + 246, 102);
        y += 360;
    } else {
        const int height = readable ? 100 : 112;
        entry_row(WifiSettings, tr("Wi-Fi 设置"), readable ? "" : tr("MetaPage/network.toml 无效"),
                  readable ? tr("未添加网络") : "", y, height);
        entry_row(WifiUpload, tr("Wi-Fi 传书"), tr("经设备热点，不需要路由器"), "", y + height, 112);
        y += height + 128;
    }
    if (card_available) {
        canvas.line(36, y, 647, y, 12, 2);
        text("SD Card", 36, y + 16, 24, 612, 3);
        entry_row(FileExplorerOpen, "File Explorer", "Browse folders, open books & delete files", "", y + 48, 102);
        y += 156;
    }
    if (!notice().empty()) {
        const int note_line = std::max(1012, y + 8);
        canvas.line(0, note_line, 683, note_line, 1, 3);
        wrapped(message, 36, note_line + 24, 612, 24);
    }
}

void ReaderApp::Impl::draw_portal() {
    view = View::Portal;
    hits.clear();
    canvas.clear();
    header(tr("Wi-Fi 传书"), 0, "", 420);
    if (!portal_closing) wifi_link(44);
    const auto scheme = portal.url.find("://");
    const auto address = scheme == std::string::npos ? portal.url : portal.url.substr(scheme + 3);
    if (portal.url.empty()) {
        note(portal_closing ? tr("正在结束…") : portal_station ? tr("正在连接已保存的 Wi-Fi…") : tr("正在开启设备热点…"), 200);
    } else if (!portal.network.empty()) {
        text(tr("用手机扫码打开传书页"), 36, 140, 30, 612, 1, true);
        const int description_height = wrapped(trf("手机或电脑需连着「{network}」。", {{"network", portal.network}}), 36, 188, 612, 24, true, 3);
        const int offset = std::max(0, 188 + description_height + 16 - 256);
        graphics::draw_qr(canvas, portal.url, 152, 256 + offset, 380);
        center(tr("或在浏览器输入"), 0, 660 + offset, 684, 24, 3);
        center(address, 0, 700 + offset, 684, 34);
        canvas.line(0, portal_summary_line = 780 + offset, 683, 780 + offset, 1, 3);
        upload_summary(808 + offset, 30);
    } else {
        text(tr("1  用手机连接设备热点"), 36, 128, 26, 612, 1, true);
        graphics::draw_qr(canvas, provision::wifi_qr({portal.access_ssid, portal.access_password}), 36, 176, 264);
        text(tr("热点名称"), 324, 196, 22, 324, 3);
        text(portal.access_ssid, 324, 230, 28, 324);
        text(tr("密码"), 324, 300, 22, 324, 3);
        text(portal.access_password, 324, 334, 28, 324);
        text(tr("扫码可直接连接"), 324, 400, 22, 324, 3);
        text(tr("2  连接后扫码打开传书页"), 36, 472, 26, 612, 1, true);
        graphics::draw_qr(canvas, portal.url, 36, 520, 264);
        text(tr("或在浏览器输入"), 324, 540, 22, 324, 3);
        text(address, 324, 574, 28, 324);
        text(tr("书籍、字体、锁屏图片"), 324, 660, 22, 324, 3);
        canvas.line(0, portal_summary_line = 816, 683, 816, 1, 3);
        const int summary_bottom = upload_summary(844, 28);
        const int hint_y = std::max(portal.saved_books > 0 ? 970 : 936, summary_bottom + 4);
        wrapped(tr("iPhone 提示无互联网时，选择「不连接互联网使用」，再用浏览器打开上述地址。"), 36, hint_y, 612, 22, true, 3);
    }
    if (!portal_closing) button(PortalStop, tr("结束传书"), 24, 1080, 636, 96);
}

namespace {
std::string format_explorer_size(std::uint64_t bytes) {
    if (bytes >= 1024ULL * 1024ULL) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        return buf;
    }
    if (bytes >= 1024ULL) return std::to_string((bytes + 512ULL) / 1024ULL) + " KB";
    return std::to_string(bytes) + " B";
}

std::string explorer_badge(const std::string& name, bool is_dir) {
    if (is_dir) return "DIR";
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "FILE";
    std::string ext = name.substr(dot + 1);
    for (auto& c : ext) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (ext == "EPUB") return "EPUB";
    if (ext == "TXT") return "TXT";
    if (ext == "TTF" || ext == "OTF") return "FONT";
    if (ext == "PNG" || ext == "JPG" || ext == "JPEG") return "IMG";
    if (ext == "TOML" || ext == "JSON") return "CFG";
    return ext.size() <= 4 ? ext : "FILE";
}

bool explorer_is_book(const std::string& name) {
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot);
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext == ".epub" || ext == ".txt";
}

bool remove_recursive(const std::string& path, int depth = 0) {
    if (depth > 16 || path.empty()) return false;
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) {
        return std::remove(path.c_str()) == 0;
    }
    DIR* dir = opendir(path.c_str());
    if (!dir) return false;
    std::vector<std::string> children;
    while (const auto* entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        children.push_back(path + "/" + name);
    }
    closedir(dir);
    for (const auto& child : children) {
        if (!remove_recursive(child, depth + 1)) return false;
    }
    return rmdir(path.c_str()) == 0;
}
} // namespace

void ReaderApp::Impl::scan_explorer() {
    explorer_items.clear();
    if (!card_available) return;
    const std::string full_dir = explorer_dir.empty() ? root : (root + "/" + explorer_dir);
    DIR* dir = opendir(full_dir.c_str());
    if (!dir) return;
    while (const auto* entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        const std::string rel = explorer_dir.empty() ? name : (explorer_dir + "/" + name);
        const std::string full = root + "/" + rel;
        struct stat st{};
        if (stat(full.c_str(), &st) != 0) continue;
        ExplorerItem item;
        item.name = name;
        item.rel_path = rel;
        item.is_dir = S_ISDIR(st.st_mode);
        item.size = item.is_dir ? 0 : static_cast<std::uint64_t>(std::max<off_t>(0, st.st_size));
        explorer_items.push_back(std::move(item));
        if (explorer_items.size() >= 256) break;
    }
    closedir(dir);
    std::sort(explorer_items.begin(), explorer_items.end(), [](const ExplorerItem& a, const ExplorerItem& b) {
        if (a.is_dir != b.is_dir) return a.is_dir > b.is_dir;
        return a.name < b.name;
    });
    constexpr std::size_t per_page = 8;
    const std::size_t pages = std::max<std::size_t>(1, (explorer_items.size() + per_page - 1) / per_page);
    if (explorer_page >= pages) explorer_page = pages - 1;
}

void ReaderApp::Impl::draw_explorer() {
    view = View::FileExplorer;
    hits.clear();
    canvas.clear();
    const std::string title = explorer_dir.empty() ? "/" : ("/" + explorer_dir);
    header(title, Back, explorer_dir.empty() ? "Transfer" : "Up", 660, &body);

    constexpr std::size_t per_page = 8;
    const std::size_t pages = std::max<std::size_t>(1, (explorer_items.size() + per_page - 1) / per_page);
    const std::size_t begin = explorer_page * per_page;
    const std::size_t end = std::min(begin + per_page, explorer_items.size());

    if (explorer_items.empty()) {
        text("This folder is empty.", 36, 180, 28, 612, 3);
    } else {
        constexpr int row_h = 112;
        for (std::size_t i = begin; i < end; ++i) {
            const auto& item = explorer_items[i];
            const int y = 112 + static_cast<int>(i - begin) * row_h;
            const std::string badge = explorer_badge(item.name, item.is_dir);
            if (item.is_dir) {
                canvas.fill_rect(28, y + 32, 62, 36, 1);
                const int bw = text_width(badge, 18);
                text(badge, 28 + (62 - bw) / 2, top_for_middle(ui, 18, y + 50), 18, 62, 15, true);
            } else {
                outline(28, y + 32, 62, 36, 2, 2);
                const int bw = text_width(badge, 17);
                text(badge, 28 + (62 - bw) / 2, top_for_middle(ui, 17, y + 50), 17, 62, 2, true);
            }
            const int name_x = 104;
            const int del_x = 576;
            const int name_w = del_x - name_x - 16;
            text(body, item.name, name_x, top_for_middle(body, 25, y + 38), 25, name_w, 1);
            const std::string sub = item.is_dir ? "Folder  ›"
                : (format_explorer_size(item.size) + (explorer_is_book(item.name) ? "  ·  Tap to read" : ""));
            text(sub, name_x, top_for_middle(ui, 20, y + 76), 20, name_w, 3);
            hits.push_back({24, y, del_x - 28, row_h, FileExplorerRowBase + static_cast<int>(i)});

            // Right-side Delete button
            outline(del_x, y + 28, 80, 52, 2, 3);
            center("Del", del_x, top_for_middle(ui, 20, y + 54), 80, 20, 2);
            hits.push_back({del_x, y + 12, 84, 84, FileExplorerDelBase + static_cast<int>(i)});

            canvas.line(28, y + row_h - 1, 656, y + row_h - 1, 12, 1);
        }
    }

    if (explorer_delete_target) {
        hits.clear();
        canvas.fill_rect(0, 880, 684, 336, 15);
        canvas.line(0, 880, 683, 880, 1, 3);
        text(explorer_delete_target->is_dir ? "Delete folder & all files inside?" : "Delete file?", 36, 912, 30, 612, 1, true);
        text(body, explorer_delete_target->name, 36, 964, 24, 612, 2);
        button(FileExplorerDeleteCancel, "Cancel", 24, 1080, 306, 96);
        button(FileExplorerDeleteConfirm, "Delete", 354, 1080, 306, 96, true);
    } else {
        footer_bar(notice(), explorer_page, pages);
    }
}

void ReaderApp::Impl::explorer_control(int id) {
    if (id == FileExplorerOpen) {
        explorer_dir.clear();
        explorer_page = 0;
        explorer_delete_target.reset();
        message.clear();
        scan_explorer();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerUp) {
        back();
        return;
    }
    if (id == FileExplorerRefresh) {
        scan_explorer();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerDeleteCancel) {
        explorer_delete_target.reset();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerDeleteConfirm) {
        if (explorer_delete_target) {
            const std::string full = root + "/" + explorer_delete_target->rel_path;
            const bool ok = explorer_delete_target->is_dir
                ? remove_recursive(full)
                : (std::remove(full.c_str()) == 0);
            if (ok) {
                if (!explorer_delete_target->is_dir && explorer_is_book(explorer_delete_target->name)) {
                    remove_recursive(root + "/" + book_data_dir(explorer_delete_target->rel_path));
                    remove_recursive(full + ".metapage");
                }
                message = "Deleted: " + explorer_delete_target->name;
                library_listing_dirty = true;
            } else {
                message = explorer_delete_target->is_dir ? "Cannot delete folder." : "Cannot delete file.";
            }
            explorer_delete_target.reset();
            scan_explorer();
        }
        draw_explorer();
        overlay();
        return;
    }
    if (id >= FileExplorerDelBase) {
        const auto idx = static_cast<std::size_t>(id - FileExplorerDelBase);
        if (idx < explorer_items.size()) {
            explorer_delete_target = explorer_items[idx];
            draw_explorer();
            overlay();
        }
        return;
    }
    if (id >= FileExplorerRowBase) {
        const auto idx = static_cast<std::size_t>(id - FileExplorerRowBase);
        if (idx >= explorer_items.size()) return;
        const auto item = explorer_items[idx];
        if (item.is_dir) {
            explorer_dir = item.rel_path;
            explorer_page = 0;
            explorer_delete_target.reset();
            message.clear();
            scan_explorer();
            draw_explorer();
            overlay();
        } else if (explorer_is_book(item.name)) {
            if (async_content) open(item.rel_path);
            else defer(tr("正在打开书籍…"), [this, p = item.rel_path] { open(p); });
        } else {
            message = item.name + " (" + format_explorer_size(item.size) + ")";
            draw_explorer();
            overlay();
        }
    }
}

}
