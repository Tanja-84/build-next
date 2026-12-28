| path.s — волна поиска пути. Сетка m_dist: 0 свободно, 80h закрыто, 1..127 — номер волны по кругу.
| Адреса клеток хранятся 16-битными: сетка лежит в FF8000..FFFFFF.
    .text
| u16 bfs_run(BfsQ *q, u16 n) — раскрыть до n клеток; возвращает 0, если волна кончилась
| BfsQ: u16 head, tail (байтовые смещения), дальше кольцо на 1024 слова
    .globl bfs_run
bfs_run:
    movem.l %d2-%d4/%a2-%a3,-(%sp)
    move.l  24(%sp),%a3
    move.w  30(%sp),%d4
    subq.w  #1,%d4
    lea     4(%a3),%a2
    move.w  (%a3),%d2           | голова
    move.w  2(%a3),%d3          | хвост
1:  cmp.w   %d2,%d3
    beq.s   9f
    move.w  (%a2,%d2.w),%a0
    addq.w  #2,%d2
    andi.w  #0x7FE,%d2
    move.b  (%a0),%d0
    addq.b  #1,%d0
    bpl.s   2f
    moveq   #1,%d0
2:  tst.b   -64(%a0)
    bne.s   3f
    move.b  %d0,-64(%a0)
    lea     -64(%a0),%a1
    move.w  %a1,(%a2,%d3.w)
    addq.w  #2,%d3
    andi.w  #0x7FE,%d3
3:  tst.b   64(%a0)
    bne.s   4f
    move.b  %d0,64(%a0)
    lea     64(%a0),%a1
    move.w  %a1,(%a2,%d3.w)
    addq.w  #2,%d3
    andi.w  #0x7FE,%d3
4:  tst.b   -(%a0)
    bne.s   5f
    move.b  %d0,(%a0)
    move.w  %a0,(%a2,%d3.w)
    addq.w  #2,%d3
    andi.w  #0x7FE,%d3
5:  addq.l  #2,%a0
    tst.b   (%a0)
    bne.s   6f
    move.b  %d0,(%a0)
    move.w  %a0,(%a2,%d3.w)
    addq.w  #2,%d3
    andi.w  #0x7FE,%d3
6:  dbra    %d4,1b
    move.w  %d2,(%a3)
    move.w  %d3,2(%a3)
    moveq   #1,%d0
    bra.s   10f
9:  move.w  %d2,(%a3)
    move.w  %d3,2(%a3)
    moveq   #0,%d0
10: movem.l (%sp)+,%d2-%d4/%a2-%a3
    rts

| void grid_init(u32 *dst, const u32 *src, u16 shift, u16 n) — сетка: 80h там, где закрыт бит (80h >> shift); n — по 16 клеток
    .globl grid_init
grid_init:
    movem.l %d2-%d3,-(%sp)
    move.l  12(%sp),%a0
    move.l  16(%sp),%a1
    move.w  22(%sp),%d2
    move.l  #0x80808080,%d3
    move.w  26(%sp),%d1
    subq.w  #1,%d1
    tst.w   %d2
    beq.s   2f
1:  .rept 4
    move.l  (%a1)+,%d0
    lsl.l   %d2,%d0
    and.l   %d3,%d0
    move.l  %d0,(%a0)+
    .endr
    dbra    %d1,1b
    movem.l (%sp)+,%d2-%d3
    rts
2:  movem.l %d4-%d7,-(%sp)          | пехота: сдвиг не нужен, а таких волн — почти все
3:  movem.l (%a1)+,%d4-%d7
    and.l   %d3,%d4
    and.l   %d3,%d5
    and.l   %d3,%d6
    and.l   %d3,%d7
    movem.l %d4-%d7,(%a0)
    lea     16(%a0),%a0
    dbra    %d1,3b
    movem.l (%sp)+,%d4-%d7
    movem.l (%sp)+,%d2-%d3
    rts

| Near *near_scan(Unit *u, Look *q, u16 n, Near *e, s16 x0, s16 y0) — из n бойцов (через одного) выписать тех, кто рядом с экраном; прочих не рисовать.
| Unit: 2 act, 4 x, 6 y, 8 cell, 51 vis. Кого игрок ещё не видел, тех проверяем и вдали: вдруг вышли на свет
    .globl near_scan
near_scan:
    movem.l %d2-%d3/%d5/%a2-%a3,-(%sp)
    move.l  24(%sp),%a0
    move.l  28(%sp),%a1
    move.w  34(%sp),%d5
    move.l  36(%sp),%a2
    move.w  42(%sp),%d2
    move.w  46(%sp),%d3
    lea     big_buf+12288,%a3       | туман
    bra.s   8f
1:  tst.b   2(%a0)
    beq.s   5f
    move.w  4(%a0),%d0
    sub.w   %d2,%d0
    cmpi.w  #521*16,%d0
    bcc.s   4f
    move.w  6(%a0),%d0
    sub.w   %d3,%d0
    cmpi.w  #363*16,%d0
    bcc.s   4f
    move.w  %a0,(%a2)+
    move.w  %a1,(%a2)+
    bra.s   7f
4:  tst.b   51(%a0)
    beq.s   6f
5:  clr.w   (%a1)
7:  lea     128(%a0),%a0
    lea     24(%a1),%a1
8:  dbra    %d5,1b
    move.l  %a2,%d0
    move.l  %a2,%a0
    movem.l (%sp)+,%d2-%d3/%d5/%a2-%a3
    rts
6:  move.w  8(%a0),%d0
    moveq   #0x7F,%d1
    and.b   (%a3,%d0.w),%d1
    beq.s   5b
    move.b  #1,51(%a0)
    bra.s   5b

| void chain_units(const Near *e, u16 n) — бойцы рядом с экраном: запись в SAT и сцепка по высоте. Near — младшие слова адресов Unit и Look.
| Look (12 байт): attr, ox+128, oy+128, size<<8, dy, bar, big, 0. Особые (big != 0) — в список spec_list.
    .globl chain_units
chain_units:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a1
    move.w  54(%sp),%d7
    move.w  cam_x,%d5
    move.w  cam_y,%d6
    move.w  sat_n,%d4
    move.w  %d4,%d0
    lsl.w   #3,%d0
    lea     sat,%a3
    adda.w  %d0,%a3
    lea     b_head,%a2              | за головами корзин — 28 хвостов
    lea     spec_list,%a6
    lea     bar_list,%a0
    bra     8f
1:  move.w  (%a1)+,%a5
    move.w  (%a1)+,%a4
    move.w  (%a4),%d3
    beq.s   8f
    move.w  4(%a5),%d0
    asr.w   #4,%d0
    sub.w   %d5,%d0
    move.w  %d0,%d1
    addi.w  #28,%d1
    cmpi.w  #376,%d1
    bhi.s   8f
    move.w  6(%a5),%d1
    asr.w   #4,%d1
    sub.w   %d6,%d1
    move.w  %d1,%d2
    addi.w  #20,%d2
    cmpi.w  #216,%d2
    bhi.s   8f
    tst.b   9(%a4)              | с полоской: в список, её нарисует следующая картина
    bne.s   6f
0:  tst.b   10(%a4)
    bne.s   7f
    cmpi.w  #78,%d4
    bcc.s   8f
    addi.w  #12,%d2             | y + 32
    lsr.w   #3,%d2
    cmpi.w  #27,%d2
    bls.s   2f
    moveq   #27,%d2
2:  add.w   4(%a4),%d1
    move.w  %d1,(%a3)+
    move.w  6(%a4),%d1
    move.b  (%a2,%d2.w),%d1
    cmpi.b  #255,%d1
    bne.s   3f
    move.b  %d4,28(%a2,%d2.w)
3:  move.w  %d1,(%a3)+
    move.w  %d3,(%a3)+
    add.w   2(%a4),%d0
    move.w  %d0,(%a3)+
    move.b  %d4,(%a2,%d2.w)
    addq.w  #1,%d4
8:  dbra    %d7,1b
    move.w  %d4,sat_n
    clr.w   (%a6)
    clr.w   (%a0)
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
6:  cmpa.l  #bar_list+32,%a0
    bcc.s   0b
    move.w  %a5,(%a0)+
    bra.s   0b
7:  btst    #2,10(%a4)
    bne.s   5f
    cmpa.l  #spec_list+16,%a6   | особый: четыре спрайта или летун с тенью
    bcc.s   8b
    move.l  %a5,%d2
    move.w  %d2,(%a6)+
    bra.s   8b
5:  cmpi.w  #66,%d4             | труп: самая дальняя корзина; последние места в списке — живым
    bcc.s   8b
    moveq   #0,%d2
    bra.s   2b

| void units_walk(Unit *u, u8 *z, u16 n) — такт бойцов, через одного. z — кому сколько тактов дремать.
| Unit: 2 act, 3 order, 4 x, 6 y, 22 timer, 23 reload, 24 target, 25 atgt, 28 pwait, 31 stuck, 54 vx, 55 vy, 56 buff, 59 tick, 62 flash, 63 lazy
    .globl units_walk
units_walk:
    movem.l %d7/%a2-%a4,-(%sp)
    move.l  20(%sp),%a2
    move.l  24(%sp),%a3
    move.w  30(%sp),%d7
    lea     unit_tick,%a4
    jbra   .Lw_in
.Lw_nap:  subq.b  #1,(%a3)
.Lw_next: lea     128(%a2),%a2
    addq.l  #2,%a3
.Lw_in:   dbra    %d7,1f
    movem.l (%sp)+,%d7/%a2-%a4
    rts
1:  tst.b   (%a3)
    jbne   .Lw_nap
    move.b  2(%a2),%d0
    jbeq   .Lw_next              | места нет
    move.b  56(%a2),%d1
    or.b    62(%a2),%d1         | заколдован или вздрагивает от удара
    jbne   .Lw_slow
    subq.b  #2,%d0
    jbeq   .Lw_step
    jbcs   .Lw_stand
    subq.b  #1,%d0
    jbeq   .Lw_swing
    subq.b  #2,%d0
    jbeq   .Lw_dead
.Lw_slow: move.l  %a2,-(%sp)
    jsr     (%a4)
    addq.l  #4,%sp
    jbra   .Lw_next
.Lw_step: move.b  22(%a2),%d1     | шаг: до клетки ещё не дошёл
    subq.b  #1,%d1
    jbls   .Lw_slow
    tst.b   23(%a2)
    jbeq   2f
    moveq   #31,%d0             | раз в 32 такта живучие лечатся — это в общем порядке
    addq.b  #1,59(%a2)
    and.b   59(%a2),%d0
    jbeq   .Lw_back
    subq.b  #1,23(%a2)
    jbra   3f
2:  addq.b  #1,59(%a2)
3:  move.b  %d1,22(%a2)
    move.b  54(%a2),%d0
    ext.w   %d0
    add.w   %d0,4(%a2)
    move.b  55(%a2),%d0
    ext.w   %d0
    add.w   %d0,6(%a2)
    lea     128(%a2),%a2
    addq.l  #2,%a3
    dbra    %d7,1b
    movem.l (%sp)+,%d7/%a2-%a4
    rts
.Lw_back: subq.b  #1,59(%a2)
    jbra   .Lw_slow
.Lw_swing: move.b 22(%a2),%d1     | замах: удар на шестом такте, конец на двенадцатом
    addq.b  #1,%d1
    cmpi.b  #6,%d1
    jbeq   .Lw_slow
    cmpi.b  #12,%d1
    jbcc   .Lw_slow
    moveq   #31,%d0
    addq.b  #1,59(%a2)
    and.b   59(%a2),%d0
    jbeq   .Lw_back
    move.b  %d1,22(%a2)
    tst.b   23(%a2)
    jbeq   .Lw_next
    subq.b  #1,23(%a2)
    jbra   .Lw_next
.Lw_dead: move.b  22(%a2),%d1     | труп: лежит, пока не выйдет срок
    addq.b  #1,%d1
    cmpi.b  #120,%d1
    jbcc   .Lw_slow
    tst.b   23(%a2)
    jbne   .Lw_slow
    move.b  %d1,22(%a2)
.Lw_tick: addq.b  #1,59(%a2)
    jbra   .Lw_next
.Lw_stand: move.b 63(%a2),%d0   | стоит. Нечётный lazy — простой пехотинец: может и не думать, а думает сразу brain
    btst    #0,%d0
    jbeq    .Lw_slow
    move.b  59(%a2),%d1
    addq.b  #1,%d1
    btst    #2,%d0
    jbne    5f
    tst.w   24(%a2)             | есть цель
    jbne    .Lw_think
    tst.b   23(%a2)
    jbne    .Lw_think
    move.b  3(%a2),%d0
    jbeq    4f                  | без приказа
    subq.b  #4,%d0
    jbeq    4f                  | стоять насмерть
    tst.b   28(%a2)
    jbeq    6f
    moveq   #3,%d0              | ждёт путь
    and.b   %d1,%d0
    jbeq    .Lw_think
    move.b  %d1,59(%a2)
    jbra    .Lw_next
6:  cmpi.b  #2,31(%a2)          | стоит в толпе: дёргается через раз
    jbls    .Lw_think
    btst    #0,%d1
    jbeq    .Lw_think
    move.b  %d1,59(%a2)
    jbra    .Lw_next
4:  moveq   #7,%d0              | думать раз в 8 тактов: до тех пор дремлет
    and.b   %d1,%d0
    jbeq    .Lw_think
    eori.b  #7,%d0
    move.b  %d0,(%a3)
    ori.b   #7,%d1
    move.b  %d1,59(%a2)
    jbra    .Lw_next
5:  move.b  23(%a2),%d0         | враг под рукой, оружие заряжается
    subq.b  #1,%d0
    jbls    .Lw_think
    moveq   #3,%d0
    and.b   %d1,%d0
    jbeq    .Lw_think
    move.b  %d1,59(%a2)
    subq.b  #1,23(%a2)
    jbra    .Lw_next
.Lw_think: moveq #31,%d0        | раз в 32 такта — общим порядком: живучие лечатся
    and.b   %d1,%d0
    jbeq    .Lw_slow
    move.b  %d1,59(%a2)
    tst.b   23(%a2)
    jbeq    7f
    subq.b  #1,23(%a2)
7:  moveq   #0,%d0              | UTYPE(u): 24 байта на род
    move.b  (%a2),%d0
    lsl.w   #3,%d0
    move.w  %d0,%d1
    add.w   %d0,%d0
    add.w   %d1,%d0
    lea     utype,%a0
    pea     (%a0,%d0.w)
    move.l  %a2,-(%sp)
    jsr     brain
    addq.l  #8,%sp
    jbra    .Lw_next

| u8 scan_from(u16 c, u8 sd, u8 r, int air) — ближайший враг; мирные и здания — если бойцов нет.
| Side: 48 байт, 2 foe. Сперва — есть ли чужие в квадратах 8x8 вокруг, потом списки этих сторон
    .globl scan_from
scan_from:
    movem.l %d2-%d7/%a2-%a6,-(%sp)      | теперь c — 50(sp), sd — 55, r — 59, air — 60
    moveq   #0,%d0
    move.b  55(%sp),%d0
    lsl.w   #4,%d0
    move.w  %d0,%d1
    add.w   %d0,%d0
    add.w   %d1,%d0
    lea     side,%a0
    move.b  2(%a0,%d0.w),%d6            | враги
    move.w  50(%sp),%d4
    move.w  %d4,%d5
    andi.w  #63,%d4                     | x
    lsr.w   #6,%d5                      | y
    moveq   #0,%d3
    move.b  59(%sp),%d3                 | R
    move.w  %d4,%d0
    sub.w   %d3,%d0
    jbpl   1f
    moveq   #0,%d0
1:  lsr.w   #3,%d0                      | x0
    move.w  %d4,%d1
    add.w   %d3,%d1
    lsr.w   #3,%d1
    cmpi.w  #7,%d1
    jbls   1f
    moveq   #7,%d1
1:  sub.w   %d0,%d1                     | x1 - x0
    move.w  %d5,%d2
    sub.w   %d3,%d2
    jbpl   1f
    moveq   #0,%d2
1:  andi.w  #0xF8,%d2                   | y0 * 8
    add.w   %d2,%d0
    move.w  %d5,%d7
    add.w   %d3,%d7
    cmpi.w  #63,%d7
    jbls   1f
    moveq   #63,%d7
1:  sub.w   %d2,%d7
    lsr.w   #3,%d7                      | y1 - y0
    move.l  sect,%a0
    adda.w  %d0,%a0
    lea     bsect,%a1
    adda.w  %d0,%a1
    moveq   #7,%d0
    sub.w   %d1,%d0
    move.w  %d0,%a2                     | до следующего ряда
    move.w  %d1,%a3
    moveq   #0,%d0                      | стороны бойцов
    moveq   #0,%d2                      | стороны зданий
2:  move.w  %a3,%d1
3:  or.b    (%a0)+,%d0
    or.b    (%a1)+,%d2
    dbra    %d1,3b
    adda.w  %a2,%a0
    adda.w  %a2,%a1
    dbra    %d7,2b
    and.b   %d6,%d2
    move.b  %d2,scan_bany
    and.b   %d6,%d0
    jbeq   .Lsc_none
    move.b  %d0,%d2                     | осталось сторон
    move.w  %d3,%d6
    addq.w  #1,%d6                      | bd: лучше — только ближе
    move.w  %d6,%a5                     | то же для мирных
    suba.l  %a2,%a2                     | лучший (младшее слово), мирный — в a6
    suba.l  %a6,%a6
    move.l  s_head,%a0
    move.l  s_next,%a4
    lea     unit_at,%a3
    move.w  #-1,-(%sp)                  | номер стороны
.Lsc_side: addq.w #1,(%sp)
    moveq   #0,%d7
    move.b  (%a0)+,%d7
    lsr.b   #1,%d2
    jbcc   .Lsc_more
    tst.b   %d7
    jbeq   .Lsc_more
.Lsc_u: move.w %d7,%d0
    add.w   %d0,%d0
    move.w  (%a3,%d0.w),%a1
    move.w  8(%a1),%d0
    moveq   #63,%d1
    and.w   %d0,%d1
    sub.w   %d4,%d1
    jbpl   1f
    neg.w   %d1
1:  cmp.w   %d3,%d1
    jbhi   .Lsc_next
    lsr.w   #6,%d0
    sub.w   %d5,%d0
    jbpl   1f
    neg.w   %d0
1:  cmp.w   %d3,%d0
    jbhi   .Lsc_next
    cmp.w   %d0,%d1
    jbhi   1f
    lsr.w   #1,%d1
    jbra   2f
1:  lsr.w   #1,%d0
2:  add.w   %d1,%d0                     | расстояние: большее + половина меньшего
    cmp.w   %d6,%d0
    jbcc   .Lsc_next
    move.b  2(%a1),%d1                  | жив: стоит, шагает или бьёт
    subq.b  #1,%d1
    cmpi.b  #3,%d1
    jbcc   .Lsc_next
    move.b  1(%a1),%d1
    cmp.b   1(%sp),%d1
    jbne   .Lsc_next                   | успел сменить сторону
    btst    #4,56(%a1)
    jbne   .Lsc_next                   | спрятался
    moveq   #0,%d1
    move.b  (%a1),%d1
    cmp.b   scan_worm,%d1
    jbeq   .Lsc_next
    lsl.w   #3,%d1
    move.w  %d1,%a1
    add.w   %d1,%d1
    add.w   %a1,%d1
    lea     utype+2,%a1
    move.w  (%a1,%d1.w),%d1             | fl
    btst    #0,%d1
    jbeq   1f
    tst.l   62(%sp)                     | летун, а бить вверх нечем
    jbeq   .Lsc_next
1:  btst    #6,%d1
    jbne   3f
    move.w  %d0,%d6
    move.w  %d7,%a2
.Lsc_next: move.b (%a4,%d7.w),%d7
    jbne   .Lsc_u
.Lsc_more: tst.b %d2
    jbne   .Lsc_side
    addq.l  #2,%sp
    move.l  %a2,%d0
    jbne   .Lsc_out
    move.l  %a6,%d0
    jbne   .Lsc_out
.Lsc_none: tst.b scan_bany
    jbne   4f
    moveq   #0,%d0
.Lsc_out: movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
3:  cmp.w   %a5,%d0                     | мирный: пригодится, если бойцов нет
    jbcc   .Lsc_next
    move.w  %d0,%a5
    move.w  %d7,%a6
    jbra   .Lsc_next
4:  movem.l (%sp)+,%d2-%d7/%a2-%a6
    jmp     scan_blds
    .section .rodata
    .balign 2
unit_at:                                | номер бойца — адрес, младшее слово
    .set    i, 0
    .rept   121
    .word   units_lo + 64 * i
    .set    i, i + 1
    .endr
    .text

| u16 mouse_nibs(volatile u8 *port, u8 *n) — Sega Mouse: линия TR щёлкает, мышь отвечает на TL и выкладывает полубайт. 0 — молчит
        .globl mouse_nibs
        .macro  NIB tr, cc
        move.b  #\tr,(%a0)
        moveq   #99,%d1
1:      btst    #4,(%a0)
        \cc     %d1,1b
        tst.w   %d1
        bmi.w   mn_dead
        nop
        move.b  (%a0),%d0
        andi.b  #15,%d0
        move.b  %d0,(%a1)+
        .endm
mouse_nibs:
        move.l  4(%sp),%a0
        move.l  8(%sp),%a1
        .rept   4
        NIB     0x20,dbne
        NIB     0x00,dbeq
        .endr
        NIB     0x20,dbne
        moveq   #1,%d0
        move.b  #0x60,(%a0)
        rts
mn_dead: moveq  #0,%d0
        move.b  #0x60,(%a0)
        rts

| void z80_blast(const u8 *src, u8 *dst, u16 n) — команды в память Z80 побайтно
        .globl z80_blast
z80_blast:
        move.l  4(%sp),%a0
        move.l  8(%sp),%a1
        move.w  14(%sp),%d0
        subq.w  #1,%d0
1:      move.b  (%a0)+,(%a1)+
        move.b  (%a0)+,(%a1)+
        move.b  (%a0)+,(%a1)+
        move.b  (%a0)+,(%a1)+
        dbra    %d0,1b
        rts

| void mini_row(const u8 *f, const u8 *lut, const u8 *scol, u16 n, u8 *o) — строка карты красками: земля, а поверх неё стена, дом или боец на виду.
| Земля, бойцы и дома лежат перед туманом по 4096 клеток. Unit — 64 байта, Bld — 36, сторона у обоих вторым байтом
        .globl mini_row
mini_row:
        movem.l %d2-%d4/%a2-%a6,-(%sp)
        move.l  36(%sp),%a0
        lea     -12288(%a0),%a1
        lea     -8192(%a0),%a2
        lea     -4096(%a0),%a3
        move.l  40(%sp),%a5
        move.w  50(%sp),%d4
        move.l  52(%sp),%a4
        moveq   #0,%d0
        subq.w  #1,%d4
1:      move.b  (%a1)+,%d0
        move.b  (%a2)+,%d1
        or.b    (%a3)+,%d1
        jbne    4f
        tst.b   (%a0)+
        jbpl    3f                      | тут ещё не были
2:      move.b  (%a5,%d0.w),(%a4)+
        dbra    %d4,1b
        jbra    9f
3:      addq.l  #1,%a4
        dbra    %d4,1b
9:      movem.l (%sp)+,%d2-%d4/%a2-%a6
        rts
4:      move.b  (%a0)+,%d2
        jbpl    3b
        moveq   #0,%d1
        move.b  -1(%a3),%d1
        jbeq    6f
        jbmi    5f                      | стена: сторона в младших битах
        btst    #6,%d1                  | навес крыши — не дом
        jbne    6f
        add.w   %d1,%d1
        add.w   %d1,%d1
        move.w  %d1,%d3
        lsl.w   #3,%d3
        add.w   %d3,%d1
        lea     blds+1,%a6
        move.b  (%a6,%d1.w),%d1
5:      andi.w  #7,%d1
        move.l  44(%sp),%a6
        move.b  (%a6,%d1.w),(%a4)+
        dbra    %d4,1b
        jbra    9b
6:      andi.b  #0x7F,%d2
        jbeq    2b
        moveq   #0,%d1
        move.b  -1(%a2),%d1
        jbeq    2b
        lsl.w   #6,%d1
        lea     units+1,%a6
        move.b  (%a6,%d1.w),%d1
        jbra    5b

| void mini_pack(const u8 *px, u16 *d) — 64 точки по полубайту в строку восьми плиток; пустое место карты — краска 1
        .globl mini_pack
mini_pack:
        move.l  4(%sp),%a0
        move.l  8(%sp),%a1
        move.l  %d2,-(%sp)
        moveq   #7,%d2
1:      .rept   2
        move.l  (%a0)+,%d0              | 0a0b0c0d → abcd
        move.l  %d0,%d1
        lsr.l   #4,%d1
        or.l    %d1,%d0
        move.b  %d0,%d1
        swap    %d0
        lsl.w   #8,%d0
        move.b  %d1,%d0
        tst.w   %d0
        bne.s   2f
        move.w  #0x1111,%d0
2:      move.w  %d0,(%a1)+
        .endr
        lea     28(%a1),%a1
        dbra    %d2,1b
        move.l  (%sp)+,%d2
        rts
