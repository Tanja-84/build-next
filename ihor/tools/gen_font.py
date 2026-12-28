"""gen_font.py — шрифт: тайлы 8x8 (заглавные, цифры, знаки) и пропорциональный для диалогов."""
import struct, sys
from mdart import *

def load():
    g = {}
    lines = [l.rstrip('\n') for l in open(os.path.join(ROOT, 'tools', 'font_glyphs.txt'), encoding='utf-8') if not l.startswith('# ')]
    i = 0
    while i < len(lines):
        if not lines[i].strip():
            i += 1
            continue
        chars = lines[i].split(' ')
        rows = [lines[i + 1 + k].split(' ') for k in range(9)]
        for c, ch in enumerate(chars):
            w = len(rows[0][c])
            for k in range(9):
                assert len(rows[k][c]) == w, (ch, k, rows[k][c])
            g[ch] = [[1 if x == '#' else 0 for x in rows[k][c]] for k in range(9)]
        i += 10
    return g

SAME = {'A': 'А', 'B': 'В', 'C': 'С', 'E': 'Е', 'H': 'Н', 'K': 'К', 'M': 'М', 'O': 'О', 'P': 'Р', 'T': 'Т', 'X': 'Х',
        '–': '—', '“': '"', '”': '"'}

def main():
    g = load()
    for a, b in SAME.items():
        g[a] = g[b]
    for c in 'abcdefghijklmnopqrstuvwxyz':
        g[c] = g[c.upper()]
    # ширины и биты: для каждого кода CP1251 0x20..0xFF: ширина, 9 строк по 8 бит
    vw = bytearray()
    for code in range(0x20, 0x100):
        try:
            ch = bytes([code]).decode('cp1251')
        except UnicodeDecodeError:
            ch = None
        if ch == ' ' or ch == '\xa0':
            vw += bytes([4] + [0] * 9)
            continue
        if ch not in g:
            vw += bytes([0] * 10)
            continue
        rows = g[ch]
        w = len(rows[0])
        vw.append(w + 1)
        for r in rows:
            vw.append(sum(b << (7 - i) for i, b in enumerate(r)))
    # тайловый шрифт: заглавные; тело — цвет 4 (белый), тень — 1
    bank = []
    fmap = bytearray(224)
    seen = {}
    bank.append(np.zeros((8, 8), np.uint8))
    for code in range(0x21, 0x100):
        try:
            ch = bytes([code]).decode('cp1251')
        except UnicodeDecodeError:
            continue
        up = ch.upper()
        if up not in g or up in '·„':            # эти двое — только в пропорциональном: в тайловом банке ровно 88 мест
            continue
        rows = g[up]
        t = np.zeros((9, 9), np.uint8)
        x0 = max(0, (7 - len(rows[0])) // 2)
        if up in '.,':
            x0 = 1
        b = np.zeros((9, 9), np.uint8)
        for y in range(8):
            for x, v in enumerate(rows[y]):
                if x + x0 < 8:
                    b[y, x + x0] = v
        sh = np.zeros((9, 9), np.uint8)
        sh[1:, 1:] = b[:-1, :-1]
        t[sh > 0] = 1
        t[b > 0] = 4
        t = t[:8, :8]
        k = t.tobytes()
        if k not in seen:
            seen[k] = len(bank)
            bank.append(t)
        fmap[code - 0x20] = seen[k]
    # таблица «8 бит → 8 точек 4bpp»
    ex = []
    for v in range(256):
        w = 0
        for i in range(8):
            w = (w << 4) | (15 if v & (0x80 >> i) else 0)
        ex += [w >> 16, w & 0xFFFF]
    save_res('font', {'FONT8': b''.join(tile_bytes(t) for t in bank), 'FONT8_MAP': bytes(fmap), 'FONT_VW': bytes(vw), 'EXPAND': words(ex)})
    print('font: тайлов', len(bank))
    # предпросмотр
    txt = ['СЪЕШЬ ЖЕ ЕЩЁ ЭТИХ МЯГКИХ ФРАНЦУЗСКИХ БУЛОК', 'Съешь же ещё этих мягких французских булок,', 'да выпей чаю. «Война — это когда платят…» № 7', '0123456789 +-=:;!?()% *<>/ IKHOR SWORD JAZZ']
    im = np.zeros((14 * len(txt), 330), np.uint8)
    for li, s in enumerate(txt):
        x = 2
        for ch in s:
            if ch == ' ':
                x += 4
                continue
            r = g[ch]
            for y in range(9):
                for k, v in enumerate(r[y]):
                    if v:
                        im[li * 14 + y + 2, x + k] = 2
                        if im[li * 14 + y + 3, x + k + 1] == 0:
                            im[li * 14 + y + 3, x + k + 1] = 1
            x += len(r[0]) + 1
    show(im, [(0, 0, 0), (60, 30, 90), (255, 255, 255)], os.path.join(PREV, 'font.png'), 3, (20, 20, 60))

if __name__ == '__main__':
    main()
