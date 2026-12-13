// FCP CORISTA - prove del motore su una voce sintetica di cui si conosce tutto (altezza, formanti, note).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

#include "canto.h"
using namespace corista;
static int bad = 0;
static void ok(bool c, const char* what, double v = 0) { std::printf("%s  %-62s %.4g\n", c ? "ok  " : "FAIL", what, v); if (!c) ++bad; }

// livello di una banda (Goertzel su finestra di Hann a passi di 20 Hz)
static double band(const std::vector<float>& x, size_t a, size_t n, double fs, double f0, double f1) {
    double p = 0;
    for (double f = f0; f < f1; f += 20) {
        double re = 0, im = 0;
        for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)); re += w * x[a + i] * std::cos(2 * M_PI * f * double(i) / fs); im += w * x[a + i] * std::sin(2 * M_PI * f * double(i) / fs); }
        p += re * re + im * im;
    }
    return 10 * std::log10(p + 1e-30);
}

int main() {
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        std::printf("--- %.0f Hz\n", fs);
        // Do maggiore, stonata di quantita' note
        const std::vector<N> ns = {{0.2, 0.7, 60.30}, {0.7, 1.2, 62.25}, {1.2, 1.6, 63.75}, {1.6, 2.2, 65.2}, {2.4, 2.9, 66.8}, {2.9, 3.3, 64.3}, {3.3, 3.7, 61.8}, {3.7, 4.6, 60.2}, {4.8, 5.4, 71.7}, {5.4, 6.2, 72.3}};
        double pk0 = 0;
        const Audio a = sing(ns, 6.6, fs, 0.25, -70, 0, &pk0);
        const Track t = analysePitch(a, fs);
        std::vector<double> er;
        int wrong = 0, tot = 0;
        for (const N& q : ns) for (size_t f = 0; f < t.frames(); ++f) {
            const double x = t.timeOf(f);
            if (x < q.s + 0.08 || x > q.e - 0.04) continue;
            ++tot;
            const double want = q.m + 0.25 * std::sin(2 * M_PI * 5.5 * (x - q.s)) * std::min(1.0, (x - q.s) / 0.2);
            if (t.midi[f] <= 0 || std::fabs(t.midi[f] - want) > 0.5) ++wrong;
            else er.push_back(std::fabs(t.midi[f] - want) * 100);
        }
        ok(med(er) < 2.5, "errore mediano di altezza (centesimi)", med(er));
        ok(wrong <= tot / 200, "fotogrammi sbagliati (%)", 100.0 * wrong / tot);
        std::vector<Note> no = segment(t);
        ok(no.size() == ns.size(), "note trovate (10)", double(no.size()));
        double wc = 0, wb = 0;
        if (no.size() == ns.size()) for (size_t i = 0; i < ns.size(); ++i) wc = std::max(wc, 100 * std::fabs(no[i].center - ns[i].m)), wb = std::max(wb, 1000 * std::fabs(no[i].s - ns[i].s));
        ok(wc < 8, "centro delle note, errore massimo (centesimi)", wc);
        ok(wb < 45, "inizio delle note, errore massimo (ms)", wb);
        const auto kg = detectKey(no);
        ok(kg[0].root == 0 && kg[0].scale == 0, "tonalita' riconosciuta: Do maggiore", kg[0].conf);
        const Marks mk = findMarks(a, t);
        const Audio id = render(a, t, mk, no);
        ok(id[0] == a[0], "nessuna modifica: campioni identici all'originale");
        // assistente rigoroso, scala di Do maggiore a 440
        Scale sc; sc.mask = scaleInfo(0).mask;
        std::vector<Note> h = no;
        const AssistReport rp = assist(t, h, sc, stylePreset("hard"));
        const int want[] = {60, 62, 64, 65, 67, 64, 62, 60, 72, 72};
        int right = 0;
        for (size_t i = 0; i < std::min<size_t>(h.size(), 10); ++i) right += std::lround(h[i].target) == want[i];
        ok(right >= 9, "note portate al grado giusto (su 10)", right);
        const Audio y = render(a, t, mk, h);
        const Track ty = analysePitch(y, fs);
        std::vector<double> e2;
        int lost = 0;
        for (const Note& q : h) for (size_t f = 0; f < ty.frames(); ++f) {
            const double x = ty.timeOf(f);
            if (x < q.s + 0.05 || x > q.e - 0.05) continue;
            if (ty.midi[f] <= 0 || std::fabs(ty.midi[f] - q.target) > 0.6) ++lost; else e2.push_back(100 * std::fabs(ty.midi[f] - q.target));
        }
        std::sort(e2.begin(), e2.end());
        ok(med(e2) < 3, "altezza ottenuta, errore mediano (centesimi)", med(e2));
        ok(!e2.empty() && e2[e2.size() * 95 / 100] < 12, "altezza ottenuta, 95 % entro (centesimi)", e2.empty() ? 99 : e2[e2.size() * 95 / 100]);
        ok(lost < int(e2.size() / 100) + 2, "fotogrammi persi nel risultato", lost);
        (void)rp;
        // spostamento di +3 e -3 semitoni: timbro fermo, livello stabile
        for (double s : {3.0, -3.0}) {
            std::vector<Note> m = no;
            for (auto& q : m) q.target = q.center + s;
            const Audio z = render(a, t, mk, m);
            // riferimento: la stessa voce (stesse formanti) cantata davvero alla nuova altezza, media sulle prime 8 note
            std::vector<N> up = ns;
            for (auto& q : up) q.m += s;
            const Audio ref = sing(up, 6.6, fs, 0.25, -70, pk0);
            double wt = 0, dl = 0;
            for (int k = 0; k < 8; ++k) {
                const size_t b = size_t((ns[size_t(k)].s + 0.1) * fs), n = size_t((ns[size_t(k)].e - ns[size_t(k)].s - 0.15) * fs);
                // differenza di bilancio fra le bande (il volume si confronta a parte, con la nota originale)
                double v[3], m = 0;
                int z1 = 0;
                for (auto q : {std::pair<double, double>{400, 1500}, {1500, 3000}, {3000, 4200}}) { v[z1] = band(z[0], b, n, fs, q.first, q.second) - band(ref[0], b, n, fs, q.first, q.second); m += v[z1++] / 3; }
                for (double q : v) wt += std::fabs(q - m) / 24;
                double ea = 0, ez = 0;
                for (size_t i = b; i < b + n; ++i) ea += double(a[0][i]) * a[0][i], ez += double(z[0][i]) * z[0][i];
                dl = std::max(dl, std::fabs(10 * std::log10(ez / ea)));
            }
            ok(wt < 2, "timbro rispetto a una voce vera a quell'altezza, media (dB)", wt);
            ok(dl < 1, "volume della nota rispetto a prima, massimo (dB)", dl);
            // purezza: energia fra le armoniche (rumore aggiunto dalla sintesi) su una nota senza vibrato
            std::vector<N> one = {{0.2, 1.8, 57.0}};
            const Audio pa = sing(one, 2.0, fs, 0, -90);
            const Track pt = analysePitch(pa, fs);
            std::vector<Note> pn = segment(pt);
            const Marks pm = findMarks(pa, pt);
            for (auto& q : pn) q.target = q.center + s, q.drift = 0, q.vibrato = 0;
            const Audio pz = render(pa, pt, pm, pn);
            const double f0 = 440 * std::pow(2, (57 + s - 69) / 12);
            double on = 0, off = 0;
            const size_t B = size_t(0.6 * fs), L = size_t(0.8 * fs);
            for (int k = 2; k < 14; ++k) for (int q = 0; q < 2; ++q) {
                const double f = f0 * (k + 0.5 * q);
                double re = 0, im = 0;
                for (size_t i = 0; i < L; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(L)); re += w * pz[0][B + i] * std::cos(2 * M_PI * f * double(i) / fs); im += w * pz[0][B + i] * std::sin(2 * M_PI * f * double(i) / fs); }
                (q ? off : on) += re * re + im * im;
            }
            ok(10 * std::log10(on / off) > 45, "armoniche sopra il rumore della sintesi (dB)", 10 * std::log10(on / off));
        }
        {   // tempo: una nota spostata di 80 ms, il resto fermo
            std::vector<Note> m = no;
            m[4].os += 0.08;
            const Audio z = render(a, t, mk, m);
            const std::vector<Note> zn = segment(analysePitch(z, fs));
            double b = 9;
            for (const Note& q : zn) b = std::min(b, std::fabs(q.s - (no[4].s + 0.08)));
            ok(b < 0.02, "nota spostata nel tempo, errore (ms)", b * 1000);
            ok(z[0].size() == a[0].size(), "la durata della ripresa non cambia");
            bool fin = true;
            for (float v : z[0]) fin = fin && std::isfinite(v) && std::fabs(v) < 1.5f;
            ok(fin, "nessun valore fuori misura");
        }
        {   // formanti e guadagno da soli: l'altezza non si muove
            std::vector<Note> m = no;
            m[3].formant = 3; m[3].gain = 6; m[7].mute = true;
            const Audio z = render(a, t, mk, m);
            const Track tz = analysePitch(z, fs);
            std::vector<double> q;
            for (size_t f = 0; f < tz.frames(); ++f) { const double x = tz.timeOf(f); if (x > 1.7 && x < 2.1 && tz.midi[f] > 0) q.push_back(std::fabs(tz.midi[f] - t.midi[f]) * 100); }
            ok(med(q) < 4, "formanti spostate, altezza ferma (centesimi)", med(q));
            double e = 0;
            for (size_t i = size_t(3.9 * fs); i < size_t(4.5 * fs); ++i) e = std::max(e, double(std::fabs(z[0][i])));
            ok(e < 1e-4, "nota in mute: silenzio", e);
        }
    }
    {   // assistente: rispetta le note toccate a mano e le note estranee cantate apposta
        std::vector<Note> v(3);
        for (int i = 0; i < 3; ++i) { v[size_t(i)].id = i; v[size_t(i)].s = v[size_t(i)].os = i * 0.5; v[size_t(i)].e = v[size_t(i)].oe = i * 0.5 + 0.45; }
        v[0].center = v[0].target = 60.3; v[1].center = 63.02; v[1].target = 61.4; v[1].locked = true; v[2].center = v[2].target = 63.03;
        Track t; t.midi.assign(400, 60); t.db.assign(400, -20); t.conf.assign(400, 1);
        Scale sc; sc.mask = scaleInfo(0).mask;
        assist(t, v, sc, stylePreset("modern"));
        ok(v[1].target == 61.4, "nota bloccata dall'utente non toccata", v[1].target);
        ok(std::fabs(v[2].target - 63) < 0.05 && (v[2].flags & fChromatic), "nota cromatica intonata: tenuta e segnalata", v[2].target);
    }
    std::printf(bad ? "\n%d PROVE FALLITE\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
