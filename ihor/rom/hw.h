/* hw.h — железо Mega Drive: VDP, DMA, спрайты, палитры, ввод, шина Z80.
 * Прямые обращения к портам, без прослоек. */
#ifndef HW_H
#define HW_H
#include "types.h"

INLINE void vdp_ctrl(u16 v)   { *(volatile u16 *)0xC00004 = v; }
INLINE void vdp_ctrl32(u32 v) { *(volatile u32 *)0xC00004 = v; }
INLINE void vdp_data(u16 v)   { *(volatile u16 *)0xC00000 = v; }
INLINE void vdp_data32(u32 v) { *(volatile u32 *)0xC00000 = v; }
INLINE u16  vdp_stat(void)    { return *(volatile u16 *)0xC00004; }
INLINE void psg_out(u8 v)     { *(volatile u8 *)0xC00011 = v; }
INLINE u16  irq_save(void)    { u16 s; __asm__ volatile("move.w %%sr,%0\n\tmove.w #0x2700,%%sr" : "=d"(s) : : "memory"); return s; }
INLINE void irq_restore(u16 s) { __asm__ volatile("move.w %0,%%sr" : : "d"(s) : "memory"); }
INLINE void irq_enable(void)  { __asm__ volatile("move.w #0x2000,%sr"); }
#define A8(off)  (assets_data + (off))
#define A16(off) ((const u16 *)(const void *)(assets_data + (off)))
extern const u8 assets_data[];
void copy_words(u16 *d, const u16 *s, u16 n); void fill_words(u16 *d, u16 v, u16 n); void lz_unpack(const u16 *s, u16 *d);

/* Раскладка VRAM (общая для всех экранов): таблицы в конце, тайлы — с нуля. */
#define VRAM_PLANE_A 0xC000  /* 64x32 */
#define VRAM_PLANE_B 0xE000  /* 64x32 */
#define VRAM_WINDOW  0xD000  /* 64x32, H40 */
#define FIELD_H      152     /* поле боя, точек: 19 рядов. Ниже — панель */
#define PAN_Y        19      /* верхний ряд панели: рейка рамки. Слова — с двадцатого */
#define VRAM_HSCROLL 0xF000  /* 896 байт */
#define VRAM_SAT     0xF400  /* 640 байт */

/* Деления процессора: 150 тактов против 420 у длинных из libgcc. Частное обязано помещаться в слово */
INLINE u16 udiv(u32 a, u16 b) { __asm__("divu.w %1,%0" : "+d"(a) : "dmi"(b) : "cc"); return (u16)a; }
INLINE s16 sdiv(s32 a, s16 b) { __asm__("divs.w %1,%0" : "+d"(a) : "dmi"(b) : "cc"); return (s16)a; }
#define CMD_VRAM_W(a) (0x40000000u | (((u32)(a) & 0x3FFF) << 16) | ((u32)(a) >> 14))
#define CMD_VRAM_R(a) ((((u32)(a) & 0x3FFF) << 16) | ((u32)(a) >> 14))
#define CMD_CRAM_W(i) (0xC0000000u | ((u32)(i) * 2 << 16))
#define CMD_VSRAM_W(i) (0x40000010u | ((u32)(i) * 2 << 16))

/* Слово таблицы имён / атрибут спрайта */
#define ATTR(pal, prio, tile) ((u16)(((prio) << 15) | ((pal) << 13) | (tile)))
#define T_HF 0x0800
#define T_VF 0x1000
#define T_PRI 0x8000

void hw_init(void);
void vint_c(void);
void frame_end(void);                 /* кадр подготовлен: ждать VBlank */
void frame_post(void);                /* кадр подготовлен, но мир опаздывает: гашение заберёт его само */
void frame_sync(void);                /* дождаться, пока заберёт */
void frames_wait(u16 n);              /* подождать n кадров, анимации палитры идут */
extern volatile u16 vbl_count;        /* счётчик VBlank */
extern volatile u16 frame_no;         /* счётчик готовых кадров: по нему сверяются эмуляторы */
void display_on(void); void display_off(void);
extern u8 pal_split; extern u16 pal_panel[64];             /* палитра нижней панели */
void split_on(u8 line);     /* line — последняя строка картины: она гаснет под смену палитры */
 void split_off(void); void sh_mode(int on);
INLINE u16 vdp_line(void) {
    return *(volatile u8 *)0xC00008;
}

/* DMA: очередь (уйдёт в ближайший VBlank) и немедленная */
void dma_push(const void *src, u16 vram, u16 words);
void dma_push_col(const void *src, u16 vram, u16 words);   /* столбец таблицы имён: шаг 128 байт */
u16  dma_room(void);                  /* сколько слов ещё влезет в этот VBlank */
#define DMA_ARENA 2816                /* слов: два слоя карты по 22 строки — прыжок камеры */
u16 *dma_alloc(u16 words);            /* память до ближайшего VBlank */
void dma_now(const void *src, u16 vram, u16 words);
u16  vdp_lock(void);                  /* закрыть прерывания под запись в VDP: не мешая смене палитры панели */
void vram_fill(u16 vram, u16 val, u16 words);
void plane_put(u16 plane, u16 x, u16 y, u16 v);
void plane_rect(u16 plane, u16 x, u16 y, u16 w, u16 h, u16 v);   /* залить одним словом */
void plane_map(u16 plane, u16 x, u16 y, u16 w, u16 h, const u16 *map, u16 base);
void win_row(u16 x, u16 y, u16 w, const u16 *src, u16 base); void win_reset(void);      /* панель (VRAM_WINDOW, ряды 19..27) пишется в копию, frame_end отправляет изменённое */

/* Спрайты: список собирается заново каждый кадр; первый — самый верхний */
typedef struct { u16 y, size, attr, x; } SprEnt;
extern SprEnt sat[80]; extern u16 sat_n;
void spr_begin(void);
extern u8 cur_next;                                          /* поставить вместе с нулевым спрайтом-курсором: дальше его водит обратный ход */
#define SPR_SIZE(w, h) ((u16)((((w) - 1) << 10) | (((h) - 1) << 8)))
INLINE void spr_put(s16 x, s16 y, u16 size, u16 attr) {
    if (sat_n < 80) { SprEnt *e = &sat[sat_n++]; e->y = (u16)(y + 128); e->size = (u16)(size | sat_n); e->attr = attr; e->x = (u16)(x + 128); }
}

/* Прокрутка */
extern s16 scr_ax, scr_ay, scr_bx, scr_by;
extern u8 hs_mode;                    /* 0 — весь экран, 1 — построчно из hs_lines */
extern u16 hs_lines[224 * 2];

/* Палитры: 4 линии поля и (в бою) 4 линии панели */
extern u16 pal_cur[64], pal_dst[64];
void pal_set(u16 line, const u16 *c);          /* целевая палитра линии */
void pal_now(void);                            /* применить цель сразу */
void pal_fade(u16 frames);                     /* плавно к цели */
void pal_dim(u16 *o, const u16 *c, u16 m);     /* 64 краски в m седьмых своей яркости */
void pal_black(void);                          /* цель — чёрный */
int  pal_busy(void);
extern u8 pal_dirty;

/* Ввод: пад 3/6 кнопок в порту 1, мышь Sega в порту 2 (или наоборот) */
enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_B = 16, K_C = 32, K_A = 64, K_START = 128, K_Z = 256, K_Y = 512, K_X = 1024, K_MODE = 2048 };
enum { MB_L = 1, MB_R = 2, MB_M = 4, MB_S = 8 };
extern u16 pad_held, pad_down, pad_up;         /* держат, нажали, отпустили */
extern s16 mouse_dx, mouse_dy; extern u8 mouse_held, mouse_down, mouse_up, mouse_on;
void input_poll(void);

/* Z80 */
void z80_load(const u8 *drv, u16 n); void z80_stop(void);
void z80_kit(const u8 *kit, u16 n);
u16  z80_room(void);                           /* сколько команд влезет в очередь Z80 */
void z80_put(const u8 *cmds, u16 n);           /* n команд по 4 байта; место проверено заранее */

/* Прочее */
extern u32 rnd_state; u16 rnd(void); INLINE u16 rnd_n(u16 n) { return (u16)(((u32)rnd() * n) >> 16); }
void kputs(const char *s); void kputn(s32 v);
void sram_read(u16 off, u8 *d, u16 n); void sram_write(u16 off, const u8 *s, u16 n);
void crash_c(u32 *frame);
#endif
