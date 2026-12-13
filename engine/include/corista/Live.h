// FCP CORISTA - intonazione dal vivo, per cantare nel microfono sentendosi gia' intonati.
// Il ritardo e' quello di un periodo della voce al massimo (in media 2-6 ms): si rilegge l'ingresso un po' piu' in fretta
// o un po' piu' piano e, quando il punto di lettura si e' spostato di un periodo intero, si torna indietro (o avanti) di
// quel periodo con una sfumatura. Niente allocazioni ne' attese: gira nel thread audio.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <vector>

namespace corista {
struct LiveSettings {
    int root = 0;
    unsigned mask = 0xFFF;
    double tuning = 0;   // centesimi
    double speed = 10;   // ms: 0 = attacco secco, da effetto
    double amount = 1;   // 0..1
};
class LiveTuner {
public:
    void prepare(double fs);
    void reset();
    void process(const float* const* in, float* const* out, int nch, int n, const LiveSettings& s);  // 1 o 2 canali, anche sul posto
    double sung() const { return sung_; }      // midi, 0 se non c'e' altezza
    double tuned() const { return tuned_; }
    double delayMs() const { return avg_ * 1000 / fs_; }

private:
    void detect();
    float read(int c, double d) const;
    double fs_ = 48000;
    std::vector<float> b_[2], m_;   // ingresso, somma
    int mask_ = 0;
    long long w_ = 0;
    // altezza
    int dec_ = 4, hop_ = 128, cnt_ = 0, wl_ = 0, lmin_ = 0, lmax_ = 0;
    std::vector<float> lp_, ds_, df_;
    std::vector<float> fir_;
    double per_ = 0, conf_ = 0;
    double sung_ = 0, tuned_ = 0;
    int jump_ = 0, lost_ = 0;
    double cand_ = 0;
    int note_ = -1000;
    // lettura
    double d_ = 0, od_ = 0;         // ritardo in campioni, e quello che si sta lasciando
    int fade_ = 0, flen_ = 1;
    double corr_ = 0, ratio_ = 1, avg_ = 0;
    bool voiced_ = false;
};
}  // namespace corista
