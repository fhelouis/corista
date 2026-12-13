// FCP CORISTA - prova del nucleo come lo usa una DAW: cattura col trasporto, assistente, riproduzione, modifiche, stato.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

#include "../plugin/core/Account.h"
#include "../plugin/core/CoristaCore.h"
#include "corista/Json.h"
#include "corde.h"
using namespace corista;
static int bad = 0;
static void ok(bool c, const char* w, double v = 0) { std::printf("%s  %-66s %.5g\n", c ? "ok  " : "FAIL", w, v); if (!c) ++bad; }
static std::vector<float> voice(double fs) {  // quattro note stonate di 30 centesimi
    const double ns[4][3] = {{.5, 1.1, 60.3}, {1.1, 1.7, 64.3}, {1.9, 2.5, 67.3}, {2.5, 3.4, 60.3}};
    std::vector<float> x(size_t(4 * fs), 0.f);
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = double(i) / fs;
        for (auto& n : ns) if (t >= n[0] && t < n[1]) {
            const double f = 440 * std::pow(2, (n[2] - 69) / 12), e = std::min({1.0, (t - n[0]) / .02, (n[1] - t) / .02});
            ph += f / fs;
            double s = 0;
            for (int h = 1; h < 25; ++h) { const double q = h * f; s += std::cos(2 * M_PI * h * ph) / h * (1 / (1 + std::pow((q - 700) / 250, 2)) + .6 / (1 + std::pow((q - 1800) / 400, 2)) + .1); }
            x[i] = float(.25 * s * e);
        }
    }
    return x;
}
struct Daw {
    CoristaCore& c; double fs; const std::vector<float>& x; int nch;
    // suona da a a b (campioni) con blocchi irregolari; origin: dove sta la voce sulla timeline
    std::vector<float> play(long a, long b, long origin, bool playing = true, bool mute = false) {
        std::vector<float> out;
        static const int B[] = {512, 128, 480, 1, 333, 1024};
        int k = 0;
        for (long p = a; p < b;) {
            const int n = int(std::min<long>(B[k++ % 6], b - p));
            std::vector<float> l(static_cast<size_t>(n), 0.f), r;
            for (int i = 0; i < n; ++i) { const long q = p + i - origin; if (!mute && q >= 0 && q < long(x.size())) l[size_t(i)] = x[size_t(q)]; }
            r = l;
            const float* in[2] = {l.data(), r.data()};
            float* o[2] = {l.data(), r.data()};
            Transport tp; tp.valid = true; tp.playing = playing; tp.samplePos = double(p) + ((k & 1) ? 0.4 : -0.4); tp.bpm = 120; tp.ppq = double(p) / fs * 2; tp.hasPpq = true;
            c.process(in, o, nch, n, tp);
            out.insert(out.end(), l.begin(), l.end());
            p += n;
        }
        return out;
    }
};
static double cents(const std::vector<float>& y, double fs, double a, double b) {  // altezza media nel tratto
    const Track t = analysePitch({y}, fs);
    double s = 0; int n = 0;
    for (size_t f = 0; f < t.frames(); ++f) if (t.timeOf(f) > a && t.timeOf(f) < b && t.midi[f] > 0) s += t.midi[f], ++n;
    return n ? s / n : 0;
}
int main() {
    const std::string dir = (std::filesystem::temp_directory_path() / "fcp-corista-prova").string();
    std::filesystem::remove_all(dir);
    setenv("FCP_CORISTA_DIR", dir.c_str(), 1);
    setenv("FCP_REGISTER_URL", "", 1);
    account::setTransport([](const std::string&, const std::string&, double, std::string&) { return false; });
    const double fs = 48000;
    const std::vector<float> v = voice(fs);
    const long org = 96000;
    std::string st;
    {
        CoristaCore c("TEST");
        c.prepare(fs, 1024, 2);
        Daw d{c, fs, v, 2};
        std::vector<float> y = d.play(0, 48000, org);
        ok(!account::unlocked(), "senza email resta bloccato");
        account::Data a; a.email = "prova@example.com"; a.device = "prova000"; account::save(a); account::refresh();
        ok(account::unlocked(), "con l'email si sblocca");
        // prima della cattura: ingresso identico
        y = d.play(org, org + 192000, org);
        ok(std::equal(y.begin(), y.end(), v.begin()), "senza riprese l'audio passa identico");
        std::string notes;
        c.attachUi([&](const std::string& s) { if (s.find("\"type\":\"notes\"") != std::string::npos) notes = s; });
        c.handle("{\"type\":\"capture\",\"on\":true}");
        for (long p = org - 24000; p < org + 200000; p += 24000) { d.play(p, std::min(p + 24000, org + 200000), org); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        d.play(org + 200000, org + 200512, org, false);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        ok(c.waitIdle(20), "cattura, analisi, assistente e sintesi finiti");
        JsonValue j; std::string e;
        ok(JsonValue::parse(notes, j, e) && j.get("notes") && j.get("notes")->arr.size() == 4, "quattro note", j.get("notes") ? double(j.get("notes")->arr.size()) : 0);
        d.play(0, 4800, org, false);
        y = d.play(org, org + 192000, org);
        const double want[4][3] = {{.6, 1.0, 60.06}, {1.2, 1.6, 64.06}, {2.0, 2.4, 67.06}, {2.6, 3.2, 60.06}};
        double w = 0;
        for (auto& q : want) w = std::max(w, std::fabs(cents(y, fs, q[0], q[1]) - q[2]) * 100);
        ok(w < 4, "riproduzione nello stesso punto, intonata (centesimi dal previsto)", w);
        auto onset = [](const std::vector<float>& q) { size_t i = 0; while (i < q.size() && std::fabs(q[i]) < 0.02f) ++i; return double(i); };
        ok(std::fabs(onset(y) - onset(v)) < 60, "nessun ritardo: attacco della voce (campioni)", onset(y) - onset(v));
        // modifica a mano: una nota su di 2 semitoni, le altre ferme; poi annulla
        const int id = int(j.get("notes")->arr[2].number("id", 0));
        c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + std::to_string(id) + ",\"t\":69}]}");
        c.waitIdle(20);
        d.play(0, 4800, org, false);
        std::vector<float> z = d.play(org, org + 192000, org);
        ok(std::fabs(cents(z, fs, 2.0, 2.4) - 69) < 0.04, "nota spostata a mano", cents(z, fs, 2.0, 2.4));
        ok(std::fabs(cents(z, fs, 1.2, 1.6) - 64.06) < 0.04, "le altre non si muovono", cents(z, fs, 1.2, 1.6));
        c.handle("{\"type\":\"assist\",\"style\":{\"key\":\"hard\"}}");
        c.waitIdle(20);
        d.play(0, 4800, org, false);
        z = d.play(org, org + 192000, org);
        ok(std::fabs(cents(z, fs, 2.0, 2.4) - 69) < 0.04, "l'assistente rifatto non tocca la nota a mano", cents(z, fs, 2.0, 2.4));
        ok(std::fabs(cents(z, fs, 1.2, 1.6) - 64) < 0.03, "stile Hard: nota sul grado", cents(z, fs, 1.2, 1.6));
        c.handle("{\"type\":\"undo\"}"); c.handle("{\"type\":\"undo\"}");
        c.waitIdle(20);
        d.play(0, 4800, org, false);
        z = d.play(org, org + 192000, org);
        double df = 0;
        for (size_t i = 0; i < z.size(); ++i) df = std::max(df, double(std::fabs(z[i] - y[i])));
        ok(df < 1e-4, "due volte annulla: come prima", df);
        // originale / intonata, parte in mute, altro punto della timeline
        c.setParamFromHost(pActive, 0);
        d.play(0, 4800, org, false);
        z = d.play(org, org + 192000, org);
        ok(std::equal(z.begin(), z.end(), v.begin()), "Original: campioni identici all'ingresso");
        c.setParamFromHost(pActive, 1);
        z = d.play(org, org + 192000, org, true, true);
        double pk = 0;
        for (size_t i = 4800; i < z.size(); ++i) pk = std::max(pk, double(std::fabs(z[i])));
        ok(pk < 1e-3, "parte tolta dalla traccia: anche l'intonata tace", pk);
        double click = 0;
        d.play(0, 4800, org, false);
        z = d.play(org + 30000, org + 60000, org);
        for (size_t i = 1; i < z.size(); ++i) click = std::max(click, double(std::fabs(z[i] - z[i - 1])));
        double ref = 0;
        for (size_t i = 1; i < y.size(); ++i) ref = std::max(ref, double(std::fabs(y[i] - y[i - 1])));
        ok(click < 1.2 * ref, "avvio a meta' nota senza scatti (rapporto)", click / ref);
        c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + std::to_string(id) + ",\"t\":69}]}");
        c.waitIdle(20);
        st = c.saveState();
        ok(st.size() < 4000, "stato piccolo: l'audio non finisce nel progetto (byte)", double(st.size()));
        c.handle("{\"type\":\"export\",\"kind\":\"midi\"}"); c.handle("{\"type\":\"export\",\"kind\":\"wav\"}");
        int ex = 0;
        for (auto& f : std::filesystem::directory_iterator(dir + "/Exports")) ex += f.file_size() > 60;
        {   // voce tutta crescente di 30 centesimi: di norma va a 440; su richiesta si segue la voce
            c.handle("{\"type\":\"assist\",\"unlock\":true,\"style\":{\"key\":\"hard\"}}"); c.handle("{\"type\":\"key\",\"tuning\":30}");
            c.waitIdle(20);
            d.play(0, 4800, org, false);
            z = d.play(org, org + 192000, org);
            ok(std::fabs(cents(z, fs, 1.2, 1.6) - 64.3) < 0.04, "seguire l'accordatura della voce, su richiesta", cents(z, fs, 1.2, 1.6));
        }
        ok(ex == 2, "esportati WAV e MIDI", ex);
        c.detachUi();
    }
    for (double f2 : {48000.0, 44100.0}) {  // progetto riaperto, anche a un'altra frequenza
        CoristaCore c("TEST");
        ok(c.loadState(st), "stato riletto");
        c.prepare(f2, 1024, 2);
        ok(c.waitIdle(30), "ripresa riletta dal disco");
        const std::vector<float> v2 = resample({v}, fs, f2)[0];
        Daw d{c, f2, v2, 2};
        const long o2 = long(std::lround(2 * f2));
        d.play(0, 4800, o2, false);
        const std::vector<float> z = d.play(o2, o2 + long(4 * f2), o2);
        ok(std::fabs(cents(z, f2, 2.0, 2.4) - 69) < 0.04 && std::fabs(cents(z, f2, 1.2, 1.6) - 64.06) < 0.04, "stesse note dopo la riapertura", cents(z, f2, 2.0, 2.4));
    }
    {   // Canc: la nota resta tolta nel progetto; chi ha un progetto di prima (senza "x") lo riapre uguale
        CoristaCore c("TEST"), r("TEST");
        ok(c.loadState(st), "progetto di prima riletto");
        c.waitIdle(30);
        ok(c.saveState().find("\"x\":1") == std::string::npos, "nessuna nota tolta in un progetto di prima");
        const size_t at = st.find("\"notes\":[{\"id\":");
        const std::string id = std::to_string(std::atoi(st.c_str() + at + 15));
        c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + id + ",\"m\":1,\"x\":1}]}");
        c.waitIdle(20);
        ok(r.loadState(c.saveState()) && r.saveState().find("\"x\":1") != std::string::npos, "nota tolta con Canc: resta tolta riaprendo");
        c.handle("{\"type\":\"undo\"}");
        c.waitIdle(20);
        ok(c.saveState().find("\"x\":1") == std::string::npos, "annulla riporta la nota tolta");
        // tre note di fila, quella in mezzo tolta: Unisci fra la prima e la terza non deve farla tornare
        std::vector<std::string> ids;
        const std::string t = c.saveState();
        JsonValue j; std::string e;
        const size_t ob = t.find("\"notes\":["), cl = t.find(']', ob);
        if (ob != std::string::npos && JsonValue::parse(t.substr(ob + 8, cl - ob - 7), j, e)) for (const JsonValue& x : j.arr) ids.push_back(std::to_string(int(x.number("id", 0))));
        ok(ids.size() >= 3, "almeno tre note nel progetto", double(ids.size()));
        if (ids.size() >= 3) {
            c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + ids[1] + ",\"m\":1,\"x\":1}]}");
            c.waitIdle(20);
            c.handle("{\"type\":\"merge\",\"clip\":1,\"ids\":[" + ids[0] + "," + ids[2] + "]}");
            c.waitIdle(20);
            const std::string u = c.saveState();
            ok(u.find("\"x\":1") != std::string::npos && u.find("{\"id\":" + ids[2] + ",") != std::string::npos, "Unisci non riporta una nota tolta con Canc");
        }
    }
    {   // accordi: cattura, riconoscimento, assistente, una nota sola ritoccata
        const std::vector<float> g = pluck(gstrum(), 6, fs);
        std::string st2;
        {
            CoristaCore c("TEST");
            c.prepare(fs, 1024, 2);
            Daw d{c, fs, g, 2};
            std::vector<JsonValue> ns;
            std::map<int, JsonValue> by;
            size_t voices = 0, patch = 0;
            std::mutex mx;
            c.attachUi([&](const std::string& s) {
                if (s.find("\"type\":\"notes\"") == std::string::npos && s.find("\"type\":\"voices\"") == std::string::npos) return;
                JsonValue j; std::string e;
                if (!JsonValue::parse(s, j, e)) return;
                std::lock_guard<std::mutex> k(mx);
                if (j.string("type") == "voices") { voices = j.get("v")->arr.size(); return; }
                if (j.boolean("patch", false)) patch = j.get("notes")->arr.size(); else by.clear();
                for (const JsonValue& n : j.get("notes")->arr) by[int(n.number("id", 0))] = n;
            });
            c.handle("{\"type\":\"capture\",\"on\":true}");
            for (long p = org - 24000; p < org + 300000; p += 24000) { d.play(p, p + 24000, org); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
            d.play(org + 300000, org + 300512, org, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            ok(c.waitIdle(40), "accordi: cattura, analisi e sintesi finite");
            ok(by.size() >= 15 && voices == by.size(), "accordi riconosciuti da soli, ogni nota ha la sua curva", double(by.size()));
            auto take = [&] { d.play(0, 4800, org, false); return d.play(org, org + long(g.size()), org); };
            auto tone = [&](const std::vector<float>& y, double m, double a, double b) { const double f = 440 * std::pow(2, (m - 69) / 12) * 2; double s = 0, q = 0, w = 0; for (long i = long(a * fs); i < long(b * fs); ++i) { const double u = .5 - .5 * std::cos(2 * M_PI * (i / fs - a) / (b - a)), p = 2 * M_PI * f * i / fs; s += u * y[size_t(i)] * std::sin(p); q += u * y[size_t(i)] * std::cos(p); w += u; } return 20 * std::log10(2 * std::hypot(s, q) / w + 1e-9); };
            const std::vector<float> y1 = take();
            // assistente "Natural": la nota crescente di 32 centesimi va a 6
            ok(tone(y1, 59.064, .5, 1.3) > tone(y1, 59.32, .5, 1.3) + 12, "la nota stonata dentro l'accordo e' intonata (dB)", tone(y1, 59.064, .5, 1.3) - tone(y1, 59.32, .5, 1.3));
            int id = 0;
            for (auto& q : by) if (std::fabs(q.second.number("c", 0) - 59.32) < .1 && q.second.number("s", 9) < .7) id = q.first;
            const auto t0 = std::chrono::steady_clock::now();
            c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + std::to_string(id) + ",\"t\":58}]}");
            ok(patch == 1, "si rimanda solo la nota cambiata", double(patch));
            c.waitIdle(20);
            ok(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < 0.6, "ritocco pronto in (s)", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            std::vector<float> y2 = take();
            ok(tone(y2, 58, .5, 1.3) > tone(y2, 59.064, .5, 1.3) + 12, "da maggiore a minore: una nota sola spostata (dB)", tone(y2, 58, .5, 1.3) - tone(y2, 59.064, .5, 1.3));
            double far = 0;
            for (size_t i = size_t(2.2 * fs); i < y1.size(); ++i) far = std::max(far, double(std::fabs(y1[i] - y2[i])));
            ok(far < 1e-6, "gli altri accordi non cambiano di un campione", far);
            const size_t n0 = by.size();
            c.handle("{\"type\":\"del\",\"clip\":1,\"ids\":[" + std::to_string(id) + "]}");
            c.waitIdle(20);
            ok(by.size() == n0 - 1, "nota tolta dall'elenco", double(by.size()));
            c.handle("{\"type\":\"undo\"}");
            c.waitIdle(20);
            std::vector<float> y3 = take();
            double df = 0;
            for (size_t i = 0; i < y3.size(); ++i) df = std::max(df, double(std::fabs(y3[i] - y2[i])));
            ok(by.size() == n0 && df < 1e-5, "annulla: torna identica", df);
            c.handle("{\"type\":\"del\",\"clip\":1,\"ids\":[" + std::to_string(id) + "]}");
            c.waitIdle(20);
            c.handle("{\"type\":\"add\",\"clip\":1,\"at\":1.0,\"m\":59}");
            c.waitIdle(20);
            double back = 0;
            for (auto& q : by) if (std::fabs(q.second.number("c", 0) - 59.32) < .1 && q.second.number("s", 9) < .7) back = q.second.number("c", 0);
            ok(std::fabs(back - 59.32) < 0.05, "nota aggiunta con un doppio clic: altezza vera", back);
            c.handle("{\"type\":\"split\",\"clip\":1,\"id\":" + std::to_string(by.begin()->first) + ",\"at\":1.1}");
            c.waitIdle(20);
            ok(by.size() == n0 + 1, "nota divisa in due", double(by.size()));
            c.handle("{\"type\":\"undo\"}");
            c.waitIdle(20);
            y3 = take();
            st2 = c.saveState();
            c.detachUi();
            // riaperto
            CoristaCore r("TEST");
            ok(r.loadState(st2), "accordi: stato riletto");
            r.prepare(fs, 1024, 2);
            ok(r.waitIdle(40), "accordi: ripresa riletta");
            Daw e{r, fs, g, 2};
            e.play(0, 4800, org, false);
            const std::vector<float> y4 = e.play(org, org + long(g.size()), org);
            df = 0;
            for (size_t i = 0; i < y4.size(); ++i) df = std::max(df, double(std::fabs(y4[i] - y3[i])));
            ok(df < 0.03, "accordi: stesso suono dopo la riapertura (scarto massimo)", df);
            // scelta a mano: voce
            c.handle("{\"type\":\"mode\",\"clip\":1,\"poly\":false}");
            ok(c.waitIdle(40) && c.saveState().find("\"poly\":false") != std::string::npos, "passaggio a mano da accordi a voce");
        }
    }
    {   // LIVE: subito intonata, anche a trasporto fermo
        CoristaCore c("TEST");
        c.prepare(fs, 1024, 2);
        Daw d{c, fs, v, 2};
        std::string last;
        std::mutex mx;
        c.attachUi([&](const std::string& s) { std::lock_guard<std::mutex> g(mx); if (s.find("\"type\":\"t\"") != std::string::npos && s.find("\"sung\"") != std::string::npos) last = s; });
        c.setParamFromHost(pSpeed, 0);
        std::vector<float> z = d.play(0, 192000, 0, false);
        ok(std::equal(z.begin(), z.end(), v.begin()), "LIVE spento e DAW ferma: campioni identici");
        c.handle("{\"type\":\"set\",\"id\":\"live\",\"value\":1}");
        z = d.play(0, 192000, 0, false);
        double w = 0;
        const double want[4][3] = {{.6, 1.0, 60}, {1.2, 1.6, 64}, {2.0, 2.4, 67}, {2.6, 3.2, 60}};
        for (auto& q : want) w = std::max(w, std::fabs(cents(z, fs, q[0], q[1]) - q[2]) * 100);
        ok(w < 4, "LIVE acceso: subito sulla nota (centesimi)", w);
        c.handle("{\"type\":\"key\",\"root\":0,\"scale\":\"major\",\"mask\":2725}");  // Do maggiore senza il Mi (bit 4)
        z = d.play(0, 192000, 0, false);
        const double e = cents(z, fs, 1.2, 1.6);
        ok(std::fabs(e - 65) < 0.06, "LIVE segue la scala scelta", e);
        c.setParamFromHost(pAmount, 0);
        z = d.play(0, 192000, 0, false);
        ok(std::fabs(cents(z, fs, 1.2, 1.6) - 64.3) < 0.06, "Amount a zero: com'e' cantata", cents(z, fs, 1.2, 1.6));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        { std::lock_guard<std::mutex> g(mx); ok(!last.empty(), "l'interfaccia riceve altezza e ritardo"); }
        c.setParamFromHost(pLive, 0);
        d.play(0, 4800, 0, false);
        z = d.play(0, 192000, 0, false);
        ok(std::equal(z.begin(), z.end(), v.begin()), "LIVE di nuovo spento: campioni identici");
        const std::string s = c.saveState();
        ok(s.find("\"speed\":0") != std::string::npos, "impostazioni LIVE salvate nel progetto");
        c.detachUi();
    }
    {   // copia e incolla su una voce
        std::string s2;
        std::vector<float> yp;
        {
            CoristaCore c("TEST");
            c.prepare(fs, 1024, 2);
            Daw d{c, fs, v, 2};
            JsonValue ns;
            std::vector<int> ids;
            std::mutex mx;
            c.attachUi([&](const std::string& s) {
                const bool a = s.find("\"type\":\"notes\"") != std::string::npos, b = s.find("\"type\":\"pasted\"") != std::string::npos;
                if (!a && !b) return;
                JsonValue j; std::string e;
                if (!JsonValue::parse(s, j, e)) return;
                std::lock_guard<std::mutex> k(mx);
                if (a) ns = j; else { ids.clear(); for (auto& x : j.get("ids")->arr) ids.push_back(int(x.num)); }
            });
            c.handle("{\"type\":\"capture\",\"on\":true}");
            for (long p = org - 24000; p < org + 200000; p += 24000) { d.play(p, std::min(p + 24000, org + 200000), org); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
            d.play(org + 200000, org + 200512, org, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            c.waitIdle(20);
            auto take = [&] { c.waitIdle(20); d.play(0, 4800, org, false); return d.play(org, org + 192000, org); };
            const std::vector<float> y0 = take();
            auto near = [&](const std::vector<float>& a, const std::vector<float>& b, double t0, double t1) { double m = 0; for (size_t i = size_t(t0 * fs); i < size_t(t1 * fs); ++i) m = std::max(m, double(std::fabs(a[i] - b[i]))); return m; };
            std::string two = "[";
            for (int i = 0; i < 2; ++i) { const JsonValue& n = ns.get("notes")->arr[size_t(i)]; char b[256]; std::snprintf(b, sizeof b, "%s{\"s\":%.7g,\"e\":%.7g,\"os\":%.7g,\"oe\":%.7g,\"c\":%.7g,\"t\":%.7g,\"dr\":%.7g}", i ? "," : "", n.number("s", 0), n.number("e", 0), n.number("os", 0), n.number("oe", 0), n.number("c", 0), n.number("t", 0), n.number("dr", 1)); two += b; }
            two += "]";
            c.handle("{\"type\":\"paste\",\"clip\":1,\"at\":1.9,\"notes\":" + two + "}");
            yp = take();
            ok(ids.size() == 2 && ns.get("notes")->arr.size() == 6, "incolla: due note nuove", double(ids.size()));
            ok(std::fabs(cents(yp, fs, 2.0, 2.4) - 60.06) < 0.04 && std::fabs(cents(yp, fs, 2.6, 3.0) - 64.06) < 0.04, "incolla: le note suonano nel punto nuovo", cents(yp, fs, 2.0, 2.4));
            ok(near(yp, y0, 0, 1.85) < 1e-6 && near(yp, y0, 3.3, 3.9) < 1e-6, "incolla: il resto non cambia di un campione", std::max(near(yp, y0, 0, 1.85), near(yp, y0, 3.3, 3.9)));
            {   // stessa forma d'onda dell'originale, spostata
                double bs = 0;
                for (long k = -60; k <= 60; ++k) { double a = 0, b = 1e-9, q = 0; for (long i = long(0.6 * fs); i < long(1.6 * fs); ++i) { const double x = y0[size_t(i)], w = yp[size_t(i + long(1.4 * fs) + k)]; a += x * w; b += x * x; q += w * w; } bs = std::max(bs, a / std::sqrt(b * q)); }
                ok(bs > 0.999, "incolla: e' la stessa voce (somiglianza)", bs);
            }
            double click = 0, ref = 0;
            for (size_t i = 1; i < yp.size(); ++i) click = std::max(click, double(std::fabs(yp[i] - yp[i - 1]))), ref = std::max(ref, double(std::fabs(y0[i] - y0[i - 1])));
            ok(click < 1.2 * ref, "incolla: nessuno scatto ai bordi (rapporto)", click / ref);
            c.handle("{\"type\":\"assist\",\"style\":{\"key\":\"hard\"},\"unlock\":true}");
            std::vector<float> z = take();
            ok(std::fabs(cents(z, fs, 2.0, 2.4) - 60) < 0.03 && std::fabs(cents(z, fs, 2.6, 3.0) - 64) < 0.03, "l'assistente intona anche le copie, dove stanno", cents(z, fs, 2.0, 2.4));
            c.handle("{\"type\":\"undo\"}");
            z = take();
            ok(near(z, yp, 0, 4) < 1e-6, "annulla: copie come prima", near(z, yp, 0, 4));
            c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[{\"id\":" + std::to_string(ids[1]) + ",\"t\":67,\"os\":2.6,\"oe\":3.3}]}");
            z = take();
            ok(std::fabs(cents(z, fs, 2.75, 3.2) - 67) < 0.05 && std::fabs(cents(z, fs, 1.2, 1.6) - 64.06) < 0.04, "copia spostata e allungata: l'originale resta", cents(z, fs, 2.75, 3.2));
            s2 = c.saveState();
            yp = z;
            c.handle("{\"type\":\"del\",\"clip\":1,\"ids\":[" + std::to_string(ids[0]) + "," + std::to_string(ids[1]) + "," + std::to_string(int(ns.get("notes")->arr[0].number("id", 0))) + "]}");
            z = take();
            ok(ns.get("notes")->arr.size() == 4 && near(z, y0, 0, 4) < 1e-6, "copie tolte: torna la ripresa di prima (le note cantate restano)", near(z, y0, 0, 4));
            c.handle("{\"type\":\"paste\",\"clip\":1,\"at\":99,\"notes\":" + two + "}");
            ok(ids.empty() && ns.get("notes")->arr.size() == 4, "incolla fuori dalla ripresa: rifiutato");
            c.detachUi();
        }
        CoristaCore r("TEST");
        ok(r.loadState(s2), "progetto con copie riletto");
        r.prepare(fs, 1024, 2);
        r.waitIdle(20);
        Daw e{r, fs, v, 2};
        e.play(0, 4800, org, false);
        const std::vector<float> z = e.play(org, org + 192000, org);
        double df = 0;
        for (size_t i = 0; i < z.size(); ++i) df = std::max(df, double(std::fabs(z[i] - yp[i])));
        ok(df < 0.01, "progetto con copie: stesso suono (scarto massimo)", df);
    }
    {   // copia e incolla di una nota dentro un accordo
        const std::vector<float> g = pluck(gstrum(), 6, fs);
        CoristaCore c("TEST");
        c.prepare(fs, 1024, 2);
        Daw d{c, fs, g, 2};
        JsonValue ns;
        std::vector<int> ids;
        size_t voices = 0;
        std::mutex mx;
        c.attachUi([&](const std::string& s) {
            JsonValue j; std::string e;
            if (s.size() < 9 || !JsonValue::parse(s, j, e)) return;
            std::lock_guard<std::mutex> k(mx);
            if (j.string("type") == "notes" && !j.boolean("patch", false)) ns = j;
            if (j.string("type") == "voices") voices = j.get("v")->arr.size();
            if (j.string("type") == "pasted") { ids.clear(); for (auto& x : j.get("ids")->arr) ids.push_back(int(x.num)); }
        });
        c.handle("{\"type\":\"capture\",\"on\":true}");
        for (long p = org - 24000; p < org + 300000; p += 24000) { d.play(p, p + 24000, org); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        d.play(org + 300000, org + 300512, org, false);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        c.waitIdle(40);
        auto take = [&] { c.waitIdle(30); d.play(0, 4800, org, false); return d.play(org, org + long(g.size()), org); };
        auto tone = [&](const std::vector<float>& y, double m, double a, double b) { const double f = 440 * std::pow(2, (m - 69) / 12) * 2; double s = 0, q = 0; for (long i = long(a * fs); i < long(b * fs); ++i) { const double u = .5 - .5 * std::cos(2 * M_PI * (i / fs - a) / (b - a)), p = 2 * M_PI * f * i / fs; s += u * y[size_t(i)] * std::cos(p); q += u * y[size_t(i)] * std::sin(p); } return 10 * std::log10(s * s + q * q + 1e-12); };
        const std::vector<float> y0 = take();
        const JsonValue* n = nullptr;
        for (auto& x : ns.get("notes")->arr) if (std::fabs(x.number("c", 0) - 59.32) < .1 && x.number("s", 9) < .7) n = &x;
        ok(n != nullptr, "accordi: trovata la nota da copiare");
        if (n) {
            char b[256];
            std::snprintf(b, sizeof b, "[{\"s\":%.7g,\"e\":%.7g,\"os\":%.7g,\"oe\":%.7g,\"c\":%.7g,\"t\":61}]", n->number("s", 0), n->number("e", 0), n->number("os", 0), n->number("oe", 0), n->number("c", 0));
            const double at = n->number("os", 0) + 1.3;
            const size_t k0 = ns.get("notes")->arr.size();
            c.handle("{\"type\":\"paste\",\"clip\":1,\"at\":" + std::to_string(at) + ",\"notes\":" + b + "}");
            const std::vector<float> y = take();
            ok(ns.get("notes")->arr.size() == k0 + 1 && voices == k0 + 1, "accordi: nota incollata, con la sua curva", double(voices));
            const double lv = tone(y, 61, 1.9, 2.6) - tone(y0, 59.064, .6, 1.3);
            ok(std::fabs(lv) < 2.5, "accordi: la copia suona forte come l'originale (dB)", lv);
            double far = 0;
            for (size_t i = 0; i < size_t(1.4 * fs); ++i) far = std::max(far, double(std::fabs(y[i] - y0[i])));
            ok(far < 1e-6, "accordi: l'originale non cambia", far);
            CoristaCore r("TEST");
            r.loadState(c.saveState());
            r.prepare(fs, 1024, 2);
            r.waitIdle(40);
            Daw e{r, fs, g, 2};
            e.play(0, 4800, org, false);
            const std::vector<float> z = e.play(org, org + long(g.size()), org);
            double df = 0;
            for (size_t i = 0; i < z.size(); ++i) df = std::max(df, double(std::fabs(z[i] - y[i])));
            ok(df < 0.03, "accordi con copie: stesso suono dopo la riapertura", df);
            c.handle("{\"type\":\"undo\"}");
            const std::vector<float> w = take();
            far = 0;
            for (size_t i = 0; i < w.size(); ++i) far = std::max(far, double(std::fabs(w[i] - y0[i])));
            ok(far < 1e-5, "accordi: annulla l'incolla", far);
        }
        c.detachUi();
    }
    {   // timeline: prima dello zero, dopo ore, metro e loop
        for (long o2 : {-96000L, 48000L * 7200 + 12347}) {
            CoristaCore c("TEST");
            c.prepare(fs, 1024, 2);
            Daw d{c, fs, v, 2};
            c.handle("{\"type\":\"capture\",\"on\":true}");
            for (long p = o2 - 24000; p < o2 + 200000; p += 24000) { d.play(p, std::min(p + 24000, o2 + 200000), o2); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
            d.play(o2 + 200000, o2 + 200512, o2, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            c.waitIdle(20);
            c.handle("{\"type\":\"edit\",\"clip\":1,\"notes\":[]}");
            CoristaCore r("TEST");
            r.loadState(c.saveState());
            r.prepare(fs, 1024, 2);
            r.waitIdle(20);
            Daw e{r, fs, v, 2};
            e.play(o2 - 9600, o2 - 4800, o2, false);
            std::vector<float> z = e.play(o2, o2 + 192000, o2);
            ok(std::fabs(cents(z, fs, 1.2, 1.6) - 64.06) < 0.04, o2 < 0 ? "ripresa che parte prima dello zero della timeline" : "ripresa a due ore dall'inizio", cents(z, fs, 1.2, 1.6));
            r.handle("{\"type\":\"reset\"}");
            r.waitIdle(20);
            e.play(o2 - 9600, o2 - 4800, o2, false);
            z = e.play(o2, o2 + 192000, o2);
            double df = 0;
            for (size_t i = 0; i < z.size(); ++i) df = std::max(df, double(std::fabs(z[i] - v[i])));
            ok(df < 1e-6, "riaperta: allineata al campione", df);
        }
        CoristaCore c("TEST");
        c.prepare(fs, 1024, 2);
        std::vector<JsonValue> ev;
        std::mutex mx;
        c.attachUi([&](const std::string& s) { JsonValue j; std::string e; if (s.find("\"type\":\"t\"") != std::string::npos && JsonValue::parse(s, j, e)) { std::lock_guard<std::mutex> g(mx); ev.push_back(j); } });
        std::vector<float> l(4800, 0.f);
        const float* in[2] = {l.data(), l.data()};
        float* o[2] = {l.data(), l.data()};
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 8; ++k) {  // blocchi lunghi 100 ms, in tempo reale: la posizione deve scorrere lo stesso
            Transport tp; tp.valid = tp.playing = true; tp.samplePos = 480000 + k * 4800; tp.bpm = 90; tp.ppq = tp.samplePos / fs * 1.5; tp.hasPpq = true;
            tp.sigNum = 6; tp.sigDen = 8; tp.bar = 15; tp.hasBar = true; tp.loop = true; tp.loopStart = 12; tp.loopEnd = 24;
            c.process(in, o, 2, 4800, tp);
            std::this_thread::sleep_until(t0 + std::chrono::milliseconds(100 * (k + 1)));
        }
        std::lock_guard<std::mutex> g(mx);
        double back = 0, mus = 0;
        int seen = 0;
        for (size_t i = 1; i < ev.size(); ++i) if (ev[i].boolean("play", false) && ev[i - 1].boolean("play", false)) { back = std::max(back, ev[i - 1].number("pos", 0) - ev[i].number("pos", 0)); mus = std::max(mus, std::fabs(ev[i].number("ppq", 0) - 1.5 * ev[i].number("pos", 0))); ++seen; }
        ok(seen > 15 && back < 0.02, "il punto di lettura scorre senza tornare indietro (s)", back);
        ok(mus < 1e-6, "battiti e secondi sempre coerenti", mus);
        const JsonValue& q = ev.back();
        ok(q.get("sig") && q.get("sig")->arr.size() == 2 && q.get("sig")->arr[0].num == 6 && q.number("bar", 0) == 15 && q.get("loop") && q.get("loop")->arr[1].num == 24, "metro, battuta e loop arrivano all'interfaccia");
        c.detachUi();
    }
    {   // stati rovinati: nessun danno
        CoristaCore c("TEST");
        ok(!c.loadState("{nope"), "stato illeggibile rifiutato");
        ok(c.loadState("{\"clips\":[{\"id\":1,\"file\":\"../../x.wav\",\"notes\":[]},{\"id\":2,\"file\":\"manca.wav\",\"notes\":[]}]}"), "percorsi strani ignorati, file mancante segnalato");
        c.prepare(fs, 512, 1);
        ok(c.waitIdle(10), "nessun blocco con l'audio mancante");
    }
    std::filesystem::remove_all(dir);
    std::printf(bad ? "\n%d PROVE FALLITE\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
