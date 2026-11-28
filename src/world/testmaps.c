#include "bn_testmaps.h"
#include "bn_map_builder.h"
#include "bn_geom.h"
#include "core/bn_rng.h"
#include <string.h>

#define ROOM_CEIL   (-16384)   /* 1024 единиц XY × 16 */
#define DOOR_CEIL   (-12288)

static int add_sprite(bn_world *w, bn_coord x, bn_coord y, bn_coord z, uint32_t cstat,
                      int32_t picnum, int16_t stat, uint32_t ang_build, int16_t lotag)
{
    int32_t s = bn_updatesector(w, x, y, -1);
    if (s < 0) return -1;
    int32_t i = bn_sprite_insert(w, s, stat);
    if (i < 0) return -1;
    bn_sprite *sp = &w->sprites[i];
    sp->x = x; sp->y = y; sp->z = z;
    sp->cstat = (uint16_t)cstat;
    sp->picnum = picnum;
    sp->ang = bn_angle_from_build((int32_t)ang_build);
    sp->clipdist = 32;
    sp->lotag = lotag;
    return 0;
}

/* Текстура всех стен сектора начиная со стены first (контуры подряд). */
static void set_wall_pics(bn_world *w, int32_t s, int32_t first, int32_t picnum)
{
    const bn_sector *sec = &w->sectors[s];
    for (int32_t i = sec->wallptr + first; i < sec->wallptr + sec->wallnum; ++i) w->walls[i].picnum = picnum;
}

static void set_planes(bn_world *w, int32_t s, int32_t floor_pic, int32_t ceil_pic)
{
    w->sectors[s].floor.picnum = floor_pic;
    w->sectors[s].ceiling.picnum = ceil_pic;
}

static int build_testbed(bn_world *w)
{
    /* Комнаты 2048×2048, проёмы шириной 256. Порядок точек — как удобно: билдер сам
     * нормализует ориентацию. Вершины проёмов есть в обоих смежных контурах. */
    static const bn_point room_a[] = { {0,0},{2048,0},{2048,896},{2048,1152},{2048,2048},{0,2048} };
    static const bn_point pillar[] = { {768,768},{1280,768},{1280,1280},{768,1280} };
    static const bn_point door_ab[] = { {2048,896},{2560,896},{2560,1152},{2048,1152} };
    static const bn_point room_b[] = { {2560,0},{4608,0},{4608,896},{4608,1152},{4608,2048},
                                       {3712,2048},{3456,2048},{2560,2048},{2560,1152},{2560,896} };
    static const bn_point door_bc[] = { {4608,896},{5120,896},{5120,1152},{4608,1152} };
    static const bn_point room_c[] = { {5120,0},{7168,0},{7168,2048},{5120,2048},{5120,1152},{5120,896} };
    static const bn_point door_bd[] = { {3456,2048},{3712,2048},{3712,2560},{3456,2560} };
    static const bn_point room_d[] = { {2560,2560},{3456,2560},{3712,2560},{4608,2560},{4608,4608},{2560,4608} };

    int32_t s;
    /* A: колонна-остров */
    if ((s = bn_mb_begin_sector(w, ROOM_CEIL, 0)) < 0) return -1;
    if (bn_mb_add_loop(w, room_a, 6) || bn_mb_add_loop(w, pillar, 4)) return -1;
    set_planes(w, s, 1, 2);
    set_wall_pics(w, s, 6, 8);                       /* колонна — тестовый тайл «F» */
    /* проём A–B */
    if ((s = bn_mb_begin_sector(w, DOOR_CEIL, 0)) < 0 || bn_mb_add_loop(w, door_ab, 4)) return -1;
    set_planes(w, s, 7, 7);
    set_wall_pics(w, s, 0, 7);
    /* B: наклонный пол (heinum 512 ≈ 7°: у дальней стены пол ниже на 4096) */
    if ((s = bn_mb_begin_sector(w, ROOM_CEIL, 0)) < 0 || bn_mb_add_loop(w, room_b, 10)) return -1;
    w->sectors[s].floor.stat |= BN_PLANE_SLOPED;
    w->sectors[s].floor.heinum = 512;
    set_planes(w, s, 3, 2);
    set_wall_pics(w, s, 0, 5);
    w->sectors[s].lotag = 0;
    /* проём B–C */
    if ((s = bn_mb_begin_sector(w, DOOR_CEIL, 0)) < 0 || bn_mb_add_loop(w, door_bc, 4)) return -1;
    set_planes(w, s, 7, 7);
    set_wall_pics(w, s, 0, 7);
    /* C: ступень вверх, потолок ниже */
    if ((s = bn_mb_begin_sector(w, ROOM_CEIL - 1024, -1024)) < 0 || bn_mb_add_loop(w, room_c, 6)) return -1;
    set_planes(w, s, 1, 2);
    set_wall_pics(w, s, 0, 6);
    w->sectors[s].floor.shade = 8;
    w->sectors[s].visibility = 16;
    /* проём B–D (у нижней стены B пол наклонного сектора на 4096 ниже) */
    if ((s = bn_mb_begin_sector(w, DOOR_CEIL + 4096, 4096)) < 0 || bn_mb_add_loop(w, door_bd, 4)) return -1;
    set_planes(w, s, 7, 7);
    set_wall_pics(w, s, 0, 7);
    /* D: небо */
    if ((s = bn_mb_begin_sector(w, -32768, 4096)) < 0 || bn_mb_add_loop(w, room_d, 6)) return -1;
    set_planes(w, s, 5, 4);
    w->sectors[s].ceiling.stat |= BN_PLANE_PARALLAX;
    w->sectors[s].ceiling.picnum = 4;

    int32_t amb = 0;
    if (bn_mb_link_portals(w, &amb) != 6 || amb != 0) return -1;   /* 3 проёма × 2 стены */
    if (bn_world_rebuild_derived(w)) return -1;

    /* Спрайты всех типов и несколько статусов */
    if (add_sprite(w, 400, 400, 0, 0, 10, 0, 512, 0)) return -1;                          /* FACE */
    if (add_sprite(w, 1024, 300, -4096, BN_SPR_TYPE_WALL, 11, 0, 0, 0)) return -1;        /* WALL */
    if (add_sprite(w, 1024, 1700, 0, BN_SPR_TYPE_FLOOR, 12, 0, 0, 0)) return -1;          /* FLOOR */
    if (add_sprite(w, 3584, 1024, 0, BN_SPR_BLOCK, 20, 1, 1024, 0)) return -1;            /* «враг» */
    if (add_sprite(w, 6144, 1024, -1024, BN_SPR_BLOCK, 20, 2, 1536, 0)) return -1;        /* «спящий» */
    if (add_sprite(w, 3584, 3584, 4096, 0, 30, 0, 0, 7)) return -1;                       /* «предмет» */

    w->start.x = 512;
    w->start.y = 1024;
    w->start.z = -(40 << 8);
    w->start.ang = bn_angle_from_build(0);
    w->start.sector = bn_updatesector(w, w->start.x, w->start.y, -1);
    return w->start.sector >= 0 ? 0 : -1;
}

static int build_overlap(bn_world *w)
{
    /* нижний «этаж» */
    int32_t s;
    if ((s = bn_mb_begin_sector(w, -8192, 0)) < 0 || bn_mb_add_rect(w, 0, 0, 1024, 1024)) return -1;
    set_planes(w, s, 1, 2);
    set_wall_pics(w, s, 0, 5);
    /* верхний «этаж» с тем же контуром (не связан: рёбра одинаково направлены) */
    if ((s = bn_mb_begin_sector(w, -24576, -16384)) < 0 || bn_mb_add_rect(w, 0, 0, 1024, 1024)) return -1;
    set_planes(w, s, 3, 7);
    set_wall_pics(w, s, 0, 6);
    /* обычный соседний сектор справа, связан с нижним «этажом» */
    if ((s = bn_mb_begin_sector(w, -8192, 0)) < 0 || bn_mb_add_rect(w, 1024, 0, 2048, 1024)) return -1;
    set_planes(w, s, 1, 2);
    int32_t amb = 0;
    int32_t linked = bn_mb_link_portals(w, &amb);
    /* ребро x=1024 есть у обоих «этажей»: кандидатов два, связывается первый (нижний) */
    if (linked != 1 || amb != 1) return -1;
    if (bn_world_rebuild_derived(w)) return -1;
    w->start.x = 512; w->start.y = 512; w->start.z = -(40 << 8);
    w->start.ang = 0; w->start.sector = 0;
    return 0;
}

static int build_grid(bn_world *w, int32_t n)
{
    if (n < 2 || n > 120) return -1;
    bn_rng r;
    bn_rng_seed(&r, (uint64_t)n, 7u);
    const bn_coord cell = 1024;
    const bn_coord origin = -(n * cell) / 2;
    for (int32_t j = 0; j < n; ++j)
        for (int32_t i = 0; i < n; ++i) {
            bn_coord fz = (bn_coord)bn_rng_range(&r, 0, 8) * 256;
            int32_t s = bn_mb_begin_sector(w, fz - 16384, fz);
            if (s < 0) return -1;
            bn_coord x0 = origin + i * cell, y0 = origin + j * cell;
            if (bn_mb_add_rect(w, x0, y0, x0 + cell, y0 + cell)) return -1;
            set_planes(w, s, 1, 2);
            w->sectors[s].floor.shade = (int8_t)bn_rng_range(&r, 0, 12);
        }
    int32_t amb = 0;
    int32_t expect = 2 * n * (n - 1);
    if (bn_mb_link_portals(w, &amb) != expect || amb != 0) return -1;
    if (bn_world_rebuild_derived(w)) return -1;
    w->start.x = origin + cell / 2;
    w->start.y = origin + cell / 2;
    w->start.z = -(40 << 8);
    w->start.ang = 0;
    w->start.sector = 0;
    return 0;
}

int bn_testmap_build(bn_world *w, bn_testmap_id id, int32_t param)
{
    bn_world_clear(w);
    int rc;
    switch (id) {
    case BN_TESTMAP_TESTBED: rc = build_testbed(w); break;
    case BN_TESTMAP_OVERLAP: rc = build_overlap(w); break;
    case BN_TESTMAP_GRID:    rc = build_grid(w, param); break;
    default:                 rc = -1; break;
    }
    if (rc) bn_world_clear(w);
    return rc;
}

int bn_testmap_parse(const char *name, bn_testmap_id *id, int32_t *param)
{
    *param = 0;
    if (!strcmp(name, "testbed")) { *id = BN_TESTMAP_TESTBED; return 0; }
    if (!strcmp(name, "overlap")) { *id = BN_TESTMAP_OVERLAP; return 0; }
    if (!strncmp(name, "grid", 4)) {
        *id = BN_TESTMAP_GRID;
        *param = 16;
        if (name[4] == ':') {
            int32_t v = 0;
            const char *p = name + 5;
            if (!*p) return -1;
            for (; *p; ++p) {
                if (*p < '0' || *p > '9' || v > 1000) return -1;
                v = v * 10 + (*p - '0');
            }
            *param = v;
        } else if (name[4] != 0) {
            return -1;
        }
        return (*param >= 2 && *param <= 120) ? 0 : -1;
    }
    return -1;
}
