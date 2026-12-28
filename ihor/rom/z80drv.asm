; z80drv.asm — драйвер Z80: цифровой звук 10653 Гц (таймер A YM2612) и очередь команд от 68000.
; Два потока сэмплов: ударные (лежат в памяти Z80) и голос (окно в ROM). 0 в данных — конец сэмпла.
; Защёлка адреса YM2612 в точке опроса всегда стоит на 2Ah (ЦАП).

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
LAT     equ 72              ; запас кольца, отсчётов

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
        ld de,SILENT        ; ударные молчат
        ld bc,SILENT        ; голос молчит
        exx
        ld h,BUFPG
        ld l,0
        ld c,0              ; индекс чтения очереди
        ld e,0              ; долг: сколько отсчётов досмешать
        ld a,1
        ld (READY),a
        ei

loop:   ld a,(4000h)
        rrca
        jr nc,loop
        ld a,(hl)
        ld (4001h),a
        inc l
        ld a,(HOLD)
        or a
        jr z,domix
        dec a
        ld (HOLD),a
        inc e               ; пропустили — досмешаем потом
        jr ack
domix:  exx
        ld a,(bc)
        or a
        jr z,vend
vinc:   nop                 ; inc bc (03h), когда голос играет
        ld (hl),a
dget:   ld a,(de)
        or a
        jr z,dend
dinc:   nop                 ; inc de (13h), когда играют ударные
        add a,(hl)
        sub 80h
        ld (hl),a
        inc l
        exx
ack:    ld a,27h
        ld (4000h),a
        ld a,15h
        ld (4001h),a
        ld a,(CMDWR)
        cp c
        jr z,nocmd
        ld b,CMDPG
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
        jr done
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
        jr loop

vend:   call voff           ; голос кончился
        jp vinc
dend:   call doff
        jp dinc
voff:   xor a
        ld (VACT),a
        ld (vinc),a
        ld (vinc2),a
        ld bc,SILENT
        ld a,80h
        ret
doff:   xor a
        ld (dinc),a
        ld (dinc2),a
        ld de,SILENT
        ld a,80h
        ret

nocmd:  ld a,e              ; команд нет — отдаём долг
        or a
        jp z,relat
        ld a,(HOLD)
        or a
        jp nz,relat
        dec e
        exx
        ld a,(bc)
        or a
        jr z,relx
vinc2:  nop
        ld (hl),a
        ld a,(de)
        or a
        jr z,rely
dinc2:  nop
        add a,(hl)
        sub 80h
        ld (hl),a
        inc l
        exx
        jp relat
relx:   call voff
        jp vinc2
rely:   call doff
        jp dinc2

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
        ld a,13h
        ld (dinc),a
        ld (dinc2),a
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
