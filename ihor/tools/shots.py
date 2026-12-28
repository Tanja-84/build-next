#!/usr/bin/env python3
"""shots.py [ПАПКА] — снимки для README: кадры настоящей прошивки, увеличенные вдвое без сглаживания.
Экраны открываются отладочным входом, бои играет бот. Четырнадцать снимков, четыре процесса, меньше минуты."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from campaign import *
import campaign as CMP
OUT = os.path.join(ROOT, 'build', 'shots')
def save(m, name):
    im = Image.fromarray(np.array(m.fb())).convert('RGB'); im.resize((im.width * 2, im.height * 2), Image.NEAREST).quantize(128, dither=Image.Dither.NONE).save(os.path.join(OUT, name + '.png'), optimize=True)
def screen(name, scr, mission, frames, keys=()):
    m = MD()
    for _ in range(16): m.w16('dbg_boot', 4); m.w16('dbg_arg', scr | mission << 8); m.frame(1)
    m.frame(frames)
    for k, n in keys: m.tap(k, 3, n)
    save(m, name)
def until(name, scr, sym, val, more):  # экран scr; ждём, пока переменная дорастёт, и ещё more кадров
    m = MD()
    for _ in range(16): m.w16('dbg_boot', 4); m.w16('dbg_arg', scr); m.frame(1)
    m.frame(200)
    while m.r8(sym) < val and m.frames < 9000: m.frame(2)
    m.frame(more); save(m, name)
def title(name):
    m = MD(); m.frame(900); m.tap(START, 3, 60)
    for _ in range(40):
        if m.r16('mus_now') & 255 == 1: break
        m.tap(START, 3, 40)
    m.frame(260); save(m, name)
class Eye(Bot):
    """бот-фотограф: играет сам и снимает миг, когда рядом больше всего врагов, своих и летунов"""
    best = 6; img = None; ship = 0
    def tick(self, n=60):
        r = Bot.tick(self, n); us = r[0]; f = self.foes(); m = self.m; top = (0, None)
        for u in us:
            if u.side != 1 or self.ship and (u.type >= 54 or u.type % 9 != 8): continue
            c = xy(u.cell); h = 0
            for v in us:
                q = xy(v.cell); dx, dy = abs(q[0] - c[0]), abs(q[1] - c[1])
                if dx <= 9 and dy <= 4: h += (3 if v.side in f else 1) + (3 if v.type % 9 >= 7 and v.type < 54 else 2 if v.type >= 54 else 0)
            top = max(top, (h, c))
        if top[1] and top[0] > self.best and not m.r16('sub_text') and not m.r16('talk_ask') >> 8:
            m.w16('cam_x', max(0, min(64 * 16 - 320, top[1][0] * 16 - 152))); m.w16('cam_y', max(0, min(64 * 16 - 160, top[1][1] * 16 - 72))); m.frame(14); self.best = top[0]; self.img = np.array(m.fb())
        return r
def battle(name, key, sec, ship=0):
    k, ch, fl = CMP.RUNS[key]; b = Eye(k, ch, fl, shots=False); b.limit = int(sec * 60); b.ship = ship
    try: getattr(CMP, 'm%d' % k)(b)
    except Exception as e: print(name, e)
    im = Image.fromarray(b.img if b.img is not None else np.array(b.m.fb())).convert('RGB'); im.resize((im.width * 2, im.height * 2), Image.NEAREST).quantize(128, dither=Image.Dither.NONE).save(os.path.join(OUT, name + '.png'), optimize=True)
def talk(name, mission, frames):
    m = MD()
    for _ in range(16): m.w16('dbg_boot', 3); m.w16('dbg_arg', mission - 1); m.frame(1)
    m.frame(frames); save(m, name)
JOBS = [(title, 'title'), (screen, 'map', 1, 6, 420), (screen, 'news', 2, 4, 420), (screen, 'cauldron', 9, 7, 420), (screen, 'camp', 3, 8, 420), (screen, 'tale', 15, 6 | 11 << 3, 420), (battle, 'sea', '6b', 900, 1), (battle, 'siege', '7a', 500), (battle, 'heart', '13a', 360), (battle, 'city', '11a', 420), (talk, 'talk', 3, 330), (until, 'parade', 20, 'boom', 1, 58), (until, 'reel', 19, 'maggot_on', 1, 40), (screen, 'ending', 7 | 2 << 13 >> 8 << 8, 0, 900)]
def go(j): j[0](*j[1:]); return j[1]
if __name__ == '__main__':
    if len(sys.argv) > 1: OUT = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    with Pool(4) as p:
        for n in p.imap_unordered(go, JOBS): print(n, os.path.getsize(os.path.join(OUT, n + '.png')) // 1024, 'КБ', flush=True)
