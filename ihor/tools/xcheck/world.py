"""world.py ДО [ПОСЛЕ] [-nШАГОВ] [сцена …] — один и тот же бой на двух сборках прошивки: совпадает ли мир шаг в шаг.

ДО и ПОСЛЕ — каталоги сборки (ihor.bin и ihor.elf); без второго берётся build/. Нужна, когда код переписан ради скорости,
а правила трогать нельзя: одинаковые нажатия, поиск пути получает одинаковые порции (см. patched в frames.py), и в начале
каждого шага эмулятор снимает отпечаток бойцов, построек, снарядов, карты, тумана, сторон и состояния случайности.
Отклик бойца голосом тянет случайное число, только если прошлая реплика дозвучала, а это уже время, не шаги, — поэтому
голос в обеих сборках считается свободным всегда.
Разошлось — печатаются номер шага и первые отличия по полям."""
import ctypes as C, os, random, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
UNIT = 'type side act order x x1 y y1 cell c1 next n1 goal g1 home h1 hp hp1 maxhp m1 dir frame timer reload target atgt rank xp pwait pn pi stuck'.split() + ['path%d' % i for i in range(16)] + 'slot load hero vis key k1 vx vy buff buft sel tick tag sight flash lazy'.split()
SKIP = {48, 51, 52, 53}                                   # ячейка и ключ кадра, «на виду» — дело картинки, не мира
ARR = ['units', 'blds', 'side', 'shots', 'rnd_state', 'b_frame', 'unit_hi', 'bld_hi', 'heroes']
MAPS = ['m_ter', 'm_unit', 'm_bld', 'm_fog', 'm_pass']
def every(k, a, b, d): return [(k, i, 3) for i in range(a, b, d)]
S = {str(n): (3, (n - 1) | (1 << 13) | 0x8000) for n in range(1, 14)}; S.update({'%dс' % n: S[str(n)] for n in range(2, 14)})      # с буквой «с» — свалка: девяносто лишних бойцов всех родов у штаба
def job(a):
    build, key, steps, at, cell = a; os.environ['IHOR_BUILD'] = build
    import importlib, mdpy, xemu; importlib.reload(mdpy); importlib.reload(xemu)
    from mdpy import MD, A, B, CC, X, Y, Z, LEFT, RIGHT, UP, DOWN
    import frames; importlib.reload(frames)
    rom = bytearray(frames.patched()); nm = subprocess.check_output(['m68k-linux-gnu-nm', os.path.join(build, 'ihor.elf')]).decode().split('\n')
    vb = int(next(l for l in nm if l.endswith(' voice_busy')).split()[0], 16); rom[vb:vb + 4] = bytes.fromhex('70004e75')      # moveq #0,d0; rts
    tmp = os.path.join(frames.BUILD, 'world_%d.bin' % os.getpid()); open(tmp, 'wb').write(rom); m = MD(rom=tmp, lib=os.path.join(mdpy.ROOT, 'build', 'libmd.so')); os.remove(tmp)
    L = m.L; U = lambda n: C.c_uint32.in_dll(L, n); sy = m.sym; big = sy['big_buf'] & 0xFFFF; lst = []; names = []
    def add(nm, base, n, st=1, skip=()):
        for i in range(n):
            if i % st not in skip: lst.append((base + i) & 0xFFFF); names.append((nm, i))
    for n in ARR:
        if n in sy: add(n, sy[n], m.symsz[n], 64 if n == 'units' else 1, SKIP if n == 'units' else ())
    for i, n in enumerate(MAPS): add(n, big + i * 4096, 4096)
    arr = (C.c_uint16 * 65536).in_dll(L, 'md_trap_list')
    for i, v in enumerate(lst): arr[i] = v
    U('md_trap_len').value = len(lst); U('md_trap').value = sy['dbg_tick']; U('md_trap_at').value = at
    scr, arg = S[key]; keys = []; pk = []; f = still = last = 0; rg = random.Random(key)
    # рамкой берём всех, шлём в бой и крутим камеру: и картинка, и приказы живые. Пока мир стоит (идёт разговор) — листаем реплики
    for i in range(1200, steps, 300): keys += [(X, i, 3), (Y, i + 20, 3), ((LEFT, RIGHT, UP, DOWN)[i // 300 % 4], i + 40, 90), (A, i + 150, 3), (CC, i + 200, 3), ((RIGHT, UP, LEFT, DOWN)[i // 300 % 4], i + 215, 60)]
    ev = sorted({k for _, a, l in keys for k in (a, a + l)}); pk += [(k, 0, sum(b for b, a, l in keys if a <= k < a + l)) for k in ev]
    if key.endswith('с') and cell:
        for i in range(90): pk += [(720 + i * 2, sy[n], v) for n, v in (('dbg_a', rg.randrange(6) * 9 + rg.choice([1, 1, 1, 2, 2, 3, 4, 5, 6, 7])), ('dbg_b', max(1, min(62, cell % 64 + rg.randrange(-9, 10))) + 64 * max(1, min(62, cell // 64 + rg.randrange(-5, 6)))), ('dbg_c', 2 if i & 1 else 1), ('dbg_cmd', 13))]
    pk.sort(key=lambda q: q[0]); P = ((C.c_uint32 * 3) * 8192).in_dll(L, 'md_poke')
    for i, q in enumerate(pk):
        for j in range(3): P[i][j] = q[j] & 0xFFFFFFFF
    U('md_poke_n').value = len(pk)
    while U('md_trap_n').value < steps and f < steps * 4 + 2000:
        if f < 16: m.w16('dbg_boot', scr); m.w16('dbg_arg', arg); m.w16('dbg_sync', 1)
        m.L.md_frame(); f += 1; k = U('md_trap_n').value; still = still + 1 if k == last else 0; last = k
        if still > 20: m.L.md_pad(0, A if still % 24 < 3 else 0)
    n = min(U('md_trap_n').value, 65536); log = list((C.c_uint32 * 65536).in_dll(L, 'md_trap_log')[:n]); ram = bytes((C.c_uint8 * 65536).in_dll(L, 'md_trap_ram')); inf = m.info()
    return log, [ram[v] for v in lst] if at != 0xFFFFFFFF else None, names, inf['faults'], (m.r16('cam_x') + 160 >> 4) + 64 * (m.r16('cam_y') + 80 >> 4), f
def cmp(ex, x, y, key, steps):                            # эмулятор держит состояние в самой библиотеке: каждому прогону — свой процесс
    cell = ex.submit(job, (x, key, 700, 0xFFFFFFFF, 0)).result()[4] if key.endswith('с') else 0          # где стоит камера, туда и высадим
    P, Q = [ex.submit(job, (w, key, steps, 0xFFFFFFFF, cell)) for w in (x, y)]
    def tell():
        p, q = P.result(), Q.result(); n = min(len(p[0]), len(q[0])); k = next((i for i in range(n) if p[0][i] != q[0][i]), None)
        head = 'глава %-3s шагов %5d/%d, обратных ходов %d → %d, сбои %d/%d' % (key, len(p[0]), len(q[0]), p[5], q[5], p[3], q[3])
        if k is None: return head + ': мир совпал'
        p, q = [f.result() for f in (ex.submit(job, (x, key, k + 1, k, cell)), ex.submit(job, (y, key, k + 1, k, cell)))]; d = [(nm, i, a, b) for (nm, i), a, b in zip(p[2], p[1], q[1]) if a != b]
        def show(nm, i): return 'боец %d.%s' % (i // 64, UNIT[i % 64]) if nm == 'units' else '%s+%d' % (nm, i)
        return head + ': РАЗОШЛИСЬ на шаге %d: ' % k + ', '.join('%s %d→%d' % (show(nm, i), a, b) for nm, i, a, b in d[:14]) + (' … всего %d' % len(d) if len(d) > 14 else '')
    return tell
if __name__ == '__main__':
    q = [a for a in sys.argv[1:] if not a.startswith('-')]; steps = int(([a[2:] for a in sys.argv[1:] if a.startswith('-n')] or [3000])[0]); dirs = [os.path.abspath(a) for a in q if os.path.isdir(a)]; keys = [a for a in q if not os.path.isdir(a)] or list(S)
    if len(dirs) < 2: dirs.append(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'build'))
    with ProcessPoolExecutor(4, max_tasks_per_child=1) as ex:
        for f in [cmp(ex, dirs[0], dirs[1], k, steps) for k in keys]: print(f(), flush=True)
