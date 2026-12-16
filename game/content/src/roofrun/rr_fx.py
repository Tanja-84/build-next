"""rr_fx.py — эффекты пака ROOFRUN (Kit/Art/FX: атласы попаданий, следов пуль, крови, дыма) → тайлы оформления
BN_PIC_FX_* (2400…2551, src/world/bn_pics.h; рисует src/fx/wfx.c). M15.4, DEVLOG #057.

Аргументы: корень RoofrunArena/, палитра (JSON 256×RGB), каталог game/content, [--preview DIR].
Кладёт art/roofrun/fx_*.tga и заменяет в roofrun.tiles строки 2400…2551 (остальные строки — как были).

Пиксель-арт — как у кадров рук и зомби: уменьшение усреднением (с учётом альфы), жёсткая альфа, цвета — ближайшие
в палитре игры (Lab); светящиеся (240…254) — только у искр и бликов. Направленные кадры (брызги, струи) «текут
вправо»: голова у раны слева — так нарисованы и в паке; движок зеркалит кадр по ходу удара.
Осколки — по цветам материалов из ImpactFx.cs пака (там они сетки, а не картинки), искры — по его цветам искр."""
import json
import os
import sys

import numpy as np
from PIL import Image

R, PALF, CONTENT = sys.argv[1], sys.argv[2], sys.argv[3]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
FX = R + 'Kit/Art/FX/'
PAL = np.array(json.load(open(PALF)), np.float64)
FIRST, END = 2400, 2552


def lab(rgb):
    c = np.clip(rgb, 0, 255) / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PAL_LAB = lab(PAL)
GLOW = np.array([240, 248, 241, 250, 242, 243])           # светящиеся: белый, бледно-жёлтый, жёлтый, оранжевые


def to_palette(a, alpha_cut=0.4, glow=False):
    """a: h×w×4 (0…1, альфа прямая) → RGBA в цветах палитры, альфа 0/255"""
    op = a[..., 3] >= alpha_cut
    out = np.zeros(a.shape[:2] + (4,), np.uint8)
    if not op.any():
        return Image.fromarray(out, 'RGBA')
    px = a[op][:, :3] * 255
    cand = np.arange(240)
    idx = cand[((lab(px)[:, None, :] - PAL_LAB[cand][None]) ** 2).sum(-1).argmin(1)]
    if glow:                                               # яркое — светящимися цветами
        lum = px @ np.array([0.3, 0.55, 0.15])
        g = lum > 150
        if g.any():
            idx[g] = GLOW[((lab(px[g])[:, None, :] - PAL_LAB[GLOW][None]) ** 2).sum(-1).argmin(1)]
    q = np.zeros((op.sum(), 4), np.uint8)
    q[:, :3] = PAL[idx].astype(np.uint8)
    q[:, 3] = 255
    out[op] = q
    return Image.fromarray(out, 'RGBA')


def load(name):
    return np.asarray(Image.open(FX + name).convert('RGBA')).astype(np.float64) / 255.0


def cell(a, cols, rows, i):
    h, w = a.shape[0] // rows, a.shape[1] // cols
    y, x = (i // cols) * h, (i % cols) * w
    return a[y:y + h, x:x + w]


def shrink(a, w, h):
    """усреднение с учётом альфы (BOX) до w×h"""
    pm = a.copy()
    pm[..., :3] *= pm[..., 3:4]
    ch = [np.asarray(Image.fromarray(pm[..., c].astype(np.float32), 'F').resize((w, h), Image.BOX)) for c in range(4)]
    o = np.stack(ch, -1).astype(np.float64)
    al = o[..., 3:4]
    o[..., :3] = np.where(al > 1e-6, o[..., :3] / np.maximum(al, 1e-6), 0)
    return o


def place(a, w, h, scale):
    """картинка a во весь кадр w×h, уменьшенная до scale (по центру), остальное — прозрачное"""
    sw, sh = max(1, int(round(w * scale))), max(1, int(round(h * scale)))
    s = shrink(a, sw, sh)
    out = np.zeros((h, w, 4))
    x0, y0 = (w - sw) // 2, (h - sh) // 2
    xs0, ys0 = max(0, -x0), max(0, -y0)
    xd0, yd0 = max(0, x0), max(0, y0)
    cw, ch = min(sw - xs0, w - xd0), min(sh - ys0, h - yd0)
    out[yd0:yd0 + ch, xd0:xd0 + cw] = s[ys0:ys0 + ch, xs0:xs0 + cw]
    return out


def crop_center(a, k):
    """центральная часть: доля k по каждой стороне"""
    h, w = a.shape[:2]
    ch, cw = int(h * k), int(w * k)
    return a[(h - ch) // 2:(h - ch) // 2 + ch, (w - cw) // 2:(w - cw) // 2 + cw]


def boost(a, k):
    """альфа × k (тонкое и полупрозрачное у пака не тает при уменьшении)"""
    o = a.copy()
    o[..., 3] = np.clip(o[..., 3] * k, 0, 1)
    return o


def tint(a, rgb, gain=1.0):
    """серое → цвет материала (яркость сохраняется)"""
    o = a.copy()
    lum = (a[..., :3] @ np.array([0.3, 0.55, 0.15]))[..., None]
    o[..., :3] = np.clip(lum * np.array(rgb) * gain, 0, 1)
    return o


tiles = {}                                                  # номер → (PIL RGBA, флаги манифеста)


def put(num, img, flags=''):
    assert FIRST <= num < END and num not in tiles, num
    tiles[num] = (img, flags)


# ---- пыль попадания: 4 оттенка × 6 кадров (у пака — рваные клочья пыли по нормали, быстро тают) ----
fx = load('Impact/impact_fx.png')
wisp, puff, grit = cell(fx, 4, 4, 0), cell(fx, 4, 4, 9), cell(fx, 4, 4, 10)
TINTS = [(0.72, 0.71, 0.68), (0.78, 0.46, 0.33), (0.95, 0.93, 0.88), (0.6, 0.48, 0.34)]   # серый, кирпич, светлый, бурый
for t, col in enumerate(TINTS):
    for k, (sc, cut) in enumerate([(0.55, 0.3), (0.75, 0.32), (0.9, 0.36), (1.0, 0.42), (1.08, 0.5), (1.14, 0.6)]):
        base = boost(0.6 * place(wisp, 32, 32, sc * 1.3) + 0.4 * place(puff, 32, 32, sc * 1.2), 2.6)
        if k < 2:                                            # в начале — с песком
            g = place(grit, 32, 32, 0.5 + 0.25 * k)
            base[..., 3] = np.maximum(base[..., 3], g[..., 3] * 1.2)
            base[..., :3] = np.maximum(base[..., :3], g[..., :3])
        put(2400 + t * 6 + k, to_palette(tint(base, col), cut))

# ---- осколки: 8 материалов × 4 (4×4 пикселя; цвета chipA/chipB/chipC из ImpactFx.cs) ----
CHIP = [  # тёмный, основной, светлый (0…1)
    ((0.36, 0.36, 0.35), (0.50, 0.50, 0.48), (0.68, 0.67, 0.64)),    # бетон
    ((0.36, 0.16, 0.1), (0.46, 0.2, 0.13), (0.66, 0.33, 0.21)),      # кирпич
    ((0.58, 0.57, 0.54), (0.86, 0.84, 0.79), (0.92, 0.9, 0.86)),     # плитка, штукатурка
    ((0.18, 0.14, 0.1), (0.26, 0.2, 0.14), (0.38, 0.3, 0.21)),       # грунт
    ((0.22, 0.22, 0.23), (0.32, 0.32, 0.33), (0.55, 0.55, 0.57)),    # металл
    ((0.45, 0.32, 0.2), (0.58, 0.43, 0.27), (0.76, 0.6, 0.4)),       # дерево (щепа)
    ((0.6, 0.72, 0.78), (0.72, 0.82, 0.86), (0.95, 0.98, 1.0)),      # стекло
    ((0.25, 0.02, 0.02), (0.32, 0.03, 0.03), (0.5, 0.08, 0.07)),     # плоть
]
SHAPES = [  # 4×4: 0 — пусто, 1 — тёмный, 2 — основной, 3 — светлый
    ["0000", "0320", "0221", "0010"],
    ["0000", "0230", "0210", "0000"],
    ["0030", "0220", "0210", "0000"],
    ["0000", "0320", "1220", "0110"],
]
SPLINTER = [["0003", "0020", "0200", "1000"], ["0000", "3220", "0011", "0000"], ["0030", "0020", "0020", "0010"],
            ["3000", "0200", "0020", "0001"]]
SHARD = [["0000", "0300", "0230", "0000"], ["0030", "0220", "0000", "0000"], ["0000", "0030", "0220", "0100"],
         ["0300", "0200", "0000", "0000"]]
for m, cols in enumerate(CHIP):
    shapes = SPLINTER if m == 5 else (SHARD if m == 6 else SHAPES)
    for v in range(4):
        a = np.zeros((4, 4, 4))
        for y, row in enumerate(shapes[v]):
            for x, ch in enumerate(row):
                if ch != '0':
                    a[y, x, :3] = cols[int(ch) - 1]
                    a[y, x, 3] = 1
        put(2424 + m * 4 + v, to_palette(a, 0.5))

# ---- искры (светятся): 4 вида 4×4 ----
S = {'w': (1, 1, 0.94), 'y': (1, 0.9, 0.47), 'o': (1, 0.63, 0.16), 'r': (1, 0.75, 0.27)}
SPARK = [["0000", "0yy0", "0yw0", "0000"], ["000w", "00y0", "0o00", "0000"], ["0000", "0wyo", "0000", "0000"],
         ["0000", "0w00", "00y0", "000o"]]
for v, rows in enumerate(SPARK):
    a = np.zeros((4, 4, 4))
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch != '0':
                a[y, x, :3] = S[ch]
                a[y, x, 3] = 1
    put(2456 + v, to_palette(a, 0.5, glow=True), 'fullbright')

# ---- блик-звезда (как glint пака: центр и четыре луча): 3 кадра 16×16, попиксельно ----
for k, (ray, core) in enumerate([(3, 1), (6, 2), (4, 1)]):
    a = np.zeros((16, 16, 4))
    c = 8
    for d in range(-ray, ray + 1):
        col = S['w'] if abs(d) < core + 1 else (S['y'] if abs(d) < ray - 1 else S['o'])
        for (y, x) in ((c, c + d), (c + d, c)):
            a[y, x, :3] = col
            a[y, x, 3] = 1
    a[c - 1:c + 1, c - 1:c + 1, :3] = S['w']
    a[c - 1:c + 1, c - 1:c + 1, 3] = 1
    put(2460 + k, to_palette(a, 0.5, glow=True), 'fullbright')

# ---- следы пуль: 8 материалов × 2, 16×16 (impact_holes 4×4: кирпич 0, бетон 2, штукатурка 4, асфальт 6,
#      металл 8, дерево 10, стекло 12, грунт 14 — как ImpactFx.cs) ----
holes = load('Impact/impact_holes.png')
HOLE_CELL = [2, 0, 4, 14, 8, 10, 12, 6]                    # по BN_MAT_*: бетон, кирпич, плитка, грунт, металл, дерево, стекло, (асфальт)
for m, c0 in enumerate(HOLE_CELL):
    for v in range(2):
        a = crop_center(cell(holes, 4, 4, c0 + v), 0.8)
        if m == 6:                                           # стекло: трещины тонкие
            a = boost(a, 4.0)
        put(2464 + m * 2 + v, to_palette(shrink(a, 16, 16), 0.45))

# ---- брызги крови: 4 варианта × 4 кадра (разлёт и истончение), 32×32 ----
splash = load('blood_splash_c.png')
for v, c in enumerate([0, 4, 2, 7]):
    for k, (sc, cut) in enumerate([(0.55, 0.3), (0.8, 0.34), (1.0, 0.42), (1.06, 0.55)]):
        put(2480 + v * 4 + k, to_palette(place(cell(splash, 4, 4, c), 32, 32, sc), cut))

# ---- струи крови: 8, 64×8 (полосы 1×8 атласа; голова у раны слева) ----
jet = load('blood_jet_c.png')
for v in range(8):
    put(2496 + v, to_palette(shrink(cell(jet, 1, 8, v), 64, 8), 0.35))

# ---- капли: 8, 8×8 ----
drop = load('blood_drop_c.png')
for v, c in enumerate([0, 3, 9, 12, 14, 5, 2, 7]):
    put(2504 + v, to_palette(shrink(crop_center(cell(drop, 4, 4, c), 0.9), 8, 8), 0.35))

# ---- ошмётки: 16, 16×16 ----
chunk = load('blood_chunk_c.png')
for v in range(16):
    put(2512 + v, to_palette(shrink(crop_center(cell(chunk, 4, 4, v), 0.85), 16, 16), 0.45))

# ---- пятна крови: 4 больших 64×64 (decal_blood_0…3) + 4 малых 16×16 (кляксы из капель) ----
for v in range(4):
    a = load('decal_blood_%d.png' % v)
    a[..., :3] *= 0.85                                       # на полу и стене — темнее, чем на лету
    put(2528 + v, to_palette(shrink(a, 64, 64), 0.4))
for v, c in enumerate([2, 8, 15, 11]):
    a = crop_center(cell(drop, 4, 4, c), 0.9)
    a[..., :3] *= 0.85
    put(2532 + v, to_palette(shrink(a, 16, 16), 0.4))

# ---- всплеск воды: 4 кадра 32×32 (брызги песка из атласа, вверх, бело-голубые) ----
sand = np.rot90(cell(fx, 4, 4, 11), 1)                      # разлёт вправо → вверх
for k, (sc, cut) in enumerate([(0.5, 0.2), (0.75, 0.24), (0.95, 0.3), (1.05, 0.42)]):
    b = boost(0.7 * place(sand, 32, 32, sc) + 0.3 * place(puff, 32, 32, sc * 0.7), 3.0)
    put(2536 + k, to_palette(tint(b, (0.85, 0.93, 1.0), 1.1), cut))

# ---- дымок из ствола (HUD): 8 кадров 32×32 (gun_smoke 4×4), серо-белый ----
smoke = load('Muzzle/gun_smoke_4x4.png')
for k in range(8):
    put(2544 + k, to_palette(tint(boost(place(cell(smoke, 4, 4, k), 32, 32, 1.0), 3.0), (0.82, 0.82, 0.84), 1.3), 0.3))

# ---- запись ----
art = CONTENT + '/art/roofrun'
os.makedirs(art, exist_ok=True)
for f in os.listdir(art):
    if f.startswith('fx_') and f.endswith('.tga'):
        os.remove(os.path.join(art, f))
NAMES = [(2400, 'dust'), (2424, 'chip'), (2456, 'spark'), (2460, 'glint'), (2464, 'hole'), (2480, 'splash'), (2496, 'jet'),
         (2504, 'drop'), (2512, 'chunk'), (2528, 'blood'), (2536, 'water'), (2544, 'gunsmoke')]
lines = ['# оформление попаданий и крови (M15.4, DEVLOG #057): rr_fx.py из Kit/Art/FX пака; номера — BN_PIC_FX_* (bn_pics.h)']
for num in sorted(tiles):
    img, flags = tiles[num]
    name = [n for s, n in NAMES if s <= num][-1]
    fn = 'fx_%d_%s.tga' % (num, name)
    img.save(os.path.join(art, fn))
    lines.append(('%d art/roofrun/%s %s' % (num, fn, flags)).rstrip())
man = CONTENT + '/roofrun.tiles'
keep = []
for ln in open(man).read().splitlines():
    t = ln.split()
    if ln.startswith('# оформление попаданий'):
        continue
    if t and t[0].isdigit() and FIRST <= int(t[0]) < END:
        continue
    keep.append(ln)
open(man, 'w').write('\n'.join(keep + lines) + '\n')
print('[fx] %d tiles %d..%d' % (len(tiles), min(tiles), max(tiles)))

if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    nums = sorted(tiles)
    S2 = 4
    cols = 16
    rows = (len(nums) + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * 68 * 2, rows * 68 * 2), (52, 54, 62, 255))
    for i, num in enumerate(nums):
        img = tiles[num][0]
        k = max(1, 64 // max(img.size)) * 2
        im = img.resize((img.size[0] * k, img.size[1] * k), Image.NEAREST)
        sheet.alpha_composite(im, ((i % cols) * 136 + 2, (i // cols) * 136 + 2))
    sheet.save(PREVIEW + '/fx_tiles.png')
