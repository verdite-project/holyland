// HTTPS on Windows (port/include/port/https.hpp): WinHTTP, with the system's proxy settings
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include "port/https.hpp"

#include <cstdio>
#include <cwchar>
#include <system_error>
#include <vector>

namespace port {

namespace fs = std::filesystem;

namespace {

std::wstring widen(std::string_view text) {
    if (text.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    std::wstring out((std::size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
    return out;
}

constexpr std::size_t kMaxAnswer = 1 << 20, kMaxExchange = 8 << 20;

struct InternetHandle {
    HINTERNET handle = nullptr;
    ~InternetHandle() {
        if (handle != nullptr)
            WinHttpCloseHandle(handle);
    }
};

// A request sent and answered
struct OpenRequest {
    InternetHandle session, connection, request;
    DWORD status = 0;
};
// A GET, or a POST of `form` when it is not empty
std::string open_request(OpenRequest &get, std::string_view url, std::string_view user_agent, int timeout_ms,
                         const wchar_t *headers, const std::string &form) {
    std::wstring wide_url = widen(url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {}, path[2048] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS)
        return "not an https:// address";
    get.session.handle = WinHttpOpen(widen(user_agent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (get.session.handle == nullptr)
        return "WinHTTP did not start (" + std::to_string(GetLastError()) + ")";
    WinHttpSetTimeouts(get.session.handle, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    get.connection.handle = WinHttpConnect(get.session.handle, host, parts.nPort, 0);
    if (get.connection.handle == nullptr)
        return "cannot reach the server (" + std::to_string(GetLastError()) + ")";
    // (redirects are followed: GitHub sends a release's files to its file host)
    get.request.handle = WinHttpOpenRequest(get.connection.handle, form.empty() ? L"GET" : L"POST", path, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (get.request.handle == nullptr ||
        !WinHttpSendRequest(get.request.handle, headers, headers != nullptr ? (DWORD)-1L : 0, form.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(form.data()), (DWORD)form.size(),
                            (DWORD)form.size(), 0) ||
        !WinHttpReceiveResponse(get.request.handle, nullptr))
        return "no answer (" + std::to_string(GetLastError()) + ")";
    DWORD size = sizeof(get.status);
    if (!WinHttpQueryHeaders(get.request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &get.status, &size, WINHTTP_NO_HEADER_INDEX))
        return "no answer";
    return {};
}

// A GET answered 200
std::string open_get(OpenRequest &get, std::string_view url, std::string_view user_agent, int timeout_ms,
                     const wchar_t *headers) {
    std::string why = open_request(get, url, user_agent, timeout_ms, headers, {});
    if (why.empty() && get.status != 200)
        why = "the server answered " + std::to_string(get.status);
    return why;
}

// The answer's body, at most `most` bytes; nullopt when it is longer or breaks off
std::optional<std::string> read_body(const OpenRequest &get, std::size_t most,
                                     const std::function<bool()> &stopped = {}) {
    std::string answer;
    for (;;) {
        if (stopped && stopped())
            return std::nullopt;
        char buffer[8192];
        DWORD got = 0;
        if (!WinHttpReadData(get.request.handle, buffer, sizeof(buffer), &got))
            return std::nullopt;
        if (got == 0)
            return answer;
        if (answer.size() + got > most)
            return std::nullopt;
        answer.append(buffer, got);
    }
}

} // namespace

std::optional<std::string> https_get(std::string_view url, std::string_view user_agent, int timeout_ms,
                                 std::string_view accept) {
    OpenRequest get;
    std::wstring accept_line = accept.empty() ? std::wstring() : L"Accept: " + widen(accept);
    if (!open_get(get, url, user_agent, timeout_ms, accept.empty() ? nullptr : accept_line.c_str()).empty())
        return std::nullopt;
    return read_body(get, kMaxAnswer);
}

HttpsAnswer https_exchange(const std::string &url, const std::string &form, const std::string &user_agent,
                           int timeout_ms, const std::function<bool()> &stopped) {
    OpenRequest open;
    if (!open_request(open, url, user_agent, timeout_ms,
                      form.empty() ? nullptr : L"Content-Type: application/x-www-form-urlencoded", form).empty())
        return {};
    std::optional<std::string> body = read_body(open, kMaxExchange, stopped);
    if (!body)
        return {};
    return {(int)open.status, std::move(*body)};
}

std::string https_download(std::string_view url, const fs::path &to, std::uint64_t max_bytes,
                       std::string_view user_agent, const HttpsProgress &progress) {
    OpenRequest get;
    std::string why = open_get(get, url, user_agent, 30000, nullptr);
    if (!why.empty())
        return why;
    std::uint64_t total = 0;
    wchar_t length[32] = {};
    DWORD length_size = sizeof(length);
    if (WinHttpQueryHeaders(get.request.handle, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, length,
                            &length_size, WINHTTP_NO_HEADER_INDEX))
        total = std::wcstoull(length, nullptr, 10);
    if (total > max_bytes)
        return "the file is larger than expected";
    std::FILE *file = _wfopen(to.c_str(), L"wb");
    if (file == nullptr)
        return "cannot write " + to.u8string();
    std::uint64_t done = 0;
    std::vector<char> buffer(1 << 16);
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(get.request.handle, buffer.data(), (DWORD)buffer.size(), &got)) {
            why = "the connection broke (" + std::to_string(GetLastError()) + ")";
            break;
        }
        if (got == 0)
            break;
        if (done + got > max_bytes) {
            why = "the file is larger than expected";
            break;
        }
        if (std::fwrite(buffer.data(), 1, got, file) != got) {
            why = "cannot write " + to.u8string();
            break;
        }
        done += got;
        if (progress && !progress(done, total)) {
            why = "stopped";
            break;
        }
    }
    if (std::fclose(file) != 0 && why.empty())
        why = "cannot write " + to.u8string();
    if (why.empty() && total != 0 && done != total)
        why = "the download ended early";
    if (!why.empty()) {
        std::error_code error;
        fs::remove(to, error);
    }
    return why;
}

} // namespace port
