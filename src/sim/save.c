/*
 * save.c — сохранение и загрузка игры (см. bn_save.h).
 *
 * Каждая структура описана одной функцией io_*: она и пишет, и читает свои поля (sio — направление).
 * Порядок полей — как в объявлении структуры.
 */
#include "bn_save.h"
#include <stdlib.h>
#include <string.h>
#include "bn_scripts.h"
#include "core/bn_hash.h"
#include "world/bn_geom.h"

/* Новое поле в этих структурах — допишите его в io_* ниже и увеличьте BN_SAVE_SIM_VERSION.
 * Размеры одинаковы на x86-64 (gcc, clang, MSVC, MinGW) и wasm32. */
#define BN_SAVE_SIZE(t, n) _Static_assert(sizeof(t) == (n), "state changed: update save.c and BN_SAVE_SIM_VERSION")
BN_SAVE_SIZE(bn_player_tuning, 136);
BN_SAVE_SIZE(bn_player, 104);   /* DEVLOG #050: water_dz занял выравнивание — размер тот же */
BN_SAVE_SIZE(bn_pgame, 252);   /* M15: mag, action, action_t, shot_t, shots, melee_hit; M15.8: 12 слотов, заряжание; #059: захват; #060: aim_t; #061: холодное оружие; #062: захват за ногу */
BN_SAVE_SIZE(bn_actor, 120);   /* DEVLOG #059: timer3, mode */
BN_SAVE_SIZE(bn_fx, 100);
BN_SAVE_SIZE(bn_anim, 20);
BN_SAVE_SIZE(bn_mvert, 12);
BN_SAVE_SIZE(bn_game, 779344);   /* M15.4: события длиннее (BN_EV_FX) — выход тика, в сохранение не входит; M15.8, #059: bn_pgame, bn_actor длиннее; #060: act_keep — выход кадра */
BN_SAVE_SIZE(bn_plane, 24);
BN_SAVE_SIZE(bn_sector, 68);
BN_SAVE_SIZE(bn_wall, 52);
BN_SAVE_SIZE(bn_sprite, 64);
BN_SAVE_SIZE(bn_portal, 28);
BN_SAVE_SIZE(bn_spawn, 20);
BN_SAVE_SIZE(bn_bbox, 16);
BN_SAVE_SIZE(bn_rng, 16);

static const char k_magic[8] = { 'B', 'N', 'S', 'A', 'V', 'E', 0, 0 };
#define HEADER_MIN (8 + 4 + 4 + 8 + 8 + 4 + 4 + 4)

/* ---- поле туда и обратно ---- */
typedef struct { bn_wbuf *w; bn_rbuf *r; } sio;

static void fu8(sio *io, uint8_t *v)   { if (io->w) bn_wbuf_u8(io->w, *v); else *v = bn_rbuf_u8(io->r); }
static void fi8(sio *io, int8_t *v)    { if (io->w) bn_wbuf_u8(io->w, (uint8_t)*v); else *v = bn_rbuf_i8(io->r); }
static void fu16(sio *io, uint16_t *v) { if (io->w) bn_wbuf_u16(io->w, *v); else *v = bn_rbuf_u16(io->r); }
static void fi16(sio *io, int16_t *v)  { if (io->w) bn_wbuf_i16(io->w, *v); else *v = bn_rbuf_i16(io->r); }
static void fu32(sio *io, uint32_t *v) { if (io->w) bn_wbuf_u32(io->w, *v); else *v = bn_rbuf_u32(io->r); }
static void fi32(sio *io, int32_t *v)  { if (io->w) bn_wbuf_i32(io->w, *v); else *v = bn_rbuf_i32(io->r); }
static void fu64(sio *io, uint64_t *v)
{
    if (io->w) { bn_wbuf_u32(io->w, (uint32_t)*v); bn_wbuf_u32(io->w, (uint32_t)(*v >> 32)); return; }
    const uint64_t lo = bn_rbuf_u32(io->r);
    *v = lo | (uint64_t)bn_rbuf_u32(io->r) << 32;
}
static void fi64(sio *io, int64_t *v)
{
    uint64_t u = (uint64_t)*v;
    fu64(io, &u);
    *v = (int64_t)u;
}

/* ---- структуры ---- */
static void io_tuning(sio *io, bn_player_tuning *t)
{
    fi32(io, &t->radius); fi32(io, &t->stand_height); fi32(io, &t->crouch_height);
    fi32(io, &t->stand_eye); fi32(io, &t->crouch_eye); fi32(io, &t->step);
    fi64(io, &t->walk); fi64(io, &t->run); fi64(io, &t->crouch); fi64(io, &t->swim);
    fi64(io, &t->ground_accel); fi64(io, &t->air_accel); fi64(io, &t->water_accel);
    fi64(io, &t->gravity); fi64(io, &t->water_gravity);
    fi64(io, &t->jump); fi64(io, &t->swim_up); fi64(io, &t->jetpack); fi64(io, &t->max_fall);
    fi32(io, &t->crouch_rate);
}

static void io_player(sio *io, bn_player *p)
{
    fi64(io, &p->x_q8); fi64(io, &p->y_q8); fi64(io, &p->z_q8);
    fi64(io, &p->vx_q8); fi64(io, &p->vy_q8); fi64(io, &p->vz_q8);
    fu32(io, &p->ang); fi32(io, &p->horiz); fi32(io, &p->sector);
    fi32(io, &p->height); fi32(io, &p->eye); fi32(io, &p->view_dz); fi32(io, &p->water_dz);
    fu32(io, &p->flags); fu32(io, &p->prev_buttons); fu32(io, &p->teleports);
    fi32(io, &p->use_wall); fi32(io, &p->use_sector); fi32(io, &p->use_sprite);
    fi32(io, &p->body);
}

static void io_pgame(sio *io, bn_pgame *g)
{
    fi32(io, &g->health); fi32(io, &g->armor);
    for (int k = 0; k < BN_WPN_MAX; ++k) fi32(io, &g->ammo[k]);
    fu32(io, &g->weapons); fi32(io, &g->weapon); fi32(io, &g->fire_timer); fi32(io, &g->fire_anim);
    fu32(io, &g->keys); fi32(io, &g->dead); fi32(io, &g->hurt); fi32(io, &g->bonus); fi32(io, &g->quake);
    fi32(io, &g->last_sector); fi32(io, &g->tp_lock); fi32(io, &g->swim); fi32(io, &g->swim_t);
    fi32(io, &g->kills); fi32(io, &g->secrets);
    fu32(io, &g->prev_buttons);
    for (int k = 0; k < BN_WPN_MAX; ++k) fi32(io, &g->mag[k]);     /* M15 (sim 3): магазин и действия рук */
    fi32(io, &g->action); fi32(io, &g->action_t); fi32(io, &g->shot_t); fi32(io, &g->shots); fi32(io, &g->melee_hit);
    fi32(io, &g->shell_stop); fi32(io, &g->shell_pump);              /* M15.8 (sim 4) */
    fi32(io, &g->grab_by); fi32(io, &g->grab_spr); fi32(io, &g->grab_t);   /* DEVLOG #059 (sim 5): захват */
    fi32(io, &g->grab_need); fi32(io, &g->grab_prog); fi32(io, &g->grab_bite); fi32(io, &g->grab_push);
    fu32(io, &g->grab_free);
    fi32(io, &g->aim_t);                                                    /* DEVLOG #060 (sim 6): прицеливание */
    fi32(io, &g->hold_t); fi32(io, &g->combo); fi32(io, &g->queued);        /* DEVLOG #061 (sim 7): холодное оружие */
    fi32(io, &g->gun);
    fi32(io, &g->grab_leg);                                                 /* DEVLOG #062 (sim 8): захват за ногу */
}

static void io_actor(sio *io, bn_actor *a)
{
    fi32(io, &a->sprite); fu8(io, &a->kind); fu8(io, &a->state); fu16(io, &a->flags);
    fi32(io, &a->health); fi32(io, &a->timer); fi32(io, &a->timer2); fi32(io, &a->owner); fi32(io, &a->target);
    fi64(io, &a->x_q8); fi64(io, &a->y_q8); fi64(io, &a->z_q8);
    fi64(io, &a->vx_q8); fi64(io, &a->vy_q8); fi64(io, &a->vz_q8);
    fu32(io, &a->born); fi32(io, &a->gx); fi32(io, &a->gy); fi32(io, &a->cooldown); fi32(io, &a->unseen);
    fi32(io, &a->wander); fi32(io, &a->wander_ang);
    fi32(io, &a->timer3); fi32(io, &a->mode);                         /* DEVLOG #059 (sim 5) */
}

static void io_fx(sio *io, bn_fx *f)
{
    fu8(io, &f->type); fu8(io, &f->state); fu16(io, &f->flags); fi16(io, &f->channel); fi16(io, &f->key);
    fi32(io, &f->switch_only); fi32(io, &f->sector); fi32(io, &f->sprite);
    fi32(io, &f->timer); fi32(io, &f->delay); fi32(io, &f->speed);
    fi32(io, &f->p0); fi32(io, &f->p1); fi32(io, &f->p2); fi32(io, &f->p3);
    fi32(io, &f->pos); fi32(io, &f->goal); fi32(io, &f->pivot_x); fi32(io, &f->pivot_y);
    fi32(io, &f->dir_x); fi32(io, &f->dir_y); fi32(io, &f->vfirst); fi32(io, &f->vcount);
    fi32(io, &f->sfirst); fi32(io, &f->scount); fi32(io, &f->link); fi32(io, &f->dx); fi32(io, &f->dy);
}

static void io_anim(sio *io, bn_anim *a)
{
    fi32(io, &a->sector); fi32(io, &a->plane); fi32(io, &a->goal); fi32(io, &a->vel); fi32(io, &a->fx);
}

static void io_mvert(sio *io, bn_mvert *m) { fi32(io, &m->wall); fi32(io, &m->x0); fi32(io, &m->y0); }

static void io_plane(sio *io, bn_plane *p)
{
    fi32(io, &p->z); fi16(io, &p->heinum); fu16(io, &p->stat); fi32(io, &p->picnum);
    fi8(io, &p->shade); fu8(io, &p->pal); fu16(io, &p->xpan); fu16(io, &p->ypan); fi32(io, &p->portal);
}

static void io_sector(sio *io, bn_sector *s)
{
    fi32(io, &s->wallptr); fi32(io, &s->wallnum);
    io_plane(io, &s->ceiling); io_plane(io, &s->floor);
    fu8(io, &s->visibility); fu8(io, &s->flags); fi16(io, &s->lotag); fi16(io, &s->hitag); fi32(io, &s->extra);
}

static void io_wall(sio *io, bn_wall *l)
{
    fi32(io, &l->x); fi32(io, &l->y); fi32(io, &l->point2); fi32(io, &l->nextwall); fi32(io, &l->nextsector);
    fu16(io, &l->cstat); fi32(io, &l->picnum); fi32(io, &l->overpicnum);
    fi8(io, &l->shade); fu8(io, &l->pal); fu8(io, &l->xrepeat); fu8(io, &l->yrepeat);
    fu16(io, &l->xpan); fu16(io, &l->ypan); fi32(io, &l->portal);
    fi16(io, &l->lotag); fi16(io, &l->hitag); fi32(io, &l->extra);
}

static void io_sprite(sio *io, bn_sprite *sp)
{
    fi32(io, &sp->x); fi32(io, &sp->y); fi32(io, &sp->z); fu16(io, &sp->cstat); fi32(io, &sp->picnum);
    fi8(io, &sp->shade); fu8(io, &sp->pal); fu8(io, &sp->clipdist); fu8(io, &sp->xrepeat); fu8(io, &sp->yrepeat);
    fi8(io, &sp->xoffset); fi8(io, &sp->yoffset); fi32(io, &sp->sectnum); fi16(io, &sp->statnum);
    fu32(io, &sp->ang); fi32(io, &sp->owner); fi32(io, &sp->xvel); fi32(io, &sp->yvel); fi32(io, &sp->zvel);
    fi16(io, &sp->lotag); fi16(io, &sp->hitag); fi32(io, &sp->extra);
}

static void io_portal(sio *io, bn_portal *p)
{
    fi32(io, &p->dst_sector); fi32(io, &p->dst_wall); fi32(io, &p->dx); fi32(io, &p->dy); fi32(io, &p->dz);
    fu32(io, &p->rot); fu16(io, &p->flags);
}

static void io_spawn(sio *io, bn_spawn *p)
{
    fi32(io, &p->x); fi32(io, &p->y); fi32(io, &p->z); fu32(io, &p->ang); fi32(io, &p->sector);
}

static void io_bbox(sio *io, bn_bbox *b) { fi32(io, &b->x0); fi32(io, &b->y0); fi32(io, &b->x1); fi32(io, &b->y1); }

/* Размеры записей в файле (не sizeof: без выравнивания) — меряются записью нулевой структуры. */
typedef struct { size_t tuning, player, pgame, actor, fx, anim, mvert, sector, wall, sprite, portal, spawn, bbox; } rec_sizes;

static void measure(rec_sizes *z)
{
    static bn_player_tuning t; static bn_player p; static bn_pgame g; static bn_actor a; static bn_fx f;
    static bn_anim an; static bn_mvert m; static bn_sector se; static bn_wall wl; static bn_sprite sp;
    static bn_portal po; static bn_spawn sw; static bn_bbox bb;
    bn_wbuf b;
    bn_wbuf_init(&b);
    sio io = { &b, NULL };
    size_t at = 0;
#define M(field, call) do { call; z->field = b.size - at; at = b.size; } while (0)
    M(tuning, io_tuning(&io, &t)); M(player, io_player(&io, &p)); M(pgame, io_pgame(&io, &g));
    M(actor, io_actor(&io, &a)); M(fx, io_fx(&io, &f)); M(anim, io_anim(&io, &an)); M(mvert, io_mvert(&io, &m));
    M(sector, io_sector(&io, &se)); M(wall, io_wall(&io, &wl)); M(sprite, io_sprite(&io, &sp));
    M(portal, io_portal(&io, &po)); M(spawn, io_spawn(&io, &sw)); M(bbox, io_bbox(&io, &bb));
#undef M
    bn_wbuf_free(&b);
}

/* ---- части ---- */
#define SIM_FIXED (4 + 4 + 8 + 8 + 8 + 4)

static void io_sim(sio *io, bn_sim_state *s)
{
    fu32(io, &s->tick); fu32(io, &s->nplayers);
    fu64(io, &s->rng.state); fu64(io, &s->rng.inc);
    fu64(io, &s->input_digest); fu32(io, &s->last_roll);
    io_tuning(io, &s->tuning);
}

/* Мир. Спрайты — до sprite_hiwater, их списки — до него включительно (слот hiwater связан со
 * свободными перед ним). Дальше слоты не тронуты с загрузки карты: свободны и связаны по порядку,
 * как после bn_world_clear. В конце — зоны досягаемости секторов (sect_reach): эффекты расширяют их
 * для движущихся секторов, по ним строится сетка поиска, поэтому это состояние, а не производное. */
typedef struct { int32_t nsect, nwall, nport, used, hw; } wrld_head;

static int32_t links_of(int32_t hw) { return hw < BN_MAXSPRITES ? hw + 1 : hw; }

static void io_world_head(sio *io, wrld_head *h)
{
    fi32(io, &h->nsect); fi32(io, &h->nwall); fi32(io, &h->nport); fi32(io, &h->used); fi32(io, &h->hw);
}

static void io_world_body(sio *io, bn_world *w, const wrld_head *h)
{
    io_spawn(io, &w->start);
    for (int32_t i = 0; i < h->nsect; ++i) io_sector(io, &w->sectors[i]);
    for (int32_t i = 0; i < h->nwall; ++i) io_wall(io, &w->walls[i]);
    for (int32_t i = 0; i < h->nport; ++i) io_portal(io, &w->portals[i]);
    for (int32_t i = 0; i < h->nsect; ++i) fi32(io, &w->head_sect[i]);
    for (int32_t i = 0; i <= BN_MAXSTATUS; ++i) fi32(io, &w->head_stat[i]);
    for (int32_t i = 0; i < h->hw; ++i) io_sprite(io, &w->sprites[i]);
    const int32_t n = links_of(h->hw);
    for (int32_t i = 0; i < n; ++i) {
        fi32(io, &w->prev_sect[i]); fi32(io, &w->next_sect[i]);
        fi32(io, &w->prev_stat[i]); fi32(io, &w->next_stat[i]);
    }
}

static void io_world_reach(sio *io, bn_world *w, const wrld_head *h)
{
    for (int32_t i = 0; i < h->nsect; ++i) io_bbox(io, &w->sect_reach[i]);
}

static size_t world_size(const rec_sizes *z, const wrld_head *h)
{
    return z->spawn + z->sector * (size_t)h->nsect + z->wall * (size_t)h->nwall + z->portal * (size_t)h->nport +
           4 * (size_t)h->nsect + 4 * (BN_MAXSTATUS + 1) + z->sprite * (size_t)h->hw +
           16 * (size_t)links_of(h->hw) + z->bbox * (size_t)h->nsect;
}

/* Игровой слой: сначала все счётчики (по ним проверяется длина части), потом массивы. Хвосты массивов
 * за счётчиками — как после bn_game_reset: актёры, эффекты и вершины только добавляются в конец,
 * actor_of за sprite_hiwater — −1. Выход тика (события, подмена для интерполяции) не сохраняется:
 * следующий тик заполнит его заново. */
typedef struct { int32_t nwall, nsect, nspr, nact, nfx, nmv, nms; } game_head;

static void io_game_head(sio *io, game_head *h)
{
    fi32(io, &h->nwall); fi32(io, &h->nsect); fi32(io, &h->nspr);
    fi32(io, &h->nact); fi32(io, &h->nfx); fi32(io, &h->nmv); fi32(io, &h->nms);
}

static void io_game_body(sio *io, bn_game *g, const game_head *h)
{
    fi32(io, &g->active); fu32(io, &g->tick);
    for (int p = 0; p < BN_MAX_PLAYERS; ++p) io_pgame(io, &g->pl[p]);
    for (int32_t i = 0; i < h->nact; ++i) io_actor(io, &g->actors[i]);
    for (int32_t i = 0; i < h->nfx; ++i) io_fx(io, &g->fx[i]);
    for (int32_t i = 0; i < BN_GAME_MAX_ANIMS; ++i) io_anim(io, &g->anims[i]);
    for (int32_t i = 0; i < h->nmv; ++i) io_mvert(io, &g->mverts[i]);
    for (int32_t i = 0; i < h->nms; ++i) fi32(io, &g->msect[i]);
    for (int32_t i = 0; i < h->nwall; ++i) fi8(io, &g->wall_shade0[i]);
    for (int32_t i = 0; i < h->nsect; ++i) { fi8(io, &g->sect_shade0[i][0]); fi8(io, &g->sect_shade0[i][1]); }
    fi32(io, &g->kills_total); fi32(io, &g->secrets_total); fu32(io, &g->level_done);
    fi32(io, &g->restart); fu32(io, &g->overflow);
    for (int32_t i = 0; i < h->nspr; ++i) fi16(io, &g->actor_of[i]);
}

static size_t game_size(const rec_sizes *z, const game_head *h)
{
    return 8 + z->pgame * BN_MAX_PLAYERS + z->actor * (size_t)h->nact + z->fx * (size_t)h->nfx +
           z->anim * BN_GAME_MAX_ANIMS + z->mvert * (size_t)h->nmv + 4 * (size_t)h->nms +
           (size_t)h->nwall + 2 * (size_t)h->nsect + 20 + 2 * (size_t)h->nspr;
}

/* ---- запись ---- */
static size_t chunk_begin(bn_wbuf *b, const char id[4])
{
    bn_wbuf_bytes(b, id, 4);
    const size_t at = b->size;
    bn_wbuf_u32(b, 0);
    return at;
}
static void chunk_end(bn_wbuf *b, size_t at) { bn_wbuf_patch_u32(b, at, (uint32_t)(b->size - at - 4)); }

int bn_save_write(const bn_sim_state *cs, uint64_t content, const char *label, bn_wbuf *out)
{
    /* io_* берут неконстантные указатели (одна функция на оба направления); при записи они только читают */
    bn_sim_state *s = (bn_sim_state *)(uintptr_t)cs;
    bn_world *w = s->world;
    if (!w || !s->game.active || s->nplayers < 1 || s->nplayers > BN_MAX_PLAYERS) return BN_SAVE_ERR_FORMAT;
    sio io = { out, NULL };
    uint64_t h = bn_sim_hash(s);
    uint32_t ver = BN_SAVE_VERSION, simver = BN_SAVE_SIM_VERSION;
    bn_wbuf_bytes(out, k_magic, 8);
    fu32(&io, &ver); fu32(&io, &simver); fu64(&io, &content); fu64(&io, &h);
    fu32(&io, &s->tick); fu32(&io, &s->nplayers);
    size_t ll = label ? strlen(label) : 0;
    if (ll > BN_SAVE_LABEL_MAX) ll = BN_SAVE_LABEL_MAX;
    bn_wbuf_u32(out, (uint32_t)ll);
    if (ll) bn_wbuf_bytes(out, label, ll);

    size_t c = chunk_begin(out, "SIM ");
    io_sim(&io, s);
    chunk_end(out, c);

    c = chunk_begin(out, "PLAY");
    for (uint32_t p = 0; p < s->nplayers; ++p) io_player(&io, &s->players[p]);
    chunk_end(out, c);

    wrld_head wh = { w->numsectors, w->numwalls, w->numportals, w->sprites_used, w->sprite_hiwater };
    c = chunk_begin(out, "WRLD");
    io_world_head(&io, &wh);
    io_world_body(&io, w, &wh);
    io_world_reach(&io, w, &wh);
    chunk_end(out, c);

    game_head gh = { w->numwalls, w->numsectors, w->sprite_hiwater, s->game.nactors_hi, s->game.nfx,
                     s->game.nmverts, s->game.nmsect };
    c = chunk_begin(out, "GAME");
    io_game_head(&io, &gh);
    io_game_body(&io, &s->game, &gh);
    chunk_end(out, c);

    uint64_t sum = bn_hash_bytes(BN_HASH_INIT, out->data, out->size);
    fu64(&io, &sum);
    return out->failed ? BN_SAVE_ERR_FORMAT : BN_SAVE_OK;
}

/* ---- чтение ---- */
static int read_header(bn_rbuf *r, const uint8_t *data, size_t size, bn_save_info *info)
{
    memset(info, 0, sizeof *info);
    char m[8];
    if (size < HEADER_MIN + 8 || !bn_rbuf_bytes(r, m, 8) || memcmp(m, k_magic, 8) != 0) return BN_SAVE_ERR_FORMAT;
    sio io = { NULL, r };
    fu32(&io, &info->version);
    if (info->version == 0 || info->version > BN_SAVE_VERSION) return BN_SAVE_ERR_VERSION;
    uint64_t tail = 0;
    for (int i = 0; i < 8; ++i) tail |= (uint64_t)data[size - 8 + (size_t)i] << (8 * i);
    if (bn_hash_bytes(BN_HASH_INIT, data, size - 8) != tail) return BN_SAVE_ERR_CORRUPT;
    fu32(&io, &info->sim_version); fu64(&io, &info->content); fu64(&io, &info->sim_hash);
    fu32(&io, &info->tick); fu32(&io, &info->nplayers);
    const uint32_t ll = bn_rbuf_u32(r);
    if (ll > BN_SAVE_LABEL_MAX || !bn_rbuf_bytes(r, info->label, ll)) return BN_SAVE_ERR_CORRUPT;
    info->label[ll] = 0;
    return r->failed ? BN_SAVE_ERR_CORRUPT : BN_SAVE_OK;
}

int bn_save_peek(const void *data, size_t size, bn_save_info *info)
{
    bn_save_info tmp;
    bn_rbuf r;
    bn_rbuf_init(&r, data, size);
    return read_header(&r, (const uint8_t *)data, size, info ? info : &tmp);
}

const char *bn_save_error(int code)
{
    switch (code) {
    case BN_SAVE_OK:          return "ok";
    case BN_SAVE_ERR_FORMAT:  return "not a Build-Next save";
    case BN_SAVE_ERR_VERSION: return "saved by a newer engine";
    case BN_SAVE_ERR_ENGINE:  return "saved by another engine version";
    case BN_SAVE_ERR_CONTENT: return "saved on another map, mod or scripts";
    case BN_SAVE_ERR_CORRUPT: return "the file is damaged";
    case BN_SAVE_ERR_STATE:   return "the loaded game does not match the saved one";
    default:                  return "error";
    }
}

typedef struct { const uint8_t *p; uint32_t len; } chunk;

int bn_save_read(const void *data, size_t size, uint64_t content, bn_sim_state *s, bn_world *w, bn_save_info *info)
{
    bn_save_info tmp;
    if (!info) info = &tmp;
    const uint8_t *d = (const uint8_t *)data;
    bn_rbuf r;
    bn_rbuf_init(&r, data, size);
    int rc = read_header(&r, d, size, info);
    if (rc) return rc;
    if (info->sim_version != BN_SAVE_SIM_VERSION) return BN_SAVE_ERR_ENGINE;
    if (content && info->content != content) return BN_SAVE_ERR_CONTENT;
    if (info->nplayers < 1 || info->nplayers > BN_MAX_PLAYERS) return BN_SAVE_ERR_CORRUPT;

    /* найти части */
    chunk sim = { NULL, 0 }, play = { NULL, 0 }, wrld = { NULL, 0 }, game = { NULL, 0 };
    const size_t end = size - 8;
    while (r.pos < end) {
        char id[4];
        if (end - r.pos < 8 || !bn_rbuf_bytes(&r, id, 4)) return BN_SAVE_ERR_CORRUPT;
        const uint32_t len = bn_rbuf_u32(&r);
        if (len > end - r.pos) return BN_SAVE_ERR_CORRUPT;
        const chunk c = { d + r.pos, len };
        if (!memcmp(id, "SIM ", 4)) sim = c;
        else if (!memcmp(id, "PLAY", 4)) play = c;
        else if (!memcmp(id, "WRLD", 4)) wrld = c;
        else if (!memcmp(id, "GAME", 4)) game = c;
        r.pos += len;                                      /* незнакомая часть — пропустить */
    }
    if (!sim.p || !play.p || !wrld.p || !game.p) return BN_SAVE_ERR_CORRUPT;

    /* размеры частей — до того, как что-то менять */
    rec_sizes z;
    measure(&z);
    bn_rbuf wr, gr;
    bn_rbuf_init(&wr, wrld.p, wrld.len);
    bn_rbuf_init(&gr, game.p, game.len);
    sio wio = { NULL, &wr }, gio = { NULL, &gr };
    wrld_head wh;
    game_head gh;
    io_world_head(&wio, &wh);
    io_game_head(&gio, &gh);
    if (wr.failed || gr.failed ||
        wh.nsect < 0 || wh.nsect > BN_MAXSECTORS || wh.nwall < 0 || wh.nwall > BN_MAXWALLS ||
        wh.nport < 0 || wh.nport > BN_MAXPORTALS || wh.hw < 0 || wh.hw > BN_MAXSPRITES || wh.used < 0 || wh.used > wh.hw ||
        gh.nwall != wh.nwall || gh.nsect != wh.nsect || gh.nspr != wh.hw ||
        gh.nact < 0 || gh.nact > BN_GAME_MAX_ACTORS || gh.nfx < 0 || gh.nfx > BN_GAME_MAX_FX ||
        gh.nmv < 0 || gh.nmv > BN_GAME_MAX_MVERTS || gh.nms < 0 || gh.nms > BN_GAME_MAX_MSECT ||
        bn_rbuf_left(&wr) != world_size(&z, &wh) || bn_rbuf_left(&gr) != game_size(&z, &gh) ||
        sim.len != SIM_FIXED + z.tuning || play.len != z.player * info->nplayers)
        return BN_SAVE_ERR_CORRUPT;

    bn_sim_state *ns = (bn_sim_state *)malloc(sizeof *ns);
    if (!ns) return BN_SAVE_ERR_CORRUPT;
    bn_sim_init(ns, 0, 1);
    bn_rbuf sr, pr;
    bn_rbuf_init(&sr, sim.p, sim.len);
    bn_rbuf_init(&pr, play.p, play.len);
    sio sio_s = { NULL, &sr }, sio_p = { NULL, &pr };
    io_sim(&sio_s, ns);
    if (ns->nplayers != info->nplayers || ns->tick != info->tick) { free(ns); return BN_SAVE_ERR_CORRUPT; }
    for (uint32_t p = 0; p < ns->nplayers; ++p) io_player(&sio_p, &ns->players[p]);
    io_game_body(&gio, &ns->game, &gh);
    ns->game.nactors_hi = gh.nact;
    ns->game.nfx = gh.nfx;
    ns->game.nmverts = gh.nmv;
    ns->game.nmsect = gh.nms;

    /* мир: нетронутые слоты спрайтов — как после bn_world_clear, остальное из файла */
    bn_world_clear(w);
    w->numsectors = wh.nsect;
    w->numwalls = wh.nwall;
    w->numportals = wh.nport;
    io_world_body(&wio, w, &wh);
    w->sprites_used = wh.used;
    w->sprite_hiwater = wh.hw;
    rc = BN_SAVE_OK;
    if (bn_world_rebuild_derived(w) != 0) rc = BN_SAVE_ERR_STATE;
    else {
        io_world_reach(&wio, w, &wh);                      /* rebuild_derived поставил зоны = bbox */
        if (bn_world_rebuild_grid(w) != 0 || bn_world_check_lists(w) != 0) rc = BN_SAVE_ERR_STATE;
    }

    bn_scripts *scripts = s->scripts ? s->scripts : bn_scripts_active();
    *s = *ns;
    free(ns);
    s->world = w;
    s->scripts = scripts;
    if (!rc && bn_sim_hash(s) != info->sim_hash) rc = BN_SAVE_ERR_STATE;
    return rc;
}
