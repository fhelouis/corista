// FCP CORISTA - sintesi sincrona al periodo (famiglia TD-PSOLA, Moulines e Charpentier 1990), scritta da zero:
//  - riferimenti di periodo frazionari, propagati per correlazione (niente tremolio sulle note acute);
//  - grani letti con interpolazione a seno cardinale, finestre che sommano a uno;
//  - il timbro (formanti) resta fermo perche' si sposta la distanza fra i periodi, non il loro contenuto;
//  - dopo lo spostamento ogni armonica torna sull'inviluppo misurato nell'originale (fra due armoniche ai lati di una
//    formante i grani si cancellano: senza questa correzione le note acute si svuotano), con lo stesso volume di prima;
//  - consonanti e respiri non hanno altezza e passano come sono;
//  - dove non c'e' nessuna modifica si copiano i campioni originali.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>

#include "corista/Corista.h"
#include "corista/Fft.h"
#include "Bend.h"

namespace corista {
std::vector<double> bendCurve(const std::vector<double>& p, double hs, const Note& n) {
    // componente lenta: media gaussiana (sigma 75 ms), normalizzata ai bordi
    const double mv = n.target - n.center, sg = 0.075 / hs;
    const int R = int(0.22 / hs);
    std::vector<double> g(size_t(R) + 1), d(p.size());
    for (int i = 0; i <= R; ++i) g[size_t(i)] = std::exp(-0.5 * i * i / (sg * sg));
    for (size_t i = 0; i < p.size(); ++i) {
        double sw = 0, sv = 0;
        for (int q = -R; q <= R; ++q) {
            const long j = long(i) + q;
            if (j < 0 || j >= long(p.size())) continue;
            const double w = g[size_t(std::abs(q))];
            sw += w;
            sv += w * p[size_t(j)];
        }
        const double slow = sv / sw, fast = p[i] - slow;
        d[i] = mv + (slow - n.center) * (n.drift - 1) + fast * (n.vibrato - 1);
    }
    return d;
}
namespace {
// seno cardinale con finestra di Kaiser, 16 punti, 512 fasi
constexpr int kTaps = 16, kPhases = 512;
const std::vector<float>& sincTable() {
    static const std::vector<float> T = [] {
        std::vector<float> t(size_t((kPhases + 1) * kTaps));
        auto i0 = [](double x) { double s = 1, k = 1; for (int i = 1; i < 30; ++i) { k *= (x / 2 / i) * (x / 2 / i); s += k; } return s; };
        const double beta = 8;
        for (int p = 0; p <= kPhases; ++p) {
            const double fr = double(p) / kPhases;
            double sum = 0;
            double v[kTaps];
            for (int k = 0; k < kTaps; ++k) {
                const double x = k - (kTaps / 2 - 1) - fr, u = x / (kTaps / 2);
                const double s = std::fabs(x) < 1e-12 ? 1 : std::sin(M_PI * x) / (M_PI * x);
                v[k] = std::fabs(u) < 1 ? s * i0(beta * std::sqrt(1 - u * u)) / i0(beta) : 0;
                sum += v[k];
            }
            for (int k = 0; k < kTaps; ++k) t[size_t(p * kTaps + k)] = float(v[k] / sum);
        }
        return t;
    }();
    return T;
}
inline float readAt(const float* x, long n, double pos, const float* T) {
    const double fl = std::floor(pos);
    const long i = long(fl);
    const double ph = (pos - fl) * kPhases;
    const int p = int(ph);
    const float a = float(ph - p);
    const float *h0 = T + p * kTaps, *h1 = h0 + kTaps;
    const long b = i - (kTaps / 2 - 1);
    float s = 0;
    if (p == 0 && a == 0) return i >= 0 && i < n ? x[i] : 0.f;
    if (p >= kPhases) return i + 1 >= 0 && i + 1 < n ? x[i + 1] : 0.f;
    if (b >= 0 && b + kTaps <= n) {
        const float* q = x + b;
        for (int k = 0; k < kTaps; ++k) s += q[k] * (h0[k] + a * (h1[k] - h0[k]));
    } else {
        for (int k = 0; k < kTaps; ++k) { const long j = b + k; if (j >= 0 && j < n) s += x[j] * (h0[k] + a * (h1[k] - h0[k])); }
    }
    return s;
}

double smooth01(double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); }

// Spostamento in semitoni per fotogramma (0 dove non si tocca)
std::vector<float> shiftCurve(const Track& t, const std::vector<Note>& notes) {
    const size_t F = t.frames();
    const double hs = t.hop / t.fs;
    std::vector<float> d(F, 0.f);
    struct Sp { size_t a, b; };
    std::vector<Sp> sp(notes.size(), Sp{0, 0});
    for (size_t k = 0; k < notes.size(); ++k) {
        const Note& n = notes[k];
        const size_t a = size_t(std::max(0L, std::lround(n.s / hs))), b = std::min(F, size_t(std::max(0L, std::lround(n.e / hs))));
        if (b <= a) continue;
        sp[k] = {a, b};
        const double mv = n.target - n.center;
        if (mv == 0 && n.drift == 1 && n.vibrato == 1) continue;
        std::vector<double> p(b - a);
        for (size_t i = a; i < b; ++i) p[i - a] = t.midi[i] > 0 ? t.midi[i] : (i > a ? p[i - a - 1] : n.center);
        const std::vector<double> q = bendCurve(p, hs, n);
        for (size_t i = 0; i < q.size(); ++i) d[a + i] = float(q[i]);
    }
    // passaggi fra note attaccate: lo scalino fra i due spostamenti si distribuisce sulla durata di glide
    for (size_t k = 1; k < notes.size(); ++k) {
        const Sp A = sp[k - 1], B = sp[k];
        if (A.b <= A.a || B.b <= B.a || B.a > A.b + 4) continue;
        const double J = d[B.a] - d[A.b - 1];
        if (std::fabs(J) < 1e-6) continue;
        for (size_t i = A.b; i < B.a; ++i) d[i] = d[A.b - 1];
        const long h = long(std::lround(0.5 * notes[k].glide / 1000 / hs));
        if (h < 1) continue;
        const long hl = std::min<long>(h, long(A.b - A.a) / 2), hr = std::min<long>(h, long(B.b - B.a) / 2), c = long(B.a);
        for (long i = std::max<long>(long(A.a), c - hl); i < c; ++i) d[size_t(i)] += float(J * 0.5 * smooth01(1 - (double(c - i) - 0.5) / hl));
        for (long i = c; i < std::min<long>(long(B.b), c + hr); ++i) d[size_t(i)] -= float(J * 0.5 * smooth01(1 - (double(i - c) + 0.5) / hr));
    }
    return d;
}

// mappa del tempo a tratti lineari
struct TimeMap {
    std::vector<double> s, o;
    bool identity = true;
    static double ev(const std::vector<double>& X, const std::vector<double>& Y, double x) {
        const size_t i = std::clamp<size_t>(size_t(std::upper_bound(X.begin(), X.end(), x) - X.begin()), 1, X.size() - 1);
        const double dx = X[i] - X[i - 1];
        return Y[i - 1] + (dx > 0 ? (x - X[i - 1]) * (Y[i] - Y[i - 1]) / dx : 0);
    }
    double out(double x) const { return identity ? x : ev(s, o, x); }
    double src(double x) const { return identity ? x : ev(o, s, x); }
};
TimeMap buildMap(const std::vector<Note>& notes, double fs, double len) {
    TimeMap m;
    for (const Note& n : notes) if (n.timeEdited()) m.identity = false;
    if (m.identity) return m;
    m.s.push_back(0);
    m.o.push_back(0);
    auto add = [&](double s, double o) {
        s = std::min(s * fs, len - 1);
        o = std::min(o * fs, len - 1);
        if (s < m.s.back() + 0.002 * fs) return;
        // mai piu' veloce di 8 volte ne' all'indietro
        m.s.push_back(s);
        m.o.push_back(std::max(o, m.o.back() + (s - m.s[m.s.size() - 2]) / 8));
    };
    for (const Note& n : notes) { add(n.s, n.os); add(n.e, n.oe); }
    m.s.push_back(len);
    m.o.push_back(std::max(len, m.o.back() + 1));
    return m;
}

// Correzione dell'inviluppo: y (gia' normalizzato) si aggiorna sul posto nei fotogrammi spostati.
// shift(s) e form(s): spostamento e formanti (semitoni) alla posizione s dell'originale; src: tempo d'uscita -> originale.
void matchEnvelope(const Audio& a, Audio& y, const Track& t, const std::vector<char>& touched,
                   const std::function<double(double)>& shift, const std::function<double(double)>& form, const std::function<double(double)>& src) {
    const long n = long(a[0].size());
    const double fs = t.fs;
    int N = 1024;
    while (N < fs * 0.036) N *= 2;
    const int H = N / 4, B = N / 2 + 1;
    RealFft fft(N);
    std::vector<double> w(static_cast<size_t>(N)), bi(static_cast<size_t>(N)), bo(static_cast<size_t>(N)), tmp(static_cast<size_t>(N));
    for (int i = 0; i < N; ++i) w[size_t(i)] = 0.5 - 0.5 * std::cos(2 * M_PI * i / N);
    std::vector<cplx> X(static_cast<size_t>(B)), Y(static_cast<size_t>(B)), Z(static_cast<size_t>(B));
    std::vector<std::vector<float>> add(a.size(), std::vector<float>(size_t(n), 0.f));
    const double norm = 1 / 1.5;  // somma di hann^2 con passo N/4
    auto harm = [&](const std::vector<cplx>& S, double f0, int K) {  // livello (dB) di ogni armonica: energia nella sua fetta
        std::vector<double> v(size_t(K) + 1, -200);
        const double bin = fs / N;
        for (int k = 1; k <= K; ++k) {
            const double lo = (k - 0.5) * f0 / bin, hi = (k + 0.5) * f0 / bin;
            double e = 1e-20;
            for (int q = std::max(1, int(std::ceil(lo))); q <= std::min(B - 1, int(hi)); ++q) e += std::norm(S[size_t(q)]);
            v[size_t(k)] = 10 * std::log10(e);
        }
        return v;
    };
    std::vector<double> g(static_cast<size_t>(B));
    for (long c = 0; c < n + N / 2; c += H) {
        if (c >= n || !touched[size_t(c)]) continue;
        const double s = src(double(c)), fr = std::clamp(s / t.hop, 0.0, double(t.frames() - 1));
        const size_t f = size_t(std::lround(fr));
        if (t.midi[f] <= 0) continue;
        const double sh = shift(s), fo = form(s);
        if (std::fabs(sh) < 0.02 && fo == 0) continue;
        const double f0 = 440 * std::pow(2.0, (t.midi[f] - 69) / 12), f1 = f0 * std::pow(2.0, sh / 12), ff = std::pow(2.0, fo / 12);
        const double top = std::min(0.46 * fs, 11000.0);
        const int K0 = int(top / f0), K1 = int(top / f1);
        if (K0 < 3 || K1 < 3) continue;
        const long si = long(std::lround(s)) - N / 2, so = c - N / 2;
        for (int i = 0; i < N; ++i) {
            double p = 0, q = 0;
            const long j = si + i, k = so + i;
            for (size_t h = 0; h < a.size(); ++h) { if (j >= 0 && j < n) p += a[h][size_t(j)]; if (k >= 0 && k < n) q += y[h][size_t(k)]; }
            bi[size_t(i)] = p * w[size_t(i)];
            bo[size_t(i)] = q * w[size_t(i)];
        }
        fft.forward(bi.data(), X.data());
        fft.forward(bo.data(), Y.data());
        const std::vector<double> hi = harm(X, f0, K0), ho = harm(Y, f1, K1);
        std::vector<double> co(size_t(K1) + 1, 0);
        double ei = 0, eo = 0;
        for (int k = 1; k <= K0; ++k) ei += std::pow(10.0, hi[size_t(k)] / 10);
        for (int k = 1; k <= K1; ++k) {
            const double u = std::clamp(k * f1 / (f0 * ff), 1.0, double(K0)), fl = std::floor(u);
            const double want = hi[size_t(fl)] + (u - fl) * (hi[std::min(size_t(K0), size_t(fl) + 1)] - hi[size_t(fl)]);
            co[size_t(k)] = std::clamp(want - ho[size_t(k)], -15.0, 15.0);
            eo += std::pow(10.0, (ho[size_t(k)] + co[size_t(k)]) / 10);
        }
        const double lev = std::clamp(10 * std::log10(ei / std::max(eo, 1e-20)), -6.0, 6.0);  // stesso volume della nota originale
        for (int q = 0; q < B; ++q) {
            const double u = q * (fs / N) / f1;
            double db;
            if (u >= K1) db = (co[size_t(K1)] + lev) * std::max(0.0, 1 - (u - K1) / 4);
            else if (u <= 1) db = co[1] + lev;
            else { const int k = int(u); db = co[size_t(k)] + (u - k) * (co[size_t(k) + 1] - co[size_t(k)]) + lev; }
            g[size_t(q)] = std::pow(10.0, db / 20) - 1;
        }
        for (size_t h = 0; h < a.size(); ++h) {
            if (a.size() > 1) {
                for (int i = 0; i < N; ++i) { const long k = so + i; bo[size_t(i)] = k >= 0 && k < n ? y[h][size_t(k)] * w[size_t(i)] : 0; }
                fft.forward(bo.data(), Y.data());
            }
            for (int q = 0; q < B; ++q) Z[size_t(q)] = Y[size_t(q)] * g[size_t(q)];
            fft.inverse(Z.data(), tmp.data());
            for (int i = 0; i < N; ++i) { const long k = so + i; if (k >= 0 && k < n) add[h][size_t(k)] += float(tmp[size_t(i)] * w[size_t(i)] * norm); }
        }
    }
    // la correzione vive solo dove il suono e' stato rifatto, con un bordo di 4 ms
    const long R = long(0.004 * fs);
    std::vector<float> m(size_t(n), 0.f);
    long d = 0;
    for (long i = 0; i < n; ++i) { d = touched[size_t(i)] ? d + 1 : 0; m[size_t(i)] = float(std::min(1.0, double(d) / R)); }
    d = 0;
    for (long i = n; i-- > 0;) { d = touched[size_t(i)] ? d + 1 : 0; m[size_t(i)] = std::min(m[size_t(i)], float(std::min(1.0, double(d) / R))); }
    for (size_t h = 0; h < a.size(); ++h) for (long i = 0; i < n; ++i) y[h][size_t(i)] += add[h][size_t(i)] * m[size_t(i)];
}
}  // namespace

namespace {
std::vector<Note> originals(const std::vector<Note>& notes) { std::vector<Note> v; for (const Note& n : notes) if (!n.copy) v.push_back(n); return v; }
// copie attaccate fra loro come nell'originale: si rifanno insieme, con consonanti e passaggi
std::vector<std::vector<Note>> copyRuns(const std::vector<Note>& notes) {
    std::vector<Note> v;
    for (const Note& n : notes) if (n.copy) v.push_back(n);
    std::stable_sort(v.begin(), v.end(), [](const Note& a, const Note& b) { return a.os < b.os; });
    std::vector<std::vector<Note>> r;
    for (const Note& n : v) {
        if (!r.empty()) {
            const Note& p = r.back().back();
            const double gs = n.s - p.e, go = n.os - p.oe;
            if (gs > -0.002 && gs < 0.4 && go > -0.002 && std::fabs(go - gs) < 0.15) { r.back().push_back(n); continue; }
        }
        r.push_back({n});
    }
    return r;
}
}  // namespace
bool covered(const std::vector<Note>& notes, const Note& n) {
    if (n.copy) return false;
    double c = 0;
    for (const Note& o : notes) if (o.copy) c += std::max(0.0, std::min(o.oe, n.oe) - std::max(o.os, n.os));
    return c > 0.6 * (n.oe - n.os);
}
std::vector<float> copyCurve(const Track& t, const std::vector<Note>& notes, const Note& n) {
    const double hs = t.hop / t.fs;
    for (const auto& r : copyRuns(notes)) for (const Note& q : r) if (q.id == n.id) {
        const std::vector<float> c = outputCurve(t, [&] { std::vector<Note> v = r; for (Note& x : v) x.copy = false; return v; }());
        const size_t a = std::min(c.size(), size_t(n.s / hs)), b = std::min(c.size(), size_t(std::ceil(n.e / hs)) + 1);
        return std::vector<float>(c.begin() + long(a), c.begin() + long(std::max(a, b)));
    }
    return {};
}
std::vector<float> outputCurve(const Track& t, const std::vector<Note>& all) {
    const std::vector<Note> notes = originals(all);
    std::vector<float> d = shiftCurve(t, notes);
    for (size_t i = 0; i < d.size(); ++i) d[i] = t.midi[i] > 0 ? t.midi[i] + d[i] : 0.f;
    return d;
}

Marks findMarks(const Audio& a, const Track& t) {
    Marks m;
    if (a.empty() || a[0].empty()) return m;
    const long n = long(a[0].size());
    std::vector<float> x(a[0]);
    if (a.size() > 1) for (long i = 0; i < n; ++i) x[size_t(i)] = 0.5f * (x[size_t(i)] + a[1][size_t(i)]);
    const double fs = t.fs;
    const size_t F = t.frames();
    auto per = [&](double pos) {
        const double f = std::clamp(pos / t.hop, 0.0, double(F - 1));
        const size_t i = size_t(f);
        const float p = t.midi[i], q = i + 1 < F ? t.midi[i + 1] : 0;
        const double mm = p > 0 && q > 0 ? p + (q - p) * (f - double(i)) : p > 0 ? p : q;
        return mm > 0 ? fs / (440.0 * std::pow(2.0, (mm - 69) / 12)) : 0.0;
    };
    // passo con la correlazione massima attorno al periodo atteso
    auto step = [&](double pos, double T, int dir) {
        const long c = long(std::lround(pos)), W = long(T), L0 = long(T * 0.88), L1 = long(std::ceil(T * 1.12));
        if (c - W - dir * 0 < 0 || c + W >= n) return T;
        double best = -2;
        long bl = 0;
        std::vector<double> r(size_t(L1 - L0 + 3), -2);
        double e0 = 1e-12;
        for (long i = -W; i < W; ++i) e0 += double(x[size_t(c + i)]) * x[size_t(c + i)];
        for (long L = L0 - 1; L <= L1 + 1; ++L) {
            const long o = c + dir * L;
            if (o - W < 0 || o + W >= n) continue;
            double s = 0, e = 1e-12;
            const float *p = &x[size_t(c - W)], *q = &x[size_t(o - W)];
            for (long i = 0; i < 2 * W; ++i) { s += double(p[i]) * q[i]; e += double(q[i]) * q[i]; }
            const double v = s / std::sqrt(e0 * e) - 0.15 * std::fabs(double(L) - T) / T;
            r[size_t(L - L0 + 1)] = v;
            if (L >= L0 && L <= L1 && v > best) { best = v; bl = L; }
        }
        if (best < 0.4) return T;
        const double l = r[size_t(bl - L0)], v = r[size_t(bl - L0 + 1)], h = r[size_t(bl - L0 + 2)], den = l - 2 * v + h;
        return double(bl) + (l > -2 && h > -2 && den < -1e-12 ? std::clamp(0.5 * (l - h) / den, -0.5, 0.5) : 0.0);
    };
    auto fill = [&](double from, double to) {  // tratto senza altezza: un riferimento ogni 5 ms circa
        const long k = std::max(1L, std::lround((to - from) / t.hop));
        for (long i = 1; i < k; ++i) {
            m.pos.push_back(from + (to - from) * double(i) / double(k));
            m.per.push_back((to - from) / double(k));
            m.voiced.push_back(0);
        }
    };
    m.pos.push_back(0);
    m.per.push_back(t.hop);
    m.voiced.push_back(0);
    for (size_t i = 0; i < F;) {
        if (t.midi[i] <= 0) { ++i; continue; }
        size_t j = i, pk = i;
        double bs = -1e9;
        for (; j < F && t.midi[j] > 0; ++j) { const double s = t.db[j] + 12 * t.conf[j]; if (s > bs) bs = s, pk = j; }
        const double a0 = std::max(double(i) * t.hop - t.hop * 0.5, m.pos.back() + t.hop * 0.5), b0 = std::min(double(n - 2), double(j - 1) * t.hop + t.hop * 0.5);
        double c = double(pk) * t.hop;
        const double T0 = per(c);
        {   // ancora sul picco del periodo
            long b = long(c);
            float bv = -1;
            for (long k = std::max(0L, long(c - T0 / 2)); k <= std::min(n - 1, long(c + T0 / 2)); ++k)
                if (std::fabs(x[size_t(k)]) > bv) bv = std::fabs(x[size_t(k)]), b = k;
            c = double(b);
        }
        std::vector<std::pair<double, double>> v;
        for (double p = c; p > a0;) { const double T = per(p); if (T <= 0) break; v.push_back({p, T}); p -= step(p, T, -1); }
        std::reverse(v.begin(), v.end());
        for (double p = c;;) { const double T = per(p); if (T <= 0) break; p += step(p, T, 1); if (p >= b0) break; v.push_back({p, per(p) > 0 ? per(p) : T}); }
        if (!v.empty() && v.front().first > m.pos.back() + 2) {
            fill(m.pos.back(), v.front().first);
            for (size_t k = 0; k < v.size(); ++k) {
                const double nx = k + 1 < v.size() ? v[k + 1].first - v[k].first : v[k].second;
                m.pos.push_back(v[k].first);
                m.per.push_back(nx);
                m.voiced.push_back(1);
            }
        }
        i = j;
    }
    if (double(n) > m.pos.back() + 2) {
        fill(m.pos.back(), double(n));
        m.pos.push_back(double(n));
        m.per.push_back(t.hop);
        m.voiced.push_back(0);
    }
    return m;
}

namespace {
Audio renderNotes(const Audio& a, const Track& t, const Marks& mk, const std::vector<Note>& notes) {
    if (a.empty() || a[0].empty() || mk.pos.size() < 2) return a;
    const long n = long(a[0].size());
    const double fs = t.fs;
    const size_t C = a.size(), F = t.frames(), M = mk.pos.size();
    const std::vector<float> d = shiftCurve(t, notes);
    const TimeMap tm = buildMap(notes, fs, double(n));
    const float* T = sincTable().data();
    std::vector<float> fm(F, 0.f);
    for (const Note& q : notes)
        if (q.formant != 0)
            for (size_t i = size_t(std::max(0.0, q.s * fs / t.hop)); i < F && double(i) * t.hop < q.e * fs; ++i) fm[i] = float(q.formant);
    auto at = [&](const std::vector<float>& c, double pos) {
        const double f = std::clamp(pos / t.hop, 0.0, double(F - 1));
        const size_t i = size_t(f);
        const double u = f - double(i);
        return i + 1 < F ? c[i] * (1 - u) + c[i + 1] * u : double(c[i]);
    };
    // 1) sequenza dei grani: (tempo d'uscita, riferimento)
    struct G { double ts; size_t i; bool same; double fr; };
    std::vector<G> gr;
    gr.reserve(M + M / 4);
    size_t i = 0;
    double ts = tm.out(mk.pos[0]);
    auto nearest = [&](double s, size_t from) {
        while (from + 1 < M && std::fabs(mk.pos[from + 1] - s) <= std::fabs(mk.pos[from] - s)) ++from;
        while (from > 0 && std::fabs(mk.pos[from - 1] - s) < std::fabs(mk.pos[from] - s)) --from;
        return from;
    };
    for (size_t guard = 0; guard < M * 12 + 1000; ++guard) {
        const double sh = mk.voiced[i] ? at(d, mk.pos[i]) : 0, fo = mk.voiced[i] ? at(fm, mk.pos[i]) : 0;
        gr.push_back({ts, i, ts == mk.pos[i] && fo == 0, fo == 0 ? 1.0 : std::pow(2.0, fo / 12)});
        if (i + 1 >= M || ts >= double(n)) break;
        if (!mk.voiced[i]) {
            size_t j = i + 1;
            while (j + 1 < M && tm.out(mk.pos[j]) <= ts + 1) ++j;
            ts = std::max(ts + 1, tm.out(mk.pos[j]));
            i = j;
            continue;
        }
        if (tm.identity && sh == 0) {  // periodo non toccato: stessa distanza dell'originale
            const bool lock = ts == mk.pos[i];
            ts = lock ? mk.pos[i + 1] : ts + (mk.pos[i + 1] - mk.pos[i]);
            ++i;
            if (!lock && !mk.voiced[i]) { while (i + 1 < M && mk.pos[i] <= gr.back().ts + 0.6 * mk.per[gr.back().i]) ++i; ts = std::max(gr.back().ts + 1, mk.pos[i]); }
            if (!lock && std::fabs(ts - mk.pos[i]) > 0.55 * mk.per[i]) i = nearest(ts, i);
            continue;
        }
        // l'altezza si legge a meta' del passo: la somma dei periodi segue la curva senza anticipi
        const double per = mk.per[i], r0 = std::pow(2.0, sh / 12);
        const double mid = std::min(double(n - 1), tm.src(ts + 0.5 * per / r0));
        const double st = per / std::pow(2.0, at(d, mid) / 12);
        const double nt = ts + std::max(8.0, st);
        const size_t j = nearest(tm.src(std::min(nt, double(n) - 1)), i);
        if (!mk.voiced[j]) {
            size_t k = std::max(j, i + 1);
            while (k + 1 < M && tm.out(mk.pos[k]) <= ts + 0.6 * st) ++k;
            i = k;
            ts = std::max(ts + 8, tm.out(mk.pos[k]));
        } else { i = j; ts = nt; }
    }
    // 2) somma dei grani
    std::vector<std::vector<float>> y(C, std::vector<float>(size_t(n), 0.f));
    std::vector<float> ws(size_t(n), 0.f);
    std::vector<char> ch(size_t(n), 0);
    for (size_t k = 0; k < gr.size(); ++k) {
        const G& g = gr[k];
        double l = k ? g.ts - gr[k - 1].ts : t.hop, r = k + 1 < gr.size() ? gr[k + 1].ts - g.ts : t.hop;
        if (mk.voiced[g.i]) {
            // salendo di tanto il grano resta lungo quanto il periodo originale; scendendo non prende il periodo vicino
            const double pa = mk.per[g.i];
            auto half = [&](double s) {
                if (s < pa) return s + (pa - s) * smooth01((pa / s - 1.06) / 0.2);
                return s < 1.25 * pa ? s : 1.25 * pa;
            };
            l = half(l);
            r = half(r);
        }
        const long b = std::max(0L, long(std::ceil(g.ts - l))), e = std::min(n - 1, long(std::floor(g.ts + r)));
        const double sp = mk.pos[g.i], off = sp - g.ts;
        const bool whole = g.fr == 1 && off == std::floor(off);
        for (long s = b; s <= e; ++s) {
            const double u = double(s) - g.ts;
            const double w = u < 0 ? 0.5 + 0.5 * std::cos(M_PI * u / l) : u > 0 ? 0.5 + 0.5 * std::cos(M_PI * u / r) : 1.0;
            ws[size_t(s)] += float(w);
            if (!g.same) ch[size_t(s)] = 1;
            if (whole) {
                const long q = s + long(off);
                if (q >= 0 && q < n) for (size_t c = 0; c < C; ++c) y[c][size_t(s)] += float(w) * a[c][size_t(q)];
            } else {
                const double q = sp + u * g.fr;
                for (size_t c = 0; c < C; ++c) y[c][size_t(s)] += float(w) * readAt(a[c].data(), n, q, T);
            }
        }
    }
    // 3) normalizzazione, guadagni, copia delle parti non toccate
    std::vector<float> gn;
    for (size_t k = 0; k < notes.size(); ++k) {
        const Note& q = notes[k];
        if (!q.mute && q.gain == 0) continue;
        if (gn.empty()) gn.assign(size_t(n), 1.f);
        double s = tm.out(q.s * fs) / fs, e = tm.out(q.e * fs) / fs;
        if (q.mute) {  // con la nota si spengono anche la consonante prima e la coda dopo
            const double pe = k ? notes[k - 1].oe : 0, ns = k + 1 < notes.size() ? notes[k + 1].os : double(n) / fs;
            s = std::max(s - 0.1, std::min(s, 0.5 * (pe + s)));
            e = std::min(e + 0.08, std::max(e, 0.5 * (ns + e)));
        }
        const double G0 = q.mute ? 0 : std::pow(10.0, q.gain / 20), R = std::min(0.008, 0.25 * (e - s)) * fs;
        for (long j = std::max(0L, long(s * fs)); j < std::min(double(n), e * fs); ++j) {
            const double u = std::min(smooth01((double(j) - s * fs) / R), smooth01((e * fs - double(j)) / R));
            gn[size_t(j)] *= float(1 + (G0 - 1) * u);
        }
    }
    bool any = false;
    for (size_t c = 0; c < C; ++c)
        for (size_t q = 0; q < size_t(n); ++q) {
            any = any || ch[q];
            y[c][q] = ch[q] ? y[c][q] / std::max(ws[q], 1.f) : a[c][q];
        }
    if (any) matchEnvelope(a, y, t, ch, [&](double s) { return at(d, s); }, [&](double s) { return at(fm, s); }, [&](double s) { return tm.src(s); });
    if (!gn.empty()) for (size_t c = 0; c < C; ++c) for (size_t q = 0; q < size_t(n); ++q) y[c][q] *= gn[q];
    return y;
}

}  // namespace

Audio render(const Audio& a, const Track& t, const Marks& mk, const std::vector<Note>& all) {
    const std::vector<Note> base = originals(all);
    Audio y = renderNotes(a, t, mk, base);
    if (base.size() == all.size() || a.empty() || a[0].empty()) return y;
    const double fs = t.fs;
    const long n = long(a[0].size()), hop = t.hop;
    for (const auto& run : copyRuns(all)) {
        const Note &A = run.front(), &B = run.back();
        // con la parte copiata vengono la consonante prima e la coda dopo, se li' la voce non ha altezza e il posto e' libero
        auto voiced = [&](double s) { const long f = std::lround(s * fs / hop); return f < 0 || f >= long(t.frames()) || t.midi[size_t(f)] > 0; };
        double pre = 0, post = 0;
        const double hs = hop / fs;
        while (pre < 0.1 && A.s - pre - hs > 0 && !voiced(A.s - pre - hs)) pre += hs;
        while (post < 0.12 && B.e + post + hs < double(n) / fs && !voiced(B.e + post + hs)) post += hs;
        for (const Note& o : all) {
            if (o.mute || covered(all, o)) continue;
            if (std::any_of(run.begin(), run.end(), [&](const Note& r) { return r.id == o.id; })) continue;
            if (o.oe <= A.os + 0.02) pre = std::min(pre, std::max(0.0, A.os - o.oe));
            if (o.os >= B.oe - 0.02) post = std::min(post, std::max(0.0, o.os - B.oe));
        }
        pre = std::min(pre, A.os);
        // ritaglio della ripresa, allineato ai fotogrammi dell'analisi, con posto in fondo se la copia e' piu' lunga
        const long f0 = std::max(0L, long((A.s - pre - 0.06) * fs) / hop), s0 = f0 * hop, s1 = std::min(n, long((B.e + post + 0.06) * fs));
        const double d0 = double(s0) / fs, sh = A.os - A.s, grow = std::max(0.0, (B.oe - A.os) - (B.e - A.s));
        const long L = s1 - s0 + long((grow + 0.1) * fs), F = L / hop + 1;
        Audio x(a.size(), std::vector<float>(size_t(L), 0.f));
        for (size_t c = 0; c < a.size(); ++c) std::copy(a[c].begin() + s0, a[c].begin() + s1, x[c].begin());
        Track u;
        u.fs = fs; u.hop = t.hop;
        u.midi.assign(size_t(F), 0.f); u.db.assign(size_t(F), -120.f); u.conf.assign(size_t(F), 0.f);
        for (long i = 0; i < F && f0 + i < long(t.frames()) && i * hop < s1 - s0; ++i) { u.midi[size_t(i)] = t.midi[size_t(f0 + i)]; u.db[size_t(i)] = t.db[size_t(f0 + i)]; u.conf[size_t(i)] = t.conf[size_t(f0 + i)]; }
        std::vector<Note> v = run;
        for (Note& q : v) { q.copy = false; q.s -= d0; q.e -= d0; q.os -= d0 + sh; q.oe -= d0 + sh; if (std::fabs(q.os - q.s) < 1e-7) q.os = q.s; if (std::fabs(q.oe - q.e) < 1e-7) q.oe = q.e; }
        Note tail;  // la coda scorre insieme all'ultima nota, senza allungarsi
        tail.s = v.back().e + std::max(0.03, post); tail.e = tail.s + 0.03;
        tail.os = v.back().oe + std::max(0.03, post); tail.oe = tail.os + 0.03;
        tail.center = tail.target = 60;
        if (v.back().oe != v.back().e) v.push_back(tail);
        const Audio z = renderNotes(x, u, findMarks(x, u), v);
        // al suo posto nell'uscita, con i bordi sfumati (6 ms)
        const long at = std::lround((d0 + sh) * fs), b = std::max(0L, long((A.os - pre) * fs)), e = std::min(n, long((B.oe + post) * fs) + 1), R = std::max(1L, std::min(long(0.006 * fs), (e - b) / 3));
        for (size_t c = 0; c < y.size(); ++c) for (long i = b; i < e; ++i) {
            const long k = i - at;
            const float w = float(smooth01(double(std::min(i - b, e - 1 - i) + 1) / double(R)));
            y[c][size_t(i)] += w * ((k >= 0 && k < L ? z[c][size_t(k)] : 0.f) - y[c][size_t(i)]);
        }
    }
    return y;
}

Audio resample(const Audio& a, double from, double to) {
    if (a.empty() || a[0].empty() || from == to || from <= 0 || to <= 0) return a;
    const long n = long(a[0].size()), m = long(std::lround(double(n) * to / from));
    const double st = from / to, cut = std::min(1.0, to / from) * 0.97;
    const int R = int(std::ceil(16 / cut));
    Audio y(a.size(), std::vector<float>(size_t(m), 0.f));
    std::vector<double> h(size_t(2 * R + 1));
    for (long i = 0; i < m; ++i) {
        const double p = double(i) * st, fl = std::floor(p), fr = p - fl;
        double sum = 0;
        for (int k = -R; k <= R; ++k) {
            const double x = k - fr, u = x / (R + 1);
            const double s = std::fabs(x) < 1e-9 ? cut : std::sin(M_PI * x * cut) / (M_PI * x);
            sum += h[size_t(k + R)] = s * (0.42 + 0.5 * std::cos(M_PI * u) + 0.08 * std::cos(2 * M_PI * u));
        }
        for (size_t c = 0; c < a.size(); ++c) {
            double s = 0;
            for (int k = -R; k <= R; ++k) { const long j = long(fl) + k; if (j >= 0 && j < n) s += h[size_t(k + R)] * a[c][size_t(j)]; }
            y[c][size_t(i)] = float(s / sum);
        }
    }
    return y;
}
}  // namespace corista
