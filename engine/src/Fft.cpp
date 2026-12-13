// FCP CORISTA - FFT radix-2 (vedi Fft.h)
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only (vedi LICENSE.txt e NOTICE.txt)
#include "corista/Fft.h"

#include <cmath>

namespace corista {

static const double kTwoPi = 6.28318530717958647692;

Fft::Fft(int n) : n_(n), rev_(size_t(n)), tw_(size_t(n / 2 > 0 ? n / 2 : 1)) {
    int bits = 0;
    while ((1 << bits) < n) ++bits;
    for (int i = 0; i < n; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        rev_[size_t(i)] = r;
    }
    for (int k = 0; k < n / 2; ++k) tw_[size_t(k)] = std::polar(1.0, -kTwoPi * k / n);
}

void Fft::transform(cplx* a) const {
    const int n = n_;
    for (int i = 0; i < n; ++i) if (i < rev_[size_t(i)]) std::swap(a[i], a[rev_[size_t(i)]]);
    for (int len = 2; len <= n; len <<= 1) {
        const int half = len / 2, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < half; ++k) {
                const cplx u = a[i + k], v = a[i + k + half] * tw_[size_t(k * step)];
                a[i + k] = u + v;
                a[i + k + half] = u - v;
            }
    }
}

void Fft::inverse(cplx* a) const {
    // coniugato, FFT in avanti, coniugato, scala
    for (int i = 0; i < n_; ++i) a[i] = std::conj(a[i]);
    transform(a);
    const double s = 1.0 / n_;
    for (int i = 0; i < n_; ++i) a[i] = std::conj(a[i]) * s;
}

RealFft::RealFft(int n) : n_(n), half_(n / 2), w_(size_t(n / 2 + 1)), z_(size_t(n / 2)) {
    for (int k = 0; k <= n / 2; ++k) w_[size_t(k)] = std::polar(1.0, -kTwoPi * k / n);
}

void RealFft::forward(const double* x, cplx* X) {
    const int M = n_ / 2;
    for (int i = 0; i < M; ++i) z_[size_t(i)] = cplx(x[2 * i], x[2 * i + 1]);
    half_.transform(z_.data());
    for (int k = 0; k <= M; ++k) {
        const cplx Zk = z_[size_t(k % M)], Zm = std::conj(z_[size_t((M - k) % M)]);
        const cplx xe = 0.5 * (Zk + Zm), xo = cplx(0, -0.5) * (Zk - Zm);
        X[k] = xe + w_[size_t(k)] * xo;
    }
}

void RealFft::inverse(const cplx* X, double* x) {
    const int M = n_ / 2;
    for (int k = 0; k < M; ++k) {
        const cplx a = X[k], b = std::conj(X[M - k]);
        const cplx xe = 0.5 * (a + b), xo = 0.5 * (a - b) * std::conj(w_[size_t(k)]);
        z_[size_t(k)] = xe + cplx(0, 1) * xo;
    }
    half_.inverse(z_.data());
    for (int i = 0; i < M; ++i) { x[2 * i] = z_[size_t(i)].real(); x[2 * i + 1] = z_[size_t(i)].imag(); }
}

}  // namespace corista
