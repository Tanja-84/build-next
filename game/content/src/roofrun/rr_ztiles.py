"""rr_ztiles.py — зомби ROOFRUN (рендер rr_zombie.py) → тайлы-спрайты 128×128: ROT5 (5 ракурсов подряд, первый —
с флагом rot5) для ходьбы, удара, боли, крика, бега, захвата и «отброшен»; гибель — по одному кадру. Пиксель-арт как
у оружия (rr_pixel, палитра игры в Lab), ноги — у нижнего края тайла (общий сдвиг по самому низкому кадру ходьбы),
корень — по центру.

Раскладка (DEVLOG #059): первые 67 (ходьба 30, удар 20, боль 5, крик 5, гибель 7) — с первого тайла, остальные 55
(бег 30, захват 15, «отброшен» 10) — с --ext (по умолчанию сразу за ними). У Office (BN_PIC_ZOMBIE = 2304) первые 67
— прежние номера, остальные — BN_PIC_ZOMBIE_EXT (3264): с 2400 заняты эффекты.

DEVLOG #062: ползун (rr_zombie.py OldWoman) — ползёт 30, хватает за ногу 15, кусает 15, гибель 5, подряд с первого.

Аргументы: каталог рендера, палитра (JSON), каталог game/content, первый тайл, [--ext N] [--name имя] [--preview DIR].
Заменяет в roofrun.tiles строки своих номеров (запускать после rr_tiles.py) и кладёт TGA в art/roofrun/."""
import sys, os, json, glob
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

RAW, PALF, CONTENT, FIRST = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
EXT = int(sys.argv[sys.argv.index('--ext') + 1]) if '--ext' in sys.argv else FIRST + 67
NAME = sys.argv[sys.argv.index('--name') + 1] if '--name' in sys.argv else 'zombie'
PAL = np.array(json.load(open(PALF)), np.float64)
meta = json.load(open(RAW + '/zmeta.json'))
ORDER = ['walk', 'attack', 'pain', 'alert', 'die', 'run', 'grab', 'shoved']
BASE67 = ('walk', 'attack', 'pain', 'alert', 'die')
if 'crawl' in meta:      # DEVLOG #062: ползун — всё подряд с первого тайла: ползёт 30, хватает 15, кусает 15, гибель 5
    ORDER = ['crawl', 'grab', 'bite', 'die']
    BASE67 = tuple(ORDER)
LOWEST = ORDER[0]        # ноги (у ползуна — тело) у нижнего края — по кадрам ходьбы (ползания)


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
low = max(np.nonzero(np.asarray(im)[..., 3])[0].max() for (n, k, r, _), im in zip(frames, imgs) if n == LOWEST)
shift = 127 - low
art = CONTENT + '/art/roofrun'
lines, layout, pics = [], {}, set()
pic_a, pic_b = FIRST, EXT
for (n, k, r, _), im in zip(frames, imgs):
    if n in BASE67:
        pic = pic_a; pic_a += 1
    else:
        pic = pic_b; pic_b += 1
    if r == 0 and n not in layout: layout[n] = pic
    t = Image.new('RGBA', (128, 128), (0, 0, 0, 0)); t.alpha_composite(im, (0, shift))
    fn = '%04d_%s_%s_%02d_%d.tga' % (pic, NAME, n, k, r)
    t.save(art + '/' + fn, compression='tga_rle')
    rot = meta[n]['rot'] > 1
    lines.append('%d art/roofrun/%s sprite%s' % (pic, fn, ' rot5' if rot and r == 0 else ''))
    pics.add(pic)
man = CONTENT + '/roofrun.tiles'
head = '# %s (%s, клипы ARDY z_*): раскладка — game/scripts/enemies.lua; ' % (NAME, meta[ORDER[0]]['clip'])
keep = []
for ln in open(man, encoding='utf-8').read().splitlines():
    t = ln.split()
    if ln.startswith('# %s (' % NAME):
        continue
    if t and t[0].isdigit() and int(t[0]) in pics:
        continue
    keep.append(ln)
keep.append(head + ', '.join('%s %d' % (n, p) for n, p in layout.items()))
open(man, 'w', encoding='utf-8').write('\n'.join(keep + lines) + '\n')
print('[ztiles] %s: %d tiles (%d, %d): %s, feet shift %d' % (NAME, len(lines), FIRST, EXT, layout, shift))
if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    sh = Image.new('RGBA', (128 * 10, 128 * ((len(imgs) + 9) // 10)), (60, 66, 74, 255))
    for i, im in enumerate(imgs):
        sh.alpha_composite(im, ((i % 10) * 128, (i // 10) * 128 + 0))
    sh.save(PREVIEW + '/sheet_%s.png' % NAME)
