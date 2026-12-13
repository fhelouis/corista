// FCP CORISTA - servizio dell'app autonoma. Ospita lo stesso nucleo del plugin (CoristaCore) e fa la parte della DAW:
// trasporto (play, pausa, posizione, ciclo), uscita audio, file aperti, esportazione, sessioni (.corista). Parla con l'app
// (Electron) a righe JSON su stdin/stdout e si chiude quando stdin si chiude. Un servizio per ogni finestra.
//   comandi dell'interfaccia del plugin: righe con "type", passate al nucleo com'sono ("ready" la collega)
//   comandi dell'app: righe con "cmd": open, save, export, play, seek, loop, account, setAccount, wait, status
//   eventi: quelli del nucleo, e {"type":"app","ev":...}
//   coristad [--null-output]
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#else
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include "miniaudio.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "../plugin/core/Account.h"
#include "../plugin/core/CoristaCore.h"
#include "corista/Json.h"
#include "corista/Platform.h"
#include "corista/Wav.h"

using namespace corista;

namespace {

constexpr int kBlock = 512;
constexpr double kMaxMinutes = 20;

std::mutex outMx;
void say(const std::string& line) {
    std::lock_guard<std::mutex> g(outMx);
    std::fwrite(line.data(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}
std::string q(const std::string& s) { return JsonWriter::quote(s); }
void app(const std::string& ev, const std::string& more = "") { say("{\"type\":\"app\",\"ev\":\"" + ev + "\"" + (more.empty() ? "" : "," + more) + "}"); }
void fail(const std::string& what, const std::string& msg) { app("error", "\"cmd\":" + q(what) + ",\"message\":" + q(msg)); }
std::string num(double v) { char b[40]; std::snprintf(b, sizeof b, "%.10g", std::isfinite(v) ? v : 0); return b; }

const char* const kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64(const unsigned char* d, size_t n) {
    std::string o;
    o.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = unsigned(d[i]) << 16 | (i + 1 < n ? unsigned(d[i + 1]) << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        o += kB64[v >> 18]; o += kB64[(v >> 12) & 63];
        o += i + 1 < n ? kB64[(v >> 6) & 63] : '=';
        o += i + 2 < n ? kB64[v & 63] : '=';
    }
    return o;
}
std::string unb64(const std::string& s) {
    int t[256];
    std::fill(t, t + 256, -1);
    for (int i = 0; i < 64; ++i) t[(unsigned char)kB64[i]] = i;
    std::string o;
    o.reserve(s.size() * 3 / 4);
    unsigned v = 0;
    int bits = 0;
    for (unsigned char c : s) {
        if (t[c] < 0) continue;
        v = v << 6 | unsigned(t[c]);
        bits += 6;
        if (bits >= 8) { bits -= 8; o += char((v >> bits) & 255); }
    }
    return o;
}
bool slurp(const std::string& path, std::string& out) {
    std::ifstream f(platform::fsPath(path), std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}
bool spit(const std::string& path, const std::string& data) {  // scrittura atomica
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(platform::fsPath(tmp), std::ios::binary);
        f.write(data.data(), std::streamsize(data.size()));
        if (!f) return false;
    }
    std::error_code e;
    std::filesystem::rename(platform::fsPath(tmp), platform::fsPath(path), e);
    return !e;
}
std::string extOf(const std::string& path) {
    const size_t dot = path.find_last_of('.');
    std::string e = dot == std::string::npos ? "" : path.substr(dot + 1);
    for (auto& c : e) c = char(std::tolower((unsigned char)c));
    return e;
}
std::string nameOf(const std::string& path) { const size_t s = path.find_last_of("/\\"); return s == std::string::npos ? path : path.substr(s + 1); }

// ---------------------------------------------------------------- lettura dell'audio (al massimo 2 canali)
bool readAudio(const std::string& path, WavData& w, std::string& err) {
    const std::string ext = extOf(path);
    if (ext == "wav" || ext == "wave") {
        if (!readWav(path, w, err)) return false;
    } else {
#ifdef __APPLE__
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)path.c_str(), CFIndex(path.size()), false);
        ExtAudioFileRef f = nullptr;
        const OSStatus st = ExtAudioFileOpenURL(url, &f);
        CFRelease(url);
        if (st || !f) { err = "this file cannot be read as audio"; return false; }
        AudioStreamBasicDescription src = {};
        UInt32 sz = sizeof src;
        ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &src);
        const int nch = int(src.mChannelsPerFrame);
        if (nch < 1 || src.mSampleRate <= 0) { ExtAudioFileDispose(f); err = "this file has no audio"; return false; }
        AudioStreamBasicDescription dst = {};
        dst.mSampleRate = src.mSampleRate;
        dst.mFormatID = kAudioFormatLinearPCM;
        dst.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        dst.mChannelsPerFrame = UInt32(nch);
        dst.mBitsPerChannel = 32;
        dst.mFramesPerPacket = 1;
        dst.mBytesPerFrame = dst.mBytesPerPacket = UInt32(4 * nch);
        ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof dst, &dst);
        w.sampleRate = src.mSampleRate;
        w.bits = src.mBitsPerChannel ? int(src.mBitsPerChannel) : 24;
        w.ch.assign(size_t(std::min(nch, 2)), {});
        std::vector<float> buf(size_t(4096 * nch));
        for (;;) {
            AudioBufferList bl;
            bl.mNumberBuffers = 1;
            bl.mBuffers[0].mNumberChannels = UInt32(nch);
            bl.mBuffers[0].mDataByteSize = UInt32(buf.size() * 4);
            bl.mBuffers[0].mData = buf.data();
            UInt32 n = 4096;
            if (ExtAudioFileRead(f, &n, &bl) || !n) break;
            for (size_t c = 0; c < w.ch.size(); ++c) for (UInt32 i = 0; i < n; ++i) w.ch[c].push_back(buf[size_t(i) * size_t(nch) + c]);
            if (w.frames() > size_t(kMaxMinutes * 60 * w.sampleRate)) break;
        }
        ExtAudioFileDispose(f);
#else
        ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
        ma_decoder d;
#ifdef _WIN32
        const ma_result r = ma_decoder_init_file_w(platform::fsPath(path).c_str(), &cfg, &d);
#else
        const ma_result r = ma_decoder_init_file(path.c_str(), &cfg, &d);
#endif
        if (r != MA_SUCCESS) { err = "this file cannot be read as audio (WAV, MP3 or FLAC)"; return false; }
        const int nch = int(d.outputChannels);
        w.sampleRate = d.outputSampleRate;
        w.bits = 24;
        w.ch.assign(size_t(std::min(nch, 2)), {});
        std::vector<float> buf(size_t(4096 * nch));
        for (;;) {
            ma_uint64 n = 0;
            ma_decoder_read_pcm_frames(&d, buf.data(), 4096, &n);
            if (!n) break;
            for (size_t c = 0; c < w.ch.size(); ++c) for (ma_uint64 i = 0; i < n; ++i) w.ch[c].push_back(buf[size_t(i) * size_t(nch) + c]);
            if (w.frames() > size_t(kMaxMinutes * 60 * w.sampleRate)) break;
        }
        ma_decoder_uninit(&d);
#endif
    }
    if (w.ch.size() > 2) w.ch.resize(2);
    if (w.frames() < 1000) { err = "this file has no audio"; return false; }
    if (w.sampleRate < 8000 || w.sampleRate > 384000) { err = "sample rate not supported"; return false; }
    if (w.frames() > size_t(kMaxMinutes * 60 * w.sampleRate)) { err = "the file is longer than 20 minutes: cut the part you need"; return false; }
    return true;
}

// ---------------------------------------------------------------- uscita audio
using Render = std::function<void(float*, float*, int)>;
#ifdef __APPLE__
class Output {
public:
    explicit Output(Render r) : render_(std::move(r)) {}
    ~Output() { close(); }
    bool open(double fs) {
        if (unit_ && fs == fs_) return true;
        close();
        AudioComponentDescription d = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0};
        AudioComponent c = AudioComponentFindNext(nullptr, &d);
        if (!c || AudioComponentInstanceNew(c, &unit_) != noErr) { unit_ = nullptr; return false; }
        AudioStreamBasicDescription f = {};
        f.mSampleRate = fs;
        f.mFormatID = kAudioFormatLinearPCM;
        f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
        f.mBytesPerPacket = 4; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
        AURenderCallbackStruct cb = {&Output::cb, this};
        if (AudioUnitSetProperty(unit_, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f) ||
            AudioUnitSetProperty(unit_, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb) ||
            AudioUnitInitialize(unit_) || AudioOutputUnitStart(unit_)) {
            close();
            return false;
        }
        fs_ = fs;
        return true;
    }
    void close() {
        if (!unit_) return;
        AudioOutputUnitStop(unit_);
        AudioUnitUninitialize(unit_);
        AudioComponentInstanceDispose(unit_);
        unit_ = nullptr;
    }

private:
    static OSStatus cb(void* self, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 n, AudioBufferList* io) {
        float* l = static_cast<float*>(io->mBuffers[0].mData);
        float* r = io->mNumberBuffers > 1 ? static_cast<float*>(io->mBuffers[1].mData) : l;
        static_cast<Output*>(self)->render_(l, r, int(n));
        return noErr;
    }
    Render render_;
    AudioUnit unit_ = nullptr;
    double fs_ = 0;
};
#else
class Output {
public:
    explicit Output(Render r) : render_(std::move(r)) {}
    ~Output() { close(); }
    bool open(double fs) {
        if (open_ && fs == fs_) return true;
        close();
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32;
        c.playback.channels = 2;
        c.sampleRate = ma_uint32(fs);
        c.dataCallback = &Output::cb;
        c.pUserData = this;
        if (ma_device_init(nullptr, &c, &dev_) != MA_SUCCESS) return false;
        open_ = true;
        if (ma_device_start(&dev_) != MA_SUCCESS) { close(); return false; }
        fs_ = fs;
        return true;
    }
    void close() { if (open_) { ma_device_uninit(&dev_); open_ = false; } }

private:
    static void cb(ma_device* d, void* out, const void*, ma_uint32 n) {
        auto* o = static_cast<Output*>(d->pUserData);
        float* x = static_cast<float*>(out);
        float l[kBlock], r[kBlock];
        while (n) {
            const int k = int(std::min<ma_uint32>(n, kBlock));
            o->render_(l, r, k);
            for (int i = 0; i < k; ++i) { *x++ = l[i]; *x++ = r[i]; }
            n -= ma_uint32(k);
        }
    }
    Render render_;
    ma_device dev_;
    bool open_ = false;
    double fs_ = 0;
};
#endif

// ---------------------------------------------------------------- il "progetto"
struct Service {
    std::unique_ptr<CoristaCore> core;
    std::unique_ptr<Output> out;
    std::thread nullThread;
    std::atomic<bool> running{true};
    bool nullOutput = false;

    std::mutex procMx;              // trasporto e ingresso: l'audio non aspetta mai (try_lock)
    Audio input;                    // l'originale sulla linea del tempo: fa da traccia della DAW
    long long pos = 0, loopA = 0, loopB = 0;
    bool playing = false, loop = false;

    double fs = 48000;
    size_t frames = 0;              // durata del documento
    int bits = 24;
    std::string source;             // nome del file di partenza
    std::string midiTo, midiGot;    // esportazione MIDI in corso

    // un blocco del trasporto (con procMx preso)
    void block(float* l, float* r, int n) {
        static float zl[kBlock], zr[kBlock];
        int done = 0;
        while (done < n) {
            int k = std::min(n - done, kBlock);
            if (playing && loop && loopB > loopA) {
                if (pos >= loopB || pos < loopA) pos = loopA;
                k = int(std::min<long long>(k, loopB - pos));
            }
            for (int i = 0; i < k; ++i) {
                const long long p = pos + i;
                const bool in = playing && p >= 0 && !input.empty() && p < (long long)input[0].size();
                zl[i] = in ? input[0][size_t(p)] : 0.f;
                zr[i] = in ? input[input.size() > 1 ? 1 : 0][size_t(p)] : 0.f;
            }
            Transport tp;
            tp.valid = true;
            tp.playing = playing;
            tp.samplePos = double(pos);
            const float* ins[2] = {zl, zr};
            float* outs[2] = {l + done, r + done};
            core->process(ins, outs, 2, k, tp);
            if (playing) {
                pos += k;
                if (loop && loopB > loopA && pos >= loopB) pos = loopA;
                else if (!loop && pos >= (long long)frames) { playing = false; pos = (long long)frames; }
            }
            done += k;
        }
    }
    void render(float* l, float* r, int n) {
        std::unique_lock<std::mutex> g(procMx, std::try_to_lock);
        if (!g.owns_lock()) { std::memset(l, 0, size_t(n) * 4); std::memset(r, 0, size_t(n) * 4); return; }
        block(l, r, n);
    }

    void startAudio() {
        out.reset();
        if (!nullOutput) {
            out = std::make_unique<Output>([this](float* l, float* r, int n) { render(l, r, n); });
            if (out->open(fs)) return;
            out.reset();
            fail("audio", "no audio device: playback is silent");
        }
        if (nullThread.joinable()) return;
        nullThread = std::thread([this] {  // senza scheda audio il tempo scorre lo stesso
            float l[kBlock], r[kBlock];
            while (running.load()) {
                render(l, r, kBlock);
                std::this_thread::sleep_for(std::chrono::microseconds(long(kBlock * 1e6 / std::max(8000.0, fs))));
            }
        });
    }

    void setRate(double rate) {
        {
            std::lock_guard<std::mutex> g(procMx);
            fs = rate;
            core->prepare(fs, kBlock, 2);
        }
        if (!nullOutput) startAudio();
    }

    void opened(const std::string& path, const std::string& kind) {
        app("opened", "\"path\":" + q(path) + ",\"name\":" + q(source) + ",\"kind\":\"" + kind + "\",\"seconds\":" + num(double(frames) / fs) +
                          ",\"rate\":" + num(fs) + ",\"channels\":" + std::to_string(input.size()));
    }

    // un file audio nuovo entra nel nucleo per la stessa strada del file trascinato nel plugin
    void openAudio(const std::string& path) {
        WavData w;
        std::string err;
        if (!readAudio(path, w, err)) { fail("open", err); return; }
        float peak = 0;
        for (const auto& c : w.ch) for (float v : c) peak = std::max(peak, std::fabs(v));
        if (peak <= 1e-4f) { fail("open", "this file is silent"); return; }
        setRate(w.sampleRate);
        const size_t n = w.frames(), nch = w.ch.size(), Q = 60000;
        std::vector<float> x;
        for (size_t i = 0; i < n; i += Q) {
            const size_t m = std::min(Q, n - i);
            x.resize(m * nch);
            for (size_t j = 0; j < m; ++j) for (size_t c = 0; c < nch; ++c) x[j * nch + c] = w.ch[c][i + j];
            std::string cmd = "{\"type\":\"import\"";
            if (!i) cmd += ",\"begin\":true,\"channels\":" + std::to_string(nch) + ",\"sr\":" + num(fs) + ",\"at\":0";
            cmd += std::string(",\"end\":") + (i + m >= n ? "true" : "false") + ",\"data\":\"" + b64(reinterpret_cast<const unsigned char*>(x.data()), x.size() * 4) + "\"}";
            core->handle(cmd);
        }
        source = nameOf(path);
        bits = w.bits;
        {
            std::lock_guard<std::mutex> g(procMx);
            input = std::move(w.ch);
            frames = n;
            pos = 0;
            playing = loop = false;
        }
        opened(path, "audio");
    }

    std::vector<std::pair<std::string, double>> takes() const {  // riprese del progetto, la piu' recente prima
        std::vector<std::pair<std::string, double>> t;
        JsonValue v;
        std::string err;
        if (JsonValue::parse(core->saveState(), v, err))
            if (const JsonValue* cs = v.get("clips")) for (const JsonValue& c : cs->arr) t.emplace_back(c.string("file"), c.number("start", 0));
        return t;
    }

    void saveSession(const std::string& path) {
        if (!frames) { fail("save", "nothing to save yet"); return; }
        std::string s = "{\"product\":\"corista\",\"kind\":\"session\",\"format\":1,\"rate\":" + num(fs) + ",\"frames\":" + std::to_string(frames) +
                        ",\"channels\":" + std::to_string(input.size()) + ",\"bits\":" + std::to_string(bits) + ",\"source\":" + q(source) + ",\"takes\":{";
        bool first = true;
        for (const auto& t : takes()) {  // l'audio sta dentro la sessione: si riapre anche su un altro computer
            std::string data;
            if (!slurp(account::dir() + "/Takes/" + t.first, data)) { fail("save", "the audio of the take is missing"); return; }
            s += std::string(first ? "" : ",") + q(t.first) + ":\"" + b64(reinterpret_cast<const unsigned char*>(data.data()), data.size()) + "\"";
            first = false;
        }
        s += "},\"state\":" + q(core->saveState()) + "}";
        if (!spit(path, s)) { fail("save", "cannot write the session file"); return; }
        app("saved", "\"path\":" + q(path));
    }

    void openSession(const std::string& path) {
        std::string data, err;
        JsonValue v;
        if (!slurp(path, data) || !JsonValue::parse(data, v, err) || v.string("product") != "corista" || v.string("kind") != "session") {
            fail("open", "this is not a CORISTA session");
            return;
        }
        const double rate = v.number("rate", 0), len = v.number("frames", 0);
        if (rate < 8000 || rate > 384000 || len < 1 || len > kMaxMinutes * 60 * rate) { fail("open", "damaged session"); return; }
        const std::string dir = account::dir() + "/Takes";
        platform::makeDirs(dir);
        if (const JsonValue* tk = v.get("takes"))
            for (const auto& kv : tk->obj) {
                if (kv.first.empty() || kv.first.find_first_of("/\\") != std::string::npos || extOf(kv.first) != "wav") continue;
                if (!platform::isFile(dir + "/" + kv.first) && !spit(dir + "/" + kv.first, unb64(kv.second.str))) { fail("open", "cannot write the take"); return; }
            }
        setRate(rate);
        if (!core->loadState(v.string("state"))) { fail("open", "damaged session"); return; }
        Audio in;
        in.assign(size_t(std::clamp(int(v.number("channels", 1)), 1, 2)), std::vector<float>(size_t(len), 0.f));
        const auto t = takes();
        for (size_t k = t.size(); k-- > 0;) {
            WavData w;
            if (!readWav(dir + "/" + t[k].first, w, err)) continue;
            Audio a = w.ch;
            if (w.sampleRate != fs) a = resample(a, w.sampleRate, fs);
            const long long at = std::llround(t[k].second * fs);
            for (size_t c = 0; c < in.size(); ++c) {
                const auto& src = a[std::min(c, a.size() - 1)];
                for (size_t i = 0; i < src.size(); ++i) { const long long p = at + (long long)i; if (p >= 0 && p < (long long)len) in[c][size_t(p)] = src[i]; }
            }
        }
        source = v.string("source");
        bits = int(v.number("bits", 24));
        {
            std::lock_guard<std::mutex> g(procMx);
            input = std::move(in);
            frames = size_t(len);
            pos = 0;
            playing = loop = false;
        }
        opened(path, "session");
    }

    void exportWav(const std::string& path) {
        if (!frames) { fail("export", "nothing to export yet"); return; }
        if (!account::unlocked()) { fail("export", "enter your email first"); return; }
        if (!core->waitIdle(600)) { fail("export", "still working: try again"); return; }
        WavData w;
        w.sampleRate = fs;
        w.ch.assign(input.size(), std::vector<float>(frames, 0.f));
        float peak = 0;
        {
            std::lock_guard<std::mutex> g(procMx);
            const long long was = pos;
            const bool wasPlaying = playing, wasLoop = loop;
            const double active = core->param(pActive);
            core->setParamFromHost(pActive, 1);  // si esporta sempre la versione intonata
            core->reset();
            playing = true;
            loop = false;
            pos = -8 * kBlock;  // un po' di rincorsa: la sfumatura d'ingresso finisce prima dell'inizio
            float l[kBlock], r[kBlock];
            while (pos < (long long)frames) {
                const long long at = pos;
                const size_t keep = frames;
                frames = size_t(-1) >> 2;  // la fine la decide questo ciclo
                block(l, r, kBlock);
                frames = keep;
                for (int i = 0; i < kBlock; ++i) {
                    const long long p = at + i;
                    if (p < 0 || p >= (long long)frames) continue;
                    w.ch[0][size_t(p)] = l[i];
                    if (w.ch.size() > 1) w.ch[1][size_t(p)] = r[i];
                    peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])});
                }
            }
            core->setParamFromHost(pActive, active);
            core->reset();
            pos = was;
            playing = wasPlaying;
            loop = wasLoop;
        }
        std::string err;
        const int b = peak > 1.f || bits > 24 ? 32 : bits == 16 ? 16 : 24;
        if (!writeWav(path, w, b, err)) { fail("export", "cannot write the file"); return; }
        app("exported", "\"ok\":true,\"path\":" + q(path));
        say("{\"type\":\"exported\",\"ok\":true,\"path\":" + q(path) + "}");
    }

    void exportMidi(const std::string& path) {
        midiTo = path;
        midiGot.clear();
        core->handle("{\"type\":\"export\",\"kind\":\"midi\"}");  // l'esito arriva subito, da attach()
        midiTo.clear();
        if (midiGot.empty()) fail("export", "nothing to export yet");
    }

    void attach() {
        core->attachUi([this](const std::string& j) {
            if (!midiTo.empty() && j.rfind("{\"type\":\"exported\"", 0) == 0) {  // il MIDI del nucleo va dove ha chiesto l'utente
                JsonValue v;
                std::string err;
                if (!JsonValue::parse(j, v, err) || !v.boolean("ok", false)) return;
                std::error_code e;
                std::filesystem::copy_file(platform::fsPath(v.string("path")), platform::fsPath(midiTo), std::filesystem::copy_options::overwrite_existing, e);
                if (e) return;
                std::filesystem::remove(platform::fsPath(v.string("path")), e);
                midiGot = midiTo;
                app("exported", "\"ok\":true,\"path\":" + q(midiGot));
                say("{\"type\":\"exported\",\"ok\":true,\"path\":" + q(midiGot) + "}");
                return;
            }
            say(j);
        });
    }
};

void account_(const JsonValue& v, const std::string& id, std::vector<std::thread>& jobs, const std::string& tag) {
    if (v.string("cmd") == "account") {
        account::refresh();
        const account::Data a = account::load();
        const bool ok = account::validEmail(a.email);
        app("reply", "\"id\":" + id + ",\"data\":{\"email\":" + q(ok ? a.email : "") + ",\"valid\":" + (ok ? "true" : "false") + "}");
        return;
    }
    const std::string email = v.string("email"), lang = v.string("lang") == "it" ? "it" : "en";
    jobs.emplace_back([email, lang, id, tag] {  // la rete non ferma i comandi
        const account::Reply r = account::submit(email, tag, lang);
        app("reply", "\"id\":" + id + ",\"data\":" + (r == account::Reply::Ok ? "{\"ok\":true}" : r == account::Reply::InvalidEmail ? "{\"ok\":false,\"error\":\"invalid_email\"}" : "{\"ok\":true,\"offline\":true}"));
    });
}

}  // namespace

int main(int argc, char** argv) {
    Service s;
    for (int i = 1; i < argc; ++i) if (std::string(argv[i]) == "--null-output") s.nullOutput = true;
    std::ios::sync_with_stdio(false);
    s.core = std::make_unique<CoristaCore>("app");
    s.core->prepare(s.fs, kBlock, 2);
    s.startAudio();
    std::vector<std::thread> jobs;
    app("hello", "\"version\":" + q(s.core->versionTag()));

    std::string line;
    while (std::getline(std::cin, line)) {
        JsonValue v;
        std::string err;
        if (!JsonValue::parse(line, v, err) || v.type != JsonValue::Object) continue;
        const std::string cmd = v.string("cmd");
        if (cmd.empty()) {  // comando dell'interfaccia
            const std::string type = v.string("type");
            if (type == "ready") s.attach();
            else if (type == "capture") continue;  // nell'app non c'e' una DAW da catturare
            else if (type == "set" && v.string("id") == paramInfo(pLive).id) continue;  // LIVE solo nel plugin
            else s.core->handle(line);
            continue;
        }
        const std::string path = v.string("path");
        if (cmd == "open") {
            if (s.frames) fail("open", "this window already has a file");
            else if (extOf(path) == "corista") s.openSession(path);
            else s.openAudio(path);
            if (s.core->param(pLive) > 0.5) s.core->setParamFromHost(pLive, 0);
        } else if (cmd == "save") s.saveSession(path);
        else if (cmd == "export") { if (v.string("kind") == "midi") s.exportMidi(path); else s.exportWav(path); }
        else if (cmd == "play" || cmd == "seek" || cmd == "loop") {
            std::lock_guard<std::mutex> g(s.procMx);
            const long long len = (long long)s.frames;
            auto at = [&](double t) { return std::clamp((long long)std::llround(t * s.fs), 0LL, len); };
            if (cmd == "play") {
                const bool on = v.boolean("on", !s.playing);
                if (on && s.pos >= len) s.pos = 0;
                s.playing = on && len > 0;
            } else if (cmd == "seek") s.pos = at(v.number("t", 0));
            else {
                s.loop = v.boolean("on", false);
                s.loopA = at(v.number("a", 0));
                s.loopB = v.get("b") ? at(v.number("b", 0)) : len;
                if (s.loopB - s.loopA < (long long)(0.05 * s.fs)) { s.loopA = 0; s.loopB = len; }
            }
        } else if (cmd == "wait") {  // prove e script: aspetta che analisi e sintesi siano finite
            const bool ok = s.core->waitIdle(v.number("t", 600));
            app("idle", std::string("\"ok\":") + (ok ? "true" : "false"));
        } else if (cmd == "status") {
            std::lock_guard<std::mutex> g(s.procMx);
            app("status", "\"pos\":" + num(double(s.pos) / s.fs) + ",\"play\":" + (s.playing ? "true" : "false") + ",\"seconds\":" + num(double(s.frames) / s.fs));
        } else if (cmd == "account" || cmd == "setAccount") account_(v, std::to_string((long long)v.number("id", 0)), jobs, s.core->versionTag());
    }
    s.running.store(false);
    if (s.nullThread.joinable()) s.nullThread.join();
    s.out.reset();
    for (auto& j : jobs) j.join();
    s.core.reset();
    return 0;
}
