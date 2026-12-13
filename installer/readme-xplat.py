#!/usr/bin/env python3
# FCP CORISTA - README (EN) e LEGGIMI (IT) per il setup Windows e l'archivio Linux, come PRECISION/installer/readme-xplat.py.
# Ogni installer contiene README, LEGGIMI e l'installer di FCP Factory (regola dell'ecosistema FCP).
#   python3 -I installer/readme-xplat.py   ->  installer/win/*.txt (a capo di Windows) e installer/linux/*.txt
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
import os

HERE = os.path.dirname(os.path.abspath(__file__))

ABOUT_EN = """FCP CORISTA is a pitch editor for voice, instruments and chords. CAPTURE records the part from
your DAW, the assistant finds the key and tunes the notes on the scale, then you retouch every note
by hand: pitch, timing, vibrato, drift. LIVE tunes the microphone while you sing, from natural to
the hard effect. Mono and stereo. Everything happens on your computer.
There is also a standalone CORISTA app, to work on audio files without a DAW: open a WAV, MP3 or
FLAC (one window per file, as many as you like), retouch, export WAV or MIDI, save the session
(.corista). LIVE and CAPTURE are only in the plug-in.
"""
ABOUT_IT = """FCP CORISTA e' un editor di intonazione per voce, strumenti e accordi. Con CAPTURE registra la
parte dalla DAW, l'assistente trova la tonalita' e intona le note sulla scala, poi ogni nota si
ritocca a mano: altezza, tempo, vibrato, oscillazione. Con LIVE intona il microfono mentre canti,
dal naturale all'effetto "hard". Mono e stereo. Tutto avviene nel tuo computer.
C'e' anche l'app CORISTA autonoma, per lavorare sui file audio senza DAW: apri un WAV, MP3 o FLAC
(una finestra per file, quante vuoi), ritocchi, esporti in WAV o MIDI, salvi la sessione (.corista).
LIVE e CAPTURE ci sono solo nel plugin.
"""

INSTALL_EN = {
    'win': """INSTALL
Run the setup and follow the steps. It installs the CORISTA app (Start menu and desktop) and the
VST3 plug-in in
C:\\Program Files\\Common Files\\VST3, the shared folder that every DAW scans
(Ableton Live, REAPER, Cubase, Studio One, FL Studio, Bitwig...). Then rescan the plug-ins.
At the end the setup offers to install FCP Factory too: the free app to download and update all
FCP software, manuals, patches and tutorials. Its installer (FCP-Factory-win-setup.exe) also stays
in C:\\Program Files\\FCP CORISTA, next to this file, so you can install it later.
The setup is not signed (Beta). If Windows says "Windows protected your PC":
click "More info" > "Run anyway".
The Windows version is a BETA: it was built on a Mac and has never been tried on a real Windows PC.
The CORISTA window uses the web component of Windows 10 and 11 (WebView2), already present on
most computers. Without the window you cannot capture or edit notes: if it stays empty, update
Windows. In the shortcuts, Ctrl replaces Cmd.
To remove CORISTA: Settings > Apps > FCP CORISTA > Uninstall.
""",
    'linux': """INSTALL
Extract this archive (double click, or in a terminal:  tar xzf <archive>.tar.gz ), then in the
extracted folder run:  ./install.sh
It installs the CORISTA app (in ~/.local/share/fcp-corista, with a menu entry) and copies the
VST3 plug-in in ~/.vst3 (the folder REAPER, Bitwig, Ardour and the other DAWs scan).
Nothing is written outside your home folder. To remove it:  ./install.sh --uninstall
IMPORTANT: the Linux version is a BETA, never tried on a real Linux system. The app has the full
note editor. The plug-in has no CORISTA window yet: in the DAW there is NO note editor and NO
CAPTURE, only LIVE (microphone tuning) with the controls of your DAW (Live, Speed, Amount, Output,
Active). To edit notes on Linux, export the part from the DAW and open it in the app.
YOUR EMAIL ON LINUX: the app asks for it. The plug-in has no window to type it, so it takes the email you gave to
FCP Factory (or to FCP PRECISION). Start FCP Factory once and enter your email: in the same
folder there is FCP-Factory-linux-x86_64.AppImage (right click > Properties > Permissions >
"Allow executing as program", or  chmod +x FCP-Factory-*.AppImage ). Without an email the
plug-in lets the audio pass unchanged. On some distributions libfuse2 is needed
(Ubuntu/Debian: sudo apt install libfuse2).
""",
}

INSTALL_IT = {
    'win': """INSTALLAZIONE
Avvia il setup e segui i passi. Installa l'app CORISTA (menu Start e desktop) e il plugin VST3 in
C:\\Program Files\\Common Files\\VST3, la cartella comune che tutte le DAW controllano
(Ableton Live, REAPER, Cubase, Studio One, FL Studio, Bitwig...). Poi fai ripetere la ricerca dei plugin.
Alla fine il setup propone di installare anche FCP Factory: l'app gratuita per scaricare e aggiornare
tutti i software FCP, i manuali, le patch e i tutorial. Il suo installer (FCP-Factory-win-setup.exe)
resta anche in C:\\Program Files\\FCP CORISTA, accanto a questo file, per installarlo piu' tardi.
Il setup non e' firmato (Beta). Se Windows dice "PC protetto da Windows":
clic su "Ulteriori informazioni" > "Esegui comunque".
La versione Windows e' una BETA: e' compilata da un Mac e non e' mai stata provata su un PC vero.
La finestra di CORISTA usa il componente web di Windows 10 e 11 (WebView2), gia' presente sulla
maggior parte dei computer. Senza finestra non si possono catturare ne' ritoccare le note: se resta
vuota, aggiorna Windows. Nelle scorciatoie Ctrl al posto di Cmd.
Per togliere CORISTA: Impostazioni > App > FCP CORISTA > Disinstalla.
""",
    'linux': """INSTALLAZIONE
Estrai l'archivio (doppio clic, oppure nel terminale:  tar xzf <archivio>.tar.gz ), poi nella
cartella estratta lancia:  ./install.sh
Installa l'app CORISTA (in ~/.local/share/fcp-corista, con la voce nel menu) e copia il plugin
VST3 in ~/.vst3 (la cartella che REAPER, Bitwig, Ardour e le altre DAW controllano).
Non scrive niente fuori dalla tua cartella home. Per toglierlo:  ./install.sh --uninstall
IMPORTANTE: la versione Linux e' una BETA, mai provata su un Linux vero. L'app ha l'editor delle
note completo. Il plugin non ha ancora la finestra di CORISTA: nella DAW NON c'e' l'editor delle
note e NON c'e' CAPTURE, solo LIVE (intonazione del microfono) con i controlli della DAW (Live,
Speed, Amount, Output, Active). Per ritoccare le note su Linux, esporta la parte dalla DAW e aprila
nell'app.
LA TUA EMAIL SU LINUX: l'app la chiede. Il plugin non ha una finestra per scriverla, quindi usa l'email che hai dato
a FCP Factory (o a FCP PRECISION). Avvia una volta FCP Factory e inserisci l'email: nella stessa
cartella c'e' FCP-Factory-linux-x86_64.AppImage (clic destro > Proprieta' > Permessi >
"Consenti l'esecuzione come programma", oppure  chmod +x FCP-Factory-*.AppImage ). Senza email
il plugin lascia passare l'audio senza toccarlo. Su alcune distribuzioni serve libfuse2
(Ubuntu/Debian: sudo apt install libfuse2).
""",
}

LEGAL_EN = """LICENSE
FCP CORISTA is free and open source software, released under the GNU Affero General Public
License version 3 (AGPL-3.0-only). Full text: LICENSE.txt inside the plug-in (Contents/Resources)
and at https://www.gnu.org/licenses/agpl-3.0.html.
You may use it for any purpose, also for commercial releases, without time limits and without
blocked features. If you modify it and distribute it (or offer it over a network), you must
release your changes under the same license and keep the credits to Feliciano Chiriaco Plugins.
Donations are voluntary (10 €, every FCP software 30 €, to the association MID SIDE APS) and
unlock nothing: they support the development and hide the support window.
Third-party components keep their own licenses (texts inside the plug-in, Contents/Resources):
VST3 SDK by Steinberg (MIT), WebView2 SDK by Microsoft (BSD-3, Windows only); in the app,
Electron (MIT) with Chromium, and miniaudio (MIT-0, Windows and Linux).
The software is provided "as is", without warranty of any kind.

YOUR EMAIL AND YOUR DATA
Who: Feliciano Chiriaco (Feliciano Chiriaco Plugins, felicianochiriaco.it) is responsible
for these data. Contact: felicianochiriaco[at]gmail.com
What: at the first start the plug-in asks for your email. With it it sends: the email, a random
code of this computer (not linked to the hardware), the version and the operating system.
Nothing else: your audio never leaves your computer. The captured takes are WAV files in the
FCP CORISTA data folder: copy them too if you move a project to another computer.
Why: to know who uses the software, to recognise supporters (donations) and to send you
news about new versions (mailing list).
Where: in a private Google spreadsheet of Feliciano Chiriaco (Google acts as provider).
Your email is never sold or given to third parties.
Mailing list: you can unsubscribe at any time with the link at the bottom of every email.
Your rights: you can ask to see, correct or delete your data by writing to the contact
above. Without internet the software works anyway and sends the email later.

(c) 2026 Feliciano Chiriaco Plugins · https://felicianochiriaco.it/software-corista.html
"""
LEGAL_IT = """LICENZA
FCP CORISTA e' software libero e open source, distribuito con la GNU Affero General Public
License versione 3 (AGPL-3.0-only). Testo completo: LICENSE.txt dentro il plugin
(Contents/Resources) e https://www.gnu.org/licenses/agpl-3.0.html.
Puoi usarlo per qualsiasi scopo, anche per uscite commerciali, senza limiti di tempo e senza
funzioni bloccate. Se lo modifichi e lo distribuisci (o lo offri in rete), devi rilasciare le
modifiche con la stessa licenza e mantenere i crediti a Feliciano Chiriaco Plugins.
Le donazioni sono libere (10 €, tutti i software FCP 30 €, all'associazione MID SIDE APS) e non
sbloccano niente: sostengono lo sviluppo e nascondono la finestra di sostegno.
I componenti di terzi mantengono le loro licenze (testi dentro il plugin, Contents/Resources):
VST3 SDK di Steinberg (MIT), WebView2 SDK di Microsoft (BSD-3, solo Windows); nell'app,
Electron (MIT) con Chromium, e miniaudio (MIT-0, Windows e Linux).
Il software e' fornito "cosi' com'e'", senza garanzie di alcun tipo.

LA TUA EMAIL E I TUOI DATI
Chi: Feliciano Chiriaco (Feliciano Chiriaco Plugins, felicianochiriaco.it) e' il titolare
di questi dati. Contatto: felicianochiriaco[at]gmail.com
Cosa: al primo avvio il plugin chiede la tua email. Con essa invia: l'email, un codice casuale
di questo computer (non legato all'hardware), la versione e il sistema operativo.
Nient'altro: il tuo audio non lascia mai il computer. Le riprese catturate sono WAV nella cartella
dati di FCP CORISTA: se sposti il progetto su un altro computer, copia anche quelle.
Perche': per sapere chi usa il software, riconoscere chi sostiene (donazioni) e mandarti
le novita' sulle nuove versioni (mailing list).
Dove: in un foglio Google privato di Feliciano Chiriaco (Google come fornitore).
La tua email non viene mai venduta ne' data a terzi.
Mailing list: puoi disiscriverti in ogni momento con il link in fondo a ogni email.
I tuoi diritti: puoi chiedere di vedere, correggere o cancellare i tuoi dati scrivendo al
contatto qui sopra. Senza internet il software funziona lo stesso e invia l'email piu' tardi.

(c) 2026 Feliciano Chiriaco Plugins · https://felicianochiriaco.it/software-corista.html
"""

for plat in ('win', 'linux'):
    d = os.path.join(HERE, plat)
    os.makedirs(d, exist_ok=True)
    nl = '\r\n' if plat == 'win' else '\n'
    for name, title, about, inst, legal in (
            ('README - License and privacy.txt', 'FCP CORISTA 1.0 · License and privacy', ABOUT_EN, INSTALL_EN[plat], LEGAL_EN),
            ('LEGGIMI - Licenza e privacy.txt', 'FCP CORISTA 1.0 · Licenza e privacy', ABOUT_IT, INSTALL_IT[plat], LEGAL_IT)):
        text = title + '\n' + '=' * len(title) + '\n\n' + about + '\n' + inst + '\n' + legal
        with open(os.path.join(d, name), 'w', encoding='utf-8', newline='') as f:
            if plat == 'win': f.write('\ufeff')
            f.write(text.replace('\n', nl))
    print('ok', d)
