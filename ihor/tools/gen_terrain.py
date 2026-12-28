"""gen_terrain.py — местность шести биомов: тайлы (LZ), таблица клеток, палитры, свойства клеток."""
import subprocess
from mdart import *
T_TERR = 296                                             # начало тайлов местности в VRAM (см. battle.h)
BPAL = ['000 020 130 241 362 310 531 753 223 445 776 013 124 357 750 000',   # луга
        '000 210 421 532 643 200 311 653 212 434 775 013 124 346 750 000',   # красная степь
        '000 134 356 667 777 211 432 654 123 345 776 012 124 357 750 000',   # снег
        '000 011 121 231 352 210 421 542 122 334 665 021 132 354 750 000',   # топи
        '000 201 412 523 645 200 411 644 312 534 776 301 412 634 750 000',   # плоть
        '000 112 223 334 445 210 421 643 123 345 776 013 124 357 750 000']   # город
NM = ['MEADOW', 'STEPPE', 'SNOW', 'SWAMP', 'FLESH', 'CITY']
def main():
    exe = os.path.join(BUILD, 'terrain'); raw = os.path.join(BUILD, 'terrain.raw')
    subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', os.path.join(ROOT, 'art', 'terrain.cpp'), '-o', exe], stderr=subprocess.DEVNULL)
    subprocess.check_call([exe, raw])
    d = np.fromfile(raw, np.uint8).reshape(-1, 16, 16); cells = [[] for _ in range(6)]
    for i, l in enumerate(open(raw + '.txt')):
        b, n = l.split(); cells[int(b)].append((n, d[i]))
    res = {}; names = [n for n, _ in cells[0]]; mx = 0
    res['_ids'] = 'enum CellId { ' + ', '.join('CELL_' + n for n in names) + ', CELL_COUNT };'
    for b in range(6):
        bank = TileBank(T_TERR, zero=False); tab = []
        for n, im in cells[b]:
            assert im.min() > 0
            tab += [bank.word(t) for t in tiles_of(im)]
        res['TERR_TILES_' + NM[b]] = lz_pack(bank.data()); res['TERR_NT_' + NM[b]] = len(bank.tiles)
        res['TERR_CELLS_' + NM[b]] = words(tab); res['TERR_PAL_' + NM[b]] = words(hexpal(BPAL[b])); mx = max(mx, len(bank.tiles)); print(NM[b], len(bank.tiles), 'тайлов')
    res['TERR_NT_MAX'] = mx
    # свойства: 1 суша, 2 вода, 4 рыхлая, 8 ихор, 16 можно строить, 32 преграда (лес), 64 преграда (скала)
    pr = []; mm = []
    for n in names:
        k = n.rstrip('0123456789_BCP') if not n.startswith(('BRIDGE', 'BASE', 'DECOR', 'RUBBLE', 'ICHOR')) else n; c = int(n[len(k):]) if n[len(k):].isdigit() else 15; cnt = bin(c).count('1')
        if n.startswith('BASE') or n.startswith('DECOR') or n.startswith('RUBBLE'): p, m = 1 | 16, 0
        elif n.startswith('BRIDGE'): p, m = 1, 1
        elif n.startswith('ICHOR'): p, m = 1 | 4 | 8, 2
        elif k == 'SOFT': p, m = (1 | 4, 1) if cnt >= 3 else (1 | (16 if cnt == 1 else 0), 1 if cnt == 2 else 0)
        elif k == 'WATER': p, m = (2, 3) if cnt >= 3 else ((0, 3) if cnt == 2 else (1, 0))
        elif k == 'TREE': p, m = (32, 4) if cnt >= 2 else (1, 0)
        elif k == 'ROCK': p, m = (64, 5) if cnt >= 2 else (1, 0)
        else: raise SystemExit(n)
        pr.append(p); mm.append(m)
    res['CELL_PROP'] = bytes(pr); res['CELL_MINI'] = bytes(mm)
    json_names = names
    import json; json.dump(json_names, open(os.path.join(BUILD, 'cells.json'), 'w'))
    save_res('terrain', res)
main()
