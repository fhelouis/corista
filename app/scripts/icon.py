#!/usr/bin/env python3
# FCP CORISTA · icona dell'app (stesso disegno di ui/symbol.svg su fondo viola notte), senza librerie:
#   python3 -I app/scripts/icon.py  ->  app/build/icon.png (1024) e app/build/icon.ico (256)
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
import math, os, re, struct, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SVG = open(os.path.join(HERE, '..', '..', 'ui', 'symbol.svg'), encoding='utf-8').read()
IVORY, BG, STOPS = (0xEF, 0xE6, 0xDA), (0x13, 0x11, 0x1B), ((0xB7, 0x9C, 0xFF), (0xFF, 0x7A, 0x66), (0xFF, 0xC0, 0x8A))

def grad(x, y):  # linearGradient da (40,170) a (180,30)
    t = max(0, min(1, ((x - 40) * 140 - (y - 170) * 140) / (2 * 140 * 140)))
    a, b, u = (STOPS[0], STOPS[1], t * 2) if t < 0.5 else (STOPS[1], STOPS[2], t * 2 - 1)
    return tuple(a[i] + (b[i] - a[i]) * u for i in range(3))

wave = [tuple(map(float, p)) for p in re.findall(r'[ML]([\d.]+) ([\d.]+)', re.findall(r'stroke-width="9" d="([^"]*)"', SVG)[0])]
arc = [(176, 38), (122, 38)] + [(122 - 62 * math.sin(a), 100 - 62 * math.cos(a)) for a in (math.pi * i / 90 for i in range(91))] + [(176, 162)]
SHAPES = [([(58, 100), (24, 100)], 13, lambda x, y: IVORY), ([(17, 100), (17, 100)], 26, lambda x, y: IVORY), (arc, 22, grad), (wave, 9, lambda x, y: IVORY)]

def render(n):
    px = [[0.0] * 4 for _ in range(n * n)]
    def put(i, col, a):
        if a <= 0: return
        d = px[i]; o = a + d[3] * (1 - a)
        for c in range(3): d[c] = (col[c] * a + d[c] * d[3] * (1 - a)) / o
        d[3] = o
    m, r = n * 0.05, n * 0.2  # fondo: quadrato stondato
    for y in range(n):
        for x in range(n):
            dx, dy = max(m + r - x - .5, 0, x + .5 - (n - m - r)), max(m + r - y - .5, 0, y + .5 - (n - m - r))
            put(y * n + x, BG, max(0, min(1, r - math.hypot(dx, dy) + .5)))
    k = n * 0.74 / 200; off = (n - 200 * k) / 2
    for pts, width, col in SHAPES:
        cov, half = {}, width * k / 2
        P = [(off + x * k, off + y * k) for x, y in pts]
        for (ax, ay), (bx, by) in zip(P, P[1:]):
            vx, vy = bx - ax, by - ay; L = vx * vx + vy * vy
            for y in range(max(0, int(min(ay, by) - half - 1)), min(n, int(max(ay, by) + half + 2))):
                for x in range(max(0, int(min(ax, bx) - half - 1)), min(n, int(max(ax, bx) + half + 2))):
                    t = max(0, min(1, ((x + .5 - ax) * vx + (y + .5 - ay) * vy) / L)) if L else 0
                    c = half - math.hypot(x + .5 - ax - t * vx, y + .5 - ay - t * vy) + .5
                    if c > 0 and c > cov.get(y * n + x, 0): cov[y * n + x] = min(1, c)
        for i, a in cov.items(): put(i, col((i % n + .5 - off) / k, (i // n + .5 - off) / k), a)
    raw = bytearray()
    for y in range(n):
        raw.append(0)
        for d in px[y * n:(y + 1) * n]: raw += bytes((int(d[0] + .5), int(d[1] + .5), int(d[2] + .5), int(d[3] * 255 + .5)))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b'')

out = os.path.join(HERE, '..', 'build'); os.makedirs(out, exist_ok=True)
open(os.path.join(out, 'icon.png'), 'wb').write(render(1024))
p = render(256)
open(os.path.join(out, 'icon.ico'), 'wb').write(struct.pack('<HHH', 0, 1, 1) + struct.pack('<BBBBHHII', 0, 0, 0, 0, 1, 32, len(p), 22) + p)
print('ok', out)
