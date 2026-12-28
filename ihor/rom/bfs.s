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
1:  .rept 4
    move.l  (%a1)+,%d0
    lsl.l   %d2,%d0
    and.l   %d3,%d0
    move.l  %d0,(%a0)+
    .endr
    dbra    %d1,1b
    movem.l (%sp)+,%d2-%d3
    rts

| void chain_units(const Unit *u, const Look *q, u16 n) — бойцы на экране: запись в SAT и сцепка по высоте.
| Look (12 байт): attr, ox+128, oy+128, size<<8, dy, bar, big, 0. Особые (big != 0) — в список spec_list.
    .globl chain_units
chain_units:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  48(%sp),%a5
    move.l  52(%sp),%a4
    move.w  58(%sp),%d7
    subq.w  #1,%d7
    bmi     9f
    move.w  cam_x,%d5
    move.w  cam_y,%d6
    move.w  sat_n,%d4
    move.w  %d4,%d0
    lsl.w   #3,%d0
    lea     sat,%a3
    adda.w  %d0,%a3
    lea     b_head,%a2
    lea     b_tail,%a1
    lea     spec_list,%a6
    lea     bar_list,%a0
1:  move.w  (%a4),%d3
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
    move.b  %d4,(%a1,%d2.w)
3:  move.w  %d1,(%a3)+
    move.w  %d3,(%a3)+
    add.w   2(%a4),%d0
    move.w  %d0,(%a3)+
    move.b  %d4,(%a2,%d2.w)
    addq.w  #1,%d4
8:  lea     64(%a5),%a5
    lea     12(%a4),%a4
    dbra    %d7,1b
    move.w  %d4,sat_n
    clr.w   (%a6)
    clr.w   (%a0)
9:  movem.l (%sp)+,%d2-%d7/%a2-%a6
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
