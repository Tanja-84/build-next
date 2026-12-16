"""rr_ztiles.py — зомби ROOFRUN (рендер rr_zombie.py) → тайлы-спрайты 128×128: ROT5 (5 ракурсов подряд, первый —
с флагом rot5) для ходьбы, удара, боли и крика; гибель — по одному кадру. Пиксель-арт как у оружия (rr_pixel, палитра
игры в Lab), ноги — у нижнего края тайла (общий сдвиг по самому низкому кадру ходьбы), корень — по центру.

Аргументы: каталог рендера, палитра (JSON), каталог game/content, первый тайл, [--preview DIR].
Дописывает строки в roofrun.tiles (после строк rr_tiles.py) и кладёт TGA в art/roofrun/."""
import sys, os, json, glob
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

RAW, PALF, CONTENT, FIRST = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
PAL = np.array(json.load(open(PALF)), np.float64)
meta = json.load(open(RAW + '/zmeta.json'))
ORDER = ['walk', 'attack', 'pain', 'alert', 'die']


def lab(rgb):
    c = rgb / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PL = lab(PAL[:240])


def to_palette(img):
    a = np.asarray(img).astype(np.float64)
    op = a[..., 3] >= 128
    d = ((lab(a[op][:, :3])[:, None, :] - PL[None]) ** 2).sum(-1)
    out = np.zeros(a.shape, np.uint8)
    q = np.zeros((op.sum(), 4), np.uint8); q[:, :3] = PAL[d.argmin(1)].astype(np.uint8); q[:, 3] = 255
    out[op] = q
    return Image.fromarray(out, 'RGBA')


frames = []          # (имя, k, r, rgba float)
for name in ORDER:
    if name not in meta: continue
    for k in range(len(meta[name]['frames'])):
        for r in range(meta[name]['rot']):
            frames.append((name, k, r, PX.down4(Image.open(RAW + '/zraw_%s_%02d_%d.png' % (name, k, r)))))
sty = PX.stylize([f[3] for f in frames], colors=0, outline=0.4)
imgs = [to_palette(i) for i in sty]
# ноги — у нижнего края: самый низкий непрозрачный ряд среди кадров ходьбы
low = max(np.nonzero(np.asarray(im)[..., 3])[0].max() for (n, k, r, _), im in zip(frames, imgs) if n == 'walk')
shift = 127 - low
art = CONTENT + '/art/roofrun'
lines, pic, layout = [], FIRST, {}
for (n, k, r, _), im in zip(frames, imgs):
    if r == 0 and n not in layout: layout[n] = pic
    t = Image.new('RGBA', (128, 128), (0, 0, 0, 0)); t.alpha_composite(im, (0, shift))
    fn = '%04d_zombie_%s_%02d_%d.tga' % (pic, n, k, r)
    t.save(art + '/' + fn, compression='tga_rle')
    rot = meta[n]['rot'] > 1
    lines.append('%d art/roofrun/%s sprite%s' % (pic, fn, ' rot5' if rot and r == 0 else ''))
    pic += 1
with open(CONTENT + '/roofrun.tiles', 'a') as f:
    f.write('# зомби (Office, клипы ARDY z_*): раскладка — game/scripts/enemies.lua; %s\n' %
            ', '.join('%s %d' % (n, p) for n, p in layout.items()))
    f.write('\n'.join(lines) + '\n')
print('[ztiles] %d tiles from %d: %s, feet shift %d' % (len(lines), FIRST, layout, shift))
if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    sh = Image.new('RGBA', (128 * 10, 128 * ((len(imgs) + 9) // 10)), (60, 66, 74, 255))
    for i, im in enumerate(imgs):
        sh.alpha_composite(im, ((i % 10) * 128, (i // 10) * 128 + 0))
    sh.save(PREVIEW + '/sheet_zombie.png')
