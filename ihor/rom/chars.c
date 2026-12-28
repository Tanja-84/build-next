/* chars.c — лица: имена, портреты разговора и портреты бойцов для панели. */
#include "battle.h"
#include "ui.h"
#include "chars.h"
const Char chars[CH_N] = {
    {"ВЕЛЕНА ГРОШ", 5, 0}, {"ЛОРЕНЦ ВЕЙЛЬ", 3, 0}, {"ЖМЫХ, ПОВАР", 1, 0}, {"СЭЛИЕ", 7, 0}, {"ОЗРИК НУЛЬ", 4, 0}, {"УРГА ТРИЖДЫ ПРОДАННАЯ", 3, 0}, {"СЧЕТОВОД", 0, 0}, {"КАНЦЛЕР АГАТА", 6, 0}, {"МАМАША ГРОБ", 2, 0}, {"АЭЛЬВИН", 6, 0}, {"БЕЗРОТЫЙ", 0, 0}, {"МИРА", 9, 0},
    {"ОФИЦЕР МИРОТВОРЦЕВ", 3, 0}, {"КРЕСТЬЯНКА", 6, 0}, {"СТАРОСТА", 2, 0}, {"СОЛДАТ", 3, 0}, {"ОРК", 1, 0}, {"ЭЛЬФ", 6, 0}, {"МАГИСТР", 4, 0}, {"ПРИШЛЫЙ", 0, 0}, {"ПИРАТ", 2, 0}, {"ИНКВИЗИТОР", 2, 0}, {"\"ВЕСТНИК ИСТИНЫ\"", 5, 0}, {"...", 0, 0}};
static u8 port_id = 255, port_fr;
void port_forget(void) { port_id = 255; }
void port_char(u8 who, u8 fr) {
    if (port_id == who && port_fr == fr) return;
    if (port_id != who) copy_words(&pal_panel[16], A16(PORT_PAL + who * 32), 16);
    dma_push(A16(PORT_GFX + ((u32)who * 3 + fr) * 1152), T_PORT * 32, 576); port_id = who; port_fr = fr;
}
void port_load(u8 id, u8 fac) { /* герой — лицом, остальные — крупным планом своей же модели */
    static const u8 face[12] = {CH_VELENA, CH_ZHMYH, CH_SELIE, CH_OZRIK, CH_URGA, CH_COUNT, CH_AGATA, CH_LORENZ, CH_GROB, CH_AELVIN, CH_MUTE, CH_MIRA}; u16 i;
    port_id = 255;
    if (id >= UG_H_VELENA && id <= UG_H_MIRA) { port_char(face[id - UG_H_VELENA], 0); port_id = 255; return; }
    copy_words(&pal_panel[16], uni_pal, 16); for (i = 0; i < 3; i++) pal_panel[16 + 11 + i] = team_ramp[fac][i];
    dma_push(A16(UPORT_GFX + (u32)id * 1152), T_PORT * 32, 576);
}
void bark(u8 k) { (void)k; }
void blip_voice(u8 p, u8 c) { (void)p; (void)c; }
