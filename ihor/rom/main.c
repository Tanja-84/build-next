/* main.c — запуск, титульный круг и стенд: проверяющий может попросить любой экран, картину или миссию. */
#include "game.h"
void crash_c(u32 *f) { /* упали: красный экран и адреса — лучше, чем тишина */
    char s[12]; u16 i, k; static const char hx[] = "0123456789ABCDEF"; kputs("\nCRASH "); kputn((s32)f[0]);
    vdp_ctrl(0x8174); vdp_ctrl32(CMD_CRAM_W(0)); vdp_data(0x004); vdp_ctrl32(CMD_CRAM_W(4)); vdp_data(0xEEE);
    for (i = 0; i < 4; i++) { u32 v = f[i]; for (k = 0; k < 8; k++) { s[7 - k] = hx[v & 15]; v >>= 4; } s[8] = 0; txt8(VRAM_PLANE_A, 4, (u16)(4 + i), s, 0); txt8(VRAM_WINDOW, 4, (u16)(4 + i), s, 0); }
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
    case 2: for (;;) { pic_show((u8)(a & 255), (u16)((a >> 8) << 1)); while (dbg_arg == a) pic_frames(1); a = dbg_arg; }
    case 3: for (;;) { u8 h = (u8)(a >> 8); dbg_give((u8)a); if (h & 128) { g.flags = h & 31; difficulty = (h >> 5) & 3; } /* ветки сюжета и сложность — старшим байтом */ { Battle b = *missions[a & 255].b; dbg_cmd = 0; dbg_a = battle_run(&b); } }
    case 4: dbg_give((u8)(a >> 8)); for (;;) switch (a & 255) {
        case 0: intro(); break; case 1: map_screen(g.mission); break; case 2: news_screen(g.mission); break; case 3: camp(); break; case 4: codex_screen(); break; case 5: result_screen(g.mission); break; case 6: defeat_screen(); break; case 7: g.end = (u8)(a >> 13); g.flags = (a >> 8) & 24; ending(); break; case 8: credits(); break;
        case 9: cauldron(); break; case 10: market(); break; case 11: options_screen(); break; case 12: slot_screen(0); break; case 13: diff_screen(); break; case 14: skirmish(); break; case 15: quest_run(g.mission); break; case 16: missions[g.mission].brief(); cine_close(); break; case 17: if (missions[g.mission].after) missions[g.mission].after(); cine_close(); break; case 18: campaign(); break; }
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
        default: intro(); break;
    }
}
