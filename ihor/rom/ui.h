/* ui.h — связь панели, сценариев и экранов. */
#ifndef UI_H
#define UI_H
#include "battle.h"
extern const char *goal_line[7];           /* цели задания: строки по 18 знаков */
extern u8 hide_cursor;
void panel_sprites(void); void field_sprites(void); void menu_sprites(int marks);
u8 port_load(u8 id, u8 fac); void port_forget(void);   /* портрет 48x48 в T_PORT и его палитра в линию 1 панели */
void bark(u8 kind);                        /* отклик отряда: 0 выбран, 1 идёт, 2 в бой, 3 надоел */
u16  upg_cost(u8 sd, u8 k);
#endif
