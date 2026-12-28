"""blast.py — та же прошивка в BlastEm (третий, независимый эмулятор) на виртуальном экране.
blast.py ВЫХОД ЭКРАН АРГ СЕК[,СЕК…] [клавиша:сек …] — снимки собственной командой эмулятора: ВЫХОД_0.png, ВЫХОД_1.png…
Клавиши BlastEm: стрелки Up Down Left Right, a s d — A B C, q w e — X Y Z, f — Mode, Return — Start."""
import ctypes as C, glob, os, shutil, subprocess, sys, tempfile, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from mdpy import BUILD, MD
def boot_rom(b, a, path):
    """копия прошивки, где отладочный вход зашит: move.w dbg_boot,Dn → move.w #b,Dn; nop"""
    D = bytearray(open(os.path.join(BUILD, 'ihor.bin'), 'rb').read()); sym = MD().sym; k = 0
    for name, v in (('dbg_boot', b), ('dbg_arg', a)):
        ad = (sym[name] & 0xFFFFFF).to_bytes(4, 'big'); i = 0
        while b and (i := D.find(ad, i, 0x80000)) >= 0:
            op = D[i - 2] << 8 | D[i - 1]
            if op & 0xF1FF == 0x3039: D[i - 2:i + 4] = (op & 0xFFC0 | 0x3C).to_bytes(2, 'big') + v.to_bytes(2, 'big') + b'\x4e\x71'; k += 1
            i += 1
    assert not b or k >= 2; open(path, 'wb').write(D)
class Keys:
    def __init__(self, disp):
        self.X = X = C.CDLL('libX11.so.6'); self.T = C.CDLL('libXtst.so.6'); X.XOpenDisplay.restype = C.c_void_p; X.XStringToKeysym.restype = C.c_ulong
        for _ in range(50):
            self.d = X.XOpenDisplay(disp.encode())
            if self.d: break
            time.sleep(0.1)
    def ev(self, k, on): c = self.X.XKeysymToKeycode(C.c_void_p(self.d), C.c_ulong(self.X.XStringToKeysym(k.encode()))); self.T.XTestFakeKeyEvent(C.c_void_p(self.d), c, on, C.c_ulong(0)); self.X.XFlush(C.c_void_p(self.d))
    def click(self, x, y):
        d = C.c_void_p(self.d); self.T.XTestFakeMotionEvent(d, -1, x, y, C.c_ulong(0)); self.X.XFlush(d); time.sleep(0.1)
        for on in (1, 0): self.T.XTestFakeButtonEvent(d, 1, on, C.c_ulong(0)); self.X.XFlush(d); time.sleep(0.1)
    def tap(self, k, t=0.08): self.ev(k, 1); time.sleep(t); self.ev(k, 0)
def shoot(out, b, a, secs, keys, tries=4):
    home = tempfile.mkdtemp(); os.makedirs(home + '/.config/blastem'); c = open('/etc/blastem/default.cfg').read().replace('vsync off', 'vsync on'); open(home + '/.config/blastem/blastem.cfg', 'w').write(c)
    rom = home + '/ihor.bin'; boot_rom(b, a, rom); disp = ':%d' % (100 + os.getpid() % 400); env = dict(os.environ, HOME=home, DISPLAY=disp, SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
    xv = subprocess.Popen(['Xvfb', disp, '-screen', '0', '700x520x24', '-nolisten', 'tcp'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); kb = Keys(disp)
    bl = subprocess.Popen(['/usr/games/blastem', rom, '640', '480'], env=env, stdout=open(home + '/log', 'w'), stderr=subprocess.STDOUT); t0 = time.time(); ev = sorted([(t, 'p', i) for i, t in enumerate(secs)] + [(float(k.split(':')[1]), k.split(':')[0], -1) for k in keys]); n = 0; res = []
    time.sleep(1.5); kb.click(350, 234); time.sleep(0.8); t0 = time.time() - 0.5      # окно с жалобой на vsync у виртуального экрана
    try:
        for t, k, i in ev:
            time.sleep(max(0, t0 + t - time.time()))
            if bl.poll() is not None: break
            old = set(glob.glob(home + '/blastem_*.png')); kb.tap(k)
            if i >= 0:
                for _ in range(30):
                    new = set(glob.glob(home + '/blastem_*.png')) - old
                    if new: break
                    time.sleep(0.1)
                if new: time.sleep(0.2); f = '%s_%d.png' % (out, i); shutil.copy(new.pop(), f); res.append(f)
                else: subprocess.call(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'x11grab', '-video_size', '700x520', '-i', disp, '-frames:v', '1', '%s_%d_screen.png' % (out, i)]); res.append('%s_%d_screen.png' % (out, i))
    finally: bl.kill(); xv.kill(); bl.wait(); xv.wait(); log = open(home + '/log').read(); shutil.rmtree(home, ignore_errors=True)
    if 'stack smashing' in log and tries > 1: return shoot(out, b, a, secs, keys, tries - 1)      # эмулятор сам падает на виртуальном экране примерно раз в четыре запуска, ещё до первой картинки
    if log.strip(): print(log.strip()[:300])
    return res
if __name__ == '__main__': print(shoot(sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 0), [float(x) for x in sys.argv[4].split(',')], sys.argv[5:]))
