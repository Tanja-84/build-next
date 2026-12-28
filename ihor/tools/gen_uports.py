"""gen_uports.py — портреты бойцов для панели: те же модели крупным планом, общая палитра и цвет стороны."""
import subprocess
from mdart import *
exe = os.path.join(BUILD, 'units'); raw = os.path.join(BUILD, 'uports.raw')
subprocess.check_call([exe, raw, '', 'port'])
rows = [l.split() for l in open(raw + '.txt')]; d = np.fromfile(raw, np.uint8).reshape(len(rows), 48, 48); out = b''
B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.
y, x = np.mgrid[0:48, 0:48]; v = np.clip(1.25 - np.hypot(x / 48 - .42, y / 48 - .36) * 1.6, 0, 1)
bg = np.where(v > np.tile(B4, (12, 12)) * .8 + .15, 2, 1)
UNI = np.array([rgb_of_word(w) for w in hexpal('000 001 223 445 776 310 521 753 130 362 761 410 620 740 742 267')], float)
TEAM = {0: (0x04A, 0x26E, 0x6AE)}
prev = np.zeros((48 * 6, 48 * 14, 3), np.uint8)
for i, a in enumerate(d):
    a = np.where(a > 13, 4, a); a = np.where(a > 0, a, bg); out += b''.join(tiles_of(a))
    r, c = divmod(i, 14); prev[r * 48:r * 48 + 48, c * 48:c * 48 + 48] = UNI[a]
Image.fromarray(prev).resize((prev.shape[1] * 2, prev.shape[0] * 2), Image.NEAREST).save(os.path.join(PREV, 'uports.png'))
save_res('uports', {'UPORT_GFX': out}); print('uports: %d, %d КБ' % (len(rows), len(out) // 1024))
