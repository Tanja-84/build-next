#!/usr/bin/env python3
"""usage.py [глава …] — сколько железа занимает игра на самом деле. Бот проигрывает все двадцать четыре пути кампании (или названные главы),
пики пишутся в web/usage.txt: их показывает страница. Полторы минуты на четырёх ядрах."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from campaign import *
import campaign as CMP
SAT = 0xF400
class Meter(Bot):
    peak = None
    def look(self, cpu=True):
        m = self.m; L = m.L
        if self.peak is None:
            L.md_vram_ptr.restype = C.POINTER(C.c_uint8); L.md_cram_ptr.restype = C.POINTER(C.c_uint16); self.peak = dict(sprites=0, colors=0, vram=0, cpu=0.0, line=0); self.v = np.ctypeslib.as_array(L.md_vram_ptr(), (0x10000,))
            self.prof = np.ctypeslib.as_array((C.c_uint32 * 0x200000).in_dll(L, 'md_prof')); lo = m.sym['idle_wait']; hi = min(x for x in m.sym.values() if x > lo); self.idle = (lo // 2, hi // 2); self.prof[:] = 0
        v = self.v; T = v[SAT:SAT + 640].astype(int); k = i = n = 0; rows = np.zeros(512, int)
        while n < 80:
            a = k * 8; y = ((T[a] << 8) | T[a + 1]) & 0x3FF; h = (T[a + 2] & 3) + 1; x = ((T[a + 6] << 8) | T[a + 7]) & 0x1FF
            if 128 - 32 < y < 128 + 224 and x: i += 1; rows[y:y + h * 8] += 1
            k = T[a + 3] & 127; n += 1
            if not k or k > 79: break
        p = self.peak; p['sprites'] = max(p['sprites'], i); p['line'] = max(p['line'], int(rows.max()))
        p['vram'] = max(p['vram'], int((v.reshape(-1, 32).any(1)).sum()) * 32 / 1024)
        fb = np.ctypeslib.as_array(m.L.md_fb(), (224 * 320,)); p['colors'] = max(p['colors'], len(np.unique(fb)))
        if not cpu: return
        s = float(self.prof.sum()); q = float(self.prof[self.idle[0]:self.idle[1]].sum()); self.prof[:] = 0
        if s: p['cpu'] = max(p['cpu'], (s - q) / s * 100)
def one(key):
    k, ch, fl = CMP.RUNS[key]; b = Meter(k, ch, fl, shots=False, diff=1); b.limit = 5 * 3600; b.look(); step = b.m.frame; done = 0
    def frame(n=1, pad=0):          # смотрим каждые 20 кадров, в разговорах тоже; загрузка процессора — по секундам
        nonlocal done
        while n > 0:
            j = min(n, 20 - done % 20); step(j, pad); done += j; n -= j
            if not done % 20: b.look(not done % 60)
    b.m.frame = frame; getattr(CMP, 'm%d' % k)(b); b.look(); return key, b.peak, b.m.info()['sp_min'], b.m.info()['dma_over']
if __name__ == '__main__':
    with Pool(4) as p: R = p.map(one, sys.argv[1:] or list(CMP.RUNS), chunksize=1)
    for r in R: print(r)
    P = {k: max(r[1][k] for r in R) for k in R[0][1]}
    m = MD(); ram = m.sym['__bss_end'] & 0xFFFF; stack = max(0x10000 - (r[2] & 0xFFFF) for r in R)
    out = dict(P, ram=ram + stack, stack=stack)
    with open(os.path.join(ROOT, 'web', 'usage.txt'), 'w') as f:
        f.write('# пики по боям кампании (%s), tools/usage.py\n' % ' '.join(r[0] for r in R) + ''.join('%s = %.1f\n' % kv for kv in sorted(out.items())))
    print(out)
