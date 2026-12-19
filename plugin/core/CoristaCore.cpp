// FCP CORISTA - nucleo del plugin (vedi CoristaCore.h).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "CoristaCore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "Account.h"
#include "ProjectDir.h"
#include "corista/Json.h"
#include "corista/Platform.h"
#include "corista/Wav.h"

namespace corista {
namespace {
const char* T64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64(const void* p, size_t n) {
    const unsigned char* r = static_cast<const unsigned char*>(p);
    std::string o;
    o.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = unsigned(r[i]) << 16 | (i + 1 < n ? unsigned(r[i + 1]) << 8 : 0) | (i + 2 < n ? r[i + 2] : 0);
        o += T64[v >> 18]; o += T64[(v >> 12) & 63];
        o += i + 1 < n ? T64[(v >> 6) & 63] : '=';
        o += i + 2 < n ? T64[v & 63] : '=';
    }
    return o;
}
std::string unb64(const std::string& s) {
    int rv[256];
    std::fill(rv, rv + 256, -1);
    for (int i = 0; i < 64; ++i) rv[(unsigned char)T64[i]] = i;
    std::string o;
    unsigned v = 0;
    int b = 0;
    for (unsigned char c : s) {
        if (rv[c] < 0) continue;
        v = (v << 6) | unsigned(rv[c]);
        if ((b += 6) >= 8) { b -= 8; o += char((v >> b) & 255); }
    }
    return o;
}
std::string num(double v) { char b[32]; std::snprintf(b, sizeof b, "%.7g", std::isfinite(v) ? v : 0.0); return b; }
std::string numT(double v) { char b[40]; std::snprintf(b, sizeof b, "%.12g", std::isfinite(v) ? v : 0.0); return b; }  // posizioni sulla timeline: esatte al campione anche dopo ore
std::string shorts(const std::vector<float>& m) {
    std::vector<int16_t> v(m.size());
    for (size_t i = 0; i < m.size(); ++i) v[i] = int16_t(std::lround(std::clamp(m[i] * 100.f, -32000.f, 32000.f)));
    return b64(v.data(), v.size() * 2);
}
std::string noteJson(const Note& n) {
    return "{\"id\":" + std::to_string(n.id) + ",\"s\":" + num(n.s) + ",\"e\":" + num(n.e) + ",\"os\":" + num(n.os) + ",\"oe\":" + num(n.oe) +
           ",\"c\":" + num(n.center) + ",\"t\":" + num(n.target) + ",\"dr\":" + num(n.drift) + ",\"vb\":" + num(n.vibrato) + ",\"fm\":" + num(n.formant) +
           ",\"g\":" + num(n.gain) + ",\"gl\":" + num(n.glide) + ",\"m\":" + (n.mute ? "1" : "0") + ",\"k\":" + (n.locked ? "1" : "0") +
           ",\"f\":" + std::to_string(n.flags) + ",\"cf\":" + num(n.conf) + (n.gone ? ",\"x\":1" : "") + (n.copy ? ",\"cp\":1}" : "}");  // "x": tolta con Canc; i progetti di prima non ce l'hanno
}
Note noteFrom(const JsonValue& v) {
    Note n;
    n.id = int(v.number("id", 0));
    n.s = v.number("s", 0); n.e = v.number("e", 0);
    n.os = v.number("os", n.s); n.oe = v.number("oe", n.e);
    n.center = v.number("c", 60); n.target = v.number("t", n.center);
    n.drift = v.number("dr", 1); n.vibrato = v.number("vb", 1); n.formant = v.number("fm", 0);
    n.gain = v.number("g", 0); n.glide = v.number("gl", 60);
    n.mute = v.number("m", 0) > 0; n.locked = v.number("k", 0) > 0;
    n.copy = v.number("cp", 0) > 0;
    n.gone = v.number("x", 0) > 0;
    n.flags = int(v.number("f", 0)); n.conf = v.number("cf", 1);
    return n;
}
std::string notesJson(const std::vector<Note>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + noteJson(v[i]);
    return s + "]";
}
std::string styleJson(const std::string& key, const Style& s) {
    return "{\"key\":" + JsonWriter::quote(key) + ",\"strength\":" + num(s.strength) + ",\"drift\":" + num(s.drift) + ",\"vibrato\":" + num(s.vibrato) +
           ",\"glide\":" + num(s.glide) + ",\"tolerance\":" + num(s.tolerance) + ",\"level\":" + num(s.level) + ",\"timing\":" + num(s.timing) + "}";
}
void styleFrom(const JsonValue& v, std::string& key, Style& s) {
    if (v.get("key") && v.string("key") != key) { key = v.string("key"); const Style o = s; s = stylePreset(key); s.level = o.level; s.timing = o.timing; }
    auto g = [&](const char* k, double& d, double lo, double hi) { d = std::clamp(v.number(k, d), lo, hi); };
    g("strength", s.strength, 0, 1); g("drift", s.drift, 0, 1); g("vibrato", s.vibrato, 0, 1.5); g("glide", s.glide, 2, 250);
    g("tolerance", s.tolerance, 0, 50); g("level", s.level, 0, 1); g("timing", s.timing, 0, 1);
}
std::string globalTakes() {  // riprese di un progetto non ancora salvato (o che non si trova)
    const std::string d = account::dir() + "/Takes";
    platform::makeDirs(d);
    return d;
}
bool same(const Note& a, const Note& b) {
    return a.s == b.s && a.e == b.e && a.os == b.os && a.oe == b.oe && a.center == b.center && a.target == b.target && a.drift == b.drift && a.vibrato == b.vibrato &&
           a.formant == b.formant && a.gain == b.gain && a.glide == b.glide && a.mute == b.mute && a.gone == b.gone && a.copy == b.copy;
}
double secNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::vector<Note> originals(const std::vector<Note>& v) { std::vector<Note> o; for (const Note& n : v) if (!n.copy) o.push_back(n); return o; }
bool silent(const Audio& a) { for (const auto& c : a) for (float v : c) if (std::fabs(v) > 1e-4f) return false; return true; }
}  // namespace

CoristaCore::CoristaCore(const std::string& format) : format_(format), link_(std::make_shared<UiLink>()) {
    for (int i = 0; i < kNumParams; ++i) vals_[i].store(paramInfo(i).def);
    scale_.mask = scaleInfo(0).mask;
    style_ = stylePreset(styleKey_);
    link_->core = this;
    syncLive();
    if (std::getenv("FCP_CORISTA_ARM")) armed_.store(true);  // prove automatiche senza finestra
    account::startupOnce(versionTag());
    inst_ = account::newDeviceId().substr(0, 4);
    worker_ = std::thread([this] { workerLoop(); });
    timer_ = std::thread([this] { timerLoop(); });
}

CoristaCore::~CoristaCore() {
    { std::lock_guard<std::mutex> g(link_->m); link_->core = nullptr; }
    running_.store(false);
    if (timer_.joinable()) timer_.join();
    stop_.store(true);
    { std::lock_guard<std::mutex> g(dm_); }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

std::string CoristaCore::versionTag() const { return std::string(kCoristaVersion) + " (" + format_ + ")"; }

// ---------------------------------------------------------------- audio
void CoristaCore::prepare(double fs, int maxBlock, int channels) {
    if (!(fs > 0)) fs = 48000;
    const bool ch = fs != fs_.load();
    fs_.store(fs);
    nch_ = std::clamp(channels, 1, kMaxCh);
    fadeLen_ = std::max(16, int(fs * 0.01));
    for (auto& r : ring_) if (r.empty()) r.assign(size_t(kRing), 0.f);
    live_.prepare(fs);
    for (auto& b : liveBuf_) b.assign(size_t(std::max(maxBlock, 8192)), 0.f);
    reset();
    if (ch) {  // le riprese si riportano alla frequenza nuova
        std::lock_guard<std::mutex> g(dm_);
        for (Clip& c : clips_) if (c.fs != fs) c.ready = false;
    }
    kick();
}
void CoristaCore::reset() { wasPlaying_ = false; wetG_ = liveG_ = 0; live_.reset(); }

void CoristaCore::process(const float* const* in, float* const* out, int nch, int n, const Transport& tp) {
    if (n <= 0 || nch < 1) return;
    const double fs = fs_.load(std::memory_order_relaxed);
    // posizione: si segue la DAW, ma gli arrotondamenti di pochi campioni fra un blocco e l'altro non contano
    const bool play = tp.valid && tp.playing;
    const bool jump = play && (!wasPlaying_ || std::fabs(tp.samplePos - runPos_) > 64);
    if (jump) runPos_ = std::round(tp.samplePos);
    const long long p0 = (long long)std::floor(runPos_);
    hasTransport_.store(tp.valid, std::memory_order_relaxed);
    playing_.store(play, std::memory_order_relaxed);
    if (tp.valid) pos_.store((play ? runPos_ : tp.samplePos) / fs, std::memory_order_relaxed);
    if (tp.bpm > 0) {
        bpm_.store(tp.bpm, std::memory_order_relaxed);
        if (tp.hasPpq && play) { beat0_.store(tp.samplePos / fs - tp.ppq * 60 / tp.bpm, std::memory_order_relaxed); hasBeat_.store(true, std::memory_order_relaxed); }
    }
    if (tp.valid) {
        clockSeq_.fetch_add(1, std::memory_order_acq_rel);
        const int num = tp.sigNum > 0 ? tp.sigNum : 4, den = tp.sigDen > 0 ? tp.sigDen : 4;
        const double len = 4.0 * num / den, v[12] = {(play ? runPos_ : tp.samplePos) / fs, secNow(), tp.bpm, tp.ppq, tp.hasBar ? tp.bar : std::floor(tp.ppq / len) * len, tp.loopStart, tp.loopEnd,
            double(num), double(den), play ? 1.0 : 0.0, tp.hasPpq && tp.bpm > 0 ? 1.0 : 0.0, tp.loop && tp.loopEnd > tp.loopStart ? 1.0 : 0.0};
        for (int i = 0; i < 12; ++i) clockV_[i].store(v[i], std::memory_order_relaxed);
        clockSeq_.fetch_add(1, std::memory_order_release);
    }
    // ---- cattura
    const bool armed = armed_.load(std::memory_order_acquire) && !ring_[0].empty();
    auto mark = [&](double pos, bool on) { const unsigned w = markW_.load(std::memory_order_relaxed); marks_[w % kMarks] = {ringW_.load(std::memory_order_relaxed), pos, on}; markW_.store(w + 1, std::memory_order_release); };
    if (armed && play) {
        if (!inSeg_ || jump) { mark(double(p0), true); inSeg_ = true; }
        const unsigned long long w = ringW_.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) {
            const size_t k = size_t((w + unsigned(i)) & (kRing - 1));
            ring_[0][k] = in[0][i];
            ring_[1][k] = in[nch > 1 ? 1 : 0][i];
        }
        ringW_.store(w + unsigned(n), std::memory_order_release);
    } else if (inSeg_) {  // trasporto fermato (o cattura spenta): la ripresa e' finita
        mark(0, false);
        inSeg_ = false;
        capDone_.store(true, std::memory_order_release);
    }
    // ---- risultato nuovo: si prende senza attese e si sfuma dal vecchio
    if (fade_ <= 0 && pm_.try_lock()) {
        if (hasNext_ && !trash_) {
            trash_ = std::move(old_);
            old_ = std::move(cur_);
            cur_ = std::move(next_);
            hasNext_ = false;
            fade_ = fadeLen_;
        }
        pm_.unlock();
    }
    if (audReq_.load(std::memory_order_acquire) != audSeen_ && pm_.try_lock()) {
        audSeen_ = audReq_.load();
        std::swap(audCur_, audNext_);
        audPos_ = 0;
        pm_.unlock();
    }
    const bool locked = !account::unlocked();
    locked_.store(locked, std::memory_order_relaxed);
    const bool tune = !locked && !hostBypass_.load(std::memory_order_relaxed) && vals_[pActive].load(std::memory_order_relaxed) > 0.5;
    const bool liveOn = tune && vals_[pLive].load(std::memory_order_relaxed) > 0.5 && size_t(n) <= liveBuf_[0].size();
    if (liveOn || (liveG_ > 0 && size_t(n) <= liveBuf_[0].size())) {
        if (liveG_ <= 0) live_.reset();
        const unsigned k = liveKey_.load(std::memory_order_relaxed);
        LiveSettings ls;
        ls.root = int(k >> 12);
        ls.mask = k & 0xFFF;
        ls.tuning = liveTun_.load(std::memory_order_relaxed);
        ls.speed = vals_[pSpeed].load(std::memory_order_relaxed);
        ls.amount = vals_[pAmount].load(std::memory_order_relaxed) / 100;
        float* lo[2] = {liveBuf_[0].data(), liveBuf_[1].data()};
        live_.process(in, lo, std::min(nch, 2), n, ls);
        liveSung_.store(live_.sung(), std::memory_order_relaxed);
        liveTuned_.store(live_.tuned(), std::memory_order_relaxed);
        liveMs_.store(live_.delayMs(), std::memory_order_relaxed);
    } else liveSung_.store(0, std::memory_order_relaxed);
    const bool wet = !liveOn && play && !locked && !hostBypass_.load(std::memory_order_relaxed) && vals_[pActive].load(std::memory_order_relaxed) > 0.5;
    const float gT = hostBypass_.load(std::memory_order_relaxed) || locked ? 1.f : float(std::pow(10.0, vals_[pOutput].load(std::memory_order_relaxed) / 20));
    const float gs = float(1 - std::exp(-1 / (0.01 * fs))), step = float(1 / (0.005 * fs));
    const long long fe = (long long)(0.005 * fs) + 1;
    const int C = std::min(nch, kMaxCh);
    // segmento che copre una posizione (la ripresa piu' recente vince)
    auto find = [](const Playback* p, long long q) -> const Playback::Seg* {
        if (p) for (const auto& s : p->segs) if (q >= s.start && q < s.start + s.len) return &s;
        return nullptr;
    };
    // parte spostata o in mute: ingresso muto dove la ripresa non lo era
    bool gone = false;
    if (wet && cur_) {
        double ie = 0, de = 0, df = 0;
        for (int i = 0; i < n; i += 1) {
            const auto* s = find(cur_.get(), p0 + i);
            if (!s) continue;
            const double d = (*s->dry)[0][size_t(p0 + i - s->start)], x = in[0][i];
            ie += x * x; de += d * d; df += (x - d) * (x - d);
        }
        gone = ie < 1e-12 * n && de > 1e-7 * n;
        const double a = std::exp(-n / (1.0 * fs));
        inE_.store(inE_.load(std::memory_order_relaxed) * a + de, std::memory_order_relaxed);
        diffE_.store(diffE_.load(std::memory_order_relaxed) * a + (gone ? 0 : df), std::memory_order_relaxed);
    }
    float pk = 0;
    for (int i = 0; i < n; ++i) {
        const long long q = p0 + i;
        auto read = [&](const Playback* p, float* y) {  // originale in ingresso dove non c'e' una ripresa
            const auto* s = find(p, q);
            if (!s) { for (int c = 0; c < C; ++c) y[c] = in[c][i]; return; }
            const long long k = q - s->start, ed = std::min(k, s->len - 1 - k);
            const float w = ed >= fe ? 1.f : float(double(ed + 1) / double(fe + 1));
            for (int c = 0; c < C; ++c) {
                const auto& v = *s->wet;
                y[c] = in[c][i] + w * (v[std::min(size_t(c), v.size() - 1)][size_t(k)] - in[c][i]);
            }
        };
        const float tg = wet && !gone && cur_ ? 1.f : 0.f;
        wetG_ += std::clamp(tg - wetG_, -step, step);
        outG_ += gs * (gT - outG_);
        float y[kMaxCh] = {in[0][i], in[C > 1 ? 1 : 0][i]};
        if (wetG_ > 0 && play) {
            float a[kMaxCh];
            read(cur_.get(), a);
            if (fade_ > 0) {
                float b[kMaxCh];
                read(old_.get(), b);
                const float u = float(fade_) / float(fadeLen_);
                for (int c = 0; c < C; ++c) a[c] += u * (b[c] - a[c]);
            }
            for (int c = 0; c < C; ++c) y[c] += wetG_ * (a[c] - y[c]);
        }
        if (fade_ > 0) --fade_;
        liveG_ += std::clamp((liveOn ? 1.f : 0.f) - liveG_, -step, step);
        if (liveG_ > 0 && size_t(n) <= liveBuf_[0].size()) for (int c = 0; c < C; ++c) y[c] += liveG_ * (liveBuf_[c][size_t(i)] - y[c]);
        if (audCur_ && !play && !locked) {
            const auto& v = *audCur_;
            if (audPos_ < v[0].size()) { for (int c = 0; c < C; ++c) y[c] += v[std::min(size_t(c), v.size() - 1)][audPos_]; ++audPos_; }
        }
        for (int c = 0; c < C; ++c) { out[c][i] = y[c] * outG_; pk = std::max(pk, std::fabs(out[c][i])); }
    }
    double cp = pk_.load(std::memory_order_relaxed);
    if (pk > cp) pk_.store(pk, std::memory_order_relaxed);
    if (play) runPos_ = double(p0 + n);
    wasPlaying_ = play;
}

bool CoristaCore::readClock(Clock& c) const {
    for (int i = 0; i < 50; ++i) {
        const unsigned a = clockSeq_.load(std::memory_order_acquire);
        if (a & 1) { std::this_thread::yield(); continue; }
        double v[12];
        for (int k = 0; k < 12; ++k) v[k] = clockV_[k].load(std::memory_order_relaxed);
        c = {v[0], v[1], v[2], v[3], v[4], v[5], v[6], int(v[7]), int(v[8]), v[9] > 0, v[10] > 0, v[11] > 0};
        std::atomic_thread_fence(std::memory_order_acquire);
        if (clockSeq_.load(std::memory_order_relaxed) == a) return a != 0;
    }
    return false;
}

// ---------------------------------------------------------------- parametri
void CoristaCore::setParamFromHost(int i, double v) {
    if (i < 0 || i >= kNumParams || !std::isfinite(v)) return;
    const ParamInfo& pi = paramInfo(i);
    v = std::clamp(v, pi.min, pi.max);
    if (vals_[i].load(std::memory_order_relaxed) == v) return;
    vals_[i].store(v, std::memory_order_relaxed);
    hostGen_.fetch_add(1, std::memory_order_relaxed);
}
void CoristaCore::setFromUi(int i, double v) {
    if (i < 0 || i >= kNumParams || !std::isfinite(v)) return;
    v = std::clamp(v, paramInfo(i).min, paramInfo(i).max);
    vals_[i].store(v, std::memory_order_relaxed);
    if (onParamFromUi) onParamFromUi(i, v);
}

// ---------------------------------------------------------------- stato nel progetto
std::string CoristaCore::saveState() const {
    std::string pj;
    {
        std::lock_guard<std::mutex> g(prm_);
        pj = ",\"project\":{\"manual\":" + JsonWriter::quote(manualDir_) + ",\"last\":" + JsonWriter::quote(projDir_.empty() ? lastDir_ : projDir_) + ",\"inst\":" + JsonWriter::quote(inst_) + ",\"why\":" + JsonWriter::quote(projWhy_) + "}";
    }
    std::string s = std::string("{\"product\":\"corista\",\"version\":\"") + kCoristaVersion + "\",\"params\":{";
    for (int i = 0; i < kNumParams; ++i) s += std::string(i ? "," : "") + "\"" + paramInfo(i).id + "\":" + num(vals_[i].load());
    s += std::string("},\"bypass\":") + (hostBypass_.load() ? "true" : "false");
    std::lock_guard<std::mutex> g(dm_);
    s += ",\"key\":{\"root\":" + std::to_string(scale_.root) + ",\"scale\":" + std::to_string(scaleIdx_) + ",\"mask\":" + std::to_string(scale_.mask) +
         ",\"tuning\":" + num(scale_.tuning) + ",\"auto\":" + (autoKey_ ? "true" : "false") + ",\"known\":" + (keyKnown_ ? "true" : "false") + "},\"style\":" + styleJson(styleKey_, style_) + ",\"clips\":[";
    bool first = true;
    for (const Clip& c : clips_) {
        if (c.file.empty()) continue;
        s += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(c.id) + ",\"file\":" + JsonWriter::quote(c.file) + ",\"start\":" + numT(c.start) +
             ",\"ready\":" + (c.ready || c.haveNotes ? "true" : "false") + ",\"poly\":" + (c.poly ? "true" : "false") + ",\"want\":" + std::to_string(c.want) + ",\"inst\":" + JsonWriter::quote(c.inst) + ",\"notes\":" + notesJson(c.notes) + "}";
        first = false;
    }
    s += "]" + pj;
    if (!uiJson_.empty()) s += ",\"ui\":" + uiJson_;
    return s + "}";
}

bool CoristaCore::loadState(const std::string& json) {
    JsonValue v;
    std::string err;
    if (!JsonValue::parse(json, v, err) || v.type != JsonValue::Object) return false;
    const JsonValue* ps = v.get("params");
    for (int i = 0; i < kNumParams; ++i) vals_[i].store(std::clamp(ps ? ps->number(paramInfo(i).id, paramInfo(i).def) : paramInfo(i).def, paramInfo(i).min, paramInfo(i).max));
    hostBypass_.store(v.boolean("bypass", false));
    {
        std::lock_guard<std::mutex> g(prm_);
        const JsonValue* pj = v.get("project");
        manualDir_ = pj ? pj->string("manual") : std::string();
        lastDir_ = pj ? pj->string("last") : std::string();
        if (pj && !pj->string("inst").empty()) inst_ = pj->string("inst");
    }
    projNow_.store(true);
    {
        std::lock_guard<std::mutex> g(dm_);
        if (const JsonValue* k = v.get("key")) {
            scale_.root = ((int(k->number("root", 0)) % 12) + 12) % 12;
            scaleIdx_ = std::clamp(int(k->number("scale", 0)), 0, scaleCount() - 1);
            scale_.mask = unsigned(k->number("mask", scaleInfo(scaleIdx_).mask)) & 0xFFF;
            scale_.tuning = std::clamp(k->number("tuning", 0), -100.0, 100.0);
            autoKey_ = k->boolean("auto", true);
            keyKnown_ = k->boolean("known", !autoKey_);
        }
        if (const JsonValue* st = v.get("style")) styleFrom(*st, styleKey_, style_);
        // stesse riprese gia' aperte (annulla della DAW): si tengono audio e analisi
        std::vector<Clip> nw;
        if (const JsonValue* cs = v.get("clips"); cs && cs->type == JsonValue::Array)
            for (const JsonValue& x : cs->arr) {
                const std::string file = x.string("file");
                if (file.empty() || file.find('/') != std::string::npos || file.find('\\') != std::string::npos) continue;
                Clip c;
                for (Clip& o : clips_) if (o.file == file) c = o;
                c.id = int(x.number("id", nextClip_));
                nextClip_ = std::max(nextClip_, c.id + 1);
                c.file = file;
                c.start = x.number("start", 0);
                c.notes.clear();
                if (const JsonValue* ns = x.get("notes")) for (const JsonValue& q : ns->arr) { c.notes.push_back(noteFrom(q)); nextNote_ = std::max(nextNote_, c.notes.back().id + 1); }
                c.haveNotes = x.boolean("ready", true);
                const bool poly = x.boolean("poly", false);
                std::string inst = x.string("inst");
                if (!instrumentIndex(inst)) inst.clear();
                if (c.ready && (poly != c.poly || inst != c.inst)) { c.ready = false; c.out.reset(); c.kept.clear(); c.done.clear(); c.doneV.clear(); }
                c.poly = poly;
                c.inst = inst;
                c.want = std::clamp(int(x.number("want", -1)), -1, 1);
                ++c.gen;
                nw.push_back(std::move(c));
            }
        clips_.swap(nw);
        undo_.clear();
        redo_.clear();
        haveReport_ = false;
        const JsonValue* ui = v.get("ui");
        uiJson_ = ui && ui->type == JsonValue::Object ? jsonDump(*ui) : std::string();
        syncLive();
        publish();
    }
    hostGen_.fetch_add(1);
    kick();
    if (uiOpen_.load()) { emitUi(); emitClips(); emitState(); }
    return true;
}

// ---------------------------------------------------------------- cattura
void CoristaCore::drainCapture() {
    std::lock_guard<std::mutex> g(cm_);
    const unsigned mw = markW_.load(std::memory_order_acquire);
    const unsigned long long w = ringW_.load(std::memory_order_acquire);
    if (w - ringR_ > unsigned(kRing)) { error_ = "overflow"; ringR_ = w; markR_ = mw; capOn_ = false; cap_.clear(); return; }
    auto take = [&](unsigned long long to) {
        if (capOn_) {
            for (int c = 0; c < nch_; ++c) {
                auto& v = cap_[size_t(c)];
                for (unsigned long long i = ringR_; i < to; ++i) v.push_back(ring_[c][size_t(i & (kRing - 1))]);
            }
            capSecs_.store(double(cap_[0].size()) / fs_.load());
        }
        ringR_ = to;
    };
    while (markR_ != mw) {
        const Mark m = marks_[markR_ % kMarks];
        take(m.at);
        finishSegment();
        if (m.on) {
            capOn_ = true;
            capStart_ = m.pos;
            cap_.assign(size_t(nch_), {});
        }
        ++markR_;
    }
    take(w);
}
void CoristaCore::finishSegment() {
    if (capOn_ && !cap_.empty() && cap_[0].size() > size_t(0.4 * fs_.load())) {
        if (silent(cap_)) error_ = "silent";
        else addTake(std::move(cap_), capStart_ / fs_.load());
    }
    capOn_ = false;
    cap_.clear();
}

void CoristaCore::addTake(Audio a, double start) {
    // bordi muti tolti (resta mezzo secondo): file piu' piccoli e niente conflitti con le altre riprese
    const double fs = fs_.load();
    const size_t n = a[0].size(), pad = size_t(0.5 * fs);
    size_t b = n, e = 0;
    for (const auto& c : a) for (size_t i = 0; i < n; ++i) if (std::fabs(c[i]) > 1e-4f) { b = std::min(b, i); e = std::max(e, i + 1); }
    if (b >= e) return;
    b = b > pad ? b - pad : 0;
    e = std::min(n, e + pad);
    for (auto& c : a) c = std::vector<float>(c.begin() + long(b), c.begin() + long(e));
    Clip c;
    c.start = start + double(b) / fs;
    c.fs = fs;
    c.file = std::to_string((long long)(std::chrono::system_clock::now().time_since_epoch().count() / 1000)) + "-" + account::newDeviceId() + ".wav";
    WavData w;
    w.sampleRate = fs;
    w.ch = a;
    std::string err;
    if (!writeWav(takesHome() + "/" + c.file, w, 32, err)) { error_ = "disk"; c.file.clear(); }
    c.audio = std::make_shared<const Audio>(std::move(a));
    {
        std::lock_guard<std::mutex> g(dm_);
        c.id = nextClip_++;
        // riprese coperte del tutto da questa: sostituite
        const double s0 = c.start - 0.6, e0 = c.start + c.len() + 0.6;
        clips_.erase(std::remove_if(clips_.begin(), clips_.end(), [&](const Clip& o) { return o.start >= s0 && o.start + o.len() <= e0; }), clips_.end());
        undo_.clear();
        redo_.clear();
        clips_.insert(clips_.begin(), std::move(c));
    }
    kick();
}

// ---------------------------------------------------------------- lavoro
void CoristaCore::kick() {
    { std::lock_guard<std::mutex> g(dm_); work_ = true; }
    cv_.notify_one();
}
CoristaCore::Clip* CoristaCore::clip(int id) {
    for (Clip& c : clips_) if (c.id == id) return &c;
    return nullptr;
}

void CoristaCore::publish() {
    auto p = std::make_shared<Playback>();
    const double fs = fs_.load();
    for (const Clip& c : clips_)
        if (c.ready && c.out && c.audio && c.fs == fs) p->segs.push_back({(long long)std::llround(c.start * fs), (long long)(*c.audio)[0].size(), c.audio, c.out});
    std::lock_guard<std::mutex> g(pm_);
    next_ = std::move(p);
    hasNext_ = true;
}

Voices CoristaCore::voicesOf(const std::vector<Clip::Kept>& kept, const std::vector<Note>& notes) {
    Voices o;
    for (size_t i = 0; i < notes.size(); ++i) {
        const unsigned long long g = voiceSig(notes, i);
        for (const auto& k : kept) if (k.id == notes[i].id && k.sig == g) { o.push_back(k.v); break; }
    }
    return o;
}
// Misura le note di cui manca la voce (nuove, o con vicine cambiate). refine: alle note mai misurate si da' prima l'altezza
// vera; poi si misura tutto con le note definitive, cosi' il progetto riaperto suona identico.
bool CoristaCore::updateVoices(const Audio& a, double fs, std::vector<Note>& notes, std::vector<Clip::Kept>& kept, bool refine, const std::function<bool(double)>& progress) {
    auto q4 = [](double v) { return std::round(v * 1e4) / 1e4; };  // come si scrive nel progetto
    if (refine) {
        std::vector<size_t> nw;
        for (size_t i = 0; i < notes.size(); ++i) if (!notes[i].copy && std::none_of(kept.begin(), kept.end(), [&](const Clip::Kept& k) { return k.id == notes[i].id; })) nw.push_back(i);
        for (const Voice& v : measureVoices(a, fs, originals(notes), nw, progress ? [&](double p) { return progress(0.5 * p); } : progress)) for (size_t i : nw) {
            Note& n = notes[i];
            if (n.id != v.id) continue;
            const double c = q4(std::clamp(voicePitch(v, n.s, n.e), n.center - 0.5, n.center + 0.5));
            n.target += c - n.center;
            n.center = c;
            const bool s = n.os == n.s, e = n.oe == n.e;
            n.s = q4(n.s); n.e = q4(n.e);
            if (s) n.os = n.s;
            if (e) n.oe = n.e;
        }
    }
    std::vector<size_t> which;
    for (size_t i = 0; i < notes.size(); ++i) {
        const unsigned long long g = voiceSig(notes, i);
        if (std::none_of(kept.begin(), kept.end(), [&](const Clip::Kept& k) { return k.id == notes[i].id && k.sig == g; })) which.push_back(i);
    }
    if (which.empty()) return false;
    const size_t old = kept.size();
    const std::vector<Note> base = originals(notes);  // le copie stanno in fondo: gli indici restano gli stessi
    std::vector<size_t> copies;
    for (size_t i : which) if (notes[i].copy) copies.push_back(i);
    which.erase(std::remove_if(which.begin(), which.end(), [&](size_t i) { return notes[i].copy; }), which.end());
    for (Voice& v : measureVoices(a, fs, base, which, progress ? [&](double p) { return progress(refine ? 0.5 + 0.5 * p : p); } : progress))
        for (size_t i : which) if (notes[i].id == v.id) { kept.push_back({v.id, voiceSig(notes, i), std::make_shared<const Voice>(std::move(v))}); break; }
    for (size_t i : copies) {  // copia di una nota che c'e' ancora: e' la stessa voce. Altrimenti si misura al suo posto.
        const Note& n = notes[i];
        std::shared_ptr<Voice> c;
        for (size_t q = 0; q < base.size() && !c; ++q) {
            const Note& o = base[q];
            if (std::fabs(o.s - n.s) > 1e-5 || std::fabs(o.e - n.e) > 1e-5 || std::fabs(o.center - n.center) > 1e-4) continue;
            const unsigned long long g = voiceSig(notes, q);
            for (const auto& k : kept) if (k.id == o.id && k.sig == g) { c = std::make_shared<Voice>(*k.v); break; }
        }
        if (!c) {
            const std::vector<Note> from = copySource(notes, i);
            std::vector<Voice> v = measureVoices(a, fs, from, {from.size() - 1}, progress);
            if (v.empty()) continue;
            c = std::make_shared<Voice>(std::move(v[0]));
        }
        c->id = n.id;
        kept.push_back({n.id, voiceSig(notes, i), c});
    }
    if (kept.size() > notes.size() + 64) kept.erase(kept.begin(), kept.begin() + long(std::min(old, kept.size() - notes.size() - 64)));
    return true;
}

void CoristaCore::workerLoop() {
    std::unique_lock<std::mutex> lk(dm_);
    while (!stop_.load()) {
        cv_.wait(lk, [&] { return work_ || stop_.load(); });
        if (stop_.load()) break;
        work_ = false;
        busy_.store(true);
        for (bool again = true; again && !stop_.load();) {
            again = false;
            // 1) riprese da leggere, ricampionare o analizzare
            for (size_t i = 0; i < clips_.size(); ++i) {
                if (clips_[i].ready || clips_[i].missing) continue;
                Clip c = clips_[i];
                const double fs = fs_.load();
                lk.unlock();
                progress_.store(0);
                bool ok = true;
                if (!c.audio || c.fs != fs) {
                    Audio a;
                    double from = c.fs;
                    WavData w;
                    std::string err;
                    if (!c.file.empty() && readWav(takeFile(c.file), w, err)) { a = std::move(w.ch); from = w.sampleRate; }
                    else if (c.audio) a = *c.audio;
                    if (a.empty() || a[0].empty()) ok = false;
                    else {
                        if (a.size() > 2) a.resize(2);
                        c.audio = std::make_shared<const Audio>(resample(a, from, fs));
                        c.fs = fs;
                    }
                }
                if (ok) {
                    auto part = [this](double a, double b) { return [this, a, b](double p) { progress_.store(a + (b - a) * p); return !stop_.load(); }; };
                    const bool fresh = !c.haveNotes, guess = fresh && c.want < 0;
                    if (guess) c.inst.clear();  // automatico: si parte dalla voce e si guarda se e' uno strumento
                    c.track = analyseFor(*c.audio, c.fs, c.inst, part(0, 0.3));
                    if (stop_.load()) { lk.lock(); break; }
                    if (fresh) {
                        c.poly = c.want == 1;
                        c.notes.clear();
                        if (c.poly) c.notes = segmentPoly(*c.audio, c.fs, part(0.3, 0.6));
                        else if (c.want < 0) {
                            // prima lo strumento: le armoniche forti di un basso sembrano un accordo, e il basso va letto come basso
                            c.inst = guessInstrument(*c.audio, c.fs, c.track);
                            if (c.inst != "bass") c.poly = looksPoly(*c.audio, c.track, c.notes, part(0.3, 0.6));
                            if (c.poly) c.inst.clear();
                            if (!c.inst.empty()) c.track = analyseFor(*c.audio, c.fs, c.inst, part(0.3, 0.6));  // altra estensione: si rilegge
                            if (stop_.load()) { lk.lock(); break; }
                        }
                        if (!c.poly) c.notes = segmentFor(c.track, c.inst);
                        lk.lock();
                        for (Note& n : c.notes) n.id = nextNote_++;
                        lk.unlock();
                    }
                    if (c.poly) updateVoices(*c.audio, c.fs, c.notes, c.kept, fresh, part(0.6, 1));
                    else c.marks = std::make_shared<const Marks>(findMarks(*c.audio, c.track));
                    if (stop_.load()) { lk.lock(); break; }
                }
                lk.lock();
                again = true;
                Clip* d = clip(c.id);
                if (!d || d->file != c.file || d->want != c.want || (d->inst != c.inst && !(c.want < 0 && !d->haveNotes))) break;
                if (!ok) { d->missing = true; break; }
                d->audio = c.audio;
                d->fs = c.fs;
                d->track = std::move(c.track);
                d->marks = c.marks;
                d->kept = std::move(c.kept);
                d->poly = c.poly;
                d->inst = c.inst;
                d->out.reset();
                d->done.clear();
                d->doneV.clear();
                const bool fresh = !d->haveNotes;
                if (fresh) d->notes = std::move(c.notes);
                d->haveNotes = d->ready = true;
                ++d->gen;
                if (fresh) {  // ripresa nuova: tonalita' e assistente partono da soli
                    if (autoKey_) guessKey();
                    std::vector<std::pair<int, int>> only;
                    for (const Note& n : d->notes) only.emplace_back(d->id, n.id);
                    runAssist(&only);
                }
                if (d->fs != fs_.load()) d->ready = false;  // frequenza cambiata nel frattempo: si rilegge
                const Clip copy = *d;
                lk.unlock();
                emitClips();
                emitClip(copy);
                emitState();
                if (fresh) dirty();
                lk.lock();
                break;
            }
            if (again) continue;
            // 2) sintesi delle riprese cambiate
            for (size_t i = 0; i < clips_.size(); ++i) {
                Clip& r = clips_[i];
                if (!r.ready || r.rendered == r.gen) continue;
                const int id = r.id;
                const unsigned gen = r.gen;
                const AudioPtr au = r.audio;
                const auto mk = r.marks;
                const Track tr = r.track;
                std::vector<Note> ns = r.notes;
                if (r.poly) {  // accordi: si misurano le note nuove e si rifa' solo il tratto cambiato
                    auto kept = r.kept;
                    const double cfs = r.fs;
                    const std::vector<Note> was = r.done;
                    const Voices wasV = r.doneV;
                    const AudioPtr prev = r.out;
                    lk.unlock();
                    progress_.store(0);
                    const bool fresh = updateVoices(*au, cfs, ns, kept, true, [this](double p) { progress_.store(p); return !stop_.load(); });
                    if (stop_.load()) { lk.lock(); break; }
                    const Voices vs = voicesOf(kept, ns);
                    double a = 1e18, b = -1e18;
                    auto mark = [&](const Note& n) { if (n.copy) { a = std::min(a, n.os - 0.15); b = std::max(b, n.oe + 0.4); return; } a = std::min({a, n.s - 0.15, n.os - 0.15}); b = std::max({b, n.e + 0.4, n.oe + 0.4}); };
                    auto voice = [](const Voices& v, int id) -> const Voice* { for (const auto& x : v) if (x->id == id) return x.get(); return nullptr; };
                    for (const Note& n : ns) { const Note* o = nullptr; for (const Note& q : was) if (q.id == n.id) o = &q; if (!o || !same(*o, n) || voice(vs, n.id) != voice(wasV, n.id)) { mark(n); if (o) mark(*o); } }
                    for (const Note& q : was) { bool in = false; for (const Note& n : ns) in = in || n.id == q.id; if (!in) mark(q); }
                    AudioPtr o = prev;
                    if (!prev) o = std::make_shared<const Audio>(renderPoly(*au, cfs, vs, ns));
                    else if (b > a) o = std::make_shared<const Audio>(renderPoly(*au, cfs, vs, ns, prev.get(), std::max(0.0, a), b));
                    progress_.store(1);
                    lk.lock();
                    Clip* d = clip(id);
                    if (d && d->audio == au && d->poly) {
                        d->kept = std::move(kept);
                        d->out = o; d->done = ns; d->doneV = vs; d->rendered = gen;
                        if (fresh && d->gen == gen) d->notes = ns;  // altezze vere delle note nuove
                        publish();
                        if (fresh && uiOpen_.load()) { const Clip copy = *d; lk.unlock(); emitVoices(copy); emitNotes(copy); lk.lock(); }
                    }
                    again = true;
                    break;
                }
                lk.unlock();
                auto o = std::make_shared<const Audio>(render(*au, tr, *mk, ns));
                lk.lock();
                if (Clip* d = clip(id); d && d->audio == au) { d->out = o; d->rendered = gen; publish(); }
                again = true;
                break;
            }
        }
        busy_.store(false);
        lk.unlock();
        { std::lock_guard<std::mutex> g(pm_); trash_.reset(); }  // memoria liberata qui, mai nel thread audio
        emitState();
        lk.lock();
    }
}
bool CoristaCore::waitIdle(double sec) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(sec);
    while (std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        std::lock_guard<std::mutex> g(dm_);
        bool done = !work_ && !busy_.load();
        for (const Clip& c : clips_) done = done && (c.missing || (c.ready && c.rendered == c.gen));
        if (done) return true;
    }
    return false;
}

// ---------------------------------------------------------------- assistente
void CoristaCore::guessKey() {
    std::vector<Note> all;
    std::vector<const Clip*> v;
    for (const Clip& c : clips_) if (c.ready) v.push_back(&c);
    std::sort(v.begin(), v.end(), [](const Clip* a, const Clip* b) { return a->start < b->start; });
    bool poly = false;
    for (const Clip* c : v) { { const std::vector<Note> o = originals(c->notes); all.insert(all.end(), o.begin(), o.end()); } poly = poly || c->poly; }
    if (all.empty()) all = liveNotes_;
    if (all.empty()) return;
    guesses_ = detectKey(all);
    speech_ = !poly && speechLike(all, guesses_);
    if (autoKey_) {
        scale_.root = guesses_[0].root;
        scaleIdx_ = guesses_[0].scale;
        scale_.mask = scaleInfo(scaleIdx_).mask;
        keyKnown_ = true;
        syncLive();
        // l'accordatura resta quella scelta (440 Hz): una voce tutta crescente o calante e' il difetto da correggere,
        // non un'altra accordatura. L'interfaccia lo segnala e offre di seguire la voce.
    }
}
void CoristaCore::runAssist(const std::vector<std::pair<int, int>>* only) {
    AssistReport t;
    double w = 0;
    for (Clip& c : clips_) {
        if (!c.ready || c.notes.empty()) continue;
        std::vector<Note> ns = c.notes;
        if (only) {  // solo le note scelte: le altre fanno da riferimento e non cambiano
            bool any = false;
            for (Note& n : ns) {
                const bool in = std::find(only->begin(), only->end(), std::make_pair(c.id, n.id)) != only->end();
                any = any || in;
                n.locked = !in || n.locked;
            }
            if (!any) continue;
        }
        Grid g;
        if (bpm_.load() > 0) { g.beat = 60 / bpm_.load(); g.offset = (hasBeat_.load() ? beat0_.load() : 0) - c.start; }
        AssistReport r;
        {   // le copie per conto loro: l'altezza si', il posto scelto da chi le ha incollate no
            std::vector<Note> part[2];
            for (const Note& n : ns) part[n.copy ? 1 : 0].push_back(n);
            std::vector<std::pair<double, double>> at;
            for (const Note& n : part[1]) at.emplace_back(n.os, n.oe);
            const Voices vs = c.poly ? voicesOf(c.kept, ns) : Voices();
            for (int k = 0; k < 2; ++k) {
                if (part[k].empty()) continue;
                const AssistReport q = c.poly ? assistPoly(vs, part[k], scale_, style_, k ? Grid() : g) : assistFor(c.track, part[k], scale_, style_, c.inst, k ? Grid() : g);
                if (!k) { r = q; continue; }
                const double a = r.total, b = q.total;
                r.before = (a * r.before + b * q.before) / (a + b); r.after = (a * r.after + b * q.after) / (a + b);
                r.total += q.total; r.moved += q.moved; r.kept += q.kept; r.doubt += q.doubt; r.chromatic += q.chromatic; r.locked += q.locked;
            }
            for (size_t i = 0; i < at.size(); ++i) { part[1][i].os = at[i].first; part[1][i].oe = at[i].second; }
            ns = std::move(part[0]);
            ns.insert(ns.end(), part[1].begin(), part[1].end());
        }
        for (size_t i = 0; i < ns.size(); ++i) ns[i].locked = c.notes[i].locked;
        c.notes = std::move(ns);
        ++c.gen;
        const double k = double(r.total);
        t.total += r.total; t.moved += r.moved; t.kept += r.kept; t.doubt += r.doubt; t.chromatic += r.chromatic; t.locked += r.locked;
        t.before += k * r.before; t.after += k * r.after; w += k;
    }
    if (w > 0) { t.before /= w; t.after /= w; report_ = t; haveReport_ = true; }
}

// ---------------------------------------------------------------- annulla
CoristaCore::Snapshot CoristaCore::snapshot() const {
    Snapshot s;
    for (const Clip& c : clips_) s.notes[c.id] = c.notes;
    s.scale = scale_;
    s.scaleIdx = scaleIdx_;
    return s;
}
void CoristaCore::pushUndo() {
    undo_.push_back(snapshot());
    if (undo_.size() > 100) undo_.erase(undo_.begin());
    redo_.clear();
}
void CoristaCore::restore(const Snapshot& s) {
    for (Clip& c : clips_) if (auto it = s.notes.find(c.id); it != s.notes.end()) { c.notes = it->second; ++c.gen; }
    scale_ = s.scale;
    scaleIdx_ = s.scaleIdx;
    syncLive();
}

// ---------------------------------------------------------------- dal vivo
void CoristaCore::syncLive() {
    liveKey_.store(unsigned(scale_.root) << 12 | (keyKnown_ ? scale_.mask : 0xFFFu), std::memory_order_relaxed);
    liveTun_.store(scale_.tuning, std::memory_order_relaxed);
}
void CoristaCore::liveKey() {  // ogni giro dell'orologio: note cantate dal vivo -> proposta di tonalita'
    const double m = liveSung_.load(), dt = 0.033;
    liveT_ += dt;
    if (m <= 0) return;
    bool said = false;
    {
        std::lock_guard<std::mutex> g(dm_);
        if (!clips_.empty()) return;
        Note* l = liveNotes_.empty() ? nullptr : &liveNotes_.back();
        if (l && liveT_ - l->e < 0.07 && std::fabs(m - l->center) < 0.6) { const double k = dt / (l->e - l->s + dt); l->center += k * (m - l->center); l->e = liveT_; }
        else { Note n; n.s = liveT_ - dt; n.e = liveT_; n.center = m; liveNotes_.push_back(n); if (liveNotes_.size() > 400) liveNotes_.erase(liveNotes_.begin()); }
        double sum = 0;
        for (Note& n : liveNotes_) { n.target = n.center; n.os = n.s; n.oe = n.e; sum += n.e - n.s; }
        if (sum >= liveNext_) { liveNext_ = std::min(sum, 30.0) + 2; std::vector<Note> v; for (const Note& n : liveNotes_) if (n.e - n.s > 0.06) v.push_back(n); if (!v.empty()) { guesses_ = detectKey(v); said = true; } }
    }
    if (said) emitState();
}

// ---------------------------------------------------------------- interfaccia
void CoristaCore::emit(const std::string& json) {
    std::lock_guard<std::mutex> g(emitMx_);
    if (emit_) emit_(json);
}
void CoristaCore::emitParams() {
    std::string s = "{\"type\":\"params\",\"values\":{";
    for (int i = 0; i < kNumParams; ++i) s += std::string(i ? "," : "") + "\"" + paramInfo(i).id + "\":" + num(vals_[i].load());
    emit(s + "}}");
}
void CoristaCore::emitUi() {
    std::string ui;
    { std::lock_guard<std::mutex> g(dm_); ui = uiJson_; }
    if (!ui.empty()) emit("{\"type\":\"ui\",\"data\":" + ui + "}");
}
void CoristaCore::emitClips() {
    std::string s = "{\"type\":\"clips\",\"clips\":[";
    {
        std::lock_guard<std::mutex> g(dm_);
        bool f = true;
        for (const Clip& c : clips_) {
            s += std::string(f ? "" : ",") + "{\"id\":" + std::to_string(c.id) + ",\"start\":" + numT(c.start) + ",\"len\":" + num(c.len()) + ",\"ready\":" + (c.ready ? "true" : "false") +
                 ",\"missing\":" + (c.missing ? "true" : "false") + ",\"poly\":" + (c.poly ? "true" : "false") + ",\"want\":" + std::to_string(c.want) + ",\"inst\":" + JsonWriter::quote(c.inst) + "}";
            f = false;
        }
    }
    emit(s + "]}");
}
void CoristaCore::emitClip(const Clip& c) {
    std::vector<signed char> db(c.track.db.size());
    for (size_t i = 0; i < db.size(); ++i) db[i] = (signed char)std::clamp(c.track.db[i], -120.f, 10.f);
    emit("{\"type\":\"clip\",\"id\":" + std::to_string(c.id) + ",\"start\":" + numT(c.start) + ",\"len\":" + num(c.len()) + ",\"poly\":" + (c.poly ? "true" : "false") + ",\"inst\":" + JsonWriter::quote(c.inst) + ",\"hop\":" + num(c.track.hop / c.track.fs) +
         ",\"pitch\":\"" + shorts(c.track.midi) + "\",\"db\":\"" + b64(db.data(), db.size()) + "\"}");
    if (c.poly) emitVoices(c);
    emitNotes(c);
}
void CoristaCore::emitVoices(const Clip& c) {  // accordi: altezza e livello di ogni nota
    std::string s = "{\"type\":\"voices\",\"id\":" + std::to_string(c.id) + ",\"v\":[";
    bool first = true;
    for (const auto& v : voicesOf(c.kept, c.notes)) {
        std::vector<signed char> db(v->db.size());
        for (size_t i = 0; i < db.size(); ++i) db[i] = (signed char)std::clamp(v->db[i], -120.f, 10.f);
        s += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(v->id) + ",\"at\":" + std::to_string(v->at) + ",\"hop\":" + num(v->hop / v->fs) + ",\"p\":\"" + shorts(v->midi) + "\",\"d\":\"" + b64(db.data(), db.size()) + "\"}";
        first = false;
    }
    emit(s + "]}");
}
void CoristaCore::emitNotes(const Clip& c, const std::vector<int>* only) {
    if (!c.poly) {
        std::string l = "[";
        for (const Note& n : c.notes) {
            std::string j = noteJson(n);
            if (n.copy) { j.pop_back(); j += ",\"yo\":" + std::to_string(long(n.s * c.track.fs / c.track.hop)) + ",\"y\":\"" + shorts(copyCurve(c.track, c.notes, n)) + "\"}"; }
            l += (l.size() > 1 ? "," : "") + j;
        }
        emit("{\"type\":\"notes\",\"id\":" + std::to_string(c.id) + ",\"notes\":" + l + "]" + ",\"curve\":\"" + shorts(outputCurve(c.track, c.notes)) + "\"}");
        return;
    }
    const Voices vs = voicesOf(c.kept, c.notes);
    std::string s = "{\"type\":\"notes\",\"id\":" + std::to_string(c.id) + (only ? ",\"patch\":true" : "") + ",\"notes\":[";
    bool first = true;
    for (const Note& n : c.notes) {
        if (only && std::find(only->begin(), only->end(), n.id) == only->end()) continue;
        std::string j = noteJson(n);
        for (const auto& v : vs) if (v->id == n.id) { j.pop_back(); j += ",\"y\":\"" + shorts(voiceCurve(*v, n)) + "\"}"; break; }
        s += (first ? "" : ",") + j;
        first = false;
    }
    emit(s + "]}");
}
void CoristaCore::emitState() {
    std::string s;
    {
        std::lock_guard<std::mutex> g(dm_);
        bool pending = busy_.load() || work_;
        s = std::string("{\"type\":\"state\",\"armed\":") + (armed_.load() ? "true" : "false") + ",\"busy\":" + (pending ? "true" : "false") + ",\"progress\":" + num(progress_.load()) +
            ",\"capture\":" + num(capSecs_.load()) + ",\"error\":" + JsonWriter::quote(error_) + ",\"undo\":" + std::to_string(undo_.size()) + ",\"redo\":" + std::to_string(redo_.size()) +
            ",\"key\":{\"root\":" + std::to_string(scale_.root) + ",\"scale\":\"" + scaleInfo(scaleIdx_).key + "\",\"mask\":" + std::to_string(scale_.mask) + ",\"tuning\":" + num(scale_.tuning) +
            ",\"auto\":" + (autoKey_ ? "true" : "false") + ",\"known\":" + (keyKnown_ ? "true" : "false") + ",\"speech\":" + (speech_ ? "true" : "false") + ",\"guesses\":[";
        for (size_t i = 0; i < guesses_.size(); ++i)
            s += std::string(i ? "," : "") + "{\"root\":" + std::to_string(guesses_[i].root) + ",\"scale\":\"" + scaleInfo(guesses_[i].scale).key + "\",\"conf\":" + num(guesses_[i].conf) + ",\"tuning\":" + num(guesses_[i].tuning) + "}";
        s += "],\"hist\":[";
        for (int i = 0; i < 12; ++i) s += (i ? "," : "") + num(guesses_.empty() ? 0 : guesses_[0].hist[i]);
        s += "]},\"style\":" + styleJson(styleKey_, style_);
        if (haveReport_)
            s += ",\"report\":{\"total\":" + std::to_string(report_.total) + ",\"moved\":" + std::to_string(report_.moved) + ",\"kept\":" + std::to_string(report_.kept) + ",\"doubt\":" +
                 std::to_string(report_.doubt) + ",\"chromatic\":" + std::to_string(report_.chromatic) + ",\"before\":" + num(report_.before) + ",\"after\":" + num(report_.after) + "}";
        s += "}";
    }
    emit(s);
}
void CoristaCore::attachUi(std::function<void(const std::string&)> fn) {
    { std::lock_guard<std::mutex> g(emitMx_); emit_ = std::move(fn); }
    hostGenSent_ = hostGen_.load();
    emitParams();
    emitUi();
    std::string sc = "{\"type\":\"scales\",\"scales\":[";
    for (int i = 0; i < scaleCount(); ++i) sc += std::string(i ? "," : "") + "{\"key\":\"" + scaleInfo(i).key + "\",\"name\":\"" + scaleInfo(i).name + "\",\"mask\":" + std::to_string(scaleInfo(i).mask) + "}";
    emit(sc + "]}");
    emitClips();
    std::vector<Clip> cs;
    { std::lock_guard<std::mutex> g(dm_); for (const Clip& c : clips_) if (c.ready) cs.push_back(c); }
    for (const Clip& c : cs) emitClip(c);
    emitState();
    emitProject();
    uiOpen_.store(true);
}
void CoristaCore::detachUi() {
    uiOpen_.store(false);
    std::lock_guard<std::mutex> g(emitMx_);
    emit_ = nullptr;
}

std::string CoristaCore::midiNow(size_t& count) const {
    std::vector<Note> all;
    for (const Clip& c : clips_) for (Note n : c.notes) { if (!c.poly && covered(c.notes, n)) continue; n.os += c.start; n.oe += c.start; all.push_back(n); }
    count = all.size();
    return midiFile(all, hasBeat_.load() ? -beat0_.load() : 0, bpm_.load());
}

void CoristaCore::exportFiles(const std::string& kind) {
    // nel progetto della DAW se lo si conosce (MIDI e Export dentro la cartella di CORISTA), altrimenti nella cartella dei dati
    std::string pd;
    { std::lock_guard<std::mutex> g(prm_); pd = projDir_; }
    std::string dir = pd.empty() ? account::dir() + "/Exports" : pd + (kind == "midi" ? "/MIDI" : "/Export");
    if (!platform::makeDirs(dir)) { dir = account::dir() + "/Exports"; platform::makeDirs(dir); }
    char stamp[40];
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", std::localtime(&now));
    const std::string base = dir + "/CORISTA " + stamp;
    std::string path, err;
    bool ok = false;
    std::lock_guard<std::mutex> g(dm_);
    if (kind == "midi") {
        size_t n = 0;
        const std::string f = midiNow(n);
        path = base + ".mid";
        std::ofstream o(platform::fsPath(path), std::ios::binary);
        o.write(f.data(), long(f.size()));
        ok = bool(o) && n > 0;
    } else {
        double a = 1e18, b = -1e18;
        size_t nc = 1;
        const double fs = fs_.load();
        for (const Clip& c : clips_) if (c.out) { a = std::min(a, c.start); b = std::max(b, c.start + c.len()); nc = std::max(nc, c.out->size()); }
        if (b > a) {
            WavData w;
            w.sampleRate = fs;
            w.ch.assign(nc, std::vector<float>(size_t(std::lround((b - a) * fs)) + 1, 0.f));
            for (size_t k = clips_.size(); k-- > 0;) {  // dalla piu' vecchia: la piu' recente copre le altre
                const Clip& c = clips_[k];
                if (!c.out) continue;
                const size_t o = size_t(std::llround((c.start - a) * fs));
                for (size_t h = 0; h < nc; ++h) { const auto& v = (*c.out)[std::min(h, c.out->size() - 1)]; for (size_t i = 0; i < v.size() && o + i < w.ch[h].size(); ++i) w.ch[h][o + i] = v[i]; }
            }
            path = base + ".wav";
            ok = writeWav(path, w, 32, err);
        }
    }
    emit(std::string("{\"type\":\"exported\",\"ok\":") + (ok ? "true" : "false") + ",\"path\":" + JsonWriter::quote(path) + "}");
}

void CoristaCore::handle(const std::string& json) {
    JsonValue v;
    std::string err;
    if (!JsonValue::parse(json, v, err) || v.type != JsonValue::Object) return;
    const std::string type = v.string("type");
    if (type == "set") { setFromUi(paramIndex(v.string("id")), v.number("value", 0)); return; }
    if (type == "begin" || type == "end") { const int i = paramIndex(v.string("id")); if (i >= 0 && onGesture) onGesture(i, type == "begin"); return; }
    if (type == "ui") {
        const JsonValue* d = v.get("data");
        if (d && d->type == JsonValue::Object) { std::lock_guard<std::mutex> g(dm_); uiJson_ = jsonDump(*d); }
        return;
    }
    if (type == "capture") {
        const bool on = v.boolean("on", false);
        { std::lock_guard<std::mutex> g(cm_); error_.clear(); }
        if (on) { capSecs_.store(0); capDone_.store(false); }
        armed_.store(on);
        emitState();
        return;
    }
    if (type == "audition") {  // una parte della ripresa intonata, a trasporto fermo
        auto a = std::make_shared<Audio>();
        {
            std::lock_guard<std::mutex> g(dm_);
            Clip* c = clip(int(v.number("clip", 0)));
            const JsonValue* ids = v.get("ids");
            if (c && c->poly && c->audio && ids && ids->type == JsonValue::Array) {  // accordi: si sentono solo le note scelte
                std::vector<Note> ns;
                for (const Note& n : c->notes) for (const JsonValue& x : ids->arr) if (int(x.num) == n.id) ns.push_back(n);
                *a = soloNotes(*c->audio, c->fs, voicesOf(c->kept, c->notes), ns, v.number("s", 0), std::min(v.number("e", 0) + 0.25, c->len()));
            } else if (c && c->out) {
                const auto& src = v.boolean("original", false) ? *c->audio : *c->out;
                const long n = long(src[0].size()), s = std::clamp(long(v.number("s", 0) * c->fs), 0L, n), e = std::clamp(long(v.number("e", 0) * c->fs), s, n);
                const long f = std::max(1L, long(0.006 * c->fs));
                for (const auto& ch : src) {
                    std::vector<float> x(ch.begin() + s, ch.begin() + e);
                    for (long i = 0; i < std::min<long>(f, long(x.size()) / 2); ++i) { const float w = float(i) / float(f); x[size_t(i)] *= w; x[x.size() - 1 - size_t(i)] *= w; }
                    a->push_back(std::move(x));
                }
            }
        }
        if (a->empty()) a->push_back({});
        std::lock_guard<std::mutex> g(pm_);
        audNext_ = a;
        audReq_.fetch_add(1);
        return;
    }
    if (type == "import") {  // audio trascinato nella finestra: pezzi di float32 intercalati in base64
        if (v.get("begin")) { import_.clear(); importCh_ = std::clamp(int(v.number("channels", 1)), 1, 2); importFs_ = v.number("sr", 48000); importAt_ = v.number("at", 0); }
        if (v.get("data") && import_.size() < (size_t(1) << 30)) import_ += unb64(v.string("data"));
        if (v.boolean("end", false)) {
            const size_t n = import_.size() / 4 / size_t(importCh_);
            Audio a;
            a.assign(size_t(importCh_), std::vector<float>(n, 0.f));
            for (size_t i = 0; i < n; ++i) for (size_t c = 0; c < a.size(); ++c) { float x; std::memcpy(&x, &import_[(i * a.size() + c) * 4], 4); a[c][i] = std::isfinite(x) ? x : 0.f; }
            import_.clear();
            import_.shrink_to_fit();
            if (n > 1000 && !silent(a)) addTake(resample(a, importFs_, fs_.load()), std::max(0.0, importAt_));
            emitClips();
            dirty();
        }
        return;
    }
    if (type == "export") { exportFiles(v.string("kind")); return; }
    if (type == "project") {  // cartella del progetto: scelta a mano, di nuovo automatica, dove cercare le riprese, mostra
        const std::string a = v.string("action"), d = v.string("dir");
        if (a == "reveal") {
            std::string p;
            { std::lock_guard<std::mutex> g(prm_); p = projDir_; }
            if (p.empty() || !platform::makeDirs(p)) p = globalTakes();
            project::revealInFinder(p);
            return;
        }
        {
            std::lock_guard<std::mutex> g(prm_);
            if (a == "set" && !d.empty()) manualDir_ = d;
            else if (a == "auto") manualDir_.clear();
            else if (a == "locate" && !d.empty() && std::find(searchDirs_.begin(), searchDirs_.end(), d) == searchDirs_.end()) searchDirs_.push_back(d);
        }
        projNow_.store(true);
        if (a == "set" || a == "auto") dirty();
        return;
    }

    std::vector<int> touched;  // riprese da rimandare all'interfaccia
    std::vector<int> only;     // accordi: solo le note cambiate
    bool all = false;
    std::string after;         // risposta al comando, dopo le note
    if (type == "mode") {  // voce, strumento, accordi o automatico: la ripresa si rilegge
        bool keep = false;
        {
            std::lock_guard<std::mutex> g(dm_);
            Clip* c = clip(int(v.number("clip", 0)));
            const int want = v.boolean("auto", false) ? -1 : v.boolean("poly", false) ? 1 : 0;
            std::string inst = want == 0 ? v.string("inst") : std::string();
            if (!instrumentIndex(inst)) inst.clear();
            if (!c || (want < 0 && c->want < 0)) return;
            const bool same = c->ready && c->poly == (want == 1) && (want == 1 || c->inst == inst);
            if (same && c->want == want) return;
            c->want = want;
            if (same) keep = true;  // e' gia' letta cosi': resta la scelta, niente da rifare
            else {
                c->inst = inst;
                c->haveNotes = c->ready = false;
                c->out.reset();
                c->kept.clear();
                undo_.clear();
                redo_.clear();
                work_ = true;
            }
            publish();
        }
        emitState();
        dirty();
        if (!keep) kick();
        return;
    }
    if (type == "add") {  // nota che il riconoscimento non ha visto
        AudioPtr au;
        double fs = 0, at = v.number("at", 0), m = v.number("m", 60);
        const int id = int(v.number("clip", 0));
        { std::lock_guard<std::mutex> g(dm_); if (Clip* c = clip(id); c && c->poly && c->ready) au = c->audio, fs = c->fs; }
        if (!au) return;
        Note n;
        bool ok = findNote(*au, fs, at, m, n);
        {
            std::lock_guard<std::mutex> g(dm_);
            Clip* c = clip(id);
            if (!c || c->audio != au) return;
            for (const Note& o : c->notes) if (!o.copy && std::fabs(o.center - n.center) < 0.6 && o.s < n.e - 0.02 && n.s < o.e - 0.02) {  // gia' suonata prima o dopo: si ferma li'
                if (at > o.e) n.s = o.e; else if (at < o.s) n.e = o.s; else ok = false;
            }
            if (ok && n.e - n.s > 0.05) {
                pushUndo();
                n.os = n.s; n.oe = n.e;
                n.locked = true;
                n.id = nextNote_++;
                c->notes.insert(std::upper_bound(c->notes.begin(), std::find_if(c->notes.begin(), c->notes.end(), [](const Note& x) { return x.copy; }), n, [](const Note& a, const Note& b) { return a.s < b.s; }), n);
                ++c->gen;
            } else ok = false;
        }
        emit(std::string("{\"type\":\"added\",\"ok\":") + (ok ? "true" : "false") + ",\"clip\":" + std::to_string(id) + ",\"id\":" + std::to_string(n.id) + "}");
        if (ok) { emitState(); dirty(); kick(); }
        return;
    }
    {
        std::lock_guard<std::mutex> g(dm_);
        if (type == "del") {  // nota che non c'e': torna a far parte del resto
            Clip* c = clip(int(v.number("clip", 0)));
            const JsonValue* ids = v.get("ids");
            if (!c || !ids || ids->type != JsonValue::Array) return;
            auto in = [&](const Note& n) { if (c->poly || n.copy) for (const JsonValue& x : ids->arr) if (int(x.num) == n.id) return true; return false; };
            if (std::none_of(c->notes.begin(), c->notes.end(), in)) return;
            pushUndo();
            c->notes.erase(std::remove_if(c->notes.begin(), c->notes.end(), in), c->notes.end());
            ++c->gen;
            touched.push_back(c->id);
        } else if (type == "paste") {  // note copiate da questa ripresa: la prima comincia in "at" (s nella ripresa)
            Clip* c = clip(int(v.number("clip", 0)));
            const JsonValue* ns = v.get("notes");
            if (!c || !c->ready || !ns || ns->type != JsonValue::Array || ns->arr.empty() || ns->arr.size() > 5000) return;
            std::vector<Note> in;
            double first = 1e18;
            for (const JsonValue& x : ns->arr) {
                Note n = noteFrom(x);
                if (!(n.s >= 0) || !(n.e > n.s + 0.02) || n.e > c->len() + 0.01 || !(n.oe > n.os)) continue;
                first = std::min(first, n.os);
                in.push_back(n);
            }
            std::stable_sort(in.begin(), in.end(), [](const Note& a, const Note& b) { return a.os < b.os; });
            const double sh = v.number("at", 0) - first;
            std::vector<Note> nw;
            for (Note n : in) {
                n.os += sh; n.oe += sh;
                if (n.os < 0 || n.os > c->len() - 0.05) continue;
                n.oe = std::min(n.oe, c->len());
                n.target = std::clamp(n.target, 12.0, 120.0); n.center = std::clamp(n.center, 12.0, 120.0);
                n.drift = std::clamp(n.drift, 0.0, 2.0); n.vibrato = std::clamp(n.vibrato, 0.0, 2.5); n.formant = std::clamp(n.formant, -12.0, 12.0); n.gain = std::clamp(n.gain, -40.0, 18.0); n.glide = std::clamp(n.glide, 2.0, 400.0);
                n.copy = n.locked = true;
                n.mute = n.gone = false;
                n.flags = 0;
                n.id = nextNote_++;
                nw.push_back(n);
            }
            if (!nw.empty()) {
                pushUndo();
                c->notes.insert(c->notes.end(), nw.begin(), nw.end());
                ++c->gen;
                touched.push_back(c->id);
            }
            after = "{\"type\":\"pasted\",\"clip\":" + std::to_string(c->id) + ",\"ids\":[";
            for (size_t i = 0; i < nw.size(); ++i) after += (i ? "," : "") + std::to_string(nw[i].id);
            after += "]}";
        } else if (type == "edit") {
            Clip* c = clip(int(v.number("clip", 0)));
            const JsonValue* ns = v.get("notes");
            if (!c || !ns || ns->type != JsonValue::Array) return;
            pushUndo();
            for (const JsonValue& x : ns->arr)
                for (size_t i = 0; i < c->notes.size(); ++i) {
                    Note& n = c->notes[i];
                    if (n.id != int(x.number("id", -1))) continue;
                    auto f = [&](const char* k, double& d, double lo, double hi) { if (x.get(k)) d = std::clamp(x.number(k, d), lo, hi); };
                    f("t", n.target, 12, 120); f("dr", n.drift, 0, 2); f("vb", n.vibrato, 0, 2.5); f("fm", n.formant, -12, 12); f("g", n.gain, -40, 18); f("gl", n.glide, 2, 400);
                    if (x.get("m")) n.mute = x.number("m", 0) > 0;
                    if (x.get("x")) n.gone = x.number("x", 0) > 0;
                    n.locked = x.number("k", 1) > 0;  // da qui in poi l'assistente la lascia stare
                    if (n.locked) n.flags &= ~fDoubt;
                    if (c->poly || n.copy) {  // accordi e copie: le note non si spingono fra loro
                        if (x.get("os")) n.os = std::clamp(x.number("os", n.os), 0.0, c->len() - 0.05);
                        if (x.get("oe")) n.oe = std::min(x.number("oe", n.oe), c->len());
                        n.oe = std::max(n.oe, n.os + 0.03);
                        only.push_back(n.id);
                        continue;
                    }
                    const bool nx = i + 1 < c->notes.size() && !c->notes[i + 1].copy;
                    const double lo = i ? c->notes[i - 1].os + 0.03 : 0, hi = nx ? c->notes[i + 1].oe - 0.03 : c->len();
                    const bool legL = i && n.s - c->notes[i - 1].e < 0.002, legR = nx && c->notes[i + 1].s - n.e < 0.002;
                    if (x.get("os")) { n.os = std::clamp(x.number("os", n.os), lo, n.oe - 0.03); if (i && (legL || c->notes[i - 1].oe > n.os)) c->notes[i - 1].oe = n.os; }
                    if (x.get("oe")) { n.oe = std::clamp(x.number("oe", n.oe), n.os + 0.03, hi); if (nx && (legR || c->notes[i + 1].os < n.oe)) c->notes[i + 1].os = n.oe; }
                }
            ++c->gen;
            touched.push_back(c->id);
        } else if (type == "split") {
            Clip* c = clip(int(v.number("clip", 0)));
            const double at = v.number("at", 0);  // posizione nella ripresa originale
            if (!c) return;
            for (size_t i = 0; i < c->notes.size(); ++i) {
                Note a = c->notes[i];
                if (a.id != int(v.number("id", -1)) || at < a.s + 0.03 || at > a.e - 0.03) continue;
                pushUndo();
                const double mv = a.target - a.center, k = (a.oe - a.os) / (a.e - a.s);
                Note b = a;
                b.id = nextNote_++;
                b.s = at; b.os = a.os + (at - a.s) * k;
                a.e = at; a.oe = b.os;
                for (Note* q : {&a, &b}) {
                    if (!c->poly) measureFor(c->track, c->inst, *q);
                    else for (const auto& vo : voicesOf(c->kept, c->notes)) if (vo->id == a.id) q->center = voicePitch(*vo, q->s, q->e);
                    q->target = q->center + mv; q->locked = true; q->flags = 0;
                }
                c->notes[i] = a;
                c->notes.insert(c->notes.begin() + long(i) + 1, b);
                ++c->gen;
                touched.push_back(c->id);
                break;
            }
        } else if (type == "merge") {
            Clip* c = clip(int(v.number("clip", 0)));
            const JsonValue* ids = v.get("ids");
            if (!c || !ids) return;
            long f = -1, l = -1;
            for (size_t i = 0; i < c->notes.size(); ++i) for (const JsonValue& x : ids->arr) if (int(x.num) == c->notes[i].id) { if (f < 0) f = long(i); l = long(i); }
            if (f < 0 || l <= f) return;
            for (long i = f; i <= l; ++i) if (!c->poly && c->notes[size_t(i)].copy != c->notes[size_t(f)].copy) return;
            if (c->poly) {  // solo pezzi della stessa nota
                Note a = c->notes[size_t(f)];
                std::vector<int> gone;
                for (const Note& n : c->notes) for (const JsonValue& x : ids->arr) if (int(x.num) == n.id && n.id != a.id && n.copy == a.copy && std::fabs(n.center - a.center) < 0.6) { a.s = std::min(a.s, n.s); a.e = std::max(a.e, n.e); a.os = std::min(a.os, n.os); a.oe = std::max(a.oe, n.oe); gone.push_back(n.id); }
                if (gone.empty()) return;
                pushUndo();
                a.locked = true;
                a.flags = 0;
                c->notes[size_t(f)] = a;
                c->notes.erase(std::remove_if(c->notes.begin(), c->notes.end(), [&](const Note& n) { return std::find(gone.begin(), gone.end(), n.id) != gone.end(); }), c->notes.end());
            } else {
            for (long i = f; i <= l; ++i) if (c->notes[size_t(i)].gone) return;  // in mezzo c'e' una nota tolta con Canc: unendo tornerebbe a suonare
            for (long i = f; i < l; ++i) if (c->notes[size_t(i)].copy && std::fabs(c->notes[size_t(i) + 1].s - c->notes[size_t(i)].e) > 0.4) return;  // copie di punti diversi: non c'e' un suono unico
            pushUndo();
            Note a = c->notes[size_t(f)];
            a.e = c->notes[size_t(l)].e;
            a.oe = c->notes[size_t(l)].oe;
            const double mv = a.target - a.center;
            measureFor(c->track, c->inst, a);
            a.target = a.center + mv;
            a.locked = true;
            a.flags = 0;
            c->notes[size_t(f)] = a;
            c->notes.erase(c->notes.begin() + f + 1, c->notes.begin() + l + 1);
            }
            ++c->gen;
            touched.push_back(c->id);
        } else if (type == "assist") {
            if (const JsonValue* st = v.get("style")) styleFrom(*st, styleKey_, style_);
            if (v.boolean("run", true)) {
                pushUndo();
                std::vector<std::pair<int, int>> only;
                const JsonValue* sel = v.get("notes");
                if (sel) for (const JsonValue& x : sel->arr) only.emplace_back(int(x.number("clip", 0)), int(x.number("id", 0)));
                if (v.boolean("unlock", false))  // richiesta esplicita: anche le note toccate a mano
                    for (Clip& c : clips_) for (Note& n : c.notes) if (!sel || std::find(only.begin(), only.end(), std::make_pair(c.id, n.id)) != only.end()) n.locked = false;
                runAssist(sel ? &only : nullptr);
                all = true;
            }
        } else if (type == "key") {
            if (v.boolean("auto", false)) { autoKey_ = true; guessKey(); }
            else {
                if (v.get("root") || v.get("scale") || v.get("mask")) { autoKey_ = false; keyKnown_ = true; }
                if (v.get("root")) scale_.root = ((int(v.number("root", 0)) % 12) + 12) % 12;
                if (v.get("scale")) for (int i = 0; i < scaleCount(); ++i) if (v.string("scale") == scaleInfo(i).key) { scaleIdx_ = i; scale_.mask = scaleInfo(i).mask; }
                if (v.get("mask") && (unsigned(v.number("mask", 0)) & 0xFFF)) scale_.mask = unsigned(v.number("mask", 0)) & 0xFFF;
                if (v.get("tuning")) scale_.tuning = std::clamp(v.number("tuning", 0), -100.0, 100.0);
            }
            syncLive();
            if (v.boolean("run", true) && !clips_.empty()) { pushUndo(); runAssist(nullptr); all = true; }
        } else if (type == "reset") {  // come cantata
            pushUndo();
            const JsonValue* sel = v.get("notes");
            for (Clip& c : clips_) {
                for (Note& n : c.notes) {
                    bool in = !sel;
                    if (sel) for (const JsonValue& x : sel->arr) in = in || (int(x.number("clip", 0)) == c.id && int(x.number("id", 0)) == n.id);
                    if (!in) continue;
                    Note o;
                    o.id = n.id; o.s = o.os = n.s; o.e = o.oe = n.e; o.center = o.target = n.center;
                    if (n.copy) { o.copy = true; o.os = n.os; o.oe = n.os + (n.e - n.s); }
                    o.locked = sel != nullptr;
                    n = o;
                }
                ++c.gen;
            }
            all = true;
        } else if (type == "undo" || type == "redo") {
            auto &from = type == "undo" ? undo_ : redo_, &to = type == "undo" ? redo_ : undo_;
            if (from.empty()) return;
            to.push_back(snapshot());
            const Snapshot s = from.back();
            from.pop_back();
            restore(s);
            all = true;
        } else if (type == "remove") {
            const int id = int(v.number("clip", 0));
            clips_.erase(std::remove_if(clips_.begin(), clips_.end(), [&](const Clip& c) { return c.id == id; }), clips_.end());
            undo_.clear();
            redo_.clear();
            publish();
        } else return;
    }
    std::vector<Clip> cs;
    {
        std::lock_guard<std::mutex> g(dm_);
        for (const Clip& c : clips_) if (c.ready && (all || std::find(touched.begin(), touched.end(), c.id) != touched.end())) cs.push_back(c);
    }
    for (const Clip& c : cs) emitNotes(c, type == "edit" && c.poly ? &only : nullptr);
    if (type == "remove") emitClips();
    if (!after.empty()) emit(after);
    emitState();
    dirty();
    kick();
}

// ---------------------------------------------------------------- cartella del progetto della DAW
void CoristaCore::setHostProject(const std::string& file, const std::string& recPath) {
    std::lock_guard<std::mutex> g(prm_);
    hostApi_ = true;
    hostFile_ = file;
    hostRec_ = recPath;
}
void CoristaCore::setProjectPoll(std::function<void()> f) {
    std::lock_guard<std::mutex> g(prm_);
    projectPoll_ = std::move(f);
}
void CoristaCore::setTrackName(const std::string& name) {
    std::lock_guard<std::mutex> g(prm_);
    track_ = name;
}
std::string CoristaCore::takesHome() const {
    std::string pd;
    { std::lock_guard<std::mutex> g(prm_); pd = projDir_; }
    if (!pd.empty() && platform::makeDirs(pd + "/Takes")) return pd + "/Takes";
    return globalTakes();
}
std::string CoristaCore::takeFile(const std::string& name) const {
    namespace fs = std::filesystem;
    if (name.empty()) return {};
    std::vector<std::string> dirs, deep;
    {
        std::lock_guard<std::mutex> g(prm_);
        if (!projDir_.empty()) dirs.push_back(projDir_ + "/Takes");
        if (!lastDir_.empty()) dirs.push_back(lastDir_ + "/Takes");
        for (const std::string& d : searchDirs_) { dirs.push_back(d); dirs.push_back(d + "/Takes"); dirs.push_back(d + "/CORISTA/Takes"); deep.push_back(d); }
        if (!projFile_.empty()) deep.push_back(std::filesystem::is_directory(platform::fsPath(projFile_)) ? projFile_ : platform::dirOf(projFile_));
    }
    dirs.push_back(globalTakes());
    for (const std::string& d : dirs) if (platform::isFile(d + "/" + name)) return d + "/" + name;
    // progetto spostato o cartella di registrazione cambiata: si cerca piu' a fondo nel progetto e nelle cartelle indicate
    for (const std::string& r : deep) {
        std::error_code ec;
        fs::recursive_directory_iterator it(platform::fsPath(r), fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (it.depth() > 5) { it.disable_recursion_pending(); continue; }
            if (it->path().filename() == platform::fsPath(name)) {
                std::string p = it->path().u8string();
                for (char& c : p) if (c == '\\') c = '/';
                return p;
            }
        }
    }
    return {};
}
void CoristaCore::pollProject(bool force) {
    if (format_ != "AU" && format_ != "VST3") return;  // l'app autonoma tiene tutto nella sessione
    std::function<void()> ask;
    { std::lock_guard<std::mutex> g(prm_); ask = projectPoll_; }
    if (ask) ask();  // la risposta (setHostProject) arriva dal thread principale, per il giro dopo
    std::string manual, hf, hr, last;
    bool api;
    {
        std::lock_guard<std::mutex> g(prm_);
        manual = manualDir_; api = hostApi_; hf = hostFile_; hr = hostRec_; last = lastDir_;
    }
    project::Found f;
    if (!manual.empty()) f = project::fromFolder(manual);
    else if (api) { f.file = hf; f.daw = "reaper"; f.how = "api"; f.dir = project::coristaDirFor(hf, hr); }
    else f = project::detect(last);
    { std::lock_guard<std::mutex> g(prm_); projWhy_ = f.why; }
    useProject(f.file, f.dir, f.daw, f.how, force);
}
void CoristaCore::useProject(const std::string& file, const std::string& dir, const std::string& daw, const std::string& how, bool force) {
    bool same;
    {
        std::lock_guard<std::mutex> g(prm_);
        same = !force && dir == projDir_ && file == projFile_ && how == projHow_;
        projDir_ = dir; projFile_ = file; projDaw_ = daw; projHow_ = how;
        if (!dir.empty()) lastDir_ = dir;
    }
    if (same) {  // niente di nuovo: si cercano solo le riprese che mancano, ogni 30 s
        bool miss = false;
        { std::lock_guard<std::mutex> g(dm_); for (const Clip& c : clips_) miss = miss || c.missing; }
        if (!miss || secNow() - missAt_ < 30) return;
    }
    missAt_ = secNow();
    // riprese copiate nel progetto (restano anche dove erano); quelle che mancavano e ora si trovano si rileggono
    struct T { int id; std::string file; bool missing; };
    std::vector<T> ts;
    { std::lock_guard<std::mutex> g(dm_); for (const Clip& c : clips_) if (!c.file.empty()) ts.push_back({c.id, c.file, c.missing}); }
    std::vector<int> back;
    for (const T& t : ts) {
        const std::string src = takeFile(t.file);
        if (src.empty()) continue;
        if (!dir.empty() && platform::makeDirs(dir + "/Takes")) {
            const std::string dst = dir + "/Takes/" + t.file;
            std::error_code ec;
            if (src != dst && !platform::isFile(dst)) std::filesystem::copy_file(platform::fsPath(src), platform::fsPath(dst), ec);
        }
        if (t.missing) back.push_back(t.id);
    }
    if (!back.empty()) {
        { std::lock_guard<std::mutex> g(dm_); for (int id : back) if (Clip* c = clip(id); c && c->missing) { c->missing = false; c->ready = false; } }
        kick();
        emitClips();
    }
    midiSig_ = 0;  // il MIDI si riscrive nella cartella nuova
    emitProject();
}
void CoristaCore::autoMidi() {
    std::string pd, name;
    {
        std::lock_guard<std::mutex> g(prm_);
        pd = projDir_;
        name = track_.empty() ? "CORISTA " + inst_ : track_ + " - CORISTA";
    }
    if (pd.empty() || busy_.load()) return;
    for (char& c : name) if (std::strchr("/\\:*?\"<>|", c) || (unsigned char)c < 32) c = '-';
    std::string f;
    size_t n = 0;
    unsigned long long sig = std::hash<std::string>{}(pd + "\n" + name);
    {
        std::lock_guard<std::mutex> g(dm_);
        for (const Clip& c : clips_) sig = sig * 1000003ULL + (unsigned long long)c.id * 131ULL + c.gen * 7ULL + (c.ready ? 1 : 0);
        if (sig == midiSig_) return;
        f = midiNow(n);
    }
    midiSig_ = sig;
    if (!n || !platform::makeDirs(pd + "/MIDI")) return;
    const std::string path = pd + "/MIDI/" + name + ".mid", tmp = path + ".tmp";
    {
        std::ofstream o(platform::fsPath(tmp), std::ios::binary | std::ios::trunc);
        o.write(f.data(), long(f.size()));
        if (!o) return;
    }
    std::error_code ec;
    std::filesystem::rename(platform::fsPath(tmp), platform::fsPath(path), ec);
    if (ec) return;
    std::string old;
    { std::lock_guard<std::mutex> g(prm_); old = midiPath_; midiPath_ = path; }
    if (old == path) return;
    // nome nuovo (la DAW ha detto il nome della traccia): il MIDI automatico di prima nella stessa cartella non serve piu'
    if (!old.empty() && platform::dirOf(old) == platform::dirOf(path)) std::filesystem::remove(platform::fsPath(old), ec);
    emitProject();
}
void CoristaCore::emitProject() {
    std::string s;
    {
        std::lock_guard<std::mutex> g(prm_);
        s = std::string("{\"type\":\"project\",\"plugin\":") + (format_ == "AU" || format_ == "VST3" ? "true" : "false") + ",\"dir\":" + JsonWriter::quote(projDir_) +
            ",\"file\":" + JsonWriter::quote(projFile_) + ",\"daw\":" + JsonWriter::quote(projDaw_) + ",\"how\":" + JsonWriter::quote(projHow_) +
            ",\"manual\":" + (manualDir_.empty() ? "false" : "true") + ",\"midi\":" + JsonWriter::quote(midiPath_) + ",\"global\":" + JsonWriter::quote(account::dir() + "/Takes") + "}";
    }
    emit(s);
}

void CoristaCore::timerLoop() {
    using clock = std::chrono::steady_clock;
    auto next = clock::now();
    double prog = -1, cs = -1;
    while (running_.load()) {
        next += std::chrono::milliseconds(33);
        std::this_thread::sleep_until(next);
        if (clock::now() > next + std::chrono::milliseconds(200)) next = clock::now();
        const bool done = capDone_.exchange(false);
        if (!ring_[0].empty()) drainCapture();
        if (done) {  // trasporto fermato: fine della cattura
            armed_.store(false);
            emitClips();
            emitState();
        }
        if (vals_[pLive].load() > 0.5) liveKey();
        {  // cartella del progetto ogni 3 s (subito se e' cambiato qualcosa), MIDI delle note ogni 2 s
            const double now = secNow();
            const bool pn = projNow_.exchange(false);
            if (pn || now - projAt_ > 3) { projAt_ = now; pollProject(pn); }
            if (now - midiAt_ > 2) { midiAt_ = now; autoMidi(); }
        }
        if (!uiOpen_.load()) continue;
        const unsigned hg = hostGen_.load();
        if (hg != hostGenSent_) { hostGenSent_ = hg; emitParams(); }
        if (busy_.load() && std::fabs(progress_.load() - prog) > 0.02) { prog = progress_.load(); emitState(); }
        if (armed_.load() && capSecs_.load() != cs) { cs = capSecs_.load(); emitState(); }
        const double ie = inE_.load(), de = diffE_.load();
        const double pk = pk_.exchange(0);
        Clock ck;
        std::string mus;
        double pos = pos_.load();
        if (readClock(ck)) {
            // dal blocco letto a adesso: il punto di lettura scorre liscio anche coi buffer lunghi
            const double dt = ck.play ? std::clamp(secNow() - ck.at, 0.0, 0.2) : 0;
            pos = ck.pos + dt;
            if (ck.beat) mus = ",\"ppq\":" + numT(ck.ppq + dt * ck.bpm / 60) + ",\"bar\":" + numT(ck.bar) + ",\"sig\":[" + std::to_string(ck.num) + "," + std::to_string(ck.den) + "]";
            if (ck.loop) mus += ",\"loop\":[" + numT(ck.loopA) + "," + numT(ck.loopB) + "]";
        }
        emit("{\"type\":\"t\",\"pos\":" + numT(pos) + ",\"play\":" + (playing_.load() ? "true" : "false") + ",\"host\":" + (hasTransport_.load() ? "true" : "false") + ",\"bpm\":" + num(bpm_.load()) +
             ",\"beat0\":" + numT(beat0_.load()) + mus + ",\"changed\":" + (ie > 1e-3 && de > 0.5 * ie ? "true" : "false") + ",\"peak\":" + num(pk > 1e-6 ? 20 * std::log10(pk) : -120) + ",\"locked\":" + (locked_.load() ? "true" : "false") +
             (vals_[pLive].load() > 0.5 ? ",\"sung\":" + num(liveSung_.load()) + ",\"tuned\":" + num(liveTuned_.load()) + ",\"delay\":" + num(liveMs_.load()) : "") + "}");
    }
}
}  // namespace corista
