// FCP CORISTA - addestra la piccola rete che decide quali note di un accordo ci sono davvero.
// Uso: impara_accordi CARTELLA_STRUMENTI [uscita PolyNet.cpp]. I campioni restano sul computer: nel programma finiscono
// solo i pesi. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "../engine/src/PolyDetect.h"
#include "../tests/strumenti.h"
struct Ex { float f[kPolyFeat]; float y, w; int ins, song; };
struct Net {
    float m[kPolyFeat] = {}, s[kPolyFeat] = {}, a[kPolyHid][kPolyFeat + 1], b[kPolyHid + 1];
    float run(const float* f, float* h = nullptr) const {
        float z = b[kPolyHid], t[kPolyHid];
        for (int i = 0; i < kPolyHid; ++i) { float v = a[i][kPolyFeat]; for (int k = 0; k < kPolyFeat; ++k) v += a[i][k] * (f[k] - m[k]) / s[k]; t[i] = std::tanh(v); z += b[i] * t[i]; }
        if (h) std::copy(t, t + kPolyHid, h);
        return z;
    }
};
static Net train(const std::vector<Ex>& d, unsigned seed) {
    Net n;
    std::mt19937 g(seed);
    std::normal_distribution<float> nd;
    for (int k = 0; k < kPolyFeat; ++k) { double m = 0, v = 0; for (auto& e : d) m += e.f[k]; m /= double(d.size()); for (auto& e : d) v += (e.f[k] - m) * (e.f[k] - m); n.m[k] = float(m); n.s[k] = float(std::sqrt(v / double(d.size())) + 1e-3); }
    for (auto& r : n.a) for (float& v : r) v = 0.3f * nd(g);
    for (float& v : n.b) v = 0.3f * nd(g);
    const int P = kPolyHid * (kPolyFeat + 1) + kPolyHid + 1;
    std::vector<float> gr(static_cast<size_t>(P)), m1(gr), m2(gr);
    std::vector<size_t> ix(d.size());
    for (size_t i = 0; i < ix.size(); ++i) ix[i] = i;
    int t = 0;
    const int E = 60;
    for (int ep = 0; ep < E; ++ep) {
        std::shuffle(ix.begin(), ix.end(), g);
        const float lr = 0.004f * float(0.5 + 0.5 * std::cos(M_PI * ep / E)) + 1e-5f;
        for (size_t o = 0; o < ix.size(); o += 64) {
            std::fill(gr.begin(), gr.end(), 0.f);
            const size_t e = std::min(ix.size(), o + 64);
            for (size_t q = o; q < e; ++q) {
                const Ex& x = d[ix[q]];
                float h[kPolyHid];
                const float z = n.run(x.f, h), p = 1 / (1 + std::exp(-z)), r = (p - x.y) * x.w / float(e - o);
                for (int i = 0; i < kPolyHid; ++i) { const float u = r * n.b[i] * (1 - h[i] * h[i]); for (int k = 0; k < kPolyFeat; ++k) gr[size_t(i * (kPolyFeat + 1) + k)] += u * (x.f[k] - n.m[k]) / n.s[k]; gr[size_t(i * (kPolyFeat + 1) + kPolyFeat)] += u; gr[size_t(kPolyHid * (kPolyFeat + 1) + i)] += r * h[i]; }
                gr[size_t(P) - 1] += r;
            }
            ++t;
            float* w[2] = {&n.a[0][0], n.b};
            for (int i = 0; i < P; ++i) {
                float& v = i < kPolyHid * (kPolyFeat + 1) ? w[0][i] : w[1][i - kPolyHid * (kPolyFeat + 1)];
                const float q = gr[size_t(i)] + 3e-4f * v;
                m1[size_t(i)] = 0.9f * m1[size_t(i)] + 0.1f * q; m2[size_t(i)] = 0.999f * m2[size_t(i)] + 0.001f * q * q;
                v -= lr * m1[size_t(i)] / (1 - std::pow(0.9f, float(t))) / (std::sqrt(m2[size_t(i)] / (1 - std::pow(0.999f, float(t)))) + 1e-7f);
            }
        }
    }
    return n;
}
int main(int c, char** v) {
    const std::string dir = c > 1 ? v[1] : "build/strum";
    std::vector<Ex> all;
    struct Song { std::vector<Ev> ev; std::vector<PolyCand> c; };
    std::vector<std::vector<Song>> songs;
    const std::vector<std::string> nm = {"gtr", "pno", "strat", "acu", "fiati"};
    const int S = 40;
    for (size_t k = 0; k < nm.size(); ++k) {
        songs.emplace_back(S);
        if (!std::filesystem::exists(dir + "/" + nm[k])) continue;
        const auto in = loadInstr(dir + "/" + nm[k]);
        if (in.empty()) continue;
        for (int sd = 0; sd < S; ++sd) {
            const double fs = sd % 2 ? 48000 : 44100;
            const bool gt = nm[k] != "pno";
            const auto ev = chordSong(unsigned(1000 + sd * 13 + int(k) * 977), 20, nm[k] == "fiati" ? 50 : gt ? 40 : 38, gt ? 74 : 80, 45);
            std::vector<float> y(size_t(20 * fs), 0.f);
            unsigned z = 0;
            for (auto& e : ev) playNote(y, fs, in, e, z++ * 7 + unsigned(sd));
            std::mt19937 g{unsigned(sd)};
            std::normal_distribution<float> nd;
            const float nz = sd % 3 ? 2e-4f : 1.5e-3f;
            for (float& q : y) q += nz * nd(g);
            if (sd % 4 == 1) { const double T[4] = {.0297, .0371, .0411, .0437}; std::vector<float> w(y.size(), 0.f); for (double t : T) { const size_t L = size_t(t * fs); std::vector<float> b(y); for (size_t i = L; i < b.size(); ++i) b[i] += 0.72f * b[i - L]; for (size_t i = 0; i < b.size(); ++i) w[i] += 0.07f * b[i]; } for (size_t i = 0; i < y.size(); ++i) y[i] += w[i]; }
            auto cs = polyCandidates({y}, fs);
            std::vector<Ex> ex;
            for (auto& q : cs) { Ex e{}; std::copy(q.f, q.f + kPolyFeat, e.f); e.w = 1; e.ins = int(k); e.song = sd; ex.push_back(e); }
                        for (size_t i = 0; i < cs.size(); ++i) for (auto& e : ev) if (std::fabs(cs[i].s - e.s) < 0.06 && std::fabs(cs[i].midi - e.midi - e.cents / 100) < 0.5) ex[i].y = 1;
            songs[k][size_t(sd)] = {ev, cs};
            all.insert(all.end(), ex.begin(), ex.end());
        }
        std::printf("%s: %zu campioni, %zu candidate in tutto\n", nm[k].c_str(), in.size(), all.size());
    }
    auto eval = [&](const Net& n, auto keep, const char* what) {
        for (double th : {0.3, 0.4, 0.5}) {
            int tp = 0, de = 0, tr = 0;
            for (size_t k = 0; k < songs.size(); ++k) if (keep(int(k))) for (auto& s : songs[k]) {
                std::vector<double> p;
                for (auto& q : s.c) p.push_back(1 / (1 + std::exp(-double(n.run(q.f)))));
                const auto ns = polySelect(s.c, p, th);
                std::vector<char> u(ns.size(), 0);
                for (auto& e : s.ev) for (size_t i = 0; i < ns.size(); ++i) if (!u[i] && std::fabs(ns[i].s - e.s) < 0.06 && std::fabs(ns[i].center - e.midi - e.cents / 100) < 0.5) { u[i] = 1; ++tp; break; }
                de += int(ns.size()); tr += int(s.ev.size());
            }
            std::printf("  %-24s soglia %.2f  P %.3f  R %.3f  F %.3f\n", what, th, double(tp) / std::max(1, de), double(tp) / std::max(1, tr), 2.0 * tp / std::max(1, de + tr));
        }
    };
    // convalida: ogni strumento giudicato da una rete che non l'ha mai sentito
    for (size_t k = 0; k < nm.size(); ++k) {
        std::vector<Ex> d;
        for (auto& e : all) if (e.ins != int(k)) d.push_back(e);
        if (d.size() == all.size()) continue;
        eval(train(d, 1), [&](int i) { return i == int(k); }, ("mai sentito: " + nm[k]).c_str());
    }
    const Net f = train(all, 3);
    eval(f, [](int) { return true; }, "tutti");
    if (c > 2) {
        FILE* o = std::fopen(v[2], "w");
        std::fprintf(o, "// FCP CORISTA - pesi della rete che valuta le note degli accordi (scritti da tools/impara_accordi.cpp).\n// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only\n#include <cmath>\n\n#include \"PolyDetect.h\"\nnamespace corista {\nnamespace {\n");
        auto arr = [&](const char* n, const float* p, int k) { std::fprintf(o, "const float %s[] = {", n); for (int i = 0; i < k; ++i) std::fprintf(o, "%s%.5gf", i ? (i % 12 ? ", " : ",\n    ") : "", double(p[i]) == std::floor(double(p[i])) ? double(p[i]) + 1e-5 : double(p[i])); std::fprintf(o, "};\n"); };
        arr("M", f.m, kPolyFeat); arr("S", f.s, kPolyFeat); arr("W", &f.a[0][0], kPolyHid * (kPolyFeat + 1)); arr("U", f.b, kPolyHid + 1);
        std::fprintf(o, "}  // namespace\ndouble polyScore(const PolyCand& c) {\n    double z = U[kPolyHid];\n    for (int i = 0; i < kPolyHid; ++i) {\n        double v = W[i * (kPolyFeat + 1) + kPolyFeat];\n        for (int k = 0; k < kPolyFeat; ++k) v += W[i * (kPolyFeat + 1) + k] * (c.f[k] - M[k]) / S[k];\n        z += U[i] * std::tanh(v);\n    }\n    return 1 / (1 + std::exp(-z));\n}\n}  // namespace corista\n");
        std::fclose(o);
    }
}
