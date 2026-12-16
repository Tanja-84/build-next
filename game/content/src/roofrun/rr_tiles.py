"""rr_tiles.py — кадры ROOFRUN (рендер rr_game.py) → тайлы игры: пиксель-арт в разрешении 426×240, вспышка у дула
(атлас пака muzzle_atlas, по координатам дула из метаданных), палитра Build-Next, обрезка с привязкой к низу экрана,
TGA и строки манифеста tilepack (номер, файл, xoff, fullbright).

Аргументы: каталог рендера, корень RoofrunArena/, палитра (JSON 256×RGB), каталог game/content, [--preview DIR].

Привязка: HUD рисует тайл низом у нижнего края кадра, тексель (W/2 + xoff) — в точке x = 160 виртуального экрана,
у кадра 426×240 это x = 213. Кадр рендера 426×240 совпадает с кадром игры 1:1, поэтому тайл — кусок рендера от
X0 до X0 + cw, дополненный прозрачным до степени двойки (слева pad), и xoff = 213 − X0 + pad − W/2 (−128…127)."""
import sys, os, json, glob
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

RAW, R, PALF, CONTENT = sys.argv[1:5]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
PAL = np.array(json.load(open(PALF)), np.float64)          # 256 × 3

# раскладка: (последовательность рендера, первый тайл); номера — src/world/bn_pics.h, game/scripts/weapons.lua
HUD_PISTOL, HUD_KICK, HUD_SHOVE = 2048, 2192, 2208
LAYOUT = [('equip', 0), ('idle', 10), ('idle_empty', 18), ('fire', 26), ('fire2', 36), ('fire3', 46), ('firelast', 56),
          ('reload_empty', 66), ('reload', 92), ('inspect', 113)]
SEQS = [(n, HUD_PISTOL + o) for n, o in LAYOUT] + [('kick', HUD_KICK), ('shove', HUD_SHOVE)]


def load(name):
    fs = sorted(glob.glob(RAW + '/raw_%s_[0-9][0-9].png' % name))
    meta = json.load(open(RAW + '/meta_%s.json' % name))
    assert len(fs) == len(meta), name
    return [PX.down4(Image.open(f)) for f in fs], meta


raw = {n: load(n) for n, _ in SEQS}

# общая палитра пистолета и рук; у ноги — своя (джинсы и камуфляж)
groups = [[n for n, _ in SEQS if n != 'kick'], ['kick']]
sty = {}
for g in groups:
    allf = [f for n in g for f in raw[n][0]]
    out = PX.stylize(allf, colors=0)       # палитра — сразу палитра игры (Lab): своя на 40 цветов съедала латунь гильзы
    k = 0
    for n in g:
        sty[n] = out[k:k + len(raw[n][0])]; k += len(raw[n][0])

# вспышка: атлас 4×4 по 256 px; ряд 0 — звёзды (вид с казённой части), ряд 3 — малые вспышки
atlas = Image.open(R + 'Kit/Art/FX/Muzzle/muzzle_atlas.png').convert('RGBA')


def flash_sprite(kind, variant):
    col, row, size = (variant % 4, 0, 44) if kind == 1 else (2 + variant % 2, 3, 22)
    cell = atlas.crop((col * 256, row * 256, col * 256 + 256, row * 256 + 256)).resize((size, size), Image.LANCZOS)
    a = np.asarray(cell).astype(np.float64) / 255.0
    lum = a[..., :3].max(-1) * a[..., 3]
    t = np.clip(lum * 1.8, 0, 1)
    # тёпло: тёмно-оранжевый → жёлтый → почти белый
    rgb = np.stack([np.clip(0.95 + 0.05 * t, 0, 1), np.clip(0.35 + 0.65 * t, 0, 1), np.clip(0.05 + 0.85 * t * t, 0, 1)], -1)
    alpha = np.where(lum > 0.12, 1.0, 0.0)
    return rgb, alpha


def composite_flash(img, kind, variant, mx, my):
    a = np.asarray(img).astype(np.float64) / 255.0
    rgb, al = flash_sprite(kind, variant)
    h, w = al.shape
    x0, y0 = int(round(mx * 426 - w / 2)), int(round(my * 240 - h / 2))
    for y in range(h):
        for x in range(w):
            X, Y = x0 + x, y0 + y
            if 0 <= X < 426 and 0 <= Y < 240 and al[y, x] > 0:
                a[Y, X, :3] = rgb[y, x]; a[Y, X, 3] = 1.0
    return Image.fromarray((a * 255).astype(np.uint8), 'RGBA')


# палитра игры: без 255 (прозрачный); 240…254 светятся — только для кадров со вспышкой. Ближайший цвет — в Lab
# (в RGB серо-оливковые рукава уходили в серо-синюю рампу)
def lab(rgb):
    c = rgb / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PAL_LAB = lab(PAL)


def to_palette(img, fullbright):
    a = np.asarray(img).astype(np.float64)
    op = a[..., 3] >= 128
    cand = np.arange(255 if fullbright else 240)
    P = PAL_LAB[cand]
    px = lab(a[op][:, :3])
    d = ((px[:, None, :] - P[None, :, :]) ** 2).sum(-1)
    idx = cand[d.argmin(1)]
    out = np.zeros(a.shape, np.uint8)
    q = np.zeros((op.sum(), 4), np.uint8)
    q[:, :3] = PAL[idx].astype(np.uint8); q[:, 3] = 255
    out[op] = q
    return Image.fromarray(out, 'RGBA')


def pow2(n):
    p = 1
    while p < n: p *= 2
    return p


art = CONTENT + '/art/roofrun'
os.makedirs(art, exist_ok=True)
for f in glob.glob(art + '/*.tga'): os.remove(f)
lines = ['# roofrun.tiles — манифест tilepack: кадры пака автора ROOFRUN (ADR-0023, DEVLOG #056) — пистолет в руках, нога',
         '# пинка, руки толчка. Делает game/content/src/roofrun/rr_tiles.py из рендера rr_game.py (пак — не в репозитории).',
         '# Номера — src/world/bn_pics.h (HUD_PISTOL 2048, HUD_KICK 2192, HUD_SHOVE 2208); раскладка — game/scripts/weapons.lua.']
total = 0
frames_px = {}
for name, first in SEQS:
    frames_px[name] = []
    for k, (img, m) in enumerate(zip(sty[name], raw[name][1])):
        fl = m.get('flash', 0)
        if fl and 'muzzle' in m:
            img = composite_flash(img, fl, k + len(name), m['muzzle'][0], m['muzzle'][1])
        img = to_palette(img, fullbright=bool(fl))
        frames_px[name].append(img)
        a = np.asarray(img)
        op = a[..., 3] > 0
        ys, xs = np.nonzero(op)
        if len(xs) == 0:                       # пустой кадр (руки ещё не в кадре): 1 прозрачный пиксель
            x0, x1, y0 = 212, 213, 239
        else:
            x0, x1, y0 = xs.min(), xs.max() + 1, ys.min()
        y0 = min(y0, 240 - 65)                 # не ниже 65 строк: HUD рисует тайлы выше 64 px один к одному
        cw, ch = x1 - x0, 240 - y0
        H = pow2(ch)
        Wt = pow2(cw)
        while True:
            pad = min(max(x0 + Wt // 2 - 213, 0), Wt - cw)
            xoff = 213 - x0 + pad - Wt // 2
            if -128 <= xoff <= 127: break
            Wt *= 2
        tile = Image.new('RGBA', (Wt, H), (0, 0, 0, 0))
        tile.paste(img.crop((x0, y0, x1, 240)), (pad, H - ch))
        pic = first + k
        fn = '%04d_%s_%02d.tga' % (pic, name, k)
        tile.save(art + '/' + fn, compression='tga_rle')
        total += Wt * H
        # hud — кадр только для HUD: GPU не кладёт его в атлас (DEVLOG #058)
        lines.append('%d art/roofrun/%s hud xoff=%d%s' % (pic, fn, xoff, ' fullbright' if fl else ''))
open(CONTENT + '/roofrun.tiles', 'w').write('\n'.join(lines) + '\n')
print('[tiles] %d tiles, %.2f MB of pixels' % (len(lines) - 3, total / 1e6))

if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    for name, fr in frames_px.items():
        cols = 6
        rows = (len(fr) + cols - 1) // cols
        sh = Image.new('RGBA', (426 * cols, 240 * rows), (60, 66, 74, 255))
        for i, im in enumerate(fr):
            sh.alpha_composite(im, ((i % cols) * 426, (i // cols) * 240))
        sh.save(PREVIEW + '/sheet_%s.png' % name)
