"""bsheet.py — контактный лист зданий"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw
from sheet import pal
def load(path):
    d = np.fromfile(path, np.uint8); o = 0; out = []
    for l in open(path + '.txt'):
        n, *v = l.split(); f, w, h, ov = map(int, v); W, H = w * 16, h * 16 + ov * 8
        out.append((n, f, w, h, ov, d[o:o + W * H].reshape(H, W))); o += W * H
    return out
if __name__ == '__main__':
    bs = [b for b in load(sys.argv[1]) if 'WALL' not in b[0]]; sc = int(sys.argv[3]) if len(sys.argv) > 3 else 3
    if len(sys.argv) > 4: bs = [b for b in bs if any(b[0].startswith(q) for q in sys.argv[4].split(','))]
    rows = {}
    for b in bs: rows.setdefault(b[1], []).append(b)
    ims = []
    for f, r in rows.items():
        H = max(b[5].shape[0] for b in r) + 4; W = sum(b[5].shape[1] + 4 for b in r); im = np.zeros((H, W, 3), np.uint8); im[:] = (96, 124, 58); x = 2; p = pal(f)
        for b in r:
            a = b[5]; m = a > 0; sub = im[H - 2 - a.shape[0]:H - 2, x:x + a.shape[1]]; sub[m] = p[a[m]]; x += a.shape[1] + 4
        ims.append(im)
    W = max(i.shape[1] for i in ims); H = sum(i.shape[0] for i in ims); o = np.zeros((H, W, 3), np.uint8); y = 0
    for i in ims: o[y:y + i.shape[0], :i.shape[1]] = i; y += i.shape[0]
    Image.fromarray(o).resize((W * sc, H * sc), Image.NEAREST).save(sys.argv[2]); print(W * sc, H * sc)
