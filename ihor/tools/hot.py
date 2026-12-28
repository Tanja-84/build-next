"""hot.py — раскладка циклов по строкам дизассемблера одной функции: hot(m, 'scene_draw')"""
import sys
sys.path.insert(0, '/home/user/build-next/ihor/tools')
from mdpy import *
def hot(m, fn, frames=240, top=60, group=8):
    a = np.ctypeslib.as_array((C.c_uint32 * 0x200000).in_dll(m.L, 'md_prof')); a[:] = 0; f0 = m.r32('b_frame'); m.frame(frames); nf = m.r32('b_frame') - f0
    lo = m.sym[fn]; hi = min(v for v in m.sym.values() if v > lo); seg = a[lo // 2:hi // 2].astype(float) / max(nf, 1)
    out = subprocess.check_output(['m68k-linux-gnu-objdump', '-dl', ROOT + '/build/ihor.elf', '--start-address=%d' % lo, '--stop-address=%d' % hi]).decode().splitlines(); rows = []
    for l in out:
        p = l.strip().split(':')
        try: rows.append((int(p[0], 16), l.strip()[8:].split('\t')[-1]))
        except Exception: pass
    print('%s: %.0f циклов на кадр' % (fn, seg.sum()))
    for i in range(0, len(rows), group):
        r = rows[i:i + group]; c = sum(seg[(ad - lo) // 2] for ad, _ in r)
        if c > seg.sum() / 60: print('%6.0f  %x: %s' % (c, r[0][0], ' | '.join(t for _, t in r)))
