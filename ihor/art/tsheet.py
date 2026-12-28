"""tsheet.py — проба местности: случайная карта в каждом биоме"""
import sys
import numpy as np
from PIL import Image
sys.path.insert(0, '../tools')
from mdart import hexpal, pal_rgb
BPAL = ['000 020 130 241 362 310 531 753 223 445 776 013 124 357 750 000',   # луга
        '000 210 421 532 643 200 311 653 212 434 775 013 124 346 750 000',   # красная степь
        '000 134 356 667 777 211 432 654 123 345 776 012 124 357 750 000',   # снег
        '000 011 121 231 352 210 421 542 122 334 665 021 132 354 750 000',   # топи
        '000 201 412 523 645 200 411 644 312 534 776 301 412 634 750 000',   # плоть
        '000 112 223 334 445 210 421 643 123 345 776 013 124 357 750 000']   # город
def load(path):
    d = np.fromfile(path, np.uint8).reshape(-1, 16, 16); out = [{} for _ in range(6)]
    for i, l in enumerate(open(path + '.txt')):
        b, n = l.split(); out[int(b)][n] = d[i]
    return out
def blob(rng, w, h, k, it=3):
    a = rng.random((h, w)) < k
    for _ in range(it):
        p = np.pad(a, 1, mode='edge').astype(int); s = sum(p[1 + dy:h + 1 + dy, 1 + dx:w + 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)); a = s >= 5
    return a
def demo(T, seed, W=26, H=13):
    rng = np.random.default_rng(seed); cls = np.zeros((H + 1, W + 1), int); t = blob(rng, W + 1, H + 1, .47); cls[t] = 3; q = blob(rng, W + 1, H + 1, .42) & (cls == 0); cls[q] = 2; r = blob(rng, W + 1, H + 1, .45) & (cls == 0); cls[r] = 4; s = blob(rng, W + 1, H + 1, .52) & (cls == 0); cls[s] = 1
    # в клетке не больше двух классов: лишние углы — в покров
    ch = True
    while ch:
        ch = False
        for y in range(H):
            for x in range(W):
                v = {cls[y, x], cls[y, x + 1], cls[y + 1, x], cls[y + 1, x + 1]} - {0}
                if len(v) > 1:
                    m = min(v)
                    for yy in (y, y + 1):
                        for xx in (x, x + 1):
                            if cls[yy, xx] == m: cls[yy, xx] = 0; ch = True
    im = np.zeros((H * 16, W * 16), np.uint8); nm = {1: 'SOFT', 2: 'WATER', 3: 'TREE', 4: 'ROCK'}; full = np.zeros((H, W), bool)
    for y in range(H):
        for x in range(W):
            c = [cls[y, x], cls[y, x + 1], cls[y + 1, x], cls[y + 1, x + 1]]; k = max(c); b = sum((1 << i) for i in range(4) if c[i] == k)
            if k == 0: n = 'BASE%d' % rng.integers(4) if rng.random() < .82 else 'DECOR%d' % rng.integers(8)
            else:
                n = nm[k] + str(b)
                if b == 15:
                    if k == 1: full[y, x] = True; n = rng.choice(['SOFT15', 'SOFT15', 'SOFT_B', 'SOFT_C'])
                    if k == 2: n = rng.choice(['WATER15', 'WATER_B'])
                    if k == 3: n = rng.choice(['TREE15', 'TREE_B', 'TREE_C'])
                    if k == 4: n = rng.choice(['ROCK15', 'ROCK_B'])
            im[y * 16:y * 16 + 16, x * 16:x * 16 + 16] = T[n]
    ic = full & (rng.random((H, W)) < .7); p = np.pad(ic, 1)
    for y in range(H):
        for x in range(W):
            if ic[y, x]: b = p[y, x + 1] * 1 + p[y + 1, x + 2] * 2 + p[y + 2, x + 1] * 4 + p[y + 1, x] * 8; im[y * 16:y * 16 + 16, x * 16:x * 16 + 16] = T['ICHOR%d' % b]
    return im
if __name__ == '__main__':
    T = load(sys.argv[1]); sc = int(sys.argv[3]) if len(sys.argv) > 3 else 2; bs = [int(c) for c in sys.argv[4]] if len(sys.argv) > 4 else range(6)
    rows = []
    for b in bs: p = pal_rgb(hexpal(BPAL[b])).astype(np.uint8); rows.append(p[demo(T[b], 5 + b)])
    if len(rows) > 1:
        if len(rows) & 1: rows.append(rows[-1] * 0)
        im = np.concatenate([np.concatenate(rows[i:i + 2], 1) for i in range(0, len(rows), 2)], 0)
    else: im = rows[0]
    Image.fromarray(im).resize((im.shape[1] * sc, im.shape[0] * sc), Image.NEAREST).save(sys.argv[2]); print(im.shape)
