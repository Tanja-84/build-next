OUTPUT_ARCH(m68k)
ENTRY(_start)
MEMORY {
    rom (rx)  : ORIGIN = 0x00000000, LENGTH = 0x00400000
    ram (rwx) : ORIGIN = 0x00FF0000, LENGTH = 0x0000F400
}
SECTIONS {
    .text : {
        KEEP(*(.vectors))
        *(.text .text.*)
        . = ALIGN(2);
        *(.rodata .rodata.*)
        . = ALIGN(2);
        __data_load = .;
    } > rom
    .data : AT(__data_load) {
        __data_start = .;
        *(.data .data.*)
        . = ALIGN(2);
        __data_end = .;
    } > ram
    __data_words = (__data_end - __data_start) / 2;
    units_lo = units & 0xFFFF;                /* bfs.s: таблица адресов бойцов по два байта, старшее слово дописывает знак */
    ASSERT(units_lo >= 0x8000, "units должны лежать выше FF8000")
    .bss (NOLOAD) : {
        *(.bss .bss.[!z]* .bss.z[!h]* .bss.zh[!i]* COMMON)
        . = ALIGN(4);
        __bss_low_end = .;
    } > ram
    /* сетка поиска путей и её очередь: адреса обязаны помещаться в 16 бит со знаком (FF8000 и выше) */
    .zhi MAX(__bss_low_end, 0x00FF8000) (NOLOAD) : {
        *(.bss.zhi)
        . = ALIGN(4);
        __bss_end = .;
    } > ram
    /* ресурсы — с 512 КБ: выравнивание банков Z80 (32 КБ) известно упаковщику заранее */
    .assets 0x00080000 : {
        KEEP(*(.assets))
        __rom_end = .;
    } > rom
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu*) }
}
