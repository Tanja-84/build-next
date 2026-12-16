"""rr_boom.py — взрыв пака ROOFRUN (Kit/Fx/Explosion_Grenade.asset, Kit/Art/FX/Explosion) → тайлы (M15.8, DEVLOG #058):
  77…80  огненный шар (спрайт взрыва симуляции, 4 кадра по 6 тиков) — поверх базовых, светятся;
  3216…  BN_PIC_FX_FIREBALL: 8 кадров — шар остывает в дым (слой оформления, src/fx/wfx.c);
  3224…  BN_PIC_FX_SMOKE: 8 кадров — клуб дыма растёт;
  3232…  BN_PIC_FX_SCORCH: 4 пятна копоти (след на полу).

Атласы пака — не картинки, а данные для его шейдера ExplosionParticle (материалы Explosion_Sim_Fireball и _Smoke): альфа —
канал A, плотность (тень) — 0,7 R + 0,3 B (× DiffGain), температура — G. Цвет — как в шейдере: дым цвета материала,
освещённый (без солнца — постоянная яркость), плюс свечение «чёрного тела» по температуре (тёмно-красный → оранжевый
→ жёлто-белый) × e^EmisPow × EmissionColor. Огненный шар — кадры 32…63 атласа sim_pyro (fireball профиля), дым —
16…31 sim_smoke (smoke профиля). Копоть — decal_scorch_0…3.

Пиксель-арт — как у эффектов попаданий (rr_fx.py): усреднение, жёсткая альфа, ближайший цвет палитры (Lab); у горячих
кадров яркое — светящимися цветами палитры (240…254).

Аргументы: корень RoofrunArena/, палитра (JSON 256×RGB), каталог game/content, [--preview DIR]."""
import json
import os
import sys

import numpy as np
from PIL import Image

R, PALF, CONTENT = sys.argv[1], sys.argv[2], sys.argv[3]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
FX = R + 'Kit/Art/FX/'
PAL = np.array(json.load(open(PALF)), np.float64)
PICS = set(range(77, 81)) | set(range(3216, 3236))


def lab(rgb):
    c = np.clip(rgb, 0, 255) / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PAL_LAB = lab(PAL)
GLOW = np.array([240, 248, 241, 250, 242, 243])           # светящиеся: белый, бледно-жёлтый, жёлтый, оранжевые
TGA_PAL = PAL.astype(np.uint8).copy()
TGA_PAL[255] = (255, 0, 255)


def to_index(a, alpha_cut, glow):
    """a: h×w×4 (0…1) → индексы палитры (255 — прозрачный)"""
    op = a[..., 3] >= alpha_cut
    out = np.full(a.shape[:2], 255, np.uint8)
    if not op.any():
        return out
    px = a[op][:, :3] * 255
    cand = np.arange(240)
    idx = cand[((lab(px)[:, None, :] - PAL_LAB[cand][None]) ** 2).sum(-1).argmin(1)]
    if glow:
        lum = px @ np.array([0.3, 0.55, 0.15])
        g = lum > 140
        if g.any():
            idx[g] = GLOW[((lab(px[g])[:, None, :] - PAL_LAB[GLOW][None]) ** 2).sum(-1).argmin(1)]
    out[op] = idx
    return out


def cells(name):
    a = np.asarray(Image.open(FX + 'Explosion/' + name).convert('RGBA')).astype(np.float64) / 255.0
    n = a.shape[0] // 8
    return [a[(k // 8) * n:(k // 8 + 1) * n, (k % 8) * n:(k % 8 + 1) * n] for k in range(64)]


def blackbody(t):
    A, B, C = np.array([1.0, 0.16, 0.02]), np.array([1.0, 0.52, 0.14]), np.array([1.0, 0.86, 0.62])
    t = t[..., None]
    lo = A + (B - A) * np.clip(t * 2, 0, 1)
    hi = B + (C - B) * np.clip(t * 2 - 1, 0, 1)
    return np.where(t < 0.5, lo, hi)


def shade(c, color, diff_gain, emis_pow, emis, light=0.95, alpha_gain=1.0):
    e = c[..., 1]
    sh = np.clip((0.7 * c[..., 0] + 0.3 * c[..., 2]) * diff_gain, 0, 1) * np.clip(1 - e * 1.6, 0, 1)
    rgb = sh[..., None] * np.array(color) * light + blackbody(e) * (e ** emis_pow)[..., None] * emis
    rgb = rgb / (1 + rgb * 0.15)                           # мягкий потолок: не всё в белое
    return np.dstack([np.clip(rgb, 0, 1), np.clip(c[..., 3] * alpha_gain, 0, 1)])


def down(a, size):
    """усреднение с учётом альфы → size×size"""
    k = a.shape[0] // size
    a = a[:size * k, :size * k].reshape(size, k, size, k, 4)
    al = a[..., 3]
    rgb = (a[..., :3] * al[..., None]).sum((1, 3))
    asum = al.sum((1, 3))
    out = np.zeros((size, size, 4))
    ok = asum > 0
    out[ok, :3] = rgb[ok] / asum[ok, None]
    out[..., 3] = asum / (k * k)
    return out


def crop(frames, pad=0.06):
    """общий квадрат по контуру кадров (альфа > 0,05) с полем pad: содержимое заполняет тайл"""
    m = np.zeros(frames[0].shape[:2], bool)
    for f in frames:
        m |= f[..., 3] > 0.05
    ys, xs = np.nonzero(m)
    n = frames[0].shape[0]
    cy, cx = (ys.min() + ys.max()) / 2, (xs.min() + xs.max()) / 2
    half = max(ys.max() - ys.min(), xs.max() - xs.min()) / 2 * (1 + pad)
    side = int(np.ceil(half * 2 / 64)) * 64                # кратно 64: усреднение без остатка
    y0, x0 = int(round(cy - side / 2)), int(round(cx - side / 2))
    out = []
    for f in frames:
        big = np.zeros((side, side, 4))
        sy0, sx0 = max(0, y0), max(0, x0)
        sy1, sx1 = min(n, y0 + side), min(n, x0 + side)
        big[sy0 - y0:sy1 - y0, sx0 - x0:sx1 - x0] = f[sy0:sy1, sx0:sx1]
        out.append(big)
    return out


art = CONTENT + '/art/roofrun/boom'
os.makedirs(art, exist_ok=True)
for f in os.listdir(art):
    if f.endswith('.tga'):
        os.remove(os.path.join(art, f))
lines = ['# взрыв пака (M15.8, DEVLOG #058): rr_boom.py; 77…80 — поверх базовых, BN_PIC_FX_FIREBALL…SCORCH']
prev = []


def put(pic, name, ind, flags=''):
    t = Image.fromarray(ind, 'P'); t.putpalette(TGA_PAL.ravel().tolist())
    fn = '%04d_%s.tga' % (pic, name)
    t.save(art + '/' + fn, compression='tga_rle')
    lines.append(('%d art/roofrun/boom/%s sprite %s' % (pic, fn, flags)).rstrip())
    rgba = np.zeros(ind.shape + (4,), np.uint8); op = ind != 255
    rgba[op, :3] = TGA_PAL[ind[op]]; rgba[op, 3] = 255
    prev.append(Image.fromarray(rgba, 'RGBA'))


pyro, smoke = cells('sim_pyro_8x8.png'), cells('sim_smoke_8x8.png')
FIRE = dict(color=(0.56, 0.52, 0.48), diff_gain=1.35, emis_pow=1.25, emis=6.0)
SMOKE = dict(color=(0.5, 0.47, 0.43), diff_gain=1.3, emis_pow=1.5, emis=2.0, alpha_gain=0.95)
HOT = dict(FIRE, emis=11.0)
# огненный шар симуляции: горячие кадры (у пака горячая часть шара — первые кадры fireball, 32…37)
fr = crop([shade(pyro[f], **HOT) for f in (33, 34, 35, 37)])
for k, a in enumerate(fr):
    put(77 + k, 'explosion%d' % k, to_index(down(a, 64), 0.35, True), 'fullbright')
# остывающий шар (слой оформления): дальше по атласу, в одном масштабе
fr = crop([shade(pyro[f], **FIRE) for f in (38, 41, 44, 47, 51, 55, 59, 63)])
for k, a in enumerate(fr):
    put(3216 + k, 'fireball%d' % k, to_index(down(a, 64), 0.4, k < 2))
# клуб дыма
fr = crop([shade(smoke[f], **SMOKE) for f in range(16, 32, 2)])
for k, a in enumerate(fr):
    put(3224 + k, 'smoke%d' % k, to_index(down(a, 64), 0.4, False))
# копоть: тёмная, края рваные (альфа пака)
for k in range(4):
    a = np.asarray(Image.open(FX + 'decal_scorch_%d.png' % k).convert('RGBA')).astype(np.float64) / 255.0
    d = down(a, 64)
    d[..., :3] = d[..., :3] * 0.55
    put(3232 + k, 'scorch%d' % k, to_index(d, 0.45, False))

man = CONTENT + '/roofrun.tiles'
keep = []
for ln in open(man).read().splitlines():
    t = ln.split()
    if ln.startswith('# взрыв пака'):
        continue
    if t and t[0].isdigit() and int(t[0]) in PICS:
        continue
    keep.append(ln)
open(man, 'w').write('\n'.join(keep + lines) + '\n')
print('[boom] %d tiles' % (len(lines) - 1))
if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    sh = Image.new('RGBA', (64 * 8 * 3, 64 * 3 * 4), (70, 76, 84, 255))
    rows = [prev[0:4], prev[4:12], prev[12:20], prev[20:24]]
    for r, row in enumerate(rows):
        for i, im in enumerate(row):
            sh.alpha_composite(im.resize((192, 192), Image.NEAREST), (i * 192, r * 192))
    sh.save(PREVIEW + '/boom_sheet.png')
