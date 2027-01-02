"""campaign.py — бот-полководец проходит миссии похода от первой реплики до победы.
   python3 tools/campaign.py 1 2 3a 3b ...   — номер миссии и ветка выбора; без аргументов — все."""
import re, struct, sys, time, os
from multiprocessing import Pool
from mdpy import *
H = open(os.path.join(BUILD, 'assets.h')).read()
PT = {k: int(v) for k, v in re.findall(r'(\w+) = (\d+)', re.search(r'enum MapPoint \{(.*?)\}', H, re.S).group(1))}
BT = ['HQ', 'MEAT', 'BARR', 'REF', 'STAB', 'WORK', 'TOWER', 'DOCK', 'MAST', 'ALTAR', 'WALL']
MW = 64
def xy(c): return c & 63, c >> 6
def cell(x, y): return y << 6 | x
def dist(a, b): ax, ay = xy(a); bx, by = xy(b); return max(abs(ax - bx), abs(ay - by))
class U: pass
class Bot:
    def __init__(s, k, choice=(), flags=0, seed=16, skill=1.0, shots=True, diff=1, m=None):
        s.m = m = m or MD(); s.k = k; s.choice = list(choice); s.log = []; s.S = []; s.fr = s.lf = 0; s.slow = 1; s.shots = shots; s.skill = skill; s.note = []
        for _ in range(0 if m.frames else seed): m.w16('dbg_boot', 3); m.w16('dbg_arg', k - 1 | (128 | diff << 5 | flags) << 8); m.frame(1)
        s.diff = diff; s.t0 = 0; s.lastcmd = 0; s.asked = 0; s.t = 0; s.seen = 0; s.trail = {}; s.mill = 0; s.mills = {}; s.millx = []
        for _ in range(300):
            m.frame(2)
            if m.r32('b_frame') > 2: break
    # ---- память
    def units(s):
        n = s.m.r16('unit_hi'); d = s.m.mem('units', 64, n * 64); o = []
        for i in range(n):
            q = d[i * 64:i * 64 + 64]
            if q[2] == 0 or q[2] in (4, 5): continue
            u = U(); u.i = i + 1; u.type, u.side, u.act, u.order = q[0], q[1], q[2], q[3]; u.cell = q[8] << 8 | q[9]; u.goal = q[12] << 8 | q[13]; u.hp, u.mhp = struct.unpack('>hh', q[16:20]); u.tgt, u.atgt, u.rank = q[24], q[25], q[26]; u.stuck = q[31]; u.reload = q[23]; u.home = q[14] << 8 | q[15]; u.hero = q[50]; u.buff = q[56]; u.load = q[49]; u.tag = q[60]; o.append(u)
        return o
    def blds(s):
        n = s.m.r16('bld_hi'); d = s.m.mem('blds', 36, n * 36); o = []
        for i in range(n):
            q = d[i * 36:i * 36 + 36]
            if q[2] == 0: continue
            b = U(); b.i = i + 1; b.type, b.side, b.state, b.x, b.y, b.w, b.h = q[0], q[1], q[2], q[3], q[4], q[5], q[6]; b.hp, b.mhp = struct.unpack('>hh', q[8:12]); b.qn = q[29]; b.tag = q[34]; b.cell = cell(b.x + b.w // 2, b.y + b.h // 2); o.append(b)
        return o
    def side(s, k):
        q = s.m.mem('side', k * 48, 48); o = U(); o.fac, o.foe = q[0], q[2]; o.ichor = struct.unpack('>i', q[4:8])[0]; o.meat, o.cap = struct.unpack('>HH', q[8:12]); o.nunit, o.nbld, o.kills, o.lost, o.razed = struct.unpack('>5H', q[16:26]); o.mined = struct.unpack('>H', q[38:40])[0]; o.have = struct.unpack('>H', q[42:44])[0]; return o
    def ghosts1(s):
        un = s.m.mem('big_buf', 4096, 4096); d = s.m.mem('units', 0, 64 * 121); o = {}
        for c in range(4096):
            if un[c]:
                q = d[un[c] * 64:un[c] * 64 + 64]
                if q[2] in (0, 5) or c not in (q[8] << 8 | q[9], q[10] << 8 | q[11]): o[(xy(c), un[c])] = (q[0], q[2])
        return o
    def ghosts(s):
        """клетки, занятые никем. Кадр может кончиться посреди шага, поэтому верим только следу, пережившему два взгляда"""
        a = s.ghosts1()
        if not a: return []
        s.m.frame(5); b = s.ghosts1()
        return [k + v for k, v in a.items() if k in b]
    def why(s):
        p = s.m.r32('lose_why'); r = b''
        while p and len(r) < 60:
            ch = s.m.rom[p + len(r)]
            if not ch: break
            r += bytes([ch])
        return r.decode('cp1251')
    def var(s, i): return s.m.s16('ms_var', 2 * i)
    def res(s): return s.m.r8('b_result')
    # ---- приказы
    def talk(s):
        m = s.m; n = 0
        while m.r8('talk_open') and n < 400 and not s.res():
            a = m.r8('talk_ask')
            if a:
                s.shot(); c = s.choice.pop(0) if s.choice else 0; s.note.append('выбор %d из %d' % (c, a)); m.frame(26)      # раньше игра ответа не примет: вдруг это щелчок по полю
                for _ in range(c): m.tap(DOWN, 3, 4)
                m.tap(A, 3, 6)
            else: m.tap(A, 2, 5)
            n += 1
        return n
    def cmd(s, c, a=0, b=0, d=0):
        m = s.m; m.w16('dbg_a', a); m.w16('dbg_b', b); m.w16('dbg_c', d); m.w16('dbg_cmd', c)
        for _ in range(60):
            m.frame(1)
            if not m.r16('dbg_cmd'): return m.s16('dbg_r')
            if m.r8('talk_open'): s.talk()
            if s.res(): break
        return None
    def shot(s):
        if s.shots and len(s.S) < 60: s.S.append(s.m.fb())
    def army(s, us): return [u for u in us if u.side == 1 and (u.type < 54 and u.type % 9 not in (0, 8) or 54 <= u.type < 66 or u.type >= 66 and u.type != 73)]
    # ---- хозяйство: чего нет в списке — строим, свободную казну — в армию
    plan = ['MEAT', 'BARR', 'REF', 'MEAT', 'STAB', 'TOWER', 'MEAT', 'WORK', 'ALTAR', 'MEAT', 'BARR', 'MEAT', 'TOWER', 'MEAT']
    roles = [1, 2, 2, 1, 3, 4, 2, 5, 6]; harv = 3; keep = 0
    def econ(s, us, bs, me):
        mine = [b for b in bs if b.side == 1]; hq = [b for b in mine if b.type == 0]
        if not hq: return
        base = hq[0]; cnt = {}; tech = s.m.r32('tech_mask')
        for b in mine: cnt[b.type] = cnt.get(b.type, 0) + 1
        want = {}; nxt = None
        for p in s.plan:
            k = BT.index(p)
            if not tech >> k & 1: continue
            want[k] = want.get(k, 0) + 1
            if cnt.get(k, 0) < want[k]: nxt = k; break
        if me.cap - me.meat < 5 and cnt.get(1, 0) < 8 and tech >> 1 & 1 and not any(b.type == 1 and b.state == 1 for b in mine): nxt = 1
        busy = any(b.state == 1 for b in mine)
        if nxt is not None and not busy:
            at = base.cell if nxt != 7 else getattr(s, 'dock', base.cell)
            s.cmd(2, nxt, at)
        fac = me.fac; hv = [u for u in us if u.side == 1 and u.type < 54 and u.type % 9 == 0]
        if tech >> 16 & 1 and len(hv) < s.harv: s.cmd(3, fac * 9)
        s.cmd(11)
        if tech >> 16 & 1 and len(hv) < min(2, s.harv) and cnt.get(3): return                 # без телег копим на телегу, а не на пехоту
        if me.ichor > (s.keep or (250 if nxt is None or busy else 520)):
            r = s.roles[(s.t // 60) % len(s.roles)]
            if tech >> (16 + r) & 1: s.cmd(3, fac * 9 + r)
        if s.t % 1200 < 60: s.cmd(12)
    def skills(s, us):
        en = [u for u in us if u.side in s.foes()]
        for h in us:
            if h.side == 1 and h.hero and any(dist(u.cell, h.cell) < 6 for u in en): s.cmd(10, h.i, (s.t // 60) % 3)
    def save(s, us, bs):
        """раненых героев внимательный игрок отводит"""
        f = s.foes(); hq = [b for b in bs if b.side == 1 and b.type == 0]; hot = s.food()
        for h in us:
            if h.side == 1 and h.hero and h.buff & 0x90 == 0x90: # упал: двое ближайших — к нему
                for u in sorted((u for u in us if u.side == 1 and u.i != h.i and u.type % 9), key=lambda u: dist(u.cell, h.cell))[:2]: s.cmd(9, u.i, h.cell, 1 << 8)
                continue
            if h.side == 1 and h.hero and h.hp * 2 < h.mhp:      # рядом стоит похлёбка — поест
                pot = [c for c in hot if dist(c, h.cell) < 14]
                if pot: s.cmd(9, h.i, min(pot, key=lambda c: dist(c, h.cell)), 1 << 8); continue
            if h.side != 1 or not h.hero or h.hp * 5 >= h.mhp * 2: continue
            en = [u for u in us if u.side in f and dist(u.cell, h.cell) < 9 and u.act != 6]
            if not en: continue
            x, y = xy(h.cell); ex = sum(xy(u.cell)[0] for u in en) / len(en); ey = sum(xy(u.cell)[1] for u in en) / len(en); L = max(abs(x - ex), abs(y - ey), 1)
            to = hq[0].cell if hq and dist(hq[0].cell, h.cell) < 40 else cell(int(min(62, max(1, x + (x - ex) / L * 9))), int(min(62, max(1, y + (y - ey) / L * 9))))
            s.cmd(9, h.i, to, 1 << 8)
    def food(s):
        d = s.m.mem('items', 0, 64); return [d[i] << 8 | d[i + 1] for i in range(0, 64, 4) if d[i + 2] == 2]
    def foes(s): f = s.side(1).foe; return [i for i in range(8) if f >> i & 1]
    # ---- сторож: боец идёт, а с места не сдвигается — ни удара, ни дороги
    def watch(s, us):
        if s.t - s.seen < 55: return
        s.seen = s.t; now = {}
        for u in us:
            if u.act == 6 or u.type >= 66 or u.type % 9 == 0 and u.type < 54: continue          # мирные, звери, сборщики бродят по делу
            h = s.trail.get(u.i, [])[-9:] + [(u.cell, u.act == 3 or u.reload > 0, u.type)]; now[u.i] = h
            if len(h) < 10 or h[0][2] != u.type or any(q[1] for q in h): continue
            X = [q[0] & 63 for q in h]; Y = [q[0] >> 6 for q in h]
            if max(X) - min(X) <= 2 and max(Y) - min(Y) <= 2 and sum(a[0] != b[0] for a, b in zip(h, h[1:])) >= 5:
                s.mill += 1; k = (u.side, u.order, u.atgt > 0); s.mills[k] = s.mills.get(k, 0) + 1
                if len(s.millx) < 400: s.millx.append('%d:%02d №%d тип %d ст %d пр %d цель %d/%d %s→%s стоп %d' % (s.t // 3600, s.t // 60 % 60, u.i, u.type, u.side, u.order, u.tgt, u.atgt, xy(u.cell), xy(u.goal), u.stuck))
        s.trail = now
    # ---- шаг мира
    def tick(s, n=60):
        s.talk(); m = s.m; f0 = m.frames; l0 = m.r32('b_frame'); us = s.units(); bs = s.blds(); me = s.side(1)
        s.watch(us); s.econ(us, bs, me); s.skills(us); s.save(us, bs)
        if n > m.frames - f0: m.frame(n - (m.frames - f0))
        if not m.r8('talk_open') and not s.res(): s.fr += m.frames - f0; s.lf += m.r32('b_frame') - l0
        s.talk(); s.t += m.frames - f0
        if s.t % 1200 < 60 and not s.res():
            g = s.ghosts()
            if g and not any('призраки' in n for n in s.note): s.note.append('призраки %s' % g[:4])
        if s.t // 3600 != s.t0:
            s.t0 = s.t // 3600; e = [s.side(q) for q in (2, 3, 4, 5)]; a = s.army(us)
            v = s.lf / max(1, s.fr); s.slow = min(s.slow, v); s.fr = s.lf = 0
            s.log.append('  мин %2d %3d%% %-14s ихор %5d мясо %2d/%2d армия %2d зданий %2d уб %3d пот %3d враги %s' % (s.t0, v * 100, s.at, me.ichor, me.meat, me.cap, len(a), sum(1 for b in bs if b.side == 1), me.kills, me.lost, ' '.join('%d+%d' % (q.nunit, q.nbld) for q in e)))
        return us, bs, me
    at = ''
    limit = 60 * 60 * 25
    def over(s): return s.res() or s.t > s.limit
    def until(s, cond, name='ждём', n=60):
        s.at = name
        while not s.over():
            us, bs, me = s.tick(n)
            if cond(us, bs, me): return 1
        return 0
    def grow(s, n, name='армия'): return s.until(lambda us, bs, me: len(s.army(us)) >= n, name)
    def go(s, c, r=5, name=None, clear=6, mx=9000, who=None, need=1):
        """все вперёд с боем до клетки c; потом ждём, пока вокруг станет пусто"""
        s.at = name or 'идём %d,%d' % xy(c); last = -999; t0 = s.t
        while not s.over() and s.t - t0 < mx:
            us, bs, me = s.tick(40); f = s.foes(); a = s.army(us)
            if who is not None: a = [u for u in a if u.hero and u.hero - 1 in who]
            near = [u for u in a if dist(u.cell, c) <= r]
            en = [u for u in us if u.side in f and dist(u.cell, c) <= clear]
            if len(near) >= need and not en: return 1
            if s.t - last > 240: s.cmd(1, 2, c, 2 if s.t - t0 < 60 else 7); last = s.t      # зовём только отставших
        if not s.over(): s.note.append('не дошли: ' + s.at)
        return 0
    def lead(s, c, r=4, who=(0,), mx=2400):
        """герои сами подходят к месту: сценарий ждёт их, а не толпу"""
        t0 = s.t; last = -999
        while not s.over() and s.t - t0 < mx:
            us, bs, me = s.tick(40); h = [u for u in us if u.side == 1 and u.hero and u.hero - 1 in who]
            if h and all(dist(u.cell, c) <= r for u in h): return 1
            if s.t - last > 200:
                last = s.t
                for u in h:
                    if dist(u.cell, c) > r: s.cmd(9, u.i, c, 1 << 8)
        return 0
    def wait(s, cond, t):
        t0 = s.t
        while not s.over() and s.t - t0 < t:
            s.tick(30)
            if cond(): return 1
        return 0
    def raze(s, sd, size=10, name=None, mx=40000, stop=None):
        """добить сторону: ближайшее здание, потом бойцы; если армия мала — копим у базы"""
        s.at = name or 'штурм %d' % sd; last = -999; t0 = s.t; wave = size
        while not s.over() and s.t - t0 < mx:
            us, bs, me = s.tick(60); a = [u for u in s.army(us)]
            if stop and stop(us, bs, me): return 1
            tg = [b for b in bs if b.side == sd and b.type != 10] or [u for u in us if u.side == sd and (u.type >= 54 or u.type % 9 != 8)]
            if not tg: return 1
            hq = [b for b in bs if b.side == 1 and b.type == 0]; f = s.foes(); home = hq[0].cell if hq else None
            thr = [u for u in us if u.side in f and home is not None and dist(u.cell, home) < 11]
            if thr: c = thr[0].cell
            elif len(a) >= wave or not hq: ax = sum(xy(u.cell)[0] for u in a) / max(1, len(a)); ay = sum(xy(u.cell)[1] for u in a) / max(1, len(a)); q = min(tg, key=lambda b: abs(xy(b.cell)[0] - ax) + abs(xy(b.cell)[1] - ay)); c = q.cell; wave = max(3, size // 2)
            else: wave = size; continue
            if s.t - last > 200: s.cmd(1, 2, c, 2); last = s.t
        return 0

# ---------- планы миссий: как их прошёл бы внимательный игрок ----------
VIL, LIB, GROB, URGA, LOR = 1, 2, 4, 8, 16
def m1(b):
    b.plan = ['MEAT', 'BARR', 'MEAT', 'BARR', 'MEAT']; b.grow(12); b.go(PT['M1_CROSS'], 6); b.go(PT['M1_VIL'], 8); b.until(lambda u, q, m: b.var(1) or 0, 'разговор', 30)
    if b.var(1) == 1: b.grow(12, 'копим'); b.go(PT['M1_CAMP'], 5); b.raze(2, 9)
    else: b.go(PT['M1_VIL'], 4); b.raze(3, 6)
def m2(b):
    b.harv = 4; b.grow(12); b.go(PT['M2_WELL'], 3); n = 16
    while not b.over() and not b.var(4): b.grow(n); b.go(PT['M2_CAGE'], 3, mx=5000, name='клетка') and b.lead(PT['M2_CAGE'] + MW, 3) and b.wait(lambda: b.var(4), 600); n = min(n + 6, 34)      # отбили — копим побольше и снова
    b.raze(2, 14); b.until(lambda u, q, m: m.mined >= 2500, 'добыча')
def m3(b):
    P = PT; b.go(P['M3_W1'], 3, mx=3000); b.go(P['M3_W2'], 3)
    def cart(k):
        b.at = 'телеги %d' % k; idle = 0
        while not b.over():
            us, bs, me = b.tick(30); c = [u for u in us if u.tag == 50]
            if b.var(0) > k or not c: return 1
            idle = 0 if b.var(4) else idle + 1
            if idle > 12: b.go(c[0].cell, 4, mx=2400, clear=8); b.lead(c[0].cell, 8); idle = 0; b.at = 'телеги %d' % k
    cart(1); cart(2); b.go(P['M3_W3'], 4); cart(3); b.go(P['M3_W4'], 4); b.go(P['M3_NEST'], 3); b.until(lambda u, q, m: b.var(2), 'Сэлие', 30); b.go(P['M3_W4'], 3); cart(4); b.go(P['M3_W5'], 4); cart(5); b.go(P['M3_W6'], 4); b.go(P['M3_W7'], 5); b.until(lambda u, q, m: b.var(3), 'Двор', 30); b.go(P['M3_W6'], 4); cart(6); b.go(P['M3_W8'], 5); cart(7); b.go(P['M3_EXIT'], 5); cart(9)
def m4(b):
    P = PT; b.until(lambda u, q, m: 1, 'свадьба'); pot = cell(39, 37); b.go(pot, 5, need=4)
    for _ in range(40):
        if b.m.r8('item_story') or b.over(): break
        h = [u for u in b.units() if u.hero and u.side == 1]; h and b.cmd(9, h[0].i, pot, 1 << 8); b.tick(60)
    b.go(P['M4_DOOR'] + 2, 3, need=3); b.lead(P['M4_DOOR'] + 2, 4, (0, 1, 2)); b.go(P['M4_EXIT'], 4, need=6, name='сток'); b.lead(P['M4_EXIT'], 4, (0, 1, 2), 99999)
def m5(b):
    P = PT; b.go(P['M5_PIT1'], 2); b.until(lambda *a: b.var(1) >= 1, 'клетка 1', 30); b.go(P['M5_PIT2'], 2); b.until(lambda *a: b.var(1) >= 2, 'клетка 2', 30); b.go(P['M5_PIT3'], 2); b.until(lambda *a: b.var(1) >= 3, 'клетка 3', 30); b.go(P['M5_PIT4'], 2); b.until(lambda *a: b.var(1) >= 4, 'клетка 4', 30); b.go(P['M5_HQ'], 5); b.until(lambda *a: b.var(2) > 0, 'контора', 30); b.plan = ['MEAT', 'TOWER', 'TOWER', 'MEAT', 'TOWER', 'BARR', 'TOWER', 'TOWER']; guard(b, P['M5_HQ'], lambda: 0)
def guard(b, c, done, name='оборона'):
    b.at = name; last = -999
    while not b.over() and not done():
        us, bs, me = b.tick(60); f = b.foes(); near = [u for u in us if u.side in f and dist(u.cell, c) < 15 and u.act != 6]
        if b.t - last > 200: b.cmd(1, 2, near[0].cell if near else c, 6 if near else 7); last = b.t
def m6(b):
    P = PT; b.plan = ['MEAT', 'BARR', 'REF', 'DOCK', 'MEAT', 'DOCK', 'MEAT', 'TOWER', 'MEAT', 'MEAT']; b.dock = P['M6_DOCK']; b.roles = [8, 8, 2, 8, 8, 1]; b.harv = 4; b.at = 'флот'; last = -999; big = 7
    while not b.over():
        us, bs, me = b.tick(60); f = b.foes(); sh = [u for u in us if u.side == 1 and u.type % 9 == 8 and u.type < 54]
        b.roles = [8] if len(b.army(us)) - len(sh) >= 8 else [8, 8, 2, 8, 8, 1]
        near = [u for u in us if u.side in f and u.tag != 50 and dist(u.cell, P['M6_DOCK']) < 14 and u.type % 9 == 8]
        snake = [u for u in us if u.tag == 50]; tg = None
        if near: tg = near[0].cell
        elif len(sh) >= (4 if snake else big):
            if snake: tg = snake[0].cell
            else: q = [x for x in bs if x.side == 2 and x.type in (0, 7)] or [x for x in bs if x.side == 3 and x.side in f and x.type in (0, 7)] or [x for x in bs if x.side in f and x.side in (2, 3)]; tg = min(q, key=lambda x: dist(x.cell, sh[0].cell)).cell if q else None
            big = 4
        else: big = 7
        if tg is not None and b.t - last > 180:
            last = b.t
            for u in sh: b.cmd(9, u.i, tg, 2 << 8)
def m7(b): b.plan = ['MEAT', 'TOWER', 'BARR', 'TOWER', 'MEAT', 'TOWER', 'WORK', 'MEAT', 'TOWER', 'ALTAR', 'TOWER', 'MEAT', 'TOWER']; b.roles = [2, 2, 1, 2, 6, 2, 4]; guard(b, PT['M7_BASE'], lambda: 0)
def m8(b):
    P = PT; b.grow(12); b.go(P['M8_VIL'], 4); b.go(P['M8_MUTE'], 2); b.go(P['M8_LANT'], 3); b.raze(2, 12)
def m9(b):
    P = PT; b.plan = ['REF', 'MEAT', 'TOWER', 'MEAT', 'BARR', 'MEAT', 'ALTAR', 'MEAT']; b.at = 'обозы'; last = -999; b.go(P['M9_INN'], 3)
    while not b.over() and b.var(1) < 5:
        us, bs, me = b.tick(60); c = [u for u in us if u.tag in (60, 61)]
        if b.t - last > 120: b.cmd(1, 2, c[0].cell if c else P['M9_R2'] - 6, 4 if c else 5); last = b.t
    b.raze(2, 16)
def m10(b): P = PT; b.grow(11); b.raze(3, 9); b.grow(18); b.go(P['M10_ICE'], 4); b.go(P['M10_DRAG'], 3); b.grow(22); b.go(P['M10_G1'], 4, clear=8); b.go(P['M10_MID'], 5); b.grow(18); b.go(P['M10_G2'], 5, clear=8); b.raze(2, 16)
def m11(b): P = PT; b.grow(18); b.go(P['M11_PRESS'], 4); b.until(lambda *a: b.var(1), 'типография', 30); b.grow(24); b.go(P['M11_BR'] - 6 * MW, 5, clear=8); b.raze(2, 18, stop=lambda us, bs, me: any(u.tag == 80 for u in us)); b.at = 'Агата'; guard(b, P['M11_PAL'] + 2 * MW, lambda: 0, 'Агата')
def m12(b): P = PT; b.go(cell(13, 52), 3); b.go(P['M12_P1'], 4); b.go(P['M12_P2'], 4); b.go(P['M12_P3'], 4); b.go(cell(15, 20), 4); b.go(P['M12_DUEL'], 3, who=[0]); guard(b, P['M12_DUEL'], lambda: 0, 'дуэль')
def m13(b): P = PT; b.grow(20); b.go(P['M13_HEART'] + 5 * MW, 4); b.until(lambda *a: b.var(2) > 0, 'песня', 30); guard(b, P['M13_HEART'] + 5 * MW, lambda: 0, 'песня')
RUNS = {'1a': (1, [0], 0), '1b': (1, [1], 0), '2': (2, [], 1), '3a': (3, [0], 1), '3b': (3, [1], 1), '4': (4, [], 1), '5': (5, [], 1), '6a': (6, [], GROB), '6b': (6, [], 0), '7a': (7, [0], 5), '7b': (7, [1], 5), '8': (8, [], 5), '9a': (9, [0], 5), '9b': (9, [1], 5), '10a': (10, [0], 5 | URGA), '10b': (10, [1], 5), '11a': (11, [0, 0], 5 | URGA), '11b': (11, [1, 1], 7), '11c': (11, [2, 1], 0), '12a': (12, [0], 5 | URGA), '12b': (12, [1], 5), '13a': (13, [0], 5 | URGA), '13b': (13, [1], 5 | LOR), '13c': (13, [2], 21)}
def run(a):
    key, diff = a; k, ch, fl = RUNS[key]; t = time.time(); b = Bot(k, ch, fl, diff=diff); b.shot()
    try:
        globals()['m%d' % k](b); b.until(lambda *a: 0, 'конец')
    except Exception as e: import traceback; b.note.append('ОШИБКА ' + traceback.format_exc()[-300:])
    r = b.res(); b.shot(); b.m.frame(120); b.shot(); i = b.m.info(); q = b.side(1)
    head = '%-4s %s  время %d:%02d  ихор %d  убито %d потеряно %d  сбои %s  стек %d  скорость от %d%%  топчутся %d с  на «%s»  %s  [%.0f с]' % (key, ['НЕ КОНЧЕНО', 'ПОБЕДА', 'ПОРАЖЕНИЕ', 'ВЫХОД', 'ЗАНОВО'][r], b.t // 3600, b.t // 60 % 60, q.mined, q.kills, q.lost, (i['faults'], i['dma_over'], i['unmapped'], i['ymviol']), 0x1000000 - i['sp_min'], b.slow * 100, b.mill, b.at, '; '.join(([b.why()] if r == 2 else []) + b.note), time.time() - t)
    if b.mill: b.log.append('  топчутся (сторона, приказ, есть цель): ' + ', '.join('%s — %d' % q for q in sorted(b.mills.items(), key=lambda q: -q[1])[:8])); b.log += ['    ' + q for q in b.millx[::max(1, len(b.millx) // 12)][:14]]
    return key, head, b.log, b.S
if __name__ == '__main__':
    diff = 1; ks = []
    for a in sys.argv[1:]:
        if a == "-v": continue
        if a.startswith("-m"): Bot.limit = int(a[2:]) * 3600; continue
        if a.startswith("-d"): diff = int(a[2:])
        else: ks += [k for k in RUNS if k == a or re.match(a + r'[a-z]$', k)]
    ks = ks or list(RUNS); D = os.path.join(ROOT, 'build', 'preview', 'camp'); os.makedirs(D, exist_ok=True)
    with Pool(4) as p:
        for key, head, log, S in p.imap_unordered(run, [(k, diff) for k in ks], chunksize=1):
            print(head)
            if len(ks) < 6 or "-v" in sys.argv: print('\n'.join(log))
            sys.stdout.flush(); r = (len(S) + 3) // 4; o = np.zeros((r * 226, 4 * 322, 3), np.uint8)
            for i, x in enumerate(S): o[i // 4 * 226:i // 4 * 226 + 224, i % 4 * 322:i % 4 * 322 + 320] = x
            Image.fromarray(o).save(os.path.join(D, key + '.png'))
