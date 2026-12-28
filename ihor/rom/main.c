/* main.c — запуск. Пока: проба боя. */
#include "battle.h"
#include "script.h"
void crash_c(u32 *f) { kputs("\nCRASH "); kputn((s32)f[0]); vdp_ctrl32(CMD_CRAM_W(0)); vdp_data(0x00E); }
static void sk_setup(void) {
    put_b(BT_HQ, SD_ME, CX(SK1_A), CY(SK1_A)); put_b(BT_REF, SD_ME, CX(SK1_A) - 1, CY(SK1_A) + 5); put_b(BT_MEAT, SD_ME, CX(SK1_A) - 4, CY(SK1_A)); put_b(BT_BARR, SD_ME, CX(SK1_A) + 5, CY(SK1_A) - 1);
    hero_place(HR_VELENA, CELL(CX(SK1_A) + 3, CY(SK1_A) + 4)); squad(SD_ME, "IIIIRRRM", CX(SK1_A) + 4, CY(SK1_A) + 4, 0); puts_n(UG_DOGS_HARV, SD_ME, CX(SK1_A) + 4, CY(SK1_A) + 6, 1);
    order(&units[unit_hi], O_HARVEST, units[unit_hi].cell, 0);
    put_b(BT_HQ, SD_E1, CX(SK1_B), CY(SK1_B)); side[SD_E1].ichor = 1500; ai_side(SD_E1, 120, 90, 6); squad(SD_E1, "IIRRQ", CX(SK1_B) - 2, CY(SK1_B) + 4, 0);
    herd(UG_N_SHEEP, 20, 34, 4); herd(UG_N_WOLF, 24, 28, 3); herd(UG_N_DEER, 12, 18, 3); herd(UG_N_CHICKEN, 14, 40, 3);
    goal_set(0, "Разбить орков"); goal_set(1, "Сберечь Велену"); hero_must = 1;
}
static void sk_script(void) {
    BEGIN(0)
    SLEEP(90);
    talk_more(); say(CH_VELENA, "Три тысячи лет назад на Твердь упал бог. Он был мёртв. Или делал вид.");
    say(CH_ZHMYH, "Главный ингредиент — уважение. Второй — глаз тролля.");
    WAIT(!side[SD_E1].nbld && !side[SD_E1].nunit); victory();
    END
}
static const Battle test = {NULL, MAP_SK1_W, MAP_SK1_H, MAP_SK1_B, MUS_CALM, SK1_A, {FC_NEUT, FC_DOGS, FC_HORDE, FC_EMP, FC_COLL, FC_EMP, FC_NEUT, FC_NEUT}, FC_NEUT, FC_DOGS, FC_HORDE, 0xFFFFFFFF, 2500, sk_setup, sk_script, "ПРОБА", NULL};
#ifdef DEBUG
extern volatile u16 dbg_boot, dbg_arg, dbg_cmd, dbg_a;
/* стенд звука: играет, что просит бот */
static void dbg_jukebox(void) {
    for (;;) {
        if (dbg_cmd == 15) { mus_restart(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 16) { sfx(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 17) { voice(dbg_a); dbg_cmd = 0; } else if (dbg_cmd == 18) { mus_fade(); dbg_cmd = 0; }
        frame_end();
    }
}
#endif
int main(void) {
    Battle b; hw_init(); z80_load(A8(Z80DRV), Z80DRV_SIZE); irq_enable(); snd_init();
#ifdef DEBUG
    frames_wait(4); if (dbg_boot == 1) dbg_jukebox();
#endif
    for (;;) { b = test; b.map_off = MAP_SK1; heroes[0].level = 1; heroes[0].on = 1; battle_run(&b); }
}
