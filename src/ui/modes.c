/*
 * modes.c — режимы главного меню (bn_modes.h). Порядок — порядок пунктов в Games. DEVLOG #066 (автор): первой —
 * игра на «срезе» с шагоходами (название пульсирует белым и красным; 10 секунд не трогать клавиатуру — отсчёт, и
 * дальше играет бот, клавиша — управление снова ваше), «срез» без шагоходов как игра убран (его проходит бот, на нём
 * учит редактор); показы, сеть, «Мастерская» и редактор; последним — «уровень строит себя».
 */
#include "bn_modes.h"
#include <stddef.h>
#include <string.h>

static const bn_game_mode k_modes[] = {
    { "strider", "PLAY THE LEVEL STRIDER", "the slice with strider robots - 10 s without keys or mouse: the bot plays",
      "--mod @/mods/strider --autoplay 10", "--mod /mods/strider --autoplay 10", 1 },
    { "slice", "Bot plays the level", "the bot walks the vertical slice and fights - press a key to take over",
      "--walkthrough --takeover", "--walkthrough --takeover", 0 },
    { "portals", "Portals tour", "a house of three floors, a booth bigger inside, water - press a key to take over",
      "--testmap portals --walkthrough --takeover", "--testmap portals --walkthrough --takeover", 0 },
    { "voxels", "Voxel gallery", "voxel models and a mirror - a key or the mouse: walk there with your guns, n - fly",
      "--testmap voxels --cam 2048,2350,-7000,1536,-30 --orbit", "--testmap voxels --cam 2048,2350,-7000,1536,-30 --orbit", 0 },
    { "net", "Network: 4 players in one window", "you and three bots, lockstep over a simulated network",
      "--net-local 4 --net-lat 30 --net-jitter 20 --walkthrough --takeover",
      "--net-local 4 --net-lat 30 --net-jitter 20 --walkthrough --takeover", 0 },
    { "netgame", "Network game: host or join", "play with other computers on your network (udp)", "", NULL, 0 },
    { "tutor", "Workshop: learn the level editor", "lessons from the first room to floors and portals, then an exam",
      "--tutorial", "--tutorial", 0 },
    { "editor", "Level editor", "the portals map in the editor - f1 shows every key, f9 plays it, f10 - menu",
      "--edit --testmap portals", "--edit --testmap portals", 0 },
    { "build", "Level builds itself", "a robot draws the level in the editor, then the bot plays it - a key: you play",
      "--edit --new-map --edit-macro @/slice.journal --macro-speed 4 --walkthrough --takeover",
      "--edit --new-map --edit-macro /macro.txt --macro-speed 4 --walkthrough --takeover", 0 },
};

int32_t bn_modes_count(void) { return (int32_t)(sizeof k_modes / sizeof k_modes[0]); }

const bn_game_mode *bn_modes_get(int32_t i) { return i >= 0 && i < bn_modes_count() ? &k_modes[i] : NULL; }

int32_t bn_modes_find(const char *id)
{
    for (int32_t i = 0; id && i < bn_modes_count(); ++i) if (!strcmp(k_modes[i].id, id)) return i;
    return -1;
}

int bn_modes_available(const bn_game_mode *m, int32_t web) { return m && (web ? m->web != NULL : m->native != NULL); }
