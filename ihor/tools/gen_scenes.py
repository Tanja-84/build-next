"""gen_scenes.py — большие картины (art/scenes.cpp): трассировка, подбор палитр, тайлы, упаковка кусками по 20 КБ.
Картина пересчитывается, только если изменились её раздел или общая часть."""
import hashlib, re, subprocess, sys
from multiprocessing.pool import ThreadPool
from mdart import *
ART = os.path.join(ROOT, 'art'); OUT = os.path.join(BUILD, 'art'); os.makedirs(OUT, exist_ok=True)
SS = 3; NPAL = {'TITLE': 3, 'MAP': 3, 'LOGO': 1, 'KOTEL': 1}; USES = {'BODY': ['MAP'], 'KOTEL': ['LOGO']}; CHUNK = 20480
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
def main():
    exe = build('scenes', ['scenes.cpp', 'scene.h', 'units.cpp', 'buildings.cpp', 'portraits.cpp', 'figures.h', 'kiln.h']); sq = build('squant', ['squant.cpp'])
    s = rd('scenes.cpp'); parts = re.split(r'^//@(\w+).*$', s, flags=re.M); sec = {parts[k]: parts[k + 1] for k in range(1, len(parts) - 1, 2)}; g = sec['TITLE']; common = parts[0] + ''.join(rd(f) for f in ('scene.h', 'units.cpp', 'buildings.cpp', 'portraits.cpp', 'figures.h', 'kiln.h', 'squant.cpp'))
    names = [l.split() for l in subprocess.check_output([exe, 'x', '?'], text=True).splitlines()]; todo = []; res = {}; info = []
    for n, w, h in names:
        w, h = int(w), int(h); key = hashlib.md5((common + sec[n] + ''.join(sec[u] for u in USES.get(n, [])) + str((SS, NPAL.get(n, 4)))).encode()).hexdigest(); raw = os.path.join(OUT, n + '.raw')
        if not (os.path.exists(raw + '.md5') and open(raw + '.md5').read() == key): subprocess.check_call([exe, raw, n, str(SS)]); subprocess.check_call([sq, raw, str(w), str(h), str(NPAL.get(n, 4)), '.6', raw + '.q']); open(raw + '.md5', 'w').write(key); todo.append(n)
    def pack(a):
        n, w, h = a[0], int(a[1]), int(a[2]); np_ = NPAL.get(n, 4); raw = np.fromfile(os.path.join(OUT, n + '.raw'), np.uint8).reshape(h, w, 3); b = open(os.path.join(OUT, n + '.raw.q'), 'rb').read()
        i = np.frombuffer(b[:w * h], np.uint8).reshape(h, w).copy(); tp = np.frombuffer(b[w * h:w * h + w * h // 64], np.uint8).reshape(h // 8, w // 8); p = np.frombuffer(b[w * h + w * h // 64:], '>u2').reshape(-1, 16).copy()
        if np_ == 1:
            m, o = opaque(i, raw); c = pal_rgb([int(v) for v in p[0]]); used = np.bincount(i[m], minlength=16)[1:]; k = int(used.argmin()) + 1; d = ((c - c[k]) ** 2).sum(1); d[[0, k]] = 1e9; i[i == k] = d.argmin(); p[0][k] = 0; i[o & (i == 0)] = k; i[~o] = 0; lu = pal_rgb([int(v) for v in p[0]]).sum(1); lu[0] = -1; b1 = int(lu.argmax()); o2 = [0] + [j for j in range(1, 16) if j not in (k, b1)]; o2.insert(1, k); o2.insert(4, b1); inv = np.argsort(o2); i = inv[i].astype(np.uint8); p[0] = p[0][o2]
        bk = TileBank(zero=np_ == 1); mp = [bk.word(t, int(tp[k // (w // 8), k % (w // 8)])) for k, t in enumerate(tiles_of(i))]; d = bk.data(); ch = [lz_pack(d[k:k + CHUNK]) for k in range(0, len(d), CHUNK)]; body = [lz_pack(words(mp))] + ch
        head = words([w // 8, h // 8, np_, len(bk.tiles), len(ch), 0]); off = len(head) + 4 * len(body) + 32 * np_; o = b''; blob = b''
        for q in body: o += struct.pack('>I', off + len(blob)); blob += q + (b'\0' if len(q) & 1 else b'')
        P = np.array([pal_rgb([int(v) for v in q]) for q in p]); rgb = P[np.repeat(np.repeat(tp, 8, 0), 8, 1), i].astype(np.uint8)
        return n, head + o + b''.join(words([int(v) for v in q]) for q in p) + blob, len(bk.tiles), rgb, raw
    with ThreadPool(4) as po: r = po.map(pack, names)
    B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16. + 1 / 32.; tot = 0
    for n, blob, nt, rgb, raw in r:
        res['SCN_' + n] = blob; tot += len(blob); Image.fromarray(rgb).save(os.path.join(PREV, 'scene_%s.png' % n)); info.append('%s:%d/%dK' % (n, nt, len(blob) // 1024))
        if n in NEWS: # фото для газеты: серая печать, 112x80
            x, y = NEWS[n]; c = raw[y:y + 160, x:x + 224].astype(float) @ [.3, .59, .11]; c = c.reshape(80, 2, 112, 2).mean((1, 3)); lo, hi = np.percentile(c, [3, 97]); c = np.clip((c - lo) / (hi - lo), 0, 1) ** .9 * 3.999; f = c - np.floor(c); ix = np.clip(np.floor(c) + (np.clip((f - .5) * 1.5 + .5, 0, 1) > np.tile(B4, (20, 28))), 0, 4).astype(int); res['NEWS_' + n] = lz_pack(b''.join(tiles_of(7 + ix))); tot += len(res['NEWS_' + n])
    res['_scn'] = '#define SCENE_LIST ' + ' '.join('X(%s)' % n for n, _, _ in names); res['_news'] = '#define NEWS_LIST ' + ' '.join('X(%s)' % n for n, _, _ in names if n in NEWS)
    pts = [l.split() for l in subprocess.check_output([exe, 'x', '@'], text=True).splitlines()]; res['_mpt'] = '#define MAP_PTS ' + ', '.join('{%s, %s}' % (x, y) for _, x, y in pts) + '\nenum { ' + ', '.join('MPT_' + n for n, _, _ in pts) + ' };'
    save_res('scenes', res); print('scenes: %d картин, %d КБ, заново %s;' % (len(names), tot // 1024, ','.join(todo) or 'ничего'), ' '.join(info))
if __name__ == '__main__': main()
