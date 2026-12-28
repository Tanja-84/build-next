"""gen_flame.py — живое пламя: 16 кадров по кругу, четыре тона. У костра — большое (32x48), под котлом (24x16) и факел (8x16);
для пожаров вдали — два средних (24x32), малое (16x24) и огонёк (8x16).
Тона — краски 12..15 строки 3: туда их сажает gen_scenes.py в палитрах всех лагерей, поэтому кадр едет в видеопамять прямо из картриджа."""
from mdart import *
NF = 16; SS = 4
def tongue(X, Y, x0, w, h, lean, p, n, t, sc=1.0, sh=1.0):
    """язык: сколько до края, 1 — на оси, 0 — край. Волна бежит вверх целое число раз за круг"""
    tau = 2 * np.pi; H = h * sh * (1 + .15 * np.sin(tau * n * t + p) + .06 * np.sin(tau * (n + 1) * t + p * 2.3)); u = np.clip(Y / H, 0, 1); body = np.where(u < .22, .60 + .40 * np.sqrt(u / .22), np.maximum(1 - (np.maximum(u - .22, 0) / .78) ** 1.25, 0) ** .85)
    cx = x0 + lean * np.sin(tau * t + p) * u ** 1.5 * w + w * .55 * np.sin(tau * (.95 * u - n * t) + p) * u ** 1.1; r = 1 - np.abs(X - cx) / np.maximum(w * sc * body, 1e-3); return np.where((Y < 0) | (Y > H), -1, r)
def frame(W, H, T, t, licks=()):
    y, x = np.mgrid[0:H * SS, 0:W * SS]; X = (x + .5) / SS - W / 2; Y = H - (y + .5) / SS - H * .10 * (2 * X / W) ** 2; lay = []       # низ пламени круглый: оно стоит на углях
    for sc, sh in ((1.0, 1.0), (.66, .70), (.40, .46)):
        q = np.full(X.shape, -1.0)
        for k in T if sc > .5 else T[-1:] + [max(T, key=lambda k: k[2])]: q = np.maximum(q, tongue(X, Y, *k, t, sc, sh))
        if sc == 1.0:
            for x0, y0, r, s, life in licks:   # оторвался язычок — летит и гаснет
                a = (t - s) % 1.0
                if a < life: a /= life; rr = r * (1 - a) ** .7; q = np.maximum(q, 1 - np.hypot(X - x0 - 2.2 * np.sin(5 * a + x0), (Y - y0 - 15 * a) * .62) / max(rr, 1e-3))
        lay.append((q > 0).reshape(H, SS, W, SS).mean((1, 3)) > .5)
    o, m, c = lay; p = np.pad(o, 1); ed = o & ~(p[1:-1, :-2] & p[1:-1, 2:] & p[:-2, 1:-1]); i = np.zeros((H, W), np.uint8); i[o] = 2; i[m & o] = 3; i[c & m & o] = 4; i[ed & (i == 2)] = 1; return i
BIG = [(-9.2, 5.2, 18, .5, .4, 2), (-4.2, 6.6, 31, .6, 1.9, 2), (3.0, 7.2, 41, .5, 4.2, 1), (9.4, 5.2, 22, -.5, 2.7, 3), (0, 9.5, 20, .2, 5.5, 2)]; LICK = [(2, 37, 2.6, .10, .34), (-6, 27, 2.2, .55, .30), (6, 30, 2.0, .80, .28)]
POT = [(-6.0, 3.6, 9.5, .5, 1.0, 2), (-.5, 4.6, 14.5, .4, 3.1, 1), (5.4, 3.8, 11, -.5, 5.0, 3), (0, 6.5, 7, .1, 0.3, 2)]; TORCH = [(0, 2.9, 11.5, .5, 1.3, 2), (0, 2.6, 6, .2, 4.0, 1)]
M1 = [(-6.4, 3.6, 13, .5, .9, 3), (-2.2, 4.8, 23, .5, 2.4, 2), (3.0, 4.6, 29, .5, 4.6, 1), (7.0, 3.4, 15, -.5, 1.7, 2), (0, 7.0, 14, .2, 5.2, 2)]; L1 = [(1, 25, 2.0, .15, .34), (-4, 19, 1.7, .60, .30)]          # пожар: выше и уже костра
M2 = [(-6.8, 3.4, 17, .5, 3.6, 2), (-3.0, 4.6, 27, .5, .4, 1), (2.4, 5.0, 20, .6, 2.9, 2), (6.8, 3.6, 24, -.5, 5.1, 3), (0, 7.2, 12, .2, 1.2, 2)]; L2 = [(-4, 23, 2.0, .40, .34), (5, 21, 1.8, .85, .30)]
SM = [(-3.8, 2.6, 11, .5, 1.6, 2), (-.4, 3.8, 21, .5, 3.9, 1), (3.8, 2.7, 14, -.5, 5.3, 3), (0, 4.8, 9, .1, .7, 2)]; L3 = [(1, 17, 1.7, .30, .34)]; TINY = [(0, 2.6, 12, .5, 2.6, 2), (0, 2.4, 6, .2, .8, 1)]
SPARK = [[0, 0, 0, 0x18, 0x18, 0, 0, 0], [0, 0, 0, 0x10, 0, 0, 0, 0]]
def mist():
    """клочья тумана 256x32 по кругу, один бит на точку: прозрачность — сеткой, другой у приставки нет"""
    r = np.random.default_rng(11); y, x = np.mgrid[0:32, 0:256]; f = np.zeros((32, 256))
    for cx in (18, 60, 122, 150, 214):             # пять гряд с просветами, каждая из трёх-четырёх клочьев
        for k in range(int(r.integers(3, 5))):
            a, b, s, ox, cy = r.uniform(10, 26), r.uniform(2.2, 5.0), r.uniform(.35, .75), r.uniform(-20, 20), r.uniform(9, 23); dx = (x - cx - ox + 128) % 256 - 128; f += s * np.exp(-(dx / a) ** 2 * 1.3 - ((y - cy) / b) ** 2 * 1.3)
    e = np.clip(np.minimum(y + .5, 31.5 - y) / 7, 0, 1); f = np.clip(f, 0, 1) * e * .64; B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16. + 1 / 32.
    return np.packbits(f > np.maximum(np.tile(B, (8, 64)), .16), axis=1).tobytes()
def spr(i):
    """порядок тайлов спрайта: столбцами"""
    h, w = i.shape; t = tiles_of(i); return b''.join(t[y * (w // 8) + x] for x in range(w // 8) for y in range(h // 8))
def frames(): return [(frame(32, 48, BIG, k / NF, LICK), frame(24, 16, POT, k / NF), frame(8, 16, TORCH, k / NF)) for k in range(NF)]
def far(): return [(frame(24, 32, M1, k / NF, L1), frame(24, 32, M2, k / NF, L2), frame(16, 24, SM, k / NF, L3), frame(8, 16, TINY, k / NF)) for k in range(NF)]
def main():
    F = frames(); on = lambda i: np.where(i > 0, i + 11, 0).astype(np.uint8); d = b''.join(spr(on(a[:32])) + spr(on(a[32:])) + spr(on(b)) + spr(on(c)) for a, b, c in F)
    d += b''.join(tiles_of(np.array([[(14 - k) if r & (0x80 >> x) else 0 for x in range(8)] for r in s], np.uint8))[0] for k, s in enumerate(SPARK)); G = far(); e = b''.join(spr(on(i)) for f in G for i in f); save_res('flame', {'FLAME_GFX': d, 'FLAME_N': NF, 'FLAME_FAR': e, 'MIST': mist()})
    C = np.array([[24, 20, 34], [206, 52, 0], [255, 144, 0], [255, 230, 40], [255, 250, 190]], np.uint8); S = np.concatenate([np.concatenate([C[a], np.concatenate([C[b], C[np.pad(c, ((0, 0), (8, 8)))], C[np.zeros((16, 24), int)]], 0)], 1) for a, b, c in F], 1); r = S.shape[1] // 2; Image.fromarray(np.concatenate([S[:, :r], S[:, r:]], 0)).resize((r * 4, 384), Image.NEAREST).save(os.path.join(PREV, 'flame.png'))
    cell = lambda i: np.pad(C[np.pad(i, ((32 - i.shape[0], 0), (0, 0)))], ((0, 0), (0, 24 - i.shape[1]), (0, 0)), constant_values=30); Image.fromarray(np.concatenate([np.concatenate([cell(i) for i in f], 0) for f in G], 1)).resize((24 * NF * 4, 512), Image.NEAREST).save(os.path.join(PREV, 'flame_far.png'))
    print('пламя: %d кадров, %d байт' % (NF, len(d) + len(e)))
if __name__ == '__main__': main()
