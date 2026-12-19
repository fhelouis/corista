// FCP CORISTA - riga di comando: corista IN.wav [OUT.wav] [--style natural|modern|hard] [--root 0-11 --scale major] [--shift S]
//   --live: intonazione dal vivo (--speed ms); --voice / --chords: senza, decide da solo
// Senza tonalita' la ricava dalla voce. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "corista/Corista.h"
#include "corista/Live.h"
#include "corista/Wav.h"
using namespace corista;
int main(int c, char** v) {
    std::string in, out, style = "natural", scale;
    int root = -1;
    double shift = 0;
    int mode = -1;
    std::string inst;  // bass cello viola violin guitar winds other
    double speed = 25;
    bool live = false, list = false, raw = false, follow = false;
    for (int i = 1; i < c; ++i) {
        const std::string a = v[i];
        auto nx = [&] { return std::string(i + 1 < c ? v[++i] : ""); };
        if (a == "--style") style = nx();
        else if (a == "--root") root = std::atoi(nx().c_str());
        else if (a == "--scale") scale = nx();
        else if (a == "--shift") shift = std::atof(nx().c_str()), raw = true;
        else if (a == "--list") list = true;
        else if (a == "--live") live = true;
        else if (a == "--speed") speed = std::atof(nx().c_str());
        else if (a == "--voice") mode = 0;
        else if (a == "--instrument") inst = nx(), mode = 0;
        else if (a == "--chords") mode = 1;
        else if (a == "--follow-tuning") follow = true;
        else if (in.empty()) in = a;
        else out = a;
    }
    if (in.empty()) { std::puts("corista IN.wav [OUT.wav] [--style natural|modern|hard] [--root N --scale KEY] [--shift S] [--follow-tuning] [--voice|--instrument bass|cello|viola|violin|guitar|winds|other|--chords] [--live --speed MS] [--list]"); return 2; }
    WavData w;
    std::string err;
    if (!readWav(in, w, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    if (w.ch.size() > 2) w.ch.resize(2);
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    const double t0 = now();
    Track t = analyseFor(w.ch, w.sampleRate, inst);
    std::vector<Note> n;
    bool poly = mode == 1;
    if (poly) n = segmentPoly(w.ch, w.sampleRate);
    else if (mode < 0) {  // prima lo strumento: le armoniche forti di un basso sembrano un accordo
        inst = guessInstrument(w.ch, w.sampleRate, t);
        if (inst != "bass") poly = looksPoly(w.ch, t, n);
        if (poly) inst.clear();
        if (!inst.empty()) t = analyseFor(w.ch, w.sampleRate, inst);
    }
    if (!poly) n = segmentFor(t, inst);
    for (size_t i = 0; i < n.size(); ++i) n[i].id = int(i) + 1;
    Voices vs;
    if (poly) {
        std::vector<size_t> all(n.size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = i;
        for (Voice& v : measureVoices(w.ch, w.sampleRate, n, all)) vs.push_back(std::make_shared<const Voice>(std::move(v)));
        for (const auto& v : vs) for (Note& q : n) if (q.id == v->id) q.center = q.target = voicePitch(*v, q.s, q.e);
    }
    const double t1 = now();
    const auto k = detectKey(n);
    static const char* N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    size_t vo = 0;
    for (float m : t.midi) vo += m > 0;
    std::printf("%s: %.1f s, %zu note, con altezza %.0f%%, analisi %.2f s\n", poly ? "accordi" : inst.empty() ? "voce" : inst.c_str(), double(w.frames()) / w.sampleRate, n.size(), 100.0 * double(vo) / double(t.frames()), t1 - t0);
    for (const auto& g : k) std::printf("  %s %s  %.0f%%  accordatura %+.0f cent\n", N[g.root], scaleInfo(g.scale).name, g.conf * 100, g.tuning);
    Scale sc;
    int si = k[0].scale;
    for (int i = 0; i < scaleCount(); ++i) if (scale == scaleInfo(i).key) si = i;
    sc.root = root >= 0 ? root : k[0].root;
    sc.mask = scaleInfo(si).mask;
    if (follow) sc.tuning = k[0].tuning;
    if (raw) for (auto& q : n) q.target += shift;
    else {
        const AssistReport r = poly ? assistPoly(vs, n, sc, stylePreset(style)) : assistFor(t, n, sc, stylePreset(style), inst);
        std::printf("corrette %d, lasciate %d, da controllare %d, fuori scala %d; scarto medio %.0f -> %.0f cent\n", r.moved, r.kept, r.doubt, r.chromatic, r.before, r.after);
    }
    if (list) for (const auto& q : n) std::printf("%3d %7.3f %7.3f  %6.2f -> %6.2f  %s%s\n", q.id, q.s, q.e, q.center, q.target, q.flags & fDoubt ? "?" : "", q.flags & fChromatic ? "#" : "");
    if (out.empty()) return 0;
    const double t2 = now();
    if (live) {
        LiveTuner l;
        l.prepare(w.sampleRate);
        LiveSettings s;
        s.root = sc.root; s.mask = sc.mask; s.tuning = sc.tuning; s.speed = speed;
        for (size_t i = 0; i < w.ch[0].size(); i += 128) { float* p[2] = {&w.ch[0][i], &w.ch[w.ch.size() - 1][i]}; l.process(p, p, int(w.ch.size()), int(std::min<size_t>(128, w.ch[0].size() - i)), s); }
        if (!writeWav(out, w, 24, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        return 0;
    }
    if (poly) {
        w.ch = renderPoly(w.ch, w.sampleRate, vs, n);
        std::printf("sintesi %.2f s\n", now() - t2);
        if (!writeWav(out, w, 24, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        return 0;
    }
    const Marks m = findMarks(w.ch, t);
    const double t3 = now();
    w.ch = render(w.ch, t, m, n);
    std::printf("riferimenti %.2f s, sintesi %.2f s\n", t3 - t2, now() - t3);
    if (!writeWav(out, w, 24, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
}
