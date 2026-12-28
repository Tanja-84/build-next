"""gen_fly.py — ингредиенты без плашки, для полёта в котёл: перекрашены в ближайшую строку палитры кухни, тайлы столбцами."""
from mdart import *
def lab(c): c = np.asarray(c, float) / 255; c = np.sqrt(c * c * .55 + c * .45); r, g, b = c[..., 0], c[..., 1], c[..., 2]; return np.stack([(.35 * r + .55 * g + .10 * b) * 1.30, (.55 * r - .45 * g - .10 * b) * 1.55, (.22 * r + .38 * g - .60 * b) * .95], -1)
def main():
    nm = open(os.path.join(BUILD, 'icons.raw.txt')).read().split(); ic = np.fromfile(os.path.join(BUILD, 'icons.raw'), np.uint8).reshape(-1, 24, 24)
    kp = [[int(v) for v in l] for l in np.frombuffer(open(os.path.join(BUILD, 'art', 'KITCHEN.raw.q'), 'rb').read()[-128:], '>u2').reshape(4, 16)]; C = [lab(pal_rgb(l)) for l in kp]
    uni = lab(pal_rgb([0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0x028, 0x06C, 0x4AE, 0, 0])); d = b''; ln = []; pv = []
    for n, a in zip(nm, ic):
        if n[:3] != 'IN_': continue
        h = np.bincount(a.ravel(), minlength=16)[:16]; best = (9e9,)
        for k in range(4):
            D = ((uni[:, None] - C[k][None]) ** 2).sum(2); D[:, 0] = 9; m = D.argmin(1); m[0] = 0; best = min(best, (float((D.min(1) * h)[1:].sum()), k, m.tolist()))
        i = np.array(best[2], np.uint8)[a]; t = tiles_of(i); d += b''.join(t[y * 3 + x] for x in range(3) for y in range(3)); ln.append(best[1]); pv.append(np.where((a > 0)[..., None], pal_rgb(kp[best[1]])[i], (60, 44, 50)).astype(np.uint8))
    save_res('fly', {'FLY_GFX': d, 'FLY_LINE': words(ln)}); Image.fromarray(np.concatenate(pv, 1)).resize((24 * len(pv) * 4, 96), Image.NEAREST).save(os.path.join(PREV, 'fly.png')); print('полёт: %d кусков, строки %s' % (len(ln), ln))
if __name__ == '__main__': main()
