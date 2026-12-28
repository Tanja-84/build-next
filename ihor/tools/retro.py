"""retro.py — прогон ROM на стороннем эмуляторе (Genesis Plus GX, интерфейс libretro) для перекрёстной проверки."""
import ctypes as C, numpy as np, os, wave
from PIL import Image
CORE = '/usr/lib/x86_64-linux-gnu/libretro/genesis_plus_gx_libretro.so'
class GI(C.Structure): _fields_ = [('path', C.c_char_p), ('data', C.c_void_p), ('size', C.c_size_t), ('meta', C.c_char_p)]
class VAR(C.Structure): _fields_ = [('key', C.c_char_p), ('value', C.c_char_p)]
class Retro:
    def __init__(self, rom, opts=None):
        self.L = L = C.CDLL(CORE); self.fmt = 1; self.pad = 0; self.img = None; self.audio = []; self.opts = opts or {}
        self.mouse = None
        ENV = C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p); VID = C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)
        AUD = C.CFUNCTYPE(None, C.c_int16, C.c_int16); AUB = C.CFUNCTYPE(C.c_size_t, C.POINTER(C.c_int16), C.c_size_t)
        POL = C.CFUNCTYPE(None); INP = C.CFUNCTYPE(C.c_int16, C.c_uint, C.c_uint, C.c_uint, C.c_uint)
        self._keep = []
        def env(cmd, data):
            cmd &= 0xFFFF
            if cmd == 10: self.fmt = C.cast(data, C.POINTER(C.c_int))[0]; return True
            if cmd in (9, 31): C.cast(data, C.POINTER(C.c_char_p))[0] = b'/tmp'; return True
            if cmd == 15:
                v = C.cast(data, C.POINTER(VAR))[0]
                if v.key in self.opts:
                    b = self.opts[v.key]; self._keep.append(b); C.cast(data, C.POINTER(VAR))[0].value = b; return True
                return False
            if cmd == 17: C.cast(data, C.POINTER(C.c_bool))[0] = False; return True
            return False
        def vid(data, w, h, pitch):
            if not data: return
            b = C.string_at(data, pitch * h)
            if self.fmt == 1:
                a = np.frombuffer(b, np.uint32).reshape(h, pitch // 4)[:, :w]; self.img = np.stack([(a >> 16) & 255, (a >> 8) & 255, a & 255], -1).astype(np.uint8)
            else:
                a = np.frombuffer(b, np.uint16).reshape(h, pitch // 2)[:, :w]; r, g, bb = (a >> 11) & 31, (a >> 5) & 63, a & 31
                self.img = np.stack([r << 3 | r >> 2, g << 2 | g >> 4, bb << 3 | bb >> 2], -1).astype(np.uint8)
        def aud(l, r): self.audio.append(np.array([l, r], np.int16))
        def aub(p, n): self.audio.append(np.ctypeslib.as_array(p, (n * 2,)).copy()); return n
        # RetroPad: B=0 Y=1 SEL=2 START=3 UP=4 DOWN=5 LEFT=6 RIGHT=7 A=8 X=9 L=10 R=11 → MD: Y=A B=B A=C L=X X=Y R=Z
        mp = {4: 1, 5: 2, 6: 4, 7: 8, 0: 16, 8: 32, 1: 64, 3: 128, 11: 256, 9: 512, 10: 1024, 2: 2048}
        def inp(port, dev, idx, i):
            if dev & 0xFF == 1 and port == 0: return 1 if self.pad & mp.get(i, 0) else 0
            return 0
        self.cb = [ENV(env), VID(vid), AUD(aud), AUB(aub), POL(lambda: None), INP(inp)]
        L.retro_set_environment(self.cb[0]); L.retro_set_video_refresh(self.cb[1]); L.retro_set_audio_sample(self.cb[2]); L.retro_set_audio_sample_batch(self.cb[3])
        L.retro_set_input_poll(self.cb[4]); L.retro_set_input_state(self.cb[5]); L.retro_init()
        self.data = open(rom, 'rb').read(); g = GI(rom.encode(), C.cast(C.c_char_p(self.data), C.c_void_p), len(self.data), None)
        L.retro_load_game.restype = C.c_bool; assert L.retro_load_game(C.byref(g))
        L.retro_get_memory_data.restype = C.c_void_p; L.retro_get_memory_size.restype = C.c_size_t
    def frame(self, n=1, pad=0):
        self.pad = pad
        for _ in range(n): self.L.retro_run()
    def shot(self, path, scale=2): Image.fromarray(self.img).resize((self.img.shape[1] * scale, self.img.shape[0] * scale), Image.NEAREST).save(path)
    def wav(self, path):
        a = np.concatenate(self.audio); w = wave.open(path, 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(a.tobytes()); w.close(); return a.reshape(-1, 2)
    def ram(self):
        """рабочая память консоли как слова (порядок байт в слове — машинный)"""
        n = self.L.retro_get_memory_size(2); p = self.L.retro_get_memory_data(2); return np.ctypeslib.as_array(C.cast(p, C.POINTER(C.c_uint16)), (n // 2,))
    def w16(self, addr, v): self.ram()[(addr & 0xFFFF) >> 1] = v & 0xFFFF
    def r16(self, addr): return int(self.ram()[(addr & 0xFFFF) >> 1])
