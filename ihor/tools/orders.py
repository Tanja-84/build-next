"""orders.py — все приказы через настоящий интерфейс: рота, сборщик, стройка, наём, ремонт, стены, умения, продажа.
   python3 tools/orders.py [мышь] [пад] [-s КУДА]   — без имён оба прохода разом; -s — лист снимков, по одному на проверку.
   Бот кампании командует в обход панели, через ячейки отладки. Здесь нажимают только кнопки, а память читают: что изменилось в мире."""
import sys
from multiprocessing import Pool
from mdpy import *
MW, ME = 64, 1
O_NONE, O_MOVE, O_AMOVE, O_ATTACK, O_HOLD, O_PATROL, O_HARVEST, O_RETURN = range(8)
PA_AMOVE, PA_PATROL, PA_BUILD, PA_TRAIN, PA_REPAIR, PA_RALLY, PA_PAGE = 2, 5, 8, 9, 11, 13, 14
BT_HQ, BT_MEAT, BT_BARR, BT_REF, BT_WALL = 0, 1, 2, 3, 10
BS_WORK, NOPLACE, VELENA = 2, 255, 54
s16be = lambda b: int.from_bytes(b, 'big', signed=True)
class Thing: pass

class Hand:
    """рука игрока: мышь или пад"""
    def __init__(s, how, diff=1, chapter=1):
        s.mouse = how == 'мышь'; s.m = m = MD(); s.log = []; s.pics = []; s.bad = 0
        for _ in range(16): m.w16('dbg_boot', 3); m.w16('dbg_arg', chapter - 1 | (128 | diff << 5) << 8); m.frame(1)
        while m.r32('b_frame') < 3: m.frame(1)
        for _ in range(4): s.wait(60)
        if s.mouse: s.fr(4, 0, 2)
        s.rich()
    # ---- мир
    def units(s):
        o = {}
        for i in range(1, s.m.r16('unit_hi') + 1):
            q = s.m.mem('units', 64 * i, 64)
            if 0 < q[2] < 4: u = o[i] = Thing(); u.i = i; u.type, u.side, u.act, u.order = q[:4]; u.x, u.y = s16be(q[4:6]) >> 4, s16be(q[6:8]) >> 4; u.sel = q[58]; u.buff = q[56]; u.mana = q[49]
        return o
    def blds(s):
        o = {}
        for i in range(1, s.m.r16('bld_hi') + 1):
            q = s.m.mem('blds', 36 * i, 36)
            if q[2]: b = o[i] = Thing(); b.i = i; b.type, b.side, b.state, b.x, b.y, b.w, b.h = q[:7]; b.hp = s16be(q[8:10]); b.qn = q[29]; b.rally = q[30] << 8 | q[31]
        return o
    def mine(s, type): return [b for b in s.blds().values() if b.side == ME and b.type == type]
    def army(s): return [u for u in s.units().values() if u.side == ME and (0 < u.type < 9 or u.type == VELENA)]
    def carts(s): return [u for u in s.units().values() if u.side == ME and u.type == 0]
    def picked(s): return [u.order for u in s.units().values() if u.sel]
    def cam(s): return s.m.s16('cam_x'), s.m.s16('cam_y')
    def at(s, o):
        x, y = s.cam()
        return (o.x * 16 + o.w * 8 - x, o.y * 16 + o.h * 8 - y) if hasattr(o, 'state') else (o.x - x, o.y - y - 4)
    def walls(s): return sum(v >> 7 for v in s.m.mem('big_buf', 2 * 4096, 4096))
    def veins(s): x, y = s.cam(); d = s.m.mem('big_buf', 4 * 4096, 4096); return [((i & 63) * 16 + 8 - x, (i >> 6) * 16 + 8 - y) for i in range(4096) if d[i] & 8 and not d[i] & 2]
    def gold(s): return int.from_bytes(s.m.mem('side', s.m.symsz['side'] // 8 + 4, 4), 'big')
    def rich(s): k = s.m.symsz['side'] // 8; s.m.w16('side', 0, k + 4); s.m.w16('side', 9000, k + 6)
    def said(s): return s.m.mem('mbuf', 0, 32).split(b'\0')[0].decode('cp1251')
    # ---- рука
    def fr(s, n, pad=0, dx=0, dy=0, b=0):
        for _ in range(n):
            if s.mouse: s.m.L.md_mouse(1, dx, -dy, b)
            s.m.frame(1, pad)
    def calm(s):                                           # реплика останавливает бой и ждёт кнопку
        while s.m.r8('talk_open'): s.fr(4, A); s.fr(20)
    def wait(s, n):
        for _ in range(0, n, 10): s.fr(10); s.calm()
    def until(s, ok, n=4000):
        while n > 0 and not ok(): s.wait(10); s.rich(); n -= 10
        return ok()
    def key(s, k): s.fr(3, k); s.fr(8)
    def goto(s, x, y):
        for _ in range(500):
            s.calm(); dx, dy = x - s.m.s16('cur_x'), y - s.m.s16('cur_y')
            if s.mouse:
                if not dx and not dy: return
                s.fr(1, 0, max(-8, min(8, dx)), max(-8, min(8, dy)))
            else:
                if abs(dx) < 2 and abs(dy) < 2: return
                s.fr(1, (LEFT if dx <= -2 else RIGHT if dx >= 2 else 0) | (UP if dy <= -2 else DOWN if dy >= 2 else 0))
            s.fr(1)
    def click(s, x, y):
        s.goto(x, y)
        if s.mouse: s.fr(3, 0, 0, 0, 1); s.fr(8)
        else: s.key(A)
    def do(s, x, y):                                       # «умный» приказ: правая кнопка или просто A
        if not s.mouse: return s.click(x, y)
        s.goto(x, y); s.fr(3, 0, 0, 0, 2); s.fr(8)
    def icon(s, i):
        if s.mouse: return s.click(236 + (i & 3) * 24, 180 + (i >> 2) * 24)
        if not s.m.r8('in_panel'): s.key(CC)
        for _ in range(12):
            c = s.m.r8('pslot')
            if c == i: break
            s.key(DOWN if (c ^ i) & 4 else RIGHT)
        s.key(A)
    def field(s):
        if s.m.r8('in_panel'): s.key(B)
    def drop(s):
        while s.m.r16('sel_n') or s.m.r8('sel_bld'): s.key(B)
    def base(s, hq):
        s.drop()
        if s.mouse: s.click(*s.at(hq))
        else: s.key(CC)
    def drag(s, x0, y0, x1, y1):
        s.goto(x0, y0)
        if s.mouse:
            s.fr(2, 0, 0, 0, 1)
            while s.m.s16('cur_x') < x1 or s.m.s16('cur_y') < y1: s.fr(1, 0, min(6, x1 - s.m.s16('cur_x')), min(6, y1 - s.m.s16('cur_y')), 1); s.fr(1, 0, 0, 0, 1)
        else:
            for _ in range(200):
                k = (RIGHT if s.m.s16('cur_x') < x1 else 0) | (DOWN if s.m.s16('cur_y') < y1 else 0)
                if not k: break
                s.fr(1, A | k)
        s.fr(8)
    def ok(s, what, good, info=''):
        s.bad += not good; s.log.append(('ок   ' if good else 'НЕТ  ') + what + ('' if good else f'  ← {info}')); s.pics.append(s.m.fb())
    def all(s, what, o): s.fr(6); q = s.picked(); s.ok(what, q and set(q) == {o}, q)

def play(how):
    s = Hand(how); m = s.m; put = [(90, 120), (60, 60), (250, 40), (100, 40), (60, 100), (200, 130), (120, 130), (280, 60)]
    # ---- рота
    u = [u for u in s.army() if u.type == 1][0]; s.click(*s.at(u)); s.ok('щелчок по бойцу берёт одного', m.r16('sel_n') == 1, m.r16('sel_n'))
    s.do(100, 40); s.all('идти', O_MOVE)
    s.drop(); q = [s.at(u) for u in s.army()]; s.drag(max(4, min(x for x, y in q) - 14), max(4, min(y for x, y in q) - 16), max(x for x, y in q) + 12, max(y for x, y in q) + 14); n = m.r16('sel_n'); s.ok('рамка берёт роту', n >= 4, n)
    s.drop(); s.key(Y); s.ok('Y берёт героя', [u.type for u in s.units().values() if u.sel] == [VELENA], s.picked())
    s.key(X); s.ok('X берёт роту', m.r16('sel_n') >= 5, m.r16('sel_n'))
    s.icon(0); s.ok('атака ждёт цель', m.r8('cmd_wait') == PA_AMOVE, m.r8('cmd_wait')); s.click(40, 40); s.all('рота идёт с боем', O_AMOVE)
    s.icon(2); s.all('держать место', O_HOLD); s.icon(1); s.all('стоять', O_NONE); s.icon(3); s.ok('дозор ждёт цель', m.r8('cmd_wait') == PA_PATROL, m.r8('cmd_wait')); s.click(60, 130); s.all('дозор', O_PATROL)
    if s.mouse: s.icon(0); s.click(40, 180); s.all('в атаку по мини-карте', O_AMOVE); s.do(20, 200); s.all('идти по мини-карте', O_MOVE)
    else: s.field(); s.goto(200, 40); s.key(Z); s.all('Z — в атаку к курсору', O_AMOVE)
    s.icon(1); hero = lambda: [u for u in s.army() if u.type == VELENA][0]
    s.until(lambda: hero().mana >= 60); a = hero().mana; s.icon(5); s.fr(12); s.ok('умение тратит ману и бодрит роту', hero().mana < a and hero().buff & 1, (a, hero().mana, s.said()))
    s.icon(4); s.ok('залп без врага — «некого»', s.said() == 'НЕКОГО', s.said())
    if s.mouse: s.click(120, 180); lead = 1
    else: s.key(Z); s.field(); lead = 1
    s.ok('ведущий сменился', m.r8('units', 64 * m.r8('focus')) == lead, m.r8('focus'))
    s.key(Y); s.drop(); s.ok('B снимает выбор', m.r16('sel_n') == 0)      # заодно карта вернулась к базе
    # ---- сборщик
    s.until(s.carts); cart = s.carts()[0].i
    for _ in range(60):
        c = s.units().get(cart)
        if not c or c.order != O_HARVEST or not 8 < s.at(c)[1] < 150: s.wait(20); continue      # в воротах куба телега исчезает из отряда — ловим её в поле
        s.goto(*s.at(c)); s.click(m.s16('cur_x'), m.s16('cur_y'))
        if [u.i for u in s.units().values() if u.sel] == [cart]: break
        s.drop()
    s.ok('выбран сборщик', m.r16('sel_n') == 1, m.r16('sel_n')); s.icon(2); s.all('сборщик стоит', O_NONE); s.field()
    x, y = s.at(s.units()[cart]); s.do(*max((p for p in s.veins() if 24 < p[0] < 296 and 24 < p[1] < 136), key=lambda p: abs(p[0] - x) + abs(p[1] - y))); s.all('сборщик едет копать', O_HARVEST)
    s.do(*s.at(s.mine(BT_REF)[0])); s.all('сборщик везёт в куб', O_RETURN)
    # ---- стройка и наём
    hq = s.mine(BT_HQ)[0]; s.base(hq); s.ok('цитадель выбрана', m.r8('sel_bld') == hq.i, m.r8('sel_bld'))
    s.icon(1); s.ok('казарма без бойни не строится', m.r8('place_bt') == NOPLACE and 'БОЙНЯ' in s.said(), s.said())
    for i, bt, name in ((0, BT_MEAT, 'бойня'), (1, BT_BARR, 'казарма')):
        s.base(hq); s.icon(i); s.ok(f'{name}: выбираем место', m.r8('place_bt') == bt, m.r8('place_bt'))
        for p in put:
            if m.r8('place_bt') == NOPLACE: break
            s.click(*p)
        s.ok(f'{name} построена', s.until(lambda: any(b.state == BS_WORK for b in s.mine(bt))), len(s.mine(bt))); s.wait(60)
    b = s.mine(BT_BARR)[0]; me = lambda: s.blds()[b.i]; s.drop(); s.click(*s.at(b)); s.ok('казарма выбрана', m.r8('sel_bld') == b.i, m.r8('sel_bld'))
    n = len(s.army()); s.icon(0); s.icon(1); s.ok('в очереди двое', me().qn == 2, me().qn); s.icon(5); s.ok('отмена убирает последнего', me().qn == 1, me().qn)
    s.ok('боец нанят', s.until(lambda: len(s.army()) == n + 1), len(s.army())); s.field()
    s.icon(5); s.ok('сбор ждёт точку', m.r8('cmd_wait') == PA_RALLY, m.r8('cmd_wait')); s.click(200, 60); x, y = s.cam(); s.ok('точка сбора стоит', me().rally in [(60 + y + j >> 4) * MW + (200 + x + i >> 4) for i in (-2, 0, 2) for j in (-2, 0, 2)], me().rally)
    m.w16('blds', 100, 36 * b.i + 8); s.icon(6); s.wait(120); s.ok('ремонт', me().hp > 100, me().hp)
    # ---- стены, продажа, пауза
    s.base(hq); k = [i for i in range(8) if m.mem('btn', 4 * i, 2) == bytes([PA_BUILD, BT_WALL])]; s.ok('значок стены на месте', k)
    s.icon(k[0]); s.key(Y); s.ok('выбрал героя — призрак стройки погас', m.r8('place_bt') == NOPLACE and m.r16('sel_n') == 1, m.r8('place_bt'))
    s.icon(0); s.key(X); s.ok('выбрал роту — недосказанный приказ забыт', not m.r8('cmd_wait'), m.r8('cmd_wait')); s.key(X); s.ok('X дважды — вся рота', m.r16('sel_n') == len(s.army()), (m.r16('sel_n'), len(s.army())))
    s.drop(); s.base(hq); s.icon(k[0]); n = s.walls(); s.drag(60, 30, 130, 30); s.ok('стена тянется за курсором', s.walls() - n >= 3, s.walls() - n); s.key(B); s.ok('B выходит из стройки', m.r8('place_bt') == NOPLACE)
    s.drop(); s.click(*s.at(b)); g = s.gold(); s.icon(7); one = b.i in s.blds() and me().type == BT_BARR; s.icon(7); s.fr(20); s.ok('продажа со второго раза', one and not s.mine(BT_BARR) and s.gold() > g and s.said().startswith('ПРОДАНО'), (one, len(s.mine(BT_BARR)), s.gold() - g, s.said()))
    f = m.r32('b_frame'); s.key(START); s.fr(40); a = m.r32('b_frame'); s.fr(30); still = m.r32('b_frame') == a; s.key(START); s.fr(60); s.ok('START ставит паузу и снимает её', still and m.r32('b_frame') > a, (f, a, m.r32('b_frame')))
    if not s.mouse: # дома, карта и второе C: рука не покидает панели
        s.drop(); m.w16('cam_x', 0); s.fr(4); c = s.cam(); s.key(CC); s.ok('C без отряда открывает цитадель', m.r8('in_panel') == 1 and m.r8('sel_bld') == hq.i and s.cam() == c, (m.r8('in_panel'), m.r8('sel_bld'), c, s.cam()))
        a = m.r8('sel_bld'); s.key(Z); q = m.r8('sel_bld'); s.ok('Z листает дома, карта стоит', q != a and s.cam() == c, (a, q, c, s.cam()))
        for _ in range(9):
            if m.r8('sel_bld') == hq.i: break
            s.key(Z)
        s.ok('круг замкнулся на цитадели', m.r8('sel_bld') == hq.i, m.r8('sel_bld')); s.key(LEFT); s.ok('влево от значков — карта', m.r8('in_panel') == 2 and s.said().startswith('A — СМОТРЕТЬ'), (m.r8('in_panel'), s.said())); s.key(RIGHT); s.ok('короткое «вправо» — обратно к значкам', m.r8('in_panel') == 1, m.r8('in_panel')); s.key(LEFT)
        s.fr(60, RIGHT); s.fr(40, DOWN); s.fr(3); s.key(A); d = s.cam(); s.ok('A на карте везёт туда', m.r8('in_panel') == 0 and d[0] > c[0] + 200, (c, d)); s.key(CC); s.key(CC); x, y = s.at(hq); s.ok('C дважды — домой', m.r8('in_panel') == 0 and 0 < x < 320 and 0 < y < 160, (x, y, s.cam()))
        s.key(X); s.key(CC); s.key(LEFT); s.fr(30, UP); s.fr(3); s.key(Z); s.all('Z на карте — идти с боем', O_AMOVE); s.key(CC); s.key(LEFT); s.fr(90, RIGHT); s.fr(3); n = m.r8('in_panel'); s.key(RIGHT); s.ok('вправо до края — курсор едет, за край — обратно к значкам', n == 2 and m.r8('in_panel') == 1, (n, m.r8('in_panel'))); s.key(B)
    s.ok('железо не жаловалось', not m.info()['faults'] and not m.info()['unmapped'], m.info())
    return how, s.log, s.bad, s.pics

if __name__ == '__main__':
    a = sys.argv[1:]; out = a[a.index('-s') + 1] if '-s' in a else None; how = [x for x in a if x in ('мышь', 'пад')] or ['мышь', 'пад']; bad = 0
    with Pool(len(how)) as p:
        for h, log, n, pics in p.imap(play, how):
            print(f'== {h}: проверок {len(log)}, не прошло {n}'); print('\n'.join(l for l in log if n == 0 or l[0] == 'Н') if out or n else '', end='\n' if out or n else ''); bad += n
            if out:
                w = 6; im = Image.new('RGB', (w * 322, (len(pics) + w - 1) // w * 226))
                for i, x in enumerate(pics): im.paste(Image.fromarray(x), (i % w * 322, i // w * 226))
                im.save(out.replace('.png', f'_{"mouse" if h == "мышь" else "pad"}.png'))
    sys.exit(bad > 0)
