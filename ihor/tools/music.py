"""music.py — нотный язык и сборка дорожек в поток для секвенсора snd.c. Четверть — 24 такта."""
import re
PC = dict(c=0, d=2, e=4, f=5, g=7, a=9, b=11)
CH = dict(FM1=0, FM2=1, FM3=2, FM4=3, FM5=4, DAC=5, P1=6, P2=7, P3=8, NOI=9)
QUAL = {'': (0, 4, 7), 'm': (0, 3, 7), '7': (0, 4, 7, 10), 'm7': (0, 3, 7, 10), 'M7': (0, 4, 7, 11), 'dim': (0, 3, 6), 'sus4': (0, 5, 7), 'sus2': (0, 2, 7), '6': (0, 4, 7, 9), 'm6': (0, 3, 7, 9), 'aug': (0, 4, 8), '5': (0, 7, 12), 'm9': (0, 3, 7, 10, 14), 'add9': (0, 4, 7, 14), 'm7b5': (0, 3, 6, 10), '7b9': (0, 4, 7, 10, 13)}
def chord(s):
    m = re.match(r'([A-G])([#b]?)([^/]*)(?:/([A-G])([#b]?))?$', s); r = PC[m[1].lower()] + (m[2] == '#') - (m[2] == 'b'); q = QUAL[m[3]]; bass = r if not m[4] else PC[m[4].lower()] + (m[5] == '#') - (m[5] == 'b')
    return r % 12, q, bass % 12
class Track:
    def __init__(s, song, ch): s.song = song; s.ch = ch; s.ev = []; s.t = 0; s.o = 4; s.l = 24; s.st = dict(inst=0, vol=100, pan=0xC0, gate=0, porta=0, vib=(0, 0, 0), det=0, arp=0, env=0, bend=0); s.tr = 0; s.leg = False
    # ---- прямое добавление
    def note(s, n, dur, **kw): st = dict(s.st); st.update(kw); s.ev.append((s.t, dur, n + s.tr, st, s.leg)); s.t += dur; s.leg = False
    def rest(s, dur): s.t += dur; s.leg = False
    def set(s, **kw):
        for k, v in kw.items():
            if k == 'inst': v = s.song.inst[v]
            if k == 'env': v = s.song.envs[v]
            if k == 'v': k, v = 'vol', VOL[v]
            s.st[k] = v
        return s
    def seek(s, bar): s.t = int(bar * s.song.bar); return s
    # ---- нотная строка
    def mml(s, txt, reps=1):
        txt = re.sub(r'\s+', ' ', txt.strip())
        while True:                                   # [ ... ]n — повтор; самые внутренние первыми
            m = re.search(r'\[([^\[\]]*)\](\d+)', txt)
            if not m: break
            txt = txt[:m.start()] + (m[1] + ' ') * int(m[2]) + txt[m.end():]
        for _ in range(reps): s._run(txt)
        return s
    def _len(s, txt, i):
        def one(i):
            m = re.match(r'(\d+)(\.*)', txt[i:]); 
            if m:
                n = int(m[1]); assert 96 % n == 0 or n in (64,), 'длина %d' % n
                b = 96 // n; i += m.end(); d = b
                for _ in m[2]: b //= 2; d += b
                return d, i
            m = re.match(r'(\.+)', txt[i:])
            if m:
                b = d = s.l
                for _ in m[1]: b //= 2; d += b
                return d, i + m.end()
            return None, i
        s.tb = []; d, i = one(i); d = s.l if d is None else d
        while i < len(txt) and txt[i] == '^':
            j = i + 1; k = j
            while k < len(txt) and txt[k] in ' |':              # лига через тактовую черту
                if txt[k] == '|': s.tb.append((d, txt[max(0, k - 30):k]))
                k += 1
            if k > j and not (k < len(txt) and txt[k].isdigit()): k = j
            e, i = one(k); d += s.l if e is None else e
        return d, i
    def _run(s, txt):
        i = 0; b0 = s.t
        while i < len(txt):
            c = txt[i]; i += 1
            if c == ' ': continue
            if c in 'cdefgab':
                n = PC[c]
                while i < len(txt) and txt[i] in '+#-': n += -1 if txt[i] == '-' else 1; i += 1
                d, i = s._len(txt, i); leg = False
                for q, w in s.tb: assert (s.t + q - b0) % s.song.bar == 0, 'такт не сошёлся в лиге: %s[..%s] лишних %d' % (s.song.name, w, (s.t + q - b0) % s.song.bar)
                if i < len(txt) and txt[i] == '~': leg = True; i += 1
                s.note(s.o * 12 + n, d); s.leg = leg
            elif c == 'r': d, i = s._len(txt, i); s.rest(d)
            elif c == '|':
                assert (s.t - b0) % s.song.bar == 0, 'такт не сошёлся: %s[..%s] лишних %d' % (s.song.name, txt[max(0, i - 40):i], (s.t - b0) % s.song.bar)
            elif c == 'l': d, i = s._len(txt, i); s.l = d
            elif c == 'o': s.o = int(txt[i]); i += 1
            elif c == '>': s.o += 1
            elif c == '<': s.o -= 1
            elif c == '@': m = re.match(r'\w+', txt[i:]); s.set(inst=m[0]); i += m.end()
            elif c == '&': m = re.match(r'\w+', txt[i:]); s.set(env=m[0]); i += m.end()
            elif c == 'v': m = re.match(r'\d+', txt[i:]); s.st['vol'] = VOL[int(m[0])]; i += m.end()
            elif c == 'q': m = re.match(r'\d+', txt[i:]); s.st['gate'] = int(m[0]); i += m.end()
            elif c == 'p': s.st['pan'] = dict(L=0x80, R=0x40, C=0xC0)[txt[i]]; i += 1
            elif c == 'k': m = re.match(r'-?\d+', txt[i:]); s.st['det'] = int(m[0]); i += m.end()
            elif c == 'g': assert 0, 'g — нота'
            elif c == 'G': m = re.match(r'\d+', txt[i:]); s.st['porta'] = int(m[0]); i += m.end()
            elif c == 'B': m = re.match(r'-?\d+', txt[i:]); s.st['bend'] = int(m[0]); i += m.end()
            elif c == 'x': m = re.match(r'[0-9A-F]+', txt[i:]); s.st['arp'] = int(m[0], 16); i += m.end()
            elif c == 'y':
                m = re.match(r'(\d+)(?:,(\d+),(\d+))?', txt[i:]); i += m.end(); s.st['vib'] = (int(m[1]), int(m[2] or 0), int(m[3] or 0))
            elif c == 'T': m = re.match(r'-?\d+', txt[i:]); s.tr = int(m[0]); i += m.end()
            else: raise ValueError('нота? %r в %r' % (c, txt[max(0, i - 20):i + 10]))
    # ---- фактура по аккордам
    def arp(s, chords, pat, per=1, base=48, step=12, **kw):
        """chords 'Dm Bb/D …' по per тактов; pat — номера голосов через пробел ('.' пауза, '-' держать); base — нижняя граница высоты"""
        pat = pat.split()
        for ch in chords.split():
            r, q, b = chord(ch); vs = sorted({(r + i) % 12 for i in q[:4]}); tones = [base + ((v - base) % 12) for v in vs]; tones.sort()
            end = s.t + int(per * s.song.bar); k = 0
            while s.t < end:
                p = pat[k % len(pat)]; k += 1
                if p == '.': s.rest(step); continue
                if p == '-': 
                    t, d, n, st, l = s.ev[-1]; s.ev[-1] = (t, d + step, n, st, l); s.t += step; continue
                acc = p.endswith('!'); p = p.rstrip('!'); j = int(p); n = tones[j % len(tones)] + 12 * (j // len(tones)); s.note(n, step, **(dict(vol=min(127, s.st['vol'] + 8)) if acc else {}))
        return s
    def bass(s, chords, pat, per=1, base=24, step=12):
        """pat: 1 — бас, 5 — квинта, 8 — октава, 3 — терция, 7 — септима, '.' пауза, '-' держать, b2/#… — сдвиг полутонами вида +2 -1"""
        pat = pat.split()
        for ch in chords.split():
            r, q, b = chord(ch); lo = base + ((b - base) % 12); end = s.t + int(per * s.song.bar); k = 0; rt = base + ((r - base) % 12)
            if rt > lo + 7: rt -= 12
            while s.t < end:
                p = pat[k % len(pat)]; k += 1
                if p == '.': s.rest(step); continue
                if p == '-': t, d, n, st, l = s.ev[-1]; s.ev[-1] = (t, d + step, n, st, l); s.t += step; continue
                n = {'1': lo, '5': rt + q[2] if len(q) > 2 else rt + 7, '8': lo + 12, '3': rt + q[1], '7': rt + (q[3] if len(q) > 3 else 10), '0': rt}.get(p)
                if n is None: n = lo + int(p)
                s.note(n, step)
        return s
    def pad(s, chords, voice, per=1, base=48):
        """один голос аккорда с плавным ведением; voice 0..2"""
        prev = getattr(s, '_pv', None)
        for ch in chords.split():
            r, q, b = chord(ch); pcs = [(r + i) % 12 for i in q]; pcs = (pcs + pcs)[:max(3, len(q))]
            # расположение: ближайшее к base, голоса снизу вверх
            t = sorted(base + ((p - base) % 12) for p in pcs[:4] if True); t = sorted(set(t)); n = t[voice % len(t)]
            s.note(n, int(per * s.song.bar))
        return s
    def hits(s, pat, kit, step=6, reps=1):
        """удары строкой: символ → номер ноты; пробелы и | не считаются"""
        pat = pat.replace(' ', '').replace('|', '')
        for _ in range(reps):
            i = 0
            while i < len(pat):
                c = pat[i]; j = i + 1
                while j < len(pat) and pat[j] == '.': j += 1
                if c == '.': s.rest(step * (j - i))
                else:
                    k = kit[c]
                    if isinstance(k, tuple): s.note(k[0], step * (j - i), env=s.song.envs[k[1]], vol=VOL[k[2]])
                    else: s.note(k, step * (j - i))
                i = j
        return s
VOL = [max(0, 127 - int(round((15 - v) * 3.1))) for v in range(16)]; VOL[0] = 40
FMCUT, PSGUP, NOIUP = 6, 16, 18                       # сведение: FM тише на 4,5 дБ, PSG громче на 4 дБ, шум на 3 — чтобы ударные и голоса были слышны
class Song:
    def __init__(s, name, bpm, inst, envs, beats=4, loop=0): s.name = name; s.bpm = bpm; s.bar = int(beats * 24); s.inst = inst; s.envs = envs; s.tr = {}; s.loop = loop; s.bars = None
    def __getitem__(s, ch):
        if ch not in s.tr: s.tr[ch] = Track(s, CH[ch])
        return s.tr[ch]
    def echo(s, src, dst, delay=9, dv=5, det=3, pan=None, t0=None, t1=None):
        a, b = s[src], s[dst]
        for (t, d, n, st, l) in a.ev:
            if (t0 is None or t >= t0 * s.bar) and (t1 is None or t < t1 * s.bar):
                q = dict(st); q['vol'] = max(30, q['vol'] - dv * 3); q['det'] = det
                if pan: q['pan'] = dict(L=0x80, R=0x40, C=0xC0)[pan]
                b.ev.append((t + delay, d, n, q, l))
        b.ev.sort(key=lambda e: e[0])
    def length(s): return s.bars * s.bar if s.bars else -(-max((e[0] + e[1] for t in s.tr.values() for e in t.ev), default=0) // s.bar) * s.bar
    def compile(s):
        L = s.length(); out = []
        for name in sorted(s.tr, key=lambda k: CH[k]):
            tr = s.tr[name]; out.append((tr.ch, s._stream(tr, L)))
        tempo = int(round(s.bpm * 24 / 60. / 59.9227 * 256)); return tempo, out
    def _stream(s, tr, L):
        st0 = dict(inst=0, vol=0, pan=0, gate=0, porta=0, vib=0, det=0, arp=0, env=0, bend=0); o = bytearray(); cur = {}; ln = None; loopt = None if s.loop is None else s.loop * s.bar; looped = False; ch = tr.ch
        ev = sorted(tr.ev, key=lambda e: e[0]); seq = []; t = 0
        for i, (a, d, n, st, leg) in enumerate(ev):
            if a >= L: break
            nx = ev[i + 1][0] if i + 1 < len(ev) else L; d = min(d, nx - a, L - a)
            if d <= 0: continue
            if a > t: seq.append((t, a - t, None, None, False))
            seq.append((a, d, n, st, leg)); t = a + d
        if t < L: seq.append((t, L - t, None, None, False))
        def setlen(d):
            nonlocal ln
            if d != ln:
                if d <= 64: o.append(0x80 | (d - 1))
                else: o.extend((0xCA, d))
                ln = d
        def state(st):
            for k, code in (('inst', 0xC0), ('pan', 0xC4), ('vol', 0xC1), ('porta', 0xC2), ('vib', 0xC3), ('det', 0xC5), ('arp', 0xC6), ('env', 0xC7), ('gate', 0xC8), ('bend', 0xC9)):
                v = st[k]
                if k == 'vol': v = max(30, v - FMCUT) if ch < 5 else min(127, v + PSGUP) if ch in (6, 7, 8) else min(127, v + NOIUP) if ch == 9 else v
                if cur.get(k) == v: continue
                if ch == 5: continue
                if ch >= 6 and k in ('inst', 'pan'): continue
                if ch < 5 and k == 'env': continue
                if ch == 9 and k not in ('vol', 'env', 'gate'): continue
                if k not in cur and v in (0, (0, 0, 0)) and k not in ('inst', 'env'): cur[k] = v; continue
                cur[k] = v; o.append(code)
                if k == 'vib': o.extend(v)
                else: o.append(v & 0xFF)
        def put(d, n, st, leg):
            nonlocal ln
            first = True
            while d > 0:
                k = min(d, 240) if d != 0 else 0
                if d - k in range(1, 3): k -= 4
                setlen(k)
                if first and n is not None:
                    state(st)
                    if leg: o.append(0x62)
                    o.append(max(0, min(0x5F, n)))
                else: o.append(0x60 if n is None else 0x61)
                first = False; d -= k
        for (a, d, n, st, leg) in seq:
            if loopt is not None and not looped and a <= loopt < a + d:
                if loopt > a: put(loopt - a, n, st, leg); d -= loopt - a
                hold = loopt > a and n is not None
                o.append(0xFD); looped = True; ln = None; cur = dict.fromkeys(cur if ch == 5 else st0, 'x')   # после метки цикла всё состояние пишется заново
                if hold:
                    while d > 0: k = min(d, 240); setlen(k); o.append(0x61); d -= k
                    continue
            put(d, n, st, leg)
        o.append(0xFF if s.loop is None else 0xFE); return bytes(o)
