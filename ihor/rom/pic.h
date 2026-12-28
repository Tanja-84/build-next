/* pic.h — большие картины: показ, живые эффекты, рассказчик. */
#ifndef PIC_H
#define PIC_H
#include "battle.h"
#include "chars.h"
#define X(n) SC_##n,
enum { SCENE_LIST SC_COUNT };
#undef X
#define X(n) NW_##n,
enum { NEWS_LIST NW_COUNT };
#undef X
enum { PF_FIRE = 1, PF_EMBER = 2, PF_SNOW = 4, PF_RAIN = 8, PF_PETAL = 16, PF_BEAT = 32, PF_SWAY = 64, PF_BOLT = 128, PF_CONF = 256, PF_GLINT = 512, PF_DRIFT = 1024, PF_FLAME = 2048 };
#define T_PIC 296                                             /* 1240 тайлов до таблиц */
extern void (*idle_draw)(void);                               /* кто рисует спрайты, пока идёт разговор */
u16  pic_load(u8 sc, u8 row0, u8 rows, u16 plane, u8 x, u8 y, u16 base, u16 attr);     /* тайлы и карта; → занято тайлов. Палитры — в pal_dst */
void cine_open(void); void cine_close(void); extern u8 cine_on;       /* кино: картина 320x160 сверху, панель разговора снизу */
void pic_show(u8 sc, u16 fx);                                 /* сменить картину через темноту */
void pic_fx(u16 fx);                                          /* эффекты для уже загруженной картины */
u16  pic_near(u8 r, u8 g, u8 b); extern u16 base_pal[64];      /* ближайшая краска картины: строка*16 + номер */
void pic_draw(void);                                          /* кадр эффектов; зовётся между spr_begin и frame_end */
void pic_out(void);                                           /* картина гаснет, панель остаётся */
void pic_out_all(void);                                       /* гаснет всё сразу */
void pic_frames(u16 n);                                       /* жить n кадров; кнопка прерывает */
void screen_off(void);                                        /* всё в чёрное, экран чист, окно убрано */
#define T_FULL 136
u16  full_load(u8 sc);                                         /* только загрузить; → тайлов */
void full_show(u8 sc, u16 fx, u16 frames);                    /* картина во весь экран 320x224 */
int  hit(void);                                               /* нажали «да» — и съели нажатие */
extern s16 pic_dy;                                            /* сдвиг картины по вертикали */
extern u16 pic_top;                                           /* ниже этой строки частицы не летают */
#define NARR 255                                              /* рассказчик без лица */
#endif
