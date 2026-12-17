"""rr_gtiles.py — кадры стволов (рендер rr_guns.py) → тайлы HUD игры (M15.8, DEVLOG #058): пиксель-арт 426×240 в палитре
игры (ближайший цвет в Lab, как у пистолета — rr_tiles.py), вспышка пака (muzzle_atlas) у дула на кадрах выстрела
(размер — по muzzleFlashScale ствола), обрезка с привязкой к низу экрана, TGA с палитрой игры (8 бит, индексы как
в игре, 255 — прозрачный: tilepack берёт их один к одному) и строки манифеста.

Аргументы: каталог рендера, корень RoofrunArena/, палитра (JSON 256×RGB), каталог game/content, [--preview DIR].
Кладёт art/roofrun/guns/*.tga и заменяет в roofrun.tiles строки 2560…3199 (остальные — как были; запускать после
rr_tiles.py, который пишет манифест заново). Печатает раскладку (первый тайл, число кадров) — её повторяет
game/scripts/weapons.lua."""
import sys, os, json, glob
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

RAW, R, PALF, CONTENT = sys.argv[1:5]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
AIM_RAW = sys.argv[sys.argv.index('--aim') + 1] if '--aim' in sys.argv else None
MELEE_RAW = sys.argv[sys.argv.index('--melee') + 1] if '--melee' in sys.argv else None
PAL = np.array(json.load(open(PALF)), np.float64)
FIRST, END = 2560, 3200

# ствол: первый тайл (BN_PIC_HUD_*, bn_pics.h), последовательности по порядку, размер вспышки (пистолет — 1)
GUNS = [
    ('smg', 2560, ['equip', 'idle', 'fire', 'reload', 'reload_empty', 'inspect'], 0.9),
    ('rifle', 2656, ['equip', 'idle', 'fire', 'reload', 'reload_empty', 'inspect'], 1.1),
    ('kr47', 2752, ['equip', 'idle', 'fire', 'reload', 'reload_empty', 'inspect'], 1.2),
    ('sniper', 2848, ['equip', 'idle', 'fire', 'reload', 'reload_empty', 'inspect'], 1.35),
    ('p19', 2944, ['equip', 'idle', 'fire', 'idle_empty', 'fire_last', 'reload', 'reload_empty', 'inspect'], 0.85),
    ('shotgun', 3040, ['equip', 'idle', 'fire', 'reload_start', 'reload_insert', 'reload_end', 'pump'], 1.5),
    ('grenade', 3136, ['equip', 'idle', 'fire'], 0.0),           # руки с гранатой (rr_grenade.py), до 3199
]

# DEVLOG #060: прицеливание — к глазу (4), у глаза (4), выстрел у глаза (rr_guns.py, у пистолета — rr_game.py: кадры
# пистолета переименованы в raw_pistol_*) — тайлы за 4095 (BN_PIC_HUD_AIM_*, по 32 на ствол), каталог --aim
AIM_FIRST, AIM_END = 4096, 4320
AIM = [('pistol', 4096, 1.0), ('smg', 4128, 0.9), ('rifle', 4160, 1.1), ('kr47', 4192, 1.2), ('sniper', 4224, 1.35),
       ('p19', 4256, 0.85), ('shotgun', 4288, 1.5)]
AIM_SEQ = ['aim_in', 'aim', 'aim_fire']

# DEVLOG #061: мачете и топор в руках (rr_melee.py) — 62 кадра с BN_PIC_HUD_MACHETE и HUD_AXE (по 64), каталог --melee
MELEE_FIRST, MELEE_END = 4320, 4448
MELEE = [('machete', 4320), ('fire_axe', 4384)]
MELEE_SEQ = ['equip', 'idle', 'light1', 'light2', 'light3', 'heavy_wind', 'heavy_hold', 'heavy', 'block_in', 'block',
             'block_hit']

atlas = Image.open(R + 'Kit/Art/FX/Muzzle/muzzle_atlas.png').convert('RGBA')


def flash_sprite(kind, variant, scale):
    """атлас 4×4 по 256 px: ряд 0 — звёзды (вид с казённой части), ряд 3 — малые вспышки (как rr_tiles.py)"""
    col, row, size = (variant % 4, 0, 44) if kind == 1 else (2 + variant % 2, 3, 22)
    size = max(8, int(round(size * scale)))
    cell = atlas.crop((col * 256, row * 256, col * 256 + 256, row * 256 + 256)).resize((size, size), Image.LANCZOS)
    a = np.asarray(cell).astype(np.float64) / 255.0
    lum = a[..., :3].max(-1) * a[..., 3]
    t = np.clip(lum * 1.8, 0, 1)
    rgb = np.stack([np.clip(0.95 + 0.05 * t, 0, 1), np.clip(0.35 + 0.65 * t, 0, 1), np.clip(0.05 + 0.85 * t * t, 0, 1)], -1)
    return rgb, np.where(lum > 0.12, 1.0, 0.0)


def composite_flash(img, kind, variant, mx, my, scale, behind=False):
    """behind (DEVLOG #065, кадры прицеливания): у глаза дуло — за стволом и прицелом, вспышка видна только там, где
    ствола нет (вокруг мушки и сквозь стекло коллиматора), а не поверх ствольной коробки"""
    a = np.asarray(img).astype(np.float64) / 255.0
    rgb, al = flash_sprite(kind, variant, scale)
    h, w = al.shape
    x0, y0 = int(round(mx * 426 - w / 2)), int(round(my * 240 - h / 2))
    ys, xs = np.nonzero(al > 0)
    for y, x in zip(ys, xs):
        X, Y = x0 + x, y0 + y
        if 0 <= X < 426 and 0 <= Y < 240:
            if behind and a[Y, X, 3] >= 0.5:
                continue
            a[Y, X, :3] = rgb[y, x]; a[Y, X, 3] = 1.0
    return Image.fromarray((a * 255).astype(np.uint8), 'RGBA')


# DEVLOG #065: точка коллиматора (RedDotGlass пака: точка на оси прицела «на бесконечности») — светящаяся, 2×2 с
# ореолом; только внутри окна прицела (прозрачное стекло, со всех четырёх сторон корпус): иначе её нет, как в паке
DOT_CORE, DOT_HALO = 243, 251


def in_window(opaque, x, y, reach=60):
    if opaque[y, x]:
        return False
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        X, Y, hit = x, y, False
        for _ in range(reach):
            X += dx; Y += dy
            if not (0 <= X < 426 and 0 <= Y < 240):
                break
            if opaque[Y, X]:
                hit = True
                break
        if not hit:
            return False
    return True


def draw_dot(ind, opaque, dot):
    x, y = int(round(dot[0] * 426 - 0.5)), int(round(dot[1] * 240 - 0.5))
    if not (1 <= x < 424 and 1 <= y < 238) or not in_window(opaque, x, y):
        return False
    for dx, dy in ((-1, 0), (-1, 1), (2, 0), (2, 1), (0, -1), (1, -1), (0, 2), (1, 2)):
        if not opaque[y + dy, x + dx]:
            ind[y + dy, x + dx] = DOT_HALO
    for dx in (0, 1):
        for dy in (0, 1):
            ind[y + dy, x + dx] = DOT_CORE
    return True


def lab(rgb):
    c = rgb / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PAL_LAB = lab(PAL)
_cache = {}


def to_palette(img, fullbright):
    """палитра игры без 255 (прозрачный); 240…254 светятся — только у кадров со вспышкой"""
    a = np.asarray(img).astype(np.float64)
    op = a[..., 3] >= 128
    cand = np.arange(255 if fullbright else 240)
    P = PAL_LAB[cand]
    px = a[op][:, :3]
    key = (px[:, 0].astype(np.int64) << 16) | (px[:, 1].astype(np.int64) << 8) | px[:, 2].astype(np.int64)
    uk, inv = np.unique(key, return_inverse=True)
    idx = np.empty(len(uk), np.int64)
    todo = [i for i, k in enumerate(uk) if (k, fullbright) not in _cache]
    if todo:
        rgb = np.stack([(uk[todo] >> 16) & 255, (uk[todo] >> 8) & 255, uk[todo] & 255], -1).astype(np.float64)
        d = ((lab(rgb)[:, None, :] - P[None, :, :]) ** 2).sum(-1)
        for i, j in zip(todo, cand[d.argmin(1)]):
            _cache[(uk[i], fullbright)] = j
    for i, k in enumerate(uk):
        idx[i] = _cache[(k, fullbright)]
    out = np.full(a.shape[:2], 255, np.uint8)
    out[op] = idx[inv]
    return out


TGA_PAL = PAL.astype(np.uint8).copy()
TGA_PAL[255] = (255, 0, 255)                          # прозрачный (tga.c: пурпур)


def to_rgba(ind):
    rgba = np.zeros(ind.shape + (4,), np.uint8)
    op = ind != 255
    rgba[op, :3] = TGA_PAL[ind[op]]; rgba[op, 3] = 255
    return Image.fromarray(rgba, 'RGBA')


def pow2(n):
    p = 1
    while p < n: p *= 2
    return p


art = CONTENT + '/art/roofrun/guns'
os.makedirs(art, exist_ok=True)
for f in glob.glob(art + '/*.tga'):
    os.remove(f)
lines = ['# стволы пака в руках (M15.8, DEVLOG #058): rr_gtiles.py из рендера rr_guns.py и rr_grenade.py; номера — BN_PIC_HUD_SMG…GRENADE',
         '# DEVLOG #060: прицеливание (aim_in, aim, aim_fire) — BN_PIC_HUD_AIM_PISTOL…SHOTGUN, с 4096',
         '# DEVLOG #061: мачете и топор в руках (rr_melee.py) — BN_PIC_HUD_MACHETE, HUD_AXE, с 4320']
layout = {}
total, sheets = 0, {}
JOBS = [(gun, first, seqs, fscale, RAW, min(first + 96, END)) for gun, first, seqs, fscale in GUNS]
if AIM_RAW:
    JOBS += [(gun, first, AIM_SEQ, fscale, AIM_RAW, first + 32) for gun, first, fscale in AIM]
if MELEE_RAW:
    JOBS += [(kind, first, MELEE_SEQ, 0.0, MELEE_RAW, first + 64) for kind, first in MELEE]
for gun, first, seqs, fscale, raw, limit in JOBS:
    pic = first
    layout.setdefault(gun, {})
    for name in seqs:
        fs = sorted(glob.glob(raw + '/raw_%s_%s_[0-9][0-9].png' % (gun, name)))
        meta = json.load(open(raw + '/meta_%s_%s.json' % (gun, name)))
        assert len(fs) == len(meta) and fs, (gun, name)
        frames = PX.stylize([PX.down4(Image.open(f)) for f in fs], colors=0)
        layout[gun][name] = (pic, len(fs)) if raw is AIM_RAW else (pic - first, len(fs))
        sheets[(gun, name)] = []
        aim = raw is AIM_RAW
        for k, (img, m) in enumerate(zip(frames, meta)):
            fl = m.get('flash', 0)
            opaque = np.asarray(img)[..., 3] >= 128
            if fl and 'muzzle' in m:          # у глаза (DEVLOG #065) — за стволом и крупнее: видна вокруг мушки
                img = composite_flash(img, fl, k + len(name), m['muzzle'][0], m['muzzle'][1], fscale * (1.7 if aim else 1.0),
                                      behind=aim)
            ind = to_palette(img, fullbright=bool(fl))
            if aim and 'dot' in m:
                draw_dot(ind, opaque, m['dot'])
            sheets[(gun, name)].append(to_rgba(ind))
            ys, xs = np.nonzero(ind != 255)
            if len(xs) == 0:
                x0, x1, y0 = 212, 213, 239
            else:
                x0, x1, y0 = xs.min(), xs.max() + 1, ys.min()
            y0 = min(y0, 240 - 65)
            cw, ch = x1 - x0, 240 - y0
            H, Wt = pow2(ch), pow2(cw)
            while True:
                pad = min(max(x0 + Wt // 2 - 213, 0), Wt - cw)
                xoff = 213 - x0 + pad - Wt // 2
                if -128 <= xoff <= 127: break
                Wt *= 2
            t8 = np.full((H, Wt), 255, np.uint8)
            t8[H - ch:, pad:pad + cw] = ind[y0:240, x0:x1]
            tile = Image.fromarray(t8, 'P')
            tile.putpalette(TGA_PAL.ravel().tolist())
            fn = '%04d_%s_%s_%02d.tga' % (pic, gun, name, k)
            tile.save(art + '/' + fn, compression='tga_rle')
            total += Wt * H
            lines.append('%d art/roofrun/guns/%s hud xoff=%d%s' % (pic, fn, xoff, ' fullbright' if fl else ''))   # hud: не в атлас GPU
            pic += 1
    assert pic <= limit, gun
man = CONTENT + '/roofrun.tiles'
keep = []
for ln in open(man).read().splitlines():
    t = ln.split()
    if ln.startswith('# стволы пака в руках') or ln.startswith('# DEVLOG #060: прицеливание') or \
            ln.startswith('# DEVLOG #061: мачете и топор в руках'):
        continue
    if t and t[0].isdigit() and (FIRST <= int(t[0]) < END or (AIM_RAW and AIM_FIRST <= int(t[0]) < AIM_END) or
                                 (MELEE_RAW and MELEE_FIRST <= int(t[0]) < MELEE_END)):
        continue
    keep.append(ln)
open(man, 'w').write('\n'.join(keep + lines) + '\n')
print('[gtiles] %d tiles, %.2f MB of pixels' % (len(lines) - 1, total / 1e6))
print(json.dumps(layout))

if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    for (gun, name), fr in sheets.items():
        cols = 6
        rows = (len(fr) + cols - 1) // cols
        sh = Image.new('RGBA', (426 * cols, 240 * rows), (60, 66, 74, 255))
        for i, im in enumerate(fr):
            sh.alpha_composite(im, ((i % cols) * 426, (i // cols) * 240))
        sh.save(PREVIEW + '/sheet_%s_%s.png' % (gun, name))
