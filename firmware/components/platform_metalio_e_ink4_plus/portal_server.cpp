#include "pico_page/platform.h"
#include "display_network_gate.h"
#include "pico_page/store.h"
#include "upload_page_en.h"
#include "esp_random.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "ff.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

namespace pico_page::platform {
namespace {
httpd_handle_t server = nullptr;
UploadServer upload_session;
i18n::Language upload_language = i18n::Language::English;
std::string upload_token, upload_path;
std::atomic_bool resolver_running{false};
std::atomic_bool upload_stopping{true};
SemaphoreHandle_t resolver_stopped = nullptr;
std::uint32_t portal_address = 0;

struct ActivityGuard {
    ActivityGuard() {
        if (upload_session.activity) upload_session.activity(upload_session.context, true);
    }
    ~ActivityGuard() {
        if (upload_session.activity) upload_session.activity(upload_session.context, false);
    }
};

std::string header(httpd_req_t* request, const char* name, std::size_t limit) {
    const auto size = httpd_req_get_hdr_value_len(request, name);
    if (!size || size > limit) return {};
    std::string value(size + 1, '\0');
    if (httpd_req_get_hdr_value_str(request, name, value.data(), value.size()) != ESP_OK) return {};
    value.resize(size);
    return value;
}

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool url_decode(const std::string& in, std::string& out) {
    out.clear();
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '%') {
            if (i + 2 >= in.size() || hex(in[i + 1]) < 0 || hex(in[i + 2]) < 0) return false;
            c = static_cast<char>(hex(in[i + 1]) * 16 + hex(in[i + 2]));
            i += 2;
        } else if (c == '+') {
            c = ' ';
        }
        if (static_cast<unsigned char>(c) < 32 || c == 127) return false;
        out += c;
    }
    return true;
}

std::string json_escape(const std::string& value) {
    std::string out = "\"";
    for (const char c : value) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (byte < 0x20 || byte == 0x7f) {
            char escaped[7];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            out += escaped;
        } else {
            out += c;
        }
    }
    return out + '"';
}

std::string script_string(const std::string& value) {
    std::string out = "\"";
    for (const char c : value) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || c == '"' || c == '\\' || c == '<' || c == '>' || c == '&' || c == '\'' || byte == 0x7f) {
            char escaped[7];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            out += escaped;
        } else {
            out += c;
        }
    }
    return out + '"';
}

bool valid_relative_sd_path(const std::string& rel, bool allow_empty) {
    if (rel.empty()) return allow_empty;
    if (rel.size() > 240 || rel.front() == '/' || rel.back() == '/') return false;
    std::size_t start = 0;
    while (start < rel.size()) {
        const auto slash = rel.find('/', start);
        const auto len = (slash == std::string::npos ? rel.size() : slash) - start;
        if (len == 0) return false;
        const std::string seg = rel.substr(start, len);
        if (seg == "." || seg == ".." || seg.front() == '.') return false;
        for (const char c : seg) {
            const auto b = static_cast<unsigned char>(c);
            if (b < 32 || b == 127 || std::strchr("\\:*?\"<>|", c)) return false;
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

std::string full_sd_path(const std::string& rel) {
    if (rel.empty()) return upload_session.root;
    return upload_session.root + "/" + rel;
}

bool query_param(httpd_req_t* request, const char* key, std::string& out) {
    const auto qlen = httpd_req_get_url_query_len(request);
    if (qlen == 0 || qlen > 1024) return false;
    std::string q(qlen + 1, '\0');
    if (httpd_req_get_url_query_str(request, q.data(), q.size()) != ESP_OK) return false;
    std::string raw(qlen + 1, '\0');
    if (httpd_query_key_value(q.c_str(), key, raw.data(), raw.size()) != ESP_OK) return false;
    raw.resize(std::strlen(raw.c_str()));
    return url_decode(raw, out);
}

bool json_string_field(const std::string& body, const char* key, std::string& out) {
    out.clear();
    const std::string needle = std::string("\"") + key + "\"";
    auto pos = body.find(needle);
    if (pos == std::string::npos) return false;
    pos = body.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < body.size() && (body[pos] == ' ' || body[pos] == '\t' || body[pos] == '\r' || body[pos] == '\n')) ++pos;
    if (pos >= body.size() || body[pos] != '"') return false;
    ++pos;
    while (pos < body.size()) {
        const char c = body[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= body.size()) return false;
            const char e = body[pos++];
            if (e == '"' || e == '\\' || e == '/') out += e;
            else if (e == 'n') out += '\n';
            else if (e == 'r') out += '\r';
            else if (e == 't') out += '\t';
            else if (e == 'u' && pos + 4 <= body.size()) {
                int v = 0;
                for (int k = 0; k < 4; ++k) {
                    const int h = hex(body[pos + k]);
                    if (h < 0) return false;
                    v = (v << 4) | h;
                }
                pos += 4;
                if (v < 0x80) {
                    out += static_cast<char>(v);
                } else if (v < 0x800) {
                    out += static_cast<char>(0xC0 | (v >> 6));
                    out += static_cast<char>(0x80 | (v & 0x3F));
                } else {
                    out += static_cast<char>(0xE0 | (v >> 12));
                    out += static_cast<char>(0x80 | ((v >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (v & 0x3F));
                }
            } else {
                return false;
            }
        } else {
            out += c;
        }
    }
    return false;
}

esp_err_t send_json(httpd_req_t* request, const char* status, const std::string& json) {
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, json.data(), json.size());
}

bool check_token(httpd_req_t* request) {
    const auto* cancelled = upload_session.cancelled;
    if (upload_stopping.load() || (cancelled && cancelled->load())) return false;
    return !upload_token.empty() && header(request, "X-Pico-Token", 64) == upload_token;
}

bool remove_recursive(const std::string& path, int depth = 0) {
    if (depth > 16) return false;
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) return unlink(path.c_str()) == 0;
    DIR* dir = opendir(path.c_str());
    if (!dir) return false;
    std::vector<std::string> children;
    while (const auto* entry = readdir(dir)) {
        if (std::strcmp(entry->d_name, ".") == 0 || std::strcmp(entry->d_name, "..") == 0) continue;
        children.emplace_back(entry->d_name);
    }
    closedir(dir);
    for (const auto& child : children) {
        if (!remove_recursive(path + "/" + child, depth + 1)) return false;
    }
    return rmdir(path.c_str()) == 0;
}

bool copy_file_bytes(const std::string& src, const std::string& dst) {
    FILE* in = std::fopen(src.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(dst.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    std::vector<char> buf(16384);
    bool ok = true;
    for (;;) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), in);
        if (n > 0 && std::fwrite(buf.data(), 1, n, out) != n) {
            ok = false;
            break;
        }
        if (n < buf.size()) {
            if (std::ferror(in)) ok = false;
            break;
        }
    }
    if (std::fclose(out) != 0) ok = false;
    std::fclose(in);
    if (!ok) unlink(dst.c_str());
    return ok;
}

esp_err_t api_info(httpd_req_t* request) {
    if (!check_token(request)) return send_json(request, "403 Forbidden", "{\"error\":\"Session expired\"}");
    ActivityGuard activity;
    std::uint64_t total_bytes = 0, free_bytes = 0;
    FATFS* fs = nullptr;
    DWORD fre_clust = 0;
    if (f_getfree("0:", &fre_clust, &fs) == FR_OK && fs != nullptr) {
        const std::uint64_t sector_bytes = 512ULL;
        const std::uint64_t cluster_bytes = static_cast<std::uint64_t>(fs->csize) * sector_bytes;
        total_bytes = static_cast<std::uint64_t>(fs->n_fatent - 2) * cluster_bytes;
        free_bytes = static_cast<std::uint64_t>(fre_clust) * cluster_bytes;
    }
    std::string json = "{\"total_bytes\":" + std::to_string(total_bytes) +
                       ",\"free_bytes\":" + std::to_string(free_bytes) +
                       ",\"hotspot\":" + (upload_session.access_point ? "true" : "false") +
                       ",\"network\":" + json_escape(upload_session.network) + "}";
    return send_json(request, "200 OK", json);
}

esp_err_t api_files_get(httpd_req_t* request) {
    if (!check_token(request)) return send_json(request, "403 Forbidden", "{\"error\":\"Session expired\"}");
    ActivityGuard activity;
    std::string rel;
    (void)query_param(request, "path", rel);
    while (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
    while (!rel.empty() && rel.back() == '/') rel.pop_back();
    if (!valid_relative_sd_path(rel, true)) {
        return send_json(request, "400 Bad Request", "{\"error\":\"Invalid path\"}");
    }
    const std::string dir_path = full_sd_path(rel);
    DIR* dir = opendir(dir_path.c_str());
    if (!dir) {
        return send_json(request, "404 Not Found", "{\"error\":\"Directory not found\"}");
    }
    struct Entry {
        std::string name;
        bool is_dir = false;
        std::uint64_t size = 0;
    };
    std::vector<Entry> entries;
    while (const auto* ent = readdir(dir)) {
        const char* name = ent->d_name;
        if (name[0] == '.') continue;
        struct stat st{};
        const std::string child = dir_path + "/" + name;
        if (stat(child.c_str(), &st) != 0) continue;
        entries.push_back({name, S_ISDIR(st.st_mode), S_ISDIR(st.st_mode) ? 0ULL : static_cast<std::uint64_t>(st.st_size)});
        if (entries.size() >= 400) break;
    }
    closedir(dir);
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.is_dir != b.is_dir) return a.is_dir > b.is_dir;
        return a.name < b.name;
    });
    std::string json = "{\"path\":" + json_escape(rel) + ",\"entries\":[";
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i) json += ',';
        json += "{\"name\":" + json_escape(entries[i].name) +
                ",\"dir\":" + (entries[i].is_dir ? "true" : "false") +
                ",\"size\":" + std::to_string(entries[i].size) + "}";
    }
    json += "]}";
    return send_json(request, "200 OK", json);
}

esp_err_t api_files_post(httpd_req_t* request) {
    if (!check_token(request)) return send_json(request, "403 Forbidden", "{\"error\":\"Session expired\"}");
    ActivityGuard activity;
    if (request->content_len == 0 || request->content_len > 2048) {
        return send_json(request, "400 Bad Request", "{\"error\":\"Invalid request body\"}");
    }
    std::string body(request->content_len, '\0');
    std::size_t got = 0;
    while (got < body.size()) {
        const int n = httpd_req_recv(request, body.data() + got, body.size() - got);
        if (n <= 0) return send_json(request, "400 Bad Request", "{\"error\":\"Incomplete request\"}");
        got += static_cast<std::size_t>(n);
    }
    std::string action, path, target;
    if (!json_string_field(body, "action", action)) {
        return send_json(request, "400 Bad Request", "{\"error\":\"Missing action\"}");
    }
    (void)json_string_field(body, "path", path);
    (void)json_string_field(body, "target", target);
    auto trim_slashes = [](std::string& s) {
        while (!s.empty() && s.front() == '/') s.erase(s.begin());
        while (!s.empty() && s.back() == '/') s.pop_back();
    };
    trim_slashes(path);
    trim_slashes(target);

    if (action == "mkdir") {
        if (!valid_relative_sd_path(target, false)) {
            return send_json(request, "400 Bad Request", "{\"error\":\"Invalid folder name\"}");
        }
        const std::string full = full_sd_path(target);
        if (mkdir(full.c_str(), 0755) != 0) {
            return send_json(request, "409 Conflict", "{\"error\":\"Could not create folder (may already exist)\"}");
        }
        return send_json(request, "200 OK", "{\"ok\":true}");
    }
    if (action == "delete") {
        if (!valid_relative_sd_path(path, false)) {
            return send_json(request, "400 Bad Request", "{\"error\":\"Invalid path\"}");
        }
        if (!remove_recursive(full_sd_path(path))) {
            return send_json(request, "500 Internal Server Error", "{\"error\":\"Delete failed\"}");
        }
        return send_json(request, "200 OK", "{\"ok\":true}");
    }
    if (action == "rename") {
        if (!valid_relative_sd_path(path, false) || !valid_relative_sd_path(target, false)) {
            return send_json(request, "400 Bad Request", "{\"error\":\"Invalid path\"}");
        }
        struct stat dst_st{};
        const std::string dst = full_sd_path(target);
        if (stat(dst.c_str(), &dst_st) == 0) {
            return send_json(request, "409 Conflict", "{\"error\":\"Target already exists\"}");
        }
        if (rename(full_sd_path(path).c_str(), dst.c_str()) != 0) {
            return send_json(request, "500 Internal Server Error", "{\"error\":\"Rename failed\"}");
        }
        return send_json(request, "200 OK", "{\"ok\":true}");
    }
    if (action == "copy") {
        if (!valid_relative_sd_path(path, false) || !valid_relative_sd_path(target, false)) {
            return send_json(request, "400 Bad Request", "{\"error\":\"Invalid path\"}");
        }
        struct stat src_st{}, dst_st{};
        const std::string src = full_sd_path(path);
        const std::string dst = full_sd_path(target);
        if (stat(src.c_str(), &src_st) != 0 || S_ISDIR(src_st.st_mode)) {
            return send_json(request, "400 Bad Request", "{\"error\":\"Only files can be copied\"}");
        }
        if (stat(dst.c_str(), &dst_st) == 0) {
            return send_json(request, "409 Conflict", "{\"error\":\"Target already exists\"}");
        }
        if (!copy_file_bytes(src, dst)) {
            return send_json(request, "500 Internal Server Error", "{\"error\":\"Copy failed\"}");
        }
        return send_json(request, "200 OK", "{\"ok\":true}");
    }
    return send_json(request, "400 Bad Request", "{\"error\":\"Unsupported action\"}");
}

esp_err_t api_download(httpd_req_t* request) {
    const auto* cancelled = upload_session.cancelled;
    if (upload_stopping.load() || (cancelled && cancelled->load())) {
        return send_json(request, "503 Service Unavailable", "{\"error\":\"Transfer closed\"}");
    }
    std::string tok;
    if (!check_token(request) && !(query_param(request, "token", tok) && tok == upload_token)) {
        return send_json(request, "403 Forbidden", "{\"error\":\"Session expired\"}");
    }
    ActivityGuard activity;
    std::string rel;
    if (!query_param(request, "path", rel)) {
        return send_json(request, "400 Bad Request", "{\"error\":\"Missing path\"}");
    }
    while (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
    if (!valid_relative_sd_path(rel, false)) {
        return send_json(request, "400 Bad Request", "{\"error\":\"Invalid path\"}");
    }
    const std::string full = full_sd_path(rel);
    struct stat st{};
    if (stat(full.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) {
        return send_json(request, "404 Not Found", "{\"error\":\"File not found\"}");
    }
    FILE* f = std::fopen(full.c_str(), "rb");
    if (!f) return send_json(request, "500 Internal Server Error", "{\"error\":\"Cannot open file\"}");
    const auto slash = rel.find_last_of('/');
    const std::string base = slash == std::string::npos ? rel : rel.substr(slash + 1);
    const std::string disp = "attachment; filename=\"" + base + "\"";
    httpd_resp_set_type(request, "application/octet-stream");
    httpd_resp_set_hdr(request, "Content-Disposition", disp.c_str());
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    std::vector<char> buf(16384);
    esp_err_t res = ESP_OK;
    for (;;) {
        if (upload_stopping.load() || (cancelled && cancelled->load())) {
            res = ESP_FAIL;
            break;
        }
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), f);
        if (n > 0) {
            res = httpd_resp_send_chunk(request, buf.data(), static_cast<ssize_t>(n));
            if (res != ESP_OK) break;
        }
        if (n < buf.size()) break;
    }
    std::fclose(f);
    if (res == ESP_OK) res = httpd_resp_send_chunk(request, nullptr, 0);
    return res;
}

struct Refusal {
    const char* status;
    const char* message;
};
constexpr Refusal session_ended{"403 Forbidden", "Session expired. Please reopen Wi-Fi transfer on the device."};
constexpr Refusal bad_name{"400 Bad Request", "Invalid or overly long filename."};
constexpr Refusal bad_characters{"400 Bad Request", "Filename contains unsupported characters."};
constexpr Refusal bad_type{"415 Unsupported Media Type", "Only EPUB, TXT, TTF, OTF, PNG, and JPEG files are supported in quick upload."};
constexpr Refusal bad_checksum{"400 Bad Request", "Invalid file checksum."};
constexpr Refusal exists{"409 Conflict", "A file with the same name already exists."};
constexpr Refusal images_full{"409 Conflict", "LockScreens already has 256 images. Please remove some first."};
constexpr Refusal images_unreadable{"500 Internal Server Error", "Cannot read LockScreens folder."};
constexpr Refusal not_prepared{"500 Internal Server Error", "Cannot prepare upload on SD card."};
constexpr Refusal cleanup_failed{"500 Internal Server Error", "Failed to clean up temporary file."};
constexpr Refusal closed{"503 Service Unavailable", "Transfer session has ended."};
constexpr Refusal interrupted{"500 Internal Server Error", "Upload interrupted or timed out."};
constexpr Refusal write_failed{"507 Insufficient Storage", "Write failed. Please check SD card free space."};
constexpr Refusal commit_failed{"500 Internal Server Error", "Failed to save or verify uploaded file."};

struct Kind {
    const char* extension;
    const char* directory;
    std::uint64_t limit;
    Refusal too_large;
};
constexpr Refusal book_size{"413 Payload Too Large", "File size must be between 1 byte and 64 MiB."};
constexpr Refusal font_size{"413 Payload Too Large", "Font size must be between 1 byte and 32 MiB."};
constexpr Refusal image_size{"413 Payload Too Large", "Lock screen image size must be between 1 byte and 2 MiB."};
constexpr Kind kinds[] = {
    {".epub", "Books/", 64U * 1024 * 1024, book_size},
    {".txt", "Books/", 64U * 1024 * 1024, book_size},
    {".ttf", "Fonts/", 32U * 1024 * 1024, font_size},
    {".otf", "Fonts/", 32U * 1024 * 1024, font_size},
    {".png", "LockScreens/", 2U * 1024 * 1024, image_size},
    {".jpg", "LockScreens/", 2U * 1024 * 1024, image_size},
    {".jpeg", "LockScreens/", 2U * 1024 * 1024, image_size},
};

esp_err_t upload_to_dir(httpd_req_t* request, const std::string& rel_dir, const std::string& name, bool overwrite) {
    const auto* cancelled = upload_session.cancelled;
    auto fail = [&](Refusal refusal) {
        httpd_resp_set_status(request, refusal.status);
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        httpd_resp_set_hdr(request, "Connection", "close");
        httpd_resp_send(request, refusal.message, HTTPD_RESP_USE_STRLEN);
        return ESP_FAIL;
    };
    if (!valid_relative_sd_path(rel_dir, true)) return fail(bad_name);
    const std::string target_rel = rel_dir.empty() ? name : (rel_dir + "/" + name);
    if (!valid_relative_sd_path(target_rel, false)) return fail(bad_name);
    const std::uint64_t size = request->content_len;
    if (!size || size > 64ULL * 1024 * 1024) return fail(book_size);

    const std::string final_path = full_sd_path(target_rel);
    struct stat st{};
    if (!overwrite && stat(final_path.c_str(), &st) == 0) return fail(exists);

    const std::string tmp_path = final_path + ".part";
    unlink(tmp_path.c_str());
    FILE* out = std::fopen(tmp_path.c_str(), "wb");
    if (!out) return fail(not_prepared);

    std::vector<char> block(16384);
    std::uint64_t received = 0;
    int timeouts = 0;
    while (received < size) {
        while (!presentation_gate.try_network()) {
            if (cancelled && cancelled->load()) {
                std::fclose(out);
                unlink(tmp_path.c_str());
                return fail(closed);
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (cancelled && cancelled->load()) {
            presentation_gate.finish_network();
            std::fclose(out);
            unlink(tmp_path.c_str());
            return fail(closed);
        }
        const int count = httpd_req_recv(request, block.data(),
            static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), size - received)));
        presentation_gate.finish_network();
        if (count == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= 3) continue;
        if (count <= 0) {
            std::fclose(out);
            unlink(tmp_path.c_str());
            return fail(interrupted);
        }
        timeouts = 0;
        if (std::fwrite(block.data(), 1, static_cast<std::size_t>(count), out) != static_cast<std::size_t>(count)) {
            std::fclose(out);
            unlink(tmp_path.c_str());
            return fail(write_failed);
        }
        received += static_cast<std::uint64_t>(count);
    }
    if (std::fclose(out) != 0) {
        unlink(tmp_path.c_str());
        return fail(write_failed);
    }
    if (overwrite) unlink(final_path.c_str());
    if (rename(tmp_path.c_str(), final_path.c_str()) != 0) {
        unlink(tmp_path.c_str());
        return fail(commit_failed);
    }
    if (upload_session.saved) upload_session.saved(upload_session.context, name);
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_send(request, "Saved", HTTPD_RESP_USE_STRLEN);
}

esp_err_t upload(httpd_req_t* request) {
    std::optional<ActivityGuard> activity;
    std::unique_ptr<FileImport> transaction;
    auto fail = [&](Refusal refusal) {
        std::string cleanup_error;
        if (transaction && transaction->cancel(cleanup_error) != StoreStatus::Ok) {
            ESP_LOGW("pico_upload", "Cleanup failed: %s", cleanup_error.c_str());
            refusal = {"500 Internal Server Error", "Upload failed and temporary file cleanup failed."};
        }
        ESP_LOGW("pico_upload", "Rejected: %s %s", refusal.status, refusal.message);
        httpd_resp_set_status(request, refusal.status);
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        httpd_resp_set_hdr(request, "Connection", "close");
        httpd_resp_send(request, refusal.message, HTTPD_RESP_USE_STRLEN);
        return ESP_FAIL;
    };
    const auto* cancelled = upload_session.cancelled;
    if (upload_stopping.load() || (cancelled && cancelled->load())) return fail(closed);
    if (!check_token(request)) return fail(session_ended);
    activity.emplace();

    const auto encoded = header(request, "X-Pico-Name", 720);
    std::string name;
    if (!url_decode(encoded, name)) return fail(bad_name);
    for (const char c : name) {
        if (std::strchr("/\\:*?\"<>|", c)) return fail(bad_characters);
    }
    if (name.empty() || name.size() > 240 || name.front() == '.' || name.back() == ' ') {
        return fail(bad_name);
    }

    // Direct upload to an arbitrary SD folder (File Manager "Upload to current folder")
    const auto dir_hdr = header(request, "X-Pico-Dir", 512);
    if (!dir_hdr.empty()) {
        std::string rel_dir;
        if (!url_decode(dir_hdr, rel_dir)) return fail(bad_name);
        while (!rel_dir.empty() && rel_dir.front() == '/') rel_dir.erase(rel_dir.begin());
        while (!rel_dir.empty() && rel_dir.back() == '/') rel_dir.pop_back();
        const bool overwrite = header(request, "X-Pico-Overwrite", 8) == "1";
        return upload_to_dir(request, rel_dir, name, overwrite);
    }

    if (name.size() < 5) return fail(bad_name);
    const auto dot = name.rfind('.');
    if (dot == std::string::npos) return fail(bad_type);
    auto extension = name.substr(dot);
    for (auto& c : extension) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    const auto kind = std::find_if(std::begin(kinds), std::end(kinds), [&](const Kind& k) { return extension == k.extension; });
    if (kind == std::end(kinds)) return fail(bad_type);

    const auto checksum = header(request, "X-Pico-CRC", 8);
    if (checksum.empty()) return fail(bad_checksum);
    std::uint32_t crc = 0;
    for (const auto c : checksum) {
        if (hex(c) < 0) return fail(bad_checksum);
        crc = crc * 16 + hex(c);
    }
    const bool checking = std::strcmp(request->uri, "/check") == 0;
    std::uint64_t size = request->content_len;
    if (checking) {
        const auto value = header(request, "X-Pico-Size", 10);
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), size);
        if (request->content_len || parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
            return fail(kind->too_large);
    }
    if (!size || size > kind->limit) return fail(kind->too_large);

    std::string error;
    const FileStore store(upload_session.root);
    const bool is_lockscreen = std::strcmp(kind->directory, "LockScreens/") == 0;
    if (is_lockscreen) {
        std::vector<std::string> images;
        const auto listed = store.lock_screen_files(images, [cancelled] { return cancelled && cancelled->load(); });
        if (cancelled && cancelled->load()) return fail(closed);
        if (listed == StoreStatus::Invalid || images.size() >= 256) return fail(images_full);
        if (listed != StoreStatus::Ok && listed != StoreStatus::Missing) return fail(images_unreadable);
    }
    transaction = store.begin_import(kind->directory + name, size, crc, error);
    if (!transaction) {
        ESP_LOGW("pico_upload", "Prepare failed: %s", error.c_str());
        return fail(error == "destination_exists_or_unsafe" ? exists : not_prepared);
    }
    if (checking) {
        if (transaction->cancel(error) != StoreStatus::Ok) return fail(cleanup_failed);
        transaction.reset();
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        return httpd_resp_send(request, "OK", HTTPD_RESP_USE_STRLEN);
    }

    ESP_LOGI("pico_upload", "Receiving bytes=%u", static_cast<unsigned>(size));
    std::vector<char> block(16384);
    int timeouts = 0;
    while (transaction->received() < request->content_len) {
        while (!presentation_gate.try_network()) {
            if (cancelled && cancelled->load()) return fail(closed);
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (cancelled && cancelled->load()) {
            presentation_gate.finish_network();
            return fail(closed);
        }
        const auto count = httpd_req_recv(request, block.data(),
            std::min<std::size_t>(block.size(), request->content_len - transaction->received()));
        presentation_gate.finish_network();
        if (count == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= 3) continue;
        if (count <= 0) return fail(interrupted);
        timeouts = 0;
        if (transaction->append(transaction->received(), block.data(), count, error) != StoreStatus::Ok)
            return fail(write_failed);
    }
    if (cancelled && cancelled->load()) return fail(closed);
    if (transaction->finish(error) != StoreStatus::Ok) {
        ESP_LOGW("pico_upload", "Commit failed: %s", error.c_str());
        return fail(commit_failed);
    }
    // If uploaded from the 684x1216 Wallpaper Cropper with X-Pico-Wallpaper: 1,
    // immediately activate this image as the custom lock screen.
    if (is_lockscreen && header(request, "X-Pico-Wallpaper", 8) == "1") {
        const auto snap = store.settings_snapshot();
        auto values = snap.config.settings;
        values.sleep_screen = "custom";
        values.sleep_image = name;
        std::string cfg_err;
        (void)store.apply_settings(snap, values, false, cfg_err);
    }
    if (upload_session.saved) upload_session.saved(upload_session.context, name);
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_send(request, "Saved", HTTPD_RESP_USE_STRLEN);
}

esp_err_t transfer_page(httpd_req_t* request) {
    auto page = std::string(upload_page_en);
    const auto pos = page.find("<script>");
    if (pos != std::string::npos) {
        page.insert(pos + 8,
                    "const token='" + upload_token + "',route={hotspot:" +
                        (upload_session.access_point ? "true" : "false") +
                        ",network:" + script_string(upload_session.network) + "};");
    }
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "X-Frame-Options", "DENY");
    return httpd_resp_send(request, page.data(), page.size());
}

esp_err_t redirect_home(httpd_req_t* request, httpd_err_code_t) {
    httpd_resp_set_status(request, "303 See Other");
    httpd_resp_set_hdr(request, "Location", upload_session.access_point ? "http://192.168.4.1/" : "/");
    return httpd_resp_send(request, "Meta Page", HTTPD_RESP_USE_STRLEN);
}

void resolver(void*) {
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(53);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    timeval timeout{0, 500000};
    if (sock >= 0 && bind(sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == 0 &&
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0) {
        constexpr int header_len = 12, answer = 16;
        std::uint8_t packet[512 + answer];
        while (resolver_running.load()) {
            sockaddr_in peer{};
            socklen_t peer_size = sizeof(peer);
            const int size = recvfrom(sock, packet, 512, 0, reinterpret_cast<sockaddr*>(&peer), &peer_size);
            if (size < header_len + 5 || (packet[2] & 0xf8) || !(packet[4] | packet[5])) continue;
            int end = header_len;
            while (end < size && packet[end] && packet[end] < 64) end += packet[end] + 1;
            if (end + 5 > size || packet[end]) continue;
            const bool address_query = packet[end + 1] == 0 && packet[end + 2] == 1;
            end += 5;
            packet[2] |= 0x80;
            packet[3] = 0x80;
            const std::uint8_t counts[] = {0, 1, 0, static_cast<std::uint8_t>(address_query), 0, 0, 0, 0};
            std::memcpy(packet + 4, counts, sizeof(counts));
            if (address_query) {
                const std::uint8_t record[] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4};
                std::memcpy(packet + end, record, sizeof(record));
                std::memcpy(packet + end + sizeof(record), &portal_address, 4);
                end += answer;
            }
            sendto(sock, packet, end, 0, reinterpret_cast<sockaddr*>(&peer), peer_size);
        }
    } else {
        ESP_LOGW("pico_portal", "Name service unavailable: errno %d", errno);
    }
    if (sock >= 0) close(sock);
    xSemaphoreGive(resolver_stopped);
    vTaskDelete(nullptr);
}

bool start_server(const std::vector<httpd_uri_t>& handlers, httpd_err_handler_func_t missing, bool access_point,
                  std::string& error) {
    esp_log_level_set("httpd_uri", ESP_LOG_ERROR);
    esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
    esp_log_level_set("httpd_parse", ESP_LOG_ERROR);
    httpd_config_t configuration = HTTPD_DEFAULT_CONFIG();
    configuration.stack_size = 10240;
    configuration.max_open_sockets = 4;
    configuration.max_uri_handlers = 10;
    configuration.lru_purge_enable = true;
    configuration.recv_wait_timeout = 8;
    auto result = httpd_start(&server, &configuration);
    for (std::size_t i = 0; result == ESP_OK && i < handlers.size(); ++i)
        result = httpd_register_uri_handler(server, &handlers[i]);
    if (result == ESP_OK) result = httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, missing);
    if (result != ESP_OK) {
        stop_portal_server();
        error = std::string("Transfer server: ") + esp_err_to_name(result);
        return false;
    }
    error.clear();
    if (!access_point) return true;
    esp_netif_ip_info_t address{};
    auto* access = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (access && esp_netif_get_ip_info(access, &address) == ESP_OK &&
        (resolver_stopped = xSemaphoreCreateBinary())) {
        portal_address = address.ip.addr;
        resolver_running.store(true);
        if (xTaskCreate(resolver, "pico_portal_dns", 4096, nullptr, 3, nullptr) != pdPASS) {
            resolver_running.store(false);
            vSemaphoreDelete(resolver_stopped);
            resolver_stopped = nullptr;
        }
    }
    return true;
}
}

bool start_upload_server(const UploadServer& session, std::string& error) {
    stop_portal_server();
    upload_session = session;
    upload_language = FileStore(session.root).load_settings().settings.language;
    upload_token.clear();
    for (int i = 0; i < 4; ++i) {
        char part[9];
        std::snprintf(part, sizeof(part), "%08lx", static_cast<unsigned long>(esp_random()));
        upload_token += part;
    }
    const bool access_point = session.access_point;
    upload_path = session.code.empty() ? "/" : ("/" + session.code);

    httpd_uri_t page{}, save{}, check{}, info{}, files_get{}, files_post{}, download{};
    page.uri = upload_path.c_str();
    page.method = HTTP_GET;
    page.handler = transfer_page;

    save.uri = "/upload";
    save.method = HTTP_POST;
    save.handler = upload;

    check.uri = "/check";
    check.method = HTTP_POST;
    check.handler = upload;

    info.uri = "/api/info";
    info.method = HTTP_GET;
    info.handler = api_info;

    files_get.uri = "/api/files";
    files_get.method = HTTP_GET;
    files_get.handler = api_files_get;

    files_post.uri = "/api/files";
    files_post.method = HTTP_POST;
    files_post.handler = api_files_post;

    download.uri = "/api/download";
    download.method = HTTP_GET;
    download.handler = api_download;

    upload_stopping.store(false);
    return start_server({page, save, check, info, files_get, files_post, download},
                        redirect_home, access_point, error);
}

void stop_portal_server() {
    upload_stopping.store(true);
    if (resolver_stopped) {
        resolver_running.store(false);
        xSemaphoreTake(resolver_stopped, portMAX_DELAY);
        vSemaphoreDelete(resolver_stopped);
        resolver_stopped = nullptr;
    }
    bool reported = false;
    while (server) {
        const auto result = httpd_stop(server);
        if (result == ESP_OK) {
            server = nullptr;
            break;
        }
        if (!reported) ESP_LOGE("pico_portal", "Server stop failed, retrying: %s", esp_err_to_name(result));
        reported = true;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    upload_session = {};
    upload_token.clear();
    upload_path.clear();
}

}
