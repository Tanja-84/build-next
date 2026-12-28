"""gen_maps.py — карты миссий и схваток."""
from maplib import *

def skirmish1():
    m = Map('SK1', 48, 48, 'meadow', 11); m.border(TREE, 2.2)
    m.path([(0, 30), (16, 27), (24, 24), (32, 21), (48, 18)], 3.4, WATER, .9)
    m.noise(TREE, .16, keep=[(9, 38, 9), (38, 9, 9), (24, 24, 5)]); m.noise(ROCK, .07, keep=[(9, 38, 9), (38, 9, 9), (24, 24, 6)])
    for x, y in ((10, 38), (37, 9)): m.clear(x, y, 6.5)
    m.vein(18, 40, 3.2); m.vein(29, 7, 3.2); m.vein(7, 22, 2.6); m.vein(40, 25, 2.6); m.vein(30, 38, 3); m.vein(17, 9, 3)
    m.path([(10, 38), (13, 27), (16, 14), (29, 12), (38, 9)], 2.4, G, .4, only=(TREE, ROCK)); m.path([(10, 38), (22, 36), (34, 32), (36, 20), (38, 9)], 2.4, G, .4, only=(TREE, ROCK))
    m.bridge(13, 25, 6, True); m.bridge(34, 17, 6, True)
    m.pt('A', 9, 37).pt('B', 37, 9); return m

def main():
    ms = [skirmish1()]; res = {}; pts = []
    for m in ms:
        m.build(); d = m.cells.tobytes(); d += b'\0' * (len(d) & 1); res['MAP_' + m.name] = lz_pack(d); res['MAP_%s_W' % m.name] = m.w; res['MAP_%s_H' % m.name] = m.h; res['MAP_%s_B' % m.name] = BIOME[m.biome]
        for n, (x, y) in m.pts.items(): pts.append('%s_%s = %d' % (m.name, n, y * 64 + x))
        ok = passable(m); a = m.pts.get('A') or m.pts.get('START'); s = reach(ok, *a); miss = [n for n, (x, y) in m.pts.items() if not s[max(0, y - 1):y + 2, max(0, x - 1):x + 2].any()]
        print(m.name, m.w, m.h, 'ихора', m.nich, 'байт', len(res['MAP_' + m.name]), 'недостижимы пешком:' if miss else 'связна', *miss)
    res['_pts'] = 'enum MapPoint { ' + ', '.join(pts) + ' };'
    save_res('maps', res); preview(ms, os.path.join(PREV, 'maps.png'))
main()
