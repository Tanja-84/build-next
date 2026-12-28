"""gen_scenes.py — большие картины (art/scenes.cpp): трассировка, подбор палитр, тайлы, упаковка кусками по 20 КБ.
Картина пересчитывается, только если изменились её раздел или общая часть."""
import hashlib, itertools, re, subprocess, sys
from multiprocessing.pool import ThreadPool
from mdart import *
ART = os.path.join(ROOT, 'art'); OUT = os.path.join(BUILD, 'art'); os.makedirs(OUT, exist_ok=True)
SS = 3; NPAL = {'TITLE': 3, 'MAP': 3, 'LOGO': 1, 'KOTEL': 1}; USES = {'BODY': ['MAP'], 'KOTEL': ['LOGO'], 'SEED': ['COURT'], 'LIFT': ['TUESDAY'], 'NOMAN': ['TRENCH'], 'MORN': ['DAWN'], 'NOON': ['TUESDAY'], 'SHEEP': ['WHEEL']}; CHUNK = 20480; SEAM = '4'           # цена шва между тайлами с разными палитрами
# семья: одно место, разные люди. Палитры общие, а в картридж кладутся только тайлы, которых нет у первой картины семьи.
# Здесь же одиночки с живым пламенем: ему нужны свои четыре краски
FAM = {'CAMP': ['CAMP2'], 'CAMPS': ['CAMPS2', 'CAMPS3', 'CAMPZ'], 'CAMPW': ['CAMPW2'], 'CAMPB': [], 'CAMPN2': ['CAMPN', 'CAMPN3'], 'CAMPR': ['CAMPR2'], 'KITCHEN': [], 'TAVERN': [], 'HILL': [], 'SIEGE': [], 'WARS': [], 'PUMPS': []}
TUNE = {'CAMP': (40, 240, 3, 72, 16), 'CAMPS': (40, 240, 2, 72, 16), 'CAMPW': (24, 120, 1, 72, 16), 'CAMPB': (24, 240, 3, 200, 16), 'CAMPN2': (24, 240, 2, 72, 40), 'CAMPR': (24, 240, 2, 72, 16), 'KITCHEN': (16, 160, 3, 16, 16), 'TAVERN': (16, 64, 3, 16, 16), 'HILL': (16, 16, 1, 16, 16), 'SIEGE': (16, 16, 1, 16, 16), 'WARS': (16, 16, 1, 16, 16), 'PUMPS': (16, 16, 1, 16, 16)}       # веса: люди, зелёное, зерно, знамя, зарево
KIN = {v: b for b, l in FAM.items() for v in l}; MAXT = 1206                                   # дальше в видеопамяти живёт пламя: T_FLAME в rom/pic.c
FLAME = [(206, 52, 0), (255, 144, 0), (255, 230, 40), (255, 250, 190)]        # край, тело, жар, сердце — четыре тона gen_flame.py
NEWS = {'HILL': (40, 0), 'PUMPS': (30, 0), 'FOREST': (40, 0), 'BETRAY': (70, 0), 'PIT': (40, 0), 'SEA': (60, 0), 'COUNCIL': (40, 0), 'SWAMP': (50, 0), 'OFFICE': (60, 0), 'PASS': (40, 0), 'SIEGE': (40, 0), 'DUEL': (40, 0), 'CITY': (40, 0)}
rd = lambda n: open(os.path.join(ART, n), encoding='utf-8').read()
def build(n, src):
    exe = os.path.join(OUT, n); h = hashlib.md5(''.join(rd(f) for f in src).encode()).hexdigest(); st = exe + '.md5'
    if os.path.exists(exe) and os.path.exists(st) and open(st).read() == h: return exe
    subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', '-w', '-o', exe, os.path.join(ART, n + '.cpp')]); open(st, 'w').write(h); return exe
def opaque(i, raw):
    """логотип: чёрное вокруг — прозрачно, внутри и по контуру — настоящий чёрный цвет палитры"""
    m = raw.sum(2) > 24; h, w = m.shape; q = np.pad(m, 2); o = m.copy()          # поля в две точки: край картинки не заворачивается на другую сторону
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (2, 1)): o |= q[2 - dy:2 - dy + h, 2 - dx:2 - dx + w]
    return m, o
def stack(b):
    """вся семья одной высокой картиной → подбор палитр → каждому своё. Повторы первой картины почти не весят"""
    mem = [b] + FAM[b]; r = [np.fromfile(os.path.join(OUT, n + '.raw'), np.uint8).reshape(160, 320, 3) for n in mem + [b + '.lit']]; p = os.path.join(OUT, b + '.fam'); np.concatenate(r).tofile(p); (men, grn, seed, flag, glow) = TUNE[b]; w = np.full((len(r), 20, 40), 16); w[:, 10:19] = men; w[:, 1:5, 12:17] = flag; w[:, 2:10, 14:27] = np.maximum(w[:, 2:10, 14:27], glow)
    for k in range(len(r)):                # зелёного у костра мало, и палитра его теряет, а Жмых обязан быть зелёным
        q = r[k].astype(int); g = (q[..., 1] >= q[..., 0] * .92) & (q[..., 1] > q[..., 2] * 1.5) & (q[..., 1] > 58); g = g.reshape(20, 8, 40, 8).sum((1, 3)); g[:9] = 0; w[k][g >= 6] = grn
        if k: w[k][same(r[0], r[k])] = 1
    w[-1][w[-1] > 1] = 64
    w.astype(np.uint8).tofile(p + '.w'); subprocess.check_call([os.path.join(OUT, 'squant'), p, '320', str(160 * len(r)), '4', '.6', p + '.q', str(seed), '.5', p + '.w', SEAM]); N = 160 * 320; T = N // 64; a = N * len(r); c = a + T * len(r); q = fire_seat(open(p + '.q', 'rb').read(), a, c)
    for k, n in enumerate(mem): open(os.path.join(OUT, n + '.raw.q'), 'wb').write(q[N * k:N * k + N] + q[a + T * k:a + T * k + T] + q[c:])
def fire_seat(q, a, c):
    """краски живого пламени — всегда строка 3, номера 12..15: спрайт едет в видеопамять прямо из картриджа, без перекраски"""
    i = np.frombuffer(q[:a], np.uint8).copy(); tp = np.frombuffer(q[a:c], np.uint8).copy(); p = np.frombuffer(q[c:], '>u2').reshape(4, 16).copy(); T = lab(np.array(FLAME)); best = (9e9,)
    for k in range(4):
        D = ((T[:, None] - lab(pal_rgb([int(v) for v in p[k]]))[None]) ** 2).sum(2) * np.array([[1], [3], [1], [1]]); best = min([best] + [(sum(D[n, j] for n, j in enumerate(s)), k, s) for s in itertools.permutations(range(1, 16), 4)])
    d, k, s = best; s = list(s); l = np.repeat(np.repeat(tp.reshape(-1, 40), 8, 0), 8, 1).ravel(); W = [0x02C, 0x08E, 0x2CE, 0xAEE]
    for n in range(4):                     # нет подходящего тона — самая дешёвая краска строки уступает ему место
        C = lab(pal_rgb([int(v) for v in p[k]]))
        if ((C[s[n]] - T[n]) ** 2).sum() < .03: continue
        c = []
        for j in range(1, 16):
            if j in s: continue
            e = ((C - C[j]) ** 2).sum(1); e[j] = 9; c.append((float(((l == k) & (i == j)).sum() * e.min()), j, int(e.argmin())))
        u, j, t = min(c); i[(l == k) & (i == j)] = t; p[k][j] = W[n]; s[n] = j; print('  пламени — свой тон %d, цена %.1f' % (n + 1, u))
    rest = [j for j in range(1, 16) if j not in s]; o = np.array([0] + rest + list(s)); inv = np.argsort(o); m = l == k; i[m] = inv[i[m]]; p[k] = p[k][o]; ln = np.arange(4); ln[[k, 3]] = [3, k]; return i.tobytes() + ln[tp].astype(np.uint8).tobytes() + p[ln].astype('>u2').tobytes()
def same(a, b): return (np.abs(a.astype(int) - b).max(2).reshape(20, 8, 40, 8).max((1, 3)) <= 4)       # на глаз такие тайлы не отличить
def lab(c): c = np.asarray(c, float) / 255; c = np.sqrt(c * c * .55 + c * .45); r, g, b = c[..., 0], c[..., 1], c[..., 2]; return np.stack([(.35 * r + .55 * g + .10 * b) * 1.30, (.55 * r - .45 * g - .10 * b) * 1.55, (.22 * r + .38 * g - .60 * b) * .95], -1)
def own_fire(n):
    """если огонь делит краску с чем-то ещё — дать ему свою: самая дешёвая краска палитры уступает место двойнику огненной"""
    f = os.path.join(OUT, n + '.raw.q'); g = np.fromfile(os.path.join(OUT, n + '.raw.glow'), np.uint8) > 127; N = len(g); b = open(f, 'rb').read(); i = np.frombuffer(b[:N], np.uint8).copy(); tp = np.frombuffer(b[N:N + N // 64], np.uint8); l = np.repeat(np.repeat(tp.reshape(-1, 40), 8, 0), 8, 1).ravel(); p = np.frombuffer(b[N + N // 64:], '>u2').reshape(-1, 16).copy(); ch = []
    for k in range(len(p)):
        for c in range(1, 16):
            q = (l == k) & (i == c); e = q & g; v = int(p[k][c])
            if e.sum() < 40 or e.sum() >= q.sum() * .75 or (v >> 1 & 7) < 5 or (v >> 9 & 7) > 3: continue
            C = lab(pal_rgb([int(x) for x in p[k]])); best = (9e9, 0, 0)
            for j in range(1, 16):
                m = (l == k) & (i == j)
                if j == c or (m & g).sum() * 2 > m.sum() > 0: continue
                d = ((C - C[j]) ** 2).sum(1); d[j] = 9; t = int(d.argmin()); best = min(best, (float(m.sum() * d[t]), j, t))
            if best[0] > e.sum() * .012: continue        # слишком дорого — пусть не мерцает
            _, j, t = best; i[(l == k) & (i == j)] = t; p[k][j] = p[k][c]; i[e] = j; ch.append('%d/%d' % (e.sum(), best[0] * 1000))
    if ch: open(f, 'wb').write(i.tobytes() + tp.tobytes() + p.astype('>u2').tobytes()); print(n, 'своя краска огню:', ' '.join(ch))
def hot(n):
    """по слову на палитру: бит i — краска i огненная"""
    m = [0] * 4
    if NPAL.get(n) == 1: return m
    g = np.fromfile(os.path.join(OUT, n + '.raw.glow'), np.uint8); N = len(g); b = open(os.path.join(OUT, n + '.raw.q'), 'rb').read(); i = np.frombuffer(b[:N], np.uint8); w = 320; tp = np.frombuffer(b[N:N + N // 64], np.uint8).reshape(-1, w // 8); l = np.repeat(np.repeat(tp, 8, 0), 8, 1).ravel(); p = np.frombuffer(b[N + N // 64:], '>u2').reshape(-1, 16)
    for k in range(len(p)):
        for c in range(1, 16):
            q = (l == k) & (i == c); u = int(q.sum()); e = int((q & (g > 127)).sum()); v = int(p[k][c])
            if u >= 6 and e >= u * .75 and (v >> 1 & 7) >= 5 and (v >> 9 & 7) <= 3: m[k] |= 1 << c
    if n in FAM or n in KIN: m[3] &= 0xFFF              # краски живого пламени не мигают
    return m
def main():
    exe = build('scenes', ['scenes.cpp', 'scene.h', 'units.cpp', 'buildings.cpp', 'portraits.cpp', 'figures.h', 'kiln.h']); sq = build('squant', ['squant.cpp'])
    s = rd('scenes.cpp'); parts = re.split(r'^//@(\w+).*$', s, flags=re.M); sec = {parts[k]: parts[k + 1] for k in range(1, len(parts) - 1, 2)}; g = sec['TITLE']; common = parts[0] + ''.join(rd(f) for f in ('scene.h', 'units.cpp', 'buildings.cpp', 'portraits.cpp', 'figures.h', 'kiln.h', 'squant.cpp'))
    names = [l.split() for l in subprocess.check_output([exe, 'x', '?'], text=True).splitlines()]; todo = []; late = {}; res = {}; info = []; sec.update({n: sec['CAMP'] for n, _, _ in names if n[:4] == 'CAMP'})
    for n, w, h in names:
        w, h = int(w), int(h); key = hashlib.md5((common + sec[n] + ''.join(sec[u] for u in USES.get(n, [])) + str((SS, NPAL.get(n, 4), SEAM, TUNE.get(KIN.get(n, n))))).encode()).hexdigest(); raw = os.path.join(OUT, n + '.raw')
        if not (os.path.exists(raw + '.md5') and open(raw + '.md5').read() == key): 
            camp = n in FAM or n in KIN; subprocess.check_call([exe, raw, n, str(SS)], env=dict(os.environ, NOFLAME='1') if camp else None); todo.append(n)     # у костра пламя — спрайт, но его краски в палитре нужны
            if n in FAM: subprocess.check_call([exe, os.path.join(OUT, n + '.lit.raw'), n, str(SS)])
            if n not in FAM and n not in KIN: subprocess.check_call([sq, raw, str(w), str(h), str(NPAL.get(n, 4)), '.6', raw + '.q', '1', '.5', '-', SEAM]); (NPAL.get(n, 4) > 1 and own_fire(n)); open(raw + '.md5', 'w').write(key)
            else: late[n] = (raw + '.md5', key)
    for b in {KIN.get(n, n) for n in late}: stack(b)
    for f, key in late.values(): open(f, 'w').write(key)
    def load(a):
        n, w, h = a[0], int(a[1]), int(a[2]); np_ = NPAL.get(n, 4); raw = np.fromfile(os.path.join(OUT, n + '.raw'), np.uint8).reshape(h, w, 3); b = open(os.path.join(OUT, n + '.raw.q'), 'rb').read()
        i = np.frombuffer(b[:w * h], np.uint8).reshape(h, w).copy(); tp = np.frombuffer(b[w * h:w * h + w * h // 64], np.uint8).reshape(h // 8, w // 8); p = np.frombuffer(b[w * h + w * h // 64:], '>u2').reshape(-1, 16).copy()
        if np_ == 1:
            m, o = opaque(i, raw); c = pal_rgb([int(v) for v in p[0]]); used = np.bincount(i[m], minlength=16)[1:]; k = int(used.argmin()) + 1; d = ((c - c[k]) ** 2).sum(1); d[[0, k]] = 1e9; i[i == k] = d.argmin(); p[0][k] = 0; i[o & (i == 0)] = k; i[~o] = 0; lu = pal_rgb([int(v) for v in p[0]]).sum(1); lu[0] = -1; b1 = int(lu.argmax()); o2 = [0] + [j for j in range(1, 16) if j not in (k, b1)]; o2.insert(1, k); o2.insert(4, b1); inv = np.argsort(o2); i = inv[i].astype(np.uint8); p[0] = p[0][o2]
        P = np.array([pal_rgb([int(v) for v in q]) for q in p]); rgb = P[np.repeat(np.repeat(tp, 8, 0), 8, 1), i].astype(np.uint8)
        return n, w, h, np_, i, tp, p, rgb, raw
    over = {}
    def cover(n, bk, mp, i, tp):
        """кто стоит перед живым огнём: закрытая целиком клетка получает старший приоритет, закрытая частью — накладку на слой A"""
        f = os.path.join(OUT, n + '.raw.front')
        if n not in FAM or not os.path.exists(f): return
        m = np.fromfile(f, np.uint8).reshape(i.shape); o = over[n] = []; w = i.shape[1] // 8
        for y in range(i.shape[0] // 8):
            for x in range(w):
                q = m[y * 8:y * 8 + 8, x * 8:x * 8 + 8]
                if not (q == 2).any(): continue
                if not (q == 1).any(): mp[y * w + x] |= 0x8000; continue
                o.append((y << 8 | x, bk.word(tiles_of(np.where(q == 2, i[y * 8:y * 8 + 8, x * 8:x * 8 + 8], 0).astype(np.uint8))[0], int(tp[y, x])) | 0x8000))
    def pack(a):
        n, w, h, np_, i, tp, p, rgb, raw = load(a); bk = TileBank(zero=np_ == 1); cut = lambda i, tp: list(zip(tiles_of(i), (int(v) for v in tp.flat))); mp = [bk.word(*t) for t in cut(i, tp)]; cover(n, bk, mp, i, tp); d = bk.data(); ch = [lz_pack(d[k:k + CHUNK]) for k in range(0, len(d), CHUNK)]; nt = len(bk.tiles); pw = b''.join(words([int(v) for v in q]) for q in p); even = lambda q: q + (b'\0' if len(q) & 1 else b''); dim = [w // 8, h // 8, np_]
        body = [even(lz_pack(words(mp)))] + [even(q) for q in ch]; hs = 12 + 4 * len(body); at = [hs + len(pw) + sum(map(len, body[:k])) for k in range(len(body))]; blob = words(dim + [nt, len(ch), 0]) + b''.join(struct.pack('>I', v) for v in at) + pw + b''.join(body); out = [(n, blob, nt, rgb, raw)]; kin = []
        for v in FAM.get(n, []):                 # родня: своя карта, чужие куски и ещё один — с новыми тайлами
            _, _, _, _, i2, tp2, _, rgb2, raw2 = load((v, w, h)); eq = same(raw, raw2).flat; m2 = [mp[k] if eq[k] else bk.word(*t) for k, t in enumerate(cut(i2, tp2))]; ex = bk.tiles[nt:]; base = len(blob); m = even(lz_pack(words(m2))); x = even(lz_pack(b''.join(ex))) if ex else b''; k = len(ch) + (len(ex) > 0); o = 12 + 4 * (1 + k) + len(pw); assert len(ex) <= 640 and nt + len(ex) <= MAXT, (v, nt, len(ex))
            blob += words(dim + [nt + len(ex), k, len(ex)]) + b''.join(struct.pack('>I', q & 0xFFFFFFFF) for q in [o] + [q - base for q in at[1:]] + ([o + len(m)] if ex else [])) + pw + m + x; kin.append('#define SCN_%s (SCN_%s + %d)' % (v, n, base)); out.append((v, b'', nt + len(ex), rgb2, raw2)); bk.idx = {t: q for t, q in bk.idx.items() if q[0] < nt}; del bk.tiles[nt:]
        out[0] = (n, blob, nt, rgb, raw); return out, '\n'.join(kin)
    with ThreadPool(4) as po: q = po.map(pack, [a for a in names if a[0] not in KIN])
    r = [x for o, _ in q for x in o]; res.update({'_kin_' + o[0][0]: k for o, k in q if k})
    # что в картине мерцает: краски, которыми рисован почти только сам огонь
    fire = b''
    for n, _, _, _, _ in sorted(r, key=lambda x: [a[0] for a in names].index(x[0])): fire += words(hot(n))
    res['SCN_FIRE'] = fire
    # где в картине горит живой огонь: до восьми пар (вид << 9 | x, y) — середина основания пламени
    spot = []
    for n, w, _ in names:
        f = os.path.join(OUT, n + '.raw.pos'); l = [[int(v) for v in s.split()] for s in open(f)] if os.path.exists(f) else []; assert len(l) <= 8, n
        spot += sum(([k << 9 | x, y] for k, x, y in l + [[0, 0, 0]] * (8 - len(l))), [])
    res['SCN_SPOT'] = words(spot); at = len(names); idx = []; lst = []      # накладки: сперва по слову на картину (0 — нет), потом списки «сколько; клетка y << 8 | x, слово»
    for n, _, _ in names: o = over.get(n); idx.append(at + len(lst) if o else 0); lst += [len(o)] + [v for c in o for v in c] if o else []
    res['SCN_OVER'] = words(idx + lst)
    B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16. + 1 / 32.; tot = 0
    for n, blob, nt, rgb, raw in r:
        res.update({'SCN_' + n: blob} if blob else {}); tot += len(blob); Image.fromarray(rgb).save(os.path.join(PREV, 'scene_%s.png' % n)); info.append('%s:%d/%dK' % (n, nt, len(blob) // 1024))
        if n in NEWS: # фото для газеты: серая печать, 112x80; на снимке пламя — нарисованное
            if n in FAM: raw = np.fromfile(os.path.join(OUT, n + '.lit.raw'), np.uint8).reshape(raw.shape)
            x, y = NEWS[n]; c = raw[y:y + 160, x:x + 224].astype(float) @ [.3, .59, .11]; c = c.reshape(80, 2, 112, 2).mean((1, 3)); lo, hi = np.percentile(c, [3, 97]); c = np.clip((c - lo) / (hi - lo), 0, 1) ** .9 * 3.999; f = c - np.floor(c); ix = np.clip(np.floor(c) + (np.clip((f - .5) * 1.5 + .5, 0, 1) > np.tile(B4, (20, 28))), 0, 4).astype(int); res['NEWS_' + n] = lz_pack(b''.join(tiles_of(7 + ix))); tot += len(res['NEWS_' + n])
    res['_scn'] = '#define SCENE_LIST ' + ' '.join('X(%s)' % n for n, _, _ in names); res['_news'] = '#define NEWS_LIST ' + ' '.join('X(%s)' % n for n, _, _ in names if n in NEWS)
    pts = [l.split() for l in subprocess.check_output([exe, 'x', '@'], text=True).splitlines()]; res['_mpt'] = '#define MAP_PTS ' + ', '.join('{%s, %s}' % (x, y) for _, x, y in pts) + '\nenum { ' + ', '.join('MPT_' + n for n, _, _ in pts) + ' };'
    save_res('scenes', res); print('scenes: %d картин, %d КБ, заново %s;' % (len(names), tot // 1024, ','.join(todo) or 'ничего'), ' '.join(info))
if __name__ == '__main__': main()
