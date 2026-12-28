; z80drv.asm — драйвер Z80: цифровой звук 10653 Гц (таймер A YM2612) и очередь команд от 68000.
; Два потока сэмплов: ударные (лежат в памяти Z80) и голос (окно в ROM), сумма с ограничением.
; 0 в данных — конец сэмпла. Защёлка адреса YM2612 в точке опроса всегда стоит на 2Ah (ЦАП).
; Флаг таймера гасится сразу после вывода отсчёта, а побочная работа (команды, долг) делается,
; только если драйвер успел дождаться таймера, — поэтому ни один отсчёт не теряется.

CMDPG   equ 04h             ; страница очереди: записи по 4 байта [тип, b1, b2, b3]
BUFPG   equ 05h             ; кольцо готовых отсчётов
VARS    equ 0600h
CMDWR   equ VARS+0          ; сюда пишет 68000
CMDRD   equ VARS+1          ; сюда пишет Z80
READY   equ VARS+2
VACT    equ VARS+3          ; голос играет
HOLD    equ VARS+4          ; сколько отсчётов не трогать ROM (идёт DMA)
SILENT  equ VARS+5          ; байт 80h — тишина
STACK   equ 0700h
HOLDN   equ 27
LAT     equ 112             ; запас кольца, отсчётов

        org 0
        di
        ld sp,STACK
        im 1
        jp init

        org 38h             ; VBlank: 68000 начинает DMA — голос из ROM подождёт
        push af
        ld a,(VACT)
        or a
        jr z,noact
        ld a,HOLDN
        ld (HOLD),a
noact:  pop af
        ei
        ret

init:   xor a
        ld (CMDWR),a
        ld (CMDRD),a
        ld (VACT),a
        ld (HOLD),a
        ld a,80h
        ld (SILENT),a
        ld h,BUFPG          ; кольцо — тишина
        ld l,0
clr:    ld (hl),80h
        inc l
        jr nz,clr
        ; таймер A: 1024-5 = 1019
        ld de,24FEh
        call ymw
        ld de,2503h
        call ymw
        ld de,2B80h         ; ЦАП включён
        call ymw
        ld de,2715h
        call ymw
        ld a,2Ah
        ld (4000h),a
        exx
        ld h,BUFPG
        ld l,LAT            ; запись впереди чтения
        ld de,SILENT
        ld bc,SILENT        ; голос молчит
        exx
        call doff           ; ударные молчат
        ld h,BUFPG
        ld l,0
        ld c,0              ; индекс чтения очереди
        ld e,0              ; долг: сколько отсчётов досмешать
        ld a,1
        ld (READY),a
        ei

loop:   ld a,(4000h)
        rrca
        jr c,late           ; таймер уже сработал — отстаём, побочную работу пропустить
wait:   ld a,(4000h)
        rrca
        jr nc,wait
        ld d,CMDPG
go:     ld a,(hl)
        ld (4001h),a
        inc l
        ld a,27h            ; погасить флаг таймера
        ld (4000h),a
        ld a,15h
        ld (4001h),a
        ld a,(HOLD)
        or a
        jr z,domix
        dec a
        ld (HOLD),a
        inc e               ; пропустили — досмешаем потом
        jr after
late:   ld d,0
        jr go

domix:  exx
        ld a,(bc)
        or a
        jr z,vend
vinc:   nop                 ; inc bc (03h), когда голос играет
        ld (hl),a
dget1:  ld a,(de)           ; ударные молчат — здесь стоит jr nodr1
        or a
        jr z,dend1
        inc de
        add a,(hl)
        jr c,over1
        sub 80h
        jr nc,ok1
        xor a
ok1:    ld (hl),a
nodr1:  inc l
        exx
after:  ld a,d
        or a
        jr z,relat
        ld a,e
        or a
        jr nz,debt
cmd:    ld a,(CMDWR)
        cp c
        jr z,idle
        ld b,d
        ld a,(bc)           ; тип
        inc c
        cp 2
        jp nc,special
        or a
        jr nz,fm1
        ld a,(bc)
        inc c
        ld (4000h),a
        ld a,(bc)
        inc c
        inc c
        ld (4001h),a
        jp done
fm1:    ld a,(bc)
        inc c
        ld (4002h),a
        ld a,(bc)
        inc c
        inc c
        ld (4003h),a
done:   ld a,c
        ld (CMDRD),a
        nop
        nop
relat:  ld a,2Ah
        ld (4000h),a
        jp loop

over1:  add a,80h
        jr nc,ok1
        ld a,255
        jr ok1
vend:   call voff           ; голос кончился
        jp vinc
dend1:  call doff
        jr nodr1

debt:   bit 0,l             ; долг и команды — через отсчёт
        jr z,cmd
idle:   ld a,e
        or a
        jr z,relat
        ld a,(HOLD)
        or a
        jr nz,relat
        dec e
        exx
        ld a,(bc)
        or a
        jr z,vend2
vinc2:  nop
        ld (hl),a
dget2:  ld a,(de)
        or a
        jr z,dend2
        inc de
        add a,(hl)
        jr c,over2
        sub 80h
        jr nc,ok2
        xor a
ok2:    ld (hl),a
nodr2:  inc l
        exx
        jp relat
over2:  add a,80h
        jr nc,ok2
        ld a,255
        jr ok2
vend2:  call voff
        jp vinc2
dend2:  call doff
        jr nodr2

voff:   xor a
        ld (VACT),a
        ld (vinc),a
        ld (vinc2),a
        ld bc,SILENT
        ld a,80h
        ret
doff:   ld a,18h            ; jr мимо ударных
        ld (dget1),a
        ld (dget2),a
        ld a,nodr1-dget1-2
        ld (dget1+1),a
        ld a,nodr2-dget2-2
        ld (dget2+1),a
        ret

special:
        jr z,drum           ; 2
        cp 3
        jr z,voice          ; 3
        exx                 ; 4: голос стоп
        call voff
        exx
        inc c
        inc c
        inc c
        jp done
drum:   ld a,(bc)
        inc c
        exx
        ld e,a
        exx
        ld a,(bc)
        inc c
        inc c
        exx
        ld d,a
        exx
        ld a,1Ah            ; ld a,(de)
        ld (dget1),a
        ld (dget2),a
        ld a,0B7h           ; or a
        ld (dget1+1),a
        ld (dget2+1),a
        jp done
voice:  ld a,(bc)
        inc c
        exx
        ld c,a
        exx
        ld a,(bc)
        inc c
        exx
        ld b,a
        exx
        ld a,(bc)           ; банк: 8 младших бит, девятый — 0
        inc c
        push hl
        ld hl,6000h
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        rrca
        ld (hl),a
        ld (hl),l           ; девятый бит = 0 (l = 0)
        pop hl
        ld a,3
        ld (vinc),a
        ld (vinc2),a
        ld (VACT),a
        jp done

ymw:    ld a,d              ; начальная запись регистра (Z80 ещё не занят)
        ld (4000h),a
        push hl
        pop hl
        ld a,e
        ld (4001h),a
        push hl
        pop hl
        push hl
        pop hl
        push hl
        pop hl
        ret
end_:
