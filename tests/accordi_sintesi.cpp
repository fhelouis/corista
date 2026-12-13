// Prova della separazione: in accordi di strumenti veri una nota e' stonata apposta; si corregge e si confronta con lo
// stesso accordo suonato giusto. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <chrono>
#include "corista/Fft.h"
#include "strumenti.h"
// distanza fra gli spettri (solo ampiezze) di due segnali nel tratto [a, b), rispetto all'energia della nota
static double spec(const std::vector<float>& x, const std::vector<float>& y, const std::vector<float>& nt, size_t a, size_t b) {
    static RealFft f(4096);
    std::vector<double> t(4096);
    std::vector<cplx> X(2049), Y(2049), Z(2049);
    double d = 0, e = 1e-12;
    for (size_t o = a; o + 4096 <= b; o += 1024) {
        auto go = [&](const std::vector<float>& v, std::vector<cplx>& V) { for (size_t i = 0; i < 4096; ++i) t[i] = v[o + i] * (0.5 - 0.5 * std::cos(2 * M_PI * double(i) / 4096)); f.forward(t.data(), V.data()); };
        go(x, X); go(y, Y); go(nt, Z);
        for (size_t k = 1; k < 2048; ++k) { const double q = std::abs(X[k]) - std::abs(Y[k]); d += q * q; e += std::norm(Z[k]); }
    }
    return 10 * std::log10(d / e + 1e-9);
}
int main(int c, char** v) {
    const std::string dir = c > 1 ? v[1] : "build/strum";
    for (const char* nm : {"gtr", "pno", "strat", "acu", "fiati"}) {
        const auto in = loadInstr(dir + "/" + nm);
        if (in.empty()) continue;
        for (double mv : {0.4, 1.0, 3.0}) {
            double before = 0, after = 0, gone = 0, ta = 0, tr = 0; int k = 0;
            for (unsigned sd = 0; sd < 4; ++sd) {
                const double fs = 44100;
                auto ev = chordSong(300 + sd, 12, nm[0] == 'f' ? 50 : 40, 76, 8);
                std::vector<float> y(size_t(12 * fs), 0.f), t(y), o(y);
                std::vector<Note> ns;
                std::vector<char> bad;
                std::mt19937 g(sd);
                for (size_t i = 0; i < ev.size(); ++i) {
                    const bool b = i % 4 == 2;
                    playNote(y, fs, in, ev[i], unsigned(i) * 7 + sd);
                    playNote(t, fs, in, ev[i], unsigned(i) * 7 + sd, b ? mv : 0);
                    if (!b) playNote(o, fs, in, ev[i], unsigned(i) * 7 + sd);
                    Note n; n.id = int(i) + 1; n.s = n.os = ev[i].s; n.e = n.oe = ev[i].e; n.center = n.target = ev[i].midi + ev[i].cents / 100;
                    ns.push_back(n); bad.push_back(b);
                }
                std::vector<size_t> all(ns.size());
                for (size_t i = 0; i < all.size(); ++i) all[i] = i;
                const auto t0 = std::chrono::steady_clock::now();
                const auto vs = measureVoices({y}, fs, ns, all);
                const auto t1 = std::chrono::steady_clock::now();
                for (size_t i = 0; i < ns.size(); ++i) if (bad[i]) ns[i].target += mv;
                const Audio r = renderPoly({y}, fs, share(vs), ns);
                tr += std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count(); ta += std::chrono::duration<double>(t1 - t0).count();
                for (size_t i = 0; i < ns.size(); ++i) if (bad[i]) ns[i].mute = true;
                const Audio q = renderPoly({y}, fs, share(vs), ns);
                if (c > 2 && sd == 0) { WavData w; w.sampleRate = fs; std::string er; for (auto [n2, x] : {std::pair<const char*, const std::vector<float>*>{"stonato", &y}, {"corretto", &r[0]}, {"giusto", &t}, {"tolta", &q[0]}, {"senza", &o}}) { w.ch = {*x}; writeWav(std::string(v[2]) + "/" + nm + "-" + std::to_string(int(mv * 10)) + "-" + n2 + ".wav", w, 24, er); } }
                for (size_t i = 0; i < ns.size(); ++i) if (bad[i]) {
                    const size_t a = size_t(ns[i].s * fs), b = size_t(ns[i].e * fs);
                    if (b - a < 9000) continue;
                    std::vector<float> nt(y.size(), 0.f);
                    for (size_t z = a; z < b; ++z) nt[z] = y[z] - o[z];
                    before += spec(y, t, nt, a, b); after += spec(r[0], t, nt, a, b); gone += spec(q[0], o, nt, a, b); ++k;
                }
            }
            std::printf("%-6s %+.1f st: errore rispetto alla nota giusta, prima %+.1f dB, dopo %+.1f dB; nota tolta, resto %+.1f dB  (misura %.0fx, resa %.0fx)\n", nm, mv, before / k, after / k, gone / k, 48 / ta, 48 / tr);
        }
    }
}
