#include "app_impl.h"

namespace pico_page {

void ReaderApp::Impl::draw_import() {
    if (!bookmark_io_ready()) return;
    view = View::Import;
    hits.clear();
    canvas.clear();
    draw_top_tabs(2);
    text(ui, tr("USB 文件传输"), 24, 102, 20, 636, 3, false);
    const int usb = wrapped(tr("电脑可直接管理 TF 卡。传输期间暂停阅读和同步，退出时会重启。"), 44, 152, 596, 22);
    const int usb_btn_y = 168 + usb;
    const int usb_box_h = (usb_btn_y + 72 + 20) - 134;
    outline(24, 134, 636, usb_box_h, 2, 1);
    button(UsbStart, tr("开启 USB 传输"), 44, usb_btn_y, 596, 72, true, 24, true);
    int y = 134 + usb_box_h + 24;
    text(ui, "WI-FI", 24, y, 20, 636, 3, false);
    y += 32;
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
        entry_row(FileExplorerOpen, "File Explorer", "Copy, move, rename, new folder & delete", "", y + 48, 102);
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
        outline(24, 98, 636, 610, 2, 1);
        center_font(ui, tr("用手机扫码打开传书页"), 44, 120, 596, 22, 3, false);
        graphics::draw_qr(canvas, portal.url, 172, 168, 340);
        center_font(ui_bold, address, 44, 536, 596, 32, 1, false);
        center_font(ui, trf("手机或电脑需连着「{network}」。", {{"network", portal.network}}), 44, 592, 596, 20, 3, false);
        portal_summary_line = 728;
        outline(24, 732, 636, 168, 2, 1);
        upload_summary(752, 26);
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
bool make_dir(const std::string& path) {
#ifdef _WIN32
    return mkdir(path.c_str()) == 0;
#else
    return mkdir(path.c_str(), 0775) == 0;
#endif
}

bool path_exists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0;
}

bool valid_entry_name(const std::string& name) {
    if (name.empty() || name[0] == '.' || name.size() > 120) return false;
    for (char c : name) {
        if (static_cast<unsigned char>(c) < 32 ||
            c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
    }
    return name.back() != ' ' && name.back() != '.';
}

bool is_same_or_descendant(const std::string& src_rel, const std::string& dst_dir) {
    if (src_rel.empty() || dst_dir.empty()) return false;
    if (dst_dir == src_rel) return true;
    return dst_dir.size() > src_rel.size() &&
           dst_dir.compare(0, src_rel.size(), src_rel) == 0 &&
           dst_dir[src_rel.size()] == '/';
}

bool copy_file_bytes(const std::string& src, const std::string& dst) {
    FILE* in = std::fopen(src.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(dst.c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    std::vector<char> buf(4096);
    bool ok = true;
    while (ok) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), in);
        if (n > 0 && std::fwrite(buf.data(), 1, n, out) != n) ok = false;
        if (n < buf.size()) {
            if (std::ferror(in)) ok = false;
            break;
        }
    }
    if (std::fclose(out) != 0) ok = false;
    std::fclose(in);
    if (!ok) std::remove(dst.c_str());
    return ok;
}

bool copy_recursive(const std::string& src, const std::string& dst, int depth = 0) {
    if (depth > 8 || src.empty() || dst.empty() || path_exists(dst)) return false;
    struct stat st{};
    if (stat(src.c_str(), &st) != 0) return false;
    if (S_ISREG(st.st_mode)) return copy_file_bytes(src, dst);
    if (!S_ISDIR(st.st_mode)) return false;
    if (!make_dir(dst)) return false;
    DIR* dir = opendir(src.c_str());
    if (!dir) { rmdir(dst.c_str()); return false; }
    std::vector<std::string> names;
    while (const auto* entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        names.push_back(name);
    }
    closedir(dir);
    for (const auto& name : names) {
        if (!copy_recursive(src + "/" + name, dst + "/" + name, depth + 1)) {
            remove_recursive(dst);
            return false;
        }
    }
    return true;
}

std::string unique_copy_name(const std::string& dir_full, const std::string& name, bool is_dir) {
    if (!path_exists(dir_full + "/" + name)) return name;
    std::string stem = name, ext;
    if (!is_dir) {
        const auto dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0) {
            stem = name.substr(0, dot);
            ext = name.substr(dot);
        }
    }
    std::string cand = stem + " (copy)" + ext;
    if (!path_exists(dir_full + "/" + cand)) return cand;
    for (int i = 2; i < 100; ++i) {
        cand = stem + " (" + std::to_string(i) + ")" + ext;
        if (!path_exists(dir_full + "/" + cand)) return cand;
    }
    return {};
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
    header("File Explorer", Back, tr("导入"), 520);
    // Refresh button in header right
    const std::string ref_lbl = "Refresh";
    const int ref_w = text_width(ui, ref_lbl, 22);
    text(ui, ref_lbl, 660 - ref_w, top_for_middle(ui, 22, 39), 22, ref_w + 2, 1, false);
    hits.push_back({540, 0, 144, 80, FileExplorerRefresh});

    // Path bar [24, 96..152]: Path on left, [+ Folder] and [↑ Up] chips on right
    const bool has_up = !explorer_dir.empty();
    constexpr int nf_w = 114, up_w = 104, chip_h = 46, chip_y = 98;
    const int up_x = 660 - up_w;
    const int nf_x = has_up ? (up_x - 10 - nf_w) : (660 - nf_w);
    const int path_w = nf_x - 24 - 12;
    const std::string path_str = "/" + explorer_dir;
    text(ui_bold, path_str, 24, top_for_middle(ui_bold, 22, chip_y + chip_h / 2), 22, std::max(120, path_w), 1, false);
    button(FileExplorerNewFolder, "+ Folder", nf_x, chip_y, nf_w, chip_h, false, 19, false);
    if (has_up) {
        button(FileExplorerUp, "↑ Up", up_x, chip_y, up_w, chip_h, false, 19, false);
    }
    canvas.fill_rect(24, 154, 636, 2, 1);

    int list_top = 160;
    std::size_t per_page = 8;
    if (explorer_clipboard) {
        // Sleek bordered Clipboard banner [24, 164, 636, 66]
        constexpr int cy = 164, ch = 66, cmid = cy + ch / 2;
        outline(24, cy, 636, ch, 2, 1);
        canvas.fill_rect(24, cy, 8, ch, 1);
        constexpr int cancel_w = 88, paste_w = 136;
        const int cancel_x = 648 - cancel_w;
        const int paste_x = cancel_x - 8 - paste_w;
        const std::string tag = explorer_clipboard->is_move ? "Move: " : "Copy: ";
        text(ui_bold, tag + explorer_clipboard->item.name, 42, top_for_middle(ui_bold, 20, cmid),
             20, paste_x - 52, 1, false);
        button(FileExplorerPaste, explorer_clipboard->is_move ? "Move here" : "Paste here",
               paste_x, cy + 10, paste_w, 46, true, 19, true);
        button(FileExplorerClipboardCancel, "Cancel", cancel_x, cy + 10, cancel_w, 46, false, 19, false);
        list_top = 240;
        per_page = 7;
    }

    const std::size_t pages = std::max<std::size_t>(1, (explorer_items.size() + per_page - 1) / per_page);
    if (explorer_page >= pages) explorer_page = pages - 1;
    const std::size_t begin = explorer_page * per_page;
    const std::size_t end = std::min(begin + per_page, explorer_items.size());

    if (explorer_items.empty()) {
        text(ui, "This folder is empty.", 24, list_top + 36, 26, 636, 3, false);
    } else {
        const auto draw_folder_icon = [&](int ox, int oy) {
            // Back folder panel (shaded gray)
            canvas.fill_rect(ox + 2, oy + 10, 32, 33, 11);
            outline(ox + 2, oy + 10, 32, 33, 2, 1);

            // White document sheet peeking out with dog-eared top-right corner
            constexpr int dx = 10, dy = 2, dw = 30, dh = 28, fold = 8;
            canvas.fill_rect(ox + dx, oy + dy, dw, dh, 15);
            canvas.line(ox + dx, oy + dy, ox + dx + dw - fold, oy + dy, 1, 2);
            canvas.line(ox + dx, oy + dy, ox + dx, oy + dy + dh, 1, 2);
            canvas.line(ox + dx + dw, oy + dy + fold, ox + dx + dw, oy + dy + dh, 1, 2);
            // Folded corner
            canvas.line(ox + dx + dw - fold, oy + dy, ox + dx + dw, oy + dy + fold, 1, 2);
            canvas.line(ox + dx + dw - fold, oy + dy, ox + dx + dw - fold, oy + dy + fold, 1, 2);
            canvas.line(ox + dx + dw - fold, oy + dy + fold, ox + dx + dw, oy + dy + fold, 1, 2);
            // Document text lines
            canvas.fill_rect(ox + dx + 5, oy + dy + 8, 13, 2, 1);
            canvas.fill_rect(ox + dx + 5, oy + dy + 14, 19, 2, 1);
            canvas.fill_rect(ox + dx + 5, oy + dy + 20, 19, 2, 1);

            // Front folder flap (stepped tab + slight slant like reference icon)
            for (int r = 0; r <= 22; ++r) {
                const int fy = oy + 21 + r;
                const int lx = ox + 6 - (r * 3) / 22;
                const int rx = (r < 5) ? (ox + 18 + r) : (ox + 46 - ((r - 5) * 3) / 17);
                if (rx > lx) canvas.fill_rect(lx, fy, rx - lx, 1, 12);
            }
            // Crisp front flap outline
            canvas.line(ox + 6, oy + 21, ox + 18, oy + 21, 1, 2);
            canvas.line(ox + 18, oy + 21, ox + 23, oy + 26, 1, 2);
            canvas.line(ox + 23, oy + 26, ox + 46, oy + 26, 1, 2);
            canvas.line(ox + 46, oy + 26, ox + 43, oy + 43, 1, 2);
            canvas.line(ox + 3, oy + 43, ox + 43, oy + 43, 1, 2);
            canvas.line(ox + 6, oy + 21, ox + 3, oy + 43, 1, 2);
        };

        const auto draw_file_icon = [&](int ox, int oy) {
            constexpr int dx = 8, dy = 3, dw = 32, dh = 40, fold = 9;
            canvas.fill_rect(ox + dx, oy + dy, dw, dh, 15);
            canvas.line(ox + dx, oy + dy, ox + dx + dw - fold, oy + dy, 1, 2);
            canvas.line(ox + dx, oy + dy, ox + dx, oy + dy + dh, 1, 2);
            canvas.line(ox + dx, oy + dy + dh, ox + dx + dw, oy + dy + dh, 1, 2);
            canvas.line(ox + dx + dw, oy + dy + fold, ox + dx + dw, oy + dy + dh, 1, 2);
            canvas.line(ox + dx + dw - fold, oy + dy, ox + dx + dw, oy + dy + fold, 1, 2);
            canvas.line(ox + dx + dw - fold, oy + dy, ox + dx + dw - fold, oy + dy + fold, 1, 2);
            canvas.line(ox + dx + dw - fold, oy + dy + fold, ox + dx + dw, oy + dy + fold, 1, 2);
            canvas.fill_rect(ox + dx + 6, oy + dy + 13, 14, 2, 1);
            canvas.fill_rect(ox + dx + 6, oy + dy + 20, 20, 2, 1);
            canvas.fill_rect(ox + dx + 6, oy + dy + 27, 20, 2, 1);
            canvas.fill_rect(ox + dx + 6, oy + dy + 34, 12, 2, 1);
        };

        constexpr int row_h = 116;
        for (std::size_t i = begin; i < end; ++i) {
            const auto& item = explorer_items[i];
            const int y = list_top + static_cast<int>(i - begin) * row_h;
            const int mid = y + row_h / 2;
            constexpr int act_x = 588, act_w = 72;
            constexpr int text_x = 88;
            const int name_w = act_x - text_x - 16;
            if (item.is_dir) draw_folder_icon(24, mid - 23);
            else draw_file_icon(24, mid - 23);
            text(ui_bold, item.name, text_x, top_for_middle(ui_bold, 25, mid - 16), 25, name_w, 1, false);
            const std::string badge = explorer_badge(item.name, item.is_dir);
            const std::string sub = item.is_dir ? "Folder"
                : (badge + " · " + format_explorer_size(item.size));
            text(ui, sub, text_x, top_for_middle(ui, 20, mid + 18), 20, name_w, 3, false);
            hits.push_back({24, y, act_x - 28, row_h, FileExplorerRowBase + static_cast<int>(i)});

            // Crisp vector three-dots menu button (opens Rename / Copy / Move / Delete)
            outline(act_x, mid - 26, act_w, 52, 2, 1);
            for (int d = -1; d <= 1; ++d) {
                canvas.fill_rect(act_x + act_w / 2 + d * 14 - 3, mid - 3, 6, 6, 1);
            }
            hits.push_back({act_x, y + 12, act_w + 8, row_h - 24, FileExplorerDelBase + static_cast<int>(i)});

            if (i + 1 < end) canvas.fill_rect(24, y + row_h - 2, 636, 2, 9);
        }
    }

    if (explorer_delete_target) {
        hits.clear();
        constexpr int dy = 832, dh = 348;
        hits.push_back({0, 0, 684, dy, FileExplorerDeleteCancel});
        canvas.fill_rect(24, dy, 636, dh, 15);
        outline(24, dy, 636, dh, 3, 1);
        text(ui, "CONFIRM DELETE", 52, dy + 28, 18, 580, 3, false);
        text(ui_bold, explorer_delete_target->is_dir ? "Delete folder & all files inside?" : "Delete this file?",
             52, dy + 56, 28, 580, 1, false);
        text(ui, explorer_delete_target->name, 52, dy + 104, 22, 580, 3, false);
        canvas.fill_rect(52, dy + 150, 580, 2, 1);
        button(FileExplorerDeleteCancel, "Cancel", 52, dy + 236, 282, 76, false, 23, false);
        button(FileExplorerDeleteConfirm, "Delete", 350, dy + 236, 282, 76, true, 23, true);
    } else if (explorer_action_target) {
        hits.clear();
        constexpr int ay = 696, ah = 484;
        hits.push_back({0, 0, 684, ay, FileExplorerActionClose});
        canvas.fill_rect(24, ay, 636, ah, 15);
        outline(24, ay, 636, ah, 3, 1);
        const auto& t = *explorer_action_target;
        const std::string meta = t.is_dir ? "FOLDER" : (explorer_badge(t.name, false) + " · " + format_explorer_size(t.size));
        text(ui, meta, 52, ay + 28, 18, 580, 3, false);
        text(ui_bold, t.name, 52, ay + 54, 28, 580, 1, false);
        canvas.fill_rect(52, ay + 102, 580, 2, 1);

        // 2x2 action grid: Rename | Copy / Move | Delete
        constexpr int bw = 282, bh = 78, gap = 16;
        button(FileExplorerRename, "Rename", 52, ay + 126, bw, bh, false, 23, true);
        button(FileExplorerCopy, "Copy", 52 + bw + gap, ay + 126, bw, bh, false, 23, true);
        button(FileExplorerMove, "Move", 52, ay + 126 + bh + gap, bw, bh, false, 23, true);
        button(FileExplorerDeleteOpen, "Delete", 52 + bw + gap, ay + 126 + bh + gap, bw, bh, true, 23, true);

        canvas.fill_rect(52, ay + 322, 580, 1, 9);
        button(FileExplorerActionClose, "Cancel", 52, ay + 344, 580, 74, false, 22, false);
    } else {
        footer_bar(notice(), explorer_page, pages);
    }
}

void ReaderApp::Impl::explorer_commit_rename(const std::string& new_stem) {
    if (!explorer_action_target) { draw_explorer(); overlay(); return; }
    const auto item = *explorer_action_target;
    const std::string new_name = new_stem + explorer_rename_ext;
    explorer_action_target.reset();
    if (!valid_entry_name(new_name)) {
        message = "Invalid file name.";
        draw_explorer(); overlay(); return;
    }
    if (new_name == item.name) {
        draw_explorer(); overlay(); return;
    }
    const std::string parent = explorer_dir.empty() ? root : (root + "/" + explorer_dir);
    const std::string src = root + "/" + item.rel_path;
    const std::string dst = parent + "/" + new_name;
    if (path_exists(dst)) {
        message = "Name already exists: " + new_name;
        draw_explorer(); overlay(); return;
    }
    if (std::rename(src.c_str(), dst.c_str()) == 0) {
        if (explorer_clipboard && explorer_clipboard->item.rel_path == item.rel_path) {
            explorer_clipboard.reset();
        }
        message = "Renamed to " + new_name;
        library_listing_dirty = true;
        scan_explorer();
    } else {
        message = "Cannot rename item.";
    }
    draw_explorer();
    overlay();
}

void ReaderApp::Impl::explorer_commit_new_folder(const std::string& folder_name) {
    if (!valid_entry_name(folder_name)) {
        message = "Invalid folder name.";
        draw_explorer(); overlay(); return;
    }
    const std::string parent = explorer_dir.empty() ? root : (root + "/" + explorer_dir);
    const std::string dst = parent + "/" + folder_name;
    if (path_exists(dst)) {
        message = "Folder already exists.";
        draw_explorer(); overlay(); return;
    }
    if (make_dir(dst)) {
        message = "Created folder: " + folder_name;
        library_listing_dirty = true;
        scan_explorer();
    } else {
        message = "Cannot create folder.";
    }
    draw_explorer();
    overlay();
}

void ReaderApp::Impl::explorer_control(int id) {
    if (id == FileExplorerOpen) {
        explorer_dir.clear();
        explorer_page = 0;
        explorer_delete_target.reset();
        explorer_action_target.reset();
        explorer_clipboard.reset();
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
        explorer_action_target.reset();
        explorer_delete_target.reset();
        scan_explorer();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerNewFolder) {
        explorer_action_target.reset();
        explorer_delete_target.reset();
        open_entry(TextEntry::Field::NewFolder, "");
        return;
    }
    if (id == FileExplorerActionClose) {
        explorer_action_target.reset();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerRename && explorer_action_target) {
        const auto& item = *explorer_action_target;
        std::string stem = item.name;
        explorer_rename_ext.clear();
        if (!item.is_dir) {
            const auto dot = item.name.find_last_of('.');
            if (dot != std::string::npos && dot > 0) {
                stem = item.name.substr(0, dot);
                explorer_rename_ext = item.name.substr(dot);
            }
        }
        open_entry(TextEntry::Field::FileRename, stem);
        return;
    }
    if ((id == FileExplorerCopy || id == FileExplorerMove) && explorer_action_target) {
        explorer_clipboard = ExplorerClipboard{*explorer_action_target, id == FileExplorerMove};
        explorer_action_target.reset();
        message = explorer_clipboard->is_move
            ? "Navigate to target folder and tap Move here."
            : "Navigate to target folder and tap Paste here.";
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerClipboardCancel) {
        explorer_clipboard.reset();
        message.clear();
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerPaste && explorer_clipboard) {
        const auto clip = *explorer_clipboard;
        const std::string src_full = root + "/" + clip.item.rel_path;
        const std::string dst_dir_full = explorer_dir.empty() ? root : (root + "/" + explorer_dir);
        if (!path_exists(src_full)) {
            explorer_clipboard.reset();
            message = "Source no longer exists.";
            scan_explorer(); draw_explorer(); overlay(); return;
        }
        if (clip.item.is_dir && is_same_or_descendant(clip.item.rel_path, explorer_dir)) {
            message = "Cannot place a folder inside itself.";
            draw_explorer(); overlay(); return;
        }
        if (clip.is_move) {
            const std::string dst_rel = explorer_dir.empty() ? clip.item.name : (explorer_dir + "/" + clip.item.name);
            const std::string dst_full = dst_dir_full + "/" + clip.item.name;
            if (dst_rel == clip.item.rel_path) {
                explorer_clipboard.reset();
                message = "Item is already in this folder.";
                draw_explorer(); overlay(); return;
            }
            if (path_exists(dst_full)) {
                message = "Target already exists: " + clip.item.name;
                draw_explorer(); overlay(); return;
            }
            if (std::rename(src_full.c_str(), dst_full.c_str()) == 0) {
                explorer_clipboard.reset();
                message = "Moved: " + clip.item.name;
                library_listing_dirty = true;
                scan_explorer();
            } else {
                message = "Cannot move item.";
            }
        } else {
            const std::string target_name = unique_copy_name(dst_dir_full, clip.item.name, clip.item.is_dir);
            if (target_name.empty()) {
                message = "Too many copies in this folder.";
                draw_explorer(); overlay(); return;
            }
            const std::string dst_full = dst_dir_full + "/" + target_name;
            if (copy_recursive(src_full, dst_full)) {
                explorer_clipboard.reset();
                message = "Copied: " + target_name;
                library_listing_dirty = true;
                scan_explorer();
            } else {
                message = "Copy failed (check free space).";
            }
        }
        draw_explorer();
        overlay();
        return;
    }
    if (id == FileExplorerDeleteOpen && explorer_action_target) {
        explorer_delete_target = *explorer_action_target;
        explorer_action_target.reset();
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
                if (explorer_clipboard && explorer_clipboard->item.rel_path == explorer_delete_target->rel_path) {
                    explorer_clipboard.reset();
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
            explorer_action_target = explorer_items[idx];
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
            explorer_action_target.reset();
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
