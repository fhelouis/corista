// FCP CORISTA - email obbligatoria, dal codice di FCP PRECISION (stesso autore). AGPL-3.0-only
#include "Account.h"

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>

#include <filesystem>
#include <system_error>

#include "corista/Json.h"
#include "corista/Platform.h"

namespace corista {
namespace account {

const char* const kDefaultUrl =
    "https://script.google.com/macros/s/AKfycbzcNs9qtD67_cmCjNOPdhsZIZLbBZHByu_RTJFM9QLEScBsRMWdf1kpXIr1FefgTRA/exec";

std::string registerUrl() {
    const char* e = std::getenv("FCP_REGISTER_URL");
    return (e && *e) ? std::string(e) : std::string(kDefaultUrl);
}

// ---------- email
static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

std::string normalize(const std::string& email) {
    size_t a = 0, b = email.size();
    while (a < b && isSpace(email[a])) ++a;
    while (b > a && isSpace(email[b - 1])) --b;
    std::string o = email.substr(a, b - a);
    for (char& c : o) c = char(std::tolower((unsigned char)c));
    return o;
}

// Stessa regola della regex dell'interfaccia: ^[^\s@]+@[^\s@]+\.[^\s@]+$
bool validEmail(const std::string& e) {
    if (e.empty() || e.size() > 254) return false;
    size_t at = std::string::npos;
    for (size_t i = 0; i < e.size(); ++i) {
        if (isSpace(e[i]) || (unsigned char)e[i] < 0x20) return false;
        if (e[i] == '@') {
            if (at != std::string::npos) return false;  // una sola @
            at = i;
        }
    }
    if (at == std::string::npos || at == 0) return false;
    const std::string dom = e.substr(at + 1);
    // un punto con almeno un carattere prima e dopo
    for (size_t i = 1; i + 1 < dom.size(); ++i)
        if (dom[i] == '.') return true;
    return false;
}

// ---------- file condiviso
// macOS ~/Library/Application Support/FCP CORISTA, Windows %APPDATA%\FCP CORISTA, Linux ~/.config/FCP CORISTA
// (FCP_CORISTA_DIR nelle prove): vedi platform::dataDir
std::string dir() { return platform::dataDir(); }

std::string filePath() { return dir() + "/account.json"; }

static std::string readFile(const std::string& p) {
    std::ifstream f(platform::fsPath(p), std::ios::binary);
    if (!f) return std::string();
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

Data load() {
    Data d;
    JsonValue v;
    std::string err, t = readFile(filePath());
    if (t.empty()) {
        // primo avvio di CORISTA: se l'email c'e' gia' in un altro software FCP la si riusa, da registrare per CORISTA.
        // FCP PRECISION (account.json) e FCP Factory (factory.json, incluso in ogni installer e con l'email obbligatoria):
        // su Linux il plugin non ha finestra e l'email arriva solo da qui.
        for (const char* other : {"/FCP PRECISION/account.json", "/FCP Factory/factory.json"}) {
            std::string o = readFile(platform::dirOf(dir()) + other);
            if (o.empty() || !JsonValue::parse(o, v, err) || v.type != JsonValue::Object) continue;
            d.email = normalize(v.string("email"));
            if (validEmail(d.email)) return d;
            d.email.clear();
        }
        return d;
    }
    if (!JsonValue::parse(t, v, err) || v.type != JsonValue::Object) return d;
    d.email = normalize(v.string("email"));
    d.device = v.string("device");
    d.registered = v.boolean("registered", false);
    return d;
}

bool save(const Data& d) {
    platform::makeDirs(dir());
    std::string body = std::string("{\"email\":") + JsonWriter::quote(d.email) + ",\"device\":" + JsonWriter::quote(d.device) +
                       ",\"registered\":" + (d.registered ? "true" : "false") + "}\n";
    std::string p = filePath(), tmp = p + ".tmp";
    {
        std::ofstream f(platform::fsPath(tmp), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << body;
        if (!f.good()) return false;
    }
    std::error_code ec;
    std::filesystem::rename(platform::fsPath(tmp), platform::fsPath(p), ec);  // sostituisce anche su Windows
    if (ec) {
        std::filesystem::remove(platform::fsPath(p), ec);
        std::filesystem::rename(platform::fsPath(tmp), platform::fsPath(p), ec);
        if (ec) return false;
    }
    return true;
}

std::string newDeviceId() {
    static const char* abc = "abcdefghijklmnopqrstuvwxyz0123456789";
    std::random_device rd;
    std::mt19937 g(rd() ^ (unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
    std::uniform_int_distribution<int> u(0, 35);
    std::string s;
    for (int i = 0; i < 8; ++i) s += abc[u(g)];
    return s;
}

static bool validDevice(const std::string& s) {
    if (s.size() != 8) return false;
    for (char c : s) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
    return true;
}

bool ensureDevice(Data& d) {
    if (validDevice(d.device)) return false;
    d.device = newDeviceId();
    return true;
}

std::string osTag() {
#if defined(_WIN32)
    return "win";
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
    return "mac_arm64";
#else
    return "mac_x64";
#endif
#else
    return "linux";
#endif
}

std::string prefsLang() {  // lang.json: il testo "it" o "en" salvato dall'interfaccia
    return readFile(dir() + "/lang.json").find("it") != std::string::npos ? "it" : "en";
}

std::string registerBody(const std::string& email, const std::string& device, const std::string& version,
                         const std::string& os, const std::string& lang) {
    // id del prodotto sul server (registrazioni, donazioni, sostenitori)
    return std::string("{\"action\":\"register\",\"product\":\"corista\",\"email\":") + JsonWriter::quote(email) +
           ",\"device\":" + JsonWriter::quote(device) + ",\"version\":" + JsonWriter::quote(version) +
           ",\"os\":" + JsonWriter::quote(os) + ",\"lang\":" + JsonWriter::quote(lang == "it" ? "it" : "en") + "}";
}

Reply parseReply(const std::string& text) {
    JsonValue v;
    std::string err;
    if (text.empty() || !JsonValue::parse(text, v, err) || v.type != JsonValue::Object) return Reply::Failed;
    if (v.boolean("ok", false)) return Reply::Ok;
    if (v.string("error") == "invalid_email") return Reply::InvalidEmail;
    return Reply::Failed;
}

// ---------- trasporto e stato del processo
static std::mutex gMx;  // protegge trasporto e scritture del file da questo processo
static Transport& transportRef() {
    static Transport t;
    return t;
}
void setTransport(Transport t) {
    std::lock_guard<std::mutex> g(gMx);
    transportRef() = std::move(t);
}

static std::atomic<bool> gUnlocked{false};
bool unlocked() { return gUnlocked.load(std::memory_order_relaxed); }

void refresh() { gUnlocked.store(validEmail(load().email)); }

static Reply post(const std::string& body, double timeoutSec) {
    Transport t;
    {
        std::lock_guard<std::mutex> g(gMx);
        t = transportRef();
    }
    if (!t) return Reply::Failed;
    std::string reply;
    if (!t(registerUrl(), body, timeoutSec, reply)) return Reply::Failed;
    return parseReply(reply);
}

Reply registerSaved(const std::string& versionTag, double timeoutSec) {
    Data d = load();
    if (!validEmail(d.email)) { gUnlocked.store(false); return Reply::InvalidEmail; }
    if (ensureDevice(d)) save(d);
    gUnlocked.store(true);
    const std::string email = d.email;
    Reply r = post(registerBody(email, d.device, versionTag, osTag(), prefsLang()), timeoutSec);
    std::lock_guard<std::mutex> g(gMx);
    Data now = load();  // l'utente potrebbe averla cambiata nel frattempo (app o altra finestra)
    if (now.email != email) return r;
    if (r == Reply::Ok && !now.registered) { now.registered = true; save(now); }
    else if (r == Reply::InvalidEmail) {
        now.email.clear();
        now.registered = false;
        save(now);
        gUnlocked.store(false);
    }
    return r;
}

Reply submit(const std::string& raw, const std::string& versionTag, const std::string& lang, double timeoutSec) {
    const std::string email = normalize(raw);
    if (!validEmail(email)) return Reply::InvalidEmail;
    Data d = load();
    ensureDevice(d);
    Reply r = post(registerBody(email, d.device, versionTag, osTag(), lang), timeoutSec);
    if (r == Reply::InvalidEmail) return r;  // rifiutata dal server: non si salva
    std::lock_guard<std::mutex> g(gMx);
    d.email = email;
    d.registered = (r == Reply::Ok);  // offline: accettata, si ritenta al prossimo avvio
    save(d);
    gUnlocked.store(true);
    return r;
}

// Thread della registrazione all'avvio: atteso quando il plugin viene scaricato (il codice non deve sparire
// mentre il thread gira ancora).
namespace {
struct Background {
    std::thread t;
    ~Background() {
        if (t.joinable()) t.join();
    }
};
}  // namespace

void startupOnce(const std::string& versionTag) {
    static std::mutex m;
    static bool started = false;
    static Background bg;
    std::lock_guard<std::mutex> g(m);
    refresh();  // anche le istanze successive rileggono il file (email inserita nell'app nel frattempo)
    if (started || !unlocked()) return;
    started = true;  // una registrazione per sessione dell'host
    std::string tag = versionTag;
    bg.t = std::thread([tag] { registerSaved(tag, 5); });
}

}  // namespace account
}  // namespace corista
