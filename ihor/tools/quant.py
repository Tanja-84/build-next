"""quant.py — подбор палитры из 512 цветов Mega Drive и раскладка пикселей с упорядоченным растром."""
import numpy as np
from mdart import LV, md_word
_ALL = np.array([(LV[r], LV[g], LV[b]) for b in range(8) for g in range(8) for r in range(8)], float)
_WORD = [md_word(r, g, b) for b in range(8) for g in range(8) for r in range(8)]
_M = np.array([[.35, .55, .10], [.55, -.45, -.10], [.22, .38, -.60]])            # яркость и две цветности
_S = np.array([1.35, .95, .80])
def lab(c):
    c = np.asarray(c, float) / 255.; return (np.sqrt(c * c * .55 + c * .45) @ _M.T) * _S
_ALAB = lab(_ALL)
def fit_palette(px, n, seed=0, fixed=(), it=24, must=()):
    """px (N,3) → n слов CRAM; fixed — уже занятые слова (их тоже можно использовать, но не менять)."""
    rs = np.random.RandomState(seed + 7); q = lab(px)
    if len(q) > 9000: q = q[rs.choice(len(q), 9000, False)]
    fx = np.array([_ALAB[_WORD.index(w)] for w in fixed]).reshape(-1, 3)
    best = None
    for tr in range(3):
        c = [q[rs.randint(len(q))]]
        d = ((q - c[0]) ** 2).sum(1)
        if len(fx): d = np.minimum(d, ((q[:, None] - fx[None]) ** 2).sum(2).min(1))
        while len(c) < n:
            c.append(q[rs.choice(len(q), p=(d + 1e-9) / (d + 1e-9).sum())]); d = np.minimum(d, ((q - c[-1]) ** 2).sum(1))
        c = np.array(c)
        for k in range(it):
            a = np.concatenate([c, fx]) if len(fx) else c; l = ((q[:, None] - a[None]) ** 2).sum(2).argmin(1)
            for j in range(n):
                m = l == j
                if m.any(): c[j] = q[m].mean(0)
                else: c[j] = q[rs.randint(len(q))]
        # к цветам приставки, жадно и без повторов; затем — локальный перебор соседей
        used = [_WORD.index(w) for w in fixed]; idx = []
        for j in range(n):
            o = ((_ALAB - c[j]) ** 2).sum(1).argsort()
            for k in o:
                if k not in idx and k not in used: idx.append(int(k)); break
        def err(ix):
            a = _ALAB[ix + used]; return ((q[:, None] - a[None]) ** 2).sum(2).min(1).mean()
        e = err(idx)
        for rnd in range(3):
            ch = False
            for j in range(n):
                for st in (1, -1, 8, -8, 64, -64):
                    k = idx[j] + st
                    if k < 0 or k > 511 or k in idx or (st in (1, -1) and k // 8 != idx[j] // 8) or (abs(st) == 8 and k // 64 != idx[j] // 64): continue
                    t = list(idx); t[j] = k; e2 = err(t)
                    if e2 < e - 1e-9: idx, e, ch = t, e2, True
            if not ch: break
        if best is None or e < best[0]: best = (e, idx)
    idx = best[1]
    for w in must:                                       # обязательный цвет — вместо самого близкого к нему
        t = _WORD.index(w)
        if t in idx: continue
        j = int(((_ALAB[idx] - _ALAB[t]) ** 2).sum(1).argmin()); idx[j] = t
    idx.sort(key=lambda k: _ALL[k] @ (.3, .59, .11))
    return [_WORD[k] for k in idx]
_B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], float) / 16 - .47
def dither(im, rgb, amt=.6, mask=None):
    """im (H,W,3) 0..255, rgb (K,3) → индексы палитры: на каждую точку два ближайших цвета, выбор по растру 4x4."""
    H, W = im.shape[:2]; q = lab(im.reshape(-1, 3)); p = lab(rgb); d = ((q[:, None] - p[None]) ** 2).sum(2); a = d.argmin(1); d2 = d.copy(); d2[np.arange(len(a)), a] = 9e9
    # второй цвет — тот, что лучше всего даёт смесь; дальние пары запрещены, чтобы растр не рябил
    v = p[None] - p[a][:, None]; vv = (v ** 2).sum(2) + 1e-9; t = ((q[:, None] - p[a][:, None]) * v).sum(2) / vv; t = np.clip(t, 0, .5); r = ((q[:, None] - p[a][:, None] - v * t[..., None]) ** 2).sum(2) + vv * .06; r[np.arange(len(a)), a] = 9e9
    b = r.argmin(1); tt = t[np.arange(len(a)), b]; th = np.tile(_B4, (H // 4 + 1, W // 4 + 1))[:H, :W].ravel()
    near = vv[np.arange(len(a)), b] < .075
    o = np.where(near & (tt * amt * 1.8 > th + .47), b, a)
    return o.reshape(H, W)
