#!/usr/bin/env python3
"""Собирает одну страницу: телевизор + эмулятор (WASM) + прошивка + шрифты + портреты.

    python3 web/build.py            -> build/index.html

Всё лежит внутри страницы, наружу она не ходит. Прошивка вложена как есть (base64),
адреса переменных берутся из build/ihor.elf, поэтому страница и ПЗУ не разъезжаются.
"""
import base64, io, os, re, subprocess, sys, zlib
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
BUILD = os.environ.get('IHOR_BUILD') or os.path.join(ROOT, 'build')
FONTS = os.path.join(HERE, 'fonts')
SYMS = ('cur_x', 'cur_y', 'mouse_dx', 'mouse_dy', 'ctrl_vbl', 'vbl_count', 'place_bt', 'cmd_wait', 'sub_name', 'sub_text', 'sub_op', 'sub_cur', 'mus_now', 'tv_off', 'in_panel')
MAYBE = ('tv_pad',)                                         # чего в старых прошивках нет
CHUNK = 768 * 1024                                          # делится на 3: base64 без хвостов внутри


def read(p, mode='r'):
    with open(p, mode, **({} if 'b' in mode else {'encoding': 'utf-8'})) as f:
        return f.read()


def b64(b):
    return base64.b64encode(b).decode('ascii')


def symbols():
    out = subprocess.check_output(['m68k-linux-gnu-nm', os.path.join(BUILD, 'ihor.elf')], text=True); t = {}
    for ln in out.splitlines():
        p = ln.split()
        if len(p) == 3 and p[2] in SYMS + MAYBE:
            t[p[2]] = int(p[0], 16)
    miss = [s for s in SYMS if s not in t]
    if miss:
        sys.exit('нет символов в прошивке: ' + ', '.join(miss))
    return t


def png(im, colors):
    q = im.convert('RGB').quantize(colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE); f = io.BytesIO(); q.save(f, 'PNG', optimize=True)
    return 'data:image/png;base64,' + b64(f.getvalue())


def sheets():
    """Листы для книжки — те же 48x48 точек, что в картридже, без увеличения."""
    u = Image.open(os.path.join(BUILD, 'preview', 'uports.png')); u = u.resize((u.width // 2, u.height // 2), Image.NEAREST)
    p = Image.open(os.path.join(BUILD, 'preview', 'portraits.png')); p = p.resize((p.width // 3, p.height // 3), Image.NEAREST)
    who = (0, 2, 3, 4, 5, 6, 1, 7, 8, 9, 10, 22); f = Image.new('RGB', (4 * 48, 3 * 48))          # порядок карточек на странице -> номер в rom/chars.c
    for i, c in enumerate(who):
        x, y = (c % 6) * 96, (c // 6) * 48; f.paste(p.crop((x, y, x + 48, y + 48)), ((i % 4) * 48, (i // 4) * 48))
    return png(u, 128), png(f, 128), *(png(Image.open(os.path.join(BUILD, 'preview', 'scene_%s.png' % n)), 64) for n in ('MAP', 'TITLE'))


def tales():
    """По картине на байку, в том порядке, в каком их рассказывают; точки те же, что в картридже."""
    return [png(Image.open(os.path.join(BUILD, 'preview', 'scene_%s.png' % n)), 64) for n in ('REFER', 'COURT', 'BOOK', 'WHEEL', 'DRAGON', 'TUESDAY', 'SHEEP', 'TRENCH')]


def fonts():
    css = ''
    for part, rng in (('cyrillic', 'U+0301,U+0400-045F,U+0490-0491,U+04B0-04B1,U+2116'), ('latin', 'U+0000-00FF,U+0131,U+0152-0153,U+02BB-02BC,U+02C6,U+02DA,U+02DC,U+2000-206F,U+20AC,U+2122,U+2190-2193,U+2212,U+2215,U+25AE-25AF')):
        d = b64(read(os.path.join(FONTS, 'Jost-%s-400_700.woff2' % part), 'rb'))
        css += '@font-face{font-family:Jost;font-weight:400 700;font-display:swap;src:url(data:font/woff2;base64,%s) format("woff2");unicode-range:%s}\n' % (d, rng)
    return css


def usage(rom):
    """Честные цифры: сколько из железа занято. Измеренное берётся из build/usage.txt (tools/usage.py)."""
    m = {}
    try:
        for ln in read(os.path.join(HERE, 'usage.txt')).splitlines():
            if '=' in ln and not ln.startswith('#'):
                k, v = ln.split('=', 1); m[k.strip()] = float(v)
    except FileNotFoundError:
        sys.exit('нет web/usage.txt: запустите tools/usage.py')
    ru = lambda x, n=0: ('%.*f' % (n, x)).replace('.', ',')
    kb = len(rom) / 1024; ram = m['ram'] / 1024
    return [
        ['Картридж', ru(kb / 1024, 2) + ' из 4 МБ', kb / 40.96],
        ['Оперативная память', ru(ram) + ' из 64 КБ', ram / .64],
        ['Видеопамять', '%d из 64 КБ' % round(m['vram']), m['vram'] / .64],
        ['Ячейки палитры', '64 из 64', 100],
        ['Спрайты в кадре', '%d из 80' % m['sprites'], m['sprites'] / .8],
        ['Процессор в большом бою', '%d %%' % round(m['cpu']), m['cpu']],
        ['Голоса', '10 из 10', 100],
    ]


def js(v):
    import json
    return json.dumps(v, ensure_ascii=False, separators=(',', ':'))


def main():
    rom, wasm = read(os.path.join(BUILD, 'ihor.bin'), 'rb'), read(os.path.join(BUILD, 'md.wasm'), 'rb')
    page, css, code = read(os.path.join(HERE, 'page.html')), read(os.path.join(HERE, 'page.css')), read(os.path.join(HERE, 'page.js'))
    c = {k: v for k, v in symbols().items()}; c['hash'] = '%08x%08x' % (zlib.crc32(rom), zlib.crc32(wasm)); c['bars'] = [[a, b, round(min(100, p), 1)] for a, b, p in usage(rom)]
    c['tales'] = tales(); units, faces, world, title = sheets(); css = css.replace('/*FONTS*/', fonts()).replace(':root{color-scheme', ':root{--sheet:url(%s);--faces:url(%s);--map:url(%s);color-scheme' % (units, faces, world), 1)
    code = code.replace('/*CONST*/{}', js(c), 1)
    data = '<script type="text/plain" id="wasm">%s</script>\n' % b64(wasm)
    for i in range(0, len(rom), CHUNK):
        data += '<script type="text/plain" class="rom">%s</script>\n' % b64(rom[i:i + CHUNK])
    path = read(os.path.join(FONTS, 'ihor.path')).strip()
    for mark, v, n in (('/*NAME*/', path, 2), ('/*TITLE*/', title, 1), ('/*CSS*/', css, 1), ('/*DATA*/', data, 1), ('/*JS*/', code, 1)):
        if page.count(mark) != n:
            sys.exit('в page.html меток %s не %d, а %d' % (mark, n, page.count(mark)))
        page = page.replace(mark, v)
    left = re.findall(r'/\*(?:CONST|FONTS|NAME|TITLE|CSS|DATA|JS)\*/', page)
    if left:
        sys.exit('остались метки: ' + ' '.join(left))
    if re.search(r'https?://(?!www\.w3\.org)', re.sub(r'<script type="text/plain".*?</script>', '', page, flags=re.S)):
        sys.exit('страница ссылается наружу')
    out = os.path.join(BUILD, 'index.html')
    with open(out, 'w', encoding='utf-8') as f:
        f.write(page)
    print('index.html %.2f МБ (ПЗУ %d КБ, эмулятор %d КБ, листы %d+%d КБ), снимки помечены %s' % (os.path.getsize(out) / 1048576, len(rom) >> 10, len(wasm) >> 10, len(units) >> 10, len(faces) >> 10, c['hash']))


if __name__ == '__main__':
    main()
