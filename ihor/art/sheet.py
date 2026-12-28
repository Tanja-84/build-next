"""sheet.py — контактный лист юнитов: python3 sheet.py units.raw out.png [подстрока[,подстрока]] [масштаб] [колонок]"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from mdart import hexpal, pal_rgb
UNI = '000 001 223 445 776 310 521 753 130 362 761'
TEAMS = ['410 630 752', '013 135 367', '300 611 744', '402 613 745', '213 425 647', '022 044 266', '333 555 666']
def pal(t): return pal_rgb(hexpal(UNI + ' ' + TEAMS[t] + ' 742 267'))
def load(path):
    d = np.fromfile(path, np.uint8); out = []; o = 0
    for l in open(path + '.txt'):
        n, *v = l.split(); s, nw, na, nd, t, nd5 = map(int, v)
        k = nd5 * (nw + na) + nd
        out.append((n, s, nw, na, nd, t, d[o:o + k * s * s].reshape(k, s, s), nd5)); o += k * s * s
    return out
if __name__ == '__main__':
    us = load(sys.argv[1]); flt = sys.argv[3].split(',') if len(sys.argv) > 3 else ['']; sc = int(sys.argv[4]) if len(sys.argv) > 4 else 3; cols = int(sys.argv[5]) if len(sys.argv) > 5 else 2
    us = [u for u in us if any(f in u[0] for f in flt)]
    cells = []
    for (n, s, nw, na, nd, t, a, dr5) in us:
        nf = nw + na
        if dr5 == 1: seq = list(a)
        else: seq = [a[d * nf] for d in (4, 3, 2, 1, 0)] + [a[2 * nf + 1], a[3 * nf + nw // 2 + (1 if nw > 2 else 0)]]
        if na and dr5 == 5: seq += [a[4 * nf + nw], a[2 * nf + nw + na - 1]]
        if dr5 == 5:
            for i in range(nd): seq.append(a[5 * nf + i])
        seq = seq[:11]; H = max(s, 24); im = np.zeros((H, sum(q.shape[1] for q in seq), 3), np.uint8); im[:] = (96, 124, 58); x = 0; p = pal(t)
        for q in seq:
            m = q > 0; sub = im[H - s:H, x:x + s]; sub[m] = p[q[m]]; x += s
        cells.append((n, im))
    colw = max(c[1].shape[1] for c in cells) * sc + 8; rows = [cells[i:i + cols] for i in range(0, len(cells), cols)]
    hh = [max(c[1].shape[0] for c in r) * sc + 14 for r in rows]
    o = Image.new('RGB', (colw * cols, sum(hh)), (30, 30, 34)); dr = ImageDraw.Draw(o); y = 0
    for r, h in zip(rows, hh):
        for i, (n, im) in enumerate(r):
            o.paste(Image.fromarray(im).resize((im.shape[1] * sc, im.shape[0] * sc), Image.NEAREST), (i * colw, y + 12)); dr.text((i * colw + 2, y), n, fill=(255, 255, 255))
        y += h
    o.save(sys.argv[2]); print(o.size)
