| boot.s — векторы, заголовок картриджа, старт, прерывания, быстрые процедуры на ассемблере 68000.
    .section .vectors,"ax"
    .globl _vectors
_vectors:
    .long 0x01000000, _start
    .long exc_bus, exc_addr, exc_ill, exc_div, exc_chk, exc_trapv, exc_priv, exc_trace, exc_linea, exc_linef
    .rept 12
    .long exc_other
    .endr
    .long exc_other          | 24: ложное прерывание
    .long exc_other, exc_ext | 25, 26
    .long exc_other
    .long _hint              | 28: HBlank
    .long exc_other
    .long _vint              | 30: VBlank
    .long exc_other
    .rept 32
    .long exc_other
    .endr
    .ascii "SEGA MEGA DRIVE "
    .ascii "(C)KOTL 2026.DEC"
    .ascii "IKHOR - PEREDEL MIRA                            "
    .ascii "IKHOR - THE REDIVISION OF THE WORLD             "
    .ascii "GM 16160001-00"
    .word 0                  | контрольная сумма (ставит сборка)
    .ascii "J6M             "
    .long 0x00000000
    .globl _rom_end_hdr
_rom_end_hdr:
    .long 0x003FFFFF
    .long 0x00FF0000, 0x00FFFFFF
    .ascii "RA"
    .word 0xF820
    .long 0x00200001, 0x00203FFF
    .ascii "            "
    .ascii "                                        "
    .ascii "JUE             "

    .text
    .globl _start
_start:
    move.w  #0x2700,%sr
    move.b  0xA10001,%d0
    andi.b  #15,%d0
    beq.s   1f
    move.l  #0x53454741,0xA14000    | "SEGA": разблокировка VDP на консолях с TMSS
1:  tst.w   0xC00004
    lea     0xFF0000,%a0            | очистка всей рабочей памяти
    moveq   #0,%d0
    move.w  #0x3FFF,%d1
2:  move.l  %d0,(%a0)+
    dbra    %d1,2b
    lea     __data_load,%a0         | .data из ROM в RAM
    lea     __data_start,%a1
    move.w  #__data_words,%d1
    beq.s   4f
    subq.w  #1,%d1
3:  move.w  (%a0)+,(%a1)+
    dbra    %d1,3b
4:  jsr     main
5:  bra.s   5b

    .globl _vint
_vint:
    movem.l %d0-%d1/%a0-%a1,-(%sp)
    jsr     vint_c
    movem.l (%sp)+,%d0-%d1/%a0-%a1
    rte

| HInt: одна работа — сменить палитру под нижнюю панель. Приходит в конце строки 158; до начала показа 159-й около 120 тактов,
| поэтому экран гаснет первым делом, до сохранения регистров. Пока строка тёмная, DMA переписывает 64 цвета; в её конце экран зажигается.
_hint:
    tst.b   hint_go
    beq.s   2f
    move.w  #0x8134,0xC00004        | строка гаснет: её начало уже идёт к лучу, поэтому это первым делом
    clr.b   hint_go                 | счётчик строк сработает и ниже — там делать нечего
    move.l  %a0,-(%sp)
    lea     0xC00004,%a0
    move.l  #0x94009340,(%a0)
    move.l  split_cmd,(%a0)         | адрес палитры: регистры 21 и 22
    move.w  split_cmd+4,(%a0)       | и 23
    move.l  split_cmd+6,(%a0)       | пуск: команда берётся из RAM, как требует документация SEGA
1:  btst    #2,1(%a0)
    beq.s   1b
    move.w  #0x8174,(%a0)
    move.l  (%sp)+,%a0
2:  rte
exc_ext:
    rte

    .macro  EXC name,num
\name:
    move.w  #0x2700,%sr
    move.l  #\num,-(%sp)
    bra     exc_common
    .endm
    EXC exc_bus,2
    EXC exc_addr,3
    EXC exc_ill,4
    EXC exc_div,5
    EXC exc_chk,6
    EXC exc_trapv,7
    EXC exc_priv,8
    EXC exc_trace,9
    EXC exc_linea,10
    EXC exc_linef,11
    EXC exc_other,99
exc_common:
    move.l  %sp,%a0
    move.l  %a0,-(%sp)
    jsr     crash_c
6:  bra.s   6b

| ---- 32-битная арифметика (свой вариант: libgcc дистрибутива собран под 68020) ----
    .globl __mulsi3
__mulsi3:
    move.w  4(%sp),%d0
    mulu.w  10(%sp),%d0
    move.w  6(%sp),%d1
    mulu.w  8(%sp),%d1
    add.w   %d1,%d0
    swap    %d0
    clr.w   %d0
    move.w  6(%sp),%d1
    mulu.w  10(%sp),%d1
    add.l   %d1,%d0
    rts

    .globl __udivsi3
__udivsi3:
    move.l  %d2,-(%sp)
    move.l  12(%sp),%d1
    move.l  8(%sp),%d0
    cmpi.l  #0x10000,%d1
    jcc     3f
    move.l  %d0,%d2             | делитель 16 бит: два шага divu
    clr.w   %d2
    swap    %d2
    divu.w  %d1,%d2
    move.w  %d2,%d0
    swap    %d0
    move.w  10(%sp),%d2
    divu.w  %d1,%d2
    move.w  %d2,%d0
    jra     6f
3:  move.l  %d1,%d2
4:  lsr.l   #1,%d1
    lsr.l   #1,%d0
    cmpi.l  #0x10000,%d1
    jcc     4b
    divu.w  %d1,%d0
    andi.l  #0xffff,%d0
    move.l  %d2,%d1
    mulu.w  %d0,%d1
    swap    %d2
    mulu.w  %d0,%d2
    swap    %d2
    tst.w   %d2
    jne     5f
    add.l   %d2,%d1
    jcs     5f
    cmp.l   8(%sp),%d1
    jls     6f
5:  subq.l  #1,%d0
6:  move.l  (%sp)+,%d2
    rts

    .globl __divsi3
__divsi3:
    move.l  %d2,-(%sp)
    moveq   #1,%d2
    move.l  12(%sp),%d1
    jpl     1f
    neg.l   %d1
    neg.b   %d2
1:  move.l  8(%sp),%d0
    jpl     2f
    neg.l   %d0
    neg.b   %d2
2:  move.l  %d1,-(%sp)
    move.l  %d0,-(%sp)
    jbsr    __udivsi3
    addq.l  #8,%sp
    tst.b   %d2
    jpl     3f
    neg.l   %d0
3:  move.l  (%sp)+,%d2
    rts

    .globl __umodsi3
__umodsi3:
    move.l  8(%sp),%d1
    move.l  4(%sp),%d0
    move.l  %d1,-(%sp)
    move.l  %d0,-(%sp)
    jbsr    __udivsi3
    addq.l  #8,%sp
    move.l  8(%sp),%d1
    move.l  %d1,-(%sp)
    move.l  %d0,-(%sp)
    jbsr    __mulsi3
    addq.l  #8,%sp
    move.l  4(%sp),%d1
    sub.l   %d0,%d1
    move.l  %d1,%d0
    rts

    .globl __modsi3
__modsi3:
    move.l  8(%sp),%d1
    move.l  4(%sp),%d0
    move.l  %d1,-(%sp)
    move.l  %d0,-(%sp)
    jbsr    __divsi3
    addq.l  #8,%sp
    move.l  8(%sp),%d1
    move.l  %d1,-(%sp)
    move.l  %d0,-(%sp)
    jbsr    __mulsi3
    addq.l  #8,%sp
    move.l  4(%sp),%d1
    sub.l   %d0,%d1
    move.l  %d1,%d0
    rts

| void *memset(void *d, int c, size_t n);  void *memcpy(void *d, const void *s, size_t n);
    .globl memset
memset:
    move.l  4(%sp),%a0
    move.l  8(%sp),%d0
    move.l  12(%sp),%d1         | n < 64 КБ
    cmpi.w  #16,%d1
    bcs.s   6f                  | мелочь — байтами
    move.l  %d2,-(%sp)
    move.b  %d0,%d2
    lsl.w   #8,%d0
    move.b  %d2,%d0
    move.w  %d0,%d2
    swap    %d0
    move.w  %d2,%d0
    move.w  %a0,%d2
    lsr.w   #1,%d2
    bcc.s   1f                  | адрес чётный
    move.b  %d0,(%a0)+
    subq.w  #1,%d1
1:  move.w  %d1,%d2
    lsr.w   #5,%d2
    beq.s   3f
    subq.w  #1,%d2
2:  .rept 8
    move.l  %d0,(%a0)+
    .endr
    dbra    %d2,2b
3:  move.w  %d1,%d2
    lsr.w   #2,%d2
    andi.w  #7,%d2
    beq.s   5f
    subq.w  #1,%d2
4:  move.l  %d0,(%a0)+
    dbra    %d2,4b
5:  move.l  (%sp)+,%d2
    andi.w  #3,%d1
6:  tst.w   %d1
    beq.s   8f
    subq.w  #1,%d1
7:  move.b  %d0,(%a0)+
    dbra    %d1,7b
8:  move.l  4(%sp),%d0
    move.l  %d0,%a0
    rts
    .globl memcpy
memcpy:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.l  12(%sp),%d1
    move.l  %a0,%d0
    or.l    8(%sp),%d0
    btst    #0,%d0
    bne.s   5f
    move.l  %d1,%d0             | чётные адреса: по 4 байта
    lsr.l   #2,%d0
    beq.s   4f
    subq.l  #1,%d0
3:  move.l  (%a1)+,(%a0)+
    dbra    %d0,3b
4:  andi.w  #3,%d1
5:  tst.w   %d1
    beq.s   7f
    subq.w  #1,%d1
6:  move.b  (%a1)+,(%a0)+
    dbra    %d1,6b
7:  move.l  4(%sp),%d0
    move.l  %d0,%a0
    rts

| void copy_words(u16 *d, const u16 *s, u16 nwords) — быстрая копия словами
    .globl copy_words
copy_words:
    move.l  4(%sp),%a0
    move.l  8(%sp),%a1
    move.w  14(%sp),%d0
    move.w  %d0,%d1
    lsr.w   #3,%d1
    beq.s   2f
    subq.w  #1,%d1
1:  move.l  (%a1)+,(%a0)+
    move.l  (%a1)+,(%a0)+
    move.l  (%a1)+,(%a0)+
    move.l  (%a1)+,(%a0)+
    dbra    %d1,1b
2:  andi.w  #7,%d0
    beq.s   4f
    subq.w  #1,%d0
3:  move.w  (%a1)+,(%a0)+
    dbra    %d0,3b
4:  rts

| void fill_words(u16 *d, u16 v, u16 nwords)
    .globl fill_words
fill_words:
    move.l  4(%sp),%a0
    move.w  10(%sp),%d0
    move.w  %d0,%d1
    swap    %d0
    move.w  %d1,%d0
    move.w  14(%sp),%d1
    lsr.w   #1,%d1
    bcc.s   1f
    move.w  %d0,(%a0)+
1:  tst.w   %d1
    beq.s   3f
    subq.w  #1,%d1
2:  move.l  %d0,(%a0)+
    dbra    %d1,2b
3:  rts

| void vwf_paint(u32 *o, const u8 *q, u16 stride, u16 n, const u32 *c, const u32 *expand) — n тайлов текста подряд:
| буква поверх тени, тень — тот же рисунок, сдвинутый на точку вправо и вниз. c: фон, фон^буква, фон^тень
    .globl vwf_paint
vwf_paint:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l  40(%sp),%a0
    move.l  44(%sp),%a4
    move.w  50(%sp),%a3
    move.w  54(%sp),%d7
    move.l  56(%sp),%a1
    movem.l (%a1),%d3-%d5
    move.l  60(%sp),%a2
    subq.w  #1,%d7
1:  swap    %d7                 | старшее слово — тайлы, младшее — строки
    move.w  #7,%d7
    move.l  %a4,%a1
    suba.w  %a3,%a1
    move.b  -1(%a1),%d6
    lsr.b   #1,%d6
    move.b  (%a1),%d6
    roxr.b  #1,%d6              | строка над тайлом, сдвинутая вправо
    adda.w  %a3,%a1
2:  moveq   #0,%d0
    move.b  (%a1),%d0
    moveq   #0,%d1
    move.b  %d6,%d1
    move.b  -1(%a1),%d6
    lsr.b   #1,%d6
    move.b  %d0,%d6
    roxr.b  #1,%d6
    move.l  %d3,%d2
    tst.b   %d0
    beq.s   3f
    not.b   %d0                 | тень видна там, где нет буквы
    and.b   %d0,%d1
    not.b   %d0
    add.w   %d0,%d0
    add.w   %d0,%d0
    move.l  (%a2,%d0.w),%d0
    and.l   %d4,%d0
    eor.l   %d0,%d2
3:  tst.b   %d1
    beq.s   4f
    add.w   %d1,%d1
    add.w   %d1,%d1
    move.l  (%a2,%d1.w),%d1
    and.l   %d5,%d1
    eor.l   %d1,%d2
4:  move.l  %d2,(%a0)+
    adda.w  %a3,%a1
    dbra    %d7,2b
    addq.l  #1,%a4
    swap    %d7
    dbra    %d7,1b
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts

| void lz_unpack(const u16 *src, u16 *dst) — LZ по словам: управляющее слово 16 бит,
| 0 — слово как есть, 1 — ссылка (смещение-1 в 11 битах << 5 | длина-2 в 5 битах). 0xFFFF — конец.
    .globl lz_unpack
lz_unpack:
    movem.l %d2-%d5/%a2,-(%sp)
    move.l  24(%sp),%a0
    move.l  28(%sp),%a1
1:  move.w  (%a0)+,%d0
    moveq   #15,%d1
2:  add.w   %d0,%d0
    bcs.s   3f
    move.w  (%a0)+,(%a1)+
    dbra    %d1,2b
    bra.s   1b
3:  move.w  (%a0)+,%d2
    cmpi.w  #0xFFFF,%d2
    beq.s   5f
    move.w  %d2,%d3
    andi.w  #31,%d3
    addq.w  #1,%d3
    lsr.w   #5,%d2
    addq.w  #1,%d2
    add.w   %d2,%d2
    move.l  %a1,%a2
    suba.w  %d2,%a2
4:  move.w  (%a2)+,(%a1)+
    dbra    %d3,4b
    dbra    %d1,2b
    bra.s   1b
5:  movem.l (%sp)+,%d2-%d5/%a2
    rts

| void dma_flush(const DmaJob *j, u16 n) — готовые задания прямо в порт VDP; последнее слово команды идёт из RAM, как требует Sega
    .globl dma_flush
dma_flush:
    move.l  4(%sp),%a0
    move.w  10(%sp),%d0
    beq.s   2f
    subq.w  #1,%d0
    lea     0xC00004,%a1
1:  move.l  (%a0)+,(%a1)
    move.l  (%a0)+,(%a1)
    move.l  (%a0)+,(%a1)
    move.w  (%a0)+,(%a1)
    move.w  (%a0)+,(%a1)
    dbra    %d0,1b
2:  rts

| ожидание VBlank — отдельная процедура, чтобы профилировщик видел свободное время
    .globl idle_wait
idle_wait:
    move.l  4(%sp),%a0
1:  tst.b   (%a0)
    bne.s   1b
    rts
