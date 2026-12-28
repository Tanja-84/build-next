| timing.s — проверочная прошивка: сколько времени занимают команды 68000, память и порты VDP.
| Каждый опыт стартует с начала гашения, крутит тело N раз и считает опросы до следующего гашения.
| Итог в RAM с 0xFF0100: кадров прошло (слово), опросов осталось (слово). Больше опросов — быстрее машина.
    .text
    .long 0x00FFFE00, start
    .rept 28
    .long bad
    .endr
    .long vint                       | 30: VBlank
    .rept 33
    .long bad
    .endr
    .ascii "SEGA MEGA DRIVE "
    .ascii "(C)KOTL 2026.DEC"
    .ascii "TIMING                                          "
    .ascii "TIMING                                          "
    .ascii "GM 00000001-00"
    .word 0
    .ascii "J               "
    .long 0, 0x0007FFFF, 0x00FF0000, 0x00FFFFFF
    .space 12
    .space 52
    .ascii "JUE             "
bad: bra.s bad
vint:
    addq.w  #1,0xFF0002
    rte
start:
    move.w  #0x2700,%sr
    move.b  0xA10001,%d0
    andi.b  #15,%d0
    beq.s   1f
    move.l  #0x53454741,0xA14000
1:  lea     0xFF0000,%a0
    move.w  #0x3EFF,%d1
2:  clr.l   (%a0)+
    dbra    %d1,2b
    lea     0xC00004,%a5
    lea     0xC00000,%a4
    tst.w   (%a5)
    move.w  #0x8004,(%a5)
    move.w  #0x8164,(%a5)            | экран включён, VInt есть
    move.w  #0x8230,(%a5)
    move.w  #0x8407,(%a5)
    move.w  #0x857A,(%a5)
    move.w  #0x8AFF,(%a5)
    move.w  #0x8B00,(%a5)
    move.w  #0x8C81,(%a5)
    move.w  #0x8D3C,(%a5)
    move.w  #0x8F02,(%a5)
    move.w  #0x9001,(%a5)
    move.w  #0x0100,0xA11100         | Z80 стоит: шину никто не делит
    move.w  #0x0100,0xA11200
    lea     0xFF0100,%a3
    move.w  #0x2000,%sr
    .macro  REGS
    lea     0xFF4000,%a0
    lea     0xFF8000,%a1
    move.l  #0x00012345,%d0
    move.w  #0x0077,%d1
    moveq   #3,%d2
    .endm
| здесь сборщик (timing.py) вставляет опыты: bsr sync, цикл, bsr stop
@ОПЫТЫ@
    move.w  #0xF0F0,0xFF0004
9:  bra.s   9b
ret: rts
| Z80 рядом: d0 = 1 — читает ПЗУ через окно, 2 — пишет в YM2612
zrun:
    move.w  #0x0100,0xA11200
    move.w  #0x0100,0xA11100
1:  btst    #0,0xA11100
    bne.s   1b
    lea     zp1,%a2
    cmpi.w  #1,%d0
    beq.s   2f
    lea     zp2,%a2
2:  lea     0xA00000,%a0
    moveq   #31,%d1
3:  move.b  (%a2)+,(%a0)+
    dbra    %d1,3b
    move.w  #0,0xA11200
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    move.w  #0x0100,0xA11200
    move.w  #0,0xA11100
    rts
zstop:
    move.w  #0x0100,0xA11100
4:  btst    #0,0xA11100
    bne.s   4b
    rts
zp1: .byte 0x3A,0x00,0x80, 0x3A,0x01,0x80, 0x06,0x10, 0x10,0xFE, 0x18,0xF4       | ld a,(8000h) дважды; ld b,16; djnz $; jr
    .space 20
zp2: .byte 0x3E,0x2A,0x32,0x00,0x40, 0x3E,0x80,0x32,0x01,0x40, 0x06,0x10, 0x10,0xFE, 0x18,0xF0
    .space 16
sync:
    REGS
    move.l  #0x40000000,(%a5)
    clr.w   0xFF0002
1:  tst.w   0xFF0002
    beq.s   1b
    clr.w   0xFF0002
    rts
stop:
    move.w  0xFF0002,%d3
    moveq   #0,%d6
1:  addq.w  #1,%d6
    cmp.w   0xFF0002,%d3
    beq.s   1b
    move.w  %d3,(%a3)+
    move.w  %d6,(%a3)+
    rts
