// FCP CORISTA - motore: analisi della voce (altezza, note), tonalita', assistente di intonazione e sintesi.
// Tutto lavora fuori dal tempo reale su una ripresa intera ("clip"); il plugin riproduce il risultato gia' pronto.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only (vedi LICENSE.txt e NOTICE.txt)
#pragma once
#include <complex>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace corista {

// ---------------------------------------------------------------- parametri per la DAW (automazione)
enum ParamId { pActive, pOutput, pLive, pSpeed, pAmount, kNumParams };
struct ParamInfo {
    const char* id;
    const char* name;
    double min, max, def;
    const char* unit;
    int steps;
    bool log;
};
const ParamInfo& paramInfo(int i);
int paramIndex(const std::string& id);
const char* switchLabel(int i, int v);

// ---------------------------------------------------------------- analisi
// Altezza a passi di 5 ms. midi: 69 = 440 Hz; 0 dove la voce non ha un'altezza (consonanti, respiri, silenzio).
struct Track {
    double fs = 48000;
    int hop = 240;                // campioni
    std::vector<float> midi;
    std::vector<float> db;        // livello RMS (dBFS)
    std::vector<float> conf;      // 0..1
    size_t frames() const { return midi.size(); }
    double timeOf(size_t i) const { return double(i) * hop / fs; }
};

enum NoteFlag { fDoubt = 1, fChromatic = 2, fShort = 4, fKept = 8 };
struct Note {
    int id = 0;
    double s = 0, e = 0;          // inizio e fine nella ripresa (secondi)
    double os = 0, oe = 0;        // inizio e fine dopo le modifiche di tempo
    double center = 0;            // altezza cantata (midi, con decimali)
    // modifiche
    double target = 0;            // altezza voluta
    double drift = 1;             // quanto resta della deriva lenta (0..2)
    double vibrato = 1;           // quanto resta del vibrato e delle inflessioni veloci (0..2)
    double formant = 0;           // semitoni
    double gain = 0;              // dB
    double glide = 60;            // durata del passaggio verso la nota vicina (ms)
    bool mute = false;
    bool gone = false;            // tolta con Canc: muta e non si vede (annulla la riporta)
    bool copy = false;            // incollata: suona in os..oe l'audio di s..e, che resta anche al suo posto
    bool locked = false;          // toccata a mano: l'assistente non la cambia piu'
    int flags = 0;                // NoteFlag, scritti dall'assistente
    double conf = 1;              // sicurezza dell'assistente 0..1
    bool timeEdited() const { return os != s || oe != e; }
};

using Audio = std::vector<std::vector<float>>;  // 1 o 2 canali

Track analysePitch(const Audio& a, double fs, const std::function<bool(double)>& progress = {});
Track analysePitch(const Audio& a, double fs, const std::function<bool(double)>& progress, double fmin, double fmax);  // estensione in Hz
std::vector<Note> segment(const Track& t);
std::vector<Note> segmentCurve(const Track& t, const std::vector<float>& curve, bool plucked, void (*meas)(const Track&, Note&));
void measure(const Track& t, Note& n);  // center dai fotogrammi di s..e (target segue se non era stato spostato)

// ---------------------------------------------------------------- accordi
// Note suonate insieme (pianoforte, chitarra, cori): inizio, fine e altezza di ognuna.
std::vector<Note> segmentPoly(const Audio& a, double fs, const std::function<bool(double)>& progress = {});
// Una nota separata dalle altre: altezza e livello nel tempo, e l'ampiezza complessa di ogni sua armonica.
struct Voice {
    int id = 0;
    double s = 0, e = 0, center = 0;  // la nota per cui e' stata misurata
    double fs = 48000;
    int hop = 240;                    // campioni
    long at = 0;                      // primo fotogramma (at * hop = campione)
    std::vector<float> midi, db;
    std::vector<float> ratio;         // frequenza di ogni armonica rispetto alla fondamentale
    std::vector<std::vector<std::complex<float>>> z;  // [canale * armoniche + armonica][fotogramma]
    size_t frames() const { return midi.size(); }
    size_t partials() const { return ratio.size(); }
};
using Voices = std::vector<std::shared_ptr<const Voice>>;
// Firma della nota e di quelle che le suonano insieme: se cambia, la voce va rimisurata.
// Per misurare la copia i: le note della ripresa con lei al posto di quella da cui viene (ultima della lista).
std::vector<Note> copySource(const std::vector<Note>& notes, size_t i);
unsigned long long voiceSig(const std::vector<Note>& notes, size_t i);
// Altezza media di una voce fra due istanti (pesata col livello).
double voicePitch(const Voice& v, double s, double e);
// Misura le note "which" tenendo conto di tutte quelle che suonano insieme a loro.
std::vector<Voice> measureVoices(const Audio& a, double fs, const std::vector<Note>& notes, const std::vector<size_t>& which, const std::function<bool(double)>& progress = {});
// Altezza in uscita di una nota, sui fotogrammi della voce.
std::vector<float> voiceCurve(const Voice& v, const Note& n);
// Nota nuova messa a mano: cerca altezza, inizio e fine attorno al punto indicato (secondi, midi).
bool findNote(const Audio& a, double fs, double at, double midi, Note& out);
// Solo le note scelte, come suonano dopo le modifiche, nel tratto [from, to).
Audio soloNotes(const Audio& a, double fs, const Voices& v, const std::vector<Note>& notes, double from, double to);
// Audio con le note modificate. Con prev (resa precedente) e dirty si rifa' solo il tratto [from, to) in secondi.
Audio renderPoly(const Audio& a, double fs, const Voices& v, const std::vector<Note>& notes, const Audio* prev = nullptr, double from = 0, double to = 0);

// accordi o voce sola? In notes le note trovate se sono accordi.
bool looksPoly(const Audio& a, const Track& t, std::vector<Note>& notes, const std::function<bool(double)>& progress = {});

// ---------------------------------------------------------------- strumenti (Instrument.cpp)
// Contrabbasso, violoncello, viola, violino, chitarra, fiati...: l'analisi segue l'estensione dello strumento (fino al Si
// grave del basso a 5 corde, 31 Hz) e la correzione sposta solo il centro della nota. Vibrato, bending, glissati,
// portamenti e attacchi restano quelli suonati: si misura il centro come lo sente l'orecchio (media sui cicli del
// vibrato, il tratto fermo di un bending) e tutta la nota si sposta di quella differenza.
struct Instrument {
    const char* key;              // "" = voce (come prima)
    double fmin, fmax;            // estensione per l'analisi (Hz, con un po' di margine)
    bool plucked;                 // corde pizzicate o percosse: ogni attacco e' una nota
};
int instrumentCount();
const Instrument& instrumentInfo(int i);   // 0 = voce
int instrumentIndex(const std::string& key);
Track analyseFor(const Audio& a, double fs, const std::string& inst, const std::function<bool(double)>& progress = {});
std::vector<Note> segmentFor(const Track& t, const std::string& inst);
void measureInstrument(const Track& t, Note& n);
void measureFor(const Track& t, const std::string& inst, Note& n);
// Strumento probabile per una ripresa analizzata come voce: "bass" (sotto la voce), "violin" (sopra), "" (voce o non si sa)
std::string guessInstrument(const Audio& a, double fs, const Track& voice);
// Quanto si muove la nota fuori dal vibrato (semitoni): bending, glissato, portamento
double bendRange(const Track& t, const Note& n);

// ---------------------------------------------------------------- tonalita'
struct Scale {
    int root = 0;                 // 0 = Do
    unsigned mask = 0xFFF;        // bit k = grado a k semitoni dalla tonica
    double tuning = 0;            // scostamento del La in centesimi (0 = 440 Hz)
    bool has(int midi) const { return (mask >> (((midi - root) % 12 + 12) % 12)) & 1; }
};
struct ScaleInfo { const char* key; const char* name; unsigned mask; };
int scaleCount();
const ScaleInfo& scaleInfo(int i);
struct KeyGuess {
    int root = 0;
    int scale = 0;                // indice di scaleInfo
    double conf = 0;              // 0..1
    double tuning = 0;            // centesimi
    double hist[12] = {};         // peso di ogni nota, massimo 1
};
std::vector<KeyGuess> detectKey(const std::vector<Note>& notes, int maxGuesses = 3);

// ---------------------------------------------------------------- assistente
struct Style {
    double strength = 0.8;        // quanto avvicinare la nota al centro (0..1)
    double drift = 0.6;
    double vibrato = 1.0;
    double glide = 70;            // ms
    double tolerance = 10;        // centesimi: sotto, la nota resta com'e'
    double level = 0;             // quanto pareggiare il volume delle note (0..1), solo alzando
    double timing = 0;            // quanto avvicinare l'inizio alla griglia (0..1)
};
Style stylePreset(const std::string& key);  // "natural", "modern", "hard"
struct Grid { double beat = 0, offset = 0; int div = 4; };  // durata del quarto (s), primo battito (s nella ripresa), divisioni
struct AssistReport { int total = 0, moved = 0, kept = 0, doubt = 0, chromatic = 0, locked = 0; double before = 0, after = 0; };
AssistReport assist(const Track& t, std::vector<Note>& notes, const Scale& sc, const Style& st, const Grid& g = {});
// strumenti: come assist, ma vibrato e deriva restano interi e le note con bending o glissati vanno controllate
AssistReport assistFor(const Track& t, std::vector<Note>& notes, const Scale& sc, const Style& st, const std::string& inst, const Grid& g = {});
// accordi: ogni nota per conto suo, senza mai portarne due sulla stessa altezza
AssistReport assistPoly(const Voices& v, std::vector<Note>& notes, const Scale& sc, const Style& st, const Grid& g = {});

// ---------------------------------------------------------------- sintesi
// Riferimenti di periodo (uno per ogni periodo della voce): si calcolano una volta per ripresa.
struct Marks { std::vector<double> pos; std::vector<double> per; std::vector<char> voiced; };
Marks findMarks(const Audio& a, const Track& t);
// Audio modificato, lungo quanto l'originale. Dove nulla cambia i campioni sono quelli originali.
Audio render(const Audio& a, const Track& t, const Marks& m, const std::vector<Note>& notes);
// Curva d'uscita (midi) sui fotogrammi della ripresa, prima delle modifiche di tempo: la stessa che segue la sintesi.
std::vector<float> outputCurve(const Track& t, const std::vector<Note>& notes);

// Nota della ripresa coperta da una copia incollata sopra (voce): non si sente e non si mostra.
bool covered(const std::vector<Note>& notes, const Note& n);
// Altezza in uscita di una copia, sui fotogrammi da size_t(s / passo) in poi.
std::vector<float> copyCurve(const Track& t, const std::vector<Note>& notes, const Note& n);

// cambio di frequenza di campionamento (seno cardinale a 16 punti, con passabasso quando si scende)
Audio resample(const Audio& a, double from, double to);
// voce piu' parlata che cantata (rap, parlato): note brevi e tonalita' incerta
bool speechLike(const std::vector<Note>& notes, const std::vector<KeyGuess>& k);

// note -> file MIDI (tempo in bpm)
std::string midiFile(const std::vector<Note>& notes, double offset, double bpm);

}  // namespace corista
