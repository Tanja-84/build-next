"""slow.py — какие кадры не уложились в 1/60 с и чем они были заняты. slow(m, n) — m уже стоит в нужном месте."""
import sys, collections
sys.path.insert(0, '/home/user/build-next/ihor/tools')
from mdpy import *
def slow(m, n, pad=lambda i: 0, top=14, show=True, worst=0):
    a = np.ctypeslib.as_array((C.c_uint32 * 0x200000).in_dll(m.L, 'md_prof')); a[:] = 0
    syms = sorted((v, k) for k, v in m.sym.items() if v < 0x80000 and not k.startswith('.')); ad = np.array([s[0] // 2 for s in syms] + [0x40000]); nm = [s[1] for s in syms]
    per = collections.Counter(); cnt = 0; f = m.r32('b_frame'); load = []; f0 = f
    cur = np.zeros(len(nm)); W = []
    for i in range(n):
        m.frame(1, pad(i)); v = np.add.reduceat(a[:0x40000 + 1], ad[:-1])[:len(nm)].astype(float); a[:] = 0; cur += v
        g = m.r32('b_frame')
        if g != f:
            tot = cur.sum(); idle = cur[nm.index('idle_wait')]; load.append((tot - idle) / 127856)
            if (tot - idle) > 127856 * .98: cnt += 1; [per.update({nm[k]: cur[k]}) for k in np.nonzero(cur)[0] if nm[k] != 'idle_wait']
            if worst: W.append(((tot - idle) / 127856, g, cur.copy()))
            cur[:] = 0; f = g
    if show:
        L = np.array(load); print('кадров логики %d из %d; нагрузка: средняя %.0f%%, 90%%: %.0f%%, 99%%: %.0f%%, макс %.0f%%; опоздавших %d' % (f - f0, n, L.mean() * 100, np.percentile(L, 90) * 100, np.percentile(L, 99) * 100, L.max() * 100, cnt))
        s = sum(per.values()) or 1
        print('   в опоздавших:', ', '.join('%s %.0f%%' % (k, v / s * 100) for k, v in per.most_common(top)))
    if worst:
        for v, g, c in sorted(W, key=lambda q: -q[0])[:worst]: print('   кадр %d: %.0f%%:' % (g, v * 100), ', '.join('%s %.0f%%' % (nm[k], c[k] / 1278.56) for k in np.argsort(-c)[:10] if nm[k] != 'idle_wait'))
    return load
