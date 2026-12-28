/* chars.c — лица: имена, портреты разговора и портреты бойцов для панели. */
#include "battle.h"
#include "ui.h"
#include "chars.h"
const Char chars[CH_N] = {
    {"ВЕЛЕНА ГРОШ", 5, 0}, {"ЛОРЕНЦ ВЕЙЛЬ", 3, 0}, {"ЖМЫХ, ПОВАР", 1, 0}, {"СЭЛИЕ", 7, 0}, {"ОЗРИК НУЛЬ", 4, 0}, {"УРГА ТРИЖДЫ ПРОДАННАЯ", 3, 0}, {"СЧЕТОВОД", 0, 0}, {"КАНЦЛЕР АГАТА", 6, 0}, {"МАМАША ГРОБ", 2, 0}, {"АЭЛЬВИН", 6, 0}, {"БЕЗРОТЫЙ", 0, 0}, {"МИРА", 9, 0},
    {"ОФИЦЕР МИРОТВОРЦЕВ", 3, 0}, {"КРЕСТЬЯНКА", 6, 0}, {"СТАРОСТА", 2, 0}, {"СОЛДАТ", 3, 0}, {"ОРК", 1, 0}, {"ЭЛЬФ", 6, 0}, {"МАГИСТР", 4, 0}, {"ПРИШЛЫЙ", 0, 0}, {"ПИРАТ", 2, 0}, {"ИНКВИЗИТОР", 2, 0}, {"\"ВЕСТНИК ИСТИНЫ\"", 5, 0}, {"...", 0, 0}};
#ifdef PORT_GFX
static u8 port_id = 255, port_fr;
void port_char(u8 who, u8 fr) {
    if (port_id == who && port_fr == fr) return;
    if (port_id != who) { copy_words(&pal_panel[16], A16(PORT_PAL + who * 32), 16); }
    dma_push(A16(PORT_GFX + ((u32)who * 3 + fr) * 1152), T_PORT * 32, 576); port_id = who; port_fr = fr;
}
void port_load(u8 id) { port_id = 255; copy_words(&pal_panel[16], A16(UPORT_PAL + id * 32), 16); dma_push(A16(UPORT_GFX + (u32)id * 1152), T_PORT * 32, 576); }
#else
void port_char(u8 who, u8 fr) { (void)who; (void)fr; } void port_load(u8 id) { (void)id; }
#endif
void bark(u8 k) { (void)k; }
void blip_voice(u8 p, u8 c) { (void)p; (void)c; }
