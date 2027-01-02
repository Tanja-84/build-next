"""frames.py — покадровая сверка прошивки: наш эмулятор против Genesis Plus GX.

Обе машины получают одни и те же нажатия, привязанные к номеру готового кадра игры (frame_no), а не к номеру
обратного хода: загрузка картины может закончиться на строку раньше или позже, и тогда одна из машин ждёт лишний
кадр — это не ошибка. Сравниваются уровни яркости каждого пикселя (у VDP их 15 на канал вместе с тенью и светом).

frames.py                      — весь список сцен ниже, четыре процесса
frames.py ИМЯ …                — только эти сцены
frames.py -s ЭКРАН АРГ КАДРОВ [кнопка:кадр …]   — своя сцена
Разные кадры складываются тройками «наш, чужой, разница» в build/xcheck/ИМЯ.png."""
import os, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from xemu import *
KEY = {'A': A, 'B': B, 'C': CC, 'S': START, 'U': UP, 'D': DOWN, 'L': LEFT, 'R': RIGHT, 'X': X, 'Y': Y, 'Z': Z, 'M': MODE}
def every(k, a, b, d): return ['%s:%d' % (k, i) for i in range(a, b, d)]
M = lambda n, f=0, d=1: (3, (n - 1) | (f << 8) | (d << 13) | 0x8000)
SCENES = {   # имя: (экран, аргумент), кадров, нажатия, мышь {кадр: (dx, dy, кнопки)}
    'титул': ((0, 0), 700, []), 'вступление': ((4, 0), 900, every('A', 150, 900, 75)), 'карта мира': ((4, 1), 500, ['R:120', 'R:160', 'D:200', 'L:260']), 'газета': ((4, 2), 420, ['A:250', 'A:330']),
    'лагерь': ((4, 3), 500, ['D:120', 'D:140', 'A:200', 'B:320']), 'кодекс': ((4, 4), 420, ['D:120', 'A:160', 'D:220', 'B:280']), 'котёл': ((4, 9), 420, ['D:120', 'A:160', 'R:200', 'A:240']), 'рынок': ((4, 10), 420, ['A:120', 'D:160', 'A:200']),
    'настройки': ((4, 11), 300, ['D:60', 'R:90', 'D:120', 'R:150']), 'титры': ((4, 8), 700, []), 'ячейки': ((4, 12), 300, ['D:100', 'D:140']), 'сложность': ((4, 13), 300, ['D:100', 'D:140']), 'случай': ((4, 15), 500, ['A:150', 'D:220', 'A:260', 'A:340']), 'сводка': ((4, 16 | 4 << 8), 400, ['A:200', 'A:260']), 'итог': ((4, 5), 400, ['A:240']), 'поражение': ((4, 6), 400, ['A:240']), 'концовка 2': ((4, 7 | 2 << 13), 900, every('A', 200, 900, 60)), 'глава 1': (M(1), 1100, every('A', 100, 700, 40) + ['R:760+60', 'D:820+30', 'A:900', 'C:960', 'S:1020', 'S:1060']),
    'глава 4': (M(4), 900, every('A', 100, 700, 40) + ['R:760+40']), 'глава 7': (M(7), 900, every('A', 100, 700, 40) + ['Y:720', 'X:760', 'Z:800', 'A:820']), 'глава 11': (M(11), 1000, every('A', 100, 800, 40) + ['L:840+60', 'M:920']),
    'глава 13': (M(13), 900, every('A', 100, 800, 40) + ['U:820+40']), 'стычка': ((4, 14), 400, ['A:100', 'D:140', 'A:180']), 'мышь': (M(2), 900, every('A', 100, 560, 40), {600: (40, 0, 0), 604: (30, 20, 0), 610: (0, 0, 1), 611: (4, -6, 1), 616: (40, -30, 1), 620: (0, 0, 0), 640: (50, 40, 0), 650: (0, 0, 2), 654: (0, 0, 0), 700: (-120, 0, 0), 704: (-120, 0, 0), 708: (-120, 0, 0)}),
}
def dis(f): return [l for l in subprocess.check_output(['m68k-linux-gnu-objdump', '-d', os.path.join(BUILD, 'ihor.elf'), '--disassemble=' + f], text=True).splitlines() if re.match(r'\s*[0-9a-f]+:', l)]
def patched():
    """копия прошивки, где от точного времени не зависит ничего: опрос пада не подмешивает случайность,
    а поиск пути берёт на кадр постоянную порцию вместо «остатка до 190-й строки». Разойтись может только сама эмуляция"""
    D = bytearray(open(os.path.join(BUILD, 'ihor.bin'), 'rb').read()); ln = [l for l in dis('input_poll') if 'rnd_state' in l and re.search(r'%d\d,', l)]; assert len(ln) == 1, ln
    a = int(ln[0].split(':')[0], 16); D[a:a + 6] = b'\x4e\x71' * 3; k = 0
    for l in dis('path_idle'):
        q = re.match(r'\s*([0-9a-f]+):\s+(1[02468ace]39|1[13579bdf]39) 00c0 0008', l)      # move.b 0xC00008,Dn → moveq #0,Dn
        if q: a = int(q[1], 16); n = (int(q[2], 16) >> 9) & 7; D[a:a + 6] = bytes([0x70 | n << 1, 0]) + b'\x4e\x71' * 2; k += 1
    assert k >= 2, k
    for l in dis('path_idle'):                                                                # запас проходов: 90 (или 89, если счёт до нуля) → 24, иначе кадр не поместится
        q = re.match(r'\s*([0-9a-f]+):\s+(7[0-9a-f])(5a|59)\s', l) or re.match(r'\s*([0-9a-f]+):\s+(3[0-9a-f]3c) 00(5a|59)', l)
        if q: a = int(q[1], 16); D[a + (1 if len(q[2]) == 2 else 3)] = 24 - (q[3] == '59'); k += 100
    return bytes(D) if k >= 100 else sys.exit('в path_idle не найден запас проходов')
def run(name, scr, n, keys, mouse=None):
    os.makedirs(os.path.join(BUILD, 'xcheck'), exist_ok=True); p = os.path.join(BUILD, 'xcheck', 'rom_%d.bin' % os.getpid()); open(p, 'wb').write(patched()); m = MD(rom=p); g = GX(rom=p, ref=m); os.remove(p); m.L.md_dbg_zwait(0)
    ks = []
    for q in keys: k, f = q.split(':'); f, l = (f.split('+') + ['3'])[:2]; ks.append((KEY[k], int(f), int(l)))
    pad = lambda t: sum({k for k, f, l in ks if f <= t < f + l}); mouse = mouse or {}; H = ([], []); V = [0, 0]; b, a = scr; used = (set(), set()); t = [0, 0]
    def tick(e, i): return e.r16('frame_no')           # на стенде каждый шаг мира рисуется (dbg_sync), поэтому счёт кадров и есть время игры
    def step(i):
        e = (m, g)[i]; q = mouse.get(t[i]) if t[i] not in used[i] else None; used[i].add(t[i]); keep = max([f for f in mouse if f <= t[i]], default=None); btn = mouse[keep][2] if keep is not None else 0; mv = (q[0], q[1], btn) if q else (0, 0, btn)
        if b and V[i] < 16: e.w16('dbg_boot', b); e.w16('dbg_arg', a); e.w16('dbg_sync', 1)
        if i: e.frame(1, pad(t[i]), mouse=(mv[0], -mv[1], mv[2])); pic = e.lv()      # у libretro вниз — плюс, у самой мыши — минус
        else:
            if mouse: e.L.md_mouse(1, *mv)
            e.frame(1, pad(t[i])); pic = levels(e)
        V[i] += 1; t[i] = tick(e, i)
        if e.r8('pal_split'): pic = pic.copy(); pic[e.r8('split_ln')] = 0          # строка смены палитр: где именно она погаснет, решает команда, на которой процессор застало прерывание
        h = hash(pic.tobytes())
        if not H[i] or H[i][-1][0] != h: H[i].append((h, pic, t[i]))
    while min(t) < n and max(V) < n * 4 + 400: step(0 if t[0] <= t[1] else 1)
    # у каждого нашего кадра должен найтись точно такой же чужой рядом по времени игры
    bad = []; mix = []; trip = []; seen = 0; Q = [q for q in H[1] if q[1].shape == (224, 320, 3)]; T2 = [q[2] for q in Q]; import bisect
    for h, x, k in H[0]:
        if k < 8 or k > min(t) - 8: continue
        seen += 1; w = Q[bisect.bisect_left(T2, k - 4):bisect.bisect_right(T2, k + 4)]
        if any(v[0] == h for v in w) or not w: continue
        # шаг мира не поместился в кадр, и луч застал его на середине: такой кадр целиком склеен из соседних чужих, точка к точке
        if np.logical_or.reduce([(x == v[1]).all(2) for v in w]).all(): mix.append(k); continue
        c, y, d = min(((int((x != v[1]).any(2).sum()), v[1], (x != v[1]).any(2)) for v in w), key=lambda v: v[0]); bad.append((k, c))
        if len(trip) < 8 and (not trip or k - trip[-1][0] > 25): trip.append((k, x, y, d))
    f = os.path.join(BUILD, 'xcheck', name.replace(' ', '_') + '.png')
    if trip:
        h, w = trip[0][1].shape[:2]; o = np.zeros((len(trip) * (h + 2), 3 * (w + 2), 3), np.uint8)
        for r, (_, x, y, d) in enumerate(trip):
            for c, s in enumerate((x * 17, y * 17, np.repeat((d * 255)[:, :, None], 3, 2))):
                if s.shape[:2] == (h, w): o[r * (h + 2):r * (h + 2) + h, c * (w + 2):c * (w + 2) + w] = np.clip(s, 0, 255)
        Image.fromarray(o).save(f)
    elif os.path.exists(f): os.remove(f)
    return '%-12s картин %4d, без пары %3d%s | склеек %d | обратных ходов %d/%d, сбои %d, мимо шины %d' % (name, seen, len(bad), ' худшие ' + str(sorted(bad, key=lambda v: -v[1])[:3]) + ' первые ' + str(bad[:6]) if bad else '', len(mix), V[0], V[1], m.info()['faults'], m.info()['unmapped'])
if __name__ == '__main__':
    q = sys.argv[1:]
    if q[:1] == ['-s']: print(run('своя', (int(q[1]), int(q[2], 0)), int(q[3]), q[4:]))
    else:
        with ProcessPoolExecutor(4, max_tasks_per_child=1) as ex:
            for f in [ex.submit(run, k, *SCENES[k]) for k in (q or SCENES)]: print(f.result(), flush=True)
