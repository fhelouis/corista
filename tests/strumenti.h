// Prove: pezzi di accordi costruiti con campioni di strumenti veri (presi dal disco, mai distribuiti), di cui si conosce
// ogni nota. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>

#include "corista/Corista.h"
#include "corista/Wav.h"
using namespace corista;

struct Sample { double midi; double fs; std::vector<float> x; };
struct Ev { double s, e, midi; double cents = 0; double vel = 1; };  // cents: stonatura voluta

inline double midiOf(const std::vector<float>& x, double fs) {  // altezza del campione
    const size_t b = size_t(0.05 * fs), n = std::min(x.size(), size_t(1.2 * fs));
    if (n < b + size_t(0.2 * fs)) return 0;
    const Track t = analysePitch({std::vector<float>(x.begin() + long(b), x.begin() + long(n))}, fs);
    std::vector<float> v;
    for (float m : t.midi) if (m > 0) v.push_back(m);
    if (v.size() < t.frames() / 2) return 0;
    std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
    const float md = v[v.size() / 2];
    size_t in = 0;
    for (float m : v) in += std::fabs(m - md) < 0.4f;
    return in > v.size() * 9 / 10 ? md : 0;
}
inline std::vector<Sample> loadInstr(const std::string& dir) {
    std::vector<Sample> out;
    auto push = [&](std::vector<float> x, double fs) {
        float pk = 0;
        for (float v : x) pk = std::max(pk, std::fabs(v));
        if (pk < 0.003f) return;
        size_t b = 0;
        while (b < x.size() && std::fabs(x[b]) < 0.03f * pk) ++b;
        b -= std::min(b, size_t(0.004 * fs));
        x.erase(x.begin(), x.begin() + long(b));
        double e = 0;
        const size_t m = std::min(x.size(), size_t(0.4 * fs));
        for (size_t i = 0; i < m; ++i) e += double(x[i]) * x[i];
        const float g = float(0.1 / std::sqrt(e / double(m) + 1e-12));
        for (float& v : x) v *= g;
        const double p = midiOf(x, fs);
        if (p > 0) out.push_back({p, fs, std::move(x)});
    };
    std::vector<std::filesystem::path> fl;
    for (auto& f : std::filesystem::directory_iterator(dir)) if (f.path().extension() == ".wav") fl.push_back(f.path());
    std::sort(fl.begin(), fl.end());
    for (auto& f : fl) {
        WavData w;
        std::string err;
        if (!readWav(f.string(), w, err)) continue;
        const std::vector<float>& x = w.ch[0];
        if (f.filename() != "all.wav") { push(x, w.sampleRate); continue; }
        // file unico: si taglia agli attacchi
        const size_t H = size_t(0.005 * w.sampleRate);
        std::vector<double> e(x.size() / H);
        for (size_t i = 0; i < e.size(); ++i) { double s = 1e-12; for (size_t k = 0; k < H; ++k) s += double(x[i * H + k]) * x[i * H + k]; e[i] = 10 * std::log10(s / double(H)); }
        std::vector<size_t> on;
        for (size_t i = 8; i + 8 < e.size(); ++i) {
            const double pr = *std::max_element(e.begin() + long(i) - 6, e.begin() + long(i)), nx = *std::max_element(e.begin() + long(i), e.begin() + long(i) + 8);
            if (nx - pr > 18 && nx > -50 && (on.empty() || i - on.back() > 60)) on.push_back(i);
        }
        for (size_t k = 0; k < on.size(); ++k) {
            const size_t b = on[k] * H - std::min(on[k] * H, size_t(0.01 * w.sampleRate)), q = std::min({k + 1 < on.size() ? (on[k + 1] - 3) * H : x.size(), b + size_t(5 * w.sampleRate), x.size()});
            if (q > b + size_t(0.8 * w.sampleRate)) push(std::vector<float>(x.begin() + long(b), x.begin() + long(q)), w.sampleRate);
        }
    }
    std::sort(out.begin(), out.end(), [](const Sample& a, const Sample& b) { return a.midi < b.midi; });
    return out;
}
// una nota: il campione piu' vicino riletto alla velocita' giusta (niente sintesi nostra in mezzo)
inline void playNote(std::vector<float>& y, double fs, const std::vector<Sample>& in, const Ev& v, unsigned variant, double shift = 0) {
    std::vector<const Sample*> c;
    double best = 99;
    const double m = v.midi + v.cents / 100;
    for (const Sample& s : in) best = std::min(best, std::fabs(s.midi - m));
    for (const Sample& s : in) if (std::fabs(s.midi - m) < best + 0.5) c.push_back(&s);
    const Sample& s = *c[variant % c.size()];
    const double r = std::pow(2.0, (m + shift - s.midi) / 12) * s.fs / fs;
    const size_t b = size_t(v.s * fs), n = size_t((v.e - v.s + 0.06) * fs);
    const double ek = std::sqrt(1.0);
    for (size_t i = 0; i < n && b + i < y.size(); ++i) {
        const double p = double(i) * r;
        const size_t k = size_t(p);
        if (k + 3 >= s.x.size()) break;
        const double u = p - double(k), a = k ? s.x[k - 1] : 0, q0 = s.x[k], q1 = s.x[k + 1], q2 = s.x[k + 2];
        const double z = q0 + 0.5 * u * (q1 - a + u * (2 * a - 5 * q0 + 4 * q1 - q2 + u * (3 * (q0 - q1) + q2 - a)));
        const double t = double(i) / fs, d = v.e - v.s, w = t < d ? 1 : 0.5 + 0.5 * std::cos(M_PI * (t - d) / 0.06);
        y[b + i] += float(z * w * v.vel * ek);
    }
}
// accordi a caso ma musicali: 3-5 note, basso, qualche nota passante, a volte arpeggiati
inline std::vector<Ev> chordSong(unsigned seed, double len, int lo, int hi, double maxCents) {
    std::mt19937 g(seed);
    auto rnd = [&](double a, double b) { return a + (b - a) * double(g()) / double(g.max()); };
    const int prog[4][4] = {{0, 7, 9, 5}, {9, 5, 0, 7}, {2, 7, 0, 9}, {0, 5, 7, 0}};
    const bool mino[12] = {0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1};
    const int* pr = prog[seed % 4];
    const int key = int(g() % 12);
    std::vector<Ev> v;
    double t = 0.3;
    for (int k = 0; t < len - 1; ++k) {
        const int deg = pr[k % 4], root = (key + deg) % 12, third = mino[deg] ? 3 : 4;
        const double d = rnd(0.6, 1.5);
        std::vector<int> pcs = {root, (root + third) % 12, (root + 7) % 12};
        if (rnd(0, 1) < 0.35) pcs.push_back((root + (deg == 7 ? 10 : mino[deg] ? 10 : 11)) % 12);
        std::vector<int> ns;
        for (int m = lo; m <= hi; ++m) if (m % 12 == root && rnd(0, 1) < 0.7) { ns.push_back(m); break; }
        const int c0 = lo + 8 + int(rnd(0, 8));
        for (int m = c0; m <= std::min(hi, c0 + 14) && ns.size() < 5; ++m) if (std::find(pcs.begin(), pcs.end(), m % 12) != pcs.end() && (ns.empty() || m - ns.back() > 1) && rnd(0, 1) < 0.85) ns.push_back(m);
        const double ar = rnd(0, 1) < 0.35 ? rnd(0.08, 0.16) : rnd(0, 1) < 0.5 ? 0.012 : 0.0;
        for (size_t i = 0; i < ns.size(); ++i) { const double s = t + ar * double(i); if (t + d - s > 0.25) v.push_back({s, t + d - 0.03, double(ns[i]), rnd(-maxCents, maxCents), rnd(0.6, 1.2)}); }
        t += d;
    }
    return v;
}
inline Voices share(const std::vector<Voice>& v) { Voices o; for (const Voice& x : v) o.push_back(std::make_shared<const Voice>(x)); return o; }
