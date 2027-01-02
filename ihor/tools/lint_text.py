"""lint_text.py — ширина строк: всё ли влезает туда, куда выводится. Читает исходники и метрики шрифта из ресурсов."""
import re, sys, os
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
H = open(R + '/build/assets.h').read(); B = open(R + '/build/assets.bin', 'rb').read()
VW = int(re.search(r'#define FONT_VW (0x[0-9A-F]+)', H).group(1), 16)
def w(s): return sum(B[VW + (c - 0x20) * 10] for c in s.encode('cp1251', 'replace') if c >= 0x20)
def words(s):
    """слова с шириной для переноса, как vwf_word: тире держится за предыдущее, предлог и число в один-два знака — за следующее"""
    q = s.split(' '); o = []
    for i, x in enumerate(q):
        j = i; k = w(x)
        while len(q[j]) in (1, 2) and q[j][0].isalnum() and q[j][-1].isalnum() and j + 1 < len(q) and q[j + 1] != '—': j += 1; k += w(' ' + q[j])
        o.append((x, k + (w(' —') if q[j + 1:j + 2] == ['—'] else 0)))
    return o
# «^C» — кнопка: страница подставит её имя с пада или клавиатуры игрока, поэтому меряем по самому длинному
KEYS = dict(A='КРЕСТИК', B='КРУЖОК', C='RB', X='КВАДРАТ', Y='ТРЕУГОЛЬНИК', Z='LB', S='OPTIONS', M='SHARE')
def keyed(s): return re.sub(r'\^(.)', lambda m: KEYS[m.group(1)], s)
def lit(t): return [keyed(m.group(1).replace('\\"', '"').replace('\\n', '\n')) for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', t)]
src = {f: open(R + '/rom/' + f, encoding='utf8').read() for f in sorted(os.listdir(R + '/rom')) if f.endswith('.c')}
bad = 0
def rep(k, s, n, m):
    global bad; bad += 1; print('%-14s %4d > %d  %s' % (k, n, m, s))
# газета: первая полоса — лид под фото, вторая — абзац и строки
t = src['news.c']; ent = re.findall(r'\{("(?:[^"\\]|\\.)*"),\s*("(?:[^"\\]|\\.)*"),\s*("(?:[^"\\]|\\.)*"),\s*("(?:[^"\\]|\\.)*"),\s*("(?:[^"\\]|\\.)*"|NULL), NW_', t)
for h, l, sh, sd, ad in ent:
    h, l, sh, sd = [lit(x)[0] for x in (h, l, sh, sd)]
    if not h: continue
    y = 10 if w(h) * 2 > 304 else 8
    if w(h) * 2 > 304:
        cut = 0; best = 9999
        for k, c in enumerate(h):
            if c == ' ':
                q = max(w(h[:k]), w(h) - w(h[:k])); q -= 40 if h[k - 1] in '.!' and q < 150 else 0
                if q < best: best, cut = q, k
        for q in (h[:cut], h[cut + 1:]):
            if w(q) * 2 > 304: rep('заголовок', q, w(q) * 2, 304)
    yy = y * 8; cx = 128
    for wd, wk in words(l):
        if cx + wk > 300: yy += 11; cx = 128 if yy < (y + 10) * 8 else 6
        cx += w(wd) + w(' ')
    if yy + 9 > 208: rep('лид', h, yy + 9, 208)
    cx = 0; n = 1
    for wd, wk in words(sd):
        if cx + wk > 298: n += 1; cx = 0
        cx += w(wd) + w(' ')
    if n > 4: rep('хроника', sd[:40], n, 4)
    if ad != 'NULL' and w(lit(ad)[0]) > 304: rep('объявление', lit(ad)[0], w(lit(ad)[0]), 304)
for s in lit(t[t.index('ads[24] = {'):t.index('};', t.index('ads[24] = {'))]):
    if w(s) > 304: rep('объявление', s, w(s), 304)
# рынок
t = src['meta.c']
for s in lit(t[t.index('jokes[6]'):t.index('u8 cur', t.index('jokes[6]'))]):
    if w(s) > 304: rep('рынок', s, w(s), 304)
# сумка героя и голос торговца: имя — в половину листа, слово о вещи — в одну строку
for n, h in re.findall(r'\{"([^"]+)", "([^"]+)", -?\d+, -?\d+, -?\d+,', src['hero.c'][src['hero.c'].index('relics[RL_COUNT] = {'):]):
    if w(n + ' (9)') > 140: rep('реликвия', n, w(n + ' (9)'), 140)
    if w(h) > 300: rep('реликвия', h, w(h), 300)
t = src['kitchen.c']
for s in lit(t[t.index('ingr_hint[12] = {'):t.index('};', t.index('ingr_hint[12] = {'))]):
    if w(s) > 300 or len(s) > 36: rep('припас', s, w(s), 300)
# бой: цели, сообщения; меню; подсказки тайловым шрифтом
for f, t in src.items():
    for m in re.finditer(r'goal_set\(\d, (?:F\(\w+\) \? )?"([^"]*)"(?: : "([^"]*)")?', t):
        for s in m.groups():
            if s and len(s) > 17: rep('цель ' + f, s, len(s), 17)
    for m in re.finditer(r'goal_num\(\d, "([^"]*)"', t):
        if len(m.group(1)) > 10: rep('цель ' + f, m.group(1), len(m.group(1)), 10)
    for m in re.finditer(r'\bmsg(?:_at)?\((?:[^"();]*\? )?"([^"]*)"(?: : "([^"]*)")?', t):
        for s in m.groups():
            if s and len(s) > 30: rep('весть ' + f, s, len(s), 30)
    for m in re.finditer(r'\bask\((?:[^"]*?), "((?:[^"\\]|\\.)*)",\s*((?:"(?:[^"\\]|\\.)*"|NULL)),\s*((?:"(?:[^"\\]|\\.)*"|NULL)),\s*((?:"(?:[^"\\]|\\.)*"|NULL))', t):
        q = m.group(1); op = [lit(x)[0] for x in m.groups()[1:] if x != 'NULL']; cx = 0; n = 1
        for wd, wk in words(q):
            if cx + wk > 232: n += 1; cx = 0
            cx += w(wd) + w(' ')
        if n > 5 - len(op): rep('вопрос ' + f, q[:50], n, 5 - len(op))
        for s in op:
            if w(s) > 222: rep('ответ ' + f, s, w(s), 222)
    for m in re.finditer(r'\.hint = "([^"]*)"', t):
        if len(m.group(1)) > 37: rep('подсказка ' + f, m.group(1), len(m.group(1)), 37)
    for m in re.finditer(r'\{"([^"]*)", "([^"]*)", 0\}', t):
        if len(m.group(2)) > 37: rep('подсказка ' + f, m.group(2), len(m.group(2)), 37)
# подсказки новичку: строка вестей держит 30 знаков
t = src['mis1.c']
for s in lit(t[t.index('say_[17][2] = {'):t.index('u8 n;', t.index('say_[17][2] = {'))]):
    if len(s) > 30: rep('совет', s, len(s), 30)
# панель: слова стоят внутри золотой рамки (rom/panel.c), буквы тут по 8 точек, поэтому считаем знаки
def fit(k, s, m):
    if len(s) > m: rep(k, s, len(s), m)
def table(f, name): t = src[f]; i = t.index(name); return t[i:t.index('};\n', i)]      # до конца таблицы
def brief(s, n): return s if len(s) <= n else re.split('[ -]', s, maxsplit=1)[-1]      # как brief() в прошивке: от длинного имени остаётся главное слово
for q in table('udata.c', 'const UType utype[').split('\n'):
    m = re.search(r', (\d+), (\d+), "([^"]+)"\}', q)
    if not m: continue
    n = m.group(3); fit('боец', brief(n, 12), 12); fit('боец в отряде', brief(n, 13), 13)
    if int(m.group(2)) and 'UF_CIV' not in q: fit('наём', '%s  МЯСО 9  ИХОР %s' % (brief(n, 12), m.group(1)), 30); fit('очередь', n + ' +4', 18)
for cost, n, h in re.findall(r'\{\d+, (\d+),[^"]*"([^"]+)", "([^"]*)"\}', table('udata.c', 'const BType btype[')): fit('здание', n, 18); fit('здание', '%s  ИХОР %s' % (n, cost), 30); fit('здание', h, 30)
for s in lit(re.search(r'fac_name\[7\] = \{(.*?)\}', src['udata.c']).group(1)): fit('сторона', s, 18)
for n, h, mana in re.findall(r'\{"([^"]+)", "([^"]+)", (\d+), IC_SK_', src['hero.c']): fit('умение', '%s  МАНА %s' % (n, mana), 30)
# надписи, врезанные в рейку: обрываются двумя кольцами и до угла не доходят
for pl, n in re.findall(r'MIS\(\d+, "([^"]+)", "([^"]+)"', src['mis3.c']): fit('пауза', 'ПАУЗА. ' + n, 28); fit('карта', 'МИССИЯ 13. ' + n, 33); fit('карта', pl, 33)
for s in lit(re.search(r'const Char chars\[CH_N\] = \{(.*?)\};', src['chars.c'], re.S).group(1)): fit('говорит', s, 28)
for f, t in src.items():
    for s in re.findall(r'cine_menu\("([^"]*)"', t): fit('меню ' + f, s, 36)
    for s in re.findall(r'talk_cap = "([^"]*)"', t): fit('диктор ' + f, s, 33)
q = lit(re.search(r'ingr_caps\[12\] = \{(.*?)\};', src['hero.c'], re.S).group(1)); assert len(q) == 12
for i, a in enumerate(q):
    fit('припас', a, 19); fit('котёл', a + ' — ДВАЖДЫ', 36)
    for b in q[i + 1:]: fit('котёл', a + ' + ' + b, 36)
# разговоры: страница реплики — пять строк по 232 точки, иначе последняя уедет на отдельный лист
def said(f, t):
    for m in re.finditer(r'\bsay\((\w+), ((?:"(?:[^"\\]|\\.)*"|[^;"]|\n)*?)\);', t): yield from lit(m.group(2))
    if f in ('reel.c', 'parade.c'): yield from (q for q in lit(t) if len(q) > 24)                   # кинохроника и парад держат реплики в таблицах
for f, t in src.items():
        for s in said(f, t):
            for p in s.split('|'):
                cx = 0; n = 1 + p.count('\n')
                for wd, wk in words(p.replace('\n', ' ')):
                    if cx + wk > 232 and cx: n += 1; cx = 0
                    cx += w(wd) + w(' ')
                if n > 5: rep('реплика ' + f, p[:60], n, 5)
# строки на бумажном листе
for f, t in src.items():
    for m in re.finditer(r'page_str\((\d+), [^,]*?(?:\([^)]*\)[^,]*)*, ((?:\w+ \? )?"[^;]*?)\);', t):
        for s in lit(m.group(2)):
            if int(m.group(1)) + w(s) > 304: rep('лист ' + f, s, int(m.group(1)) + w(s), 304)
    m = re.search(r'} cr\[3\] = \{(.*?)\n?\}\};', t, re.S)                      # титры: строки по середине листа
    if m:
        for q in lit(m.group(1)):
            if w(q) > 304: rep('титры', q, w(q), 304)
    for m in re.finditer(r'page_mid\([^,]*?, "([^"]*)", 0\)', t):
        if w(m.group(1)) > 304: rep('лист ' + f, m.group(1), w(m.group(1)), 304)
_r = src['hero.c'][src['hero.c'].index('const Relic relics['):]; _r = _r[:_r.index('};')]      # находка: имя после «В мешке: » и подсказка строкой ниже
for m in re.finditer(r'\{"([^"]*)", "([^"]*)", -?\d', _r):
    if 10 + w('В мешке: ' + m.group(1)) > 304: rep('реликвия', m.group(1), 10 + w('В мешке: ' + m.group(1)), 304)
    if 10 + w(m.group(2)) > 304: rep('реликвия', m.group(2), 10 + w(m.group(2)), 304)
# байки обходит свой проверяющий: каждый узел, каждый ответ, объявления в газете и страницы эпилога
import subprocess
_q = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'quest_walk.py')], capture_output=True, text=True).stdout
if 'замечаний: 0' not in _q: rep('байки', (_q.strip().splitlines() or ['quest_walk.py не отработал'])[-1], 1, 0)
# неизвестные шрифту знаки
for f, t in src.items():
    for s in lit(t):
        for c in s:
            if c in '\n': continue
            try: b = c.encode('cp1251')
            except UnicodeEncodeError: rep('знак ' + f, repr(c) + ' ' + s[:40], 0, 0); break
            if b[0] > 0x20 and c not in '|\\\xa0' and not B[VW + (b[0] - 0x20) * 10]: rep('нет буквы ' + f, repr(c) + ' ' + s[:40], 0, 0); break
print('замечаний:', bad); sys.exit(bad > 0)
