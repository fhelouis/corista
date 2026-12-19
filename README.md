# FCP CORISTA

FCP CORISTA, the pitch editor for voice and chords by Feliciano Chiriaco Plugins (AU / VST3, Mac; Windows and Linux VST3 Beta): notes on the timeline, an assistant that tunes to the scale and a LIVE mode for the microphone. C++ engine, web interface.

Part of **Feliciano Chiriaco Plugins (FCP)** · https://felicianochiriaco.it/software-corista.html · all FCP software: **FCP Factory** (https://felicianochiriaco.it/software-factory.html).

## License
GNU AGPL-3.0-only (see `LICENSE.txt`), with the additional terms of AGPL §7 (see `NOTICE.txt`): visible attribution to Feliciano Chiriaco; the names and logos FCP and FCP CORISTA are not licensed as trademarks.

## Notes
- This repository contains the source code only, published without the private development history.
- Private services (license server, download storage, tester lists) are not included; release scripts that use them are omitted.
- Third-party SDKs (Steinberg VST3 SDK, WebView2 and the others listed below) are not included: download them as described in the project notes.
- The project notes below are in Italian.

---


**Feliciano Chiriaco Plugins** · editor di intonazione per voce, strumenti e accordi, con un assistente che trova la
tonalità e intona da solo in base alla scala; poi ogni nota si ritocca a mano. Con **LIVE** intona il microfono dal vivo. Plugin AU e VST3 (macOS 11+, Apple Silicon e Intel), mono e
stereo, latenza zero. Licenza AGPL-3.0-only. Versione 1.1.0. VST3 anche per Windows (Beta) e Linux (Beta, solo LIVE: senza finestra).

## App autonoma

`app/` (Electron) + `tools/coristad.cpp`: lo stesso nucleo del plugin e la stessa interfaccia `ui/`, per lavorare sui file audio
senza DAW (una finestra per file, sessioni `.corista` con l'audio dentro, esporta WAV e MIDI). LIVE e CAPTURE solo nel plugin.

    make app-test     # il servizio, senza finestra
    Salva (Cmd+S), Salva con nome (Maiusc+Cmd+S) ed Esporta (WAV o MIDI) sono anche pulsanti in alto: su Windows e Linux il menu è nascosto
    make app          # app Mac universale in app/dist (Electron usato come Node)
    python3 -I app/scripts/icon.py   # icona

Windows e Linux: `tools/cross-build.sh`, poi in `app/` electron-builder `--win dir` (con `-c.win.signAndEditExecutable=false`) e
`--linux dir`, poi `installer/build-xplat.sh`. Prova con finestra (fuori dalla sandbox):
`CORISTA_SELFTEST=<cartella> CORISTA_SELFTEST_FILE=<file.wav>` davanti a Electron, da `app/`.

## Come si usa

1. Metti CORISTA **per primo** sulla traccia, premi **CAPTURE** e fai suonare la DAW sul pezzo da intonare.
   In alternativa trascina un file audio nella finestra.
2. Allo stop l'assistente trova la tonalità, sposta le note sulla scala e segnala quelle dubbie. Tonalità, stile
   (Natural, Modern, Hard) e manopole si cambiano quando vuoi; le note ritoccate a mano non vengono più toccate.
3. Ritocca quello che serve, poi ascolta nella DAW: CORISTA suona la versione intonata nello stesso punto della timeline.

| Gesto | Effetto |
|---|---|
| trascina una nota in alto o in basso | cambia nota, sui gradi della scala (Alt: libera) |
| Shift + trascina | sposta nel tempo |
| trascina un bordo | cambia inizio o fine |
| doppio clic | porta sul grado più vicino |
| doppio clic nel vuoto (accordi) | aggiunge una nota sfuggita al riconoscimento |
| clic nel vuoto o sul righello | mette il cursore: lì si incolla e da lì si ascolta |
| Cmd + A, con Shift · Esc | seleziona tutto, niente · deseleziona |
| frecce sinistra e destra (con Shift) | nota prima o dopo (allarga la selezione) |
| Cmd + C · X · V · D | copia · taglia · incolla al cursore · duplica subito dopo |
| Canc | toglie la nota; una nota cantata va in mute |
| frecce su e giù (Shift, Cmd) | un semitono (10 cent, un'ottava) |
| Alt + frecce sinistra e destra (con Shift) | sposta di 10 ms (di 1/16) |
| S · J · M · Q · R | dividi · unisci · mute · aggancia alla scala · torna all'originale |
| N · B · F · Z | prossima da controllare · originale o intonata · segui la DAW · zoom sulla selezione |
| Invio | ascolta la selezione, o dal cursore, a DAW ferma |
| spazio | play e stop della DAW |
| Cmd + più, meno, 0 · Cmd + rotella (con Alt) | zoom, mostra tutto · zoom nel tempo (in altezza) |
| Cmd + Z, con Shift | undo, redo |

Su Windows Ctrl al posto di Cmd. Le scorciatoie valgono quando la finestra di CORISTA ha la tastiera (basta un clic);
tutti gli altri tasti passano alla DAW. Le note si incollano solo dentro la ripresa da cui vengono.

## Timeline

Il cursore di lettura, le battute, il metro, i cambi di tempo e il loop sono quelli della DAW. I cambi di tempo si imparano
la prima volta che la DAW ci suona sopra con la finestra aperta, poi restano nel progetto. A DAW ferma la vista segue il
cursore solo se la DAW fa girare i plugin anche da ferma. Logic non lo fa: lì CORISTA si
allinea appena parte il play. CORISTA non può spostare il cursore della DAW.

## Strumenti

Contrabbasso e basso, violoncello, viola, violino, chitarra, fiati e ottoni. Si sposta solo il centro della nota: vibrato,
bending, slide, glissati e portamenti restano come suonati (deriva e vibrato a 1 nella sintesi). In automatico riconosce
il contrabbasso (fino al Si grave del 5 corde, 31 Hz) e il violino; gli altri si scelgono con **Strumento ▾** in basso.
Per ogni strumento: estensione propria dell'analisi (finestra di 2,3 periodi della nota più grave, almeno 16 campioni per
periodo sulla più acuta, ottava sotto penalizzata), note cercate su una mediana di 100 ms (il vibrato largo non le spezza),
attacchi delle corde pizzicate, pezzi in movimento uniti alla nota in cui arrivano, centro misurato sul tratto fermo più
lungo (banda larga quanto il vibrato). La voce resta identica a prima: stessa analisi, stesse note, stesso audio.
Prove: `make test` (`tests/strumenti_test.cpp`, sintetiche) e, sulle riprese vere, contrabbasso, violino, violoncello
pizzicato, fagotto e corde con bending stonati di 35 c: gesto uguale entro 1–3 c; basso elettrico di 3 minuti: 0,3 c.

## Accordi

CORISTA capisce da solo se la ripresa è una voce, uno strumento o un accordo; se sbaglia, **Voce / Strumento / Accordi** in
basso a sinistra lo corregge (il basso si guarda prima degli accordi: le sue armoniche forti sembrano un accordo). Negli accordi ogni nota si sposta da sola: si toglie la nota com'era e si rimette intonata, il resto non si tocca.
Su registrazioni vere il riconoscimento non è perfetto (F circa 0,86 sui campioni di prova): qualche nota va aggiunta o
tolta a mano. Sulle parti con molto riverbero o distorsione può restare un'ombra della nota originale.

## LIVE: dal vivo col microfono

Metti CORISTA per primo sulla traccia del microfono, attiva il monitor dell'ingresso nella DAW, scegli la tonalità e
accendi **LIVE**. Naturale, Moderno e Hard cambiano **Speed**, la rapidità con cui la voce arriva sulla nota: 0 ms è
l'effetto robotico. **Amount** dosa quanto corregge. CORISTA aggiunge 2-6 ms circa, che dichiara come latenza zero; il
resto dipende dal buffer della scheda audio (128 campioni o meno). LIVE è per una voce per volta, non per gli accordi.
Con LIVE acceso le riprese catturate tacciono.

## Cosa sapere

- Non usa ARA: l'audio va catturato una volta, al tempo reale della DAW. Se sposti il pezzo sulla timeline o cambi il
  tempo, va catturato di nuovo.
- Note, scala e modifiche stanno nel progetto della DAW. Le riprese (WAV) e un MIDI delle note aggiornato da solo vanno
  nella cartella `CORISTA` **dentro il progetto**, con le regole di ogni DAW (`plugin/core/ProjectDir.h`): REAPER nella
  cartella di registrazione (`Media/CORISTA`), Live in `Samples/Processed/CORISTA`, Logic in `Canzone.logicx/Media/CORISTA`,
  le altre accanto al file del progetto. Chi riceve la cartella del progetto ha anche il lavoro di CORISTA.
- Come si trova il progetto: REAPER col VST3 lo dice (API di REAPER, esatto); per le altre DAW CORISTA lo deduce dai file
  aperti dalla DAW, dal titolo della finestra e dai progetti recenti (reaper.ini, registro di Live). In basso si vede la
  cartella usata, con **Mostra** e **Cambia…** (scelta a mano, resta nel progetto). Progetto non ancora salvato: le riprese
  aspettano in `Takes` della cartella dati e passano nel progetto appena lo si salva. Se manca una ripresa,
  **Trova le riprese…** cerca dentro la cartella indicata.
- Export MIDI e WAV: in `CORISTA/MIDI` e `CORISTA/Export` del progetto (senza progetto: `Exports` della cartella dati).
- Su voci parlate o rap la tonalità è un'ipotesi, e CORISTA lo dice.

## Come funziona

- `engine/src/Pitch.cpp`: YIN con più candidati e Viterbi ogni 5 ms, divisione in note, tonalità (Krumhansl-Kessler).
- `engine/src/Instrument.cpp`: strumenti (estensione, note, centro della nota, riconoscimento di contrabbasso e violino).
- `engine/src/Assist.cpp`: Viterbi sui gradi della scala, rispettando le note bloccate.
- `engine/src/PolyDetect.cpp`: note degli accordi (NMF e una piccola rete). `engine/src/Poly.cpp`: separazione per armoniche.
- `engine/src/Live.cpp`: YIN causale e lettura a velocità variabile con salti di un periodo, per il microfono.
- `engine/src/Synth.cpp`: TD-PSOLA frazionaria con correzione dell'inviluppo, per tenere il timbro; dove non cambia
  nulla l'audio è copiato bit per bit.
- `plugin/core/CoristaCore`: cattura, riproduzione, undo, stato, export; analisi e sintesi in un thread a parte.
- `ui/`: interfaccia HTML (IT/EN). `ui/mock.js` è un motore finto per provarla nel browser.

## Compilare e provare

`make` (CLI) · `make test` (motore) · `make plugin-test` (DAW simulata) · `make project-test` (cartella del progetto) · `make plugins` (AU e VST3 universali) ·
`make au-test` (l'AU compilato) · `make keys-test` (i tasti) · `make install-plugins`

Per l'uscita: `make pkg` (i due .pkg) · `ZIG=.../zig zsh tools/cross-build.sh all` poi `zsh installer/build-xplat.sh` (Windows e
Linux) · `bash installer/controlla-pkg.sh` · `python3 -I docs/manuale/genera-html.py`, poi con Electron
`docs/manuale/screenshots.js` e `docs/manuale/genera-pdf.js` · `tools/sito-corista.py`, `tools/factory-corista.py`
(`--bozza <cartella>` per provarli su una copia). `make pkg` ed Electron vanno lanciati dal Terminale, non in sandbox.

## Cosa manca

- Provata il 12/12/2026 sul Mac la 0.3.0: Logic Pro 10.7.9 (AU), REAPER 7.47 (AU e VST3) e Ableton Live 12.4.17 (AU): cattura,
  battute, barra spaziatrice e scorciatoie. Loop provato in Logic e Live, cambi di tempo e di metro solo in REAPER. La 1.0.0
  ha superato le prove del motore, del plugin e `make au-test`; `auval` e le DAW sono da ripetere.
- Windows e Linux: compilati dal Mac (13/12/2026), mai provati su computer veri. Su Linux manca la finestra (resta solo LIVE).
- Ascolto su voci cantate vere e prova di LIVE col microfono.
- Strumenti (1.1.0): provati sul motore con riprese vere, non ancora nelle DAW né ascoltati da un musicista. Viola, chitarra
  elettrica distorta e fiati acuti senza riprese di prova.
