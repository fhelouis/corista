// FCP CORISTA - cartella del progetto della DAW (vedi ProjectDir.h): la parte uguale su tutti i sistemi.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "ProjectDir.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <system_error>

#include "corista/Platform.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace corista {
namespace project {
namespace fs = std::filesystem;

namespace {
std::string lower(std::string s) { for (char& c : s) c = char(std::tolower((unsigned char)c)); return s; }
std::string u8(const fs::path& p) {
    std::string s = p.u8string();
#if defined(_WIN32)
    for (char& c : s) if (c == '\\') c = '/';
#endif
    return s;
}
bool isDir(const fs::path& p) { std::error_code ec; return fs::is_directory(p, ec); }
bool isReg(const fs::path& p) { std::error_code ec; return fs::is_regular_file(p, ec); }
std::string trim(std::string s) {
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    return s.substr(i);
}
std::string home() {
#if defined(_WIN32)
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    return h ? h : "";
}
std::string appData() {
#if defined(_WIN32)
    const char* a = std::getenv("APPDATA");
    return a ? a : "";
#elif defined(__APPLE__)
    return home() + "/Library/Application Support";
#else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    return x && *x ? std::string(x) : home() + "/.config";
#endif
}

// estensioni dei file di progetto (minuscole, senza punto)
const std::set<std::string> kExt = {"rpp", "als", "cpr", "song", "bwproject", "flp", "ptx", "npr", "dawproject", "logicx"};
std::string extOf(const fs::path& p) { std::string e = lower(u8(p.extension())); return e.empty() ? e : e.substr(1); }
std::string dawOfExt(const std::string& e) {
    return e == "rpp" ? "reaper" : e == "als" ? "live" : e == "logicx" ? "logic" : e == "cpr" ? "cubase" : e == "song" ? "studioone" : e == "bwproject" ? "bitwig" : e == "flp" ? "fl" : "altro";
}
bool isProjectFile(const fs::path& p) {
    const std::string e = extOf(p);
    if (!kExt.count(e)) return false;
    if (e == "logicx") return isDir(p) || isReg(p);
    if (!isReg(p)) return false;
    const std::string parent = lower(u8(p.parent_path().filename()));
    return parent != "backup" && parent != "backups" && parent != "auto-saves" && parent != "autosaves";  // copie di Live, Cubase, Bitwig
}
// file di sistema e librerie: non dicono niente sul progetto
bool skipPath(const std::string& p) {
    static const char* pre[] = {"/System/", "/Library/", "/Applications/", "/usr/", "/private/", "/dev/", "/var/", "/opt/", "/bin/", "/sbin/", "/Volumes/Macintosh HD/System/"};
    for (const char* s : pre) if (p.compare(0, std::strlen(s), s) == 0) return true;
    const std::string h = home();
    if (!h.empty() && (p.compare(0, h.size() + 9, h + "/Library/") == 0 || p.compare(0, h.size() + 7, h + "/.Trash") == 0)) return true;
    return p.find("/Ableton/User Library/") != std::string::npos || p.find("/Ableton/Factory Packs/") != std::string::npos || p.find(".app/Contents/") != std::string::npos;
}

// nome del progetto dal titolo della finestra della DAW; unsaved: progetto nuovo, non ancora salvato
struct Title { std::string name, folder; bool unsaved = false, known = false; };
std::string stripMarks(std::string s) {
    s = trim(s);
    while (!s.empty() && (s[0] == '*' || s[0] == '\xE2')) {  // "*" e "•" (E2 80 A2) dei documenti modificati
        if (s[0] == '*') s.erase(0, 1);
        else if (s.compare(0, 3, "\xE2\x80\xA2") == 0) s.erase(0, 3);
        else break;
        s = trim(s);
    }
    // in fondo, in qualunque ordine: "[modified]", "*", e "[proj 3/3]" di REAPER con piu' schede aperte
    for (bool again = true; again;) {
        again = false;
        s = trim(s);
        for (const char* t : {" [modified]", " [modificato]", " *"}) { const size_t n = std::strlen(t); if (s.size() > n && s.compare(s.size() - n, n, t) == 0) { s.erase(s.size() - n); again = true; } }
        const size_t b = s.rfind(" [proj ");
        if (b != std::string::npos && b > 0 && s.back() == ']' && s.find(']', b) == s.size() - 1) { s.erase(b); again = true; }
    }
    return trim(s);
}
Title parseTitle(const std::string& daw, const std::string& title) {
    Title t;
    if (title.empty()) return t;
    if (daw == "reaper") {  // "Canzone - REAPER v7.47 - Registered to ...", "[Unsaved project] - REAPER v7.47"
        const size_t k = title.find(" - REAPER");
        if (k == std::string::npos) return t;
        std::string n = stripMarks(title.substr(0, k));
        if (n.size() > 2 && n[0] == '[' && n.find(']') == n.size() - 1) { t.unsaved = true; t.known = true; return t; }
        if (lower(n).size() > 4 && lower(n).compare(n.size() - 4, 4, ".rpp") == 0) n.erase(n.size() - 4);
        const size_t sub = n.rfind("] ");  // "[Subproject] Canzone"
        if (!n.empty() && n[0] == '[' && sub != std::string::npos) n = n.substr(sub + 2);
        const size_t sl = n.find_last_of("/\\");  // titolo col percorso completo (opzione di REAPER)
        if (sl != std::string::npos) { t.folder = n.substr(0, sl); n = n.substr(sl + 1); }
        t.name = trim(n);
        t.known = !t.name.empty();
    } else if (daw == "live") {  // Live 12 sul Mac: solo "Canzone"; prima "Canzone [Canzone Project] - Ableton Live 12 Suite"
        const size_t k = title.find(" - Ableton Live");
        std::string n = stripMarks(k == std::string::npos ? title : title.substr(0, k));
        if (lower(n) == "ableton live" || lower(n).compare(0, 13, "ableton live ") == 0) return t;  // finestra senza Set
        const size_t b = n.rfind(" [");
        if (b != std::string::npos && n.back() == ']') { t.folder = n.substr(b + 2, n.size() - b - 3); n = n.substr(0, b); }
        t.name = trim(n);
        if (t.folder.empty() && (lower(t.name) == "untitled" || lower(t.name) == "senza titolo")) t.unsaved = true;
        t.known = !t.name.empty();
    }
    return t;
}
bool matches(const Title& t, const fs::path& file) {
    std::string stem = u8(file.stem());
    if (lower(stem) != lower(t.name)) return false;
    if (!t.folder.empty()) {
        const std::string par = u8(file.parent_path().filename()), full = u8(file.parent_path());
        if (lower(par) != lower(t.folder) && lower(full) != lower(t.folder)) return false;
    }
    return true;
}

// progetti vicini ai file aperti: risalendo le cartelle si trova il file del progetto
std::map<std::string, int> fromOpenFiles(const std::vector<std::string>& files) {
    std::map<std::string, int> score;
    std::map<std::string, std::vector<std::string>> listed;  // cartella -> progetti che contiene
    for (const std::string& f : files) {
        if (f.empty() || f[0] != '/' || skipPath(f)) continue;
        fs::path p = fs::u8path(f).parent_path();
        std::set<std::string> seen;
        for (int up = 0; up < 8 && !p.empty() && p != p.root_path(); ++up, p = p.parent_path()) {
            const std::string d = u8(p);
            if (d == home()) break;
            if (lower(extOf(p)) == "logicx") { if (seen.insert(d).second) ++score[d]; break; }
            auto it = listed.find(d);
            if (it == listed.end()) {
                std::vector<std::string> v;
                std::error_code ec;
                for (fs::directory_iterator di(p, fs::directory_options::skip_permission_denied, ec), e; !ec && di != e; di.increment(ec))
                    if (isProjectFile(di->path())) v.push_back(u8(di->path()));
                it = listed.emplace(d, std::move(v)).first;
            }
            if (!it->second.empty()) { for (const std::string& q : it->second) if (seen.insert(q).second) ++score[q]; break; }
        }
    }
    return score;
}

std::vector<std::string> readLines(const std::string& path, size_t tailBytes = 0) {
    std::vector<std::string> v;
    std::ifstream in(platform::fsPath(path), std::ios::binary);
    if (!in) return v;
    if (tailBytes) {
        in.seekg(0, std::ios::end);
        const std::streamoff n = in.tellg();
        if (n > std::streamoff(tailBytes)) in.seekg(n - std::streamoff(tailBytes)); else in.seekg(0);
    }
    std::string l;
    while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); }
    return v;
}
// progetti recenti di REAPER (reaper.ini): il piu' recente prima
std::vector<std::string> reaperRecent() {
    std::vector<std::string> v;
    std::string last;
    std::map<int, std::string> rec;
    bool inRecent = false;
    for (const std::string& l : readLines(appData() + "/REAPER/reaper.ini")) {
        if (!l.empty() && l[0] == '[') { inRecent = lower(l) == "[recent]"; continue; }
        const size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = lower(l.substr(0, eq)), val = l.substr(eq + 1);
        if (k == "lastproject") last = val;
        else if (inRecent && k.compare(0, 6, "recent") == 0) rec[std::atoi(k.c_str() + 6)] = val;
    }
    for (auto& kv : rec) v.push_back(kv.second);
    if (!last.empty()) v.push_back(last);
    return v;
}
// set di Live aperti di recente: righe "Loading document" del registro (le ultime prima) e Preferences.cfg
std::vector<std::string> liveRecent() {
    std::vector<std::string> v;
#if defined(_WIN32)
    const std::string base = appData() + "/Ableton/Live " + hostVersion() + "/Preferences";
#else
    const std::string base = home() + "/Library/Preferences/Ableton/Live " + hostVersion();
#endif
    if (hostVersion().empty()) return v;
    const auto lines = readLines(base + "/Log.txt", 2 << 20);
    for (size_t i = lines.size(); i-- > 0;) {
        const size_t k = lines[i].find("Loading document \"");
        if (k == std::string::npos) continue;
        const size_t a = k + 18, b = lines[i].rfind('"');
        if (b > a) v.push_back(lines[i].substr(a, b - a));
    }
    // Preferences.cfg: percorsi in UTF-16
    std::ifstream in(platform::fsPath(base + "/Preferences.cfg"), std::ios::binary);
    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string cur;
    auto flush = [&] {
        const size_t k = lower(cur).rfind(".als");
        if (k != std::string::npos && k + 4 == cur.size()) { const size_t s = cur.find('/'); if (s != std::string::npos) v.push_back(cur.substr(s)); }
        cur.clear();
    };
    for (size_t i = 0; i + 1 < raw.size(); i += 2) {
        const unsigned c = (unsigned char)raw[i] | unsigned((unsigned char)raw[i + 1]) << 8;
        if (c >= 0x20 && c != 0xFFFF) {  // in UTF-8
            if (c < 0x80) cur += char(c);
            else if (c < 0x800) { cur += char(0xC0 | (c >> 6)); cur += char(0x80 | (c & 63)); }
            else { cur += char(0xE0 | (c >> 12)); cur += char(0x80 | ((c >> 6) & 63)); cur += char(0x80 | (c & 63)); }
        } else flush();
    }
    flush();
    return v;
}

std::string dawOfHost(const std::string& bid) {
    const std::string b = lower(bid);
    if (b.find("reaper") != std::string::npos) return "reaper";
    if (b.find("ableton") != std::string::npos) return "live";
    if (b.find("logic") != std::string::npos) return "logic";
    if (b.find("auhostingservice") != std::string::npos && logicPid() > 0) return "logic";  // Logic fa girare gli AU fuori dal suo processo
    return "altro";
}
}  // namespace

std::string titleName(const std::string& daw, const std::string& title) { const Title t = parseTitle(daw, title); return t.unsaved ? "[unsaved]" : t.name; }

std::string coristaDirFor(const std::string& projectFile, const std::string& recPath) {
    if (projectFile.empty()) return {};
    const fs::path f = fs::u8path(projectFile), d = f.parent_path();
    const std::string e = extOf(f);
    if (e == "rpp") {
        std::string rec = recPath;
        if (rec.empty())  // RECORD_PATH "Media" "" nel file del progetto
            for (const std::string& l0 : readLines(projectFile)) {
                const std::string l = trim(l0);
                if (l.compare(0, 12, "RECORD_PATH ") != 0) { if (l.compare(0, 6, "<TRACK") == 0) break; continue; }
                std::string a = trim(l.substr(12));
                if (!a.empty() && a[0] == '"') { const size_t q = a.find('"', 1); rec = q == std::string::npos ? a.substr(1) : a.substr(1, q - 1); }
                else rec = a.substr(0, a.find(' '));
                break;
            }
        if (rec.empty()) return u8(d / "CORISTA");
        const fs::path r = fs::u8path(rec);
        return u8((r.is_absolute() ? r : d / r) / "CORISTA");
    }
    if (e == "als") return u8(d / "Samples" / "Processed" / "CORISTA");
    if (e == "logicx") {
        if (isDir(d / "Audio Files")) return u8(d / "CORISTA");  // progetto a cartella: Canzone.logicx con Audio Files accanto
        return u8(f / "Media" / "CORISTA");                       // pacchetto: tutto dentro Canzone.logicx
    }
    return u8(d / "CORISTA");
}

Found fromFolder(const std::string& folder) {
    Found r;
    r.how = "manual";
    if (folder.empty()) return r;
    fs::path p = fs::u8path(folder);
    if (lower(u8(p.filename())) == "takes") p = p.parent_path();
    if (u8(p.filename()) == "CORISTA") { r.dir = u8(p); return r; }
    if (isProjectFile(p)) { r.file = u8(p); r.daw = dawOfExt(extOf(p)); r.dir = coristaDirFor(r.file); return r; }
    std::error_code ec;
    for (fs::directory_iterator di(p, fs::directory_options::skip_permission_denied, ec), e; !ec && di != e; di.increment(ec))
        if (isProjectFile(di->path())) { r.file = u8(di->path()); r.daw = dawOfExt(extOf(di->path())); r.dir = coristaDirFor(r.file); return r; }
    r.dir = u8(p / "CORISTA");
    return r;
}

// pacchetti .logicx fino a due livelli sotto le cartelle date; per ognuno il file piu' recente fra ProjectData e salvataggi automatici
std::string touchedLogicProject(const std::vector<std::string>& roots, double since) {
    std::string best;
    double bt = since;
    std::set<std::string> seen;
    auto mtime = [](const fs::path& p) {
        std::error_code ec;
        const auto t = fs::last_write_time(p, ec);
        if (ec) return 0.0;
        return std::chrono::duration<double>(t.time_since_epoch() - (fs::file_time_type::clock::now().time_since_epoch() - std::chrono::duration_cast<fs::file_time_type::duration>(std::chrono::system_clock::now().time_since_epoch()))).count();
    };
    auto look = [&](const fs::path& pkg) {
        if (!seen.insert(u8(pkg)).second) return;
        std::error_code ec;
        for (fs::directory_iterator a(pkg / "Alternatives", fs::directory_options::skip_permission_denied, ec), e; !ec && a != e; a.increment(ec)) {
            double t = mtime(a->path() / "ProjectData");
            std::error_code e2;
            for (fs::directory_iterator s(a->path() / "Autosave", fs::directory_options::skip_permission_denied, e2), z; !e2 && s != z; s.increment(e2)) t = std::max(t, mtime(s->path()));
            if (t > bt) { bt = t; best = u8(pkg); }
        }
    };
    std::function<void(const fs::path&, int)> walk = [&](const fs::path& d, int depth) {
        if (lower(extOf(d)) == "logicx") { look(d); return; }
        if (depth > 2 || skipPath(u8(d) + "/")) return;
        std::error_code ec;
        for (fs::directory_iterator di(d, fs::directory_options::skip_permission_denied, ec), e; !ec && di != e; di.increment(ec))
            if (di->is_directory(ec)) walk(di->path(), depth + 1);
    };
    for (const std::string& r : roots) if (!r.empty() && isDir(fs::u8path(r))) walk(fs::u8path(r), 0);
    return best;
}

// progetto Logic a cui appartiene una cartella di CORISTA: <pacchetto>.logicx/Media/CORISTA o <cartella>/CORISTA accanto al .logicx
std::string logicProjectOf(const std::string& coristaDir) {
    const fs::path d = fs::u8path(coristaDir), up = d.parent_path();
    if (u8(d.filename()) != "CORISTA") return {};
    if (u8(up.filename()) == "Media" && lower(extOf(up.parent_path())) == "logicx" && isDir(up.parent_path())) return u8(up.parent_path());
    std::error_code ec;
    for (fs::directory_iterator di(up, fs::directory_options::skip_permission_denied, ec), e; !ec && di != e; di.increment(ec))
        if (lower(extOf(di->path())) == "logicx" && isDir(di->path())) return u8(di->path());
    return {};
}

Found detect(const std::string& hint) {
    Found r;
    const std::string bid = hostBundleId(), daw = dawOfHost(bid);
    r.daw = daw;
    const Title t = parseTitle(daw, hostWindowTitle());
    if (t.unsaved) return r;

    // risultato recente con lo stesso titolo: non si rilegge tutto
    static std::mutex mx;
    static std::string lastKey;
    static Found last;
    static std::chrono::steady_clock::time_point at;
    const std::string key = daw + "\n" + t.name + "\n" + t.folder;
    {
        std::lock_guard<std::mutex> g(mx);
        if (key == lastKey && !last.file.empty() && std::chrono::steady_clock::now() - at < std::chrono::seconds(30) && isProjectFile(fs::u8path(last.file))) return last;
    }

    const int pid = daw == "logic" && lower(bid).find("logic") == std::string::npos ? logicPid() : 0;
    const auto score = fromOpenFiles(openFiles(pid));
    std::string best;
    int bs = 0;
    if (t.known) {
        for (auto& kv : score) if (matches(t, fs::u8path(kv.first)) && kv.second > bs) { bs = kv.second; best = kv.first; r.how = "open"; }
        if (best.empty()) {
            const auto rec = daw == "reaper" ? reaperRecent() : daw == "live" ? liveRecent() : std::vector<std::string>();
            for (const std::string& f : rec) if (matches(t, fs::u8path(f)) && isProjectFile(fs::u8path(f))) { best = f; r.how = "recent"; break; }
        }
    } else if (daw == "logic") {
        for (auto& kv : score) if (extOf(fs::u8path(kv.first)) == "logicx" && kv.second > bs) { bs = kv.second; best = kv.first; r.how = "open"; }
        if (best.empty()) {  // i file aperti di Logic non si leggono (plugin in AUHostingService): il progetto salvato da quando Logic e' partito
            std::vector<std::string> roots = logicDirs();
            if (!hint.empty()) { fs::path h = fs::u8path(hint); for (int i = 0; i < 4 && !h.empty() && h != h.root_path(); ++i) h = h.parent_path(), roots.insert(roots.begin(), u8(h)); }
            roots.push_back(home() + "/Music/Logic");
            best = touchedLogicProject(roots, logicLaunchTime());
            if (!best.empty()) r.how = "touched";
            else if (!hint.empty()) {  // non ancora salvato: il progetto dell'ultima volta, se e' ancora li' (riaperto dove era)
                const std::string p = logicProjectOf(hint);
                if (!p.empty()) { best = p; r.how = "last"; }
            }
        }
    } else if (daw != "reaper" && daw != "live" && score.size() == 1) {
        best = score.begin()->first;
        r.how = "open";
    }
    r.why = "host=" + bid + " pid=" + std::to_string(pid) + " open=" + std::to_string(score.size()) + (t.known ? " title=" + t.name : std::string(" notitle"));
    if (!best.empty()) {
        r.file = best;
        if (r.daw == "altro") r.daw = dawOfExt(extOf(fs::u8path(best)));
        r.dir = coristaDirFor(best);
    }
    std::lock_guard<std::mutex> g(mx);
    lastKey = key;
    last = r;
    at = std::chrono::steady_clock::now();
    return r;
}

#if !defined(__APPLE__)
std::string hostBundleId() {
#if defined(_WIN32)
    wchar_t b[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH);
    return n ? u8(fs::path(std::wstring(b, n)).filename()) : std::string();  // reaper.exe, Ableton Live 12 Suite.exe...
#else
    return {};
#endif
}
std::string hostVersion() { return {}; }
std::string hostWindowTitle() { return {}; }
std::vector<std::string> openFiles(int) { return {}; }
int logicPid() { return 0; }
double logicLaunchTime() { return 0; }
std::vector<std::string> logicDirs() { return {}; }
bool revealInFinder(const std::string& path) {
#if defined(_WIN32)
    std::wstring w = platform::fsPath(path).wstring();
    return (INT_PTR)ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
#else
    (void)path;
    return false;
#endif
}
#endif

}  // namespace project
}  // namespace corista
