// FCP CORISTA - tonalita' e assistente di intonazione.
// Tonalita': peso di ogni nota (durata e livello) confrontato con i profili di Krumhansl e Kessler, dopo aver misurato
// l'accordatura generale. Assistente: per ogni nota i gradi vicini della scala, scelti insieme lungo la frase (Viterbi):
// conta la distanza, ma anche l'intervallo che la voce ha davvero cantato rispetto alla nota prima.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>

#include "corista/Corista.h"

namespace corista {
namespace {
constexpr unsigned deg(std::initializer_list<int> l) { unsigned m = 0; for (int i : l) m |= 1u << i; return m; }
const ScaleInfo kScales[] = {
    {"major", "Major", deg({0, 2, 4, 5, 7, 9, 11})},
    {"minor", "Minor", deg({0, 2, 3, 5, 7, 8, 10})},
    {"harmonic", "Harmonic minor", deg({0, 2, 3, 5, 7, 8, 11})},
    {"melodic", "Melodic minor", deg({0, 2, 3, 5, 7, 9, 11})},
    {"dorian", "Dorian", deg({0, 2, 3, 5, 7, 9, 10})},
    {"phrygian", "Phrygian", deg({0, 1, 3, 5, 7, 8, 10})},
    {"lydian", "Lydian", deg({0, 2, 4, 6, 7, 9, 11})},
    {"mixolydian", "Mixolydian", deg({0, 2, 4, 5, 7, 9, 10})},
    {"majpent", "Major pentatonic", deg({0, 2, 4, 7, 9})},
    {"minpent", "Minor pentatonic", deg({0, 3, 5, 7, 10})},
    {"blues", "Blues", deg({0, 3, 5, 6, 7, 10})},
    {"chromatic", "Chromatic", 0xFFF},
};
const double kMaj[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
const double kMin[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
double corr(const double* a, const double* p, int root) {
    double ma = 0, mp = 0, sab = 0, sa = 0, sp = 0;
    for (int i = 0; i < 12; ++i) ma += a[i] / 12, mp += p[i] / 12;
    for (int i = 0; i < 12; ++i) {
        const double x = a[(i + root) % 12] - ma, y = p[i] - mp;
        sab += x * y; sa += x * x; sp += y * y;
    }
    return sa > 0 ? sab / std::sqrt(sa * sp) : 0;
}
}  // namespace

int scaleCount() { return int(sizeof kScales / sizeof kScales[0]); }
const ScaleInfo& scaleInfo(int i) { return kScales[std::clamp(i, 0, scaleCount() - 1)]; }

std::vector<KeyGuess> detectKey(const std::vector<Note>& notes, int maxGuesses) {
    KeyGuess b;
    double cx = 0, cy = 0, tot = 0;
    for (const Note& n : notes) {
        const double w = std::min(1.5, n.e - n.s);
        if (w < 0.09) continue;
        cx += w * std::cos(2 * M_PI * n.center);
        cy += w * std::sin(2 * M_PI * n.center);
        tot += w;
    }
    if (tot <= 0) return {b};
    // accordatura: solo se le note sono davvero raccolte attorno a un valore
    const double foc = std::hypot(cx, cy) / tot;
    b.tuning = foc > 0.35 ? std::atan2(cy, cx) / (2 * M_PI) * 100 : 0;
    if (std::fabs(b.tuning) < 6) b.tuning = 0;
    for (const Note& n : notes) {
        const double w = std::min(1.5, n.e - n.s), c = n.center - b.tuning / 100;
        if (w < 0.09) continue;
        const int k = int(std::floor(c));
        const double fr = c - k;  // una nota a meta' fra due semitoni conta un po' per tutti e due
        const double up = fr < 0.35 ? 0 : fr > 0.65 ? 1 : (fr - 0.35) / 0.3;
        b.hist[((k % 12) + 12) % 12] += w * (1 - up);
        b.hist[(((k + 1) % 12) + 12) % 12] += w * up;
    }
    const double mx = *std::max_element(b.hist, b.hist + 12);
    double h[12];
    for (int i = 0; i < 12; ++i) { b.hist[i] = mx > 0 ? b.hist[i] / mx : 0; h[i] = b.hist[i]; }
    // l'ultima nota lunga e' spesso la tonica
    for (size_t i = notes.size(); i-- > 0;)
        if (notes[i].e - notes[i].s > 0.25) { h[((int(std::lround(notes[i].center - b.tuning / 100)) % 12) + 12) % 12] += 0.25; break; }
    struct R { double s; int root, scale; };
    std::vector<R> all;
    for (int r = 0; r < 12; ++r) { all.push_back({corr(h, kMaj, r), r, 0}); all.push_back({corr(h, kMin, r), r, 1}); }
    std::sort(all.begin(), all.end(), [](const R& x, const R& y) { return x.s > y.s; });
    double z = 0;
    for (const R& r : all) z += std::exp(9 * r.s);
    std::vector<KeyGuess> out;
    for (int i = 0; i < std::min<int>(maxGuesses, int(all.size())); ++i) {
        KeyGuess g = b;
        g.root = all[size_t(i)].root;
        g.scale = all[size_t(i)].scale;
        g.conf = std::exp(9 * all[size_t(i)].s) / z;
        if (g.scale == 1) {  // minore: sesto e settimo grado come li canta la voce
            const double b6 = b.hist[(g.root + 8) % 12], s6 = b.hist[(g.root + 9) % 12], b7 = b.hist[(g.root + 10) % 12], s7 = b.hist[(g.root + 11) % 12];
            const bool up7 = s7 > 0.15 && s7 > 1.5 * b7, up6 = s6 > 0.15 && s6 > 1.5 * b6;
            g.scale = up7 ? (up6 ? 3 : 2) : up6 ? 4 : 1;
        } else {
            const double f4 = b.hist[(g.root + 5) % 12], s4 = b.hist[(g.root + 6) % 12], b7 = b.hist[(g.root + 10) % 12], s7 = b.hist[(g.root + 11) % 12];
            if (b7 > 0.15 && b7 > 1.5 * s7) g.scale = 7;
            else if (s4 > 0.15 && s4 > 1.5 * f4) g.scale = 6;
        }
        out.push_back(g);
    }
    return out;
}

bool speechLike(const std::vector<Note>& notes, const std::vector<KeyGuess>& k) {
    if (notes.size() < 8) return false;
    std::vector<double> d;
    for (const Note& n : notes) d.push_back(n.e - n.s);
    std::nth_element(d.begin(), d.begin() + long(d.size() / 2), d.end());
    return d[d.size() / 2] < 0.14 && (k.empty() || k[0].conf < 0.7);
}

Style stylePreset(const std::string& k) {
    Style s;
    if (k == "modern") { s.strength = 0.95; s.drift = 0.3; s.vibrato = 0.9; s.glide = 45; s.tolerance = 4; }
    else if (k == "hard") { s.strength = 1; s.drift = 0; s.vibrato = 0.08; s.glide = 4; s.tolerance = 0; }
    return s;
}

AssistReport assist(const Track& t, std::vector<Note>& notes, const Scale& sc, const Style& st, const Grid& g) {
    AssistReport r;
    r.total = int(notes.size());
    const double tun = sc.tuning / 100;
    const size_t N = notes.size();
    struct Cd { int m; double cost; double acc; int back; };
    std::vector<std::vector<Cd>> c(N);
    for (size_t i = 0; i < N; ++i) {
        const double p = notes[i].center - tun, dur = notes[i].e - notes[i].s;
        if (notes[i].locked) {  // scelta dell'utente: vale come riferimento per le vicine
            c[i].push_back({int(std::lround(notes[i].target - tun)), 0, 0, 0});
            continue;
        }
        const int b = int(std::floor(p));
        for (int m = b - 2; m <= b + 3; ++m) {
            const double d = std::fabs(p - m);
            double cost = d * d * 3.0;
            if (!sc.has(m)) {
                // fuori scala: ammessa solo se cantata lunga, precisa e proprio li'
                if (d > 0.22 || dur < 0.16) continue;
                cost += 0.55;
            }
            c[i].push_back({m, cost * std::clamp(dur / 0.2, 0.4, 1.6), 0, 0});
        }
        if (c[i].empty()) c[i].push_back({int(std::lround(p)), 1, 0, 0});
    }
    for (size_t i = 0; i < N; ++i)
        for (Cd& x : c[i]) {
            x.acc = x.cost;
            if (!i) continue;
            const double gap = notes[i].s - notes[i - 1].e, w = gap < 0.35 ? 1.1 : 0.15;  // dentro la frase conta l'intervallo
            double best = 1e18;
            for (size_t k = 0; k < c[i - 1].size(); ++k) {
                const double iv = (x.m - c[i - 1][k].m) - (notes[i].center - notes[i - 1].center);
                const double v = c[i - 1][k].acc + w * std::min(1.5, iv * iv);
                if (v < best) { best = v; x.back = int(k); }
            }
            x.acc += best;
        }
    std::vector<int> pick(N, 0);
    if (N) {
        int k = 0;
        for (size_t q = 1; q < c[N - 1].size(); ++q) if (c[N - 1][q].acc < c[N - 1][size_t(k)].acc) k = int(q);
        for (size_t i = N; i-- > 0;) { pick[i] = k; k = c[i][size_t(k)].back; }
    }
    // livello: media delle note vicine, si alza solo chi resta sotto
    std::vector<double> lv(N, -120);
    for (size_t i = 0; i < N; ++i) {
        double e = 0;
        int m = 0;
        for (size_t f = size_t(notes[i].s * t.fs / t.hop); f < t.frames() && t.timeOf(f) < notes[i].e; ++f, ++m) e += std::pow(10.0, t.db[f] / 10.0);
        if (m && e > 0) lv[i] = 10 * std::log10(e / m);
    }
    double wsum = 0;
    for (size_t i = 0; i < N; ++i) {
        Note& n = notes[i];
        const double w = std::min(1.0, n.e - n.s);
        wsum += w;
        const double goal = c[i][size_t(pick[i])].m + tun;
        r.before += w * std::fabs(n.center - goal) * 100;
        if (n.locked) { ++r.locked; r.after += w * std::fabs(n.target - goal) * 100; continue; }
        n.flags = 0;
        const double dur = n.e - n.s, dev = n.center - goal, tol = st.tolerance / 100;
        // sicurezza: distanza dalla seconda scelta fra i gradi della scala
        double d1 = 9, d2 = 9;
        for (int m = int(std::floor(n.center - tun)) - 2; m <= int(std::floor(n.center - tun)) + 3; ++m)
            if (sc.has(m)) { const double d = std::fabs(n.center - tun - m); if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d; }
        n.conf = std::clamp((d2 - d1) / 0.6, 0.0, 1.0);
        const bool chrom = !sc.has(c[i][size_t(pick[i])].m);
        if (dur < 0.09) n.flags |= fShort;
        if (chrom) n.flags |= fChromatic, ++r.chromatic;
        if (dur >= 0.09 && (n.conf < 0.45 || (chrom && dur > 0.2) || std::fabs(dev) > 0.75)) n.flags |= fDoubt, ++r.doubt;
        // le note di passaggio brevissime si correggono meno: li' l'orecchio sente il gesto, non la nota
        const double k = st.strength * ((n.flags & fShort) && st.glide > 10 ? 0.5 : 1.0);
        if (std::fabs(dev) <= tol) { n.target = n.center; n.flags |= fKept; ++r.kept; }
        else { n.target = n.center - dev * k; ++r.moved; }
        n.drift = st.drift;
        n.vibrato = st.vibrato;
        n.glide = st.glide;
        n.gain = 0;
        if (st.level > 0) {
            double sw = 0, sv = 0;
            for (size_t q = i > 6 ? i - 6 : 0; q < std::min(N, i + 7); ++q) { const double ww = notes[q].e - notes[q].s; sw += ww; sv += ww * lv[q]; }
            n.gain = std::clamp((sv / sw - lv[i]) * st.level, 0.0, 6.0);
        }
        r.after += w * std::fabs(n.target - goal) * 100;
    }
    // tempo: l'inizio di ogni nota verso la griglia, senza accavallarsi
    for (size_t i = 0; i < N; ++i) if (!notes[i].locked) { notes[i].os = notes[i].s; notes[i].oe = notes[i].e; }
    if (st.timing > 0 && g.beat > 0 && g.div > 0) {
        const double q = g.beat / g.div;
        for (size_t i = 0; i < N; ++i) {
            Note& n = notes[i];
            if (n.locked || n.e - n.s < 0.09) continue;
            const double gr = std::round((n.s - g.offset) / q) * q + g.offset, d = gr - n.s;
            if (std::fabs(d) > 0.35 * q) continue;  // troppo lontana: potrebbe essere voluta
            const bool leg = i && n.s - notes[i - 1].e < 0.002;
            const double lo = i ? (leg ? notes[i - 1].os + 0.5 * (n.s - notes[i - 1].s) : notes[i - 1].oe) : 0;
            n.os = std::clamp(n.s + d * st.timing, lo, n.e - 0.6 * (n.e - n.s));
            if (leg) notes[i - 1].oe = n.os;
        }
    }
    if (wsum > 0) r.before /= wsum, r.after /= wsum;
    return r;
}

AssistReport assistPoly(const Voices& vs, std::vector<Note>& notes, const Scale& sc, const Style& st, const Grid& g) {
    AssistReport r;
    r.total = int(notes.size());
    const double tun = sc.tuning / 100;
    const size_t N = notes.size();
    std::vector<int> pick(N);
    std::vector<double> second(N, 1), lv(N, -120);
    for (const auto& v : vs) for (size_t i = 0; i < N; ++i) if (notes[i].id == v->id) { float m = -120; for (float d : v->db) m = std::max(m, d); lv[i] = m; }
    for (size_t i = 0; i < N; ++i) {
        const double p = notes[i].center - tun, dur = notes[i].e - notes[i].s;
        if (notes[i].locked) { pick[i] = int(std::lround(notes[i].target - tun)); continue; }
        double b = 1e9, b2 = 1e9;
        pick[i] = int(std::lround(p));
        for (int m = int(std::floor(p)) - 2; m <= int(std::floor(p)) + 3; ++m) {
            const double d = std::fabs(p - m);
            double c = d * d * 3;
            if (!sc.has(m)) { if (d > 0.3 || dur < 0.1) continue; c += 0.55; }  // negli accordi le note estranee pulite sono quasi sempre volute
            if (c < b) { b2 = b; b = c; pick[i] = m; } else b2 = std::min(b2, c);
        }
        second[i] = std::clamp((std::sqrt(std::min(b2, 9.0) / 3) - std::sqrt(b / 3)) / 0.6, 0.0, 1.0);
    }
    // due note insieme non finiscono mai sulla stessa altezza: la piu' lontana torna al suo semitono
    std::vector<char> clash(N, 0);
    for (size_t i = 0; i < N; ++i) for (size_t j = i + 1; j < N && notes[j].s < notes[i].e; ++j) {
        if (pick[i] != pick[j] || std::min(notes[i].e, notes[j].e) - notes[j].s < 0.05) continue;
        size_t k = std::fabs(notes[i].center - tun - pick[i]) > std::fabs(notes[j].center - tun - pick[j]) ? i : j;
        if (notes[k].locked) k = k == i ? j : i;
        if (notes[k].locked || std::fabs(notes[i].center - notes[j].center) < 0.5) continue;
        pick[k] = int(std::lround(notes[k].center - tun));
        clash[k] = 1;
    }
    double wsum = 0;
    for (size_t i = 0; i < N; ++i) {
        Note& n = notes[i];
        const double w = std::min(1.0, n.e - n.s), goal = pick[i] + tun, dev = n.center - goal;
        wsum += w;
        r.before += w * std::fabs(dev) * 100;
        if (n.locked) { ++r.locked; r.after += w * std::fabs(n.target - goal) * 100; continue; }
        n.flags = 0;
        n.conf = second[i];
        const bool chrom = !sc.has(pick[i]);
        if (n.e - n.s < 0.09) n.flags |= fShort;
        if (chrom) n.flags |= fChromatic, ++r.chromatic;
        if (clash[i] || n.conf < 0.4 || std::fabs(dev) > 0.75) n.flags |= fDoubt, ++r.doubt;
        if (std::fabs(dev) <= std::max(0.02, st.tolerance / 125)) { n.target = n.center; n.flags |= fKept; ++r.kept; }  // uno strumento gia' accordato resta com'e'
        else { n.target = n.center - dev * st.strength; ++r.moved; }
        n.drift = st.drift;
        n.vibrato = st.vibrato;
        n.glide = st.glide;
        n.gain = 0;
        if (st.level > 0 && lv[i] > -90) {
            double sw = 0, sv = 0;
            for (size_t q = i > 12 ? i - 12 : 0; q < std::min(N, i + 13); ++q) if (lv[q] > -90) { const double ww = notes[q].e - notes[q].s; sw += ww; sv += ww * lv[q]; }
            if (sw > 0) n.gain = std::clamp((sv / sw - lv[i]) * st.level, 0.0, 6.0);
        }
        n.os = n.s; n.oe = n.e;
        if (st.timing > 0 && g.beat > 0 && g.div > 0 && n.e - n.s >= 0.09) {  // tutto l'accordo va verso lo stesso punto della griglia
            const double q = g.beat / g.div, d = std::round((n.s - g.offset) / q) * q + g.offset - n.s;
            if (std::fabs(d) < 0.35 * q) { n.os = std::max(0.0, n.s + d * st.timing); n.oe = n.os + (n.e - n.s); }
        }
        r.after += w * std::fabs(n.target - goal) * 100;
    }
    if (wsum > 0) r.before /= wsum, r.after /= wsum;
    return r;
}

std::string midiFile(const std::vector<Note>& notes, double offset, double bpm) {
    struct Ev { long t; int on, key, vel; };
    std::vector<Ev> ev;
    if (!(bpm > 0)) bpm = 120;
    const double tps = 480 * bpm / 60;
    for (const Note& n : notes) {
        if (n.mute) continue;
        const int k = std::clamp(int(std::lround(n.target)), 0, 127);
        ev.push_back({long(std::max(0.0, n.os + offset) * tps), 1, k, 96});
        ev.push_back({std::max(long(std::max(0.0, n.oe + offset) * tps), ev.back().t + 1), 0, k, 0});
    }
    std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t != b.t ? a.t < b.t : a.on < b.on; });
    std::string tr;
    auto var = [&](unsigned long v) { char b[5]; int n = 0; do { b[n++] = char(v & 127); v >>= 7; } while (v && n < 5); while (n--) tr += char((unsigned char)b[n] | (n ? 0x80 : 0)); };
    auto be = [](std::string& s, unsigned long v, int n) { while (n--) s += char((v >> (8 * n)) & 255); };
    var(0); tr += "\xFF\x51\x03"; be(tr, (unsigned long)(60000000 / bpm), 3);
    long last = 0;
    for (const Ev& e : ev) { var((unsigned long)(e.t - last)); last = e.t; tr += char(e.on ? 0x90 : 0x80); tr += char(e.key); tr += char(e.vel); }
    var(0); tr += std::string("\xFF\x2F\x00", 3);
    std::string f = "MThd";
    be(f, 6, 4); be(f, 0, 2); be(f, 1, 2); be(f, 480, 2);
    f += "MTrk"; be(f, tr.size(), 4);
    return f + tr;
}
}  // namespace corista
