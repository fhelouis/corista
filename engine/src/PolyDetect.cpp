// FCP CORISTA - note dentro gli accordi.
// 1) picchi dello spettro (finestra lunga sotto 600 Hz, piu' corta sopra) su una scala di terzi di semitono;
// 2) scomposizione non negativa (divergenza di Kullback-Leibler) in note con le loro armoniche: il peso di ogni armonica
//    si impara dal pezzo stesso, cosi' un'ottava o una dodicesima non si confondono con le armoniche della nota sotto;
// 3) dalle attivazioni alle note: si parte dal punto piu' forte, si segue la nota avanti e indietro, si divide ai nuovi
//    attacchi, si scartano i fantasmi.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <mutex>

#include "Parallel.h"
#include "corista/Corista.h"
#include "corista/Fft.h"
#include "PolyDetect.h"

namespace corista {
namespace {
constexpr int kSub = 3;                      // suddivisioni del semitono
constexpr int kLo = 26, kHi = 98;            // note cercate (midi)
constexpr int kQ = (kHi - kLo) * kSub + 1;   // altezze
constexpr int kH = 18;                       // armoniche
constexpr int kBins = (kHi - kLo + 30) * kSub;
double hz(double m) { return 440 * std::pow(2.0, (m - 69) / 12); }
double midi(double f) { return 69 + 12 * std::log2(f / 440); }
}  // namespace

std::vector<PolyCand> polyCandidates(const Audio& a, double fs, const std::function<bool(double)>& progress) {
    std::vector<PolyCand> out;
    if (a.empty() || a[0].size() < size_t(0.1 * fs)) return out;
    const size_t n = a[0].size();
    std::vector<float> x(a[0]);
    if (a.size() > 1) for (size_t i = 0; i < n; ++i) x[i] = 0.5f * (x[i] + a[1][i]);
    const double hs = 0.010;
    const int hop = int(std::lround(hs * fs));
    const double hsec = hop / fs;
    const size_t F = n / size_t(hop) + 1;
    int N1 = 1024;
    while (N1 < 0.12 * fs) N1 *= 2;  // 8192 a 44,1 e 48 kHz
    const int N2 = N1 / 2;
    // ---- 1) picchi
    std::vector<float> P(F * size_t(kBins), 0.f), en(F, 0.f);
    auto window = [](int N) { std::vector<double> w(static_cast<size_t>(N)); for (int i = 0; i < N; ++i) w[size_t(i)] = (0.5 - 0.5 * std::cos(2 * M_PI * (i + 0.5) / N)) * 4 / N; return w; };
    const std::vector<double> w1 = window(N1), w2 = window(N2);
    std::atomic<bool> stop{false};
    std::atomic<size_t> done{0};
    parallelFor(F, 64, [&](size_t b, size_t e) {
        if (stop.load()) return;
        RealFft f1(N1), f2(N2);
        std::vector<double> buf(static_cast<size_t>(N1));
        std::vector<cplx> X(size_t(N1) / 2 + 1);
        std::vector<double> mg(size_t(N1) / 2 + 1);
        for (size_t f = b; f < e; ++f) {
            float* p = &P[f * size_t(kBins)];
            for (int pass = 0; pass < 2; ++pass) {
                const int N = pass ? N2 : N1;
                const std::vector<double>& w = pass ? w2 : w1;
                const long o = long(f) * hop - N / 2;
                for (int i = 0; i < N; ++i) { const long j = o + i; buf[size_t(i)] = j >= 0 && j < long(n) ? x[size_t(j)] * w[size_t(i)] : 0; }
                (pass ? f2 : f1).forward(buf.data(), X.data());
                const double bin = fs / N, lo = pass ? 600 : hz(kLo - 0.5), hi = pass ? std::min(0.45 * fs, hz(kLo + double(kBins) / kSub - 1)) : 600;
                const int k0 = std::max(2, int(lo / bin) - 1), k1 = std::min(N / 2 - 1, int(hi / bin) + 1);
                for (int k = k0 - 1; k <= k1 + 1 && k <= N / 2; ++k) mg[size_t(k)] = std::abs(X[size_t(k)]);
                for (int k = k0; k <= k1; ++k) {
                    const double c = mg[size_t(k)], l = mg[size_t(k) - 1], r = mg[size_t(k) + 1];
                    if (c < l || c <= r || c < 1e-6) continue;
                    const double la = std::log(l + 1e-12), lb = std::log(c), lc = std::log(r + 1e-12), d = std::clamp(0.5 * (la - lc) / (la - 2 * lb + lc), -0.5, 0.5);
                    const double fq = (k + d) * bin;
                    if (fq < lo || fq >= hi) continue;
                    const double am = std::exp(lb - 0.25 * (la - lc) * d), y = (midi(fq) - kLo) * kSub;
                    const int q = int(std::floor(y));
                    const double u = y - q, v = std::pow(am, 0.7);
                    if (q >= 0 && q < kBins) p[q] += float(v * (1 - u));
                    if (q + 1 >= 0 && q + 1 < kBins) p[q + 1] += float(v * u);
                }
            }
            double s = 0;
            for (int q = 0; q < kBins; ++q) s += p[q];
            en[f] = float(s);
        }
        if (progress && !progress(0.4 * double(done.fetch_add(e - b)) / double(F))) stop.store(true);
    });
    if (stop.load()) return out;
    // ---- 2) scomposizione
    // modello di ogni altezza: kH armoniche, ognuna larga tre passi; le alte un po' crescenti (corde rigide)
    std::vector<int> pos(size_t(kQ * kH));
    for (int q = 0; q < kQ; ++q) for (int h = 1; h <= kH; ++h) {
        const double B = 1.2e-4 * std::pow(2.0, (double(q) / kSub + kLo - 55) / 14);
        pos[size_t(q * kH + h - 1)] = int(std::lround(q + kSub * 12 * std::log2(h * std::sqrt(1 + B * h * h))));
    }
    const float sp[3] = {0.5f, 1.f, 0.5f};
    std::vector<float> A(size_t(kQ * kH));
    for (int q = 0; q < kQ; ++q) for (int h = 0; h < kH; ++h) A[size_t(q * kH + h)] = float(std::pow(h + 1.0, -0.9));
    auto norm = [&](std::vector<float>& W) { for (int q = 0; q < kQ; ++q) { float s = 0; for (int h = 0; h < kH; ++h) s += W[size_t(q * kH + h)]; for (int h = 0; h < kH; ++h) W[size_t(q * kH + h)] /= std::max(s, 1e-9f); } };
    norm(A);
    std::vector<float> H(F * size_t(kQ), 0.f);
    const int rounds = 3, iters = 14;
    for (int rd = 0; rd < rounds && !stop.load(); ++rd) {
        std::vector<float> num(size_t(kQ * kH), 0.f), den(size_t(kQ), 0.f);
        std::mutex mx;
        parallelFor(F, 32, [&](size_t b, size_t e) {
            if (stop.load()) return;
            std::vector<float> V(static_cast<size_t>(kBins)), R(static_cast<size_t>(kBins + 2)), nu(size_t(kQ * kH), 0.f), de(size_t(kQ), 0.f);
            std::vector<int> act;
            for (size_t f = b; f < e; ++f) {
                const float* p = &P[f * size_t(kBins)];
                float* h = &H[f * size_t(kQ)];
                if (en[f] < 1e-4f) { std::fill(h, h + kQ, 0.f); continue; }
                if (!rd) std::fill(h, h + kQ, en[f] / kQ);
                act.clear();
                for (int q = 0; q < kQ; ++q) if (h[q] > 1e-5f * en[f] || !rd) act.push_back(q); else h[q] = 0;
                const float eps = 2e-4f * en[f] + 1e-9f;
                for (int it = 0; it < iters; ++it) {
                    std::fill(V.begin(), V.end(), eps);
                    for (int q : act) { const float* aq = &A[size_t(q * kH)]; const int* po = &pos[size_t(q * kH)]; for (int k = 0; k < kH; ++k) { const int c = po[k]; if (c >= kBins - 1) break; const float g = h[q] * aq[k]; if (c) V[size_t(c) - 1] += sp[0] * g; V[size_t(c)] += g; V[size_t(c) + 1] += sp[2] * g; } }
                    for (int q = 0; q < kBins; ++q) R[size_t(q)] = p[q] / V[size_t(q)];
                    for (int q : act) {
                        const float* aq = &A[size_t(q * kH)]; const int* po = &pos[size_t(q * kH)];
                        float s = 0, d = 1e-9f;
                        for (int k = 0; k < kH; ++k) { const int c = po[k]; if (c >= kBins - 1) break; const float r = (c ? sp[0] * R[size_t(c) - 1] : 0) + R[size_t(c)] + sp[2] * R[size_t(c) + 1]; s += aq[k] * r; d += aq[k] * 2; if (it == iters - 1) nu[size_t(q * kH + k)] += h[q] * aq[k] * r; }
                        if (it == iters - 1) de[size_t(q)] += 2 * h[q];
                        h[q] *= s / (d + 0.02f);  // leggera preferenza per poche note
                    }
                }
            }
            std::lock_guard<std::mutex> g(mx);
            for (size_t i = 0; i < num.size(); ++i) num[i] += nu[i];
            for (size_t i = 0; i < den.size(); ++i) den[i] += de[i];
        });
        if (rd + 1 < rounds) {  // pesi delle armoniche imparati, lisciati fra note vicine (stesso strumento, timbro simile)
            std::vector<float> W(A.size());
            const int S = 7 * kSub;
            for (int q = 0; q < kQ; ++q) for (int h = 0; h < kH; ++h) {
                double s = 0, d = 0;
                for (int r = std::max(0, q - S); r <= std::min(kQ - 1, q + S); ++r) { const double w = 1 - std::fabs(double(r - q)) / (S + 1); s += w * num[size_t(r * kH + h)]; d += w * den[size_t(r)]; }
                const double prior = std::pow(h + 1.0, -0.9) / 3.3;
                double tot = 0;
                for (size_t r = 0; r < den.size(); ++r) tot += den[r];
                W[size_t(q * kH + h)] = float((s + 0.01 * tot * prior) / (d + 0.01 * tot));
            }
            norm(W);
            A.swap(W);
        }
        if (progress && !progress(0.4 + 0.6 * (rd + 1) / rounds)) stop.store(true);
    }
    if (stop.load()) return out;
    // attacchi: salita dello spettro con finestra corta, ogni 5 ms
    const int No = N1 / 8, Ho = hop / 2;
    const size_t Fo = n / size_t(Ho) + 1;
    std::vector<float> fl(Fo, 0.f);
    const int B = std::min(No / 2 - 1, int(9000 * No / fs));
    std::vector<float> L(Fo * size_t(B), 0.f);
    {
        const std::vector<double> wo = window(No);
        parallelFor(Fo, 256, [&](size_t b, size_t e) {
            RealFft ft(No);
            std::vector<double> bf(static_cast<size_t>(No));
            std::vector<cplx> X(size_t(No) / 2 + 1);
            for (size_t f = b; f < e; ++f) {
                const long o = long(f) * Ho - No / 2;
                for (int i = 0; i < No; ++i) { const long j = o + i; bf[size_t(i)] = j >= 0 && j < long(n) ? x[size_t(j)] * wo[size_t(i)] : 0; }
                ft.forward(bf.data(), X.data());
                for (int k = 0; k < B; ++k) L[f * size_t(B) + size_t(k)] = float(std::log(1 + 3000 * std::abs(X[size_t(k) + 1])));
            }
        });
        for (size_t f = 4; f < Fo; ++f) { float s = 0; for (int k = 0; k < B; ++k) s += std::max(0.f, L[f * size_t(B) + size_t(k)] - L[(f - 4) * size_t(B) + size_t(k)]); fl[f - 2] = s / float(B); }
    }
    std::vector<float> fs2(fl);
    std::nth_element(fs2.begin(), fs2.begin() + long(Fo / 2), fs2.end());
    const float fmed = fs2[Fo / 2];
    const float strong = 2.0f * fmed + 0.08f;
    // crescita delle armoniche di una nota attorno a un attacco (unita' logaritmiche)
    auto rise = [&](double q, size_t o) {
        if (o < 8 || o + 10 >= Fo) return 0.f;
        float s = 0, w = 0;
        for (int h = 1; h <= 8; ++h) {
            const int k = int(std::lround(hz(kLo + q / kSub) * h * No / fs)) - 1;
            if (k >= B - 1) break;
            float u = 0, v = 0;
            for (int d = std::max(0, k - 1); d <= k + 1; ++d) { for (size_t i = 5; i <= 8; ++i) u += L[(o + i - 1) * size_t(B) + size_t(d)] / 12; for (size_t i = 3; i <= 6; ++i) v += L[(o - i) * size_t(B) + size_t(d)] / 12; }
            s += std::clamp(u - v, -1.5f, 1.5f); w += 1;
        }
        return w > 0 ? s / w : 0.f;
    };
    // ---- 3) note
    // somma su tre passi vicini (una nota stonata cade fra due passi)
    std::vector<float> G(F * size_t(kQ));
    for (size_t f = 0; f < F; ++f) for (int q = 0; q < kQ; ++q) { const float* h = &H[f * size_t(kQ)]; G[f * size_t(kQ) + size_t(q)] = h[q] + (q ? h[q - 1] : 0) + (q + 1 < kQ ? h[q + 1] : 0); }
    std::vector<float> M(G);  // lisciata nel tempo
    for (int q = 0; q < kQ; ++q) for (size_t f = 1; f + 1 < F; ++f) M[f * size_t(kQ) + size_t(q)] = 0.25f * G[(f - 1) * size_t(kQ) + size_t(q)] + 0.5f * G[f * size_t(kQ) + size_t(q)] + 0.25f * G[(f + 1) * size_t(kQ) + size_t(q)];
    std::vector<float> es(en);
    std::nth_element(es.begin(), es.begin() + long(F * 9 / 10), es.end());
    const float ref = es[F * 9 / 10];
    const float tOn = 0.013f * ref, tOff = 0.005f * ref;
    auto at = [&](size_t f, int q) -> float& { return M[f * size_t(kQ) + size_t(q)]; };
    struct Ev { float v; size_t f; int q; };
    std::vector<Ev> pk;
    for (size_t f = 1; f + 1 < F; ++f) for (int q = 1; q + 1 < kQ; ++q) { const float v = at(f, q); if (v > tOn && v >= at(f, q - 1) && v > at(f, q + 1) && v >= at(f - 1, q) && v > at(f + 1, q)) pk.push_back({v, f, q}); }
    std::sort(pk.begin(), pk.end(), [](const Ev& p, const Ev& q) { return p.v > q.v; });
    struct Raw { size_t a, b; double q; float pk; int grp, part; };
    int grp = 0;
    std::vector<Raw> raw;
    for (const Ev& k : pk) {
        if (at(k.f, k.q) < tOn) continue;  // gia' presa
        auto walk = [&](int dir) {
            long f = long(k.f), last = f;
            int low = 0, q = k.q;
            float top = k.v;
            while (f + dir >= 0 && f + dir < long(F)) {
                f += dir;
                int bq = q;
                for (int r = std::max(0, q - 1); r <= std::min(kQ - 1, q + 1); ++r) if (at(size_t(f), r) > at(size_t(f), bq)) bq = r;
                if (std::abs(bq - k.q) <= 2) q = bq;
                const float v = at(size_t(f), q);
                if (v < std::max(tOff, 0.03f * top)) { if (++low > 4) break; } else { low = 0; last = f; }
            }
            return size_t(last);
        };
        const size_t s = walk(-1), e = walk(1);
        double sq = 0, sw = 0;
        for (size_t f = s; f <= e; ++f) for (int r = std::max(0, k.q - 2); r <= std::min(kQ - 1, k.q + 2); ++r) { const double v = H[f * size_t(kQ) + size_t(r)]; sq += v * r; sw += v; }
        // attacchi dentro la nota: la stessa altezza suonata di nuovo
        std::vector<float> c(e - s + 1);
        for (size_t f = s; f <= e; ++f) { float v = 0; for (int r = std::max(0, k.q - 1); r <= std::min(kQ - 1, k.q + 1); ++r) v = std::max(v, at(f, r)); c[f - s] = v; }
        std::vector<size_t> cut = {s};
        for (size_t i = 6; i + 6 < c.size(); ++i) {
            const float lo = *std::min_element(c.begin() + long(i) - 6, c.begin() + long(i) + 1), hi = *std::max_element(c.begin() + long(i), c.begin() + long(i) + 7);
            if (hi > 1.7f * lo + 0.5f * tOn && hi - lo > 0.3f * k.v && s + i - cut.back() > 9) {
                size_t j = i; float bd = -1;  // punto di salita piu' ripida
                for (size_t r = i - 3; r <= i + 5 && r + 2 < c.size() && r >= 2; ++r) if (c[r + 2] - c[r - 2] > bd) bd = c[r + 2] - c[r - 2], j = r;
                if (s + j > cut.back() + 8) { cut.push_back(s + j); i = j + 8; }
            }
        }
        for (size_t o = s * 2 + 12; o + 12 < e * 2 && o + 10 < Fo; ++o) {  // attacchi netti in cui crescono proprio le sue armoniche
            if (!(fl[o] > strong && fl[o] >= fl[o - 1] && fl[o] > fl[o + 1] && rise(k.q, o) > 0.3f)) continue;
            bool near = false;
            for (size_t q : cut) near = near || std::labs(long(q) - long(o / 2)) < 9;
            if (!near) cut.push_back(o / 2);
        }
        std::sort(cut.begin(), cut.end());
        cut.push_back(e + 1);
        for (size_t i = 0; i + 1 < cut.size(); ++i) {
            float m = 0;
            for (size_t f = cut[i]; f < cut[i + 1]; ++f) m = std::max(m, c[f - s]);
            if (cut[i + 1] - cut[i] >= 7 && m > tOn) raw.push_back({cut[i], cut[i + 1], sw > 0 ? sq / sw : k.q, m, grp, int(i)});
        }
        if (cut.size() > 2) raw.push_back({s, e + 1, sw > 0 ? sq / sw : k.q, k.v, grp, -1});  // e tutta intera
        ++grp;
        for (size_t f = s; f <= e; ++f) for (int r = std::max(0, k.q - 3); r <= std::min(kQ - 1, k.q + 3); ++r) at(f, r) = 0;
    }
    std::sort(raw.begin(), raw.end(), [](const Raw& p, const Raw& q) { return p.a != q.a ? p.a < q.a : p.q < q.q; });
    // caratteristiche di ogni candidata, per decidere quali note ci sono davvero
    const size_t R = raw.size();
    std::vector<float> Pa(static_cast<size_t>(kBins)), Va(static_cast<size_t>(kBins));
    for (size_t i = 0; i < R; ++i) {
        const Raw& r = raw[i];
        PolyCand c;
        // inizio: l'attacco piu' forte li' vicino (la finestra lunga anticipa)
        const long f0 = long(r.a) * 2;
        long bf = -1;
        float bv = 0, bz = 0;
        for (long f = std::max(2L, f0 - 5); f <= std::min(long(Fo) - 3, std::min(f0 + 26, long(r.b) * 2 - 8)); ++f) if (fl[size_t(f)] >= fl[size_t(f) - 1] && fl[size_t(f)] >= fl[size_t(f) + 1] && fl[size_t(f)] > strong) { const float z = std::min(fl[size_t(f)], 4 * strong) * (0.1f + std::max(0.f, rise(r.q, size_t(f)))); if (z > bz) bz = z, bv = fl[size_t(f)], bf = f; }
        const bool sharp = bf >= 0 && bv > strong;
        c.sharp = sharp;
        c.s = sharp ? double(bf) * Ho / fs : double(r.a) * hsec;
        c.e = std::min(double(n) / fs, double(r.b) * hsec);
        c.midi = kLo + r.q / kSub;
        c.grp = r.grp; c.part = r.part;
        const size_t a0 = std::min(size_t(std::lround(c.s / hsec)) + 5, r.b - 1), a1 = std::max(a0 + 1, std::min(r.b, a0 + 30));
        std::fill(Pa.begin(), Pa.end(), 0.f);
        std::fill(Va.begin(), Va.end(), 0.f);
        const float k = 1.f / float(a1 - a0);
        for (size_t f = a0; f < a1; ++f) for (int q = 0; q < kBins; ++q) Pa[size_t(q)] += k * P[f * size_t(kBins) + size_t(q)];
        std::vector<float> ha(size_t(kQ), 0.f);
        for (size_t f = a0; f < a1; ++f) for (int q = 0; q < kQ; ++q) ha[size_t(q)] += k * H[f * size_t(kQ) + size_t(q)];
        for (int q = 0; q < kQ; ++q) if (ha[size_t(q)] > 0) for (int h = 0; h < kH; ++h) { const int z = pos[size_t(q * kH + h)]; if (z >= kBins - 1) break; const float g = ha[size_t(q)] * A[size_t(q * kH + h)]; if (z) Va[size_t(z) - 1] += 0.5f * g; Va[size_t(z)] += g; Va[size_t(z) + 1] += 0.5f * g; }
        const int qi = std::clamp(int(std::lround(r.q)), 1, kQ - 2);
        auto sum3 = [&](const std::vector<float>& v, int z) { return z > 0 && z < kBins - 1 ? v[size_t(z) - 1] + v[size_t(z)] + v[size_t(z) + 1] : 0.f; };
        const float mine = ha[size_t(qi) - 1] + ha[size_t(qi)] + ha[size_t(qi) + 1] + 1e-9f;
        double own = 0, oP = 0;
        float pr[4] = {}, tot = 1e-9f;
        for (int q = 0; q < kBins; ++q) tot += Pa[size_t(q)];
        int pres = 0;
        for (int h = 0; h < 10; ++h) {
            const int z = pos[size_t(qi * kH + h)];
            if (z >= kBins - 1) break;
            const float v = mine * A[size_t(qi * kH + h)] * 2, t = sum3(Va, z), p = sum3(Pa, z);
            own += A[size_t(qi * kH + h)] * std::min(1.f, v / (t + 1e-9f));
            oP += std::min(p, v);
            if (h < 4) pr[h] = std::log(p / mine + 0.02f);
            pres += p > 0.004f * tot;
        }
        float mx = 0, rel = -6, sub = -6;
        int co = 0;
        for (size_t j = 0; j < R; ++j) {
            const Raw& o = raw[j];
            if (o.a >= r.b) break;
            if (j == i || o.grp == r.grp || o.b <= a0 || o.a >= a1 || double(std::min(o.b, a1) - std::max(o.a, a0)) < 0.5 * double(a1 - a0)) continue;
            const int qo = std::clamp(int(std::lround(o.q)), 1, kQ - 2);
            const float ho = ha[size_t(qo) - 1] + ha[size_t(qo)] + ha[size_t(qo) + 1];
            mx = std::max(mx, ho);
            co += ho > 0.3f * mine;
            for (int h = 2; h <= 12; ++h) {
                if (std::abs(pos[size_t(qo * kH + h - 1)] - qi) <= 1) rel = std::max(rel, std::log(ho / mine + 1e-3f));
                if (h <= 5 && std::abs(pos[size_t(qi * kH + h - 1)] - qo) <= 1) sub = std::max(sub, std::log(ho / mine + 1e-3f));
            }
        }
        float bef = 0, aft = 0, all = 1e-9f;
        for (int q = qi - 1; q <= qi + 1; ++q) {
            const size_t s = size_t(std::lround(c.s / hsec));
            bef = std::max(bef, H[(s > 9 ? s - 9 : 0) * size_t(kQ) + size_t(q)]);
            for (size_t f = s; f < std::min(F, s + 12); ++f) aft = std::max(aft, H[f * size_t(kQ) + size_t(q)]);
        }
        for (int q = 0; q < kQ; ++q) all += ha[size_t(q)];
        const float f[kPolyBase] = {std::log(r.pk / ref), std::log(mine / ref + 1e-4f), std::log(mine / (mx + 0.1f * mine)), std::log(mine / all + 1e-3f), float(std::log(c.e - c.s + 0.02)), float(own), float(std::log(oP / tot + 1e-3)),
                                    pr[0], pr[1], pr[2], pr[3], pres * 0.2f, rel * 0.3f, sub * 0.3f, float(co) * 0.2f, std::log((aft + 0.01f * ref) / (bef + 0.01f * ref)), std::min(3.f, bv / (fmed + 0.05f)) * 0.5f, float((c.midi - 60) / 15), float((c.midi - 60) * (c.midi - 60) / 400), mine / (r.pk + 1e-9f), rise(r.q, size_t(std::lround(c.s * fs / Ho)))};
        std::copy(f, f + kPolyBase, c.f);
        out.push_back(c);
    }
    // spettro fine di ogni candidata: dove cadono davvero i suoi picchi e quanto li dividono con le altre
    const int Nf = N1 * 2;
    const std::vector<double> wf = window(N1);
    parallelFor(R, 8, [&](size_t b, size_t e) {
        RealFft ft(Nf);
        std::vector<double> bf(static_cast<size_t>(Nf)), mg(size_t(Nf) / 2 + 1);
        std::vector<cplx> X(size_t(Nf) / 2 + 1);
        const double bin = fs / Nf;
        for (size_t i = b; i < e; ++i) {
            PolyCand& c = out[i];
            const long o = long((c.s + std::min(0.02, 0.2 * (c.e - c.s))) * fs), len = std::clamp(long((c.e - c.s) * fs), long(N1 / 2), long(N1));
            std::fill(bf.begin(), bf.end(), 0.0);
            const double sc = double(N1) / double(len);
            for (long k = 0; k < len; ++k) if (o + k < long(n)) bf[size_t(k)] = x[size_t(o + k)] * sc * wf[size_t(double(k) * sc)];
            ft.forward(bf.data(), X.data());
            double tot = 1e-9;
            for (int k = 0; k <= Nf / 2; ++k) { mg[size_t(k)] = std::abs(X[size_t(k)]); if (k * bin < 6000) tot += mg[size_t(k)] * mg[size_t(k)]; }
            tot = std::sqrt(tot * double(len) / double(N1) / 4);
            auto val = [&](double f) { const double y = f / bin; const int k = int(y); return k + 1 < Nf / 2 ? mg[size_t(k)] + (y - k) * (mg[size_t(k) + 1] - mg[size_t(k)]) : 0.0; };
            const double B = 1.2e-4 * std::pow(2.0, (c.midi - 55) / 14);
            auto fh = [&](double m, int h) { return hz(m) * h * std::sqrt(1 + B * h * h); };
            double bm = c.midi, bs = -1;
            for (double d = -0.36; d <= 0.361; d += 0.03) { double v = 0; for (int h = 1; h <= 8; ++h) v += std::sqrt(val(fh(c.midi + d, h))) / std::sqrt(h); v *= 1 - 0.15 * std::fabs(d); if (v > bs) bs = v, bm = c.midi + d; }
            c.midi = bm;
            for (int h = 1; h <= 8; ++h) {
                const double f = fh(bm, h);
                double top = 0, side = 0, fp = f;
                for (double d = -0.5; d <= 0.501; d += 0.05) { const double g = f * std::pow(2.0, d / 12), v = val(g); if (v > top) top = v, fp = g; }
                for (double d : {-1.0, 1.0}) side += 0.5 * val(f * std::pow(2.0, d / 12));
                c.f[kPolyBase + (h - 1) * 3] = float(std::log(top / tot + 1e-3) / 3);
                c.f[kPolyBase + (h - 1) * 3 + 1] = float(std::min(0.5, std::fabs(12 * std::log2(fp / f))) * 3 + 0.3 * std::log((side + 1e-3 * tot) / (top + 1e-3 * tot)));
            }
        }
    });
    for (size_t i = 0; i < R; ++i) for (int h = 1; h <= 8; ++h) {
        double w = -3;
        for (size_t j = 0; j < R; ++j) {
            if (j == i || out[j].grp == out[i].grp || out[j].s > out[i].s + 0.12 || out[j].e < out[i].s + 0.08 || std::fabs(out[j].midi - out[i].midi) < 0.45) continue;
            const double want = out[i].midi + 12 * std::log2(h);
            for (int k = 1; k <= 10; ++k) if (std::fabs(out[j].midi + 12 * std::log2(k) - want) < 0.35) w = std::max(w, double(out[j].f[1] - out[i].f[1]) - 0.25 * std::log(double(k) / h));
        }
        out[i].f[kPolyBase + (h - 1) * 3 + 2] = float(std::min(3.0, w) / 2);
    }
    return out;
}

std::vector<Note> polySelect(const std::vector<PolyCand>& c, const std::vector<double>& score, double th) {
    // i pezzi di una stessa altezza: un taglio vale solo se la nota che comincia li' e' convincente, altrimenti continua quella prima
    std::vector<size_t> ix(c.size());
    for (size_t i = 0; i < ix.size(); ++i) ix[i] = i;
    std::sort(ix.begin(), ix.end(), [&](size_t a, size_t b) { return c[a].grp != c[b].grp ? c[a].grp < c[b].grp : c[a].part < c[b].part; });
    std::vector<Note> out;
    for (size_t i = 0; i < ix.size();) {
        const int g = c[ix[i]].grp;
        double whole = 0;
        bool open = false, first = true, sharp = false;
        for (; i < ix.size() && c[ix[i]].grp == g; ++i) {
            const PolyCand& q = c[ix[i]];
            double p = score[ix[i]];
            if (q.part < 0) { whole = p; continue; }
            if (first) p = std::max(p, whole);
            const bool near = open && q.s - out.back().s < 0.11;
            if (p >= (first || !open ? th : th + 0.22) && !near) {
                Note v;
                v.s = v.os = q.s; v.e = v.oe = q.e;
                v.center = v.target = q.midi;
                v.conf = p;
                if (open && out.back().e > q.s) out.back().e = out.back().oe = q.s;
                out.push_back(v);
                open = true;
                sharp = q.sharp;
            } else if (near && (p > out.back().conf || (q.sharp && !sharp))) { out.back().s = out.back().os = q.s; out.back().e = out.back().oe = q.e; out.back().conf = std::max(p, out.back().conf); sharp = q.sharp; }  // attacco vero appena dopo
            else if (open) out.back().e = out.back().oe = std::max(out.back().e, q.e);
            first = false;
        }
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const Note& v) { return v.e - v.s < 0.06; }), out.end());
    // la stessa altezza due volte nello stesso momento: resta la piu' sicura
    std::sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.conf > b.conf; });
    std::vector<Note> k;
    for (const Note& v : out) {
        bool dup = false;
        for (const Note& o : k) dup = dup || (std::fabs(o.center - v.center) < 0.7 && std::min(o.e, v.e) - std::max(o.s, v.s) > 0.5 * std::min(o.e - o.s, v.e - v.s));
        if (!dup) k.push_back(v);
    }
    out.swap(k);
    std::sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.s != b.s ? a.s < b.s : a.center < b.center; });
    int id = 1;
    for (Note& v : out) v.id = id++;
    return out;
}

std::vector<Note> segmentPoly(const Audio& a, double fs, const std::function<bool(double)>& progress) {
    const std::vector<PolyCand> c = polyCandidates(a, fs, progress);
    std::vector<double> p;
    for (const PolyCand& q : c) p.push_back(polyScore(q));
    return polySelect(c, p, 0.42);
}

bool looksPoly(const Audio& a, const Track& t, std::vector<Note>& notes, const std::function<bool(double)>& progress) {
    float mx = -120;
    for (float d : t.db) mx = std::max(mx, d);
    double k = 0, hi = 0;
    for (size_t i = 0; i < t.frames(); ++i) if (t.db[i] > mx - 30) { ++k; hi += t.midi[i] > 0 && t.conf[i] > 0.9f; }
    if (k < 1 || hi > 0.6 * k) return false;  // quasi tutto a una nota per volta
    notes = segmentPoly(a, t.fs, progress);
    double len = 0, ov = 0;  // quanto le note si sovrappongono: accordi oltre 1,1; voci e melodie sotto 0,5
    for (size_t i = 0; i < notes.size(); ++i) {
        len += notes[i].e - notes[i].s;
        for (size_t j = i + 1; j < notes.size() && notes[j].s < notes[i].e; ++j) ov += std::min(notes[i].e, notes[j].e) - notes[j].s;
    }
    return notes.size() > 2 && ov > 0.75 * len;
}
}  // namespace corista
