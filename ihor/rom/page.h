/* page.h — бумажные страницы: картина-полоса сверху, внизу лист с пропорциональным текстом. */
#ifndef PAGE_H
#define PAGE_H
#include "pic.h"
#include "vwf.h"
enum { PP_INK, PP_RED, PP_DIM, PP_SEL };                      /* краски листа */
#define NOPIC 255
#define T_FRAME 140
#define T_PTR 124
extern u8 pg_y, pg_h; extern u16 pg_free;                     /* первый ряд листа, рядов холста, первый свободный тайл */
void page_open(u8 sc, u8 row0, u8 rows, u16 fx, const char *title); void page_title(const char *t); void page_head(const char *t, const char *sub);
void page_swap(u8 sc, u8 row0, u16 fx);                       /* сменить полосу и очистить лист */
void page_show(void);                                         /* дорисовать текст и проявить */
void page_turn(void); void page_ready(void);                  /* выцвести и стереть; дописать и проявить чернила */
void page_close(void); void page_clear(void); void page_flush(void);
void page_pal(u8 row, u8 n, u8 pal); void page_rect(u8 x, u8 row, u8 w, u8 h, u8 pal);
void page_str(u16 x, u16 y, const char *s); void page_right(u16 x, u16 y, const char *s); void page_mid(u16 y, const char *s, int big);
u16  page_para(u16 x, u16 y, const char *s, u8 lines);        /* абзац с координат; → y после него */
void page_rule(u8 row);
extern u8 pg_calm; void calm(void);                            /* только что открылось: «да» и «назад» не в счёт, крестовина работает */
void page_idle(void);
extern const char *const *pg_hint; extern u16 pg_hint_y; extern u8 pg_cols;      /* слово о выбранном пункте и строка для него; 1 или 2 колонки. Чистый лист забывает и то и другое */
void page_list(const char *const *it, u8 n, u8 row, u8 cur, u8 pitch); void page_line(u8 row, const char *a, const char *b);
u8   page_menu(u8 n, u8 row, u8 cur, u8 pitch);               /* → номер или 255 (назад) */
void page_wait(void);
/* меню в нижней панели кино: до 8 пунктов в две колонки и подсказка */
typedef struct { const char *name, *hint; u8 off; } MenuIt;
u8   cine_menu(const char *title, const MenuIt *it, u8 n, u8 cur);
/* указатель мыши */
int  ptr_move(void); void ptr_draw(void); void ptr_load(void); extern u8 ptr_on;
#endif
