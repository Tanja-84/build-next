"""bot.py — бот-игрок для проверок: читает армию и базу из RAM, отдаёт приказы через почтовый ящик dbg.c."""
import struct, sys
from mdpy import *
SD = dict(NEUT=0, ME=1, E1=2, E2=3, E3=4, ALLY=5, WILD=6, X=7)
ROLES = ['HARV', 'INF', 'RNG', 'MNT', 'HVY', 'SIEGE', 'CAST', 'FLY', 'SHIP']
BT = ['HQ', 'MEAT', 'BARR', 'REF', 'STAB', 'WORK', 'TOWER', 'DOCK', 'MAST', 'ALTAR', 'WALL']
US, BS_, SS = 64, 0, 0
class Bot:
    def __init__(self, m):
        self.m = m; self.usz = m.symsz['units'] // 121; self.bsz = m.symsz['blds'] // 64; self.ssz = m.symsz['side'] // 8
    def cmd(self, c, a=0, b=0, d=0):
        m = self.m; m.w16('dbg_a', a); m.w16('dbg_b', b); m.w16('dbg_c', d); m.w16('dbg_cmd', c)
        for _ in range(30):
            m.frame(1)
            if not m.r16('dbg_cmd'): break
        return m.s16('dbg_r')
    def units(self):
        m = self.m; o = []; n = m.r16('unit_hi'); base = m.sym['units']
        for i in range(1, n + 1):
            p = base + i * self.usz; act = m.r8(p + 2)
            if act == 0 or act in (4, 5): continue
            c = m.r16(p + 8); o.append(dict(i=i, type=m.r8(p), side=m.r8(p + 1), act=act, order=m.r8(p + 3), cell=c, x=c & 63, y=c >> 6, hp=m.s16(p + 16), maxhp=m.s16(p + 18), rank=m.r8(p + 26), hero=m.r8(p + 48 - 4 + 0)))
        return o
    def blds(self):
        m = self.m; o = []; n = m.r16('bld_hi'); base = m.sym['blds']
        for i in range(1, n + 1):
            p = base + i * self.bsz; st = m.r8(p + 2)
            if st == 0: continue
            o.append(dict(i=i, type=m.r8(p), side=m.r8(p + 1), state=st, x=m.r8(p + 3), y=m.r8(p + 4), hp=m.s16(p + 8), maxhp=m.s16(p + 10)))
        return o
    def side(self, s):
        p = self.m.sym['side'] + s * self.ssz; m = self.m
        return dict(fac=m.r8(p), ichor=(m.r16(p + 4) << 16 | m.r16(p + 6)), meat=m.r16(p + 8), cap=m.r16(p + 10), nunit=m.r16(p + 16), nbld=m.r16(p + 18), kills=m.r16(p + 20), lost=m.r16(p + 22), razed=m.r16(p + 24))
    # ---- простая стратегия: дома — лимит — казармы — армия — в атаку волнами
    def play(self, frames, attack=12, verbose=True, plan=('MEAT', 'BARR', 'REF', 'MEAT', 'STAB', 'TOWER', 'MEAT', 'WORK', 'ALTAR', 'MEAT', 'BARR'), step=60):
        m = self.m; fac = self.side(1)['fac']; base = None; t = 0; log = []; last = 0; wave = 0
        while t < frames and m.r8('b_result') == 0:
            n0 = m.frames; us = self.units(); bs = self.blds(); me = self.side(1)
            mine = [b for b in bs if b['side'] == 1]; foe = [b for b in bs if 2 <= b['side'] <= 4]; army = [u for u in us if u['side'] == 1 and u['type'] % 9 and u['type'] < 54 and u['type'] % 9 != 8]; heroes = [u for u in us if u['side'] == 1 and 54 <= u['type'] < 66]
            hq = [b for b in mine if b['type'] == 0]
            if hq: base = hq[0]
            if base:
                cnt = {}
                for b in mine: cnt[b['type']] = cnt.get(b['type'], 0) + 1
                want = {}; nxt = None
                for p in plan:
                    k = BT.index(p); want[k] = want.get(k, 0) + 1
                    if cnt.get(k, 0) < want[k]: nxt = k; break
                if me['cap'] - me['meat'] < 5 and cnt.get(1, 0) < 7 and not any(b['type'] == 1 and b['state'] == 1 for b in mine): nxt = 1
                busy = any(b['state'] == 1 for b in mine)
                if nxt is not None and not busy: self.cmd(2, nxt, (base['y'] + 1) << 6 | (base['x'] + 1))
                harv = [u for u in us if u['side'] == 1 and u['type'] < 54 and u['type'] % 9 == 0]
                if len(harv) < 3: self.cmd(3, fac * 9)
                self.cmd(11)
                roles = [1, 2, 2, 1, 3, 4, 2, 5, 6]
                if me['ichor'] > (300 if nxt is None else 700): self.cmd(3, fac * 9 + roles[(t // step) % len(roles)])
                if t % 1200 < step: self.cmd(12)
            tgt = None
            en = [u for u in us if 2 <= u['side'] <= 4 or u['side'] == 7]
            if base:
                near = [u for u in en if abs(u['x'] - base['x']) + abs(u['y'] - base['y']) < 16]
                if near: tgt = near[0]
            if not tgt and (len(army) >= attack + wave or not base):
                c = army or heroes; ax = sum(u['x'] for u in c) / max(1, len(c)); ay = sum(u['y'] for u in c) / max(1, len(c)); al = foe or en
                if al: tgt = min(al, key=lambda q: abs(q['x'] - ax) + abs(q['y'] - ay)); 
            if tgt and t - last >= 180: self.cmd(1, 2, tgt['y'] << 6 | tgt['x'], 0); last = t
            for h in heroes:
                if any(abs(u['x'] - h['x']) + abs(u['y'] - h['y']) < 6 for u in en): self.cmd(10, h['i'], (t // step) % 3)
            left = step - (m.frames - n0)
            if left > 0: m.frame(left)
            t += m.frames - n0
            if verbose and (t // 3600) != ((t - (m.frames - n0)) // 3600):
                e = [self.side(s) for s in (2, 3, 4)]; log.append((t // 3600, me['ichor'], me['meat'], me['cap'], len(army), len(mine), me['kills'], me['lost'], [(q['nunit'], q['nbld'], q['ichor']) for q in e if q['nunit'] or q['nbld']])); print('мин %2d: ихор %5d мясо %d/%d армия %d зданий %d убито %d потеряно %d враг %s' % log[-1], flush=True)
        return m.r8('b_result'), t
if __name__ == '__main__':
    m = MD(); m.frame(330)
    for i in range(8): m.tap(A, 4, 24)
    b = Bot(m); print(b.usz, b.bsz, b.ssz, b.side(1), b.side(2)); print([ (u['type'], u['x'], u['y'], u['hp']) for u in b.units()][:12]); r = b.play(int(sys.argv[1]) if len(sys.argv) > 1 else 36000); print('итог', r, m.info())
    P = os.path.join(ROOT, 'build', 'preview', 'bot.png'); m.shot(P)
