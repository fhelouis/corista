// FCP CORISTA - strumento sintetico a piu' note (corda pizzicata) per le prove sugli accordi: di ogni nota si sa tutto.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <cmath>
#include <random>
#include <vector>
struct Ev { double s, e, midi, vel; };
inline std::vector<float> pluck(const std::vector<Ev>& ev, double len, double fs, unsigned seed = 1) {
    std::vector<float> y(size_t(len * fs), 0.f);
    std::mt19937 g{seed};
    std::uniform_real_distribution<double> u(0, 1);
    for (const Ev& n : ev) {
        const double f0 = 440 * std::pow(2, (n.midi - 69) / 12), B = 1.2e-4;
        const long a = long(n.s * fs), b = std::min(long(y.size()), long((n.e + 0.15) * fs));
        for (int h = 1; h <= 30; ++h) {
            const double f = f0 * h * std::sqrt(1 + B * h * h);
            if (f > 0.42 * fs || f > 9000) break;
            const double am = n.vel * std::pow(h, -1.25) * std::fabs(std::sin(M_PI * h * 0.18)) * (0.8 + 0.4 * u(g)), ta = 1.6 / (1 + 0.12 * h), ph = 2 * M_PI * u(g);
            for (long i = a; i < b; ++i) {
                const double t = double(i - a) / fs, r = t > n.e - n.s ? std::exp(-(t - n.e + n.s) / 0.03) : 1;
                y[size_t(i)] += float(0.25 * am * std::exp(-t / ta) * r * std::min(1.0, t / 0.002) * std::sin(ph + 2 * M_PI * f * t));
            }
        }
        for (long i = a; i < std::min(b, a + long(0.008 * fs)); ++i) y[size_t(i)] += float(0.03 * n.vel * (u(g) - 0.5) * std::exp(-double(i - a) / (0.002 * fs)));  // plettro
    }
    return y;
}
// giro in Sol: accordi pieni con qualche nota stonata
inline std::vector<Ev> gstrum() {
    std::vector<Ev> v;
    const double C[4][4] = {{43, 59, 62, 67}, {40, 55, 59, 64}, {48, 55, 60, 64}, {50, 57, 62, 66}};
    const double off[4][4] = {{0, .32, 0, -.1}, {0, 0, -.28, 0}, {.05, 0, .35, 0}, {0, -.3, 0, .12}};
    for (int k = 0; k < 4; ++k) for (int i = 0; i < 4; ++i) v.push_back({0.3 + 1.3 * k + 0.012 * i, 0.3 + 1.3 * k + 1.2, C[k][i] + off[k][i], 0.9 - 0.08 * i});
    return v;
}
