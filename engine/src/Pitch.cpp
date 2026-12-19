// FCP CORISTA - altezza della voce e divisione in note.
// Altezza: differenza normalizzata (YIN, de Cheveigne' e Kawahara 2002) con piu' candidati per fotogramma e percorso
// migliore con Viterbi (niente salti d'ottava isolati). Note: modello a stati (altezza costante + costo per cambiare),
// cosi' il vibrato resta dentro una nota e i portamenti non diventano note finte.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>

#include "corista/Corista.h"

namespace corista {
namespace {
constexpr double kFmin = 60, kFmax = 1150;
constexpr int kCand = 6;
double hzToMidi(double f) { return 69 + 12 * std::log2(f / 440.0); }

// passabasso a seno cardinale e decimazione intera
std::vector<float> decimate(const std::vector<float>& x, int D) {
    if (D <= 1) return x;
    const int H = 12 * D;
    std::vector<float> h(size_t(2 * H + 1));
    double sum = 0;
    for (int i = -H; i <= H; ++i) {
        const double c = 0.85 / D, t = i * c;
        const double s = i ? std::sin(M_PI * t) / (M_PI * t) : 1.0, w = 0.5 + 0.5 * std::cos(M_PI * i / (H + 1));
        h[size_t(i + H)] = float(s * w);
        sum += s * w;
    }
    for (auto& v : h) v = float(v / sum);
    const long n = long(x.size());
    std::vector<float> y(size_t((n + D - 1) / D));
    for (long k = 0; k < long(y.size()); ++k) {
        const long c = k * D;
        double a = 0;
        for (long i = std::max(-long(H), -c); i <= H && c + i < n; ++i) a += h[size_t(i + H)] * x[size_t(c + i)];
        y[size_t(k)] = float(a);
    }
    return y;
}
double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
    return v[v.size() / 2];
}
}  // namespace

Track analysePitch(const Audio& a, double fs, const std::function<bool(double)>& progress) { return analysePitch(a, fs, progress, kFmin, kFmax); }

// fmin, fmax: estensione dello strumento. La voce (60..1150 Hz) resta come e' sempre stata; per gli strumenti la
// decimazione segue la nota piu' acuta e la finestra la piu' grave (almeno 2,3 periodi: il contrabbasso a 31 Hz vuole 75 ms)
Track analysePitch(const Audio& a, double fs, const std::function<bool(double)>& progress, double fmin, double fmax) {
    const bool voice = fmin == kFmin && fmax == kFmax;
    fmin = std::clamp(fmin, 25.0, 1000.0);
    fmax = std::clamp(fmax, fmin * 2, 4500.0);
    Track t;
    t.fs = fs;
    t.hop = std::max(1, int(std::lround(fs * 0.005)));
    if (a.empty() || a[0].empty()) return t;
    const size_t n = a[0].size();
    std::vector<float> x(a[0]);
    if (a.size() > 1) for (size_t i = 0; i < n; ++i) x[i] = 0.5f * (x[i] + a[1][i]);
    // strumenti: almeno 16 campioni per periodo sulla nota piu' acuta, se no col vibrato il periodo cade fra due campioni,
    // la differenza sale e vince l'ottava sotto (violino sopra i 1500 Hz)
    const int D = voice ? std::max(1, int(fs / 22000)) : std::max(1, int(fs / std::max(8000.0, 16 * fmax)));
    const std::vector<float> d = decimate(x, D);
    const double dfs = fs / D;
    const long dn = long(d.size());
    const int lagMax = int(dfs / fmin) + 2, lagMin = std::max(2, int(dfs / fmax)), W = int(dfs * (voice ? 0.026 : std::max(0.026, 2.3 / fmin)));
    const size_t F = n / size_t(t.hop) + 1;
    t.midi.assign(F, 0.f);
    t.db.assign(F, -120.f);
    t.conf.assign(F, 0.f);
    struct C { float midi, cost; };
    std::vector<C> cand(F * kCand, C{0, 9});
    std::vector<float> diff(size_t(lagMax) + 2), buf(size_t(W + lagMax + 2));
    for (size_t f = 0; f < F; ++f) {
        if (progress && f % 400 == 0 && !progress(0.9 * double(f) / double(F))) return t;
        {   // livello su 20 ms (strumenti: almeno un periodo della nota piu' grave, se no a 31 Hz il livello pulsa)
            const long c = long(f) * t.hop, h = long(fs * (voice ? 0.01 : std::max(0.01, 0.5 / fmin)));
            double e = 0;
            long m = 0;
            for (long i = std::max(0L, c - h); i < std::min(long(n), c + h); ++i, ++m) e += double(x[size_t(i)]) * x[size_t(i)];
            t.db[f] = m && e > 0 ? float(std::max(-120.0, 10 * std::log10(e / double(m)))) : -120.f;
        }
        if (t.db[f] < -62) continue;
        // finestra centrata sul fotogramma
        const long st = long(std::lround(double(f) * t.hop / D)) - (W + lagMax) / 2;
        for (size_t i = 0; i < buf.size(); ++i) {
            const long k = st + long(i);
            buf[i] = k >= 0 && k < dn ? d[size_t(k)] : 0.f;
        }
        double run = 0;
        diff[0] = 1;
        for (int L = 1; L <= lagMax; ++L) {
            // ogni ritardo si confronta attorno allo stesso centro: la misura non scivola nelle note acute
            const int o = (lagMax - L) / 2;
            float s = 0;
            const float* p = buf.data() + o;
            for (int i = 0; i < W; ++i) { const float v = p[i] - p[i + L]; s += v * v; }
            run += s;
            diff[size_t(L)] = run > 0 ? float(s * L / run) : 1.f;
        }
        C* c = &cand[f * kCand];
        int nc = 0;
        for (int L = lagMin; L < lagMax; ++L) {
            const float v = diff[size_t(L)], l = diff[size_t(L - 1)], r = diff[size_t(L + 1)];
            if (!(v < l && v <= r) || v > 0.6f) continue;
            const double den = l - 2 * v + r, off = den > 1e-9 ? 0.5 * (l - r) / den : 0;
            const double hz = dfs / (L + std::clamp(off, -0.5, 0.5));
            // piccola preferenza per il periodo piu' corto: evita l'ottava sotto
            const C x1{float(hzToMidi(hz)), float(v + 0.035 * std::log2(double(L) / lagMin) / 4)};
            if (nc < kCand) c[nc++] = x1;
            else {
                int w = 0;
                for (int k = 1; k < kCand; ++k) if (c[k].cost > c[w].cost) w = k;
                if (x1.cost < c[w].cost) c[w] = x1;
            }
        }
        // strumenti: con la finestra lunga delle note gravi il periodo doppio vale quasi quanto quello giusto (attacco di
        // una corda pizzicata): se l'ottava sopra c'e' ed e' buona quasi uguale, l'ottava sotto paga
        if (!voice)
            for (int i = 0; i < nc; ++i)
                for (int j = 0; j < nc; ++j)
                    if (std::fabs(c[j].midi - c[i].midi - 12) < 0.5f && c[j].cost < c[i].cost + 0.15f) { c[i].cost += 0.15f; break; }
    }
    // Viterbi: candidati + stato "senza altezza"
    const int S = kCand + 1;
    std::vector<float> acc(size_t(S), 0.f), nx(size_t(S), 0.f);
    std::vector<unsigned char> back(F * size_t(S), 0);
    const float kUnv = 0.30f, kSwitch = 0.35f;
    for (size_t f = 0; f < F; ++f) {
        for (int s = 0; s < S; ++s) {
            const bool uv = s == kCand;
            const C c = uv ? C{0, kUnv} : cand[f * kCand + size_t(s)];
            if (!uv && c.midi <= 0) { nx[size_t(s)] = 1e9f; continue; }
            float best = 1e9f;
            int bi = 0;
            for (int p = 0; p < S; ++p) {
                if (f == 0) { best = 0; break; }
                const bool pu = p == kCand;
                const float pm = pu ? 0 : cand[(f - 1) * kCand + size_t(p)].midi;
                if (!pu && pm <= 0) continue;
                float tr = 0;
                if (uv != pu) tr = kSwitch;
                else if (!uv) tr = std::min(1.6f, 0.22f * std::max(0.f, std::fabs(pm - c.midi) - 0.15f));
                const float v = acc[size_t(p)] + tr;
                if (v < best) { best = v; bi = p; }
            }
            nx[size_t(s)] = best + c.cost;
            back[f * size_t(S) + size_t(s)] = (unsigned char)bi;
        }
        acc.swap(nx);
    }
    int s = int(std::min_element(acc.begin(), acc.end()) - acc.begin());
    for (size_t f = F; f-- > 0;) {
        if (s != kCand) {
            t.midi[f] = cand[f * kCand + size_t(s)].midi;
            t.conf[f] = std::clamp(1.f - 1.6f * cand[f * kCand + size_t(s)].cost, 0.f, 1.f);
        }
        s = back[f * size_t(S) + size_t(s)];
    }
    // tratti con altezza piu' corti di 25 ms: rumore
    for (size_t i = 0; i < F;) {
        if (t.midi[i] <= 0) { ++i; continue; }
        size_t j = i;
        while (j < F && t.midi[j] > 0) ++j;
        if (j - i < 5) for (size_t k = i; k < j; ++k) t.midi[k] = 0, t.conf[k] = 0;
        i = j;
    }
    if (progress) progress(1);
    return t;
}

void measure(const Track& t, Note& n) {
    const size_t F = t.frames();
    const double hs = t.hop / t.fs;
    size_t a = size_t(std::max(0.0, std::ceil(n.s / hs))), b = std::min(F, size_t(std::max(0.0, std::floor(n.e / hs))) + 1);
    std::vector<size_t> v;
    for (size_t i = a; i < b; ++i) if (t.midi[i] > 0) v.push_back(i);
    const double old = n.center;
    if (!v.empty()) {
        // la parte centrale conta di piu' di attacco e rilascio; i passaggi forti piu' di quelli deboli
        std::vector<double> m;
        const size_t cut = v.size() >= 12 ? v.size() / 5 : 0;
        for (size_t i = cut; i < v.size() - cut / 2; ++i) m.push_back(t.midi[v[i]]);
        const double md = median(m);
        double pk = -120, sw = 0, sv = 0;
        for (size_t i : v) pk = std::max(pk, double(t.db[i]));
        for (size_t k = 0; k < v.size(); ++k) {
            const size_t i = v[k];
            const double edge = std::min(1.0, (double(std::min(k, v.size() - 1 - k)) + 1) / std::max(1.0, double(v.size()) * 0.2));
            const double dv = t.midi[i] - md, w = edge * (0.05 + t.conf[i]) * std::pow(10.0, std::max(-24.0, t.db[i] - pk) / 40) * std::exp(-dv * dv / (2 * 0.6 * 0.6));
            sw += w;
            sv += w * t.midi[i];
        }
        n.center = sw > 0 ? sv / sw : md;
    }
    if (n.target == old) n.target = n.center;
}

std::vector<Note> segment(const Track& t) { return segmentCurve(t, t.midi, false, measure); }

// p0: curva su cui si cercano i cambi di nota (per gli strumenti senza il vibrato); plucked: corde pizzicate o percosse,
// ogni attacco (salita forte del livello) e' una nota nuova anche sulla stessa altezza
std::vector<Note> segmentCurve(const Track& t, const std::vector<float>& p0, bool plucked, void (*meas)(const Track&, Note&)) {
    std::vector<Note> out;
    const size_t F = t.frames();
    const double hs = t.hop / t.fs;
    int id = 1;
    auto add = [&](size_t a, size_t b) {  // [a, b)
        Note n;
        n.id = id++;
        n.s = n.os = double(a) * hs;
        n.e = n.oe = double(b) * hs;
        meas(t, n);
        n.target = n.center;
        out.push_back(n);
    };
    for (size_t i = 0; i < F;) {
        if (t.midi[i] <= 0) { ++i; continue; }
        size_t j = i;  // tratto con altezza; buchi fino a 15 ms restano nella nota
        for (size_t k = i, gap = 0; k < F && gap <= 3; ++k) { if (t.midi[k] > 0) { j = k + 1; gap = 0; } else ++gap; }
        const size_t N = j - i;
        std::vector<float> p(N);
        for (size_t k = 0; k < N; ++k) p[k] = t.midi[i + k] > 0 && p0[i + k] > 0 ? p0[i + k] : (k ? p[k - 1] : t.midi[i]);
        // stati: altezze ogni quarto di semitono
        const float lo = *std::min_element(p.begin(), p.end()), hi = *std::max_element(p.begin(), p.end());
        const int S = int((hi - lo) * 4) + 2;
        std::vector<float> ac(size_t(S), 0.f);
        std::vector<int> bk(N * size_t(S));
        const float lam = 13.f;
        for (size_t k = 0; k < N; ++k) {
            const int bi = int(std::min_element(ac.begin(), ac.end()) - ac.begin());
            const float bv = ac[size_t(bi)] + (k ? lam : 0.f);
            for (int s = 0; s < S; ++s) {
                const float dv = p[k] - (lo + 0.25f * float(s));
                const float em = std::min(3.4f, dv * dv / (2 * 0.42f * 0.42f));
                const bool stay = ac[size_t(s)] <= bv;
                bk[k * size_t(S) + size_t(s)] = stay ? s : bi;
                ac[size_t(s)] = (stay ? ac[size_t(s)] : bv) + em;
            }
        }
        std::vector<size_t> cuts{0, N};
        int s = int(std::min_element(ac.begin(), ac.end()) - ac.begin());
        for (size_t k = N; k-- > 1;) {
            const int q = bk[k * size_t(S) + size_t(s)];
            if (q != s) cuts.push_back(k);
            s = q;
        }
        // sillabe ripetute sulla stessa altezza: avvallamento di livello con risalita
        for (size_t k = 8; k + 8 < N; ++k) {
            const float v = t.db[i + k];
            bool mn = true;
            for (size_t q = k - 4; q <= k + 4; ++q) mn = mn && v <= t.db[i + q];
            if (!mn) continue;
            float l = -200, r = -200;
            for (size_t q = k > 30 ? k - 30 : 0; q < k; ++q) l = std::max(l, t.db[i + q]);
            for (size_t q = k + 1; q < std::min(N, k + 30); ++q) r = std::max(r, t.db[i + q]);
            if (l - v > 7 && r - v > 7) cuts.push_back(k);
        }
        if (plucked) {  // attacchi: il livello sale di 6 dB in 60 ms dopo essere sceso (il livello delle note gravi e' su 40 ms)
            float top = -200;
            for (size_t k = 0; k < N; ++k) top = std::max(top, t.db[i + k]);
            for (size_t k = 20; k + 4 < N; ++k) {  // i primi 100 ms sono l'attacco della nota stessa
                float lo = 200;
                for (size_t q = k - 12; q < k; ++q) lo = std::min(lo, t.db[i + q]);
                if (t.db[i + k] - lo > 6 && t.db[i + k] > top - 35 && t.db[i + k] >= t.db[i + k + 1] - 0.5f) { cuts.push_back(k - 2); k += 10; }
            }
        }
        std::sort(cuts.begin(), cuts.end());
        // tagli troppo vicini (< 55 ms): resta quello che divide meglio le altezze
        std::vector<size_t> c2{0};
        for (size_t k = 1; k + 1 < cuts.size(); ++k) if (cuts[k] - c2.back() >= 11 && N - cuts[k] >= 11) c2.push_back(cuts[k]);
        c2.push_back(N);
        for (size_t k = 0; k + 1 < c2.size(); ++k) add(i + c2[k], i + c2[k + 1]);
        i = j;
    }
    return out;
}
}  // namespace corista
