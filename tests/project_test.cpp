// FCP CORISTA - prova della cartella del progetto: regole delle DAW, riprese e MIDI dentro il progetto, progetto mandato a
// un altro computer (cartella copiata altrove, l'originale non c'e' piu'), riprese ritrovate a mano.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "../plugin/core/Account.h"
#include "../plugin/core/CoristaCore.h"
#include "../plugin/core/ProjectDir.h"
#include "corista/Json.h"
using namespace corista;
namespace fs = std::filesystem;
static int bad = 0;
static void ok(bool c, const std::string& w) { std::printf("%s  %s\n", c ? "ok  " : "FAIL", w.c_str()); if (!c) ++bad; }
static void put(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p) << s; }
static void sleep(double s) { std::this_thread::sleep_for(std::chrono::milliseconds(long(s * 1000))); }
static std::string b64(const void* p, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char* r = static_cast<const unsigned char*>(p);
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = unsigned(r[i]) << 16 | (i + 1 < n ? unsigned(r[i + 1]) << 8 : 0) | (i + 2 < n ? r[i + 2] : 0);
        o += T[v >> 18]; o += T[(v >> 12) & 63]; o += i + 1 < n ? T[(v >> 6) & 63] : '='; o += i + 2 < n ? T[v & 63] : '=';
    }
    return o;
}
static void importVoice(CoristaCore& c, double fs) {  // tre note cantate, trascinate nella finestra
    std::vector<float> x(size_t(3 * fs), 0.f);
    double ph = 0;
    const double ns[3][3] = {{.3, 1.0, 60.3}, {1.1, 1.8, 64.4}, {1.9, 2.7, 67.2}};
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = double(i) / fs;
        for (auto& n : ns) if (t >= n[0] && t < n[1]) {
            const double f = 440 * std::pow(2, (n[2] - 69) / 12), e = std::min({1.0, (t - n[0]) / .02, (n[1] - t) / .02});
            ph += f / fs;
            double s = 0;
            for (int h = 1; h < 16; ++h) s += std::sin(2 * M_PI * h * ph) / h;
            x[i] = float(.2 * s * e);
        }
    }
    c.handle("{\"type\":\"import\",\"begin\":true,\"channels\":1,\"sr\":48000,\"at\":1}");
    c.handle("{\"type\":\"import\",\"data\":\"" + b64(x.data(), x.size() * 4) + "\",\"end\":true}");
}
static void importBass(CoristaCore& c, double fs) {  // contrabbasso: Mi1 e La1 col vibrato, fondamentale debole
    std::vector<float> x(size_t(4.6 * fs), 0.f);
    double ph = 0;
    const double ns[2][3] = {{.3, 2.2, 28.2}, {2.4, 4.3, 33.25}};
    const double H[] = {0.25, 1, 0.8, 0.55, 0.4, 0.3, 0.2, 0.15, 0.1};
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = double(i) / fs;
        for (auto& n : ns) if (t >= n[0] && t < n[1]) {
            const double m = n[2] + 0.15 * std::sin(2 * M_PI * 5 * (t - n[0])), e = std::min({1.0, (t - n[0]) / .04, (n[1] - t) / .03});
            ph += 440 * std::pow(2, (m - 69) / 12) / fs;
            double s = 0;
            for (int h = 0; h < 9; ++h) s += H[h] * std::sin(2 * M_PI * (h + 1) * ph);
            x[i] = float(.18 * s * e);
        }
    }
    c.handle("{\"type\":\"import\",\"begin\":true,\"channels\":1,\"sr\":48000,\"at\":0}");
    c.handle("{\"type\":\"import\",\"data\":\"" + b64(x.data(), x.size() * 4) + "\",\"end\":true}");
}
static std::string clipField(const std::string& state, const std::string& k) {
    JsonValue v;
    std::string err;
    if (!JsonValue::parse(state, v, err)) return {};
    const JsonValue* cs = v.get("clips");
    if (!cs || cs->arr.empty()) return "?";
    const JsonValue* f = cs->arr[0].get(k);
    if (!f) return "?";
    return f->type == JsonValue::String ? f->str : std::to_string(int(f->num));
}
static std::vector<double> centers(const std::string& state) {
    JsonValue v;
    std::string err;
    std::vector<double> o;
    if (!JsonValue::parse(state, v, err)) return o;
    const JsonValue* cs = v.get("clips");
    if (cs && !cs->arr.empty()) if (const JsonValue* ns = cs->arr[0].get("notes")) for (const JsonValue& n : ns->arr) o.push_back(n.number("c", 0));
    return o;
}
static std::string firstTake(const std::string& state) {
    JsonValue v;
    std::string err;
    if (!JsonValue::parse(state, v, err)) return {};
    const JsonValue* cs = v.get("clips");
    return cs && !cs->arr.empty() ? cs->arr[0].string("file") : std::string();
}
static int count(const fs::path& d, const std::string& ext) {
    int n = 0;
    std::error_code ec;
    for (fs::directory_iterator i(d, ec), e; !ec && i != e; i.increment(ec)) n += i->path().extension() == ext;
    return n;
}

int main() {
    const fs::path tmp = fs::temp_directory_path() / "fcp-corista-progetto";
    fs::remove_all(tmp);
    const std::string data = (tmp / "dati").string();
    setenv("FCP_CORISTA_DIR", data.c_str(), 1);
    setenv("FCP_REGISTER_URL", "", 1);
    account::setTransport([](const std::string&, const std::string&, double, std::string&) { return false; });
    account::Data a; a.email = "prova@example.com"; a.device = "prova000"; account::save(a); account::refresh();

    // ---- regole delle DAW
    const fs::path rp = tmp / "Mio Brano" / "Mio Brano.rpp";
    put(rp, "<REAPER_PROJECT 0.1 \"7.47/macOS-arm64\" 1765000000\n  RECORD_PATH \"Media\" \"\"\n  <TRACK\n  >\n>\n");
    ok(project::coristaDirFor(rp.string()) == (tmp / "Mio Brano" / "Media" / "CORISTA").string(), "REAPER: dentro la cartella di registrazione del progetto (Media)");
    const fs::path rp2 = tmp / "Senza Media" / "brano.RPP";
    put(rp2, "<REAPER_PROJECT 0.1\n  RECORD_PATH \"\" \"\"\n>\n");
    ok(project::coristaDirFor(rp2.string()) == (tmp / "Senza Media" / "CORISTA").string(), "REAPER senza cartella di registrazione: accanto al progetto");
    ok(project::coristaDirFor(rp.string(), "/Volumes/Disco/Reg") == "/Volumes/Disco/Reg/CORISTA", "REAPER col VST3: la cartella che dice REAPER");
    const fs::path als = tmp / "Canzone Project" / "Canzone.als";
    put(als, "x");
    ok(project::coristaDirFor(als.string()) == (tmp / "Canzone Project" / "Samples" / "Processed" / "CORISTA").string(), "Live: Samples/Processed/CORISTA");
    const fs::path pkg = tmp / "Logic" / "Canzone.logicx";
    fs::create_directories(pkg / "Alternatives");
    ok(project::coristaDirFor(pkg.string()) == (pkg / "Media" / "CORISTA").string(), "Logic, pacchetto: dentro Canzone.logicx/Media");
    const fs::path fold = tmp / "Logic cartella" / "Canzone.logicx";
    fs::create_directories(fold); fs::create_directories(fold.parent_path() / "Audio Files");
    ok(project::coristaDirFor(fold.string()) == (fold.parent_path() / "CORISTA").string(), "Logic, progetto a cartella: accanto ad Audio Files");
    ok(project::fromFolder((tmp / "Mio Brano").string()).file == rp.string(), "cartella scelta a mano: trova il progetto dentro");
    {   // Logic con il plugin in AUHostingService: il progetto salvato dopo l'avvio di Logic, il piu' recente
        const fs::path L = tmp / "Logic";
        const fs::path a1 = L / "Vecchio" / "Vecchio.logicx" / "Alternatives" / "000", b1 = L / "Nuovo" / "Nuovo.logicx" / "Alternatives" / "000" / "Autosave";
        fs::create_directories(a1); fs::create_directories(b1);
        std::ofstream(a1 / "ProjectData") << "x";
        const double start = (double)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() - 5;
        fs::last_write_time(a1 / "ProjectData", fs::file_time_type::clock::now() - std::chrono::hours(2));
        ok(project::touchedLogicProject({L.string()}, start).empty(), "Logic: nessun progetto toccato dopo l'avvio");
        std::ofstream(b1 / "2026-12-18 16:24:51Z.songData") << "x";
        ok(project::touchedLogicProject({L.string()}, start) == (L / "Nuovo" / "Nuovo.logicx").string(), "Logic: il progetto salvato in automatico dopo l'avvio");
        ok(project::logicProjectOf((L / "Vecchio" / "CORISTA").string()) == (L / "Vecchio" / "Vecchio.logicx").string(), "Logic: progetto a cartella dell'ultima volta");
        ok(project::logicProjectOf((L / "Nuovo" / "Nuovo.logicx" / "Media" / "CORISTA").string()) == (L / "Nuovo" / "Nuovo.logicx").string(), "Logic: pacchetto dell'ultima volta");
        ok(project::logicProjectOf((L / "Sparito" / "CORISTA").string()).empty(), "Logic: progetto spostato, niente");
    }
    // titoli veri delle finestre (REAPER 7.47 con piu' schede, progetto modificato)
    ok(project::titleName("reaper", "Prova CORISTA [modified] [proj 3/3] - REAPER v7.47 - EVALUATION LICENSE") == "Prova CORISTA", "REAPER: titolo con [modified] [proj 3/3]");
    ok(project::titleName("reaper", "Canzone [proj 1/2] [modified] - REAPER v7.47") == "Canzone", "REAPER: [proj] prima di [modified]");
    ok(project::titleName("reaper", "Canzone [mix] - REAPER v7.47") == "Canzone [mix]", "REAPER: le parentesi del nome restano");
    ok(project::titleName("reaper", "[Unsaved project] [proj 2/2] - REAPER v7.47") == "[unsaved]", "REAPER: progetto non salvato in una scheda");
    ok(project::titleName("live", "Prova CORISTA") == "Prova CORISTA", "Live 12: titolo col solo nome del Set");
    ok(project::titleName("live", "Senza titolo") == "[unsaved]", "Live 12: Set nuovo");
    ok(project::titleName("live", "Canzone [Canzone Project] - Ableton Live 12 Suite") == "Canzone", "Live: titolo lungo");
    ok(project::fromFolder((tmp / "vuota").string()).dir == (tmp / "vuota" / "CORISTA").string(), "cartella senza progetto: CORISTA dentro");

    // ---- REAPER col VST3: la ripresa nasce nel progetto, il MIDI si aggiorna da solo
    const fs::path media = tmp / "Mio Brano" / "Media" / "CORISTA";
    std::string st, take;
    {
        CoristaCore c("VST3");
        c.prepare(48000, 1024, 1);
        c.setHostProject(rp.string(), "");
        c.handle("{\"type\":\"project\",\"action\":\"auto\"}");  // subito, senza aspettare il giro dei 3 s
        sleep(0.3);
        importVoice(c, 48000);
        ok(c.waitIdle(40), "ripresa letta e intonata");
        sleep(2.6);
        st = c.saveState();
        take = firstTake(st);
        ok(!take.empty() && fs::exists(media / "Takes" / take), "la ripresa e' nel progetto: Media/CORISTA/Takes");
        ok(count(fs::path(data) / "Takes", ".wav") == 0, "e non nella cartella dei dati");
        ok(count(media / "MIDI", ".mid") == 1, "MIDI delle note in Media/CORISTA/MIDI");
        c.setTrackName("Voce Lead");
        c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":100000,\"t\":62}]}");
        sleep(2.6);
        ok(fs::exists(media / "MIDI" / "Voce Lead - CORISTA.mid"), "col nome della traccia: \"Voce Lead - CORISTA.mid\"");
        c.handle("{\"type\":\"export\",\"kind\":\"midi\"}");
        c.handle("{\"type\":\"export\",\"kind\":\"wav\"}");
        ok(count(media / "MIDI", ".mid") == 2 && count(media / "Export", ".wav") == 1, "Esporta MIDI e WAV: dentro il progetto (il MIDI automatico col nome vecchio e' tolto)");
        ok(st.find("\"project\":{") != std::string::npos, "lo stato ricorda la cartella");
    }

    // ---- il progetto va a un altro computer: cartella copiata altrove, l'originale sparisce
    const fs::path other = tmp / "Altro computer" / "Mio Brano";
    fs::create_directories(other.parent_path());
    fs::copy(tmp / "Mio Brano", other, fs::copy_options::recursive);
    fs::remove_all(tmp / "Mio Brano");
    {
        CoristaCore c("VST3");
        c.prepare(48000, 1024, 1);
        c.setHostProject((other / "Mio Brano.rpp").string(), "");
        c.loadState(st);
        sleep(0.5);
        ok(c.waitIdle(40), "riaperto sull'altro computer");
        ok(c.takeFile(take) == (other / "Media" / "CORISTA" / "Takes" / take).string(), "la ripresa si trova nel progetto ricevuto");
    }
    // ---- DAW che non dice niente: la cartella si indica a mano
    {
        CoristaCore c("AU");
        c.prepare(48000, 1024, 1);
        c.loadState(st);
        sleep(0.4);
        const bool before = c.takeFile(take).empty();
        c.handle("{\"type\":\"project\",\"action\":\"locate\",\"dir\":\"" + (tmp / "Altro computer").string() + "\"}");
        sleep(0.4);
        ok(before && !c.takeFile(take).empty(), "Trova le riprese: cercate dentro la cartella indicata");
        c.handle("{\"type\":\"project\",\"action\":\"set\",\"dir\":\"" + other.string() + "\"}");
        sleep(3.5);
        ok(c.saveState().find("\"manual\":\"" + other.string() + "\"") != std::string::npos, "cartella scelta a mano: resta nello stato");
    }
    // ---- strumenti: il contrabbasso si riconosce da solo, poi si sceglie a mano, e la scelta resta nello stato
    {
        CoristaCore c("VST3");
        c.prepare(48000, 1024, 1);
        importBass(c, 48000);
        ok(c.waitIdle(60), "contrabbasso letto");
        const std::string s1 = c.saveState();
        const std::vector<double> cs = centers(s1);
        ok(clipField(s1, "inst") == "bass" && clipField(s1, "want") == "-1", "riconosciuto da solo come contrabbasso (" + clipField(s1, "inst") + ")");
        ok(cs.size() == 2 && std::fabs(cs[0] - 28.2) < 0.06 && std::fabs(cs[1] - 33.25) < 0.06, "due note col vibrato, centro misurato (Mi1 41 Hz, La1 55 Hz)");
        c.handle("{\"type\":\"mode\",\"clip\":1,\"inst\":\"cello\"}");
        sleep(0.2);
        ok(c.waitIdle(60), "riletto come violoncello");
        const std::string s2 = c.saveState();
        ok(clipField(s2, "inst") == "cello" && clipField(s2, "want") == "0", "scelta a mano: violoncello");
        c.handle("{\"type\":\"mode\",\"clip\":1,\"auto\":true}");
        sleep(0.2);
        ok(c.waitIdle(60) && clipField(c.saveState(), "inst") == "bass", "di nuovo automatico: contrabbasso");
        c.handle("{\"type\":\"mode\",\"clip\":1,\"inst\":\"cello\"}");
        sleep(0.2);
        c.waitIdle(60);
        CoristaCore d("VST3");
        d.prepare(48000, 1024, 1);
        d.loadState(c.saveState());
        sleep(0.3);
        ok(d.waitIdle(60) && clipField(d.saveState(), "inst") == "cello", "riaperto: resta violoncello");
    }
    fs::remove_all(tmp);
    std::printf(bad ? "\n%d prove fallite\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
