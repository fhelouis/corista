// FCP CORISTA - prove sugli accordi con corde sintetiche. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <chrono>
#include <cstdio>

#include "canto.h"
#include "corde.h"
static int bad = 0;
static void ok(bool c, const char* w, double v = 0) { std::printf("%s  %-66s %.4g\n", c ? "ok  " : "FAIL", w, v); if (!c) ++bad; }
// forza di una frequenza nel tratto (dB)
static double tone(const std::vector<float>& y, double fs, double midi, int h, double a, double b) {
    const double f = 440 * std::pow(2, (midi - 69) / 12) * h * std::sqrt(1 + 1.2e-4 * h * h);
    double s = 0, c = 0, w = 0;
    for (long i = long(a * fs); i < long(b * fs); ++i) { const double u = 0.5 - 0.5 * std::cos(2 * M_PI * (double(i) / fs - a) / (b - a)), p = 2 * M_PI * f * double(i) / fs; s += u * y[size_t(i)] * std::sin(p); c += u * y[size_t(i)] * std::cos(p); w += u; }
    return 20 * std::log10(2 * std::hypot(s, c) / w + 1e-9);
}
int main() {
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        std::printf("--- %.0f Hz\n", fs);
        const auto ev = gstrum();
        const std::vector<float> x = pluck(ev, 6, fs);
        const Track t = analysePitch({x}, fs);
        std::vector<Note> ns;
        ok(looksPoly({x}, t, ns), "riconosciuti come accordi da solo", double(ns.size()));
        int got = 0;
        double ce = 0;
        for (const Ev& e : ev) for (const Note& n : ns) if (std::fabs(n.s - e.s) < 0.06 && std::fabs(n.center - e.midi) < 0.4) { ++got; break; }
        ok(got >= 14, "note trovate su 16", got);
        ok(int(ns.size()) <= got + 3, "note di troppo", double(int(ns.size()) - got));
        for (size_t i = 0; i < ns.size(); ++i) ns[i].id = int(i) + 1;
        std::vector<size_t> all(ns.size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = i;
        const auto t0 = std::chrono::steady_clock::now();
        Voices vs;
        for (Voice& v : measureVoices({x}, fs, ns, all)) vs.push_back(std::make_shared<const Voice>(std::move(v)));
        ok(vs.size() == ns.size(), "una voce per ogni nota", double(vs.size()));
        int k = 0;
        for (Note& n : ns) for (const auto& v : vs) if (v->id == n.id) { n.center = n.target = voicePitch(*v, n.s, n.e); for (const Ev& e : ev) if (std::fabs(n.s - e.s) < 0.06 && std::fabs(n.center - e.midi) < 0.4) ce += std::fabs(n.center - e.midi) * 100, ++k; }
        ok(ce / std::max(1, k) < 4, "altezza delle note, errore medio (centesimi)", ce / std::max(1, k));
        // niente toccato: campioni identici
        ok(renderPoly({x}, fs, vs, ns)[0] == x, "niente toccato: campioni identici");
        const KeyGuess g = detectKey(ns)[0];
        bool sol = true;  // Sol maggiore o la sua relativa: stesse note
        for (int m = 0; m < 12; ++m) sol = sol && Scale{g.root, scaleInfo(g.scale).mask, 0}.has(m) == Scale{7, scaleInfo(0).mask, 0}.has(m);
        ok(sol, "tonalita': le note di Sol maggiore", g.root);
        Scale sc; sc.root = 7; sc.mask = scaleInfo(0).mask;
        std::vector<Note> w = ns;
        const AssistReport r = assistPoly(vs, w, sc, stylePreset("hard"));
        ok(r.after < 2 && r.before > 5, "assistente: scarto medio dopo (centesimi)", r.after);
        bool twin = false;
        for (size_t i = 0; i < w.size(); ++i) for (size_t j = i + 1; j < w.size(); ++j) twin = twin || (std::fabs(w[i].target - w[j].target) < 0.3 && std::fabs(w[i].center - w[j].center) > 0.5 && w[j].s < w[i].e - 0.1 && w[i].s < w[j].e - 0.1);
        ok(!twin, "mai due note dell'accordo sulla stessa altezza");
        const Audio y = renderPoly({x}, fs, vs, w);
        const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        ok(el < 3, "tempo di misura e resa di 6 s (s)", el);
        // il Si del primo accordo, crescente di 32 centesimi: sparisce da li' e suona a posto
        const double A = 0.5, B = 1.3;
        ok(tone(x, fs, 59.32, 2, A, B) - tone(y[0], fs, 59.32, 2, A, B) > 9, "nota stonata: quanto cala dove stava (dB)", tone(x, fs, 59.32, 2, A, B) - tone(y[0], fs, 59.32, 2, A, B));
        ok(std::fabs(tone(y[0], fs, 59, 2, A, B) - tone(x, fs, 59.32, 2, A, B)) < 2.5, "e suona all'altezza giusta con la stessa forza (dB di differenza)", tone(y[0], fs, 59, 2, A, B) - tone(x, fs, 59.32, 2, A, B));
        ok(std::fabs(tone(y[0], fs, 43, 1, A, B) - tone(x, fs, 43, 1, A, B)) < 0.5, "il basso intonato non cambia (dB)", tone(y[0], fs, 43, 1, A, B) - tone(x, fs, 43, 1, A, B));
        // resa di un solo tratto = resa intera
        std::vector<Note> q = w;
        size_t e = 0;
        while (q[e].s < 2.8) ++e;
        q[e].target += 2;
        const Audio full = renderPoly({x}, fs, vs, q), part = renderPoly({x}, fs, vs, q, &y, q[e].s - 0.15, q[e].e + 0.4);
        double df = 0;
        for (size_t i = 0; i < x.size(); ++i) df = std::max(df, double(std::fabs(full[0][i] - part[0][i])));
        ok(df < 1e-5, "rifare solo il tratto cambiato da' lo stesso risultato", df);
        float mx = 0, my = 0;
        for (size_t i = 1; i < x.size(); ++i) mx = std::max(mx, std::fabs(x[i] - x[i - 1])), my = std::max(my, std::fabs(y[0][i] - y[0][i - 1]));
        ok(my < 1.3f * mx, "nessuno scatto (salto massimo rispetto all'originale)", my / mx);
        // nota aggiunta a mano
        Note f;
        ok(findNote({x}, fs, 1.9, 59, f) && std::fabs(f.center - 58.72) < 0.08 && std::fabs(f.s - 1.6) < 0.05, "nota cercata a mano: altezza", f.center);
        // una voce sola non diventa un accordo
        std::vector<Note> no;
        const Audio s = sing({{0.2, 0.8, 60.2}, {0.8, 1.5, 64}, {1.5, 2.4, 67.2}, {2.5, 3.4, 65}}, 4, fs, 0.2);
        ok(!looksPoly(s, analysePitch(s, fs), no), "una voce sola resta una voce");
    }
    std::printf(bad ? "\n%d PROVE FALLITE\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
