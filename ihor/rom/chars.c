/* chars.c — лица: имена, портреты разговора и портреты бойцов для панели. */
#include "battle.h"
#include "ui.h"
#include "chars.h"
#include "hero.h"
const Char chars[CH_N] = {
    {"ВЕЛЕНА ГРОШ", 0, 1}, {"ЛОРЕНЦ ВЕЙЛЬ", -6, 0}, {"ЖМЫХ, ПОВАР", -13, 0}, {"СЭЛИЕ", 7, 1}, {"ОЗРИК НУЛЬ", 2, 0}, {"УРГА ТРИЖДЫ ПРОДАННАЯ", -5, 1}, {"СЧЕТОВОД", -7, 2}, {"КАНЦЛЕР АГАТА", 4, 1}, {"МАМАША ГРОБ", -8, 1}, {"АЭЛЬВИН", 3, 1}, {"БЕЗРОТЫЙ", -12, 3}, {"МИРА", 12, 1},
    {"ОФИЦЕР МИРОТВОРЦЕВ", -4, 0}, {"КРЕСТЬЯНКА", 5, 1}, {"СТАРОСТА", -2, 0}, {"СОЛДАТ", -3, 0}, {"ОРК", -11, 0}, {"ЭЛЬФ", 2, 1}, {"МАГИСТР", 3, 0}, {"ПРИШЛЫЙ", 0, 2}, {"ПИРАТ", -7, 0}, {"ИНКВИЗИТОР", -9, 0}, {"\"ВЕСТНИК ИСТИНЫ\"", 2, 1}, {"...", -19, 3}};
static u8 port_id = 255, port_fr;
void port_forget(void) { port_id = 255; }
void port_char(u8 who, u8 fr) {
    if ((port_id == who && port_fr == fr) || dma_room() < 576) return;       /* гашение занято: попросят ещё раз */
    if (port_id != who) copy_words(&pal_panel[16], A16(PORT_PAL + who * 32), 16);
    dma_push(A16(PORT_GFX + ((u32)who * 3 + fr) * 1152), T_PORT * 32, 576); port_id = who; port_fr = fr;
}
u8 port_load(u8 id, u8 fac) { /* герой — лицом, остальные — крупным планом своей же модели; 0 — нет места в гашении */
    static const u8 face[12] = {CH_VELENA, CH_ZHMYH, CH_SELIE, CH_OZRIK, CH_URGA, CH_COUNT, CH_AGATA, CH_LORENZ, CH_GROB, CH_AELVIN, CH_MUTE, CH_MIRA}; u16 i;
    if (dma_room() < 576) return 0;
    port_id = 255;
    if (id >= UG_H_VELENA && id <= UG_H_MIRA) { port_char(face[id - UG_H_VELENA], 0); port_id = 255; return 1; }
    copy_words(&pal_panel[16], uni_pal, 16); for (i = 0; i < 3; i++) pal_panel[16 + 11 + i] = team_ramp[fac][i];
    dma_push(A16(UPORT_GFX + (u32)id * 1152), T_PORT * 32, 576); return 1;
}
/* отклик отряда: говорит первый выделенный; герой — своим голосом, боец — голосом своей армии */
void bark(u8 k) {
    static u32 next; static u8 last[4]; const u8 *e; u16 i; u8 g = 255, n, v;
    if (!sel_n || (voice_busy() && k != 3) || (k && k != 3 && (s32)(b_frame - next) < 0)) return;
    for (i = 1; i <= unit_hi; i++) if (units[i].sel && ALIVE(&units[i])) { u8 f = UTYPE(&units[i])->fac; if (units[i].hero && units[i].hero <= NHERO) { g = (u8)(5 + units[i].hero); break; } if (g == 255 && f < FC_NEUT && !(UTYPE(&units[i])->fl & UF_BEAST)) g = f; }
    if (g == 255) return;
    e = A8(BARKS) + g * 8 + k * 2; n = e[1]; v = (u8)rnd_n(n); if (n > 1 && v == last[k]) v = (u8)((v + 1) % n);
    last[k] = v; voice((u16)(e[0] + v)); next = b_frame + 150;
}
void bark_of(u8 g, u8 k) { const u8 *e = A8(BARKS) + g * 8 + k * 2; if (e[1]) voice((u16)(e[0] + rnd_n(e[1]))); }      /* g: армия 0..5, герой 6.. */
/* лепет под текст: высота гуляет вместе с буквами, у каждого лица свой тембр */
void blip_voice(u8 who, u8 c) { static const s8 hop[8] = {0, 2, -1, 3, 0, -2, 1, 4}; if (c <= ' ') return; sfx_tr((u16)(SFX_TALK0 + chars[who].timbre), (s8)(chars[who].pitch + hop[c & 7])); }
