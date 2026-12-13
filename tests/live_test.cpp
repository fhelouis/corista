// FCP CORISTA - prove dell'intonazione dal vivo su voce sintetica. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <chrono>
#include <cstdio>
#include "canto.h"
#include "corista/Live.h"
#include "corista/Wav.h"
static int bad = 0;
static void ok(bool c, const char* w, double v = 0) { std::printf("%s  %-62s %.4g\n", c ? "ok  " : "FAIL", w, v); if (!c) ++bad; }
int main(int ac, char** av) {
    for (double fs : {44100.0, 48000.0, 96000.0}) for (double oct : {-12.0, 0.0}) {
        std::printf("--- %.0f Hz, %s\n", fs, oct < 0 ? "voce bassa" : "voce alta");
        std::vector<N> ns = {{0.2, 0.7, 60.35}, {0.7, 1.2, 62.25}, {1.2, 1.6, 63.70}, {1.6, 2.2, 65.3}, {2.4, 2.9, 66.75}, {2.9, 3.3, 64.3}, {3.3, 3.7, 61.75}, {3.7, 4.6, 60.3}};
        for (auto& q : ns) q.m += oct;
        const Audio a = sing(ns, 5, fs, 0.15);
        LiveTuner t;
        t.prepare(fs);
        LiveSettings s;
        s.mask = scaleInfo(0).mask; s.speed = 0;
        std::vector<float> y(a[0].size());
        const auto t0 = std::chrono::steady_clock::now();
        double dl = 0, dm = 0; int k = 0;
        for (size_t i = 0; i < y.size(); i += 64) { const float* in[1] = {&a[0][i]}; float* out[1] = {&y[i]}; t.process(in, out, 1, int(std::min<size_t>(64, y.size() - i)), s); dl += t.delayMs(); dm = std::max(dm, t.delayMs()); ++k; }
        const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const Track ty = analysePitch({y}, fs);
        const int want[] = {60, 62, 64, 65, 67, 64, 62, 60};
        std::vector<double> e;
        int off = 0, tot = 0;
        for (size_t q = 0; q < ns.size(); ++q) for (size_t f = 0; f < ty.frames(); ++f) { const double x = ty.timeOf(f); if (x < ns[q].s + 0.06 || x > ns[q].e - 0.03) continue; ++tot; const double d = std::fabs(ty.midi[f] - want[q] - oct); if (ty.midi[f] <= 0 || d > 0.5) ++off; else e.push_back(d * 100); }
        ok(med(e) < 4, "altezza in uscita, errore mediano (centesimi)", med(e));
        ok(off < tot / 40, "fotogrammi fuori nota (%)", 100.0 * off / tot);
        ok(dl / k < 7, "ritardo medio (ms)", dl / k);
        ok(el / 5 < 0.1, "tempo di calcolo (% di un processore)", 100 * el / 5);
        float jp = 0, ja = 0;
        for (size_t i = 1; i < y.size(); ++i) jp = std::max(jp, std::fabs(y[i] - y[i - 1])), ja = std::max(ja, std::fabs(a[0][i] - a[0][i - 1]));
        ok(jp < 1.35f * ja, "nessuno scatto (salto massimo fra campioni, rispetto all'originale)", jp / ja);
        // livello stabile
        double ea = 0, ey = 0;
        for (size_t i = 0; i < y.size(); ++i) ea += double(a[0][i]) * a[0][i], ey += double(y[i]) * y[i];
        ok(std::fabs(10 * std::log10(ey / ea)) < 0.6, "stesso volume (dB)", 10 * std::log10(ey / ea));
        if (ac > 1 && fs == 48000) { WavData w; w.sampleRate = fs; w.ch = {y}; std::string er; writeWav(std::string(av[1]) + (oct < 0 ? "/live-basso.wav" : "/live-alto.wav"), w, 24, er); }
        // scala intera e nota gia' giusta: lettura ferma, campioni identici con un piccolo ritardo
        LiveTuner u;
        u.prepare(fs);
        s.amount = 0;
        for (size_t i = 0; i < y.size(); i += 64) { const float* in[1] = {&a[0][i]}; float* out[1] = {&y[i]}; u.process(in, out, 1, int(std::min<size_t>(64, y.size() - i)), s); }
        double df = 0;
        const size_t D = 5;
        for (size_t i = D; i < y.size(); ++i) df = std::max(df, double(std::fabs(y[i] - a[0][i - D])));
        ok(df < 2e-6 && u.delayMs() < 0.2, "a zero correzione passa la voce com'e' (ritardo, ms)", u.delayMs());
    }
    std::printf(bad ? "\n%d PROVE FALLITE\n" : "\nTutte le prove superate\n", bad);
    return bad ? 1 : 0;
}
