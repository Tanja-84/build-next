"""byhand.py — кампания руками: тот же полководец, что в campaign.py, но каждый приказ он отдаёт мышью через панель, со скоростью
   человеческой руки, и пока рука занята, бой не ждёт. С -p — геймпадом: курсор левым стиком, карта правым, значки через C.
   python3 tools/byhand.py [-p] [-dСЛОЖНОСТЬ] [-mМИНУТ] [-v] 1a 2 ...   — без имён все 24 пути. «Промах» — нажал, а вышло не то, что хотел."""
import sys
import campaign as K
from campaign import *
from orders import PA_BUILD, PA_REPAIR, PA_TRAIN, PA_PAGE, ME
NOPLACE = 255
TRAINER = {0: 3, 1: 2, 2: 2, 3: 4, 4: 4, 5: 5, 6: 9, 7: 8, 8: 7}      # род войск → здание (таблица what из rom/bld.c)

class ByHand(Bot):
    def __init__(s, *a, **k):
        s.acts = 0; s.miss = {}; s.sent = {}; s.why_no = {}; super().__init__(*a, **k)
        d = s.m.rom; o = s.m.sym['btype']; s.size = [tuple(d[o + 20 * i + 6:o + 20 * i + 9]) for i in range(11)]; o = s.m.sym['skills']; z = (s.m.symsz['skills']) // 36
        s.mana = [[d[o + z * (h * 3 + k) + 8] for k in range(3)] for h in range(12)]; s.hold(4, 2)
    # ---- рука
    def hold(s, n, dx=0, dy=0, b=0, pad=0):
        for _ in range(n): s.m.L.md_mouse(1, dx, -dy, b); s.m.frame(1, pad)
    def busy(s): return s.m.r8('talk_open') or s.res()
    def goto(s, x, y):
        x = max(2, min(317, int(x))); y = max(2, min(221, int(y)))
        for _ in range(6):                                 # рывок разом, потом взгляд: попали ли
            dx, dy = x - s.m.s16('cur_x'), y - s.m.s16('cur_y'); n = (max(abs(dx), abs(dy)) + 15) // 16
            if not n or s.busy(): return
            for i in range(n): s.hold(1, dx * (i + 1) // n - dx * i // n, dy * (i + 1) // n - dy * i // n)
            s.hold(2)
    def click(s, x, y, b=1): s.goto(x, y); s.acts += 1; s.hold(3, b=b); s.hold(4)
    def key(s, k): s.acts += 1; s.hold(3, pad=k); s.hold(4)
    def fail(s, why): s.miss[why] = s.miss.get(why, 0) + 1; return -1
    def on_mini(s, c): w, h = s.m.r8('map_w'), s.m.r8('map_h'); return (c & 63) + (64 - w) // 2, 160 + (c >> 6) + (64 - h) // 2
    def cam(s): return s.m.s16('cam_x'), s.m.s16('cam_y')
    def on_scr(s, c): x, y = s.cam(); return (c & 63) * 16 + 8 - x, (c >> 6) * 16 + 8 - y
    def look(s, c, far=16):
        """показать клетку: если она уже видна, карту не дёргаем"""
        x, y = s.on_scr(c)
        if far <= x < 320 - far and far <= y < 152 - far: return
        s.click(*s.on_mini(c))
    def slot(s, act, arg=None):
        d = s.m.mem('btn', 0, 32)
        for i in range(8):
            if d[4 * i] == act and (arg is None or d[4 * i + 1] == arg): return i, d[4 * i + 3]
        return None
    def icon(s, i): s.click(228 + (i & 3) * 24, 172 + (i >> 2) * 24)
    # ---- выбрать
    def pick_bld(s, b):
        if s.m.r8('sel_bld') == b.i: return 1
        for _ in range(3):
            if s.busy(): return 0
            s.look(b.cell); x, y = s.on_scr(cell(b.x, b.y)); s.click(x + b.w * 8 - 8, y + b.h * 8 - 8); s.hold(2)
            if s.m.r8('sel_bld') == b.i: return 1
        s.fail('здание не выбралось'); return 0
    def pick_unit(s, i):
        for _ in range(4):
            q = s.m.mem('units', 64 * i, 64)
            if s.busy() or q[2] in (0, 4, 5, 6): return 0
            if s.m.r16('sel_n') == 1 and q[58]: return 1
            s.look(q[8] << 8 | q[9]); q = s.m.mem('units', 64 * i, 64); x, y = s.cam(); s.goto((q[4] << 8 | q[5]) // 16 - x, (q[6] << 8 | q[7]) // 16 - y - 5)
            q = s.m.mem('units', 64 * i, 64); x, y = s.cam(); s.click((q[4] << 8 | q[5]) // 16 - x, (q[6] << 8 | q[7]) // 16 - y - 5); s.hold(2)
            if s.m.r16('sel_n') == 1 and s.m.mem('units', 64 * i, 64)[58]: return 1
        s.fail('боец не выбрался'); return 0
    def pick_hero(s, i):
        for _ in range(6):
            if s.busy(): return 0
            if s.m.r16('sel_n') == 1 and s.m.mem('units', 64 * i, 64)[58]: return 1
            s.key(Y)
        return 0
    def at_mini(s, c, b=1): s.click(*s.on_mini(c), b)
    def strike(s, c): s.icon(0); s.at_mini(c)               # идти с боем
    def twice(s): s.hold(2, b=1); s.hold(3); s.hold(2, b=1); s.hold(4)
    # ---- те же команды, что принимает почтовый ящик, но руками
    def cmd(s, c, a=0, b=0, d=0):
        s.talk()
        if s.res(): return None
        r = [None, s.c_army, s.c_build, s.c_train][c](a, b, d) if c < 4 else {9: s.c_unit, 10: s.c_skill, 11: s.c_carts, 12: s.c_fix}[c](a, b, d)
        s.talk(); return r
    def c_army(s, o, c, fl):
        us = s.units(); a = [u for u in s.army(us) if u.type % 9 != 8 or u.type >= 54]
        if fl & 1: a = [u for u in a if u.order == 0]
        if fl & 4: a = [u for u in a if dist(u.cell, c) > 6]
        if not a: return 0
        n = len(s.army(us)); s.key(X)
        if s.m.r16('sel_n') < min(60, n): s.key(X)
        if s.m.r16('sel_n') < min(60, n) - 2 and not s.busy(): s.fail('X взял не всех')
        s.strike(c); return 0
    def c_build(s, t, near, d):
        w, h, ov = s.size[t]; m = s.m; me = s.side(1); cost = int.from_bytes(m.rom[m.sym['btype'] + 20 * t + 2:m.sym['btype'] + 20 * t + 4], 'big')
        hq = [b for b in s.blds() if b.side == ME and b.type == 0 and b.state == 2]
        if not hq or me.ichor < cost: return -2
        if not s.pick_bld(hq[0]): return -1
        q = s.slot(PA_BUILD, t)
        if not q and s.slot(PA_PAGE): s.icon(7); q = s.slot(PA_BUILD, t)
        if not q: return s.fail('нет значка стройки')
        if not q[1]: return -2
        s.icon(q[0])
        if m.r8('place_bt') != t: return s.fail('стройка не началась')
        s.look(near, 40); g = m.mem('big_buf', 0, 4096 * 6); un, bl, ps, fg = g[4096:8192], g[8192:12288], g[16384:20480], g[12288:16384]; x0, y0 = xy(near); spots = []
        own = [(b.x, b.y, b.w, b.h) for b in s.blds() if b.side == ME and b.type < 10]                              # призрак здания зелёный только рядом со своим
        for y in range(max(1, y0 - 9), min(m.r8('map_h') - h - 1, y0 + 10)):
            for x in range(max(1, x0 - 11), min(m.r8('map_w') - w - 1, x0 + 12)):
                f = [cell(x + i, y + j) for i in range(w) for j in range(h)]
                if any(not fg[c] & 128 for c in f) or not any(max(X - x - w, x - X - W, 0) <= 4 and max(Y_ - y - h, y - Y_ - H, 0) <= 4 for X, Y_, W, H in own): continue
                if t != 7:
                    if any(not ps[c] & 4 or bl[c] & 63 or un[c] for c in f): continue
                    if any(bl[cell(x + i, y - j)] for i in range(w) for j in range(1, (ov + 1 >> 1) + 1)) or any(bl[cell(x + i, y + h)] for i in range(w)): continue
                elif any(bl[c] or un[c] or ps[c] & 2 for c in f) or not 2 < sum(not ps[c] & 32 for c in f) < 8: continue
                tight = any(ps[cell(x + i, y + h)] & 2 for i in range(-1, w + 1)) or any(ps[cell(x + i, y + j)] & 2 for i in (-1, w) for j in range(h))        # не замуровать выход
                sx, sy = s.on_scr(cell(x + (w >> 1), y + (h >> 1)))
                if 6 < sx < 314 and 6 < sy < 146: spots.append((tight, max(abs(x - x0), abs(y - y0)), sx, sy))
        spots.sort(); k = 0
        for *_, x, y in spots:
            if m.r8('place_bt') == NOPLACE or s.busy() or k > 14: break
            s.click(x, y); k += 1
        if m.r8('place_bt') == NOPLACE: return 0
        s.key(B); return s.fail('не нашлось места')
    def c_train(s, t, b, d):
        me = s.side(1); q = [x for x in s.blds() if x.side == ME and x.type == TRAINER[t % 9] and x.state == 2 and x.qn < 2]; o = s.m.sym['utype'] + s.m.symsz['utype'] // 74 * t
        if not q or me.meat >= me.cap and t % 9 != 8: return 2
        q = [x for x in q if x.i == s.m.r8('sel_bld')] or sorted(q, key=lambda x: x.qn)
        if not s.pick_bld(q[0]): return -1
        k = s.slot(PA_TRAIN, t)
        if not k: return s.fail('нет значка найма')
        if not k[1]: return 1
        s.icon(k[0]); return 0
    def c_unit(s, i, c, d):
        q = s.m.mem('units', 64 * i, 64); o = d >> 8; ship = q[0] < 54 and q[0] % 9 == 8
        if s.sent.get(i, (0, 0))[0] == c and s.m.frames - s.sent[i][1] < 170: return 0      # этот корабль уже ушёл вместе с товарищами
        if not (s.pick_hero(i) if q[50] else s.pick_unit(i)): return -1
        if ship and o == 2:
            x, y = s.m.s16('cur_x'), s.m.s16('cur_y'); s.twice()      # двойной щелчок: все такие же
        for k in range(1, s.m.r16('unit_hi') + 1):
            if s.m.mem('units', 64 * k, 64)[58]: s.sent[k] = (c, s.m.frames)
        if o == 2: s.strike(c)
        else: s.at_mini(c, 2)
        return 0
    def c_skill(s, i, k, d):
        q = s.m.mem('units', 64 * i, 64); h = q[50] - 1; cd = s.m.r16('herob', (s.m.symsz['herob'] // 12) * h + 4 + 2 * k)
        if h < 0 or cd or q[49] < s.mana[h][k] or s.why_no.get((h, k), -999) > s.m.frames - 240: return 0
        if not s.pick_hero(i): return -1
        s.icon(4 + k); s.why_no[(h, k)] = s.m.frames; return 0
    def c_carts(s, *a):
        g = s.m.mem('big_buf', 16384, 4096); v = [c for c in range(4096) if g[c] & 8]
        for u in s.units():
            if u.side == ME and u.type < 54 and u.type % 9 == 0 and u.order == 0 and u.act == 1 and v and s.sent.get(u.i, (0, -999))[1] < s.m.frames - 900:
                if s.pick_unit(u.i): s.at_mini(min(v, key=lambda c: dist(c, u.cell)), 2)
                s.sent[u.i] = (0, s.m.frames)
        return 0
    def c_fix(s, *a):
        for b in [b for b in s.blds() if b.side == ME and b.state == 2 and b.hp * 4 < b.mhp * 3 and b.type < 10][:2]:
            if s.m.mem('blds', 36 * b.i + 32, 1)[0]: continue
            if s.pick_bld(b) and (q := s.slot(PA_REPAIR)): s.icon(q[0])
        return 0

class ByPad(ByHand):
    """то же геймпадом: левый стик водит курсор, правый — карту; C открывает значки, Z листает в них дома, влево от значков — мини-карта"""
    def __init__(s, *a, **k): super().__init__(*a, **k); s.m.w16('tv_pad', 1)
    def goto(s, x, y):
        x = max(6, min(313, int(x))); y = max(6, min(153, int(y)))
        if s.m.r8('in_panel'): s.key(B)
        for _ in range(8):
            dx, dy = x - s.m.s16('cur_x'), y - s.m.s16('cur_y'); n = (max(abs(dx), abs(dy)) + 6) // 7
            if not n or s.busy(): return
            for i in range(n): s.hold(1, dx * (i + 1) // n - dx * i // n, dy * (i + 1) // n - dy * i // n)
            s.hold(2)
    def click(s, x, y, b=1): s.goto(x, y); s.key(A)
    def inview(s, c, far): x, y = s.on_scr(c); return far <= x < 320 - far and far <= y < 146 - far
    def look(s, c, far=16):
        if s.inview(c, far): return
        if s.m.r8('place_bt') == NOPLACE and max(abs(v) for v in s.off(c)) > 300: return s.mini(c, A)
        for _ in range(200):                               # правый стик, пока не встанет посередине
            dx, dy = s.off(c); cam = s.cam()
            if s.busy() or abs(dx) < 24 and abs(dy) < 16: break
            for i, v in enumerate((dx, dy)): s.m.w16('tv_pad', max(-12, min(12, v)), 2 + 2 * i)
            s.hold(1)
            if s.cam() == cam: s.hold(2)
            if s.cam() == cam: break                       # край карты
        s.hold(3)
    def off(s, c): x, y = s.on_scr(c); return x - 160, y - 76
    def mini(s, c, k):
        """мини-карта с пада: в значки, влево за край, курсор на место, кнопка"""
        for _ in range(8):
            if s.m.r8('in_panel') == 2 or s.busy(): break
            s.key(LEFT if s.m.r8('in_panel') else CC)
        if s.m.r8('in_panel') != 2: return s.busy() or s.fail('карта не открылась')
        w, h = s.m.r8('map_w'), s.m.r8('map_h'); x, y = s.on_mini(cell(max(1, min(w - 2, c & 63)), max(1, min(h - 2, c >> 6))))
        if 0 < x - s.m.s16('cur_x') < 12 and y == s.m.s16('cur_y'): s.hold(1, pad=LEFT); s.hold(1)      # короткое «вправо» первым нажатием — это «назад к значкам»
        for _ in range(200):
            dx, dy = x - s.m.s16('cur_x'), y - s.m.s16('cur_y'); q = (LEFT if dx < 0 else RIGHT if dx > 0 else 0) | (UP if dy < 0 else DOWN if dy > 0 else 0)
            if not q or s.busy() or s.m.r8('in_panel') != 2: break
            s.hold(1, pad=q)
            if max(abs(dx), abs(dy)) < 6: s.hold(1)
        s.hold(2)
        if s.m.r8('in_panel') != 2: return s.busy() or s.fail('ушли с мини-карты')
        s.key(k)
    def icon(s, i):
        if s.m.r8('in_panel') != 1: s.key(CC)
        if s.m.r8('in_panel') != 1: return s.busy() or s.fail('значки не открылись')
        for _ in range(8):
            p = s.m.r8('pslot')
            if p == i or s.busy(): break
            s.key(DOWN if (p ^ i) & 4 else RIGHT if p < i else LEFT)
        s.key(A)
    def pick_bld(s, b):
        if s.m.r8('sel_bld') == b.i: return 1
        if b.type in (0, 2, 3, 4, 5, 7, 8, 9) and b.state == 2:      # дом с делом: в значках его находит Z, карта стоит на месте
            for _ in range(4):
                if s.m.r8('sel_bld') or s.busy() or not s.m.r16('sel_n'): break
                s.key(B)
            if s.m.r8('in_panel') != 1: s.key(CC)
            for _ in range(12):
                if s.m.r8('sel_bld') == b.i: return 1
                if s.busy() or s.m.r8('in_panel') != 1: break
                s.key(Z)
        return super().pick_bld(b)
    def at_mini(s, c, b=1): s.look(c, 24); s.click(*s.on_scr(c))
    def strike(s, c):
        if s.inview(c, 8): s.goto(*s.on_scr(c)); s.key(Z)
        else: s.mini(c, Z)
    def twice(s): s.hold(2, pad=A); s.hold(3); s.hold(2, pad=A); s.hold(4)

def run(a):
    SEED[0] = a[2] if len(a) > 2 else 0; key, head, log, S = K.run(a[:2]); b = LAST[0]; f = max(1, b.m.frames)
    return key, head, log + ['  рука: %d нажатий, %.0f в минуту; промахи: %s' % (b.acts, b.acts * 3600 / f, ', '.join('%s %d' % q for q in b.miss.items()) or 'нет')], S
LAST = [None]; SEED = [0]
def kept(kind):
    class Kept(kind):
        def __init__(s, *a, **k):
            LAST[0] = s; super().__init__(*a, **k)
            if SEED[0]: s.m.w16('rnd_state', SEED[0] * 0x9E37 & 65535); s.m.w16('rnd_state', SEED[0] * 0x3C6F & 65535, 2)
    return Kept
Kept = K.Bot = kept(ByHand)
if __name__ == '__main__':
    diff = 1; ks = []; n = 1
    for a in sys.argv[1:]:
        if a == '-p': K.Bot = kept(ByPad)
        elif a.startswith('-m'): Bot.limit = int(a[2:]) * 3600
        elif a.startswith('-d'): diff = int(a[2:])
        elif a.startswith('-s'): n = int(a[2:])
        elif a != '-v': ks += [k for k in RUNS if k == a or re.match(a + r'[a-z]$', k)]
    won = 0; ks = ks or list(RUNS); by = {}
    with Pool(4) as p:
        for key, head, log, S in p.imap_unordered(run, [(k, diff, i) for k in ks for i in range(n)], chunksize=1):
            by[key] = by.get(key, 0) + ('ПОБЕДА' in head); print(head); print('\n'.join(log if '-v' in sys.argv or len(ks) * n < 5 else log[-1:]), flush=True)
    if n > 1: print('побед из %d: ' % n + '  '.join('%s %d' % (k, by[k]) for k in ks if k in by))
    print('побед %d из %d' % (sum(by.values()), len(ks) * n))
