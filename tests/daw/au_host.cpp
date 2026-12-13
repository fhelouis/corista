// FCP CORISTA - carica il .component compilato come fa una DAW: formati, trasporto, cattura, riproduzione, stato.
// Uso: au_host "build/plugins/FCP CORISTA.component". Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include "corista/Corista.h"
// I metodi si prendono dalla tabella del plugin, senza il registro dei componenti di macOS (che nelle prove isolate non
// risponde): auval e le DAW provano anche quello.
struct Au {
    AudioComponentPlugInInterface* i;
    template <class F> F m(SInt16 s) { return reinterpret_cast<F>(i->Lookup(s)); }
    OSStatus set(AudioUnitPropertyID id, AudioUnitScope s, const void* d, UInt32 n) { return m<AudioUnitSetPropertyProc>(kAudioUnitSetPropertySelect)(i, id, s, 0, d, n); }
    OSStatus get(AudioUnitPropertyID id, AudioUnitScope s, void* d, UInt32* n) { return m<AudioUnitGetPropertyProc>(kAudioUnitGetPropertySelect)(i, id, s, 0, d, n); }
    OSStatus init() { return m<AudioUnitInitializeProc>(kAudioUnitInitializeSelect)(i); }
    OSStatus render(AudioUnitRenderActionFlags* f, const AudioTimeStamp* t, UInt32 n, AudioBufferList* b) { return m<AudioUnitRenderProc>(kAudioUnitRenderSelect)(i, f, t, 0, n, b); }
    void close() { m<AudioUnitUninitializeProc>(kAudioUnitUninitializeSelect)(i); i->Close(i); }
};
static int bad = 0;
static void ok(bool c, const char* w, double v = 0) { std::printf("%s  %-60s %.5g\n", c ? "ok  " : "FAIL", w, v); if (!c) ++bad; }
static double gPos = 0; static bool gPlay = false;
static std::vector<float> gV;
static const long gOrg = 48000;
static OSStatus transport(void*, Boolean* p, Boolean* ch, Float64* s, Boolean* cy, Float64* a, Float64* b) { if (p) *p = gPlay; if (ch) *ch = false; if (s) *s = gPos; if (cy) *cy = false; if (a) *a = 0; if (b) *b = 0; return noErr; }
static OSStatus beat(void*, Float64* b, Float64* t) { if (b) *b = gPos / 24000; if (t) *t = 120; return noErr; }
static OSStatus input(void*, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 n, AudioBufferList* io) {
    for (UInt32 c = 0; c < io->mNumberBuffers; ++c) for (UInt32 i = 0; i < n; ++i) { const long q = long(gPos) + long(i) - gOrg; ((float*)io->mBuffers[c].mData)[i] = q >= 0 && q < long(gV.size()) ? gV[size_t(q)] : 0.f; }
    return noErr;
}
static std::vector<float> run(Au& u, long a, long b, bool play) {
    std::vector<float> out, l(512), r(512);
    gPlay = play;
    for (long p = a; p + 512 <= b; p += 512) {
        gPos = double(p);
        struct { AudioBufferList l; AudioBuffer x; } bl;
        bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, 2048, l.data()}; bl.l.mBuffers[1] = {1, 2048, r.data()};
        AudioUnitRenderActionFlags f = 0; AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid; ts.mSampleTime = double(p);
        if (u.render(&f, &ts, 512, &bl.l)) { ok(false, "render"); break; }
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}
static double pitch(const std::vector<float>& y, double a, double b) { const corista::Track t = corista::analysePitch({y}, 48000); double s = 0; int n = 0; for (size_t f = 0; f < t.frames(); ++f) if (t.timeOf(f) > a && t.timeOf(f) < b && t.midi[f] > 0) s += t.midi[f], ++n; return n ? s / n : 0; }
int main(int, char** v) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string dir = (std::filesystem::temp_directory_path() / "fcp-corista-au").string();
    std::filesystem::remove_all(dir); std::filesystem::create_directories(dir);
    setenv("FCP_CORISTA_DIR", dir.c_str(), 1); setenv("FCP_REGISTER_URL", "http://127.0.0.1:9/", 1);  // nessun invio vero
    std::ofstream(dir + "/account.json") << "{\"email\":\"prova@example.com\",\"device\":\"prova000\",\"registered\":true}";
    double ph = 0; gV.resize(96000);
    for (size_t i = 0; i < gV.size(); ++i) { const double f = 440 * std::pow(2, ((i < 48000 ? 60.35 : 64.3) - 69) / 12); ph += f / 48000; double s = 0; for (int h = 1; h < 20; ++h) s += std::cos(2 * M_PI * h * ph) / h; gV[i] = float(0.1 * s * std::min(1.0, std::min(double(i), double(gV.size() - i)) / 960)); }
    void* h = dlopen((std::string(v[1]) + "/Contents/MacOS/FCP CORISTA").c_str(), RTLD_NOW);
    ok(h, "bundle caricato"); if (!h) { std::puts(dlerror()); return 1; }
    auto fac = (AudioComponentFactoryFunction)dlsym(h, "CoristaAUFactory"); ok(fac, "funzione di fabbrica"); if (!fac) return 1;
    AudioComponentDescription d = {'aufx', 'Cori', 'Fcpl', 0, 0};
    Au u{(AudioComponentPlugInInterface*)fac(&d)}; ok(u.i && u.i->Open(u.i, nullptr) == noErr, "istanza"); if (!u.i) return 1;
    UInt32 one = 3; AudioStreamBasicDescription f = {48000, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, one, 32, 0};
    ok(u.set(kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, &f, sizeof f) != noErr, "tre canali rifiutati");
    f.mChannelsPerFrame = 2;
    for (auto s : {kAudioUnitScope_Input, kAudioUnitScope_Output}) ok(u.set(kAudioUnitProperty_StreamFormat, s, &f, sizeof f) == noErr, "stereo 48 kHz");
    HostCallbackInfo hc = {}; hc.beatAndTempoProc = beat; hc.transportStateProc = transport;
    ok(u.set(kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, &hc, sizeof hc) == noErr, "trasporto della DAW");
    AURenderCallbackStruct in = {input, nullptr}; u.set(kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, &in, sizeof in);
    ok(u.init() == noErr, "avvio");
    Float64 lat = 1; UInt32 sz = sizeof lat; u.get(kAudioUnitProperty_Latency, kAudioUnitScope_Global, &lat, &sz); ok(lat == 0, "latenza zero", lat);
    AudioUnitCocoaViewInfo vi; sz = sizeof vi; const OSStatus vs = u.get(kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, &vi, &sz);
    std::printf("      finestra: %s\n", vs == noErr ? "dichiarata" : "non trovata fuori dalla DAW");
    // il pulsante CAPTURE passa dal nucleo: qui si usa il comando di prova FCP_CORISTA_ARM letto alla creazione
    run(u, gOrg - 9600, gOrg + 115200, true); run(u, gOrg + 115200, gOrg + 120000, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(1800));
    run(u, 0, 9600, false);
    std::vector<float> y = run(u, gOrg, gOrg + 96000, true);
    ok(std::fabs(pitch(y, .3, .9) - 60.07) < 0.05, "catturata e intonata: prima nota (Do4)", pitch(y, .3, .9));
    ok(std::fabs(pitch(y, 1.2, 1.8) - 64.06) < 0.05, "seconda nota (Mi4)", pitch(y, 1.2, 1.8));
    CFPropertyListRef pl = nullptr; sz = sizeof pl; ok(u.get(kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, &pl, &sz) == noErr && pl, "stato salvato");
    u.close();
    unsetenv("FCP_CORISTA_ARM");
    Au w{(AudioComponentPlugInInterface*)fac(&d)}; w.i->Open(w.i, nullptr);
    for (auto s : {kAudioUnitScope_Input, kAudioUnitScope_Output}) w.set(kAudioUnitProperty_StreamFormat, s, &f, sizeof f);
    w.set(kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, &hc, sizeof hc); w.set(kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, &in, sizeof in);
    ok(w.set(kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, &pl, sizeof pl) == noErr, "stato riletto in un'istanza nuova");
    w.init(); std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    run(w, 0, 9600, false); y = run(w, gOrg, gOrg + 96000, true);
    ok(std::fabs(pitch(y, .3, .9) - 60.07) < 0.05, "progetto riaperto: ancora intonata", pitch(y, .3, .9));
    w.close(); CFRelease(pl);
    std::filesystem::remove_all(dir);
    std::printf(bad ? "%d PROVE FALLITE\n" : "Tutte le prove superate\n", bad); return bad ? 1 : 0;
}
