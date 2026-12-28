"""mdpy.py — стенд: эмулятор из build/libmd.so под управлением Python (кадры, ввод, снимки, звук, переменные ROM)."""
import ctypes as C, os, subprocess, wave
import numpy as np
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.environ.get('IHOR_BUILD') or os.path.join(ROOT, 'build')      # снимок сборки: длинный прогон не мешает собирать новую
UP, DOWN, LEFT, RIGHT, B, CC, A, START, Z, Y, X, MODE = [1 << i for i in range(12)]

class MD:
    def __init__(self, rom=None, lib='libmd.so', elf='ihor.elf'):
        # отдельная копия библиотеки на экземпляр — состояние эмулятора глобальное
        self.L = L = C.CDLL(os.path.join(BUILD, lib))
        L.md_fb.restype = C.POINTER(C.c_uint32)
        L.md_ram16.restype = C.c_uint16; L.md_ram8.restype = C.c_uint8
        L.md_sram.restype = C.POINTER(C.c_uint8)
        rom = rom or os.path.join(BUILD, 'ihor.bin')
        d = open(rom, 'rb').read()
        self.rom = d
        assert L.md_load(d, len(d))
        self.frames = 0
        self.audio = None
        self.sym = {}
        self.symsz = {}
        e = os.path.join(BUILD, elf)
        if os.path.exists(e):
            for l in subprocess.check_output(['m68k-linux-gnu-nm', '-S', e]).decode().splitlines():
                p = l.split()
                if len(p) == 4:
                    self.sym[p[3]] = int(p[0], 16); self.symsz[p[3]] = int(p[1], 16)
                elif len(p) == 3:
                    self.sym[p[2]] = int(p[0], 16)
        self._ab = (C.c_int16 * 4096)()

    def rec(self, on=True):
        self.audio = [] if on else None

    def frame(self, n=1, pad=0):
        for _ in range(n):
            self.L.md_pad(0, pad)
            self.L.md_frame()
            self.frames += 1
            k = self.L.md_audio(self._ab, 2048)
            if self.audio is not None:
                self.audio.append(np.frombuffer(self._ab, np.int16, k * 2).copy())

    def tap(self, b, hold=3, gap=4):
        self.frame(hold, b); self.frame(gap, 0)

    def fb(self):
        a = np.ctypeslib.as_array(self.L.md_fb(), (224, 320)).copy()
        return np.stack([a & 255, (a >> 8) & 255, (a >> 16) & 255], -1).astype(np.uint8)

    def shot(self, path, scale=2):
        Image.fromarray(self.fb()).resize((320 * scale, 224 * scale), Image.NEAREST).save(path)

    def wav(self, path):
        a = np.concatenate(self.audio) if self.audio else np.zeros(2, np.int16)
        w = wave.open(path, 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(a.tobytes()); w.close()
        return a.reshape(-1, 2)

    def mem(self, s, off, n):
        """n байт памяти разом, в порядке 68000"""
        a = ((self.sym[s] if isinstance(s, str) else s) + off) & 0xFFFF
        if not hasattr(self, '_ram'): self.L.md_ram_ptr.restype = C.POINTER(C.c_uint16); self._ram = np.ctypeslib.as_array(self.L.md_ram_ptr(), (0x8000,))
        return self._ram[a >> 1:(a + n + 1) >> 1].astype('>u2').tobytes()
    def r16(self, s, off=0): return self.L.md_ram16((self.sym[s] if isinstance(s, str) else s) + off)
    def r8(self, s, off=0): return self.L.md_ram8((self.sym[s] if isinstance(s, str) else s) + off)
    def s16(self, s, off=0):
        v = self.r16(s, off); return v - 65536 if v & 0x8000 else v
    def r32(self, s, off=0): return (self.r16(s, off) << 16) | self.r16(s, off + 2)
    def w16(self, s, v, off=0): self.L.md_ram_w16((self.sym[s] if isinstance(s, str) else s) + off, v & 0xFFFF)
    def info(self):
        a = (C.c_int32 * 16)(); self.L.md_dbg_info(a)
        k = ['faults', 'fault_addr', 'fault_pc', 'pc', 'ymviol', 'unmapped', 'dma_bytes', 'dma_over', 'spr_line', 'dac_cnt', 'un_a', 'un_pc', 'sp_min']
        return dict(zip(k, [int(x) & 0xFFFFFFFF for x in a]))
    def blame(self):
        """кто первым обратился мимо памяти: функция и возможные вызывавшие"""
        i = self.info(); self.L.md_dbg_stack.restype = C.c_uint32; st = [self.L.md_dbg_stack(k) for k in range(16)]
        return '%06X из %s' % (i['un_a'], self.func_at(i['un_pc'])), [self.func_at(x) for x in st if 0x200 < x < 0x80000]
    def func_at(self, pc):
        best = None
        for n, a in self.sym.items():
            if a <= pc and a < 0x400000 and (best is None or a > self.sym[best]):
                best = n
        return best
    def profile(self, top=25, reset=True):
        a = np.ctypeslib.as_array((C.c_uint32 * 0x200000).in_dll(self.L, 'md_prof'))
        syms = sorted((a_, n) for n, a_ in self.sym.items() if a_ < 0x80000 and not n.startswith('.'))
        tot = float(a.sum()) or 1.0
        res = []
        for i, (ad, n) in enumerate(syms):
            end = syms[i + 1][0] if i + 1 < len(syms) else ad + 4096
            v = float(a[ad // 2:end // 2].sum())
            if v: res.append((v / tot * 100, n))
        res.sort(reverse=True)
        if reset: a[:] = 0
        return res[:top]
