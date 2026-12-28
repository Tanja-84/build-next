"""quest_walk.py — обход всех баек: нет ли узла без выхода, недостижимого узла или ответа, текста, что не влезает на лист,
байки без следа в газете. Читает таблицы rom/quest.c после препроцессора, поэтому макросы ответов уже раскрыты."""
import re, subprocess, os, sys, itertools
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
H = open(R + '/build/assets.h').read(); B = open(R + '/build/assets.bin', 'rb').read()
VW = int(re.search(r'#define FONT_VW (0x[0-9A-F]+)', H).group(1), 16)
def w(s): return sum(B[VW + (c - 0x20) * 10] for c in s.encode('cp1251', 'replace') if c >= 0x20)
def split_w(s):
    """слова с шириной для переноса, как vwf_word: тире держится за предыдущее, предлог и число в один-два знака — за следующее"""
    q = s.split(' '); o = []
    for i, x in enumerate(q):
        j = i; k = w(x)
        while len(q[j]) in (1, 2) and q[j][0].isalnum() and q[j][-1].isalnum() and j + 1 < len(q) and q[j + 1] != '—': j += 1; k += w(' ' + q[j])
        o.append((x, k + (w(' —') if q[j + 1:j + 2] == ['—'] else 0)))
    return o
t = subprocess.run(['m68k-linux-gnu-gcc', '-E', '-P', '-m68000', '-DDEBUG', '-I' + R + '/build', '-I' + R + '/rom', R + '/rom/quest.c'], capture_output=True, text=True, check=True).stdout
enum = {}
for body in re.findall(r'enum \{([^}]*)\}', t):
    v = -1
    for it in body.split(','):
        it = it.strip()
        if not it: continue
        if '=' in it: n, x = [q.strip() for q in it.split('=')]; v = enum[x] if x in enum else int(eval(x, {}, enum))
        else: n, v = it, v + 1
        enum[n] = v
def tok(s): return re.findall(r'"(?:[^"\\]|\\.)*"|[{}\[\],=]|\.\w+|[^\s{}\[\],="]+', s)
def parse(tk, i):  # фигурные скобки -> список (ключ, значение)
    out = []; i += 1; key = None; cur = []
    def flush():
        nonlocal cur, key
        if cur: out.append((key, cur[0] if len(cur) == 1 else ' '.join(map(str, cur))))
        cur = []; key = None
    while True:
        c = tk[i]
        if c == '}': flush(); return out, i + 1
        if c == '{': v, i = parse(tk, i); cur.append(v); continue
        if c == '[': key = tk[i + 1]; i += 3; continue
        if c == '=': i += 1; continue
        if c == ',': flush(); i += 1; continue
        if c.startswith('.') and c[1:].isalpha(): key = c[1:]; i += 1; continue
        cur.append(c[1:-1].replace('\\"', '"') if c[0] == '"' else c); i += 1
def num(x):
    if isinstance(x, int): return x
    x = str(x).strip(); return enum[x] if x in enum else int(eval(x.replace(' ', ''), {}, enum))
OPT = ['t', 'to', 'need', 'narg', 'eff', 'arg', 'once', 'add', 'tale']; NODE = ['pic', 'row', 'fx', 'text', 'o', 'snd', 'mus']
def rec(lst, names):
    d = {}; pos = 0
    for k, v in lst:
        if k is not None: pos = names.index(k)
        d[names[pos]] = v; pos += 1
    return d
def table(name):
    i = t.index('static const QNode %s[] = {' % name); tk = tok(t[i + len('static const QNode %s[] = ' % name):t.index('};', i) + 1]); nodes, _ = parse(tk, 0); res = {}; p = 0
    for k, v in nodes:
        if k is not None: p = num(k)
        n = rec(v, NODE); n['o'] = [{q: (x if q == 't' else num(x)) for q, x in rec(o, OPT).items()} for _, o in n['o']]
        for o in n['o']:
            for q in OPT[1:]: o.setdefault(q, 0)
        for q in ('snd', 'mus', 'fx', 'row', 'pic'): n[q] = num(n.get(q, 0))
        res[p] = n; p += 1
    return res
names = re.search(r'quests\[NTALE\] = \{([^}]*)\}', t).group(1).replace(' ', '').split(',')
quests = [table(n) for n in names]
E = lambda k: enum[k]
OUT, LATER, SAME = 255, 253, 254
def lines(s, x0=4, lim=300):
    cx = x0; n = 1
    for q, k in split_w(s):
        if cx + k > lim and cx > x0: n += 1; cx = x0
        cx += w(q) + w(' ')
    return n
bad = 0
def rep(*a):
    global bad; bad += 1; print('!', *a)
def shown(node, loc, score, has):
    r = []
    for k, o in enumerate(node['o']):
        if o['once'] and loc >> (o['once'] - 1) & 1: continue
        n = o['need']; a = o['narg']
        if n in (E('N_GOLD'), E('N_INGR'), E('N_HERO'), E('N_FLAG')) and (n, a) not in has: continue
        if n == E('N_NOFL') and (E('N_FLAG'), a) in has: continue
        if n == E('N_LOC') and not loc >> (a - 1) & 1: continue
        if n == E('N_NLOC') and loc >> (a - 1) & 1: continue
        if n == E('N_SCORE') and score < a: continue
        if n == E('N_LOW') and score >= a: continue
        r.append(k)
        if len(r) == 4: break
    return r
def walk(q):
    nodes = quests[q]; need = sorted({(o['need'], o['narg']) for n in nodes.values() for o in n['o'] if o['need'] in (E('N_GOLD'), E('N_INGR'), E('N_HERO'))})
    seen = set(); opts = set(); worst = {}; ends = {}
    for m in range(1 << len(need)):
        has = {x for i, x in enumerate(need) if m >> i & 1}; st = [(0, 0, 0, 0)]; was = set(st)
        while st:
            n, loc, sc, tl = st.pop(); seen.add(n); v = shown(nodes[n], loc, sc, has)
            if not v: rep(names[q], n, 'нет ни одного ответа при', loc, sc, has); continue
            worst[n] = max(worst.get(n, 0), len(v))
            for k in v:
                o = nodes[n]['o'][k]; opts.add((n, k)); l2 = loc | (1 << (o['once'] - 1) if o['once'] else 0); s2 = max(-9, min(9, sc + o['add'])); t2 = o['tale'] or tl; to = [o['to']]
                if o['eff'] == E('E_LUCK'): to = [o['to'], o['to'] + 1]
                if o['eff'] == E('E_HUB'): to = [o['to'] + bin(l2 & 255).count('1')]
                for x in to:
                    if x >= LATER: ends[(x, t2 if x == OUT else -1)] = ends.get((x, t2 if x == OUT else -1), 0) + 1; continue
                    if x not in nodes: rep(names[q], n, 'ответ ведёт в никуда', x); continue
                    if (x, l2, s2, t2) not in was: was.add((x, l2, s2, t2)); st.append((x, l2, s2, t2))
    for n in nodes:
        if n not in seen: rep(names[q], n, 'узел недостижим:', nodes[n]['text'][:50])
        for k, o in enumerate(nodes[n]['o']):
            if n in seen and (n, k) not in opts and not any(nodes[a]['o'][b]['t'] == o['t'] for a, b in opts): rep(names[q], n, 'ответ недостижим:', o['t'])
            if w(o['t']) + 10 > 300: rep(names[q], n, 'ответ широк:', o['t'], w(o['t']))
        ln = lines(nodes[n]['text']); k = worst.get(n, 1); top = min((2 + ln * 11 + 9) >> 3, 15 - 2 * k) * 8
        if ln > 7 or 2 + (ln - 1) * 11 + 9 > top: rep(names[q], n, '%d строк, ответов %d:' % (ln, k), nodes[n]['text'][:60])
        if nodes[n]['pic'] != SAME and nodes[n]['pic'] > 127: rep(names[q], n, 'картина?')
    if not any(e[0] == OUT for e in ends): rep(names[q], 'не кончается')
    return seen, opts, ends
if __name__ == '__main__':
    lit = lambda a: [x.replace('\\"', '"') for x in re.findall(r'"((?:[^"\\]|\\.)*)"', t[t.index(a):t.index('};', t.index(a))])]
    ad = lit('tale_ad['); end = lit('tale_end['); nm = lit('tale_name[')
    for a, b in ((ad, 'объявлений'), (end, 'эпилогов')):
        if len(a) != 4 * len(quests): rep(b, len(a))
    for s in ad:
        if w(s) > 304: rep('объявление широко', s, w(s))
    for s in end:
        if lines(s) > 7 or 24 + lines(s) * 11 > 116: rep('эпилог длинен', s[:50], lines(s))
    words = 0
    for q in range(len(quests)):
        seen, opts, ends = walk(q); words += sum(len(n['text'].split()) for n in quests[q].values()); outs = sorted({e[1] or 1 for e in ends if e[0] == OUT})
        print('%-10s узлов %2d, ответов %3d, исходы %s%s' % (names[q], len(quests[q]), len(opts), outs, ', можно отложить' if (LATER, -1) in ends else ''))
        if q >= 4 and any(e == (OUT, 0) for e in ends): rep(names[q], 'есть конец без исхода')
    print('слов в узлах:', words, ' замечаний:', bad); sys.exit(bad > 0)
