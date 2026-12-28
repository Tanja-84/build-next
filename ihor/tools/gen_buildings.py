"""gen_buildings.py — здания: набор тайлов и карта имён для каждого (слой A, прозрачный фон)."""
import subprocess
from mdart import *
def main():
    exe = os.path.join(BUILD, 'buildings'); raw = os.path.join(BUILD, 'buildings.raw')
    subprocess.check_call(['g++', '-std=c++17', '-O3', '-march=native', '-ffast-math', '-fopenmp', os.path.join(ROOT, 'art', 'buildings.cpp'), '-o', exe], stderr=subprocess.DEVNULL)
    subprocess.check_call([exe, raw]); d = np.fromfile(raw, np.uint8); o = 0; bl = []
    for l in open(raw + '.txt'):
        n, *v = l.split(); f, w, h, ov = map(int, v); W, H = w * 16, h * 16 + ov * 8; bl.append((n, f, w, h, ov, d[o:o + W * H].reshape(H, W))); o += W * H
    res = {}; tiles = b''; maps = []; rows = []; ids = []; tot = {}; walls = {}
    def emit(n, w, h, ov, ims):
        nonlocal tiles
        bank = TileBank(0, zero=False); m = []; blank = b'\0' * 32; mo = len(maps)
        for im in ims:
            for t in tiles_of(im): m.append(0 if t == blank else bank.word(t) + 1)      # 0 — пусто, иначе номер+1 (зеркала в старших битах)
        maps.extend(m); rows.append('{0x%X,%d,%d,%d,%d,%d}' % (len(tiles), mo, len(bank.tiles), w, h, ov)); ids.append('BG_' + n); tiles += bank.data(); return len(bank.tiles)
    for b in bl:
        n, f, w, h, ov, im = b
        if 'WALL' in n: walls.setdefault(n.split('_')[0], []).append(b); continue
        k = emit(n, w, h, ov, [im]); tot[f] = tot.get(f, 0) + k
    for fn, ws in walls.items():
        k = emit(fn + '_WALL', 1, 1, 1, [b[5] for b in ws]); tot[fn] = k
    res['BLD_TILES'] = tiles; res['BLD_MAPS'] = words(maps); res['_i'] = 'enum BGfxId { ' + ', '.join(ids) + ', BG_COUNT };'; res['_r'] = '#define BLD_GFX_ROWS ' + ','.join(rows)
    save_res('buildings', res); print('здания: %d, тайлов %d, по фракциям' % (len(ids), len(tiles) // 32), tot)
main()
