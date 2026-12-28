"""xemu.py — чужой эмулятор под тем же управлением, что и свой (mdpy.MD): Genesis Plus GX через libretro.
Нужен только для сверки: наша прошивка обязана одинаково выглядеть и работать не только в нашем эмуляторе.
Ставится пакетом libretro-genesisplusgx; в игру и на страницу не попадает."""
import ctypes as C, os, sys
import numpy as np
from PIL import Image
from mdpy import BUILD, UP, DOWN, LEFT, RIGHT, A, B, CC, START, X, Y, Z, MODE, MD
CORE = os.environ.get('GX_CORE', '/usr/lib/x86_64-linux-gnu/libretro/genesis_plus_gx_libretro.so')
ENV = C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p); VID = C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t); SMP = C.CFUNCTYPE(None, C.c_int16, C.c_int16)
BAT = C.CFUNCTYPE(C.c_size_t, C.POINTER(C.c_int16), C.c_size_t); POLL = C.CFUNCTYPE(None); INP = C.CFUNCTYPE(C.c_int16, C.c_uint, C.c_uint, C.c_uint, C.c_uint)
class Info(C.Structure): _fields_ = [('path', C.c_char_p), ('data', C.c_void_p), ('size', C.c_size_t), ('meta', C.c_char_p)]
class Var(C.Structure): _fields_ = [('key', C.c_char_p), ('value', C.c_char_p)]
# кнопки libretro → маска mdpy
PAD = {0: B, 1: A, 2: MODE, 3: START, 4: UP, 5: DOWN, 6: LEFT, 7: RIGHT, 8: CC, 9: Y, 10: X, 11: Z}
OPT = {b'genesis_plus_gx_region_detect': b'ntsc-u', b'genesis_plus_gx_system_hw': b'mega drive / genesis', b'genesis_plus_gx_overscan': b'disabled', b'genesis_plus_gx_bram': b'per game', b'genesis_plus_gx_no_sprite_limit': b'disabled', b'genesis_plus_gx_overclock': b'100%'}

class GX:
    """один экземпляр на процесс: состояние ядра глобальное"""
    def __init__(self, rom=None, mouse=True, ref=None, sram=None):
        rom = rom or os.path.join(BUILD, 'ihor.bin'); self.L = L = C.CDLL(CORE); self.pad = 0; self.m = [0, 0, 0]; self.frames = 0; self.pic = None; self.fmt = 0; self.snd = None; self.seen = {}
        self.sym = ref.sym if ref else MD.__new__(MD).__dict__.get('sym', {}); self.sram0 = sram
        self.cb = [ENV(self.env), VID(self.video), SMP(lambda l, r: None), BAT(self.batch), POLL(lambda: None), INP(self.inp)]
        L.retro_get_memory_data.restype = C.c_void_p; L.retro_get_memory_size.restype = C.c_size_t; L.retro_load_game.restype = C.c_bool
        L.retro_set_environment(self.cb[0]); L.retro_init(); L.retro_set_video_refresh(self.cb[1]); L.retro_set_audio_sample(self.cb[2]); L.retro_set_audio_sample_batch(self.cb[3]); L.retro_set_input_poll(self.cb[4]); L.retro_set_input_state(self.cb[5])
        d = open(rom, 'rb').read(); self.rom = d; self.buf = C.create_string_buffer(d, len(d)); g = Info(rom.encode(), C.cast(self.buf, C.c_void_p), len(d), None); assert L.retro_load_game(C.byref(g)), 'ядро не приняло ПЗУ'
        L.retro_set_controller_port_device(0, 0x201); L.retro_set_controller_port_device(1, 2 if mouse else 0x101)
        self.ram = np.ctypeslib.as_array(C.cast(L.retro_get_memory_data(2), C.POINTER(C.c_uint16)), (0x8000,))
        p, n = L.retro_get_memory_data(0), L.retro_get_memory_size(0); self.sram = np.ctypeslib.as_array(C.cast(p, C.POINTER(C.c_uint8)), (0x10000,)) if p else None
        if sram is not None: self.sram[:len(sram)] = np.frombuffer(sram, np.uint8)
    def env(self, cmd, data):
        cmd &= 0xFFFF
        if cmd == 10: self.fmt = C.cast(data, C.POINTER(C.c_int))[0]; return True
        if cmd in (9, 31): C.cast(data, C.POINTER(C.c_char_p))[0] = b'/nonexistent'; return True
        if cmd == 15:
            v = C.cast(data, C.POINTER(Var))[0]; k = v.key
            if k in OPT: C.cast(data, C.POINTER(Var))[0].value = OPT[k]; self.seen[k] = OPT[k]; return True
            return False
        if cmd == 17: C.cast(data, C.POINTER(C.c_bool))[0] = False; return True
        return False
    def video(self, data, w, h, pitch):
        if data: self.pic = np.frombuffer(C.string_at(data, pitch * h), np.uint16).reshape(h, pitch // 2)[:, :w].copy()
    def batch(self, p, n):
        if self.snd is not None: self.snd.append(np.ctypeslib.as_array(p, (n * 2,)).copy())
        return n
    def inp(self, port, dev, idx, i):
        if port == 0 and (dev & 255) == 1:
            if i == 256: return sum(1 << k for k, v in PAD.items() if self.pad & v)
            return 1 if PAD.get(i, 0) & self.pad else 0
        if port == 1 and (dev & 255) == 2:
            if i == 0: return self.m[0]
            if i == 1: return self.m[1]
            return 1 if (i == 2 and self.m[2] & 1) or (i == 3 and self.m[2] & 2) or (i == 6 and self.m[2] & 4) else 0
        return 0
    def frame(self, n=1, pad=0, mouse=None):
        for _ in range(n): self.pad = pad; self.m = list(mouse) if mouse else [0, 0, 0]; self.L.retro_run(); self.frames += 1
    def tap(self, b, hold=3, gap=4): self.frame(hold, b); self.frame(gap, 0)
    def lv(self):
        """кадр в уровнях яркости 0..15 на канал (у VDP их 15: с тенью и подсветкой)"""
        a = self.pic; return np.stack([a >> 12, (a >> 7) & 15, (a >> 1) & 15], -1).astype(np.int16)
    def fb(self):
        a = self.pic; return np.stack([(a >> 11) * 255 // 31, ((a >> 5) & 63) * 255 // 63, (a & 31) * 255 // 31], -1).astype(np.uint8)
    def mem(self, s, off, n): a = ((self.sym[s] if isinstance(s, str) else s) + off) & 0xFFFF; return self.ram[a >> 1:(a + n + 1) >> 1].astype('>u2').tobytes()
    def r16(self, s, off=0): return int(self.ram[(((self.sym[s] if isinstance(s, str) else s) + off) & 0xFFFF) >> 1])
    def r8(self, s, off=0): a = (self.sym[s] if isinstance(s, str) else s) + off; v = int(self.ram[(a & 0xFFFF) >> 1]); return v & 255 if a & 1 else v >> 8
    def r32(self, s, off=0): return (self.r16(s, off) << 16) | self.r16(s, off + 2)
    def w16(self, s, v, off=0): self.ram[(((self.sym[s] if isinstance(s, str) else s) + off) & 0xFFFF) >> 1] = v & 0xFFFF

LV = None
def levels(m):
    """кадр нашего эмулятора в тех же уровнях"""
    global LV
    if LV is None:
        import re
        t = open(os.path.join(os.path.dirname(BUILD.rstrip('/')) if not os.path.exists(os.path.join(BUILD, '../emu')) else os.path.join(BUILD, '..'), 'emu/vdp.inc')).read(); v = [int(x) for x in re.search(r'vdp_lv\[\d*\]\s*=\s*\{([^}]*)\}', t).group(1).split(',') if x.strip()]; LV = np.full(256, -1, np.int16)
        for i, x in enumerate(v): LV[x] = i
    return LV[m.fb()]
