"""mdart.py — общее для конвейера графики: цвета VDP, тайлы, палитры, упаковка ресурсов."""
import os, pickle, struct
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, 'build')
RES = os.path.join(BUILD, 'res')
PREV = os.path.join(BUILD, 'preview')
for d in (BUILD, RES, PREV):
    os.makedirs(d, exist_ok=True)

LV15 = np.array([0, 29, 52, 70, 87, 101, 116, 130, 144, 158, 172, 187, 206, 228, 255], float)
LV = LV15[::2]                       # уровни 0..7 обычной яркости

def md_word(r, g, b):
    return (b << 9) | (g << 5) | (r << 1)

def rgb_of_word(w):
    return (int(LV[(w >> 1) & 7]), int(LV[(w >> 5) & 7]), int(LV[(w >> 9) & 7]))

def hexpal(s):
    """'000 212 ...' — цвета цифрами RGB 0..7 → список слов CRAM"""
    out = []
    for t in s.split():
        out.append(md_word(int(t[0]), int(t[1]), int(t[2])))
    return out

def pal_rgb(words):
    return np.array([rgb_of_word(w) for w in words], float)

def tiles_of(idx):
    """массив индексов (H, W) кратный 8 → список байтовых строк по 32 байта, построчно"""
    h, w = idx.shape
    out = []
    for y in range(0, h, 8):
        for x in range(0, w, 8):
            t = idx[y:y + 8, x:x + 8].astype(np.uint8)
            out.append(bytes(((t[:, 0::2] << 4) | t[:, 1::2]).ravel()))
    return out

def sprite_bytes(idx):
    """спрайт: тайлы по столбцам (порядок VDP)"""
    h, w = idx.shape
    out = b''
    for x in range(0, w, 8):
        for y in range(0, h, 8):
            t = idx[y:y + 8, x:x + 8].astype(np.uint8)
            out += bytes(((t[:, 0::2] << 4) | t[:, 1::2]).ravel())
    return out

def tile_arr(b):
    a = np.frombuffer(b, np.uint8).reshape(8, 4)
    o = np.zeros((8, 8), np.uint8)
    o[:, 0::2] = a >> 4
    o[:, 1::2] = a & 15
    return o

def tile_bytes(t):
    t = t.astype(np.uint8)
    return bytes(((t[:, 0::2] << 4) | t[:, 1::2]).ravel())

class TileBank:
    """набор уникальных тайлов с учётом зеркал"""
    def __init__(self, base=0, zero=True):
        self.tiles = []
        self.idx = {}
        self.base = base
        if zero:
            self.add(b'\0' * 32)

    def add(self, b):
        """→ (номер, hflip, vflip)"""
        if b in self.idx:
            return self.idx[b]
        n = len(self.tiles)
        self.tiles.append(b)
        t = tile_arr(b)
        for hf in (0, 1):
            for vf in (0, 1):
                u = t[:, ::-1] if hf else t
                u = u[::-1] if vf else u
                k = tile_bytes(u)
                if k not in self.idx:
                    self.idx[k] = (n, hf, vf)
        self.idx[b] = (n, 0, 0)
        return self.idx[b]

    def word(self, b, pal=0, pri=0):
        n, h, v = self.add(b)
        return (pri << 15) | (pal << 13) | (v << 12) | (h << 11) | (n + self.base)

    def data(self):
        return b''.join(self.tiles)

def words(ws):
    return struct.pack('>%dH' % len(ws), *[w & 0xFFFF for w in ws])

def lz_pack(data):
    """LZ по словам: см. lz_unpack в boot.s"""
    if len(data) & 1:
        data += b'\0'
    w = struct.unpack('>%dH' % (len(data) // 2), data)
    n = len(w)
    out = []
    flags = 0
    nbit = 0
    pend = []
    table = {}

    def flush():
        nonlocal flags, nbit, pend
        out.append(flags << (16 - nbit) if nbit < 16 else flags)
        out.extend(pend)
        flags = 0
        nbit = 0
        pend = []
    i = 0
    while i < n:
        best = 0
        bo = 0
        if i + 1 < n:
            for j in reversed(table.get((w[i], w[i + 1]), ())):
                if i - j > 2047:
                    break
                l = 2
                m = min(33, n - i)
                while l < m and w[j + l] == w[i + l]:
                    l += 1
                if l > best:
                    best = l
                    bo = i - j
                    if l == m:
                        break
        # 0xFFFF — признак конца: смещение 2048, длина 33
        if best == 33 and bo == 2048:
            best = 32
        if best >= 2:
            flags = (flags << 1) | 1
            pend.append(((bo - 1) << 5) | (best - 2))
            step = best
        else:
            flags <<= 1
            pend.append(w[i])
            step = 1
        nbit += 1
        for k in range(step):
            if i + k + 1 < n:
                table.setdefault((w[i + k], w[i + k + 1]), []).append(i + k)
        i += step
        if nbit == 16:
            flush()
    flags = (flags << 1) | 1
    pend.append(0xFFFF)
    nbit += 1
    flush()
    return words(out)

def save_res(group, d):
    with open(os.path.join(RES, group + '.res'), 'wb') as f:
        pickle.dump(d, f)

def show(idx, pal, path, scale=4, bg=(40, 0, 40)):
    """предпросмотр массива индексов с палитрой RGB"""
    h, w = idx.shape
    im = np.zeros((h, w, 3), np.uint8)
    im[:] = bg
    m = idx > 0
    im[m] = np.asarray(pal, float)[idx[m]].astype(np.uint8)
    Image.fromarray(im).resize((w * scale, h * scale), Image.NEAREST).save(path)
