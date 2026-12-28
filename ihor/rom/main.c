/* main.c — запуск, титульный круг и стенд: проверяющий может попросить любой экран, картину или миссию. */
#include "game.h"
static void crash_line(u16 y, const char *s, u16 pal) { txt8(VRAM_PLANE_A, (u16)(20 - (slen(s) >> 1)), y, s, pal); }
void crash_c(u32 *f) { /* упали: всё остановить, честно сказать и предложить начать с титула */
    static const char hx[] = "0123456789ABCDEF"; const u16 *w = (const u16 *)(const void *)(f + 1); char s[40], *d; u16 k, n = (u16)f[0]; u32 pc;
    kputs("\nCRASH "); kputn(n); if (n == 2 || n == 3) w += 4;                 /* у сбоя адреса кадр длиннее: сперва шина, адрес и команда */
    pc = ((u32)w[1] << 16) | w[2]; (void)vdp_stat(); split_off(); pal_split = 0; txt_blank = 0; txt_font = T_FONT; z80_stop(); hw_init(); font_load(0);
    vdp_ctrl32(CMD_CRAM_W(0)); vdp_data(0x004); vdp_ctrl32(CMD_CRAM_W(4)); vdp_data(0xEEE); vdp_ctrl32(CMD_CRAM_W(36)); vdp_data(0x68A); vdp_ctrl32(CMD_CRAM_W(52)); vdp_data(0x0CE);
    crash_line(8, "МИР СЛОМАЛСЯ", 3); crash_line(11, "ЭТО НЕ СЮЖЕТ. ЭТО ОШИБКА В ПРОГРАММЕ.", 0); crash_line(13, "СОХРАНЕНИЯ ЦЕЛЫ.", 0); crash_line(16, "START — НАЧАТЬ С ТИТУЛА", 3);
    d = fmt_s(s, "СБОЙ "); d = fmt_u(d, n); d = fmt_s(d, "  АДРЕС "); for (k = 8; k--;) *d++ = hx[(pc >> (k * 4)) & 15]; *d = 0; crash_line(20, s, 2);
    vdp_ctrl(0x8174); pad_down = 0; mouse_down = 0;
    do { while (vdp_stat() & 8) {} while (!(vdp_stat() & 8)) {} input_poll(); } while (!(pad_down & (K_START | K_A)) && !(mouse_down & MB_L));
    __asm__ volatile("move.w #0x2700,%sr\n\tmovea.l 0.w,%sp\n\tjmp _start");
}
#ifdef DEBUG
extern volatile u16 dbg_boot, dbg_arg, dbg_cmd, dbg_a;
static void dbg_jukebox(void) {
    for (;;) {
        if (dbg_cmd == 15) { mus_restart(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 16) { sfx(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 17) { voice(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 18) { mus_fade(); dbg_cmd = 0; }
        frame_end();
    }
}
static void dbg_give(u8 m) { u8 i; game_new(); g.magic = 1; for (i = 0; i < 12; i++) ingr[i] = 3; g.mission = m; g.gold = 900; g.recipes = 0x55; for (i = 0; i < NHERO; i++) { heroes[i].on = i == 0 || (i == 1 && m > 1) || (i == 2 && m > 2) || (i == 3 && m > 6) || (i == 4 && m > 9) || (i == 5 && m > 7); heroes[i].level = (u8)(heroes[i].on ? 1 + m * 2 / 3 : 0); } g.flags = 0xFFFF & ~GF_CHEAT; }
static void dbg_start(void) {
    u16 a = dbg_arg;
    switch (dbg_boot) {
    case 1: dbg_jukebox(); break;
    case 2: for (;;) { pic_show((u8)(a & 127), (u16)((a >> 8) | (a & 128 ? PF_FLAME : 0))); while (dbg_arg == a) pic_frames(1); a = dbg_arg; }
    case 3: for (;;) { u8 h = (u8)(a >> 8); dbg_give((u8)a); if (h & 128) { g.flags = h & 31; difficulty = (h >> 5) & 3; } /* ветки сюжета и сложность — старшим байтом */ { Battle b = *missions[a & 255].b; dbg_cmd = 0; dbg_a = battle_run(&b); } }
    case 4: dbg_give((u8)(a >> 8)); for (;;) switch (a & 255) {
        case 0: intro(); break; case 1: map_screen(g.mission); break; case 2: news_screen(g.mission); break; case 3: camp(); break; case 4: codex_screen(); break; case 5: result_screen(g.mission); break; case 6: defeat_screen(); break; case 7: g.end = (u8)(a >> 13); g.flags = (a >> 8) & 24; ending(); break; case 8: credits(); break;
        case 9: cauldron(); break; case 10: market(); break; case 11: options_screen(); break; case 12: slot_screen(0); break; case 13: diff_screen(); break; case 14: skirmish(); break; case 15: quest_run(g.mission); break; case 16: missions[g.mission].brief(); cine_close(); break; case 17: if (missions[g.mission].after) missions[g.mission].after(); cine_close(); break; case 18: campaign(); break; case 19: reel_show(g.mission); break; case 20: parade(); break; }
    }
}
#endif
int main(void) {
    hw_init(); z80_load(A8(Z80DRV), Z80DRV_SIZE); irq_enable(); snd_init(); opts_load();
#ifdef DEBUG
    frames_wait(4); if (dbg_boot) dbg_start();
#endif
    logo_screen();
    for (;;) switch (title_screen()) {
        case 0: if (slot_screen(1)) { save_get(g_slot); campaign(); } break;
        case 1: if (slot_screen(0) && diff_screen()) { game_new(); intro(); campaign(); } break;
        case 2: skirmish(); break;
        case 3: codex_screen(); break;
        case 4: options_screen(); break;
        default: { static u8 n; if (n++ & 1) { say_auto = 260; intro(); say_auto = 0; } else reel_show((u8)(n >> 1)); break; }      /* никто не играет: то кинохроника, то вступление */
    }
}
