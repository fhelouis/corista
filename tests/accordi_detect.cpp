// Prova del riconoscimento delle note negli accordi, su strumenti veri (build/strum, campioni locali).
#include <chrono>
#include "strumenti.h"
int main(int c, char** v) {
    const std::string dir = c > 1 ? v[1] : "build/strum";
    const bool verb = c > 2;
    double P = 0, R = 0;
    for (const char* nm : {"gtr", "pno", "strat", "acu"}) {
        const auto in = loadInstr(dir + "/" + nm);
        if (in.empty()) continue;
        int tp = 0, det = 0, tru = 0; double ce = 0; double tm = 0;
        for (unsigned sd = 1; sd <= 6; ++sd) {
            const double fs = 44100;
            const bool gt = nm[0] != 'p';
            const auto ev = chordSong(sd * 7 + unsigned(nm[0]), 20, gt ? 40 : 38, gt ? 72 : 79, 45);
            std::vector<float> y(size_t(20 * fs), 0.f);
            unsigned k = 0;
            for (auto& e : ev) playNote(y, fs, in, e, k++ * 7 + sd);
            const auto t0 = std::chrono::steady_clock::now();
            const auto ns = segmentPoly({y}, fs);
            tm += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::vector<char> used(ns.size(), 0);
            for (auto& e : ev) {
                int b = -1; double bd = 9;
                for (size_t i = 0; i < ns.size(); ++i) if (!used[i] && std::fabs(ns[i].s - e.s) < 0.06 && std::fabs(ns[i].center - e.midi - e.cents / 100) < 0.5 && std::fabs(ns[i].s - e.s) < bd) bd = std::fabs(ns[i].s - e.s), b = int(i);
                if (b >= 0) used[size_t(b)] = 1, ++tp, ce += std::fabs(ns[size_t(b)].center - e.midi - e.cents / 100);
                else if (verb) std::printf("  manca %s/%u %.2f-%.2f %.2f v%.2f\n", nm, sd, e.s, e.e, e.midi + e.cents / 100, e.vel);
            }
            if (verb) for (size_t i = 0; i < ns.size(); ++i) if (!used[i]) std::printf("  in piu' %s/%u %.2f-%.2f %.2f c%.2f\n", nm, sd, ns[i].s, ns[i].e, ns[i].center, ns[i].conf);
            det += int(ns.size()); tru += int(ev.size());
        }
        const double p = double(tp) / std::max(1, det), r = double(tp) / tru;
        std::printf("%-6s note %d trovate %d giuste %d  precisione %.3f  richiamo %.3f  F %.3f  altezza %.0f cent  %.1fx\n", nm, tru, det, tp, p, r, 2 * p * r / (p + r), 100 * ce / std::max(1, tp), 120 / tm);
        P += p / 4; R += r / 4;
    }
    std::printf("media F %.3f\n", 2 * P * R / (P + R));
}
