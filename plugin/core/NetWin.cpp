// FCP CORISTA (dal codice di FCP PRECISION) - HTTPS con WinHTTP (Windows), per la registrazione dell'email e la finestra del plugin.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <string>
#include <vector>

#include "Account.h"
#include "Http.h"

namespace corista {
namespace net {

static std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}

bool request(const char* method, const std::string& url, const std::string& body, double timeoutSec, std::string& reply,
             int* status) {
    const std::wstring u = widen(url);
    URL_COMPONENTS c = {};
    c.dwStructSize = sizeof c;
    wchar_t host[256] = {0}, path[4096] = {0};
    c.lpszHostName = host;
    c.dwHostNameLength = DWORD(sizeof host / sizeof host[0]);
    c.lpszUrlPath = path;
    c.dwUrlPathLength = DWORD(sizeof path / sizeof path[0]);
    wchar_t extra[4096] = {0};
    c.lpszExtraInfo = extra;
    c.dwExtraInfoLength = DWORD(sizeof extra / sizeof extra[0]);
    if (!WinHttpCrackUrl(u.c_str(), 0, 0, &c)) return false;
    if (c.nScheme != INTERNET_SCHEME_HTTPS && c.nScheme != INTERNET_SCHEME_HTTP) return false;
    const std::wstring target = std::wstring(path) + extra;

    HINTERNET s = WinHttpOpen(L"FCP CORISTA", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"FCP CORISTA", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    const int ms = int(timeoutSec * 1000);
    WinHttpSetTimeouts(s, ms, ms, ms, ms);
    bool ok = false;
    HINTERNET con = WinHttpConnect(s, host, c.nPort, 0);
    HINTERNET rq = con ? WinHttpOpenRequest(con, widen(method).c_str(), target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                       : nullptr;
    if (rq) {
        const bool post = std::string(method) == "POST";
        const wchar_t* hdr = post ? L"Content-Type: text/plain;charset=utf-8\r\n" : WINHTTP_NO_ADDITIONAL_HEADERS;
        if (WinHttpSendRequest(rq, hdr, post ? DWORD(-1L) : 0, post ? (LPVOID)body.data() : WINHTTP_NO_REQUEST_DATA,
                               post ? DWORD(body.size()) : 0, post ? DWORD(body.size()) : 0, 0) &&
            WinHttpReceiveResponse(rq, nullptr)) {
            DWORD code = 0, sz = sizeof code;
            WinHttpQueryHeaders(rq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code,
                                &sz, WINHTTP_NO_HEADER_INDEX);
            if (status) *status = int(code);
            reply.clear();
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(rq, &avail)) break;
                if (avail == 0) { ok = true; break; }
                std::vector<char> buf(avail);
                DWORD got = 0;
                if (!WinHttpReadData(rq, buf.data(), avail, &got)) break;
                reply.append(buf.data(), got);
                if (reply.size() > (8u << 20)) break;  // risposte piccole: massimo 8 MB
            }
        }
        WinHttpCloseHandle(rq);
    }
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(s);
    return ok;
}

}  // namespace net
}  // namespace corista

// impostato al caricamento del plugin, prima di qualsiasi istanza
namespace {
struct InstallTransport {
    InstallTransport() {
        corista::account::setTransport([](const std::string& url, const std::string& body, double t, std::string& reply) {
            int code = 0;
            return corista::net::request("POST", url, body, t, reply, &code) && code >= 200 && code < 400;
        });
    }
};
InstallTransport gInstallTransport;
}  // namespace
#endif
