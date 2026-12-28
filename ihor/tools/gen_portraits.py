"""gen_portraits.py — лица разговоров (art/portraits.cpp): обжиг, подбор 15 цветов из 512 на лицо, упаковка в тайлы."""
import subprocess
from multiprocessing import Pool
from mdart import *
from quant import fit_palette, dither, _WORD, _ALL, lab, _B4
exe = os.path.join(BUILD, 'portraits'); raw = os.path.join(BUILD, 'portraits.raw'); N = 48
_GR = np.array([(r, g, b) for b in range(8) for g in range(8) for r in range(8)])
def near(c):
    return _WORD[int(((lab(_ALL) - lab(np.array(c, float))) ** 2).sum(1).argmin())]
def backdrop(c0, c1, cx=.40, cy=.36):
    """фон: три ступени одного тона с растром на границах — как рисовали руками"""
    a = np.array([int(c0[i:i + 2], 16) for i in (0, 2, 4)], float); b = np.array([int(c1[i:i + 2], 16) for i in (0, 2, 4)], float)
    w = []
    for t in (0, .5, 1):
        k = near(a + (b - a) * t)
        if k in w: k = near((a + (b - a) * t) * (.8 if t == 0 else 1.25) + (4 if t else 0))
        w.append(k)
    y, x = np.mgrid[0:N, 0:N]; v = np.clip(1.12 - np.hypot(x / N - cx, y / N - cy) * 1.5, 0, 1) * 2.35
    th = np.tile(_B4, (12, 12)) + .47; fr = v - np.floor(v); fr = np.clip((fr - .5) * 2.2 + .5, 0, 1); ix = np.floor(v) + (fr > th)
    return w, np.clip(ix, 0, 2).astype(int)
def one(a):
    i, d, c0, c1 = a; bw, bi = backdrop(c0, c1); rgb = d[..., :3].astype(float); al = d[..., 3] / 255.
    bgc = pal_rgb(bw)[bi]; px = []; wt = al > .5
    core = np.zeros((N, N), bool); core[8:42, 9:40] = True
    for f in range(3): px += [rgb[f][wt[f]], rgb[f][wt[f] & core]]
    p = fit_palette(np.concatenate(px), 12, seed=i, fixed=bw); pal = bw + p; prgb = pal_rgb(pal); out = []
    for f in range(3):
        ix = dither(rgb[f], prgb, .30); ix = np.where(al[f] > .5, ix, bi) + 1; out.append(ix)
    return pal, out
if __name__ == '__main__':
    subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', os.path.join(ROOT, 'art', 'portraits.cpp'), '-o', exe], stderr=subprocess.DEVNULL)
    subprocess.check_call([exe, raw])
    rows = [l.split() for l in open(raw + '.txt')]; d = np.fromfile(raw, np.uint8).reshape(len(rows), 3, N, N, 4)
    with Pool(4) as po: res = po.map(one, [(i, d[i], r[1], r[2]) for i, r in enumerate(rows)], chunksize=1)
    gfx = b''; pals = []; prev = np.zeros((N * 4, N * 12, 3), np.uint8)
    for i, (pal, fr) in enumerate(res):
        pals += [0] + pal; rgb = pal_rgb(pal)
        for f in range(3): gfx += b''.join(tiles_of(fr[f]))
        y, x = i // 6 * N, i % 6 * N * 2; prev[y:y + N, x:x + N] = rgb[fr[0] - 1]; prev[y:y + N, x + N:x + 2 * N] = rgb[fr[1] - 1]
    Image.fromarray(prev).resize((prev.shape[1] * 3, prev.shape[0] * 3), Image.NEAREST).save(os.path.join(PREV, 'portraits.png'))
    save_res('portraits', {'PORT_GFX': gfx, 'PORT_PAL': words(pals)})
    print('portraits: %d лиц, %d КБ' % (len(rows), len(gfx) // 1024))
