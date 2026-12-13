// FCP CORISTA - intonazione dal vivo (vedi Live.h). Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "corista/Live.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace corista {
namespace {
constexpr double kMinD = 4, kHome = 6;  // campioni: quelli che servono all'interpolazione, e il ritardo a riposo
}
void LiveTuner::prepare(double fs) {
    fs_ = fs > 0 ? fs : 48000;
    int n = 4096;
    while (n < fs_ * 0.12) n *= 2;
    mask_ = n - 1;
    for (auto& b : b_) b.assign(size_t(n), 0.f);
    m_.assign(size_t(n), 0.f);
    dec_ = std::max(1, int(fs_ / 11000));
    hop_ = std::max(16, int(fs_ * 0.0027));
    const double fd = fs_ / dec_;
    lmin_ = int(fd / 1000);
    lmax_ = int(std::ceil(fd / 68));
    wl_ = int(fd * 0.017);
    ds_.assign(size_t(wl_ + lmax_ + 4), 0.f);
    df_.assign(size_t(lmax_ + 4), 0.f);
    const int L = dec_ * 4 + 1;  // passabasso prima di diradare
    fir_.assign(size_t(L), 0.f);
    double s = 0;
    for (int i = 0; i < L; ++i) { const double x = i - L / 2, u = 0.5 + 0.5 * std::cos(2 * M_PI * x / (L + 1)); fir_[size_t(i)] = float(u * (x == 0 ? 1 : std::sin(M_PI * x / dec_ * 0.8) / (M_PI * x / dec_ * 0.8))); s += fir_[size_t(i)]; }
    for (float& v : fir_) v /= float(s);
    reset();
}
void LiveTuner::reset() {
    for (auto& b : b_) std::fill(b.begin(), b.end(), 0.f);
    std::fill(m_.begin(), m_.end(), 0.f);
    w_ = 0; cnt_ = 0; per_ = conf_ = sung_ = tuned_ = cand_ = corr_ = od_ = 0;
    d_ = avg_ = kHome;
    jump_ = lost_ = fade_ = 0; note_ = -1000; ratio_ = 1; voiced_ = false;
}
float LiveTuner::read(int c, double d) const {
    const double p = double(w_) - d;
    const long long i = (long long)(std::floor(p));
    const float u = float(p - double(i));
    const float* b = b_[c].data();
    const float a = b[size_t((i - 1) & mask_)], x = b[size_t(i & mask_)], y = b[size_t((i + 1) & mask_)], z = b[size_t((i + 2) & mask_)], q = b[size_t((i - 2) & mask_)], r = b[size_t((i + 3) & mask_)];
    // Lagrange a 6 punti
    const float A = u + 2, B = u + 1, C = u, D = u - 1, E = u - 2, F = u - 3;
    return q * (B * C * D * E * F / -120) + a * (A * C * D * E * F / 24) + x * (A * B * D * E * F / -12) + y * (A * B * C * E * F / 12) + z * (A * B * C * D * F / -24) + r * (A * B * C * D * E / 120);
}
void LiveTuner::detect() {
    const int K = int(ds_.size()), L = int(fir_.size());
    const float* m = m_.data();
    double e = 0;
    for (int i = 0; i < K; ++i) {  // ds_[0] e' il piu' recente
        const long long c = w_ - 1 - L / 2 - (long long)(i) * dec_;
        float s = 0;
        for (int k = 0; k < L; ++k) s += fir_[size_t(k)] * m[size_t((c + k - L / 2) & mask_)];
        ds_[size_t(i)] = s;
        if (i < wl_) e += double(s) * s;
    }
    double best = 0;
    bool ok = false;
    if (e / wl_ > 1e-7) {
        // YIN: differenza media cumulativa normalizzata
        double run = 0;
        int pick = 0;
        df_[0] = 1;
        for (int l = 1; l <= lmax_ + 1; ++l) {
            float s = 0;
            for (int i = 0; i < wl_; ++i) { const float v = ds_[size_t(i)] - ds_[size_t(i + l)]; s += v * v; }
            run += s;
            df_[size_t(l)] = float(s * l / (run + 1e-12));
        }
        const float th = voiced_ ? 0.22f : 0.14f;
        for (int l = std::max(2, lmin_); l <= lmax_ && !pick; ++l) if (df_[size_t(l)] < th) { while (l < lmax_ && df_[size_t(l) + 1] < df_[size_t(l)]) ++l; pick = l; }
        if (pick) {
            const float a = df_[size_t(pick) - 1], b = df_[size_t(pick)], c = df_[size_t(pick) + 1], den = a - 2 * b + c;
            const double t0 = (pick + (den > 1e-9f ? std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.f)) * dec_;
            // periodo fine a piena frequenza
            const int W = std::min(int(1.5 * t0) + 32, int(0.017 * fs_)), c0 = int(t0), r = dec_ + 1;
            double v[32];
            int bi = 0;
            const int nn = std::min(2 * r + 1, 32);
            for (int q = 0; q < nn; ++q) {
                const int l = c0 - r + q;
                double s = 0;
                for (int i = 0; i < W; ++i) { const double x = m[size_t((w_ - 1 - i) & mask_)] - m[size_t((w_ - 1 - i - l) & mask_)]; s += x * x; }
                v[q] = s;
                if (s < v[bi]) bi = q;
            }
            best = c0 - r + bi;
            if (bi > 0 && bi + 1 < nn) { const double dn = v[bi - 1] - 2 * v[bi] + v[bi + 1]; if (dn > 0) best += std::clamp(0.5 * (v[bi - 1] - v[bi + 1]) / dn, -0.5, 0.5); }
            ok = best > 8;
        }
    }
    if (!ok) {  // un buco brevissimo non spegne la nota
        if (++lost_ > 4) { voiced_ = false; sung_ = 0; note_ = -1000; }
        return;
    }
    lost_ = 0;
    const double mi = 69 + 12 * std::log2(fs_ / best / 440);
    if (voiced_ && std::fabs(mi - sung_) > 4 && jump_ < 3) {  // salto grande: si aspetta la conferma (niente guizzi d'ottava)
        jump_ = std::fabs(mi - cand_) < 1 ? jump_ + 1 : 1;
        cand_ = mi;
        return;
    }
    jump_ = 0;
    sung_ = mi;
    per_ = best;
}
void LiveTuner::process(const float* const* in, float* const* out, int nch, int n, const LiveSettings& s) {
    const int C = std::min(nch, 2);
    const double tun = s.tuning / 100;
    for (int i = 0; i < n; ++i) {
        float x[2] = {in[0][i], C > 1 ? in[1][i] : in[0][i]};
        for (float& v : x) if (!std::isfinite(v)) v = 0;
        for (int c = 0; c < C; ++c) b_[c][size_t(w_ & mask_)] = x[c];
        m_[size_t(w_ & mask_)] = 0.5f * (x[0] + x[1]);
        ++w_;
        if (++cnt_ >= hop_) {
            cnt_ = 0;
            const bool was = voiced_;
            detect();
            double want = 0;
            if (sung_ > 0 && lost_ == 0) {
                // nota: il grado piu' vicino; quella di prima resta finche' non se ne va chiaramente
                int bn = -1000;
                double bd = 99;
                for (int m = int(std::floor(sung_ - tun)) - 6; m <= int(std::floor(sung_ - tun)) + 7; ++m) {
                    if (!((s.mask >> (((m - s.root) % 12 + 12) % 12)) & 1)) continue;
                    const double d = std::fabs(sung_ - tun - m) - (m == note_ ? 0.18 : 0);
                    if (d < bd) bd = d, bn = m;
                }
                note_ = bn;
                voiced_ = true;
            }
            if (voiced_ && note_ > -1000 && sung_ > 0) want = (note_ + tun - sung_) * s.amount;
            const double dt = hop_ / fs_;
            const double k = s.speed < 1.5 ? 1 : 1 - std::exp(-dt / (s.speed * 0.001));
            if (voiced_ && !was && s.speed < 30) corr_ = want;  // attacco gia' intonato
            else corr_ += (want - corr_) * (voiced_ ? k : 0.35);
            ratio_ = std::pow(2.0, corr_ / 12);
            tuned_ = voiced_ ? sung_ + corr_ : 0;
        }
        // il punto di lettura corre a ratio_: il ritardo cala salendo di tono, cresce scendendo
        d_ -= ratio_ - 1;
        if (fade_ > 0) od_ -= ratio_ - 1;
        const double T = voiced_ && per_ > 0 ? per_ : 0.004 * fs_;
        if (fade_ <= 0) {
            const int L = std::max(16, int(std::min(T * 0.6, 0.005 * fs_)));
            const double room = kMinD + std::max(0.0, ratio_ - 1) * L + 1;
            double nd = d_;
            if (d_ < room) nd = d_ + T;
            else if (voiced_ && d_ > room + T * 1.02 + 4) nd = d_ - T;
            else if (!voiced_ && d_ > kHome + 0.5 && std::fabs(ratio_ - 1) < 1e-4) nd = kHome;  // consonanti e silenzi: si torna al ritardo minimo
            if (nd != d_ && nd >= kMinD) { od_ = d_; d_ = nd; fade_ = flen_ = L; }
        }
        d_ = std::clamp(d_, kMinD - 1, double(mask_) - 8);
        od_ = std::clamp(od_, kMinD - 1, double(mask_) - 8);
        avg_ += 0.0002 * (d_ - avg_);
        float g = 0;
        if (fade_ > 0) { g = 0.5f - 0.5f * std::cos(float(M_PI) * float(fade_) / float(flen_ + 1)); --fade_; }
        for (int c = 0; c < C; ++c) { float y = read(c, d_); if (g > 0) y += g * (read(c, od_) - y); out[c][i] = y; }
    }
}
}  // namespace corista
