// FCP CORISTA - separazione e sintesi delle note di un accordo.
// Ogni nota e' una fila di armoniche. Di ognuna si misura l'ampiezza complessa nel tempo (demodulazione con finestra di
// Hann), risolvendo insieme le armoniche vicine di tutte le note che suonano in quel momento; dove due armoniche coincidono
// si divide in proporzione all'inviluppo di ciascuna nota. Vicino a un attacco la finestra usa solo il suono dopo l'attacco.
// Il risultato e' sempre: originale - nota com'era + nota come la vuoi. Le note non toccate, il rumore delle dita, il legno
// e la stanza restano i campioni originali.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "Bend.h"
#include "Parallel.h"
#include "corista/Corista.h"
#include "corista/Fft.h"

namespace corista {
namespace {
using cf = std::complex<float>;
constexpr double kHopS = 0.005, kPre = 0.006, kTail = 0.22, kSplitHz = 300;
constexpr int kMaxH = 48;
double hz(double m) { return 440 * std::pow(2.0, (m - 69) / 12); }

// spettro di un fotogramma centrato in c, limitato a [ga, gb) campioni: letto a frequenze qualsiasi
struct Probe {
    int N, P;
    double fs;
    RealFft fft;
    std::vector<double> w, buf;
    std::vector<cplx> X;
    Probe(int n, double f) : N(n), P(n * 2), fs(f), fft(n * 2), w(static_cast<size_t>(n)), buf(static_cast<size_t>(n * 2)), X(static_cast<size_t>(n + 1)) {
        for (int i = 0; i < N; ++i) w[size_t(i)] = (0.5 + 0.5 * std::cos(2 * M_PI * (i - N / 2) / N)) * 2 / N;  // somma 1
    }
    void load(const std::vector<float>& x, long c, long ga, long gb) {
        std::fill(buf.begin(), buf.end(), 0.0);
        const long n = long(x.size());
        for (long i = std::max({long(-N / 2), ga - c, -c}); i < std::min({long(N / 2), gb - c, n - c}); ++i) buf[size_t(i < 0 ? i + P : i)] = x[size_t(c + i)] * w[size_t(i + N / 2)];
        fft.forward(buf.data(), X.data());
    }
    cplx at(double f) const {  // Lagrange a 6 punti
        const double y = f * P / fs;
        const int k = std::clamp(int(y), 2, P / 2 - 4);
        const double u = y - k, a = u + 2, b = u + 1, c = u, d = u - 1, e = u - 2, g = u - 3;
        const cplx* x = &X[size_t(k) - 2];
        return x[0] * (b * c * d * e * g / -120) + x[1] * (a * c * d * e * g / 24) + x[2] * (a * b * d * e * g / -12) + x[3] * (a * b * c * e * g / 12) + x[4] * (a * b * c * d * g / -24) + x[5] * (a * b * c * d * e / 120);
    }
    cplx win(double df, long a, long b) const {  // trasformata della finestra fra a e b (relativi al centro)
        const long A = std::max(a, long(-N / 2)), B = std::min(b, long(N / 2)), st = std::max(1, N / 256);
        cplx s = 0;
        const double om = -2 * M_PI * df / fs * double(st);
        cplx r = std::polar(1.0, -2 * M_PI * df / fs * (double(A) + 0.5 * double(st))), k = std::polar(1.0, om);
        for (long i = A; i + st <= B; i += st) { s += w[size_t(i + st / 2 + N / 2)] * r; r *= k; }
        return s * double(st);
    }
};
struct Work {
    const Note* n;
    size_t ix;
    double f0, B;
    long a, b;          // campioni: inizio e fine del tratto della nota
    long fa, fb;        // fotogrammi
    std::vector<float> ratio, amp;   // per armonica
    std::vector<float> dev;          // deviazione dell'altezza (semitoni) per fotogramma
    std::vector<double> ph;          // fase della fondamentale (giri) per fotogramma
    std::vector<char> clean;         // armonica non coperta dalle altre note
    std::vector<float> lev;          // andamento del livello (massimo 1), dalle armoniche scoperte
    std::vector<std::vector<cf>> z;
    double freq(size_t h, long f) const { const size_t i = size_t(std::clamp(f - fa, 0L, long(dev.size()) - 1)); return f0 * ratio[h] * std::pow(2.0, dev[i] / 12); }
};
}  // namespace

std::vector<Note> copySource(const std::vector<Note>& notes, size_t i) {
    Note c = notes[i];
    std::vector<Note> v;
    for (const Note& o : notes) if (!o.copy && !(std::fabs(o.center - c.center) < 0.6 && std::min(o.e, c.e) - std::max(o.s, c.s) > 0.5 * std::min(o.e - o.s, c.e - c.s))) v.push_back(o);
    c.copy = false;
    c.os = c.s; c.oe = c.e;
    v.push_back(c);
    return v;
}
unsigned long long voiceSig(const std::vector<Note>& notes, size_t i) {
    auto mix = [](unsigned long long h, double v) { h ^= (unsigned long long)(std::llround(v * 1e5)) + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); return h * 0x100000001B3ull; };
    unsigned long long r = 0;
    if (notes[i].copy) { const std::vector<Note> v = copySource(notes, i); return voiceSig(v, v.size() - 1) ^ 0xC0B1Aull; }
    for (const Note& o : notes) if (!o.copy && o.s < notes[i].e + kTail && o.e + kTail > notes[i].s) r += mix(mix(mix(&o == &notes[i] ? 7 : 1, o.s), o.e), o.center);
    return r;
}

std::vector<Voice> measureVoices(const Audio& a, double fs, const std::vector<Note>& notes, const std::vector<size_t>& which, const std::function<bool(double)>& progress) {
    std::vector<Voice> out;
    if (a.empty() || a[0].empty() || which.empty()) return out;
    const long n = long(a[0].size());
    const int hop = int(std::lround(kHopS * fs));
    const size_t C = a.size();
    std::vector<float> mono(a[0]);
    if (C > 1) for (long i = 0; i < n; ++i) mono[size_t(i)] = 0.5f * (mono[size_t(i)] + a[1][size_t(i)]);
    int N = 1024;
    while (N < 0.075 * fs) N *= 2;  // 4096 a 44,1 e 48 kHz
    const double top = std::min(0.45 * fs, 10000.0);
    // note da misurare e tutte quelle che ci suonano insieme
    std::vector<char> want(notes.size(), 0), in(notes.size(), 0);
    for (size_t i : which) if (i < notes.size()) want[i] = in[i] = 1;
    for (int ring = 0; ring < 2; ++ring) {  // anche le vicine delle vicine: cosi' il risultato non dipende da quali note si rimisurano
        const std::vector<char> was = in;
        for (size_t i = 0; i < notes.size(); ++i) if (was[i]) for (size_t j = 0; j < notes.size(); ++j) if (notes[j].s < notes[i].e + kTail && notes[j].e + kTail > notes[i].s) in[j] = 1;
    }
    std::vector<Work> w;
    for (size_t i = 0; i < notes.size(); ++i) {
        if (!in[i]) continue;
        Work k;
        k.n = &notes[i];
        k.ix = i;
        double e = notes[i].e + kTail;
        for (const Note& o : notes) if (&o != &notes[i] && o.s > notes[i].s + 0.02 && std::fabs(o.center - notes[i].center) < 0.6) e = std::min(e, std::max(notes[i].s + 0.04, o.s - kPre));
        k.a = std::clamp(long((notes[i].s - kPre) * fs), 0L, n - 1);
        k.b = std::clamp(long(e * fs), k.a + hop, n);
        k.fa = k.a / hop;
        k.fb = k.b / hop + 1;
        k.f0 = hz(notes[i].center);
        k.B = 0;
        w.push_back(std::move(k));
    }
    std::atomic<bool> stop{false};
    std::atomic<size_t> did{0};
    auto tick = [&](double base, double span, size_t tot) { if (progress && !progress(base + span * double(did.fetch_add(1)) / double(std::max<size_t>(1, tot)))) stop.store(true); };
    // ---- 1) frequenze delle armoniche: picchi su un tratto lungo della nota, con la rigidita' delle corde
    const int NL = N * 4;
    std::vector<double> nom;  // altezze di partenza: le note si misurano in parallelo e si leggono a vicenda
    for (const Work& k : w) nom.push_back(k.f0);
    parallelFor(w.size(), 1, [&](size_t qb, size_t qe) {
        Probe pr(NL, fs);
        for (size_t q = qb; q < qe && !stop.load(); ++q) {
            Work& k = w[q];
            const long len = std::min<long>(NL, std::max<long>(N / 2, long((k.n->e - k.n->s) * fs)));
            const long c = std::min(n - 1, k.a + long(0.02 * fs) + len / 2);
            // finestra lunga quanto la nota
            Probe* p = &pr;
            std::fill(p->buf.begin(), p->buf.end(), 0.0);
            for (long i = -len / 2; i < len / 2; ++i) if (c + i >= 0 && c + i < n) p->buf[size_t(i < 0 ? i + p->P : i)] = mono[size_t(c + i)] * (0.5 + 0.5 * std::cos(2 * M_PI * double(i) / double(len))) * 2 / double(len);
            p->fft.forward(p->buf.data(), p->X.data());
            const double res = fs / double(len);
            auto peak = [&](double f, double cents, double& fo) {
                const double r = std::max(std::pow(2.0, cents / 1200) - 1, 0.4 * res / f), st = 0.15 * res;
                double bv = -1, bf = f;
                for (double g = f * (1 - r); g <= f * (1 + r); g += st) { const double v = std::abs(p->at(g)) * (1 - 0.3 * std::fabs(g - f) / (r * f)); if (v > bv) bv = v, bf = g; }
                const double l = std::abs(p->at(bf - st)), m = std::abs(p->at(bf)), h = std::abs(p->at(bf + st)), d = l - 2 * m + h;
                fo = bf + (d < 0 ? std::clamp(0.5 * (l - h) / d, -1.0, 1.0) * st : 0);
                return m;
            };
            auto covered = [&](double f) {  // un'armonica di un'altra nota li' vicino
                for (const Work& o : w) {
                    if (&o == &k || o.a >= k.b || o.b <= k.a || std::min(o.b, k.b) - std::max(o.a, k.a) < (k.b - k.a) / 5) continue;
                    const double of = nom[size_t(&o - w.data())];
                    for (double h = std::max(1.0, std::round(f / of) - 1), e = h + 2; h <= std::min(e, double(kMaxH)); ++h) { const double g = h * of * std::sqrt(1 + 1.5e-4 * h * h); if (std::fabs(g - f) < std::max(2.2 * res, 0.005 * f)) return true; }
                }
                return false;
            };
            const int H = std::clamp(int(top / k.f0), 1, kMaxH);
            std::vector<double> fr(static_cast<size_t>(H)), am(static_cast<size_t>(H));
            std::vector<char> good(static_cast<size_t>(H), 0);
            double f0 = k.f0, B = 0, pkA = 0;
            // due giri: i picchi scoperti fissano fondamentale e rigidita' (accordo robusto: i picchi sbagliati non tirano)
            for (int turn = 0; turn < 3; ++turn) {
                for (int h = 1; h <= H; ++h) {
                    const double f = f0 * h * std::sqrt(1 + B * h * h);
                    double fo;
                    am[size_t(h) - 1] = peak(f, turn ? 16 : 26, fo);
                    pkA = std::max(pkA, am[size_t(h) - 1]);
                    good[size_t(h) - 1] = !covered(f) && am[size_t(h) - 1] > 0.003 * pkA;
                    fr[size_t(h) - 1] = fo;
                }
                if (turn == 2) break;
                const int L = std::min(H, turn ? 16 : 6);
                double best = 1e18;
                for (int ib = 0; ib < (turn ? 22 : 8); ++ib) {
                    const double b = ib ? 2e-5 * std::pow(1.22, ib - 1) : 0;
                    std::vector<std::pair<double, double>> v;
                    double sw = 0;
                    for (int h = 1; h <= L; ++h) if (good[size_t(h) - 1]) { const double ww = std::sqrt(am[size_t(h) - 1] / pkA) * std::sqrt(double(h)); v.push_back({fr[size_t(h) - 1] / (h * std::sqrt(1 + b * h * h)), ww}); sw += ww; }
                    if (v.empty()) break;
                    std::sort(v.begin(), v.end());
                    double m = v[0].first, q = 0;
                    for (auto& x : v) { q += x.second; if (q >= 0.5 * sw) { m = x.first; break; } }
                    double cost = 0.02 * ib;
                    for (auto& x : v) cost += x.second / sw * std::min(12.0, std::fabs(1200 * std::log2(x.first / m)));
                    if (cost < best && std::fabs(12 * std::log2(m / k.f0)) < 0.4) best = cost, f0 = m, B = b;
                }
            }
            k.f0 = f0;
            k.B = B;
            k.ratio.resize(size_t(H));
            k.amp.resize(size_t(H));
            k.clean.resize(size_t(H));
            for (int h = 1; h <= H; ++h) {
                const double f = f0 * h * std::sqrt(1 + B * h * h);
                const bool g = good[size_t(h) - 1] && std::fabs(1200 * std::log2(fr[size_t(h) - 1] / f)) < 14;
                k.ratio[size_t(h) - 1] = float((g ? fr[size_t(h) - 1] : f) / f0);
                k.amp[size_t(h) - 1] = float(am[size_t(h) - 1]);
                k.clean[size_t(h) - 1] = good[size_t(h) - 1];
            }
            k.dev.assign(size_t(k.fb - k.fa), 0.f);
            tick(0, 0.15, w.size());
        }
    });
    if (stop.load()) return out;
    // ampiezza attesa delle armoniche coperte: dalle vicine scoperte
    auto envelope = [](Work& k) {
        const size_t H = k.amp.size();
        std::vector<float> e(k.amp);
        float mx = 0;
        for (size_t h = 0; h < H; ++h) if (k.clean[h]) mx = std::max(mx, k.amp[h]);
        for (size_t h = 0; h < H; ++h) {
            if (k.clean[h]) continue;
            long l = long(h) - 1, r = long(h) + 1;
            while (l >= 0 && !k.clean[size_t(l)]) --l;
            while (r < long(H) && !k.clean[size_t(r)]) ++r;
            double v;
            if (l >= 0 && r < long(H)) { const double u = double(long(h) - l) / double(r - l); v = std::exp((1 - u) * std::log(k.amp[size_t(l)] + 1e-9) + u * std::log(k.amp[size_t(r)] + 1e-9)); }
            else if (l >= 0) v = k.amp[size_t(l)] * std::pow(0.75, double(long(h) - l));
            else if (r < long(H)) v = k.amp[size_t(r)] * (h == 0 ? 1.2 : 1.0);
            else v = k.amp[h];
            e[h] = std::min(k.amp[h] * 1.1f, float(v));
        }
        return e;
    };
    // ---- 2) e 3) ampiezze complesse: un giro sulla mono per seguire l'altezza, uno su ogni canale lungo la curva trovata
    long F0 = std::numeric_limits<long>::max(), F1 = 0;  // long e' a 32 bit su Windows
    for (const Work& k : w) if (want[k.ix]) F0 = std::min(F0, k.fa), F1 = std::max(F1, k.fb);
    for (int pass = 0; pass < 2 && !stop.load(); ++pass) {
        const size_t ch = pass ? C : 1;
        std::vector<std::vector<float>> env;
        for (Work& k : w) {
            env.push_back(envelope(k));
        }
        {   // armonica in comune: alla nota resta quello che le altre non spiegano (decisivo per le ottave)
            const std::vector<std::vector<float>> e0 = env;
            for (size_t i = 0; i < w.size(); ++i) {
                Work& k = w[i];
                int cl = 0;
                for (char c : k.clean) cl += c;
                for (size_t h = 0; h < k.ratio.size(); ++h) {
                    if (k.clean[h]) continue;
                    const double f = k.f0 * k.ratio[h], tot = k.amp[h];
                    double s = 0;
                    for (size_t j = 0; j < w.size(); ++j) {
                        const Work& o = w[j];
                        if (j == i || o.a >= k.b || o.b <= k.a || std::min(o.b, k.b) - std::max(o.a, k.a) < (k.b - k.a) / 3) continue;
                        const long g = std::lround(f / o.f0);
                        for (long q = std::max(1L, g - 1); q <= std::min(long(o.ratio.size()), g + 1); ++q) if (std::fabs(o.f0 * o.ratio[size_t(q) - 1] - f) < std::max(6.0, 0.005 * f)) s += double(e0[j][size_t(q) - 1]) * e0[j][size_t(q) - 1];
                    }
                    const double r = std::sqrt(std::max(0.03 * tot * tot, tot * tot - s));
                    env[i][h] = float(cl >= 3 ? std::sqrt(r * e0[i][h]) : r);
                }
            }
        }
        for (size_t i = 0; i < w.size(); ++i) {
            Work& k = w[i];
            float mx = 1e-9f;
            for (float v : env[i]) mx = std::max(mx, v);
            if (pass) {  // armoniche troppo deboli: lasciate nell'originale
                size_t H = k.ratio.size();
                while (H > 1 && env[i][H - 1] < 2e-4f * mx) --H;
                k.ratio.resize(H);
            }
            const size_t H = pass ? k.ratio.size() : std::min<size_t>(k.ratio.size(), 10);
            k.z.assign(H * ch, std::vector<cf>(size_t(k.fb - k.fa)));
            k.ph.assign(size_t(k.fb - k.fa), 0);
            for (size_t i = 1; i < k.ph.size(); ++i) k.ph[i] = k.ph[i - 1] + k.f0 * 0.5 * (std::pow(2.0, k.dev[i - 1] / 12) + std::pow(2.0, k.dev[i] / 12)) * hop / fs;
        }
        std::vector<std::vector<size_t>> by;  // note attive a blocchi di fotogrammi
        const long Bk = 16;
        by.resize(size_t((F1 - F0) / Bk + 1));
        for (size_t i = 0; i < w.size(); ++i) for (long b = std::max(0L, (w[i].fa - F0) / Bk); b <= (w[i].fb - F0) / Bk && b < long(by.size()); ++b) if (b >= 0) by[size_t(b)].push_back(i);
        did.store(0);
        parallelFor(by.size(), 2, [&](size_t qb, size_t qe) {
            Probe p4(N * 4, fs), p2(N * 2, fs), p1(N, fs);
            Probe* const prb[3] = {&p1, &p2, &p4};
            struct P { size_t v, h; double f, am; int g, w; };
            std::vector<P> all, ps;
            std::vector<cplx> G, rhs;
            for (size_t bk = qb; bk < qe && !stop.load(); ++bk) {
                tick(pass ? 0.45 : 0.15, pass ? 0.55 : 0.3, by.size());
                for (long f = F0 + long(bk) * Bk; f < std::min(F1, F0 + long(bk + 1) * Bk); ++f) {
                    const long c = f * hop;
                    all.clear();
                    for (size_t i : by[bk]) {
                        const Work& k = w[i];
                        if (f < k.fa || f >= k.fb) continue;
                        const size_t H = k.z.size() / ch;
                        for (size_t h = 0; h < H; ++h) all.push_back({i, h, k.freq(h, f), env[i][h] * (k.lev.empty() ? 1.f : k.lev[size_t(f - k.fa)]), 0, 0});
                    }
                    std::sort(all.begin(), all.end(), [](const P& x, const P& y) { return x.f < y.f; });
                    // piu' due armoniche sono vicine, piu' lunga la finestra che le divide
                    const double bin1 = fs / N;
                    bool use[3] = {false, false, false};
                    for (size_t i = 0; i < all.size(); ++i) {
                        double d = 1e9;
                        if (i) d = std::min(d, all[i].f - all[i - 1].f);
                        if (i + 1 < all.size()) d = std::min(d, all[i + 1].f - all[i].f);
                        int z = all[i].f < kSplitHz ? 1 : 0;
                        if (d < 1.7 * bin1) z = 1;
                        if (d < 0.85 * bin1 && pass) z = 2;
                        all[i].w = z;
                        if (want[w[all[i].v].ix]) use[z] = true;
                    }
                    for (int band = 0; band < 3; ++band) {
                        if (!use[band]) continue;
                        Probe& pr = *prb[band];
                        const double bin = fs / pr.N;
                        // quelle da misurare con questa finestra e le loro vicine
                        ps.clear();
                        std::vector<std::pair<long, long>> gates;
                        for (size_t i = 0; i < all.size(); ++i) {
                            bool ok = all[i].w == band;
                            for (size_t j = i; !ok && j-- > 0 && all[i].f - all[j].f < 4 * bin;) ok = all[j].w == band;
                            for (size_t j = i + 1; !ok && j < all.size() && all[j].f - all[i].f < 4 * bin; ++j) ok = all[j].w == band;
                            if (!ok) continue;
                            const Work& k = w[all[i].v];
                            const long ga = std::max(k.a - c, long(-pr.N / 2)), gb = std::min(k.b - c, long(pr.N / 2));
                            int g = -1;
                            for (size_t q = 0; q < gates.size(); ++q) if (std::labs(gates[q].first - ga) < hop / 4 && std::labs(gates[q].second - gb) < hop / 4) g = int(q);
                            if (g < 0) { g = int(gates.size()); gates.push_back({ga, gb}); }
                            ps.push_back(all[i]);
                            ps.back().g = g;
                        }
                        for (size_t q = 0; q < ch; ++q) {
                            const std::vector<float>& x = pass ? a[q] : mono;
                            rhs.assign(ps.size(), 0);
                            for (size_t g = 0; g < gates.size(); ++g) {
                                pr.load(x, c, c + gates[g].first, c + gates[g].second);
                                for (size_t i = 0; i < ps.size(); ++i) if (ps[i].g == int(g)) rhs[i] = pr.at(ps[i].f);
                            }
                            for (size_t s = 0; s < ps.size();) {
                                size_t e = s + 1;
                                while (e < ps.size() && ps[e].f - ps[e - 1].f < 3.2 * bin && e - s < 22) ++e;
                                const size_t m = e - s;
                                double mx = 1e-12;
                                for (size_t i = s; i < e; ++i) mx = std::max(mx, ps[i].am);
                                G.assign(m * m, 0);
                                for (size_t i = 0; i < m; ++i) for (size_t j = 0; j <= i; ++j) {
                                    const P &p = ps[s + i], &o = ps[s + j];
                                    const double df = p.f - o.f;
                                    if (df > 5 * bin) continue;
                                    const cplx v = pr.win(df, std::max(gates[size_t(p.g)].first, gates[size_t(o.g)].first), std::min(gates[size_t(p.g)].second, gates[size_t(o.g)].second));
                                    G[i * m + j] = v;
                                    G[j * m + i] = std::conj(v);
                                }
                                // dove due armoniche si coprono il conto da solo non basta: decide l'ampiezza attesa di ciascuna
                                std::vector<double> reg(m);
                                for (size_t i = 0; i < m; ++i) {
                                    double o = 0;
                                    for (size_t j = 0; j < m; ++j) if (j != i) o = std::max(o, std::norm(G[i * m + j]) / std::max(1e-9, G[i * m + i].real() * G[j * m + j].real()));
                                    reg[i] = (0.001 + 0.04 * o) * G[i * m + i].real() * std::min(1e3, mx / (ps[s + i].am + 1e-12)) + 1e-5;
                                }
                                for (size_t i = 0; i < m; ++i) G[i * m + i] += reg[i];
                                // Cholesky complesso sul posto
                                bool fine = true;
                                for (size_t i = 0; i < m && fine; ++i) for (size_t j = 0; j <= i; ++j) {
                                    cplx v = G[i * m + j];
                                    for (size_t r = 0; r < j; ++r) v -= G[i * m + r] * std::conj(G[j * m + r]);
                                    if (i == j) { if (v.real() <= 1e-12) { fine = false; break; } G[i * m + i] = std::sqrt(v.real()); }
                                    else G[i * m + j] = v / G[j * m + j].real();
                                }
                                if (fine) {
                                    for (size_t i = 0; i < m; ++i) { cplx v = rhs[s + i]; for (size_t r = 0; r < i; ++r) v -= G[i * m + r] * rhs[s + r]; rhs[s + i] = v / G[i * m + i].real(); }
                                    for (size_t i = m; i-- > 0;) { cplx v = rhs[s + i]; for (size_t r = i + 1; r < m; ++r) v -= std::conj(G[r * m + i]) * rhs[s + r]; rhs[s + i] = v / G[i * m + i].real(); }
                                }
                                s = e;
                            }
                            for (size_t i = 0; i < ps.size(); ++i) {
                                if (ps[i].w != band) continue;
                                Work& k = w[ps[i].v];
                                const size_t H = k.z.size() / ch, t = size_t(f - k.fa);
                                const double ph = std::fmod(k.ph[t] * k.ratio[ps[i].h], 1.0);
                                k.z[q * H + ps[i].h][t] = cf(rhs[i] * std::polar(1.0, -2 * M_PI * ph));
                            }
                        }
                    }
                }
            }
        });
        if (pass) break;
        // altezza nel tempo: quanto gira la fase delle armoniche piu' forti e scoperte
        for (Work& k : w) {
            const size_t H = k.z.size(), T = k.dev.size();
            std::vector<double> d(T, 0), wt(T, 0);
            for (size_t h = 0; h < H; ++h) {
                double m = 0;
                for (size_t t = 0; t < T; ++t) m += std::abs(k.z[h][t]) / double(T);
                const float pa = k.amp[h];
                (void)pa;
                if (k.clean[h]) k.amp[h] = float(m); else k.amp[h] = std::min(k.amp[h], float(m));
                if (!k.clean[h]) continue;
                for (size_t t = 1; t + 1 < T; ++t) {
                    const cf a0 = k.z[h][t - 1], a1 = k.z[h][t + 1];
                    const double dp = std::arg(a1 * std::conj(a0)), fr = k.f0 * k.ratio[h], df = dp * fs / (2 * M_PI * 2 * hop);
                    if (std::fabs(df) > 0.07 * fr) continue;
                    const double ww = std::norm(k.z[h][t]) * double(h + 1) * double(h + 1) / (1 + 0.2 * double(h) * double(h));
                    d[t] += ww * 12 * std::log2(1 + df / fr);
                    wt[t] += ww;
                }
            }
            {   // livello nel tempo: serve a dividere bene le armoniche in comune quando una nota si spegne prima dell'altra
                std::vector<double> l(T, 0);
                bool any = false;
                for (size_t h = 0; h < H; ++h) if (k.clean[h]) { any = true; for (size_t t = 0; t < T; ++t) l[t] += std::norm(k.z[h][t]); }
                if (any) {
                    k.lev.assign(T, 0.f);
                    float mx = 1e-12f;
                    for (size_t t = 0; t < T; ++t) { double v = 0, q = 0; for (int i = -4; i <= 4; ++i) { const long j = long(t) + i; if (j >= 0 && j < long(T)) v += l[size_t(j)], ++q; } k.lev[t] = float(std::sqrt(v / q)); mx = std::max(mx, k.lev[t]); }
                    for (float& v : k.lev) v = std::max(v / mx, 0.003f);
                }
            }
            double wm = 0;
            for (double v : wt) wm = std::max(wm, v);
            const int R = int(0.03 / kHopS);
            for (size_t t = 0; t < T; ++t) {
                double s = 0, q = 1e-30;
                for (int i = -R * 2; i <= R * 2; ++i) { const long j = long(t) + i; if (j < 1 || j + 1 >= long(T)) continue; const double g = std::exp(-0.5 * i * i / double(R * R)); s += g * d[size_t(j)]; q += g * wt[size_t(j)]; }
                k.dev[t] = float(std::clamp(s / (q + 1e-5 * wm), -1.5, 1.5));
            }
        }
    }
    if (stop.load()) return out;
    for (Work& k : w) {
        if (!want[k.ix]) continue;
        Voice v;
        v.id = k.n->id; v.s = k.n->s; v.e = k.n->e; v.center = k.n->center;
        v.fs = fs; v.hop = hop; v.at = k.fa;
        v.ratio = k.ratio;
        v.z = std::move(k.z);
        const size_t T = k.dev.size(), H = v.ratio.size();
        v.midi.resize(T);
        v.db.resize(T);
        const double m0 = 69 + 12 * std::log2(k.f0 / 440);
        for (size_t t = 0; t < T; ++t) {
            v.midi[t] = float(m0 + k.dev[t]);
            double e = 1e-12;
            for (size_t q = 0; q < H * C; ++q) e += 2 * std::norm(v.z[q][t]) / double(C);
            v.db[t] = float(10 * std::log10(e));
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<float> voiceCurve(const Voice& v, const Note& n) {
    std::vector<double> p(v.midi.begin(), v.midi.end());
    const std::vector<double> d = bendCurve(p, v.hop / v.fs, n);
    std::vector<float> o(p.size());
    for (size_t i = 0; i < o.size(); ++i) o[i] = float(p[i] + d[i]);
    return o;
}

namespace {
bool touched(const Note& n) { return n.mute || n.gain != 0 || n.formant != 0 || n.timeEdited() || n.drift != 1 || n.vibrato != 1 || std::fabs(n.target - n.center) > 1e-6; }

// aggiunge a y (campioni [A, B)) la nota: g0 * com'era + com'e' adesso
void addVoice(std::vector<std::vector<float>>& y, long A, long B, const Voice& v, const Note& n, bool oldOne, bool newOne) {
    const size_t T = v.frames(), H = v.partials(), C = v.z.size() / std::max<size_t>(1, H);
    if (T < 3 || !H) return;
    const double fs = v.fs;
    const long hop = v.hop, va = std::max(v.at * hop, long((v.s - kPre) * fs)), vb = (v.at + long(T) - 1) * hop;
    std::vector<double> p(v.midi.begin(), v.midi.end()), d;
    d = bendCurve(p, hop / fs, n);
    // spostamento fermo fuori dal corpo della nota (la coda segue)
    std::vector<double> fo(T), fn(T), po(T), pn(T);
    for (size_t t = 0; t < T; ++t) { fo[t] = hz(p[t]); fn[t] = hz(p[t] + d[t]); }
    for (size_t t = 1; t < T; ++t) po[t] = po[t - 1] + 0.5 * (fo[t] + fo[t - 1]) * double(hop) / fs;
    // timbro: l'inviluppo resta dov'era, le armoniche ci scorrono sotto
    std::vector<double> env(H), g(H, 1);
    for (size_t h = 0; h < H; ++h) { double s = 1e-18; for (size_t c = 0; c < C; ++c) for (size_t t = 0; t < T; ++t) s += std::norm(v.z[c * H + h][t]); env[h] = 0.5 * std::log(s); }
    std::vector<double> sm(env);
    for (size_t h = 0; h < H; ++h) { double s = 0, w = 0; for (int q = -2; q <= 2; ++q) { const long j = long(h) + q; if (j < 0 || j >= long(H)) continue; const double k = 3 - std::abs(q); s += k * env[size_t(j)]; w += k; } sm[h] = s / w; }
    const double mv = n.target - n.center;
    if (mv != 0 || n.formant != 0)
        for (size_t h = 0; h < H; ++h) {
            const double u = double(h + 1) * std::pow(2.0, (mv - n.formant) / 12) - 1, w = std::clamp(u, 0.0, double(H - 1));
            const size_t i = std::min(size_t(w), H - 1), j = std::min(H - 1, i + 1);
            g[h] = std::exp(std::clamp(sm[i] + (w - double(i)) * (sm[j] - sm[i]) - sm[h], -1.6, 1.6));
        }
    const double G = n.mute ? 0 : std::pow(10.0, n.gain / 20);
    // tempo: dentro la nota si allunga, la coda si sposta
    const double s0 = n.s * fs, e0 = n.e * fs, s1 = n.os * fs, e1 = n.oe * fs, k = (e1 - s1) / std::max(1.0, e0 - s0);
    const bool tm = n.timeEdited();
    auto out = [&](double x) { return !tm ? x : x <= s0 ? x - s0 + s1 : x < e0 ? s1 + (x - s0) * k : e1 + (x - e0); };
    auto src = [&](double x) { return !tm ? x : x <= s1 ? x - s1 + s0 : x < e1 ? s0 + (x - s1) / k : e0 + (x - e1); };
    const double fin = 0.003 * fs, fout = 0.03 * fs;
    // tratti di un fotogramma d'uscita: fase e ampiezza interpolate, oscillatore a ricorrenza
    auto run = [&](bool nw) {
        const long oa = nw ? long(out(double(va))) : va, ob = nw ? long(out(double(vb))) : vb;
        const size_t S = size_t((ob - oa) / hop) + 2;
        std::vector<double> at(S), ph(S), fr(S);
        for (size_t q = 0; q < S; ++q) {
            at[q] = std::clamp((nw ? src(double(oa) + double(q) * double(hop)) : double(oa) + double(q) * double(hop)) / double(hop) - double(v.at), 0.0, double(T - 1));
            const size_t i = std::min(size_t(at[q]), T - 2);
            const double u = at[q] - double(i);
            const auto& f = nw ? fn : fo;
            fr[q] = f[i] + u * (f[i + 1] - f[i]);
            // com'era: fase misurata. Adesso: si parte dalla stessa fase e si integra la nuova altezza.
            if (!nw) ph[q] = po[i] + u * double(hop) / fs * (fo[i] + 0.5 * u * (fo[i + 1] - fo[i]));
            else if (!q) ph[q] = po[i] + u * double(hop) / fs * fo[i];
            else ph[q] = ph[q - 1] + 0.5 * (fr[q] + fr[q - 1]) * double(hop) / fs;
        }
        const long q0 = std::max(0L, (A - oa) / hop), q1 = std::min(long(S) - 1, (B - oa) / hop + 1);
        if (q0 >= q1) return;  // 13/12/2026: la nota finisce prima di A (o comincia dopo B): niente da scrivere, e at[q0] sarebbe fuori dal vettore (crash)
        for (size_t h = 0; h < H; ++h) {
            if (nw && fr[0] * v.ratio[h] > 0.47 * fs) break;
            const double amp = 2 * (nw ? G * g[h] : -1.0);
            if (amp == 0) continue;
            for (size_t c = 0; c < C; ++c) {
                const auto& z = v.z[c * H + h];
                auto rd = [&](double x) {  // Catmull-Rom sui fotogrammi
                    const long i = std::min(long(x), long(T) - 2);
                    const float u = float(x - double(i));
                    const cf b = z[size_t(i)], e = z[size_t(i) + 1], a = i ? z[size_t(i) - 1] : b, f = i + 2 < long(T) ? z[size_t(i) + 2] : e;
                    return b + 0.5f * u * (e - a + u * (2.f * a - 5.f * b + 4.f * e - f + u * (3.f * (b - e) + f - a)));
                };
                auto& o = y[std::min(c, y.size() - 1)];
                cf z0 = rd(at[size_t(q0)]);
                for (long q = q0; q < q1; ++q) {
                    const cf zm = rd(0.5 * (at[size_t(q)] + at[size_t(q) + 1])), z1 = rd(at[size_t(q) + 1]);
                    // parabola per i tre punti
                    const cf b = -3.f * z0 + 4.f * zm - z1, a2 = 2.f * z0 - 4.f * zm + 2.f * z1;
                    const double f0 = fr[size_t(q)] * v.ratio[h], df = (fr[size_t(q) + 1] - fr[size_t(q)]) * v.ratio[h] / double(hop);
                    std::complex<double> r = amp * std::polar(1.0, 2 * M_PI * std::fmod(ph[size_t(q)] * v.ratio[h], 1.0)), st = std::polar(1.0, 2 * M_PI * (f0 + 0.5 * df) / fs);
                    const std::complex<double> st2 = std::polar(1.0, 2 * M_PI * df / fs);
                    const long base = oa + q * hop;
                    for (long i = 0; i < hop; ++i) {
                        const long j = base + i;
                        if (j >= A && j < B) {
                            const float u = float(i) / float(hop);
                            const cf zz = z0 + u * (b + u * a2);
                            double w = 1;
                            if (double(j - oa) < fin) w = double(j - oa) / fin;
                            if (double(ob - j) < fout) w = std::min(w, std::max(0.0, double(ob - j) / fout));
                            o[size_t(j - A)] += float(w * (zz.real() * r.real() - zz.imag() * r.imag()));
                        }
                        r *= st;
                        st *= st2;
                    }
                    z0 = z1;
                }
            }
        }
    };
    if (oldOne) run(false);
    if (newOne && !n.mute) run(true);
}
}  // namespace

Audio renderPoly(const Audio& a, double fs, const Voices& vs, const std::vector<Note>& notes, const Audio* prev, double from, double to) {
    if (a.empty() || a[0].empty()) return a;
    const long n = long(a[0].size());
    const bool part = prev && prev->size() == a.size() && (*prev)[0].size() == a[0].size() && to > from;
    Audio y = part ? *prev : a;
    const long A = part ? std::clamp(long(from * fs), 0L, n) : 0, B = part ? std::clamp(long(to * fs) + 1, A, n) : n;
    std::map<int, const Voice*> by;
    for (const auto& v : vs) by[v->id] = v.get();
    // a pezzi, ognuno su un processore (corti se il tratto e' corto: un ritocco si sente subito)
    const long S = std::clamp((B - A) / 16, long(0.12 * fs), long(2 * fs));
    const size_t K = size_t((B - A + S - 1) / S);
    parallelFor(K, 1, [&](size_t kb, size_t ke) {
        for (size_t k = kb; k < ke; ++k) {
            const long p = A + long(k) * S, q = std::min(B, p + S);
            std::vector<std::vector<float>> d(a.size(), std::vector<float>(size_t(q - p), 0.f));
            bool any = false;
            auto near = [&](const Note& m) { const double s = std::min(m.s, m.os) - 0.1, e = std::max(m.e, m.oe) + kTail + 0.1; return s * fs < double(q) && e * fs > double(p); };
            for (const Note& m : notes) {
                if ((!m.copy && !touched(m)) || !near(m)) continue;
                const auto it = by.find(m.id);
                if (it == by.end()) continue;
                any = true;
                addVoice(d, p, q, *it->second, m, !m.copy, true);
                if (!m.copy && (!m.timeEdited() || m.os == m.s)) continue;
                // l'attacco (dita, martelletto, plettro) si sposta con la nota: la parte che le spetta del resto
                const long w0 = long((m.s - 0.008) * fs), wl = long(0.055 * fs), mv = std::lround((m.os - m.s) * fs);
                if (w0 < 0 || w0 + wl >= n) continue;
                double mine = 0, all = 0;
                std::vector<std::vector<float>> r(a.size());
                for (size_t c = 0; c < a.size(); ++c) r[c].assign(a[c].begin() + w0, a[c].begin() + w0 + wl);
                for (const Note& o : notes) {
                    const auto io = by.find(o.id);
                    if (io == by.end() || (o.copy && o.id != m.id) || o.s > m.s + 0.06 || o.e + kTail < m.s) continue;
                    addVoice(r, w0, w0 + wl, *io->second, o, true, false);
                    if (std::fabs(o.s - m.s) < 0.02) { float pk = -120; for (float x : io->second->db) pk = std::max(pk, x); const double e = std::pow(10.0, pk / 20); all += e; if (o.id == m.id) mine = e; }
                }
                const double sh = all > 0 ? mine / all : 1;
                for (size_t c = 0; c < a.size(); ++c) for (long i = 0; i < wl; ++i) {
                    const float x = float(sh * r[c][size_t(i)] * std::min({1.0, double(i) / (0.004 * fs), double(wl - i) / (0.03 * fs)}));
                    if (!m.copy && w0 + i >= p && w0 + i < q) d[c][size_t(w0 + i - p)] -= x;
                    if (!m.mute && w0 + i + mv >= p && w0 + i + mv < q) d[c][size_t(w0 + i + mv - p)] += x;
                }
            }
            for (size_t c = 0; c < a.size(); ++c) {
                if (part) std::copy(a[c].begin() + p, a[c].begin() + q, y[c].begin() + p);
                if (any) for (long i = p; i < q; ++i) y[c][size_t(i)] = a[c][size_t(i)] + d[c][size_t(i - p)];
            }
        }
    });
    return y;
}

Audio soloNotes(const Audio& a, double fs, const Voices& vs, const std::vector<Note>& notes, double from, double to) {
    if (a.empty() || a[0].empty()) return a;
    const long n = long(a[0].size()), A = std::clamp(long(from * fs), 0L, n), B = std::clamp(long(to * fs), A, n);
    Audio y(a.size(), std::vector<float>(size_t(B - A), 0.f));
    for (const Note& m : notes) for (const auto& v : vs) if (v->id == m.id) addVoice(y, A, B, *v, m, false, true);
    return y;
}

bool findNote(const Audio& a, double fs, double at, double midi, Note& out) {
    if (a.empty() || a[0].empty()) return false;
    const long n = long(a[0].size());
    std::vector<float> x(a[0]);
    if (a.size() > 1) for (long i = 0; i < n; ++i) x[size_t(i)] = 0.5f * (x[size_t(i)] + a[1][size_t(i)]);
    int N = 1024;
    while (N < 0.075 * fs) N *= 2;
    Probe big(N * 2, fs), sm(N, fs);
    auto sal = [&](Probe& p, double m) { double s = 0; for (int h = 1; h <= 8; ++h) { const double f = hz(m) * h * std::sqrt(1 + 1.5e-4 * h * h); if (f > 0.45 * fs) break; s += std::sqrt(std::abs(p.at(f)) / h); } return s; };
    big.load(x, std::clamp(long((at + 0.03) * fs), 0L, n - 1), 0, n);
    double bm = midi, bs = -1;
    for (double d = -0.6; d <= 0.601; d += 0.02) { const double v = sal(big, midi + d) * (1 - 0.1 * std::fabs(d)); if (v > bs) bs = v, bm = midi + d; }
    const double hs = 0.01;
    auto lev = [&](double t) { sm.load(x, std::clamp(long(t * fs), 0L, n - 1), 0, n); double s = 0; for (int h = 1; h <= 4; ++h) s += std::norm(sm.at(hz(bm) * h * std::sqrt(1 + 1.5e-4 * h * h))); return s; };
    const double l0 = lev(at);
    if (!(l0 > 1e-10)) return false;
    double s = at, e = at, top = l0;
    for (double t = at - hs; t > 0 && at - t < 6; t -= hs) { const double v = lev(t); top = std::max(top, v); if (v < 0.05 * top) break; s = t; }
    for (double t = at + hs; t < double(n) / fs && t - at < 6; t += hs) { const double v = lev(t); if (v < 0.01 * top || v > 6 * top) break; e = t; }
    s = std::max(0.0, s + 0.02);  // la finestra anticipa
    if (e - s < 0.06) e = std::min(double(n) / fs, s + 0.12);
    out = Note();
    out.s = out.os = s; out.e = out.oe = e;
    out.center = out.target = bm;
    return e - s >= 0.05;
}
double voicePitch(const Voice& v, double s, double e) {
    double w = 0, m = 0;
    for (size_t i = 0; i < v.frames(); ++i) {
        const double t = double((v.at + long(i)) * v.hop) / v.fs;
        if (t < s + 0.02 || t > e) continue;
        const double q = std::pow(10.0, v.db[i] / 20);
        w += q; m += q * v.midi[i];
    }
    return w > 1e-9 ? m / w : v.center;
}
}  // namespace corista
