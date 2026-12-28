"""mkrom.py — ELF → образ картриджа: дополнение до границы, адрес конца, контрольная сумма."""
import subprocess, struct, sys, os
elf, out = sys.argv[1], sys.argv[2]
subprocess.check_call(['m68k-linux-gnu-objcopy', '-O', 'binary', '--gap-fill', '0xff', elf, out])
d = bytearray(open(out, 'rb').read())
n = 0x20000
while n < len(d):
    n += 0x20000
d += b'\xff' * (n - len(d))
if len(d) > 0x400000:
    sys.exit('ROM больше 4 МБ: %d' % len(d))
d[0x1A4:0x1A8] = struct.pack('>I', len(d) - 1)
cs = sum(struct.unpack('>%dH' % ((len(d) - 0x200) // 2), d[0x200:])) & 0xFFFF
d[0x18E:0x190] = struct.pack('>H', cs)
open(out, 'wb').write(d)
sec = subprocess.check_output(['m68k-linux-gnu-size', '-A', elf]).decode()
sz = {l.split()[0]: int(l.split()[1]) for l in sec.splitlines() if l.startswith('.')}
print('ROM %d КБ (код и данные %d КБ, ресурсы %d КБ), RAM: %d + %d байт' % (len(d) // 1024, sz.get('.text', 0) // 1024, sz.get('.assets', 0) // 1024, sz.get('.data', 0), sz.get('.bss', 0)))
