/* vwf.h — пропорциональный текст: битовый холст в RAM, раскраска с тенью, дозагрузка изменённых тайлов. */
#ifndef VWF_H
#define VWF_H
#include "hw.h"
typedef struct { u16 base, n; } Seg;                          /* куски VRAM, из которых сложен холст */
void vwf_init(u8 tw, u8 th, const Seg *segs, u8 fg, u8 sh, u8 bg, u8 *mem);   /* mem = NULL — малый холст 29x7 */
u16  vwf_tile(u16 i);
void vwf_clear(void); void vwf_put(u8 c); void vwf_puts(const char *s); void vwf_flush(void); void vwf_flush_all(void);
void vwf_at(u16 x, u8 line); int vwf_nl(u8 max); void vwf_line_clear(void);
u16  vwf_x(void); u16 vwf_wd(void); u16 vwf_w(u8 c); u16 vwf_len(const char *s);
void vwf_para(const char *s, u8 max);                         /* абзац с переносом по словам, без эффектов */
void vwf_xy(u16 x, u16 y); void vwf_big(const char *s);       /* в точках; вдвое крупнее со сглаженными углами */
extern u8 vwf_pitch;                                          /* шаг строк, точек */
extern const u8 *vwf_ramp;                                    /* цвет букв по строкам точек холста; сбрасывает vwf_init */
#endif
