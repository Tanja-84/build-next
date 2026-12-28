"""gen_tables.py — справочные таблицы: спираль клеток по удалению, синус, дуги."""
import math
from mdart import *
o = [(x * x + y * y, abs(math.atan2(y, x)), x, y) for y in range(-10, 11) for x in range(-10, 11)]; o.sort()
R = [0]; ring = []
for d, _, x, y in o:
    if d <= 10 * 10 + 10: ring.append((d, y * 64 + x))
cnt = [sum(1 for d, _ in ring if d <= r * r + r) for r in range(11)]
save_res('tables', {'RING_OFF': words([v & 0xFFFF for _, v in ring]), '_c': 'static const u16 ring_cnt[11] __attribute__((unused)) = {%s};' % ', '.join(map(str, cnt)),
                    'SIN256': words([round(256 * math.sin(i * 2 * math.pi / 256)) & 0xFFFF for i in range(256)])})
print('tables:', cnt)
