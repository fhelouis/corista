// FCP CORISTA - voce sintetica per le prove: se ne conoscono altezza, formanti e note.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <random>

#include "corista/Corista.h"
using namespace corista;
struct N { double s, e, m; };
// treno di impulsi con fase continua -> 4 formanti; "s" di rumore fra le frasi
inline Audio sing(const std::vector<N>& ns, double len, double fs, double vib, double noiseDb = -70, double fixedPk = 0, double* pkOut = nullptr) {
    const size_t n = size_t(len * fs);
    Audio a(1, std::vector<float>(n, 0.f));
    std::mt19937 g(7);
    std::normal_distribution<double> nd;
    std::vector<double> x(n, 0);
    double ph = 0;
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / fs;
        double m = 0, am = 0;
        for (size_t k = 0; k < ns.size(); ++k) if (t >= ns[k].s && t < ns[k].e) {
            m = ns[k].m;
            const double u = t - ns[k].s;
            if (k && ns[k].s - ns[k - 1].e < 1e-6 && u < 0.05) m = ns[k - 1].m + (m - ns[k - 1].m) * (0.5 - 0.5 * std::cos(M_PI * u / 0.05));
            m += vib * std::sin(2 * M_PI * 5.5 * u) * std::min(1.0, u / 0.2);
            const bool ls = k && ns[k].s - ns[k - 1].e < 1e-6, rs = k + 1 < ns.size() && ns[k + 1].s - ns[k].e < 1e-6;
            am = std::min(ls ? 1 : std::min(1.0, u / 0.02), rs ? 1 : std::min(1.0, (ns[k].e - t) / 0.03));
        }
        if (m > 0) {
            const double f = 440 * std::pow(2, (m - 69) / 12);
            ph += f / fs;
            double s = 0;  // somma di armoniche limitata in banda, pendenza glottale
            const int H = std::min(60, int(0.45 * fs / f));
            for (int h = 1; h <= H; ++h) s += std::cos(2 * M_PI * h * ph) / std::pow(h, 1.1);
            x[i] = s * am;
        } else if (std::fmod(t, 1.0) < 0.1) x[i] = 0.5 * nd(g);
    }
    const double F[4] = {650, 1200, 2600, 3500}, B[4] = {70, 90, 140, 200};
    std::vector<double> y(x);
    for (int k = 0; k < 4; ++k) {
        const double r = std::exp(-M_PI * B[k] / fs), c = -2 * r * std::cos(2 * M_PI * F[k] / fs);
        double z1 = 0, z2 = 0;
        for (auto& v : y) { const double o = v * (1 + c + r * r) - c * z1 - r * r * z2; z2 = z1; z1 = o; v = o; }
    }
    double pk = 0;
    for (double v : y) pk = std::max(pk, std::fabs(v));
    if (pkOut) *pkOut = pk;
    if (fixedPk > 0) pk = fixedPk;
    for (size_t i = 0; i < n; ++i) a[0][i] = float(0.5 * y[i] / pk + nd(g) * std::pow(10, noiseDb / 20));
    return a;
}
inline double med(std::vector<double> v) { if (v.empty()) return 1e9; std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
