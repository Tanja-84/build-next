"""gen_units.py — обжиг юнитов (art/units.cpp) и упаковка кадров для прямого DMA."""
import subprocess
from mdart import *
exe = os.path.join(BUILD, 'units'); raw = os.path.join(BUILD, 'units.raw')
subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', os.path.join(ROOT, 'art', 'units.cpp'), '-o', exe], stderr=subprocess.DEVNULL)
subprocess.check_call([exe, raw])
d = np.fromfile(raw, np.uint8); o = 0; res = {}; rows = []; en = []; blob = b''
for l in open(raw + '.txt'):
    n, *v = l.split(); s, nw, na, nd, team, dirs = map(int, v)
    k = dirs * (nw + na) + nd; a = d[o:o + k * s * s].reshape(k, s, s); o += k * s * s
    out = b''
    for f in a:
        f = np.where(f > 13, 4, f)                      # 14-15 в спрайтах запрещены (операторы тени)
        if s == 64: out += b''.join(sprite_bytes(f[y:y + 32, x:x + 32]) for y in (0, 32) for x in (0, 32))
        else: out += sprite_bytes(f)
    rows.append('{0x%X,%d,%d,%d,%d,%d}' % (len(blob), s // 8, nw, na, nd, dirs)); en.append('UG_' + n); blob += out
res['UNIT_GFX'] = blob
res['_e'] = 'enum UGfxId { ' + ', '.join(en) + ', UG_COUNT };'
res['_t'] = '#define UNIT_GFX_ROWS ' + ','.join(rows)
save_res('units', res)
print('units: %d видов, %d КБ' % (len(en), len(blob) // 1024))
