// FCP CORISTA - copiato da FCP PRECISION (stesso autore, AGPL-3.0-only)
#include "corista/Platform.h"

#include <cstdlib>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <dlfcn.h>
#include <mach-o/dyld.h>
#else
#include <dlfcn.h>
#include <limits.h>
#include <unistd.h>
#endif

namespace corista {
namespace platform {

#if defined(_WIN32)
static std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
static std::string narrow(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 1 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
static std::string slashes(std::string s) {
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}
std::filesystem::path fsPath(const std::string& utf8) { return std::filesystem::path(widen(utf8)); }
#else
std::filesystem::path fsPath(const std::string& utf8) { return std::filesystem::path(utf8); }
#endif

bool isFile(const std::string& utf8) {
    if (utf8.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(fsPath(utf8), ec);
}

bool makeDirs(const std::string& utf8) {
    std::error_code ec;
    std::filesystem::create_directories(fsPath(utf8), ec);
    return std::filesystem::is_directory(fsPath(utf8), ec);
}

std::string dirOf(const std::string& path) {
    size_t k = path.find_last_of("/\\");
    return k == std::string::npos ? "." : path.substr(0, k);
}

std::string exePath() {
#if defined(_WIN32)
    wchar_t buf[32768];
    DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(sizeof buf / sizeof buf[0]));
    return n ? slashes(narrow(buf)) : std::string();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    return _NSGetExecutablePath(buf, &size) == 0 ? std::string(buf) : std::string();
#else
    char buf[PATH_MAX + 1];
    ssize_t n = readlink("/proc/self/exe", buf, PATH_MAX);
    return n > 0 ? std::string(buf, size_t(n)) : std::string();
#endif
}

std::string modulePath(const void* addr) {
#if defined(_WIN32)
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)addr, &m))
        return std::string();
    wchar_t buf[32768];
    DWORD n = GetModuleFileNameW(m, buf, DWORD(sizeof buf / sizeof buf[0]));
    return n ? slashes(narrow(buf)) : std::string();
#else
    Dl_info info;
    if (dladdr(addr, &info) && info.dli_fname) return info.dli_fname;
    return std::string();
#endif
}

static std::string withLegacy(const std::string& base) { return base.empty() ? base : base + "/FCP CORISTA"; }

std::string dataDir() {
    if (const char* o = std::getenv("FCP_CORISTA_DIR")) if (*o) return o;
#if defined(_WIN32)
    const wchar_t* a = _wgetenv(L"APPDATA");
    return a && *a ? withLegacy(slashes(narrow(a))) : std::string();
#elif defined(__APPLE__)
    const char* h = std::getenv("HOME");
    return withLegacy(std::string(h ? h : "") + "/Library/Application Support");
#else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    if (x && *x) return withLegacy(std::string(x));
    const char* h = std::getenv("HOME");
    return withLegacy(std::string(h ? h : "") + "/.config");
#endif
}

}  // namespace platform
}  // namespace corista
