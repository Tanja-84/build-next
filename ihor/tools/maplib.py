"""maplib.py — рисование карт: углы клеток несут класс (0 земля, 1 рыхлая, 2 вода, 3 лес, 4 скала), клетки выводятся сами."""
import json, math
import numpy as np
from mdart import *
IDS = {n: i for i, n in enumerate(json.load(open(os.path.join(BUILD, 'cells.json'))))}
G, SOFT, WATER, TREE, ROCK = range(5)
NM = {1: 'SOFT', 2: 'WATER', 3: 'TREE', 4: 'ROCK'}
PRI = {2: 4, 4: 3, 3: 2, 1: 1}
BIOME = dict(meadow=0, steppe=1, snow=2, swamp=3, flesh=4, city=5)

class Map:
    def __init__(s, name, w, h, biome, seed, title=''):
        s.name, s.w, s.h, s.biome = name, w, h, biome
        s.rng = np.random.default_rng(seed); s.c = np.zeros((h + 1, w + 1), int); s.ov = {}; s.pts = {}; s.ich = np.zeros((h, w), bool); s.lock = np.zeros((h + 1, w + 1), bool)
        yy, xx = np.mgrid[0:h + 1, 0:w + 1]; s.xx, s.yy = xx, yy
        s.n = s.field(5.0); s.n2 = s.field(2.6)
    def field(s, scale):
        """гладкий шум -1..1"""
        gh, gw = int(s.h / scale) + 4, int(s.w / scale) + 4; g = s.rng.random((gh, gw)) * 2 - 1
        x = s.xx / scale + 1; y = s.yy / scale + 1; ix, iy = x.astype(int), y.astype(int); fx, fy = x - ix, y - iy; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
        return (g[iy, ix] * (1 - fx) + g[iy, ix + 1] * fx) * (1 - fy) + (g[iy + 1, ix] * (1 - fx) + g[iy + 1, ix + 1] * fx) * fy
    def _set(s, m, k):
        m = m & ~s.lock; s.c[m] = k
    def disk(s, x, y, r, k, rough=1.2): s._set(np.hypot(s.xx - x, s.yy - y) + s.n2 * rough < r, k); return s
    def ell(s, x, y, rx, ry, k, rough=.2): s._set(np.hypot((s.xx - x) / rx, (s.yy - y) / ry) + s.n2 * rough < 1, k); return s
    def rect(s, x0, y0, x1, y1, k): s._set((s.xx >= x0) & (s.xx <= x1) & (s.yy >= y0) & (s.yy <= y1), k); return s
    def path(s, pts, width, k, rough=.8, only=None):
        d = np.full(s.c.shape, 99.)
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            vx, vy = x1 - x0, y1 - y0; L = vx * vx + vy * vy or 1; t = np.clip(((s.xx - x0) * vx + (s.yy - y0) * vy) / L, 0, 1); d = np.minimum(d, np.hypot(s.xx - x0 - t * vx, s.yy - y0 - t * vy))
        m = d + s.n2 * rough < width / 2
        if only is not None: m &= np.isin(s.c, only)
        s._set(m, k); return s
    def noise(s, k, dens, on=(0,), f=None, keep=()):
        """засеять класс пятнами; keep — [(x, y, r)] не трогать"""
        q = s.field(4.2) * .7 + s.field(2.1) * .45; m = q > np.quantile(q, 1 - dens); m &= np.isin(s.c, on)
        for x, y, r in keep: m &= np.hypot(s.xx - x, s.yy - y) > r
        s._set(m, k); return s
    def clear(s, x, y, r, rough=.6): return s.disk(x, y, r, 0, rough)
    def border(s, k, t=1.6, rough=1.4): d = np.minimum(np.minimum(s.xx, s.w - s.xx), np.minimum(s.yy, s.h - s.yy)); s._set(d + s.n2 * rough < t, k); return s
    def vein(s, x, y, r, dens=.75):
        """поле ихора: рыхлая земля и жила на ней"""
        s.disk(x, y, r + 1.3, SOFT, .9); q = s.n2[:-1, :-1] * .25 + s.rng.random((s.h, s.w)) * .35; d = np.hypot(s.xx[:-1, :-1] + .5 - x, s.yy[:-1, :-1] + .5 - y) / r
        s.ich |= (d + q * .8 < dens + .25) & (d < 1.05); return s
    def bridge(s, x, y, n, vert=False, wide=2):
        for i in range(n):
            for j in range(wide): s.ov[(x + j, y + i) if vert else (x + i, y + j)] = 'BRIDGE_V' if vert else 'BRIDGE_H'
        return s
    def pt(s, name, x, y): s.pts[name] = (x, y); return s
    def fix(s):
        ch = True; c = s.c
        while ch:
            ch = False
            for y in range(s.h):
                for x in range(s.w):
                    v = {c[y, x], c[y, x + 1], c[y + 1, x], c[y + 1, x + 1]} - {0}
                    if len(v) > 1:
                        lo = min(v, key=lambda k: PRI[k])
                        for yy in (y, y + 1):
                            for xx in (x, x + 1):
                                if c[yy, xx] == lo: c[yy, xx] = 0; ch = True
    def build(s):
        s.fix(); c = s.c; out = np.zeros((s.h, s.w), np.uint8); r = s.rng; full = (c[:-1, :-1] == 1) & (c[1:, :-1] == 1) & (c[:-1, 1:] == 1) & (c[1:, 1:] == 1); ic = np.pad(s.ich & full, 1); s.nich = int((s.ich & full).sum())
        for y in range(s.h):
            for x in range(s.w):
                q = [c[y, x], c[y, x + 1], c[y + 1, x], c[y + 1, x + 1]]; k = max(q); b = sum(1 << i for i in range(4) if q[i] == k and k)
                if (x, y) in s.ov: n = s.ov[(x, y)]
                elif k == 0: n = 'BASE%d' % r.integers(4) if r.random() < .84 else 'DECOR%d' % r.choice([0, 0, 1, 1, 2, 2, 3, 4, 5, 7])
                elif ic[y + 1, x + 1]: n = 'ICHOR%d' % (ic[y, x + 1] + ic[y + 1, x + 2] * 2 + ic[y + 2, x + 1] * 4 + ic[y + 1, x] * 8); n = 'ICHOR_Q' if n == 'ICHOR15' and (x ^ y * 2) & 1 else n
                else:
                    n = NM[k] + str(b)
                    if b == 15: n = r.choice({1: ['SOFT15', 'SOFT15', 'SOFT_B', 'SOFT_C'], 2: ['WATER15', 'WATER15', 'WATER_B'], 3: ['TREE15', 'TREE_B', 'TREE_C'], 4: ['ROCK15', 'ROCK_B']}[k])
                out[y, x] = IDS[n]
        s.cells = out; return out

def props():
    import pickle; return np.frombuffer(pickle.load(open(os.path.join(RES, 'terrain.res'), 'rb'))['CELL_PROP'], np.uint8)
def passable(m, kind='foot'):
    p = props()[m.cells]; ok = ((p & 1) != 0) & ((p & 96) == 0) if kind == 'foot' else ((p & 2) != 0) | (p == 0) if kind == 'ship' else ((p & 1) != 0) & ((p & 64) == 0) | ((p & 32) != 0)
    ok = ok.copy(); ok[0, :] = ok[-1, :] = ok[:, 0] = ok[:, -1] = False; return ok
def reach(ok, x, y):
    from collections import deque
    s = np.zeros_like(ok); q = deque([(x, y)]); s[y, x] = ok[y, x]
    while q:
        a, b = q.popleft()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            u, v = a + dx, b + dy
            if 0 <= u < ok.shape[1] and 0 <= v < ok.shape[0] and ok[v, u] and not s[v, u]: s[v, u] = True; q.append((u, v))
    return s
def preview(ms, path, scale=3):
    """миниатюры карт с отметками"""
    from PIL import Image, ImageDraw
    mini = {0: (92, 140, 60), 1: (150, 110, 70), 2: (240, 190, 40), 3: (50, 90, 170), 4: (30, 80, 40), 5: (130, 130, 140)}; import pickle; cm = pickle.load(open(os.path.join(RES, 'terrain.res'), 'rb'))['CELL_MINI']
    W = 4; H = (len(ms) + W - 1) // W; im = Image.new('RGB', (W * 66 * scale, H * 72 * scale)); d = ImageDraw.Draw(im)
    for i, m in enumerate(ms):
        ox, oy = (i % W) * 66 * scale, (i // W) * 72 * scale
        for y in range(m.h):
            for x in range(m.w): d.rectangle([ox + x * scale, oy + y * scale, ox + x * scale + scale - 1, oy + y * scale + scale - 1], fill=mini[cm[m.cells[y, x]]])
        for n, (x, y) in m.pts.items(): d.rectangle([ox + x * scale - 1, oy + y * scale - 1, ox + x * scale + scale, oy + y * scale + scale], fill=(255, 0, 0)); d.text((ox + x * scale + 4, oy + y * scale - 5), n, fill=(255, 255, 255))
        d.text((ox + 4, oy + m.h * scale + 1), m.name, fill=(255, 255, 0))
    im.save(path)
