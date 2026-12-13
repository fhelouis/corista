FCP CORISTA 1.0 · License and privacy
=====================================

FCP CORISTA is a pitch editor for voice, instruments and chords. CAPTURE records the part from
your DAW, the assistant finds the key and tunes the notes on the scale, then you retouch every note
by hand: pitch, timing, vibrato, drift. LIVE tunes the microphone while you sing, from natural to
the hard effect. Mono and stereo. Everything happens on your computer.
There is also a standalone CORISTA app, to work on audio files without a DAW: open a WAV, MP3 or
FLAC (one window per file, as many as you like), retouch, export WAV or MIDI, save the session
(.corista). LIVE and CAPTURE are only in the plug-in.

INSTALL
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

LICENSE
FCP CORISTA is free and open source software, released under the GNU Affero General Public
License version 3 (AGPL-3.0-only). Full text: LICENSE.txt inside the plug-in (Contents/Resources)
and at https://www.gnu.org/licenses/agpl-3.0.html.
You may use it for any purpose, also for commercial releases, without time limits and without
blocked features. If you modify it and distribute it (or offer it over a network), you must
release your changes under the same license and keep the credits to Feliciano Chiriaco Plugins.
Donations are voluntary (20 €, every FCP software 30 €, to the association MID SIDE APS) and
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
