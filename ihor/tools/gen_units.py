"""gen_units.py — обжиг юнитов (art/units.cpp) и упаковка кадров для прямого DMA."""
import struct, subprocess
from mdart import *
exe = os.path.join(BUILD, 'units'); raw = os.path.join(BUILD, 'units.raw')
subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', os.path.join(ROOT, 'art', 'units.cpp'), '-o', exe], stderr=subprocess.DEVNULL)
subprocess.check_call([exe, raw])
d = np.fromfile(raw, np.uint8); o = 0; res = {}; rows = []; en = []; blob = b''; frm = b''; nf = full = 0; seen = {}
def put(f, cx, cy, half):
    """кадр обрезан по контуру: на строке у приставки всего 320 точек спрайтов, пустые в них не нужны.
    Запись (8 байт): плитка в UNIT_GFX, размер для VDP, сдвиг по x прямой и отражённый, сдвиг по y, плиток"""
    global blob, frm, nf, full
    s = f.shape[0]; ys, xs = np.nonzero(f); full += (s // 8) ** 2; nf += 1
    if not len(ys): frm += struct.pack('>HHbbbB', 0, 0, 0, 0, 0, 0); return
    x0, y0 = int(xs.min()), int(ys.min()); w, h = (int(xs.max()) - x0) // 8 + 1, (int(ys.max()) - y0) // 8 + 1
    b = sprite_bytes(np.pad(f, ((0, 8), (0, 8)))[y0:y0 + h * 8, x0:x0 + w * 8])
    if b not in seen: seen[b] = len(blob) // 32; blob += b
    frm += struct.pack('>HHbbbB', seen[b], (w - 1) << 10 | (h - 1) << 8, x0 - cx, 2 * half - cx - x0 - w * 8, y0 - cy, w * h)
for l in open(raw + '.txt'):
    n, *v = l.split(); s, nw, na, nd, team, dirs = map(int, v)
    k = dirs * (nw + na) + nd; a = d[o:o + k * s * s].reshape(k, s, s); o += k * s * s
    rows.append('{%d,%d,%d,%d,%d,%d}' % (nf, s // 8, nw, na, nd, dirs)); en.append('UG_' + n)
    for f in a:
        f = np.where(f > 13, 4, f)                      # 14-15 в спрайтах запрещены (операторы тени)
        if s == 64:                                     # четыре четверти, сдвиги — от угла своей
            for y in (0, 32):
                for x in (0, 32): put(f[y:y + 32, x:x + 32], 0, 0, 16)
        else: put(f, s // 2, {16: 10, 24: 17, 32: 23}[s], s // 2)
assert len(blob) < 65536 * 32
res['UNIT_GFX'] = blob; res['UNIT_FRM'] = frm
res['_e'] = 'enum UGfxId { ' + ', '.join(en) + ', UG_COUNT };'
res['_t'] = '#define UNIT_GFX_ROWS ' + ','.join(rows)
save_res('units', res)
print('units: %d видов, %d кадров, %d КБ (без обрезки %d)' % (len(en), nf, len(blob) // 1024, full * 32 // 1024))
