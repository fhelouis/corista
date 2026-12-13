// FCP CORISTA - FFT radix-2 con tabelle precalcolate (nessuna allocazione durante l'uso).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only (vedi LICENSE.txt e NOTICE.txt)
#pragma once
#include <complex>
#include <vector>

namespace corista {

using cplx = std::complex<double>;

// FFT complessa di n punti (potenza di 2), sul posto, in avanti (senza scala).
class Fft {
public:
    explicit Fft(int n = 1024);
    int size() const { return n_; }
    void transform(cplx* a) const;  // in avanti
    void inverse(cplx* a) const;    // all'indietro, divide per n

private:
    int n_;
    std::vector<int> rev_;
    std::vector<cplx> tw_;
};

// FFT reale di n punti: n/2+1 bin. Usa una FFT complessa di n/2 punti.
class RealFft {
public:
    explicit RealFft(int n = 2048);
    int size() const { return n_; }
    void forward(const double* x, cplx* X);  // X[0..n/2]
    void inverse(const cplx* X, double* x);  // x[0..n-1], con la scala 1/n

private:
    int n_;
    Fft half_;
    std::vector<cplx> w_, z_;  // w_[k] = exp(-2 pi i k / n)
};

}  // namespace corista
