// FCP CORISTA - plugin VST3 (SDK Steinberg, licenza MIT), dal codice di FCP PRECISION. Un solo componente
// (processore + controller), stesso nucleo e stessa interfaccia dell'Audio Unit.
// Canali: mono o stereo, stesso formato in ingresso e in uscita.
// Mac e Windows: finestra HTML (WebEditor.mm, WebEditorWin.cpp). Linux: per ora i controlli generici della DAW.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#if defined(__APPLE__)
#include <dispatch/dispatch.h>
#include <pthread.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <mutex>
#include <thread>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivstchannelcontextinfo.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/common/pluginview.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include "../core/CoristaCore.h"
#include "../ui/WebEditor.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

// REAPER (v5.02+) da' le sue funzioni ai VST3 dal contesto dell'host (reaper_vst3_interfaces.h dell'SDK di REAPER):
// cosi' CORISTA sa esattamente dov'e' il progetto e dove REAPER registra l'audio.
class IReaperHostApplication : public FUnknown {
public:
    virtual void* PLUGIN_API getReaperApi(CStringA funcname) = 0;
    virtual void* PLUGIN_API getReaperParent(uint32 w) = 0;  // 1 traccia, 2 take, 3 progetto
    virtual void* PLUGIN_API reaperExtended(uint32 call, void* parm1, void* parm2, void* parm3) = 0;
    static const FUID iid;
};
DECLARE_CLASS_IID(IReaperHostApplication, 0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C)
DEF_CLASS_IID(IReaperHostApplication)
using corista::CoristaCore;

namespace {

// Identificativo unico del plugin (non cambiarlo: le DAW lo usano per ritrovare il plugin nei progetti)
const FUID kCoristaUid(0xE082DFD8, 0x302F41D7, 0x88A3A036, 0xB8E662AF);
constexpr ParamID kBypassTag = 1000;

std::u16string u16(const std::string& s) { return VST3::StringConvert::convert(s); }

// ---------- parametro con unita' reali; frequenze su scala logaritmica
class RealParam : public Parameter {
public:
    RealParam(ParamID tag, const corista::ParamInfo& pi) : pi_(pi) {
        std::u16string title = u16(pi.name), unit = u16(pi.unit);
        info.id = tag;
        std::memset(info.title, 0, sizeof info.title);
        std::memset(info.shortTitle, 0, sizeof info.shortTitle);
        std::memset(info.units, 0, sizeof info.units);
        std::memcpy(info.title, title.data(), std::min(title.size(), size_t(127)) * sizeof(char16));
        std::memcpy(info.shortTitle, title.data(), std::min(title.size(), size_t(127)) * sizeof(char16));
        std::memcpy(info.units, unit.data(), std::min(unit.size(), size_t(127)) * sizeof(char16));
        // a scelte con un nome per valore: Off/On, LOW CUT Follow/Fixed/Off (non i numeri interi come HARMONICS)
        info.stepCount = (pi.steps == 2 || pi.steps == 3) && pi.unit[0] == 0 ? pi.steps - 1 : 0;
        info.flags = ParameterInfo::kCanAutomate;
        info.unitId = kRootUnitId;
        info.defaultNormalizedValue = toNormalized(pi.def);
        setNormalized(info.defaultNormalizedValue);
        precision = 2;
    }
    ParamValue toPlain(ParamValue n) const override {
        n = std::min(1.0, std::max(0.0, n));
        if (info.stepCount >= 1) return pi_.min + std::round(n * info.stepCount) * (pi_.max - pi_.min) / info.stepCount;
        if (pi_.log) return pi_.min * std::pow(pi_.max / pi_.min, n);
        return pi_.min + n * (pi_.max - pi_.min);
    }
    ParamValue toNormalized(ParamValue v) const override {
        v = std::min(pi_.max, std::max(pi_.min, v));
        if (pi_.log) return std::log(v / pi_.min) / std::log(pi_.max / pi_.min);
        return (v - pi_.min) / (pi_.max - pi_.min);
    }
    void toString(ParamValue n, String128 out) const override {
        double v = toPlain(n);
        char b[64];
        if (info.stepCount >= 1) std::snprintf(b, sizeof b, "%s", corista::switchLabel(corista::paramIndex(pi_.id), int(std::lround(v))));
        else if (std::string(pi_.unit) == "Hz" && v >= 1000) std::snprintf(b, sizeof b, "%.2f k", v / 1000.0);
        else if (std::fabs(v) >= 100) std::snprintf(b, sizeof b, "%.0f", v);
        else std::snprintf(b, sizeof b, "%.2f", v);
        VST3::StringConvert::convert(std::string(b), out);
    }
    bool fromString(const TChar* s, ParamValue& n) const override {
        std::string t = VST3::StringConvert::convert(std::u16string(reinterpret_cast<const char16_t*>(s)));
        double mul = 1;
        for (char& c : t) if (c == ',') c = '.';
        if (info.stepCount >= 1) {
            const int i = corista::paramIndex(pi_.id);
            for (int k = 0; k <= info.stepCount; ++k)
                if (t == corista::switchLabel(i, k)) { n = toNormalized(pi_.min + k); return true; }
        }
        if (t.find('k') != std::string::npos) mul = 1000;
        char* end = nullptr;
        double v = std::strtod(t.c_str(), &end);
        if (end == t.c_str()) return false;
        n = toNormalized(v * mul);
        return true;
    }

private:
    corista::ParamInfo pi_;
};

// ---------- lavori da fare sul thread principale (gesti e valori che arrivano dall'interfaccia)
#if defined(_WIN32)
// finestra solo messaggi creata sul thread principale (initialize) e distrutta con l'ultima istanza
const UINT kMainTask = WM_APP + 42;
std::mutex gMainMx;
HWND gMainWnd = nullptr;
int gMainUsers = 0;
DWORD gMainThread = 0;
LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == kMainTask) {
        auto* f = reinterpret_cast<std::function<void()>*>(l);
        (*f)();
        delete f;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void mainInit() {
    std::lock_guard<std::mutex> g(gMainMx);
    if (gMainUsers++ > 0) return;
    gMainThread = GetCurrentThreadId();
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&mainProc, &mod);
    WNDCLASSEXW c = {};
    c.cbSize = sizeof c;
    c.lpfnWndProc = mainProc;
    c.hInstance = mod;
    c.lpszClassName = L"FCPCoristaMainVST3";
    RegisterClassExW(&c);
    gMainWnd = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, mod, nullptr);
}
void mainDone() {
    std::lock_guard<std::mutex> g(gMainMx);
    if (--gMainUsers > 0) return;
    if (gMainWnd) {
        MSG m;  // lavori rimasti in coda: si liberano senza eseguirli
        while (PeekMessageW(&m, gMainWnd, kMainTask, kMainTask, PM_REMOVE)) delete reinterpret_cast<std::function<void()>*>(m.lParam);
        DestroyWindow(gMainWnd);
    }
    gMainWnd = nullptr;
}
void runOnMain(std::function<void()> f) {
    if (GetCurrentThreadId() == gMainThread) { f(); return; }
    std::lock_guard<std::mutex> g(gMainMx);
    if (!gMainWnd) return;
    auto* job = new std::function<void()>(std::move(f));
    if (!PostMessageW(gMainWnd, kMainTask, 0, (LPARAM)job)) delete job;
}
#elif defined(__APPLE__)
void mainInit() {}
void mainDone() {}
void runOnMain(std::function<void()> f) {
    if (pthread_main_np()) { f(); return; }
    auto* job = new std::function<void()>(std::move(f));
    dispatch_async_f(dispatch_get_main_queue(), job, [](void* j) {
        auto* fn = static_cast<std::function<void()>*>(j);
        (*fn)();
        delete fn;
    });
}
#else
// Linux: senza finestra; un cambio da un altro thread si scarta
std::thread::id gMainId;
void mainInit() { gMainId = std::this_thread::get_id(); }
void mainDone() {}
void runOnMain(std::function<void()> f) { if (std::this_thread::get_id() == gMainId) f(); }
#endif

#if defined(__APPLE__)
const char* const kViewType = kPlatformTypeNSView;
#elif defined(_WIN32)
const char* const kViewType = kPlatformTypeHWND;
#else
const char* const kViewType = nullptr;
#endif

// ---------- finestra
class CoristaView : public CPluginView {
public:
    explicit CoristaView(CoristaCore* core) : core_(core) {
        ViewRect r(0, 0, int32(kCoristaEditorWidth), int32(kCoristaEditorHeight));
        setRect(r);
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return kViewType && type && std::strcmp(type, kViewType) == 0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override {
        if (isPlatformTypeSupported(type) != kResultTrue) return kResultFalse;
        view_ = coristaCreateEditor(core_, coristaUiDir(), rect.getWidth(), rect.getHeight());
        coristaAttachEditor(view_, parent);
        return CPluginView::attached(parent, type);
    }
    tresult PLUGIN_API removed() override {
        coristaReleaseEditor(view_);
        view_ = nullptr;
        return CPluginView::removed();
    }
    tresult PLUGIN_API onSize(ViewRect* r) override {
        if (r && view_) coristaResizeEditor(view_, r->getWidth(), r->getHeight());
        return CPluginView::onSize(r);
    }
    tresult PLUGIN_API canResize() override { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override {
        if (!r) return kInvalidArgument;
        if (r->getWidth() < 760) r->right = r->left + 760;
        if (r->getHeight() < 460) r->bottom = r->top + 460;
        return kResultTrue;
    }

private:
    CoristaCore* core_;
    void* view_ = nullptr;
};

// ---------- plugin
class CoristaVst : public SingleComponentEffect, public ChannelContext::IInfoListener {
public:
    OBJ_METHODS(CoristaVst, SingleComponentEffect)
    DEFINE_INTERFACES
        DEF_INTERFACE(ChannelContext::IInfoListener)
    END_DEFINE_INTERFACES(SingleComponentEffect)
    REFCOUNT_METHODS(SingleComponentEffect)

    // nome della traccia (Cubase, Studio One, REAPER...): da' il nome al MIDI di CORISTA nel progetto
    tresult PLUGIN_API setChannelContextInfos(IAttributeList* list) override {
        String128 name = {0};
        if (list && list->getString(ChannelContext::kChannelNameKey, name, sizeof name) == kResultTrue) core_.setTrackName(VST3::StringConvert::convert(name));
        return kResultTrue;
    }

    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new CoristaVst); }

    CoristaVst() : alive_(std::make_shared<std::atomic<bool>>(true)) {}
    ~CoristaVst() override { alive_->store(false); }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        tresult r = SingleComponentEffect::initialize(context);
        if (r != kResultOk) return r;
        mainInit();
        mainReady_ = true;
        // REAPER: file del progetto e cartella di registrazione, chiesti sul thread principale ogni pochi secondi
        if (FUnknownPtr<IReaperHostApplication> rh(context); rh) {
            reaper_ = rh;
            enumProjects_ = reinterpret_cast<void* (*)(int, char*, int)>(rh->getReaperApi("EnumProjects"));
            projectPath_ = reinterpret_cast<void (*)(void*, char*, int)>(rh->getReaperApi("GetProjectPathEx"));
            if (enumProjects_ && projectPath_) {
                core_.setHostProject("", "");
                auto alive = alive_;
                core_.setProjectPoll([this, alive] {
                    runOnMain([this, alive] {
                        if (!alive->load()) return;
                        void* proj = reaper_->getReaperParent(3);
                        char fn[4096] = {0}, rec[4096] = {0};
                        if (!proj) proj = enumProjects_(-1, nullptr, 0);
                        for (int i = 0; proj; ++i) {  // il file del progetto a cui appartiene questa istanza
                            char f[4096] = {0};
                            void* q = enumProjects_(i, f, sizeof f);
                            if (!q) break;
                            if (q == proj) { std::memcpy(fn, f, sizeof fn); break; }
                        }
                        if (proj && fn[0]) projectPath_(proj, rec, sizeof rec);
                        core_.setHostProject(fn, rec);
                    });
                });
            }
        }
        addAudioInput(STR16("Input"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
        for (int k = 0; k < CoristaCore::paramCount(); ++k) {  // ordine per Ableton Live / Push (banchi da 8), id del motore
            const int i = CoristaCore::hostOrder(k);
            parameters.addParameter(new RealParam(ParamID(i), corista::paramInfo(i)));
        }
        parameters.addParameter(STR16("Bypass"), nullptr, 1, 0, ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kBypassTag);

        auto alive = alive_;
        core_.onGesture = [this, alive](int i, bool begin) {
            runOnMain([this, alive, i, begin] {
                if (!alive->load()) return;
                if (begin) { if (editing_.insert(i).second) beginEdit(ParamID(i)); }
                else if (editing_.erase(i)) endEdit(ParamID(i));
            });
        };
        core_.onParamFromUi = [this, alive](int i, double v) {
            runOnMain([this, alive, i, v] {
                if (!alive->load()) return;
                Parameter* p = parameters.getParameter(ParamID(i));
                if (!p) return;
                const ParamValue n = p->toNormalized(v);
                setParamNormalized(ParamID(i), n);
                const bool inGesture = editing_.count(i) > 0;  // senza gesto (preset, memorie): inizio e fine qui
                if (!inGesture) beginEdit(ParamID(i));
                performEdit(ParamID(i), n);
                if (!inGesture) endEdit(ParamID(i));
            });
        };
        // una modifica alle note non e' un parametro: la DAW deve sapere che il progetto e' cambiato
        core_.onDirty = [this, alive] {
            runOnMain([this, alive] {
                if (!alive->load() || !componentHandler) return;
                FUnknownPtr<IComponentHandler2> h(componentHandler);
                if (h) h->setDirty(true);
            });
        };
        // posizione e tempo della timeline
        processContextRequirements.needProjectTimeMusic().needTempo().needTransportState().needTimeSignature().needBarPositionMusic().needCycleMusic();
        return kResultOk;
    }

    tresult PLUGIN_API terminate() override {
        alive_->store(false);
        core_.setProjectPoll(nullptr);
        core_.onParamFromUi = nullptr;
        core_.onGesture = nullptr;
        core_.onDirty = nullptr;
        if (mainReady_) { mainDone(); mainReady_ = false; }
        return SingleComponentEffect::terminate();
    }

    // stesso formato in ingresso e in uscita, mono o stereo
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in, int32 nIn, SpeakerArrangement* out, int32 nOut) override {
        if (nIn == 1 && nOut == 1 && in[0] == out[0] && CoristaCore::channelsSupported(SpeakerArr::getChannelCount(in[0])))
            return SingleComponentEffect::setBusArrangements(in, nIn, out, nOut);
        return kResultFalse;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 s) override { return s == kSample32 ? kResultTrue : kResultFalse; }
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        SpeakerArrangement a = SpeakerArr::kStereo;
        getBusArrangement(kOutput, 0, a);
        const int ch = std::max(1, SpeakerArr::getChannelCount(a));
        lastBlock_ = std::max(16, int(setup.maxSamplesPerBlock));
        core_.prepare(setup.sampleRate, lastBlock_, ch);
        return SingleComponentEffect::setupProcessing(setup);
    }
    tresult PLUGIN_API setActive(TBool state) override {
        if (state) {
            SpeakerArrangement a = SpeakerArr::kStereo;
            getBusArrangement(kOutput, 0, a);
            const int ch = std::max(1, SpeakerArr::getChannelCount(a));
            if (ch != core_.channels()) core_.prepare(core_.sampleRate(), lastBlock_, ch);
            core_.reset();
        }
        return SingleComponentEffect::setActive(state);
    }
    uint32 PLUGIN_API getLatencySamples() override { return uint32(core_.latency()); }
    uint32 PLUGIN_API getTailSamples() override { return uint32(core_.latency() + core_.sampleRate() * 0.02); }

    tresult PLUGIN_API process(ProcessData& d) override {
        if (IParameterChanges* pc = d.inputParameterChanges) {
            int32 n = pc->getParameterCount();
            for (int32 i = 0; i < n; ++i) {
                IParamValueQueue* q = pc->getParameterData(i);
                if (!q) continue;
                int32 pts = q->getPointCount();
                ParamValue v;
                int32 off;
                if (pts <= 0 || q->getPoint(pts - 1, off, v) != kResultTrue) continue;
                ParamID id = q->getParameterId();
                if (id == kBypassTag) { bypass_ = v >= 0.5; core_.setHostBypass(bypass_); }
                else if (id < ParamID(CoristaCore::paramCount())) {
                    if (Parameter* p = parameters.getParameter(id)) core_.setParamFromHost(int(id), p->toPlain(v));
                }
            }
        }
        if (d.numSamples <= 0 || d.numInputs < 1 || d.numOutputs < 1) return kResultOk;
        if (d.symbolicSampleSize != kSample32) return kResultFalse;
        AudioBusBuffers& in = d.inputs[0];
        AudioBusBuffers& out = d.outputs[0];
        const int nch = std::min(in.numChannels, out.numChannels);
        if (nch < 1 || nch > CoristaCore::kMaxCh) return kResultOk;
        if (nch != core_.channels()) {  // l'host ha cambiato i canali senza setupProcessing: si passa senza toccare
            for (int c = 0; c < nch; ++c)
                if (out.channelBuffers32[c] != in.channelBuffers32[c])
                    std::memmove(out.channelBuffers32[c], in.channelBuffers32[c], size_t(d.numSamples) * sizeof(float));
            return kResultOk;
        }
        lastBlock_ = std::max(lastBlock_, int(d.numSamples));
        corista::Transport tp;
        if (const ProcessContext* c = d.processContext) {
            tp.valid = true;
            tp.playing = (c->state & ProcessContext::kPlaying) != 0;
            tp.samplePos = double(c->projectTimeSamples);
            if (c->state & ProcessContext::kTempoValid) tp.bpm = c->tempo;
            if (c->state & ProcessContext::kProjectTimeMusicValid) { tp.ppq = c->projectTimeMusic; tp.hasPpq = true; }
            if ((c->state & ProcessContext::kTimeSigValid) && c->timeSigNumerator > 0 && c->timeSigDenominator > 0) { tp.sigNum = c->timeSigNumerator; tp.sigDen = c->timeSigDenominator; }
            if (c->state & ProcessContext::kBarPositionValid) { tp.bar = c->barPositionMusic; tp.hasBar = true; }
            if ((c->state & ProcessContext::kCycleActive) && (c->state & ProcessContext::kCycleValid)) { tp.loop = true; tp.loopStart = c->cycleStartMusic; tp.loopEnd = c->cycleEndMusic; }
        }
        core_.process(in.channelBuffers32, out.channelBuffers32, nch, d.numSamples, tp);
        out.silenceFlags = 0;
        return kResultOk;
    }

    tresult PLUGIN_API setState(IBStream* state) override {
        if (!state) return kInvalidArgument;
        std::string json;
        char buf[4096];
        int32 got = 0;
        while (state->read(buf, sizeof buf, &got) == kResultOk && got > 0) json.append(buf, size_t(got));
        if (!core_.loadState(json)) return kResultFalse;
        for (int i = 0; i < CoristaCore::paramCount(); ++i)
            if (Parameter* p = parameters.getParameter(ParamID(i))) setParamNormalized(ParamID(i), p->toNormalized(core_.param(i)));
        bypass_ = core_.hostBypass();
        setParamNormalized(kBypassTag, bypass_ ? 1 : 0);
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* state) override {
        if (!state) return kInvalidArgument;
        std::string json = core_.saveState();
        int32 wrote = 0;
        return state->write((void*)json.data(), int32(json.size()), &wrote) == kResultOk && wrote == int32(json.size()) ? kResultOk : kResultFalse;
    }

    IPlugView* PLUGIN_API createView(FIDString name) override {
        if (kViewType && name && std::strcmp(name, ViewType::kEditor) == 0) return new CoristaView(&core_);
        return nullptr;
    }

private:
    CoristaCore core_{"VST3"};
    std::shared_ptr<std::atomic<bool>> alive_;
    std::set<int> editing_;  // parametri con un gesto aperto (solo thread principale)
    bool bypass_ = false;
    bool mainReady_ = false;
    int lastBlock_ = 4096;
    IPtr<IReaperHostApplication> reaper_;
    void* (*enumProjects_)(int, char*, int) = nullptr;
    void (*projectPath_)(void*, char*, int) = nullptr;
};

}  // namespace

BEGIN_FACTORY_DEF("FCP Plugins", "https://felicianochiriaco.it", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(kCoristaUid), PClassInfo::kManyInstances, kVstAudioEffectClass, "FCP CORISTA",
           0, "Fx|Pitch Shift", "1.1.0", kVstVersionString, CoristaVst::create)
END_FACTORY
