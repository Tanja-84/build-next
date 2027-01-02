"""playthrough.py — вся игра одной партией и одним геймпадом: от включения приставки до титров и снова до титула.

Отладочного входа здесь нет и память никто не подправляет: «Новая игра», ячейка, сложность, вступление, тринадцать глав, а между ними
карта, газета и лагерь, где бот заходит в каждую дверь: совет, отряд, котёл, таверна с костями и байками, рынок, кодекс, сохранение.
В бою играет та же рука с геймпадом, что в byhand.py -p. Проиграл — жмёт «Ещё раз», а после второго поражения идёт в лагерь поесть.
Посреди похода приставку выключают: новая машина с той же батарейкой, «Продолжить» — и дальше. Ещё раз он выходит в титул из лагеря.
На каком экране игра, бот узнаёт по стеку вызовов (mdpy.chain).

playthrough.py [-dСЛОЖНОСТЬ] [-v] [a b c a2 …]   — партия на каждое имя: a отвечает на вопросы первым ответом, b вторым, c последним;
цифра — другое зерно случайности. Снимки — build/preview/play_ИМЯ.png."""
import random, sys
import campaign as K
from byhand import ByPad
from campaign import *
MENU = ['В ПОХОД', 'совет', 'отряд', 'котёл', 'таверна', 'рынок', 'кодекс', 'сохранение']
WAIT = {'page_menu', 'page_wait', 'cine_menu'}
TITLES = ['Турист', 'Наёмник', 'Мясо']

class Hand(ByPad):
    """рука в бою; машина уже включена, а на вопросы отвечает тот, кто ведёт партию"""
    def __init__(s, game, k): s.game = game; super().__init__(k, diff=game.diff, m=game.m, shots=False)
    def talk(s): return s.game.talk(1)

class Stuck(Exception): pass

class Game:
    def __init__(s, name, diff=1, verbose=0):
        s.name, s.diff, s.verbose = name, diff, verbose; s.rnd = random.Random(name); s.m = MD(); s.m.frame(s.rnd.randrange(7)); s.log = []; s.S = []; s.was = None; s.seen = {}
        s.tries = {}; s.want = 'новая'; s.over = 0; s.plan = []; s.camped = None; s.cur = s.tcur = s.kcur = 0; s.tav = []; s.now = ''; s.seq = []; s.bad = []; s.total = 0; s.acts = 0; s.off_at = s.rnd.randrange(5, 8); s.out_at = s.off_at + 2; s.stats = [0, 0, 0, 0]
    # ---- сохранение: смещения полей — по struct Save из rom/game.h
    def save(s): return s.m.mem('g', 0, s.m.symsz['g']), s.m.mem('heroes', 0, s.m.symsz['heroes']), s.m.mem('ingr', 0, 12)
    @property
    def mission(s): return s.m.r8('g', 4)
    @property
    def gold(s): return s.m.r16('g', 8)
    def say(s, t): s.log.append('%3d:%02d  %s' % ((s.total + s.m.frames) // 3600, (s.total + s.m.frames) // 60 % 60, t)); s.verbose and print(s.name, s.log[-1], flush=True)
    def snap(s, k):
        s.seen[k] = s.seen.get(k, 0) + 1
        if len(s.S) < 88: s.S.append(s.m.fb())
    def tap(s, *ks):
        for k in ks: s.acts += 1; s.m.tap(k, 3, 5)
    # ---- разговоры
    def answer(s, a):
        if s.now == 'кости': return s.rnd.randrange(3) if a == 3 else 1          # одна ставка — и хватит
        if s.now == 'работа': return 0
        return {'a': 0, 'b': min(1, a - 1), 'c': a - 1}[s.name[0]]
    def talk(s, fight=0):
        m = s.m; n = 0
        while m.r8('talk_open') and n < 400 and not (fight and m.r8('b_result')):
            a = m.r8('talk_ask')
            if a:
                m.frame(26); c = s.answer(a); s.now in ('кости', 'работа') or s.say('вопрос: ответ %d из %d' % (c + 1, a)); s.tap(*[DOWN] * c, A)
            else: m.tap(A, 2, 5)
            n += 1
        return n
    # ---- бой
    def fight(s):
        k = s.mission + 1; s.tries[k] = s.tries.get(k, 0) + 1; s.now = ''; hero = [q for q in range(6) if s.m.r8('heroes', 6 * q)]; b = Hand(s, k); s.snap('бой')
        getattr(K, 'm%d' % k)(b); b.until(lambda *a: 0, 'конец'); r = b.res(); q = b.side(1); i = s.m.info(); s.snap('конец боя'); s.acts += b.acts
        s.say('глава %d, попытка %d: %s за %d:%02d, убито %d, потеряно %d, скорость от %d%%, %s%s' % (k, s.tries[k], ['НЕ КОНЧЕНО', 'победа', 'поражение', 'выход', 'заново'][r], b.t // 3600, b.t // 60 % 60, q.kills, q.lost, b.slow * 100, 'герои ' + ' '.join('%d' % s.m.r8('heroes', 6 * h + 1) for h in hero), '' if r != 2 else '. ' + b.why()))
        if r == 0 or s.tries[k] > 6: raise Stuck('глава %d не даётся: %s' % (k, b.at))
    # ---- меню в панели
    def camp(s):
        if s.camped != (s.mission, s.tries.get(s.mission + 1, 0)):               # новый привал: во все двери вразнобой, потом записаться — и в поход
            first = s.camped is None or s.camped[0] != s.mission; s.camped = (s.mission, s.tries.get(s.mission + 1, 0)); s.cur = 0; s.plan = [1, 2, 3, 4, 5, 6] if first else [5, 3, 2]; s.rnd.shuffle(s.plan); s.plan += [7, 0]; s.snap('лагерь')
            s.say('лагерь перед главой %d: %d грошей, еды %d' % (s.mission + 1, s.gold, sum(s.m.mem('ingr', 0, 12))))
        k = s.plan[0]
        if k == 0 and s.seen.get('сохранение', 0) and s.mission >= s.off_at: s.off_at = 99; return s.power()
        if k == 0 and s.mission >= s.out_at:
            s.out_at = 99; s.want = 'продолжить'; s.say('в титул через меню'); s.keep = s.save(); s.tap(B); s.m.frame(20); s.tap(RIGHT, A); return
        d = (k - s.cur) % 8; s.tap(*([RIGHT] * d if d < 5 else [LEFT] * (8 - d))); s.cur = k; s.now = MENU[k]; s.before = s.gold; s.tap(A); s.m.frame(12); s.plan.pop(0)
        if k and 'cine_menu' in s.m.chain() and not s.m.r8('talk_open') and k != 7: s.say('дверь закрыта: ' + MENU[k]); return
        s.seen[MENU[k]] = s.seen.get(MENU[k], 0) + 1; s.seq = []; s.buy = 1 + (s.gold > 500); s.kit = 1; s.kcur = 0; s.fresh = 1; s.tav = ['слухи', 'работа', 'кости', 'байка']; s.tcur = 0; s.qn = 0
    def tavern(s):
        if not s.tav: return s.tap(B)
        s.now = s.tav.pop(0); i = ['слухи', 'кости', 'работа', 'байка'].index(s.now); d = i - s.tcur; s.tap(*[RIGHT if d > 0 else LEFT] * abs(d), A); s.tcur = i; s.m.frame(6)      # нет байки — на её месте выход, и это тоже годится
    # ---- страницы со списками
    def page(s, who):
        m = s.m
        if who == 'slot_screen':
            s.snap('ячейки'); s.say('ячейка 2 (%s)' % s.want); return s.tap(*([DOWN] if s.want == 'новая' else []), A)      # новой игре курсор предлагает первую пустую, «Продолжить» — занятую
        if who == 'diff_screen': d = s.diff - m.r8('difficulty'); s.snap('сложность'); return s.tap(*[DOWN if d > 0 else UP] * abs(d), A)
        if who == 'quest_run':
            s.qn += 1
            if s.qn == 1: s.say('байка'); s.snap('байка')
            if s.qn > 200: raise Stuck('байка не кончается')
            return s.tap(*[DOWN] * s.rnd.randrange(3), A)
        if who == 'market':
            if s.buy: s.buy -= 1; s.snap('рынок') if s.fresh else 0; s.fresh = 0; return s.tap(*[DOWN] * s.rnd.randrange(8), A)
            s.say('рынок: потрачено %d грошей' % (s.before - s.gold)); return s.tap(B)
        if who == 'codex_screen':
            if s.fresh: s.fresh = 0; return s.tap(*[DOWN] * s.rnd.randrange(6), A)
            return s.tap(B)
        # отряд: выбрать героя, надеть первую вещь из мешка, два раза назад
        if s.fresh: s.fresh = 0; s.snap('отряд'); bag = sum(m.mem('g', 74, 12)); on = sum(m.r8('heroes', 6 * q) for q in range(6)); s.seq = [[DOWN] * s.rnd.randrange(on) + [A]] + ([[A]] if bag else []) + [[B], [B]]
        s.tap(*(s.seq.pop(0) if s.seq else [B]))
    def cauldron(s):
        m = s.m; have = list(m.mem('ingr', 0, 12)); pool = [i for i in range(12) for _ in range(have[i])]
        if not s.kit or len(pool) < 3: return s.tap(B)
        s.kit = 0; m.frame(30); pot = s.rnd.sample(pool, 3); s.snap('котёл')
        for i in pot:
            for _ in range(4):
                d = (i - s.kcur) % 12; s.tap(*([RIGHT] * d if d < 7 else [LEFT] * (12 - d))); a = m.mem('ingr', 0, 12); s.tap(A); b = m.mem('ingr', 0, 12)
                if a != b: s.kcur = next(q for q in range(12) if a[q] != b[q]); break
                s.kcur = i; m.frame(10)
        m.frame(200); s.say('сварено: ' + '+'.join(str(x) for x in pot) + (', рецепт №%d' % bin(m.r32('g', 62)).count('1')))
    # ---- включить, выключить
    def power(s):
        s.keep = s.save(); bat = bytes(s.m.L.md_sram()[:0x4000]); s.say('приставку выключили и включили'); s.total += s.m.frames; s.collect(); s.m = MD(); C.memmove(s.m.L.md_sram(), bat, len(bat)); s.want = 'продолжить'
    def collect(s): i = s.m.info(); s.stats = [a + b for a, b in zip(s.stats, (i['faults'], i['dma_over'], i['unmapped'], i['ymviol']))]; s.deep = max(getattr(s, 'deep', 0), 0x1000000 - i['sp_min'])
    def title(s):
        if s.over: s.done = 1; s.m.frame(150); s.snap('титул'); return
        s.m.frame(110); s.snap('титул'); s.tap(START); s.m.frame(30); s.snap('титул'); s.tap(A); s.m.frame(30)      # первой стоит «Новая игра», а если есть записи — «Продолжить»
    # ---- вся партия
    done = 0
    def play(s, limit=6 * 3600 * 60):
        m = s.m; quiet = 0
        while not s.done:
            m = s.m; w = m.chain()
            if s.total + m.frames > limit: raise Stuck('шесть часов')
            if m.sym['crash_c'] <= m.info()['pc'] < m.sym['crash_c'] + m.symsz['crash_c']: raise Stuck('МИР СЛОМАЛСЯ')
            who = next((w[i + 1] for i, f in enumerate(w[:-1]) if f in WAIT), None); how = next((f for f in w if f in WAIT), None); t0 = m.frames
            if 'campaign' in w and s.want == 'продолжить' and 'camp' in w and how:
                s.want = ''; q = s.save()
                if q != s.keep: s.bad.append('после «Продолжить» поход другой'); s.say(s.bad[-1])
                else: s.say('продолжаем с того же места: глава %d, %d грошей' % (s.mission + 1, s.gold))
                s.cur = 0
            if 'battle_run' not in w: s.fought = 0
            if (who, how) != s.door:                                                # новое меню: первые 0,4 с оно кнопкам не верит — как и человек, сперва смотрим
                s.door = (who, how)
                if how in ('page_menu', 'cine_menu'): m.frame(28); continue
            if 'parade' in w: s.parade(w)
            elif 'battle_run' in w:
                if m.r8('b_result') or m.r32('b_frame') < 3: m.tap(A, 2, 10) if m.r8('b_result') and m.r32('b_frame') > 3 and s.fought else m.frame(4)
                else: s.fight(); s.fought = 1; t0 = m.frames                          # бой — не простой на месте
            elif m.r8('talk_open'): s.talk()
            elif how == 'page_wait':
                if not s.m.r8('pg_calm'):
                    for k, t in (('news_screen', 'газета'), ('result_screen', 'итог'), ('credits', 'титры'), ('quest_run', 'счёт байки')):
                        if who == k: s.snap(t)
                    s.tap(A)
                else: m.frame(2)
            elif how == 'page_menu': s.page(who)
            elif how == 'cine_menu':
                if who == 'tavern': s.tavern()
                elif who == 'defeat_screen': k = s.tries[s.mission + 1]; s.snap('поражение'); s.tap(*([RIGHT] if k == 2 and 'camp' in w else []), A)
                else: s.camp()
            elif 'title_screen' in w and w[-1] == 'main': s.title()
            elif 'cauldron' in w and 'idle_wait' in w and 'say_it' not in w: s.cauldron() if quiet > 2 else m.frame(8)
            else:
                if 'credits' in w or 'ending' in w: s.over = 1
                m.frame(6)
            if 'cauldron' in w and not m.r8('talk_open'): quiet += 1
            else: quiet = 0
            if w == s.was: s.same += m.frames - t0
            else: s.was, s.same = w, 0
            if s.same > 3600 * 6: raise Stuck('застряли: ' + ' ← '.join(w[:8]))
        s.total += m.frames; s.collect()
    fought = 0; door = None
    def parade(s, w):
        s.over = 1; s.seen['парад'] = 1
        if s.name[0] == 'a': s.m.frame(60)                                         # первый смотрит парад до конца, остальные листают
        else: s.m.tap(A, 3, 117)
        if len(s.S) < 96 and s.rnd.random() < .04: s.snap('парад')
def run(a):
    g = Game(*a); t = time.time(); end = 'ДОШЛИ ДО ТИТУЛА'
    try: g.play()
    except Stuck as e: end = 'ЗАСТРЯЛИ: %s' % e; g.snap('застряли')
    except Exception: import traceback; end = 'ОШИБКА ' + traceback.format_exc()[-900:]; g.snap('ошибка')
    n = len(g.S); W = 8; o = np.zeros(((n + W - 1) // W * 114, W * 162, 3), np.uint8)
    for i, x in enumerate(g.S): o[i // W * 114:i // W * 114 + 112, i % W * 162:i % W * 162 + 160] = x[::2, ::2]
    D = os.path.join(ROOT, 'build', 'preview'); os.makedirs(D, exist_ok=True); Image.fromarray(o).save(os.path.join(D, 'play_%s.png' % g.name))
    T = g.total; head = '%-3s %s, %s  игровое время %d:%02d:%02d, нажатий %d, попыток %s, сбои %s, стек %d, экраны: %s%s  [%.0f с]' % (g.name, TITLES[g.diff], end, T // 216000, T // 3600 % 60, T // 60 % 60, g.acts, ' '.join('%d×%d' % q for q in g.tries.items() if q[1] > 1) or 'везде по одной', tuple(g.stats), getattr(g, 'deep', 0), ', '.join('%s %d' % q for q in sorted(g.seen.items(), key=lambda q: -q[1])), '; БЕДЫ: ' + '; '.join(g.bad) if g.bad else '', time.time() - t)
    return head, g.log
if __name__ == '__main__':
    diff = 1; ks = []; v = 0
    for a in sys.argv[1:]:
        if a == '-v': v = 1
        elif a.startswith('-d'): diff = int(a[2:])
        else: ks.append(a)
    with Pool(4, maxtasksperchild=1) as p:
        for head, log in p.imap_unordered(run, [(k, diff, v) for k in ks or ['a', 'b', 'c']], chunksize=1): print(head); print('\n'.join('  ' + q for q in log), flush=True)
