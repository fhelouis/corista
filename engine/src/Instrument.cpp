// FCP CORISTA - strumenti (vedi Corista.h): estensione per l'analisi, note, centro della nota come lo sente l'orecchio.
// L'idea: su uno strumento il vibrato, il bending della chitarra, il glissato del contrabbasso e il portamento del violino
// sono il modo di suonare, non errori. Si misura il centro della nota senza farsi ingannare da questi gesti e si sposta
// tutta la nota della stessa quantita' (deriva e vibrato a 1 nella sintesi): la forma suonata resta identica.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <algorithm>
#include <cmath>
#include <set>

#include "corista/Corista.h"

namespace corista {
namespace {
const Instrument kInst[] = {
    {"", 60, 1150, false},        // voce
    {"bass", 28, 620, true},      // contrabbasso e basso elettrico (Si grave a 5 corde: 31 Hz)
    {"cello", 58, 1500, false},   // violoncello (Do 65 Hz)
    {"viola", 120, 1700, false},  // viola (Do 131 Hz)
    {"violin", 180, 3300, false}, // violino (Sol 196 Hz .. Mi 2637 Hz)
    {"guitar", 68, 1500, true},   // chitarra (Mi 82 Hz, Re abbassato 73 Hz)
    {"winds", 40, 2300, false},   // fiati e ottoni (tuba .. flauto)
    {"other", 40, 2000, false},   // altro strumento a una nota per volta
};
constexpr int kN = int(sizeof kInst / sizeof kInst[0]);

// fotogrammi con altezza fra s ed e
std::vector<size_t> voicedIn(const Track& t, const Note& n) {
    const double hs = t.hop / t.fs;
    const size_t F = t.frames();
    const size_t a = size_t(std::max(0.0, std::ceil(n.s / hs))), b = std::min(F, size_t(std::max(0.0, std::floor(n.e / hs))) + 1);
    std::vector<size_t> v;
    for (size_t i = a; i < b; ++i) if (t.midi[i] > 0) v.push_back(i);
    return v;
}
// curva senza vibrato: media mobile su 170 ms (un ciclo intero di un vibrato da 6 Hz) dei soli fotogrammi con altezza
std::vector<double> smooth(const Track& t, const std::vector<size_t>& v) {
    const double hs = t.hop / t.fs;
    const long R = std::max(1L, long(std::lround(0.085 / hs)));
    std::vector<double> o(v.size());
    for (size_t k = 0; k < v.size(); ++k) {
        double s = 0;
        int m = 0;
        for (size_t q = 0; q < v.size(); ++q) {
            if (long(v[q]) < long(v[k]) - R) continue;
            if (long(v[q]) > long(v[k]) + R) break;
            s += t.midi[v[q]];
            ++m;
        }
        o[k] = s / m;
    }
    return o;
}
// altezza all'inizio o alla fine di una nota (mediana dei primi o degli ultimi 15 ms con altezza), solo dove il suono e'
// ancora forte: la coda di una corda che si spegne, o il dito che la lascia, non sono un bending
double edgePitch(const Track& t, const Note& n, bool end) {
    std::vector<size_t> v = voicedIn(t, n);
    if (v.empty()) return n.center;
    float pk = -120;
    for (size_t i : v) pk = std::max(pk, t.db[i]);
    v.erase(std::remove_if(v.begin(), v.end(), [&](size_t i) { return t.db[i] < pk - 12; }), v.end());
    if (v.empty()) return n.center;
    const size_t k = std::min(v.size(), size_t(std::max(1L, long(std::lround(0.015 * t.fs / t.hop)))));
    std::vector<double> m;
    for (size_t q = 0; q < k; ++q) m.push_back(t.midi[v[end ? v.size() - 1 - q : q]]);
    std::nth_element(m.begin(), m.begin() + long(m.size() / 2), m.end());
    return m[m.size() / 2];
}
// nota breve in cui l'altezza scorre: un pezzo di glissato, la salita di un bending, una scivolata dentro o fuori la nota
bool moving(const Track& t, const Note& n) {
    if (n.e - n.s > 0.2) return false;
    return std::fabs(edgePitch(t, n, true) - edgePitch(t, n, false)) > 0.5;
}
// un nuovo attacco (corda pizzicata di nuovo) all'istante s
bool attackAt(const Track& t, double s) {
    const double hs = t.hop / t.fs;
    const long F = long(t.frames()), k = long(std::lround(s / hs)), a = long(std::lround(0.06 / hs)), b = long(std::lround(0.03 / hs));
    float lo = 200, hi = -200;
    for (long q = std::max(0L, k - a); q < std::min(F, k); ++q) lo = std::min(lo, t.db[size_t(q)]);
    for (long q = std::max(0L, k); q < std::min(F, k + b); ++q) hi = std::max(hi, t.db[size_t(q)]);
    return hi - lo > 6;
}
size_t attackFrames(const Track& t, size_t n) { return n > 24 ? size_t(std::lround(0.04 * t.fs / t.hop)) : 0; }  // l'attacco di una corda e' crescente
}  // namespace

int instrumentCount() { return kN; }
const Instrument& instrumentInfo(int i) { return kInst[std::clamp(i, 0, kN - 1)]; }
int instrumentIndex(const std::string& key) {
    for (int i = 0; i < kN; ++i) if (key == kInst[i].key) return i;
    return 0;
}

Track analyseFor(const Audio& a, double fs, const std::string& inst, const std::function<bool(double)>& progress) {
    const int i = instrumentIndex(inst);
    if (i == 0) return analysePitch(a, fs, progress);
    return analysePitch(a, fs, progress, kInst[i].fmin, kInst[i].fmax);
}

void measureInstrument(const Track& t, Note& n) {
    const std::vector<size_t> v0 = voicedIn(t, n);
    if (v0.size() < 6) { measure(t, n); return; }
    const size_t skip = attackFrames(t, v0.size());
    const std::vector<size_t> v(v0.begin() + long(skip), v0.end());
    const size_t N = v.size();
    // curva appena ripulita (mediana su 25 ms) e curva senza vibrato (170 ms): la differenza dice quanto e' largo il vibrato
    std::vector<double> r(N), w(N);
    for (size_t k = 0; k < N; ++k) {
        std::vector<double> m;
        for (size_t q = k > 2 ? k - 2 : 0; q < std::min(N, k + 3); ++q) m.push_back(t.midi[v[q]]);
        std::nth_element(m.begin(), m.begin() + long(m.size() / 2), m.end());
        r[k] = m[m.size() / 2];
    }
    const std::vector<double> ps = smooth(t, v);
    // ampiezza del vibrato: mediana dello scarto (su una sinusoide vale quanto la media quadratica), cosi' i pochi
    // fotogrammi di uno slide non la gonfiano
    double pk = -120;
    std::vector<double> dv(N);
    for (size_t k = 0; k < N; ++k) dv[k] = std::fabs(r[k] - ps[k]), pk = std::max(pk, double(t.db[v[k]]));
    std::nth_element(dv.begin(), dv.begin() + long(N / 2), dv.end());
    const double vib = dv[N / 2];
    for (size_t k = 0; k < N; ++k) w[k] = (0.05 + t.conf[v[k]]) * std::pow(10.0, std::max(-30.0, t.db[v[k]] - pk) / 40);
    // il tratto fermo piu' lungo: l'altezza resta dentro una banda larga quanto il vibrato. E' il centro della nota come lo
    // sente l'orecchio; la salita di un bending, uno slide del basso o un glissato restano fuori e non lo spostano
    const double band = std::max(0.6, 3.2 * vib);
    std::multiset<double> in;
    size_t bi = 0, bj = 0, a = 0;
    for (size_t b = 0; b < N; ++b) {
        in.insert(r[b]);
        while (*in.rbegin() - *in.begin() > band) in.erase(in.find(r[a++]));
        if (b + 1 - a > bj - bi) bi = a, bj = b + 1;
    }
    double sw = 0, sv = 0;
    for (size_t k = bi; k < bj; ++k) sw += w[k], sv += w[k] * r[k];
    const double old = n.center;
    n.center = sw > 0 ? sv / sw : ps[N / 2];
    if (n.target == old) n.target = n.center;
}

double bendRange(const Track& t, const Note& n) {
    const std::vector<size_t> v0 = voicedIn(t, n);
    if (v0.size() < 10) return 0;
    // senza un nuovo attacco (salita di un bending unita alla nota) l'inizio fa parte del gesto e si guarda tutto
    const std::vector<size_t> v(v0.begin() + long(attackAt(t, n.s) ? attackFrames(t, v0.size()) : 0), v0.end());
    std::vector<double> ps = smooth(t, v);
    std::sort(ps.begin(), ps.end());
    // dentro la nota (curva senza vibrato), e all'inizio o alla fine: la salita del bending, la scivolata dentro la nota
    double r = ps[ps.size() * 19 / 20] - ps[ps.size() / 20];
    if (!attackAt(t, n.s)) r = std::max(r, std::fabs(edgePitch(t, n, false) - n.center));
    return std::max(r, std::fabs(edgePitch(t, n, true) - n.center));
}

void measureFor(const Track& t, const std::string& inst, Note& n) {
    if (instrumentIndex(inst) == 0) measure(t, n);
    else measureInstrument(t, n);
}

std::vector<Note> segmentFor(const Track& t, const std::string& inst) {
    const int i = instrumentIndex(inst);
    if (i == 0) return segment(t);
    // i cambi di nota si cercano su una curva mediana di 100 ms: il vibrato largo del violino non spezza le note
    const size_t F = t.frames(), R = size_t(std::max(1L, long(std::lround(0.05 * t.fs / t.hop))));
    std::vector<float> c(F, 0.f), w;
    for (size_t f = 0; f < F; ++f) {
        if (t.midi[f] <= 0) continue;
        w.clear();
        for (size_t q = f > R ? f - R : 0; q < std::min(F, f + R + 1); ++q) if (t.midi[q] > 0) w.push_back(t.midi[q]);
        std::nth_element(w.begin(), w.begin() + long(w.size() / 2), w.end());
        c[f] = w[w.size() / 2];
    }
    std::vector<Note> ns = segmentCurve(t, c, kInst[i].plucked, measureInstrument);
    // i pezzi in movimento (glissato, salita del bending, scivolata) vanno con la nota in cui arrivano, o da cui partono:
    // cosi' il gesto si sposta tutto insieme alla nota e non diventa una scaletta di semitoni corretti uno per uno
    auto joined = [&](const Note& a, const Note& b) {  // a finisce dove comincia b, senza un nuovo attacco
        return b.s - a.e < 0.02 && std::fabs(edgePitch(t, a, true) - edgePitch(t, b, false)) < 0.4 && !(kInst[i].plucked && attackAt(t, b.s));
    };
    for (size_t k = ns.size(); k-- > 1;) {
        Note& a = ns[k - 1];
        Note& b = ns[k];
        if (!moving(t, a) || !joined(a, b) || a.locked || b.locked) continue;
        b.s = a.s, b.os = a.os;
        measureInstrument(t, b);
        b.target = b.center;
        ns.erase(ns.begin() + long(k - 1));
    }
    for (size_t k = 1; k < ns.size();) {
        Note& a = ns[k - 1];
        Note& b = ns[k];
        if (!moving(t, b) || !joined(a, b) || a.locked || b.locked) { ++k; continue; }
        a.e = b.e, a.oe = b.oe;
        measureInstrument(t, a);
        a.target = a.center;
        ns.erase(ns.begin() + long(k));
    }
    int id = 1;
    for (Note& n : ns) n.id = id++;
    return ns;
}

std::string guessInstrument(const Audio& a, double fs, const Track& vt) {
    const size_t F = vt.frames();
    if (!F) return {};
    float pk = -120;
    for (float d : vt.db) pk = std::max(pk, d);
    size_t loud = 0, voiced = 0, high = 0;
    std::vector<float> m;
    for (size_t f = 0; f < F; ++f) {
        if (vt.db[f] < pk - 30) continue;
        ++loud;
        if (vt.midi[f] <= 0) continue;
        ++voiced;
        m.push_back(vt.midi[f]);
        high += vt.midi[f] > 85.5f;  // sopra il Do#6: la voce ci arriva di rado, il violino spesso
    }
    if (loud < 100) return {};
    if (voiced > 50 && double(high) / double(voiced) > 0.06) return "violin";
    std::nth_element(m.begin(), m.begin() + long(m.size() / 2), m.end());
    const double med = m.empty() ? 0 : m[m.size() / 2];
    // tutto in alto: si riprova con l'estensione del violino (sopra i 1150 Hz la voce legge l'ottava sotto)
    if (voiced > 50 && med > 67) {
        const Track ht = analysePitch(a, fs, {}, kInst[4].fmin, kInst[4].fmax);
        size_t hv = 0, hh = 0;
        for (size_t f = 0; f < ht.frames(); ++f) if (ht.db[f] >= pk - 30 && ht.midi[f] > 0) { ++hv; hh += ht.midi[f] > 85.5f; }
        if (hv > 50 && double(hh) / double(hv) > 0.06) return "violin";
    }
    // molto suono senza altezza, o tutto in fondo all'estensione della voce: si riprova con quella del basso
    if (double(voiced) / double(loud) < 0.6 || (!m.empty() && med < 43)) {
        const Track bt = analysePitch(a, fs, {}, kInst[1].fmin, kInst[1].fmax);
        size_t bv = 0, bl = 0;
        std::vector<float> bm;
        for (size_t f = 0; f < bt.frames(); ++f) if (bt.db[f] >= pk - 30) { ++bl; if (bt.midi[f] > 0) { ++bv; bm.push_back(bt.midi[f]); } }
        if (bl && double(bv) / double(bl) > 0.7 && !bm.empty()) {
            std::nth_element(bm.begin(), bm.begin() + long(bm.size() / 2), bm.end());
            if (bm[bm.size() / 2] < 40) return "bass";  // sotto il Mi2 (82 Hz): nessuna voce canta li' a lungo
        }
    }
    return {};
}

AssistReport assistFor(const Track& t, std::vector<Note>& notes, const Scale& sc, const Style& st, const std::string& inst, const Grid& g) {
    if (instrumentIndex(inst) == 0) return assist(t, notes, sc, st, g);
    Style s = st;
    s.drift = 1;    // il centro si sposta, il gesto resta
    s.vibrato = 1;
    AssistReport r = assist(t, notes, sc, s, g);
    for (Note& n : notes) {
        if (n.locked || n.e - n.s < 0.09 || (n.flags & fDoubt)) continue;
        if (bendRange(t, n) > 1.2) { n.flags |= fDoubt; ++r.doubt; }  // bending o glissato: il centro scelto va guardato
    }
    return r;
}

}  // namespace corista
