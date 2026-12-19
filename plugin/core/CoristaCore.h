// FCP CORISTA - nucleo del plugin, comune ad AU e VST3.
// Funziona in ogni DAW, anche senza ARA: con CAPTURE il plugin registra la voce mentre il progetto suona e la lega alla
// posizione sulla timeline; analisi, assistente e sintesi girano in un thread a parte; in riproduzione il thread audio
// legge il risultato gia' pronto nello stesso punto. Latenza zero. Fuori dalle riprese (o a trasporto fermo) l'ingresso
// passa com'e'. Se la parte e' stata spostata o messa in mute (ingresso muto) tace anche la versione intonata.
// Una ripresa puo' essere una voce (una nota per volta) o accordi: in quel caso ogni nota e' separata dalle altre.
// LIVE: l'ingresso passa subito dall'intonazione dal vivo (Live.h), anche a trasporto fermo; le riprese tacciono.
// Le riprese sono WAV float nella cartella del progetto della DAW (<progetto>/.../CORISTA/Takes, vedi ProjectDir.h), con
// un MIDI delle note in CORISTA/MIDI: chi riceve il progetto ha anche il lavoro di CORISTA. Finche' il progetto non e' salvato
// (o non si trova) vanno in <dati>/FCP CORISTA/Takes e si copiano nel progetto appena lo si trova. Note, scala e modifiche
// stanno nel progetto della DAW (stato del plugin).
// Interfaccia: comandi JSON in ingresso (handle), eventi JSON in uscita.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "corista/Corista.h"
#include "corista/Live.h"

namespace corista {

constexpr const char* kCoristaVersion = "1.1.0";
struct JsonValue;

struct Transport {
    bool valid = false, playing = false;
    double samplePos = 0;   // posizione sulla timeline (campioni)
    double bpm = 0;         // 0: sconosciuto
    double ppq = 0;         // posizione in quarti
    bool hasPpq = false;
    int sigNum = 0, sigDen = 0;  // metro (0: sconosciuto)
    double bar = 0;         // inizio della battuta corrente, in quarti
    bool hasBar = false, loop = false;
    double loopStart = 0, loopEnd = 0;  // in quarti
};

class CoristaCore {
public:
    static constexpr int kMaxCh = 2;

    explicit CoristaCore(const std::string& format);
    ~CoristaCore();

    // ---- lato host
    void prepare(double fs, int maxBlock, int channels);
    void reset();
    void process(const float* const* in, float* const* out, int nch, int n, const Transport& tp);
    int channels() const { return nch_; }
    double sampleRate() const { return fs_.load(); }
    void setHostBypass(bool on) { hostBypass_.store(on); }
    bool hostBypass() const { return hostBypass_.load(); }
    static bool channelsSupported(int n) { return n >= 1 && n <= kMaxCh; }
    int latency() const { return 0; }
    static int paramCount() { return kNumParams; }
    static int hostOrder(int k) { return k; }
    double param(int i) const { return i >= 0 && i < kNumParams ? vals_[i].load(std::memory_order_relaxed) : 0.0; }
    void setParamFromHost(int i, double v);

    std::string saveState() const;
    bool loadState(const std::string& json);

    std::function<void(int index, double value)> onParamFromUi;
    std::function<void(int index, bool begin)> onGesture;
    std::function<void()> onDirty;  // il progetto e' cambiato (la DAW deve salvarlo)

    // ---- cartella del progetto della DAW (riprese e MIDI)
    // REAPER col VST3: file del progetto e cartella di registrazione esatti (dal thread principale; file vuoto: non salvato)
    void setHostProject(const std::string& file, const std::string& recPath);
    void setProjectPoll(std::function<void()> f);  // ogni pochi secondi: il wrapper chiede alla DAW e risponde con setHostProject
    void setTrackName(const std::string& name);  // nome della traccia, se la DAW lo dice (nome del MIDI)
    std::string takeFile(const std::string& name) const;  // dove si trova il WAV di una ripresa ("" se manca)

    // ---- lato interfaccia
    void attachUi(std::function<void(const std::string&)> emit);
    void detachUi();
    void handle(const std::string& json);
    std::string versionTag() const;

    struct UiLink {
        std::mutex m;
        CoristaCore* core = nullptr;
    };
    std::shared_ptr<UiLink> uiLink() const { return link_; }

    // prove: aspetta che il lavoro in corso sia finito
    bool waitIdle(double seconds);

private:
    using AudioPtr = std::shared_ptr<const Audio>;
    struct Clip {
        int id = 0;
        std::string file;        // nome del WAV in Takes
        double start = 0;        // secondi sulla timeline
        double fs = 0;
        AudioPtr audio, out;
        Track track;
        std::shared_ptr<const Marks> marks;
        std::vector<Note> notes;
        bool haveNotes = false;  // note dal progetto: non si rifanno
        bool poly = false;       // accordi
        int want = -1;           // scelta a mano: -1 automatico, 0 una nota per volta (voce o strumento in inst), 1 accordi
        std::string inst;        // strumento ("" voce): estensione dell'analisi e centro della nota, vedi instrumentInfo
        struct Kept { int id; unsigned long long sig; std::shared_ptr<const Voice> v; };
        std::vector<Kept> kept;  // voci misurate, anche quelle di prima (per annulla)
        std::vector<Note> done;  // note e voci dell'ultima resa: si rifa' solo quello che cambia
        Voices doneV;
        bool ready = false, missing = false;
        unsigned gen = 1, rendered = 0;  // versione delle note e versione resa
        double len() const { return audio && !audio->empty() && fs > 0 ? double((*audio)[0].size()) / fs : 0; }
    };
    struct Playback {
        struct Seg { long long start, len; AudioPtr dry, wet; };
        std::vector<Seg> segs;   // la piu' recente per prima
    };
    struct Snapshot { std::map<int, std::vector<Note>> notes; Scale scale; int scaleIdx; };

    void emit(const std::string& json);
    void emitParams();
    void emitUi();
    void emitState();
    void emitClip(const Clip& c);
    void emitNotes(const Clip& c, const std::vector<int>* only = nullptr);
    void emitVoices(const Clip& c);
    static Voices voicesOf(const std::vector<Clip::Kept>& kept, const std::vector<Note>& notes);
    static bool updateVoices(const Audio& a, double fs, std::vector<Note>& notes, std::vector<Clip::Kept>& kept, bool refine, const std::function<bool(double)>& progress);
    void syncLive();                 // con dm_ preso
    void liveKey();
    void emitClips();
    void emitReport();
    void timerLoop();
    void workerLoop();
    void kick();
    void setFromUi(int i, double v);
    void drainCapture();
    void finishSegment();
    void addTake(Audio a, double start);
    void publish();                  // con dm_ preso
    void runAssist(const std::vector<std::pair<int, int>>* only);  // con dm_ preso
    void guessKey();                 // con dm_ preso
    void pushUndo();                 // con dm_ preso
    void restore(const Snapshot& s); // con dm_ preso
    Snapshot snapshot() const;       // con dm_ preso
    Clip* clip(int id);
    void exportFiles(const std::string& kind);
    std::string midiNow(size_t& count) const;  // con dm_ preso
    void pollProject(bool force);              // dal thread dell'orologio
    void useProject(const std::string& file, const std::string& dir, const std::string& daw, const std::string& how, bool force);
    void autoMidi();
    void emitProject();
    std::string takesHome() const;             // dove si scrivono le riprese nuove
    void dirty() { if (onDirty) onDirty(); }

    std::string format_;
    std::atomic<double> fs_{48000};
    int nch_ = 2;
    std::atomic<double> vals_[kNumParams];
    std::atomic<unsigned> hostGen_{0};
    std::atomic<bool> hostBypass_{false};

    // documento
    mutable std::mutex dm_;
    std::vector<Clip> clips_;
    int nextClip_ = 1, nextNote_ = 100000;
    Scale scale_;
    int scaleIdx_ = 0;
    bool autoKey_ = true;
    std::vector<KeyGuess> guesses_;
    std::string styleKey_ = "natural";
    Style style_;
    AssistReport report_;
    bool haveReport_ = false, speech_ = false;
    std::vector<Snapshot> undo_, redo_;
    std::string uiJson_;

    // thread di lavoro
    std::thread worker_;
    std::condition_variable cv_;
    std::atomic<bool> running_{true}, stop_{false};
    bool work_ = false;
    std::atomic<bool> busy_{false};
    std::atomic<double> progress_{0};

    // riproduzione (thread audio)
    std::mutex pm_;
    std::shared_ptr<const Playback> next_, trash_;
    bool hasNext_ = false;
    std::shared_ptr<const Playback> cur_, old_;
    int fade_ = 0, fadeLen_ = 1;
    double runPos_ = 0;
    bool wasPlaying_ = false;
    float wetG_ = 0, outG_ = 1;
    std::atomic<double> pos_{0}, bpm_{0}, beat0_{0};
    std::atomic<bool> playing_{false}, hasTransport_{false}, locked_{false}, hasBeat_{false};
    // ultimo trasporto letto, tutto insieme (contatore dispari: lo si sta scrivendo)
    struct Clock { double pos, at, bpm, ppq, bar, loopA, loopB; int num, den; bool play, beat, loop; };
    std::atomic<double> clockV_[12] = {};
    std::atomic<unsigned> clockSeq_{0};
    bool readClock(Clock& c) const;
    std::atomic<double> diffE_{0}, inE_{0}, pk_{0};
    // ascolto di una nota a trasporto fermo
    std::atomic<int> audReq_{0};
    int audSeen_ = 0;
    std::shared_ptr<const Audio> audNext_, audCur_;
    size_t audPos_ = 0;

    // cattura: ring dal thread audio all'orologio, con i segni di inizio e fine tratto
    static constexpr int kRing = 1 << 20, kMarks = 256;
    std::vector<float> ring_[2];
    struct Mark { unsigned long long at; double pos; bool on; };  // on: comincia un tratto; altrimenti finisce
    Mark marks_[kMarks];
    std::atomic<unsigned> markW_{0};
    unsigned markR_ = 0;
    std::atomic<unsigned long long> ringW_{0};
    unsigned long long ringR_ = 0;
    std::atomic<bool> armed_{false}, capDone_{false};
    bool inSeg_ = false;
    std::mutex cm_;
    Audio cap_;
    double capStart_ = 0;
    bool capOn_ = false;             // la timeline puo' cominciare prima dello zero
    std::atomic<double> capSecs_{0};
    std::string error_;

    // dal vivo
    LiveTuner live_;
    std::vector<float> liveBuf_[2];
    float liveG_ = 0;
    std::atomic<unsigned> liveKey_{0xFFF};
    std::atomic<double> liveTun_{0}, liveSung_{0}, liveTuned_{0}, liveMs_{0};
    bool keyKnown_ = false;          // tonalita' scelta o riconosciuta: prima, dal vivo, si va al semitono piu' vicino
    std::vector<Note> liveNotes_;    // cio' che si e' cantato dal vivo: serve a proporre la tonalita'
    double liveT_ = 0, liveNext_ = 6;

    // cartella del progetto
    mutable std::mutex prm_;
    std::string projDir_, projFile_, projDaw_, projHow_;  // trovata o scelta
    std::string projWhy_;                                   // come e' andata la ricerca (nello stato, per capire i casi difficili)
    std::string manualDir_;                               // scelta a mano (resta nel progetto)
    std::string lastDir_;                                 // l'ultima usata (dallo stato): li' si cercano le riprese
    std::vector<std::string> searchDirs_;                 // cartelle indicate con "Trova le riprese"
    bool hostApi_ = false;                                // la DAW dice dov'e' il progetto (REAPER, VST3)
    std::string hostFile_, hostRec_, track_, inst_, midiPath_;
    unsigned long long midiSig_ = 0;
    double projAt_ = 0, midiAt_ = 0, missAt_ = 0;
    std::atomic<bool> projNow_{false};
    std::function<void()> projectPoll_;  // sotto prm_

    std::mutex emitMx_;
    std::function<void(const std::string&)> emit_;
    std::atomic<bool> uiOpen_{false};
    unsigned hostGenSent_ = 0;
    std::thread timer_;
    std::shared_ptr<UiLink> link_;
    std::string import_;             // PCM float32 in arrivo dall'interfaccia (base64 gia' decodificato)
    int importCh_ = 1;
    double importFs_ = 48000, importAt_ = 0;
};

}  // namespace corista
