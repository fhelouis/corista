// FCP CORISTA - prova del motore sugli strumenti: contrabbasso (fondamentale debole, vibrato, Si grave a 31 Hz), violino
// acuto col vibrato largo, bending della chitarra, pizzicati ripetuti, glissato. Dopo la correzione il centro della nota e'
// sulla scala e il vibrato, il bending e il glissato sono quelli suonati.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "corista/Corista.h"
using namespace corista;
static int bad = 0;
static void ok(bool c, const std::string& w, double v = 0) { std::printf("%s  %-70s %.4g\n", c ? "ok  " : "FAIL", w.c_str(), v); if (!c) ++bad; }

constexpr double fs = 48000;
// una nota: altezza nel tempo (midi), inviluppo, armoniche
struct Tone {
    double s, e;
    std::function<double(double)> pitch;  // t dall'inizio della nota -> midi
    bool pluck = false;
    std::vector<double> harm{1};
};
static Audio play(const std::vector<Tone>& ts, double len) {
    std::vector<float> x(size_t(len * fs), 0.f);
    for (const Tone& n : ts) {
        double ph = 0;
        for (size_t i = size_t(n.s * fs); i < size_t(n.e * fs) && i < x.size(); ++i) {
            const double t = double(i) / fs - n.s, d = n.e - n.s;
            ph += 440 * std::pow(2, (n.pitch(t) - 69) / 12) / fs;
            double env = std::min({1.0, t / (n.pluck ? 0.003 : 0.04), (d - t) / 0.03});
            if (n.pluck) env *= std::exp(-t / 0.6);
            double s = 0;
            for (size_t h = 0; h < n.harm.size(); ++h) s += n.harm[h] * std::sin(2 * M_PI * double(h + 1) * ph + 0.7 * double(h));
            x[i] += float(0.18 * env * s);
        }
    }
    return {x};
}
// altezza media e ampiezza del vibrato (centesimi, picco) di un'analisi fra due istanti
struct Stat { double mean = 0, vib = 0; int n = 0; };
static Stat stat(const Track& t, double a, double b) {
    std::vector<double> v;
    for (size_t f = 0; f < t.frames(); ++f) if (t.timeOf(f) > a && t.timeOf(f) < b && t.midi[f] > 0) v.push_back(t.midi[f]);
    Stat s;
    s.n = int(v.size());
    if (v.size() < 8) return s;
    for (double x : v) s.mean += x;
    s.mean /= double(v.size());
    double q = 0;
    for (double x : v) q += (x - s.mean) * (x - s.mean);
    s.vib = std::sqrt(2 * q / double(v.size())) * 100;  // sinusoide: picco = rms * radice di 2
    return s;
}
static const Note* noteAt(const std::vector<Note>& ns, double t) { for (const Note& n : ns) if (n.s <= t && n.e >= t) return &n; return nullptr; }

struct Run { Track t; std::vector<Note> notes; Audio out; Track to; AssistReport rep; };
static Run run(const Audio& a, const std::string& inst, const Scale& sc, const std::string& style = "natural") {
    Run r;
    r.t = analyseFor(a, fs, inst);
    r.notes = segmentFor(r.t, inst);
    r.rep = assistFor(r.t, r.notes, sc, stylePreset(style), inst);
    r.out = render(a, r.t, findMarks(a, r.t), r.notes);
    r.to = analyseFor(r.out, fs, inst);
    if (std::getenv("V")) for (const Note& n : r.notes) std::printf("      nota %.3f-%.3f centro %.3f bersaglio %.3f flags %d\n", n.s, n.e, n.center, n.target, int(n.flags));
    return r;
}

int main() {
    Scale cmaj;  // Do maggiore, La 440
    cmaj.root = 0;
    cmaj.mask = scaleInfo(0).mask;
    Scale chrom;
    chrom.mask = 0xFFF;
    const std::vector<double> bassH{0.25, 1, 0.8, 0.55, 0.4, 0.3, 0.2, 0.15, 0.1, 0.08, 0.06, 0.05};  // fondamentale debole
    const std::vector<double> strH{1, 0.7, 0.5, 0.4, 0.3, 0.22, 0.16, 0.12};

    // ---- contrabbasso: La1 +25 c, Mi1 -20 c, Si0 (5 corde) +18 c, con vibrato da 5 Hz di 15 centesimi
    {
        auto vib = [](double base) { return [base](double t) { return base + 0.15 * std::sin(2 * M_PI * 5 * t) * std::min(1.0, t / 0.3); }; };
        const Audio a = play({{0.3, 2.3, vib(33.25), false, bassH}, {2.5, 4.5, vib(28 - 0.20), false, bassH}, {4.7, 6.9, vib(23.18), false, bassH}}, 7.3);
        const Track voice = analysePitch(a, fs);
        ok(guessInstrument(a, fs, voice) == "bass", "contrabbasso: riconosciuto come basso");
        const Run r = run(a, "bass", chrom);
        ok(r.notes.size() == 3, "contrabbasso: tre note, il vibrato non le spezza", double(r.notes.size()));
        const double want[3] = {33, 28, 23}, at[3] = {1.3, 3.5, 5.8}, sung[3] = {33.25, 27.8, 23.18};
        for (int k = 0; k < 3; ++k) {
            const Note* n = noteAt(r.notes, at[k]);
            const std::string nm = std::string("contrabbasso ") + (k == 0 ? "La1 55 Hz" : k == 1 ? "Mi1 41 Hz" : "Si0 31 Hz");
            ok(n && std::fabs(n->center - sung[k]) < 0.05, nm + ": centro misurato (c di errore)", n ? (n->center - sung[k]) * 100 : 999);
            const Stat in = stat(r.t, at[k] - 0.6, at[k] + 0.6), out = stat(r.to, at[k] - 0.6, at[k] + 0.6);
            ok(std::fabs(out.mean - want[k]) < 0.06, nm + ": corretto sulla nota (c)", (out.mean - want[k]) * 100);
            ok(in.vib > 5 && out.vib > 0.8 * in.vib && out.vib < 1.25 * in.vib, nm + ": vibrato intatto (c dopo/prima)", out.vib / std::max(1e-9, in.vib));
        }
    }
    // ---- violino: Mi6 (1319 Hz) -30 c e La4 +20 c, vibrato da 6 Hz di 35 centesimi
    {
        auto vib = [](double base) { return [base](double t) { return base + 0.35 * std::sin(2 * M_PI * 6 * t) * std::min(1.0, t / 0.25); }; };
        const Audio a = play({{0.3, 1.8, vib(88 - 0.30), false, strH}, {2.0, 3.5, vib(69.2), false, strH}, {3.7, 5.2, vib(91.1), false, strH}}, 5.5);
        ok(guessInstrument(a, fs, analysePitch(a, fs)) == "violin", "violino: riconosciuto dalle note acute");
        const Run r = run(a, "violin", chrom);
        ok(r.notes.size() == 3, "violino: tre note col vibrato largo", double(r.notes.size()));
        const double want[3] = {88, 69, 91}, at[3] = {1.05, 2.75, 4.45};
        for (int k = 0; k < 3; ++k) {
            const Stat in = stat(r.t, at[k] - 0.5, at[k] + 0.5), out = stat(r.to, at[k] - 0.5, at[k] + 0.5);
            ok(std::fabs(out.mean - want[k]) < 0.06, std::string("violino ") + (k == 2 ? "Sol6 1568 Hz" : k ? "La4" : "Mi6") + ": sulla nota (c)", (out.mean - want[k]) * 100);
            ok(out.vib > 0.85 * in.vib && out.vib < 1.15 * in.vib, std::string("violino ") + (k == 2 ? "Sol6" : k ? "La4" : "Mi6") + ": vibrato intatto (dopo/prima)", out.vib / std::max(1e-9, in.vib));
        }
    }
    // ---- chitarra: Sol3 pizzicato, bending di un tono che arriva a La3 +15 c e resta
    {
        auto bend = [](double t) { return 55 + (t < 0.25 ? 0.0 : t < 0.40 ? (2.15 * (t - 0.25) / 0.15) : 2.15); };
        const Audio a = play({{0.3, 1.9, bend, true, strH}}, 2.2);
        const Run r = run(a, "guitar", cmaj);
        const Note* n = noteAt(r.notes, 1.2);
        ok(n != nullptr && r.notes.size() <= 2, "chitarra: il bending resta una nota", double(r.notes.size()));
        ok(n && std::fabs(n->center - 57.15) < 0.06, "chitarra: centro sul tratto fermo del bending (c)", n ? (n->center - 57.15) * 100 : 999);
        ok(n && std::fabs(n->target - 57) < 0.06, "chitarra: va sul La3", n ? n->target : 0);
        ok(n && (n->flags & fDoubt), "chitarra: segnata da controllare (bending)");
        // tutta la nota (salita del bending compresa) si sposta di quanto ha deciso l'assistente
        const double sh = n ? (n->center - n->target) * 100 : 0;
        const Stat a0 = stat(r.t, 0.62, 0.7), b0 = stat(r.to, 0.62, 0.7), a1 = stat(r.t, 0.98, 1.6), b1 = stat(r.to, 0.98, 1.6);
        ok(sh > 8 && std::fabs((a1.mean - b1.mean) * 100 - sh) < 3, "chitarra: il tratto fermo scende quanto la nota (c)", (a1.mean - b1.mean) * 100);
        ok(a0.n >= 10 && std::fabs((a0.mean - b0.mean) * 100 - sh) < 4, "chitarra: anche la salita del bending (c)", (a0.mean - b0.mean) * 100);
    }
    // ---- contrabbasso pizzicato: tre Re2 uguali uno dopo l'altro, e un glissato Re2 -> Fa2
    {
        auto at = [](double m) { return [m](double) { return m; }; };
        auto gl = [](double t) { return t < 0.4 ? 38.1 : t < 0.7 ? 38.1 + 3 * (t - 0.4) / 0.3 : 41.1; };
        const Audio a = play({{0.3, 0.9, at(38.1), true, bassH}, {0.9, 1.5, at(38.1), true, bassH}, {1.5, 2.1, at(38.1), true, bassH}, {2.4, 3.6, gl, false, bassH}}, 3.9);
        const Run r = run(a, "bass", chrom);
        int same = 0;
        for (const Note& n : r.notes) if (n.s < 2.2 && std::fabs(n.center - 38.1) < 0.1) ++same;
        ok(same == 3, "pizzicato: tre note sulla stessa altezza", same);
        // glissato: si sposta fra quanto si spostano la nota di partenza e quella d'arrivo, e resta una salita continua
        const Note *n0 = noteAt(r.notes, 2.6), *n1 = noteAt(r.notes, 3.4);
        const double s0 = n0 ? n0->center - n0->target : 9, s1 = n1 ? n1->center - n1->target : 9;
        bool inside = n0 && n1 && n0 != n1, up = true;
        double prev = -1;
        for (size_t f = 0; f < r.to.frames(); ++f) {
            const double tt = r.to.timeOf(f);
            if (tt < 2.72 || tt > 3.08 || r.to.midi[f] <= 0) continue;
            size_t g = f;  // stesso istante nell'analisi originale
            const double d = r.t.midi[g] > 0 ? r.t.midi[g] - r.to.midi[f] : 0;
            if (std::getenv("V")) std::printf("      %.3f  %.3f -> %.3f  spostato %.1f c (fra %.1f e %.1f)\n", tt, r.t.midi[g], r.to.midi[f], d * 100, s0 * 100, s1 * 100);
            // 6 c di tolleranza: su un glissato di 10 semitoni al secondo un fotogramma di 5 ms sono 5 c
            inside = inside && d > std::min(s0, s1) - 0.06 && d < std::max(s0, s1) + 0.06;
            if (prev > 0 && r.to.midi[f] < prev - 0.08) up = false;
            prev = r.to.midi[f];
        }
        ok(inside, "glissato: si sposta fra la nota di partenza e quella d'arrivo");
        ok(up, "glissato: resta una salita continua, senza scalini");
    }
    // ---- la voce non cambia: stessa analisi di prima
    {
        const Audio a = play({{0.3, 1.5, [](double t) { return 64.3 + 0.4 * std::sin(2 * M_PI * 5.5 * t); }, false, strH}}, 1.8);
        const Track t1 = analysePitch(a, fs), t2 = analyseFor(a, fs, "");
        ok(t1.midi == t2.midi, "voce: analisi identica a prima");
    }
    std::printf(bad ? "\n%d prove fallite\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
