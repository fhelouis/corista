#!/usr/bin/env python3
# FCP CORISTA - prova del servizio dell'app (coristad) senza finestra e senza scheda audio.
#   python3 -I tests/app_test.py build/coristad [cartella di lavoro]
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
import json, math, os, struct, subprocess, sys, tempfile, time, wave

exe = os.path.abspath(sys.argv[1])
tmp = tempfile.mkdtemp(prefix='coristad-')
env = dict(os.environ, FCP_CORISTA_DIR=os.path.join(tmp, 'dati'), FCP_REGISTER_URL='http://127.0.0.1:9/', FCP_NOMSG='1')
os.makedirs(env['FCP_CORISTA_DIR'])
json.dump({'email': 'prova@example.com', 'device': 'prova000', 'registered': True}, open(os.path.join(env['FCP_CORISTA_DIR'], 'account.json'), 'w'))
FS, errors = 48000, 0

def ok(c, name):
    global errors
    print(('  ok  ' if c else '  NO  ') + name)
    errors += 0 if c else 1

def voice(path):  # tre note stonate di 40 centesimi, con armoniche e vibrato
    f, ph, out = wave.open(path, 'wb'), 0.0, bytearray()
    f.setnchannels(1); f.setsampwidth(2); f.setframerate(FS)
    for m in (60.4, 63.6, 67.4):
        for i in range(FS):
            hz = 440 * 2 ** ((m - 69 + 0.15 * math.sin(2 * math.pi * 5.5 * i / FS)) / 12)
            ph += 2 * math.pi * hz / FS
            env_ = min(1, i / 1500, (FS - i) / 1500)
            v = 0.25 * env_ * (math.sin(ph) + 0.5 * math.sin(2 * ph) + 0.3 * math.sin(3 * ph))
            out += struct.pack('<h', int(v * 32767))
    f.writeframes(bytes(out)); f.close()

class Service:
    def __init__(self):
        self.p = subprocess.Popen([exe, '--null-output'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env, text=True, encoding='utf-8')
        self.seen = []
    def send(self, o): self.p.stdin.write(json.dumps(o) + '\n'); self.p.stdin.flush()
    def until(self, test, sec=120):
        end = time.time() + sec
        while time.time() < end:
            l = self.p.stdout.readline()
            if not l: break
            e = json.loads(l)
            self.seen.append(e)
            if test(e): return e
        return None
    def app(self, ev, sec=120): return self.until(lambda e: e['type'] == 'app' and e['ev'] in (ev, 'error'), sec)
    def close(self):
        self.p.stdin.close()
        self.p.stdout.read()
        return self.p.wait(30)

def rms_diff(a, b):
    def read(p):
        d = open(p, 'rb').read()
        i, fmt, bits = 12, 1, 16
        while i + 8 <= len(d):
            k, n = d[i:i + 4], struct.unpack('<I', d[i + 4:i + 8])[0]
            if k == b'fmt ': bits = struct.unpack('<H', d[i + 22:i + 24])[0]
            if k == b'data':
                raw = d[i + 8:i + 8 + n]
                w = bits // 8
                if bits == 32: return list(struct.unpack('<%df' % (len(raw) // 4), raw))
                return [int.from_bytes(raw[j:j + w], 'little', signed=True) / float(1 << (bits - 1)) for j in range(0, len(raw), w)]
            i += 8 + n + (n & 1)
    x, y = read(a), read(b)
    return len(x), len(y), math.sqrt(sum((p - q) ** 2 for p, q in zip(x, y)) / max(1, min(len(x), len(y))))

src = os.path.join(tmp, 'voce prova è.wav')
voice(src)
s = Service()
ok(s.app('hello') is not None, 'il servizio parte')
s.send({'type': 'ready'})
s.send({'cmd': 'account', 'id': 1})
r = s.app('reply')
ok(r and r['data']['valid'], 'email letta dal file condiviso')
s.send({'cmd': 'open', 'path': src})
e = s.app('opened')
ok(e and e['ev'] == 'opened' and abs(e['seconds'] - 3) < 0.01, 'WAV aperto (3 s, nome con accento)')
s.send({'cmd': 'wait'})
ok(s.app('idle')['ok'], 'analisi finita')
notes = [x for x in s.seen if x['type'] == 'notes']
n = notes[-1]['notes'] if notes else []
ok(len(n) >= 3, 'note riconosciute (%d)' % len(n))
s.send({'cmd': 'play', 'on': True})
t = s.until(lambda e: e['type'] == 't' and e['play'] and e['pos'] > 0.3, 20)
ok(t is not None, 'play: la posizione avanza')
s.send({'cmd': 'play', 'on': False})
s.send({'cmd': 'seek', 't': 2.0})
t = s.until(lambda e: e['type'] == 't' and not e['play'] and abs(e['pos'] - 2) < 0.01, 20)
ok(t is not None, 'pausa e posizione')
s.send({'cmd': 'loop', 'on': True, 'a': 0.5, 'b': 0.8})
s.send({'cmd': 'play', 'on': True})
time.sleep(1.2)
s.send({'cmd': 'status'})
st = s.app('status')
ok(st and st['play'] and 0.49 <= st['pos'] <= 0.81, 'ciclo fra 0,5 e 0,8 s (%s)' % (st and st['pos']))
s.send({'cmd': 'play', 'on': False}); s.send({'cmd': 'loop', 'on': False})
out1 = os.path.join(tmp, 'uscita.wav')
s.send({'cmd': 'export', 'kind': 'wav', 'path': out1})
e = s.app('exported')
a, b, d = rms_diff(src, out1) if os.path.exists(out1) else (0, -1, 0)
ok(e and e['ev'] == 'exported' and a == b and d > 0.01, 'WAV esportato, lungo come l\'originale e intonato (differenza %.3f)' % d)
mid = os.path.join(tmp, 'uscita.mid')
s.send({'cmd': 'export', 'kind': 'midi', 'path': mid})
e = s.app('exported')
ok(e and e['ev'] == 'exported' and open(mid, 'rb').read(4) == b'MThd', 'MIDI esportato')
first = n[0]
s.send({'type': 'edit', 'clip': notes[-1]['id'], 'notes': [{'id': first['id'], 'm': 1, 'x': 1}]})
s.send({'cmd': 'wait'}); s.app('idle')
ses = os.path.join(tmp, 'prova.corista')
s.send({'cmd': 'save', 'path': ses})
ok(s.app('saved')['ev'] == 'saved', 'sessione salvata')
out2 = os.path.join(tmp, 'uscita2.wav')
s.send({'cmd': 'export', 'kind': 'wav', 'path': out2}); s.app('exported')
s.send({'cmd': 'open', 'path': src})
ok(s.app('opened')['ev'] == 'error', 'una finestra tiene un file solo')
ok(s.close() == 0, 'si chiude quando stdin si chiude')

for f in os.listdir(os.path.join(env['FCP_CORISTA_DIR'], 'Takes')):  # come su un altro computer
    os.remove(os.path.join(env['FCP_CORISTA_DIR'], 'Takes', f))
s = Service()
s.app('hello'); s.send({'type': 'ready'})
s.send({'cmd': 'open', 'path': ses})
e = s.app('opened')
ok(e and e['ev'] == 'opened' and e['kind'] == 'session' and abs(e['seconds'] - 3) < 0.01, 'sessione riaperta senza le riprese sul disco')
s.send({'cmd': 'wait'}); s.app('idle')
s.send({'type': 'ready'})
back = s.until(lambda e: e['type'] == 'notes')
ok(back and len(back['notes']) == len(n) and any(x.get('x') for x in back['notes']), 'note e nota tolta come salvate')
out3 = os.path.join(tmp, 'uscita3.wav')
s.send({'cmd': 'export', 'kind': 'wav', 'path': out3}); s.app('exported')
a, b, d = rms_diff(out2, out3)
ok(a == b and d < 0.002, 'stesso suono dopo la riapertura (differenza %.5f)' % d)
s.close()
print('TUTTO A POSTO' if not errors else '%d ERRORI' % errors, ' (%s)' % tmp)
sys.exit(1 if errors else 0)
