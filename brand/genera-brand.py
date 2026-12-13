# CORISTA · brand kit (12/12/2026). Editor di intonazione di FCP: voce, accordi, dal vivo. Corista = diapason.
# Simbolo: una C che e' un diapason sdraiato: rebbi dritti verso destra, gambo con la sfera a sinistra. Fra i rebbi la voce:
# ondeggia e si ferma sulla nota. Logotipo CORISTA a tratto continuo arrotondato (stessa grammatica di DHRON, DESY, SATH).
# Palette: Lilla -> Corallo -> Pesca su Notte viola, come le note nell'editor.
# uso (da VIXER): python3 -I brand/corista/genera-brand.py
import os, sys, math; D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(D)); from _kit import svg, icon, build, CREAM
LILLA, CORAL, PEACH, INK, NIGHT, MIST, IVORY = '#B79CFF', '#FF7A66', '#FFC08A', '#1B1826', '#13111B', '#A59DB8', '#EFE6DA'
def GR(i='cog', a=(40, 170), b=(180, 30), deep=False): return (f'<linearGradient id="{i}" gradientUnits="userSpaceOnUse" x1="{a[0]}" y1="{a[1]}" x2="{b[0]}" y2="{b[1]}"><stop offset="0" stop-color="{"#8A66E8" if deep else LILLA}"/>'
                     f'<stop offset=".5" stop-color="{"#F0583F" if deep else CORAL}"/><stop offset="1" stop-color="{"#F29A4A" if deep else PEACH}"/></linearGradient>')
WAVE = 'M' + 'L'.join(f'{98 + 90 * i / 48:.1f} {100 - 27 * math.exp(-2.3 * i / 48) * math.sin(3.5 * math.pi * i / 48):.1f}' for i in range(49))
def sym(c, s):  # simbolo 200 x 200: c = la C, s = gambo e voce
    return (f'<g fill="none" stroke-linecap="round" stroke-linejoin="round"><path stroke="{s}" stroke-width="13" d="M58 100H24"/><circle cx="17" cy="100" r="13" fill="{s}"/>'
            f'<path stroke="{c}" stroke-width="22" d="M176 38H122A62 62 0 0 0 122 162H176"/><path stroke="{s}" stroke-width="9" d="{WAVE}"/></g>')
def word(c):  # CORISTA, tratto 24, altezza 12..148
    S = 'M98 30C88 18 72 12 56 12C30 12 14 26 14 46C14 92 104 70 104 112C104 134 86 148 58 148C38 148 20 140 10 126'
    return (f'<g fill="none" stroke="{c}" stroke-width="24" stroke-linecap="round" stroke-linejoin="round">'
            '<path d="M130 34A68 68 0 1 0 130 126"/><circle cx="240" cy="80" r="68"/>'
            '<path d="M350 148V12H392A34 34 0 0 1 392 80H350M384 80L424 148"/><path d="M468 12V148"/>'
            f'<path d="{S}" transform="translate(502 0)"/><path d="M640 12H740M690 12V148"/><path d="M750 148L800 12L850 148M770 100H830"/></g>')
FAM = '<text x="14" y="200" fill="{c}" font-family="Raleway, Inter, Helvetica, Arial, sans-serif" font-weight="700" font-size="18" letter-spacing="5">FELICIANO CHIRIACO PLUGINS</text>'
def logo(c, s, w, fam, bg=None, deep=False): return svg(1170, 250, f'<g transform="translate(24 22)">{sym(c, s)}</g><g transform="translate(270 30)">{word(w)}{FAM.format(c=fam)}</g>', bg, GR(deep=deep))
files = {
 'corista-logo-dark.svg': logo('url(#cog)', IVORY, IVORY, MIST, INK), 'corista-logo-light.svg': logo('url(#cog)', INK, INK, '#5E5673', CREAM, True),
 'corista-logo-mono-light.svg': logo(CREAM, CREAM, CREAM, CREAM), 'corista-logo-mono-dark.svg': logo(INK, INK, INK, INK),
 'corista-symbol.svg': svg(200, 200, sym('url(#cog)', IVORY), None, GR()),
 'corista-logo-panel.svg': svg(1130, 200, f'{sym("url(#cog)", IVORY)}<g transform="translate(236 20)">{word(IVORY)}</g>', None, GR()),
 'corista-icon.svg': icon(INK, f'<g transform="translate(212 212) scale(3)">{sym("url(#cog)", IVORY)}</g>', GR()),
}
build(D, 'corista', 'CORISTA', files, [('Lilla', LILLA, 'note ritoccate a mano, LIVE'), ('Corallo', CORAL, 'note dell\'assistente, accento'), ('Pesca', PEACH, 'fine della sfumatura'),
  ('Inchiostro', INK, 'fondo, icona'), ('Notte', NIGHT, 'fondo dell\'editor'), ('Nebbia', MIST, 'testo secondario'), ('Avorio', IVORY, 'testo, voce com\'e\' cantata')],
 'Simbolo: una C che e\' un diapason (in italiano: corista). Rebbi dritti verso destra, gambo con la sfera a sinistra; fra i rebbi la voce ondeggia e si ferma sulla nota. '
 'Logotipo CORISTA a tratto continuo arrotondato, riga di famiglia Raleway 700 maiuscola. Sfumatura Lilla -> Corallo -> Pesca, gli stessi colori delle note nell\'editor. '
 'Su chiaro la sfumatura e\' piu\' carica e la scritta e\' Inchiostro; monocromi Avorio e Inchiostro. Icona macOS: griglia Apple.', ink=INK)
