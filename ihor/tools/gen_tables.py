"""gen_tables.py — справочные таблицы: спираль клеток по удалению, синус, дуги."""
import math
from mdart import *
o = [(x * x + y * y, abs(math.atan2(y, x)), x, y) for y in range(-10, 11) for x in range(-10, 11)]; o.sort()
R = [0]; ring = []
for d, _, x, y in o:
    if d <= 10 * 10 + 10: ring.append((d, y * 64 + x))
cnt = [sum(1 for d, _ in ring if d <= r * r + r) for r in range(11)]
# круг обзора и его кромки: клетки, которые появляются при шаге в каждую из восьми сторон
SPAN = [[0], [1, 1], [2, 2, 1], [3, 3, 2, 1], [4, 4, 4, 3, 1], [5, 5, 5, 4, 3, 1], [6, 6, 6, 5, 5, 3, 1], [7, 7, 7, 6, 6, 5, 4, 1],
        [8, 8, 8, 8, 7, 6, 5, 4, 1], [9, 9, 9, 9, 8, 8, 7, 6, 4, 1], [10, 10, 10, 10, 9, 9, 8, 7, 6, 4, 1]]
DIRS = [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)]
rim, rimx = [], []
for r in range(11):
    D = {(x, y) for y in range(-r, r + 1) for x in range(-SPAN[r][abs(y)], SPAN[r][abs(y)] + 1)}
    for dx, dy in DIRS: rimx.append(len(rim)); rim += sorted((c for c in D if (c[0] + dx, c[1] + dy) not in D), key=lambda c: (c[1], c[0]))
rimx.append(len(rim))
save_res('tables', {'FOG_SPAN': bytes(v for q in SPAN for v in (q + [0] * 11)[:11]) + b'\0', 'FOG_RIM': words([(y * 64 + x) & 0xFFFF for x, y in rim]), 'FOG_RIMX': words(rimx), 'RING_OFF': words([v & 0xFFFF for _, v in ring]), '_c': 'static const u16 ring_cnt[11] __attribute__((unused)) = {%s};' % ', '.join(map(str, cnt)),
                    'SIN256': words([round(256 * math.sin(i * 2 * math.pi / 256)) & 0xFFFF for i in range(256)])})
print('tables:', cnt)
