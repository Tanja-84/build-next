"""rr_htiles.py — герой ROOFRUN (рендер rr_hero.py) → тайлы-спрайты тела игрока 128×128 с BN_PIC_HERO (3840), как
у зомби (rr_ztiles.py): пиксель-арт rr_pixel, палитра игры в Lab, ноги — у нижнего края (общий сдвиг по самому
низкому кадру «стоит»), корень — по центру; первый из 5 ракурсов — с флагом rot5.

Раскладка (bn.body в game/scripts/weapons.lua): семейства rifle, pistol, none подряд по 50 номеров — стоит 0, бег 5
(6 поз × 5), присел 35, огонь 40, в воздухе 45; пинок — 150 (5 ракурсов), гибель — 155 (7 кадров, один ракурс).

Аргументы: каталог рендера, палитра (JSON), каталог game/content, [--preview DIR].
Заменяет в roofrun.tiles строки 3840…4001 (запускать после rr_tiles.py) и кладёт TGA в art/roofrun/hero/."""
import sys, os, json
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

RAW, PALF, CONTENT = sys.argv[1], sys.argv[2], sys.argv[3]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
FIRST = 3840
FAMILY = 50
PAL = np.array(json.load(open(PALF)), np.float64)
meta = json.load(open(RAW + '/hmeta.json'))
FAMS = ['rifle', 'pistol', 'none']
POSES = [('stand', 0), ('move', 5), ('crouch', 35), ('fire', 40), ('air', 45)]
SHARED = [('kick', 150), ('die', 155)]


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


frames = []          # (номер, имя файла, raw, rot5?, стоит?)
for fi, fam in enumerate(FAMS):
    poses = {p['pose']: p for p in meta['families'][fam]}
    for name, off in POSES:
        n = poses[name]['frames']
        for k in range(n):
            for r in range(5):
                pic = FIRST + fi * FAMILY + off + 5 * k + r
                frames.append((pic, 'hero_%s_%s_%02d_%d' % (fam, name, k, r),
                               RAW + '/hraw_%s_%s_%02d_%d.png' % (fam, name, k, r), r == 0, name == 'stand'))
for name, off in SHARED:
    m = meta['shared'][name]
    for k in range(m['frames']):
        for r in range(m['rot']):
            pic = FIRST + off + m['rot'] * k + r
            frames.append((pic, 'hero_%s_%02d_%d' % (name, k, r), RAW + '/hraw_shared_%s_%02d_%d.png' % (name, k, r),
                           m['rot'] > 1 and r == 0, False))
sty = PX.stylize([PX.down4(Image.open(f[2])) for f in frames], colors=0, outline=0.4)
imgs = [to_palette(i) for i in sty]
low = max(np.nonzero(np.asarray(im)[..., 3])[0].max() for f, im in zip(frames, imgs) if f[4])
shift = 127 - low
art = CONTENT + '/art/roofrun/hero'
os.makedirs(art, exist_ok=True)
lines, pics = [], set()
for (pic, fn, _, rot5, _), im in zip(frames, imgs):
    t = Image.new('RGBA', (128, 128), (0, 0, 0, 0)); t.alpha_composite(im, (0, shift))
    t.save(art + '/%04d_%s.tga' % (pic, fn), compression='tga_rle')
    lines.append('%d art/roofrun/hero/%04d_%s.tga sprite%s' % (pic, pic, fn, ' rot5' if rot5 else ''))
    pics.add(pic)
man = CONTENT + '/roofrun.tiles'
keep = []
for ln in open(man, encoding='utf-8').read().splitlines():
    t = ln.split()
    if ln.startswith('# герой пака'):
        continue
    if t and t[0].isdigit() and int(t[0]) in pics:
        continue
    keep.append(ln)
keep.append('# герой пака (M15.7, DEVLOG #059): rr_htiles.py из рендера rr_hero.py; тело игрока — bn.body (weapons.lua), '
            'с BN_PIC_HERO 3840: rifle, pistol, none по 50 (стоит, бег ×6, присел, огонь, в воздухе), пинок 3990, гибель 3995')
open(man, 'w', encoding='utf-8').write('\n'.join(keep + lines) + '\n')
print('[htiles] %d tiles %d..%d, feet shift %d' % (len(lines), min(pics), max(pics), shift))
if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    sh = Image.new('RGBA', (128 * 10, 128 * ((len(imgs) + 9) // 10)), (60, 66, 74, 255))
    for i, im in enumerate(imgs):
        sh.alpha_composite(im, ((i % 10) * 128, (i // 10) * 128))
    sh.save(PREVIEW + '/sheet_hero.png')
