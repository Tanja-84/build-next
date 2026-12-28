"""timing.py — скорость команд 68000 в нашем эмуляторе и в чужом: одна проверочная прошивка (timing.s) в обоих.
timing.py [-p] [-z] — таблица «тактов на команду»; -p печатает путь собранного ПЗУ (для третьего эмулятора);
без -z выключено ожидание 68000, пока Z80 читает ПЗУ: на приставке оно есть, а в этой версии чужого — нет."""
import os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..'))
from xemu import *
T = [(4000, 16, 'nop'), (1000, 16, 'move.w 0xFF4000,%d0'), (1000, 16, 'move.w 0x4000,%d0'), (1000, 16, 'move.l (%a0),(%a1)'), (1000, 16, 'mulu.w %d1,%d0'), (1000, 16, 'muls.w %d1,%d0'), (1000, 8, 'moveq #77,%d0; divu.w %d1,%d0'),
     (1000, 8, 'move.l #0x12345,%d0; divu.w %d1,%d0'), (1000, 8, 'move.l #0x12345,%d0; divs.w %d1,%d0'), (1000, 16, 'lsl.l #8,%d3'), (1000, 16, 'lsr.w %d2,%d3'), (1000, 8, 'movem.l %d0-%d7/%a0-%a5,-(%sp); lea 56(%sp),%sp'), (1000, 8, 'movem.l (%a0),%d0-%d3/%a2'),
     (1000, 8, 'bsr ret'), (1000, 8, 'jsr ret'), (1000, 16, 'add.l %d0,4(%a0)'), (1000, 16, 'move.w 4(%a0,%d2.w),%d3'), (1000, 16, 'cmpi.w #77,%d3'), (1000, 8, 'tst.w %d2; bne.s .+4; nop'), (1000, 8, 'tst.w %d2; beq.s .+4; nop'), (1000, 16, 'btst #3,%d0'), (1000, 16, 'adda.w %d2,%a2'),
     (1000, 16, 'move.b %d0,(%a1)'), (1000, 16, 'clr.w (%a1)'), (1000, 16, 'ext.l %d3'), (1000, 16, 'move.w (%a5),%d3'), (200, 16, 'move.w %d3,(%a4)'), (1000, 8, 'exg %d3,%d4; swap %d3; not.l %d3; neg.w %d4'), (1000, 8, 'link %a6,#-8; unlk %a6'), (1000, 8, 'cmpm.l (%a0)+,(%a1)+; subq.l #4,%a0; subq.l #4,%a1'), (1000, 8, 'st (%a1); sne %d3; tas %d4')]
# вторая часть: шина. z — программа Z80 крутится рядом: 1 — читает ПЗУ через окно, 2 — пишет в YM2612
B = [(300, 16, 'move.w %d3,(%a4)', 0), (300, 16, 'move.l %d3,(%a4)', 0), (100, 1, 'move.l #0x94009340,(%a5); move.l #0x95009640,(%a5); move.w #0x9700,(%a5); move.l #0x40000080,(%a5)', 0), (100, 1, 'move.l #0x94009340,(%a5); move.l #0x95009640,(%a5); move.w #0x977F,(%a5); move.l #0xC0000080,(%a5)', 0), (40, 1, 'move.l #0x94049300,(%a5); move.l #0x95009640,(%a5); move.w #0x9700,(%a5); move.l #0x40000080,(%a5)', 0),
     (4000, 16, 'nop', 1), (4000, 16, 'nop', 2), (1000, 16, 'move.w 0x4000,%d0', 1), (1000, 8, 'move.b 0xA10003,%d3', 0), (1000, 8, 'move.b %d0,0xA10003', 0), (300, 8, 'move.w (%a5),%d3; move.w 0xC00008,%d3', 0), (300, 4, 'move.w #0x100,0xA11100; nop; move.w #0,0xA11100', 1),
     (1000, 8, 'move.b %d0,0xA01000', 0), (1000, 8, 'move.b 0xA01000,%d3', 0), (1000, 8, 'move.b 0xA04000,%d3', 0), (500, 8, 'move.b #0x9F,0xC00011', 0), (1000, 8, 'move.w 0xA11100,%d3', 0), (1000, 8, 'move.b 0xFF4001,%d3; move.b %d3,0xFF4003', 0), (300, 4, 'move.w #0x2700,%sr; nop; move.w #0x2000,%sr', 0), (1000, 8, 'move.w %sr,%d3; move.w %d3,%ccr', 0), (300, 8, 'dbra %d4,.+4; nop; dbra %d4,.+4; nop', 0), (300, 8, 'addq.l #1,%d3; subq.w #1,%d4; and.w %d3,%d4; or.l %d3,%d5; eor.w %d3,%d5', 0), (300, 8, 'move.b (%a0)+,%d3; move.b %d3,(%a1)+; subq.l #1,%a0; subq.l #1,%a1', 0), (300, 8, 'roxr.w #1,%d3; asl.w #1,%d3; abcd %d3,%d4; addx.l %d3,%d4; chk %d2,%d2', 0), (300, 8, 'pea 4(%a0); addq.l #4,%sp; lea 4(%a0,%d2.w),%a2; move.l 8(%a0),-(%sp); move.l (%sp)+,%d3', 0), (300, 4, 'jmp .+4; nop; bra.w .+4; nop; bsr.w ret', 0)]
def rom():
    d = tempfile.mkdtemp(); s = open(os.path.join(HERE, 'timing.s'), encoding='utf-8').read(); o = []
    for i, (n, r, b, z) in enumerate(ALL):
        if i == len(T): o.append('    move.w #0x8174,(%a5)\n')
        if z: o.append('    moveq #%d,%%d0\n    bsr zrun\n' % z)
        o.append('    bsr sync\n    move.w #%d,%%d7\nt%d:\n%s    dbra %%d7,t%d\n    bsr stop\n' % (n - 1, i, ''.join('    %s\n' % c.strip() for c in b.split(';')) * r, i))
        if z: o.append('    bsr zstop\n')
    open(d + '/t.s', 'w').write(s.replace('@ОПЫТЫ@', ''.join(o)))
    subprocess.check_call(['m68k-linux-gnu-as', '-m68000', '--register-prefix-optional', '-o', d + '/t.o', d + '/t.s']); subprocess.check_call(['m68k-linux-gnu-ld', '-Ttext=0', '--oformat=binary', '-o', d + '/t.bin', d + '/t.o'])
    b = open(d + '/t.bin', 'rb').read(); b += b'\0' * (0x80000 - len(b)); open(d + '/t.bin', 'wb').write(b); return d + '/t.bin'
ALL = [t + (0,) for t in T] + B
FRAME = 3420 * 262 / 7
def table(e):
    n = 0
    while e.r16(0xFF0004) != 0xF0F0 and n < 1500: e.frame(1); n += 1
    assert n < 1500, 'прошивка не дошла до конца'
    return [(e.r16(0xFF0100 + i * 4), e.r16(0xFF0102 + i * 4)) for i in range(len(ALL))]
if __name__ == '__main__':
    p = rom(); m = MD(rom=p, elf='нет'); g = GX(rom=p, ref=m); m.L.md_dbg_zwait(11 if '-z' in sys.argv else 0); a, b = table(m), table(g)
    if '-p' in sys.argv: print(p)
    for i, (n, r, t, z) in enumerate(ALL):
        f = lambda v: (v[0] * FRAME + FRAME - v[1] * 30) / (n * r)   # один опрос стоит 30 тактов
        print('%-48s свой %7.3f  чужой %7.3f  разница %+.2f %%' % ((t[:40] + ('', ' [Z80+ПЗУ]', ' [Z80+YM]')[z])[:48], f(a[i]), f(b[i]), (f(a[i]) / f(b[i]) - 1) * 100))
