/*
 * edui.c — интерфейс редактора карт (см. bn_edui.h, раскладка — docs/editor.md).
 */
#include "bn_edui.h"
#include "core/bn_fixed.h"
#include "render/palette.h"
#include "render/sw8/sw8_map2d.h"
#include "world/bn_geom.h"
#include "world/bn_ray.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "edui_help_ru.h"

#define MAX_DRAW     1024
#define JOURNAL_MAX  ((size_t)8 << 20)
#define HOVER_PX     8
#define EYE_Z        8192                /* камера 3D над полом, Z-единицы */

/* цвета (в 2D — тестовая палитра, в 3D — базовая; белый и акцент есть в обеих) */
#define C_BG      ((uint8_t)0)
#define C_GRID    ((uint8_t)(0 * 16 + 3))
#define C_TEXT    ((uint8_t)BN_TC_WHITE)
#define C_DIM     ((uint8_t)(0 * 16 + 9))
#define C_ACCENT  ((uint8_t)(BN_TC_ACCENT + 6))
#define C_DRAW    ((uint8_t)(5 * 16 + 13))
#define C_JOIN    ((uint8_t)(9 * 16 + 13))
#define C_PANEL   ((uint8_t)(0 * 16 + 1))
/* M12: 2D-карта с этажами и порталами (тестовая палитра; цвета стен — как у bn_sw8_map2d) */
#define C_MWALL   ((uint8_t)(0 * 16 + 13))
#define C_MPORTAL ((uint8_t)(1 * 16 + 11))
#define C_MHILITE ((uint8_t)(3 * 16 + 15))
#define C_MSPRITE ((uint8_t)(6 * 16 + 13))
#define C_MSTART  ((uint8_t)(5 * 16 + 15))
#define C_OFFLVL  ((uint8_t)(0 * 16 + 4))      /* стены других этажей */
#define C_WPORTAL ((uint8_t)(10 * 16 + 14))    /* стена-портал M8 */
#define C_WLINK   ((uint8_t)(10 * 16 + 9))     /* связь стены-портала с парной */
#define C_TROR    ((uint8_t)(6 * 16 + 14))     /* портал пола или потолка */
#define C_WATER   ((uint8_t)(7 * 16 + 14))

enum { HK_NONE = BN_UI_HOVER_NONE, HK_VERTEX = BN_UI_HOVER_VERTEX, HK_WALL = BN_UI_HOVER_WALL,
       HK_SPRITE = BN_UI_HOVER_SPRITE, HK_SECTOR = BN_UI_HOVER_SECTOR };

static int64_t bn_clamp64(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
enum { AK_NONE = 0, AK_WALL, AK_PLANE, AK_SPRITE };

struct bn_edui {
    bn_world *w;
    bn_edit  *ed;
    int32_t   fw, fh, mode;
    bn_map2d_view view;
    int32_t   grid;
    bn_coord  cx, cy;
    int32_t   hover, hover_index, hover_sector;
    bn_coord  hvx, hvy;
    bn_point  draw[MAX_DRAW];
    int32_t   ndraw;
    int32_t   drag, drag_sprite;
    bn_coord  dragx, dragy;
    int32_t   join_first;
    int32_t   last_pic;
    bn_camera cam;
    int32_t   aim, aim_index, aim_plane;
    bn_coord  aim_x, aim_y;            /* M13: точка прицела (ось наклона — ближайшая стена) */
    int32_t   panel, pkind, pindex, pfield;
    char      ptext[16];
    int32_t   help;
    int32_t   help_ru;                 /* DEVLOG #051: справка по-русски (Мастерская) */
    int32_t   clip_kind;
    int32_t   clip[16];
    char      msg[112];
    uint32_t  req, refusals;
    int32_t   recording;
    char     *jbuf;
    size_t    jlen, jcap;
    bn_coord  rx, ry;
    int32_t   rptr, rview;
    bn_map2d_view rv;
    bn_camera rcam;
    int32_t   rlook;
    /* M12 (ADR-0020): браузер тайлов и кисть */
    const bn_tileset *tiles;
    int32_t   browse;                  /* открыт */
    int32_t  *blist;                   /* номера показанных тайлов */
    int32_t   bcount, bsel, bscroll, bhover;
    int32_t   bkind, bindex, bfield;   /* куда ставится тайл (−1 — только кисть) */
    char      bnum[6];                 /* набранный номер */
    int32_t   brush;
    /* M12: этаж 2D (по высоте) */
    int32_t   lvl_on;
    bn_coord  lvl_z;
    /* M12.3: портал — первая половина пары (K): 0 — нет, 1 — стена, 2 — пол, 3 — потолок */
    int32_t   link_kind, link_index;
    /* M12.4: перетаскивание стены (3) и сектора (4), копия сектора (Ctrl+C) */
    int32_t   drag_index;
    bn_point *cpts;
    bn_wall  *cwalls;
    int32_t   cn;
    bn_sector csec;
};

/* ---- клавиши ---- */

/* Имена — общие с файлом настроек (core/bn_keys.c); в журнал попадают только клавиши очереди. */
const char *bn_ui_key_name(int32_t key) { return bn_key_name(key); }

int32_t bn_ui_key_by_name(const char *name) { return bn_key_by_name(name); }

/* ---- журнал ---- */

static void jappend(bn_edui *ui, const char *s)
{
    const size_t n = strlen(s);
    if (ui->jlen + n + 1 > JOURNAL_MAX) return;
    if (ui->jlen + n + 1 > ui->jcap) {
        size_t cap = ui->jcap ? ui->jcap * 2 : 4096;
        while (cap < ui->jlen + n + 1) cap *= 2;
        char *b = (char *)realloc(ui->jbuf, cap);
        if (!b) return;
        ui->jbuf = b;
        ui->jcap = cap;
    }
    memcpy(ui->jbuf + ui->jlen, s, n + 1);
    ui->jlen += n;
}

static int32_t build_ang(bn_angle a) { return (int32_t)((a + (1u << 20)) >> 21) & 2047; }

/* перед действием — где был курсор или камера (если изменились) */
static void jpos(bn_edui *ui)
{
    char line[96];
    if (ui->mode == BN_UI_MODE_2D) {
        const bn_map2d_view *v = &ui->view;
        if (!ui->rview || ui->rv.world_cx != v->world_cx || ui->rv.world_cy != v->world_cy || ui->rv.scale_q16 != v->scale_q16) {
            snprintf(line, sizeof line, "view %d %d %d\n", (int)v->world_cx, (int)v->world_cy, (int)v->scale_q16);
            jappend(ui, line);
            ui->rv = *v;
            ui->rview = 1;
        }
        if (ui->rptr && ui->rx == ui->cx && ui->ry == ui->cy) return;
        snprintf(line, sizeof line, "ptr %d %d\n", (int)ui->cx, (int)ui->cy);
        ui->rx = ui->cx; ui->ry = ui->cy; ui->rptr = 1;
    } else {
        if (ui->rlook && memcmp(&ui->rcam, &ui->cam, sizeof ui->cam) == 0) return;
        snprintf(line, sizeof line, "look %d %d %d %d %d\n", (int)ui->cam.x, (int)ui->cam.y, (int)ui->cam.z,
                 (int)build_ang(ui->cam.ang), (int)ui->cam.horiz);
        ui->rcam = ui->cam; ui->rlook = 1;
    }
    jappend(ui, line);
}

static void jevent(bn_edui *ui, const bn_ui_event *e)
{
    if (!ui->recording) return;
    char line[96];
    switch (e->type) {
    case BN_UI_KEY:
        jpos(ui);
        snprintf(line, sizeof line, "key %s%s%s%s\n", bn_ui_key_name(e->key), (e->mods & BN_UI_CTRL) ? " ctrl" : "",
                 (e->mods & BN_UI_SHIFT) ? " shift" : "", (e->mods & BN_UI_ALT) ? " alt" : "");
        jappend(ui, line);
        break;
    case BN_UI_BUTTON:
        jpos(ui);
        snprintf(line, sizeof line, "btn %d %d\n", (int)e->key, (int)e->a);
        jappend(ui, line);
        break;
    case BN_UI_TEXT:
        snprintf(line, sizeof line, "text %s\n", e->text);
        jappend(ui, line);
        break;
    case BN_UI_PICK:
        jpos(ui);
        snprintf(line, sizeof line, "pick %d\n", (int)e->a);
        jappend(ui, line);
        break;
    default:
        break;
    }
}

void bn_edui_record(bn_edui *ui, int on)
{
    ui->recording = on;
    if (on) {
        ui->jlen = 0;
        if (ui->jbuf) ui->jbuf[0] = '\0';
        ui->rptr = ui->rlook = ui->rview = 0;
        jappend(ui, "# Build-Next editor journal\n");
    }
}

void bn_edui_note(bn_edui *ui, const char *line)
{
    if (!ui->recording) return;
    jappend(ui, line);
    jappend(ui, "\n");
}

const char *bn_edui_journal(const bn_edui *ui, size_t *len)
{
    if (len) *len = ui->jlen;
    return ui->jbuf ? ui->jbuf : "";
}

/* ---- общее ---- */

static void say(bn_edui *ui, const char *s) { snprintf(ui->msg, sizeof ui->msg, "%s", s); }

static int check(bn_edui *ui, int rc, const char *ok)
{
    if (rc) { ui->refusals++; snprintf(ui->msg, sizeof ui->msg, "! %s", bn_edit_error(ui->ed)); }
    else if (ok) say(ui, ok);
    return rc;
}

void bn_edui_message(bn_edui *ui, const char *msg) { say(ui, msg); }
const char *bn_edui_status(const bn_edui *ui) { return ui->msg; }
uint32_t bn_edui_refusals(const bn_edui *ui) { return ui->refusals; }
bn_edit *bn_edui_edit(bn_edui *ui) { return ui->ed; }
int32_t bn_edui_mode(const bn_edui *ui) { return ui->mode; }
void bn_edui_camera(const bn_edui *ui, bn_camera *out) { *out = ui->cam; }
void bn_edui_cursor(const bn_edui *ui, bn_coord *x, bn_coord *y) { *x = ui->cx; *y = ui->cy; }

int32_t bn_edui_hover(const bn_edui *ui, int32_t *index, int32_t *sector)
{
    if (index) *index = ui->hover_index;
    if (sector) *sector = ui->hover_sector;
    return ui->hover;
}

uint32_t bn_edui_requests(bn_edui *ui)
{
    const uint32_t r = ui->req;
    ui->req = 0;
    return r;
}

void bn_edui_fit(bn_edui *ui)
{
    bn_frame8 f;
    memset(&f, 0, sizeof f);
    f.width = ui->fw;
    f.height = ui->fh - 24;
    if (!ui->w->derived_ok) bn_world_rebuild_derived(ui->w);
    bn_map2d_fit(ui->w, &f, 24, &ui->view);
    if (ui->w->numsectors == 0) ui->view.scale_q16 = 1 << 12;   /* пустая карта: 16 единиц на пиксель */
}

bn_edui *bn_edui_create(bn_world *w, int32_t frame_w, int32_t frame_h)
{
    bn_edui *ui = (bn_edui *)calloc(1, sizeof *ui);
    if (!ui) return NULL;
    ui->w = w;
    ui->ed = bn_edit_create(w);
    if (!ui->ed) { free(ui); return NULL; }
    ui->fw = frame_w;
    ui->fh = frame_h;
    ui->grid = 64;
    ui->join_first = -1;
    ui->last_pic = 16;
    ui->drag_sprite = -1;
    ui->hover_sector = -1;
    ui->brush = -1;
    bn_edui_fit(ui);
    ui->cam.x = w->start.x; ui->cam.y = w->start.y; ui->cam.z = w->start.z;
    ui->cam.ang = w->start.ang;
    ui->cam.sector = w->start.sector;
    if (w->start.sector >= 0 && w->start.sector < w->numsectors) ui->lvl_z = w->sectors[w->start.sector].floor.z;
    say(ui, "F1 - help, F10 - menu");                 /* DEVLOG #052: меню редактора (главное меню, настройки) — F10 */
    return ui;
}

/* ---- M14 (ADR-0022): для обучения ---- */
static void update_aim(bn_edui *ui);
static void update_hover(bn_edui *ui);

int32_t bn_edui_aim(bn_edui *ui, int32_t *index, int32_t *plane)
{
    if (ui->mode != BN_UI_MODE_3D) { if (index) *index = -1; if (plane) *plane = 0; return BN_UI_AIM_NONE; }
    update_aim(ui);
    if (index) *index = ui->aim_index;
    if (plane) *plane = ui->aim_plane;
    return ui->aim;
}

void bn_edui_get_state(const bn_edui *ui, bn_edui_state *s)
{
    s->mode = ui->mode;
    s->cam = ui->cam;
    s->view_cx = ui->view.world_cx;
    s->view_cy = ui->view.world_cy;
    s->view_scale_q16 = ui->view.scale_q16;
    s->cx = ui->cx;
    s->cy = ui->cy;
    s->lvl_on = ui->lvl_on;
    s->lvl_z = ui->lvl_z;
}

void bn_edui_set_state(bn_edui *ui, const bn_edui_state *s)
{
    ui->mode = s->mode == BN_UI_MODE_3D ? BN_UI_MODE_3D : BN_UI_MODE_2D;
    ui->cam = s->cam;
    if (ui->cam.sector < 0 || ui->cam.sector >= ui->w->numsectors)
        ui->cam.sector = bn_updatesector_z(ui->w, ui->cam.x, ui->cam.y, ui->cam.z, -1);
    ui->view.world_cx = s->view_cx;
    ui->view.world_cy = s->view_cy;
    ui->view.scale_q16 = bn_clamp32(s->view_scale_q16, 16, 1 << 22);
    ui->cx = s->cx;
    ui->cy = s->cy;
    ui->lvl_on = s->lvl_on;
    ui->lvl_z = s->lvl_z;
    bn_edit_set_level(ui->ed, ui->lvl_on, ui->lvl_z);
    ui->drag = 0;
    update_hover(ui);
}

void bn_edui_world_to_screen(const bn_edui *ui, bn_coord x, bn_coord y, int32_t *sx, int32_t *sy)
{
    const bn_map2d_view *v = &ui->view;
    *sx = (int32_t)bn_clamp64(v->screen_cx + ((((int64_t)x - v->world_cx) * v->scale_q16) >> 16), -100000, 100000);
    *sy = (int32_t)bn_clamp64(v->screen_cy + ((((int64_t)y - v->world_cy) * v->scale_q16) >> 16), -100000, 100000);
}

int bn_edui_help_open(const bn_edui *ui) { return ui->help != 0; }
void bn_edui_set_help_ru(bn_edui *ui, int32_t on) { ui->help_ru = on != 0; }
int bn_edui_panel_open(const bn_edui *ui) { return ui->panel != 0; }
int32_t bn_edui_draw_points(const bn_edui *ui) { return ui->ndraw; }

void bn_edui_reset(bn_edui *ui)
{
    ui->mode = BN_UI_MODE_2D;
    ui->ndraw = 0;
    ui->drag = 0;
    ui->drag_sprite = -1;
    ui->join_first = -1;
    ui->panel = 0;
    ui->help = 0;
    ui->browse = 0;
    ui->link_kind = 0;
    ui->lvl_on = 0;
    ui->lvl_z = 0;
    bn_edit_set_level(ui->ed, 0, 0);
    const bn_world *w = ui->w;
    ui->cam.x = w->start.x; ui->cam.y = w->start.y; ui->cam.z = w->start.z;
    ui->cam.ang = w->start.ang;
    ui->cam.horiz = 0;
    ui->cam.sector = w->start.sector;
    if (w->start.sector >= 0 && w->start.sector < w->numsectors) ui->lvl_z = w->sectors[w->start.sector].floor.z;
    bn_edui_fit(ui);
    ui->cx = ui->view.world_cx;
    ui->cy = ui->view.world_cy;
    update_hover(ui);
    ui->msg[0] = '\0';
}

void bn_edui_destroy(bn_edui *ui)
{
    if (!ui) return;
    bn_edit_destroy(ui->ed);
    free(ui->jbuf);
    free(ui->blist);
    free(ui->cpts);
    free(ui->cwalls);
    free(ui);
}

/* ---- 2D: координаты, наведение ---- */

static void w2s(const bn_edui *ui, int64_t x, int64_t y, int64_t *sx, int64_t *sy)
{
    const bn_map2d_view *v = &ui->view;
    *sx = v->screen_cx + (((x - v->world_cx) * v->scale_q16) >> 16);
    *sy = v->screen_cy + ((((y - v->world_cy) * v->scale_q16) >> 16) * 5) / 6;
}

static void s2w(const bn_edui *ui, int32_t sx, int32_t sy, int64_t *x, int64_t *y)
{
    const bn_map2d_view *v = &ui->view;
    *x = v->world_cx + bn_muldiv64((int64_t)sx - v->screen_cx, 65536, v->scale_q16);
    *y = v->world_cy + bn_muldiv64(((int64_t)sy - v->screen_cy) * 6, 65536, (int64_t)v->scale_q16 * 5);
}

static int64_t hover_units(const bn_edui *ui) { return bn_muldiv64(HOVER_PX, 65536, ui->view.scale_q16) + 1; }

/* Квадрат расстояния от точки до отрезка стены. */
static int64_t dist2_wall(const bn_world *w, int32_t i, int64_t x, int64_t y)
{
    const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
    const int64_t dx = (int64_t)b->x - a->x, dy = (int64_t)b->y - a->y, len2 = dx * dx + dy * dy;
    int64_t px = a->x, py = a->y;
    if (len2 > 0) {
        int64_t t = (x - a->x) * dx + (y - a->y) * dy;
        if (t < 0) t = 0;
        if (t > len2) t = len2;
        px = a->x + bn_muldiv64(dx, t, len2);
        py = a->y + bn_muldiv64(dy, t, len2);
    }
    return (x - px) * (x - px) + (y - py) * (y - py);
}

static int32_t wall_sector(const bn_world *w, int32_t wall)
{
    if (w->derived_ok && w->wall_sect) return w->wall_sect[wall];
    for (int32_t s = 0; s < w->numsectors; ++s)
        if (wall >= w->sectors[s].wallptr && wall < w->sectors[s].wallptr + w->sectors[s].wallnum) return s;
    return -1;
}

/* M12: этаж 2D — секторы, промежуток которых заходит в полосу над полом этажа (выключен — все). */
static int sector_on_lvl(const bn_edui *ui, int32_t s)
{
    return !ui->lvl_on || (s >= 0 && s < ui->w->numsectors && bn_edit_on_level(ui->w, s, ui->lvl_z));
}

static int wall_on_lvl(const bn_edui *ui, int32_t i) { return !ui->lvl_on || sector_on_lvl(ui, wall_sector(ui->w, i)); }

static void update_hover(bn_edui *ui)
{
    const bn_world *w = ui->w;
    const int64_t thr = hover_units(ui), thr2 = thr * thr;
    ui->hover = HK_NONE;
    ui->hover_index = -1;
    ui->hover_sector = w->numsectors ? bn_edit_sector_at_level(w, ui->cx, ui->cy, ui->lvl_on, ui->lvl_z) : -1;
    int64_t best = thr2 + 1;
    for (int32_t i = 0; i < w->numwalls; ++i) {
        if (!wall_on_lvl(ui, i)) continue;
        const int64_t dx = (int64_t)w->walls[i].x - ui->cx, dy = (int64_t)w->walls[i].y - ui->cy, d = dx * dx + dy * dy;
        if (d < best) { best = d; ui->hover = HK_VERTEX; ui->hover_index = i; ui->hvx = w->walls[i].x; ui->hvy = w->walls[i].y; }
    }
    if (ui->hover) return;
    for (int32_t i = 0; i < w->sprite_hiwater; ++i) {
        if (!bn_sprite_is_used(w, i) || !sector_on_lvl(ui, w->sprites[i].sectnum)) continue;
        const int64_t dx = (int64_t)w->sprites[i].x - ui->cx, dy = (int64_t)w->sprites[i].y - ui->cy, d = dx * dx + dy * dy;
        /* спрайты в одной точке: берётся последний (обычно только что поставленный) */
        if (d < best || (d == best && ui->hover == HK_SPRITE)) { best = d; ui->hover = HK_SPRITE; ui->hover_index = i; }
    }
    if (ui->hover) return;
    /* стены рядом: сначала стены сектора под курсором (у портала две стены на одном отрезке), потом ближняя */
    int32_t bw = -1, bin = 0;
    for (int32_t i = 0; i < w->numwalls; ++i) {
        if (!wall_on_lvl(ui, i)) continue;
        const int64_t d = dist2_wall(w, i, ui->cx, ui->cy);
        if (d > thr2) continue;
        const int in = ui->hover_sector >= 0 && wall_sector(w, i) == ui->hover_sector;
        if (bw < 0 || in > bin || (in == bin && d < best)) { best = d; bw = i; bin = in; }
    }
    if (bw >= 0) { ui->hover = HK_WALL; ui->hover_index = bw; return; }
    if (ui->hover_sector >= 0) { ui->hover = HK_SECTOR; ui->hover_index = ui->hover_sector; }
}

/* Указатель на экране → курсор: к вершине рядом, иначе к сетке. */
static void pointer_screen(bn_edui *ui, int32_t sx, int32_t sy)
{
    int64_t x, y;
    s2w(ui, sx, sy, &x, &y);
    const int64_t thr = hover_units(ui);
    int64_t best = thr * thr + 1;
    int found = 0;
    for (int32_t i = 0; i < ui->w->numwalls; ++i) {
        if (!wall_on_lvl(ui, i)) continue;
        const int64_t dx = ui->w->walls[i].x - x, dy = ui->w->walls[i].y - y, d = dx * dx + dy * dy;
        if (d < best) { best = d; ui->cx = ui->w->walls[i].x; ui->cy = ui->w->walls[i].y; found = 1; }
    }
    if (!found) {
        if (ui->grid > 0) {
            const int64_t g = ui->grid;
            x = (x >= 0 ? x + g / 2 : x - g / 2) / g * g;
            y = (y >= 0 ? y + g / 2 : y - g / 2) / g * g;
        }
        ui->cx = (bn_coord)bn_clamp64(x, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        ui->cy = (bn_coord)bn_clamp64(y, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
    }
    update_hover(ui);
}

/* ---- 2D: действия ---- */

static int is_vertex(const bn_world *w, bn_coord x, bn_coord y)
{
    int32_t t;
    return bn_edit_walls_at(w, x, y, &t, 1) > 0;
}

/* Сектор, у которого обе точки — вершины, а середина первого отрезка — внутри. */
static int32_t split_candidate(const bn_edui *ui, bn_coord ex, bn_coord ey)
{
    const bn_world *w = ui->w;
    const bn_point *a = &ui->draw[0], *b = ui->ndraw > 1 ? &ui->draw[1] : NULL;
    const bn_coord bx = b ? b->x : ex, by = b ? b->y : ey;
    const bn_coord mx = (bn_coord)(((int64_t)a->x + bx) / 2), my = (bn_coord)(((int64_t)a->y + by) / 2);
    for (int32_t i = 0; i < w->numwalls; ++i) if (wall_on_lvl(ui, i) && dist2_wall(w, i, mx, my) == 0) return -1;
    const int32_t s = bn_edit_sector_at_level(w, mx, my, ui->lvl_on, ui->lvl_z);
    if (s < 0) return -1;
    int fa = 0, fb = 0;
    for (int32_t i = w->sectors[s].wallptr; i < w->sectors[s].wallptr + w->sectors[s].wallnum; ++i) {
        fa |= w->walls[i].x == a->x && w->walls[i].y == a->y;
        fb |= w->walls[i].x == ex && w->walls[i].y == ey;
    }
    return fa && fb ? s : -1;
}

static void key_space(bn_edui *ui)
{
    const bn_coord x = ui->cx, y = ui->cy;
    if (ui->ndraw == 0) {
        ui->draw[0].x = x; ui->draw[0].y = y;
        ui->ndraw = 1;
        say(ui, "drawing: SPACE adds a corner, the first corner closes, BACKSPACE/ESC");
        return;
    }
    if (x == ui->draw[0].x && y == ui->draw[0].y) {
        if (ui->ndraw < 3) { say(ui, "! a sector needs at least 3 corners"); return; }
        int32_t s = -1;
        if (!check(ui, bn_edit_add_sector(ui->ed, ui->draw, ui->ndraw, &s), "sector added")) ui->ndraw = 0;
        return;
    }
    if (is_vertex(ui->w, x, y) && is_vertex(ui->w, ui->draw[0].x, ui->draw[0].y)) {
        const int32_t s = split_candidate(ui, x, y);
        if (s >= 0) {
            if (ui->ndraw + 1 > MAX_DRAW) return;
            ui->draw[ui->ndraw].x = x; ui->draw[ui->ndraw].y = y;
            if (!check(ui, bn_edit_split_sector(ui->ed, s, ui->draw, ui->ndraw + 1), "sector split")) ui->ndraw = 0;
            return;
        }
    }
    for (int32_t i = 1; i < ui->ndraw; ++i)
        if (ui->draw[i].x == x && ui->draw[i].y == y) { say(ui, "! this corner is already in the outline"); return; }
    if (ui->ndraw >= MAX_DRAW) { say(ui, "! too many corners"); return; }
    ui->draw[ui->ndraw].x = x; ui->draw[ui->ndraw].y = y;
    ui->ndraw++;
}

static void open_panel(bn_edui *ui, int kind, int32_t index, int32_t field)
{
    ui->panel = 1;
    ui->pkind = kind;
    ui->pindex = index;
    ui->pfield = field;
    ui->ptext[0] = '\0';
}

static void open_panel_hover(bn_edui *ui, int sector)
{
    if (sector) {
        if (ui->hover_sector >= 0) open_panel(ui, BN_EK_SECTOR, ui->hover_sector, 0);
        else say(ui, "! the cursor is not inside a sector");
        return;
    }
    switch (ui->hover) {
    case HK_SPRITE: open_panel(ui, BN_EK_SPRITE, ui->hover_index, 0); return;
    case HK_WALL:   open_panel(ui, BN_EK_WALL, ui->hover_index, 0); return;
    case HK_VERTEX: open_panel(ui, BN_EK_WALL, ui->hover_index, 0); return;
    default:
        if (ui->hover_sector >= 0) open_panel(ui, BN_EK_SECTOR, ui->hover_sector, 0);
        else say(ui, "! nothing under the cursor");
    }
}

/* Масштаб ×2 или ÷2; точка под курсором остаётся на месте экрана. */
static void zoom(bn_edui *ui, int in)
{
    const int64_t old = ui->view.scale_q16;
    const int64_t s = bn_clamp64(in ? old * 2 : old / 2, 16, 1 << 22);
    if (s == old) return;
    ui->view.world_cx = (bn_coord)(ui->cx - bn_muldiv64((int64_t)ui->cx - ui->view.world_cx, old, s));
    ui->view.world_cy = (bn_coord)(ui->cy - bn_muldiv64((int64_t)ui->cy - ui->view.world_cy, old, s));
    ui->view.scale_q16 = (int32_t)s;
}

static void to_3d(bn_edui *ui)
{
    bn_world *w = ui->w;
    if (!w->numsectors) { say(ui, "! draw a sector first"); return; }
    int32_t s = bn_edit_sector_at_level(w, ui->cx, ui->cy, ui->lvl_on, ui->lvl_z);
    bn_camera c = ui->cam;
    if (s >= 0) { c.x = ui->cx; c.y = ui->cy; }
    else { c.x = w->start.x; c.y = w->start.y; s = bn_updatesector(w, c.x, c.y, -1); }
    if (s < 0) { say(ui, "! no sector to stand in"); return; }
    bn_coord cz, fz;
    bn_getzsofslope(w, s, c.x, c.y, &cz, &fz);
    c.z = fz - EYE_Z > cz ? fz - EYE_Z : (cz + fz) / 2;
    c.sector = s;
    ui->cam = c;
    ui->mode = BN_UI_MODE_3D;
    ui->ndraw = 0;
    say(ui, "3D: arrows/WASD fly, E/Q up/down, ENTER - back to 2D");
}

static void open_browser(bn_edui *ui, int over, int upper);
enum { LK_NONE = 0, LK_WALL, LK_FLOOR, LK_CEIL };
static void portal_pick(bn_edui *ui, int kind, int32_t index, int block);
static void portal_unlink(bn_edui *ui, int kind, int32_t index);
static void extend_sector(bn_edui *ui, int32_t sector, int up);
static void slope_axis(bn_edui *ui, int32_t wall, int32_t s, bn_coord x, bn_coord y);
static void ramp(bn_edui *ui, int32_t s, int floor);
static void stairs(bn_edui *ui, int32_t s, int32_t riser);
static void merge_up(bn_edui *ui, int32_t s);

/* ---- M12 (ADR-0020): этажи 2D ---- */

static void set_level(bn_edui *ui, int on, bn_coord z)
{
    ui->lvl_on = on != 0;
    ui->lvl_z = z;
    bn_edit_set_level(ui->ed, ui->lvl_on, z);
}

static void say_level(bn_edui *ui)
{
    int32_t n = 0;
    for (int32_t s = 0; s < ui->w->numsectors; ++s) n += bn_edit_on_level(ui->w, s, ui->lvl_z);
    char m[112];
    snprintf(m, sizeof m, "floor at z %d: %d sector(s); PGUP/PGDN - floors above/below, L - all floors", (int)ui->lvl_z, (int)n);
    say(ui, m);
}

/* PgUp / PgDn: первое нажатие включает этаж, дальше — к ближайшему полу не ближе полэтажа выше (ниже). */
static void step_level(bn_edui *ui, int up)
{
    const bn_world *w = ui->w;
    if (!ui->lvl_on) { set_level(ui, 1, ui->lvl_z); say_level(ui); return; }
    int found = 0;
    bn_coord best = 0;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (w->sectors[s].floor.stat & BN_PLANE_SLOPED) continue;   /* пандусы — между этажами */
        const bn_coord f = w->sectors[s].floor.z;
        if (up ? (int64_t)f > (int64_t)ui->lvl_z - BN_EDIT_LEVEL_H / 2 : (int64_t)f < (int64_t)ui->lvl_z + BN_EDIT_LEVEL_H / 2) continue;
        if (!found || (up ? f > best : f < best)) { best = f; found = 1; }
    }
    if (!found) { say(ui, up ? "! no floor above" : "! no floor below"); return; }
    set_level(ui, 1, best);
    say_level(ui);
}

/* ---- M12.4 (ADR-0020): копия сектора ---- */

static void copy_sector(bn_edui *ui)
{
    const bn_world *w = ui->w;
    const int32_t s = ui->hover_sector;
    if (s < 0) { say(ui, "! CTRL+C: point inside a sector"); return; }
    const bn_sector *sec = &w->sectors[s];
    int32_t n = 0, i = sec->wallptr;
    do { ++n; i = w->walls[i].point2; } while (i != sec->wallptr && n <= sec->wallnum);
    bn_point *p = (bn_point *)realloc(ui->cpts, (size_t)n * sizeof *p);
    if (p) ui->cpts = p;
    bn_wall *wl = p ? (bn_wall *)realloc(ui->cwalls, (size_t)n * sizeof *wl) : NULL;
    if (wl) ui->cwalls = wl;
    if (!p || !wl) { say(ui, "! out of memory"); return; }
    i = sec->wallptr;
    for (int32_t k = 0; k < n; ++k) { p[k].x = w->walls[i].x; p[k].y = w->walls[i].y; wl[k] = w->walls[i]; i = w->walls[i].point2; }
    ui->cn = n;
    ui->csec = *sec;
    char m[80];
    snprintf(m, sizeof m, "copied sector %d (%d corners): CTRL+V pastes it at the cursor", (int)s, (int)n);
    say(ui, m);
}

static void paste_sector(bn_edui *ui)
{
    if (ui->cn < 3) { say(ui, "! nothing copied: CTRL+C inside a sector"); return; }
    bn_point *p = (bn_point *)malloc((size_t)ui->cn * sizeof *p);
    if (!p) { say(ui, "! out of memory"); return; }
    const int64_t dx = (int64_t)ui->cx - ui->cpts[0].x, dy = (int64_t)ui->cy - ui->cpts[0].y;
    for (int32_t k = 0; k < ui->cn; ++k) {
        p[k].x = (bn_coord)bn_clamp64(ui->cpts[k].x + dx, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        p[k].y = (bn_coord)bn_clamp64(ui->cpts[k].y + dy, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
    }
    int32_t s = -1;
    check(ui, bn_edit_paste_sector(ui->ed, p, ui->cn, &ui->csec, ui->cwalls, &s), "sector pasted (its first corner at the cursor)");
    free(p);
}

static void key_2d(bn_edui *ui, int32_t key, uint32_t mods)
{
    bn_edit *ed = ui->ed;
    const int ctrl = (mods & BN_UI_CTRL) != 0;
    switch (key) {
    case BN_K_SPACE: key_space(ui); break;
    case BN_K_BACKSPACE: if (ui->ndraw) ui->ndraw--; break;
    case BN_K_ESC: ui->ndraw = 0; ui->join_first = -1; ui->link_kind = 0; say(ui, "cancelled"); break;
    case BN_K_INSERT:
        if (ui->hover == HK_WALL) check(ui, bn_edit_insert_point(ed, ui->hover_index, ui->cx, ui->cy), "corner inserted");
        else say(ui, "! point at a wall to insert a corner");
        break;
    case BN_K_DELETE:
        if (ctrl) {
            if (ui->hover_sector >= 0) check(ui, bn_edit_delete_sector(ed, ui->hover_sector), "sector deleted");
        } else if (ui->hover == HK_VERTEX) check(ui, bn_edit_delete_point(ed, ui->hvx, ui->hvy), "corner deleted");
        else if (ui->hover == HK_SPRITE) check(ui, bn_edit_delete_sprite(ed, ui->hover_index), "sprite deleted");
        else say(ui, "! DELETE: corner or sprite; CTRL+DELETE: sector");
        break;
    case BN_K_A + ('J' - 'A'):
        if (ui->hover_sector < 0) { say(ui, "! point inside a sector"); break; }
        if (ui->join_first < 0) { ui->join_first = ui->hover_sector; say(ui, "join: J on the neighbouring sector"); }
        else { check(ui, bn_edit_join_sectors(ed, ui->join_first, ui->hover_sector), "sectors joined"); ui->join_first = -1; }
        break;
    case BN_K_A + ('S' - 'A'):
        if (ctrl) { ui->req |= BN_UI_REQ_SAVE; break; }
        { int32_t i = -1; check(ui, bn_edit_add_sprite(ed, ui->cx, ui->cy, ui->last_pic, &i), "sprite added"); }
        break;
    case BN_K_A + ('P' - 'A'): {
        if (mods & BN_UI_SHIFT) { open_panel(ui, BN_EK_START, 0, 0); break; }
        const bn_world *w = ui->w;
        bn_coord z = w->start.z;
        if (ui->hover_sector >= 0) {            /* высота — в пределах нового сектора */
            bn_coord cz, fz;
            bn_getzsofslope(w, ui->hover_sector, ui->cx, ui->cy, &cz, &fz);
            if (z > fz || z < cz) z = fz;
        }
        check(ui, bn_edit_set_start(ed, ui->cx, ui->cy, z, build_ang(w->start.ang)), "player start placed");
        break;
    }
    case BN_K_A + ('G' - 'A'):
        ui->grid = ui->grid == 0 ? 8 : ui->grid >= 1024 ? 0 : ui->grid * 2;
        { char m[32]; snprintf(m, sizeof m, "grid %d", (int)ui->grid); say(ui, ui->grid ? m : "grid off"); }
        break;
    case BN_K_PLUS: zoom(ui, 1); break;
    case BN_K_MINUS: zoom(ui, 0); break;
    case BN_K_LEFT:  ui->view.world_cx -= (bn_coord)bn_muldiv64(ui->fw / 8, 65536, ui->view.scale_q16); break;
    case BN_K_RIGHT: ui->view.world_cx += (bn_coord)bn_muldiv64(ui->fw / 8, 65536, ui->view.scale_q16); break;
    case BN_K_UP:    ui->view.world_cy -= (bn_coord)bn_muldiv64(ui->fh / 8, 65536, ui->view.scale_q16); break;
    case BN_K_DOWN:  ui->view.world_cy += (bn_coord)bn_muldiv64(ui->fh / 8, 65536, ui->view.scale_q16); break;
    case BN_K_HOME: bn_edui_fit(ui); break;
    case BN_K_TAB: open_panel_hover(ui, (mods & BN_UI_SHIFT) != 0); break;
    case BN_K_A + ('E' - 'A'):
        if (ctrl) ui->req |= BN_UI_REQ_EXPORT;
        else open_panel_hover(ui, 0);
        break;
    case BN_K_ENTER: to_3d(ui); break;
    case BN_K_A + ('V' - 'A'):
        if (ctrl) paste_sector(ui);
        else open_browser(ui, (mods & BN_UI_SHIFT) != 0, (mods & BN_UI_SHIFT) != 0);
        break;
    case BN_K_A + ('C' - 'A'): if (ctrl) copy_sector(ui); break;
    case BN_K_PGUP: step_level(ui, 1); break;
    case BN_K_PGDN: step_level(ui, 0); break;
    case BN_K_A + ('L' - 'A'): set_level(ui, 0, ui->lvl_z); say(ui, "all floors (PGUP/PGDN - one floor)"); break;
    case BN_K_A + ('K' - 'A'):                     /* M12.3: стена-портал (плоскости — в 3D или X) */
        if (mods & BN_UI_SHIFT) portal_unlink(ui, ui->hover == HK_WALL ? LK_WALL : LK_NONE, ui->hover_index);
        else portal_pick(ui, ui->hover == HK_WALL ? LK_WALL : LK_NONE, ui->hover_index, ctrl);
        break;
    case BN_K_A + ('X' - 'A'): extend_sector(ui, ui->hover_sector, !(mods & BN_UI_SHIFT)); break;
    case BN_K_A + ('H' - 'A'):                     /* M13: ось наклона — стена под курсором или ближайшая */
        slope_axis(ui, ui->hover == HK_WALL ? ui->hover_index : -1, ui->hover_sector, ui->cx, ui->cy);
        break;
    case BN_K_A + ('T' - 'A'):                     /* M13: пандус пола (Shift — ступени, Ctrl+Shift — вдвое ниже) */
        if (mods & BN_UI_SHIFT) stairs(ui, ui->hover_sector, ctrl ? 512 : 1024);
        else ramp(ui, ui->hover_sector, 1);
        break;
    case BN_K_A + ('U' - 'A'): merge_up(ui, ui->hover_sector); break;
    default: break;
    }
}

/* ---- 3D ---- */

static void update_aim(bn_edui *ui)
{
    const bn_camera *c = &ui->cam;
    ui->aim = AK_NONE;
    ui->aim_index = -1;
    if (c->sector < 0 || c->sector >= ui->w->numsectors) return;
    const int32_t vx = bn_cos_lerp(c->ang) >> 16, vy = bn_sin_lerp(c->ang) >> 16;
    /* луч через центр кадра: вертикальный фокус 2H/3 (bn_view_setup) */
    const int32_t vz = (int32_t)(-(int64_t)c->horiz * 16 * 16384 * 3 / (2 * (int64_t)(ui->fh > 0 ? ui->fh : 400)));
    bn_rayhit h;
    /* M12: порталы M8 останавливают прицел — их можно связывать, рвать и красить */
    bn_hitscan(ui->w, c->x, c->y, c->z, c->sector, vx, vy, vz, BN_RAY_SPRITES | BN_RAY_PORTALS, 0, &h);
    ui->aim_x = h.x;
    ui->aim_y = h.y;
    if (h.type == BN_HIT_WALL && h.wall >= 0) { ui->aim = AK_WALL; ui->aim_index = h.wall; }
    else if (h.type == BN_HIT_SPRITE && h.sprite >= 0) { ui->aim = AK_SPRITE; ui->aim_index = h.sprite; }
    else if (h.type == BN_HIT_SECTOR && h.sector >= 0) { ui->aim = AK_PLANE; ui->aim_index = h.sector; ui->aim_plane = h.plane; }
}

static void set_cam(bn_edui *ui, bn_coord x, bn_coord y, bn_coord z, bn_angle ang, int32_t horiz)
{
    const int32_t s = bn_updatesector_z(ui->w, x, y, z, ui->cam.sector);
    if (s < 0) return;
    ui->cam.x = x; ui->cam.y = y; ui->cam.z = z;
    ui->cam.ang = ang;
    ui->cam.horiz = bn_clamp32(horiz, -200, 200);
    ui->cam.sector = s;
}

/* поле плоскости, на которую смотрим: смещение от «потолочного» поля к «напольному» */
static int plane_field(const bn_edui *ui, int ceil_field, int floor_field)
{
    return ui->aim_plane == BN_PLANE_CEIL ? ceil_field : floor_field;
}

/* изменить поле на delta (с ограничением по диапазону) */
static void bump(bn_edui *ui, int kind, int32_t index, int field, int32_t delta, int32_t lo, int32_t hi)
{
    int32_t v;
    if (bn_edit_get(ui->w, kind, index, field, &v)) return;
    const int64_t nv = bn_clamp64((int64_t)v + delta, lo, hi);
    char m[64];
    if (!check(ui, bn_edit_set(ui->ed, kind, index, field, (int32_t)nv), NULL)) {
        snprintf(m, sizeof m, "%s = %d", bn_edit_field_name(kind, field), (int)nv);
        say(ui, m);
    }
}

static void toggle(bn_edui *ui, int kind, int32_t index, int field, int32_t bit)
{
    int32_t v;
    if (bn_edit_get(ui->w, kind, index, field, &v)) return;
    check(ui, bn_edit_set(ui->ed, kind, index, field, v ^ bit), (v & bit) ? "flag off" : "flag on");
}

/* выравнивание: продолжить текстуру по следующим стенам контура с тем же тайлом */
static void align_walls(bn_edui *ui, int32_t start)
{
    bn_world *w = ui->w;
    bn_edit_group_begin(ui->ed);
    int32_t cur = start, n = 0;
    while (n < 256) {
        const int32_t nx = w->walls[cur].point2;
        if (nx == start || w->walls[nx].picnum != w->walls[start].picnum) break;
        const int32_t xpan = (int32_t)(((uint32_t)w->walls[cur].xpan + (uint32_t)w->walls[cur].xrepeat * 8u * 256u) & 0xFFFFu);
        if (check(ui, bn_edit_set(ui->ed, BN_EK_WALL, nx, BN_EF_W_XPAN, xpan), NULL)) break;
        cur = nx;
        ++n;
    }
    bn_edit_group_end(ui->ed);
    char m[48];
    snprintf(m, sizeof m, "aligned %d wall(s)", (int)n);
    say(ui, m);
}

static const int k_clip_wall[] = { BN_EF_W_PICNUM, BN_EF_W_OVERPIC, BN_EF_W_SHADE, BN_EF_W_PAL, BN_EF_W_XREPEAT,
                                   BN_EF_W_YREPEAT, BN_EF_W_XPAN, BN_EF_W_YPAN, BN_EF_W_CSTAT };
static const int k_clip_ceil[] = { BN_EF_S_CEILPIC, BN_EF_S_CEILSHADE, BN_EF_S_CEILPAL, BN_EF_S_CEILSTAT, BN_EF_S_CEILXPAN, BN_EF_S_CEILYPAN };
static const int k_clip_floor[] = { BN_EF_S_FLOORPIC, BN_EF_S_FLOORSHADE, BN_EF_S_FLOORPAL, BN_EF_S_FLOORSTAT, BN_EF_S_FLOORXPAN, BN_EF_S_FLOORYPAN };
static const int k_clip_sprite[] = { BN_EF_P_PICNUM, BN_EF_P_SHADE, BN_EF_P_PAL, BN_EF_P_XREPEAT, BN_EF_P_YREPEAT, BN_EF_P_CSTAT };

static void copy_paste(bn_edui *ui, int paste)
{
    const int *f = NULL;
    int32_t nf = 0, kind = 0;
    switch (ui->aim) {
    case AK_WALL:   f = k_clip_wall; nf = 9; kind = BN_EK_WALL; break;
    case AK_SPRITE: f = k_clip_sprite; nf = 6; kind = BN_EK_SPRITE; break;
    case AK_PLANE:  f = ui->aim_plane == BN_PLANE_CEIL ? k_clip_ceil : k_clip_floor; nf = 6; kind = BN_EK_SECTOR; break;
    default: say(ui, "! aim at a wall, floor, ceiling or sprite"); return;
    }
    const int ckind = ui->aim == AK_PLANE ? 100 : kind;       /* у плоскостей потолок и пол взаимозаменяемы */
    if (!paste) {
        for (int32_t k = 0; k < nf; ++k) bn_edit_get(ui->w, kind, ui->aim_index, f[k], &ui->clip[k]);
        ui->clip_kind = ckind;
        say(ui, "copied");
        return;
    }
    if (ui->clip_kind != ckind) { say(ui, "! nothing of this kind copied"); return; }
    bn_edit_group_begin(ui->ed);
    for (int32_t k = 0; k < nf; ++k) if (check(ui, bn_edit_set(ui->ed, kind, ui->aim_index, f[k], ui->clip[k]), NULL)) break;
    bn_edit_group_end(ui->ed);
    say(ui, "pasted");
}

/* ---- M12 (ADR-0020): браузер тайлов и кисть ---- */

void    bn_edui_set_tiles(bn_edui *ui, const bn_tileset *ts) { ui->tiles = ts; }
int     bn_edui_browsing(const bn_edui *ui) { return ui->browse; }
int     bn_edui_base_palette(const bn_edui *ui) { return ui->mode == BN_UI_MODE_3D || ui->browse; }
int32_t bn_edui_brush(const bn_edui *ui) { return ui->brush; }

/* Поле тайла поверхности под прицелом (3D) или под курсором (2D): over — верхний тайл стены (маска),
 * upper — потолок вместо пола (2D). 0 — поверхность есть. */
static int tile_target(bn_edui *ui, int over, int upper, int *kind, int32_t *index, int *field)
{
    if (ui->mode == BN_UI_MODE_3D) {
        update_aim(ui);
        switch (ui->aim) {
        case AK_WALL:   *kind = BN_EK_WALL; *index = ui->aim_index; *field = over ? BN_EF_W_OVERPIC : BN_EF_W_PICNUM; return 0;
        case AK_PLANE:  *kind = BN_EK_SECTOR; *index = ui->aim_index; *field = plane_field(ui, BN_EF_S_CEILPIC, BN_EF_S_FLOORPIC); return 0;
        case AK_SPRITE: *kind = BN_EK_SPRITE; *index = ui->aim_index; *field = BN_EF_P_PICNUM; return 0;
        default: return -1;
        }
    }
    switch (ui->hover) {
    case HK_WALL: case HK_VERTEX: *kind = BN_EK_WALL; *index = ui->hover_index; *field = over ? BN_EF_W_OVERPIC : BN_EF_W_PICNUM; return 0;
    case HK_SPRITE: *kind = BN_EK_SPRITE; *index = ui->hover_index; *field = BN_EF_P_PICNUM; return 0;
    default:
        if (ui->hover_sector < 0) return -1;
        *kind = BN_EK_SECTOR; *index = ui->hover_sector; *field = upper ? BN_EF_S_CEILPIC : BN_EF_S_FLOORPIC;
        return 0;
    }
}

/* Показанные тайлы: все, кроме пропусков (пакет с номерами выше набора заполняет их тайлом «нет арта»). */
static int build_blist(bn_edui *ui)
{
    const bn_tileset *ts = ui->tiles;
    if (!ts || ts->count <= 0) return -1;
    int32_t *l = (int32_t *)realloc(ui->blist, (size_t)ts->count * sizeof *l);
    if (!l) return -1;
    ui->blist = l;
    const uint8_t *filler = ts->count > BN_PIC_TEST_F ? ts->tiles[BN_PIC_TEST_F].data : NULL;
    int32_t n = 0;
    for (int32_t i = 0; i < ts->count; ++i) {
        if (!ts->tiles[i].data || (filler && i != BN_PIC_TEST_F && ts->tiles[i].data == filler)) continue;
        l[n++] = i;
    }
    ui->bcount = n;
    return n ? 0 : -1;
}

/* Первый показанный тайл с номером ≥ pic (номера растут). */
static int32_t blist_find(const bn_edui *ui, int32_t pic)
{
    int32_t lo = 0, hi = ui->bcount;
    while (lo < hi) {
        const int32_t mid = (lo + hi) / 2;
        if (ui->blist[mid] < pic) lo = mid + 1; else hi = mid;
    }
    return lo < ui->bcount ? lo : ui->bcount - 1;
}

typedef struct { int32_t cols, rows, cell, thumb, rowh, top, left; } blayout;

static void browse_layout(const bn_edui *ui, blayout *L)
{
    L->cols = ui->fw / 64 > 4 ? ui->fw / 64 : 4;
    L->cell = ui->fw / L->cols;
    L->thumb = L->cell - 8;
    L->rowh = L->thumb + 12;
    L->top = 22;
    L->left = (ui->fw - L->cols * L->cell) / 2;
    L->rows = (ui->fh - L->top - 24) / L->rowh > 1 ? (ui->fh - L->top - 24) / L->rowh : 1;
}

static void browse_clamp_scroll(bn_edui *ui)
{
    blayout L;
    browse_layout(ui, &L);
    const int32_t last = (ui->bcount + L.cols - 1) / L.cols - L.rows;
    if (ui->bscroll > last) ui->bscroll = last;
    if (ui->bscroll < 0) ui->bscroll = 0;
}

static void browse_show_sel(bn_edui *ui)
{
    blayout L;
    browse_layout(ui, &L);
    const int32_t row = ui->bsel / L.cols;
    if (row < ui->bscroll) ui->bscroll = row;
    if (row >= ui->bscroll + L.rows) ui->bscroll = row - L.rows + 1;
    browse_clamp_scroll(ui);
}

static int32_t browse_cell(const bn_edui *ui, int32_t sx, int32_t sy)
{
    blayout L;
    browse_layout(ui, &L);
    if (sy < L.top || sx < L.left) return -1;
    const int32_t c = (sx - L.left) / L.cell, r = (sy - L.top) / L.rowh;
    if (c >= L.cols || r >= L.rows) return -1;
    const int32_t k = (ui->bscroll + r) * L.cols + c;
    return k < ui->bcount ? k : -1;
}

static void open_browser(bn_edui *ui, int over, int upper)
{
    if (build_blist(ui)) { say(ui, "! no tiles"); return; }
    int kind = 0, field = 0;
    int32_t index = -1, cur = ui->brush >= 0 ? ui->brush : ui->last_pic;
    ui->bkind = -1;
    if (!tile_target(ui, over, upper, &kind, &index, &field)) {
        ui->bkind = kind; ui->bindex = index; ui->bfield = field;
        int32_t v;
        if (!bn_edit_get(ui->w, kind, index, field, &v)) cur = v;
    }
    ui->bsel = blist_find(ui, cur);
    ui->bnum[0] = '\0';
    ui->bhover = -1;
    ui->browse = 1;
    browse_show_sel(ui);
    say(ui, ui->bkind >= 0 ? "tiles: ENTER or click puts the tile on the surface" : "tiles: ENTER or click takes the tile into the brush");
}

/* Тайл с прозрачными пикселями (спрайт, решётка) на глухой стене: прозрачное рисуется розовым — подсказать. */
static void hint_seethrough(bn_edui *ui, int kind, int32_t index, int field, int32_t pic)
{
    if (!ui->tiles || kind != BN_EK_WALL || field != BN_EF_W_PICNUM || pic < 0 || pic >= ui->tiles->count) return;
    if (!(ui->tiles->tiles[pic].flags & (BN_TILE_MASKED | BN_TILE_ROT5 | BN_TILE_ROT8))) return;
    if (ui->w->walls[index].nextwall >= 0 && (ui->w->walls[index].cstat & BN_WALL_MASKED)) return;
    char m[112];
    snprintf(m, sizeof m, "tile %d has see-through pixels: on a solid wall they show pink (it is a sprite or a grate tile)", (int)pic);
    say(ui, m);
}

static void browse_apply(bn_edui *ui)
{
    if (ui->bsel < 0 || ui->bsel >= ui->bcount) return;
    const int32_t pic = ui->blist[ui->bsel];
    ui->brush = pic;
    ui->last_pic = pic;
    ui->browse = 0;
    char m[64];
    if (ui->bkind < 0) { snprintf(m, sizeof m, "brush: tile %d", (int)pic); say(ui, m); return; }
    snprintf(m, sizeof m, "tile %d (and in the brush)", (int)pic);
    if (!check(ui, bn_edit_set(ui->ed, ui->bkind, ui->bindex, ui->bfield, pic), m)) hint_seethrough(ui, ui->bkind, ui->bindex, ui->bfield, pic);
}

static void key_browse(bn_edui *ui, int32_t key)
{
    blayout L;
    browse_layout(ui, &L);
    const int32_t page = L.cols * L.rows;
    int32_t sel = ui->bsel;
    switch (key) {
    case BN_K_ESC: case BN_K_A + ('V' - 'A'): ui->browse = 0; say(ui, "tiles closed"); return;
    case BN_K_ENTER: browse_apply(ui); return;
    case BN_K_LEFT:  sel -= 1; break;
    case BN_K_RIGHT: sel += 1; break;
    case BN_K_UP:    sel -= L.cols; break;
    case BN_K_DOWN:  sel += L.cols; break;
    case BN_K_PGUP:  sel -= page; break;
    case BN_K_PGDN:  sel += page; break;
    case BN_K_HOME:  sel = 0; break;
    case BN_K_END:   sel = ui->bcount - 1; break;
    case BN_K_BACKSPACE: { const size_t n = strlen(ui->bnum); if (n) ui->bnum[n - 1] = '\0'; return; }
    default:
        if (key >= BN_K_0 && key <= BN_K_9) {
            size_t n = strlen(ui->bnum);
            if (n >= 4) n = 0;                         /* пятая цифра — новый номер */
            ui->bnum[n] = (char)('0' + key - BN_K_0);
            ui->bnum[n + 1] = '\0';
            ui->bsel = blist_find(ui, (int32_t)strtol(ui->bnum, NULL, 10));
            browse_show_sel(ui);
        }
        return;
    }
    ui->bnum[0] = '\0';
    ui->bsel = sel < 0 ? 0 : sel >= ui->bcount ? ui->bcount - 1 : sel;
    browse_show_sel(ui);
}

/* Левая кнопка в 3D: тайл кисти — на поверхность под прицелом. */
static void paint(bn_edui *ui)
{
    if (ui->brush < 0) { say(ui, "! no brush: V - choose a tile, G - take the tile under the crosshair"); return; }
    int kind = 0, field = 0;
    int32_t index = -1;
    if (tile_target(ui, 0, 0, &kind, &index, &field)) { say(ui, "! aim at a wall, floor, ceiling or sprite"); return; }
    char m[48];
    snprintf(m, sizeof m, "painted tile %d", (int)ui->brush);
    if (!check(ui, bn_edit_set(ui->ed, kind, index, field, ui->brush), m)) hint_seethrough(ui, kind, index, field, ui->brush);
}

/* Пипетка: тайл под прицелом — в кисть. */
static void take_brush(bn_edui *ui, int over)
{
    int kind = 0, field = 0;
    int32_t index = -1, v = 0;
    if (tile_target(ui, over, 0, &kind, &index, &field) || bn_edit_get(ui->w, kind, index, field, &v)) {
        say(ui, "! aim at a wall, floor, ceiling or sprite");
        return;
    }
    ui->brush = v;
    ui->last_pic = v;
    char m[48];
    snprintf(m, sizeof m, "brush: tile %d", (int)v);
    say(ui, m);
}

/* ---- M12.3 (ADR-0020): порталы ---- */

/* K: первая половина пары, затем вторая — связать. block — Ctrl: стена — окно, плоскость — вода. */
static void portal_pick(bn_edui *ui, int kind, int32_t index, int block)
{
    if (kind == LK_NONE) { say(ui, "! K: aim at a solid wall, a floor or a ceiling"); return; }
    if (ui->link_kind == LK_NONE) {
        ui->link_kind = kind;
        ui->link_index = index;
        say(ui, kind == LK_WALL ? "portal: K on the second wall (CTRL+K - a window only), ESC - cancel"
              : kind == LK_FLOOR ? "portal: K on the ceiling of the room below (CTRL+K - water), ESC - cancel"
                                 : "portal: K on the floor of the room above (CTRL+K - water), ESC - cancel");
        return;
    }
    const int fk = ui->link_kind;
    const int32_t fi = ui->link_index;
    ui->link_kind = LK_NONE;
    if (fk == LK_WALL || kind == LK_WALL) {
        if (fk != kind) { say(ui, "! a wall portal joins two walls"); return; }
        check(ui, bn_edit_link_walls(ui->ed, fi, index, block ? BN_PORTAL_BLOCK : 0), block ? "window portal made" : "wall portal made");
        return;
    }
    if (fk == kind) { say(ui, "! a floor portal joins the floor of one room and the ceiling of another"); return; }
    const int32_t upper = fk == LK_FLOOR ? fi : index, lower = fk == LK_FLOOR ? index : fi;
    check(ui, bn_edit_link_planes(ui->ed, upper, lower, block ? BN_PORTAL_WATER : 0), block ? "water surface made" : "floor portal made");
}

static void portal_unlink(bn_edui *ui, int kind, int32_t index)
{
    ui->link_kind = LK_NONE;
    if (kind == LK_WALL) check(ui, bn_edit_unlink_wall(ui->ed, index), "portal removed");
    else if (kind == LK_FLOOR || kind == LK_CEIL) check(ui, bn_edit_unlink_plane(ui->ed, index, kind == LK_FLOOR), "portal removed");
    else say(ui, "! SHIFT+K: aim at a portal wall, floor or ceiling");
}

static void extend_sector(bn_edui *ui, int32_t sector, int up)
{
    int32_t ns = -1;
    if (sector < 0) { say(ui, "! X: aim at a floor or ceiling (2D: point inside a sector)"); return; }
    if (bn_edit_extend_sector(ui->ed, sector, up, &ns)) { check(ui, -1, NULL); return; }
    char m[96];
    snprintf(m, sizeof m, up ? "new floor above: sector %d (open to this room)" : "new floor below: sector %d (open to this room)", (int)ns);
    say(ui, m);
}

static int aim_link_kind(const bn_edui *ui)
{
    if (ui->aim == AK_WALL) return LK_WALL;
    if (ui->aim == AK_PLANE) return ui->aim_plane == BN_PLANE_CEIL ? LK_CEIL : LK_FLOOR;
    return LK_NONE;
}


/* ---- M13 (ADR-0021): наклоны, пандусы, ступени, сквозной сектор ---- */

/* Стена внешнего контура сектора, ближайшая к точке. */
static int32_t nearest_outer_wall(const bn_world *w, int32_t s, bn_coord x, bn_coord y)
{
    const bn_sector *sec = &w->sectors[s];
    int32_t best = -1, i = sec->wallptr, guard = 0;
    int64_t bd = 0;
    do {
        const int64_t d = dist2_wall(w, i, x, y);
        if (best < 0 || d < bd) { best = i; bd = d; }
        i = w->walls[i].point2;
    } while (i != sec->wallptr && ++guard <= sec->wallnum);
    return best;
}

static void say_slope(bn_edui *ui, int32_t s, int floor, const char *what)
{
    const bn_plane *pl = floor ? &ui->w->sectors[s].floor : &ui->w->sectors[s].ceiling;
    const int32_t h = (pl->stat & BN_PLANE_SLOPED) ? pl->heinum : 0;
    char m[112];
    if (!h) snprintf(m, sizeof m, "%s%s of sector %d: flat", what, floor ? "floor" : "ceiling", (int)s);
    else snprintf(m, sizeof m, "%s%s of sector %d: slope %d, %d%% %s from the axis (wall %d)", what, floor ? "floor" : "ceiling",
                  (int)s, (int)h, (int)((h < 0 ? -h : h) * 100 / 4096), h < 0 ? "up" : "down", (int)ui->w->sectors[s].wallptr);
    say(ui, m);
}

/* H: ось наклона — стена wall или ближайшая к точке (x, y) стена сектора s. */
static void slope_axis(bn_edui *ui, int32_t wall, int32_t s, bn_coord x, bn_coord y)
{
    /* M14: у общей стены две стороны — берём сторону сектора, в котором курсор (стена колонны в зале — его
     * остров, а у сектора-лестницы внутри — внешний контур) */
    if (wall >= 0 && s >= 0 && wall_sector(ui->w, wall) != s && ui->w->walls[wall].nextwall >= 0 &&
        wall_sector(ui->w, ui->w->walls[wall].nextwall) == s) wall = ui->w->walls[wall].nextwall;
    if (wall < 0 && s >= 0 && s < ui->w->numsectors) wall = nearest_outer_wall(ui->w, s, x, y);
    if (wall < 0) { say(ui, "! aim at a wall, floor or ceiling (2D: point at a wall or inside a sector)"); return; }
    const int32_t sec = wall_sector(ui->w, wall);         /* индексы стен сектора сдвинутся: ось станет первой */
    if (bn_edit_set_hinge(ui->ed, wall)) { check(ui, -1, NULL); return; }
    char m[112];
    snprintf(m, sizeof m, "slope axis: wall %d of sector %d (3D: HOME/END tilt; T ramp, SHIFT+T stairs)",
             (int)(sec >= 0 ? ui->w->sectors[sec].wallptr : wall), (int)sec);
    say(ui, m);
}

static void ramp(bn_edui *ui, int32_t s, int floor)
{
    if (s < 0) { say(ui, "! aim at a floor or ceiling (2D: point inside a sector)"); return; }
    if (bn_edit_ramp(ui->ed, s, floor)) { check(ui, -1, NULL); return; }
    say_slope(ui, s, floor, "ramp: ");
}

static void stairs(bn_edui *ui, int32_t s, int32_t riser)
{
    if (s < 0) { say(ui, "! aim at a floor (2D: point inside a sector)"); return; }
    int32_t n = 0;
    if (bn_edit_stairs(ui->ed, s, riser, &n)) { check(ui, -1, NULL); return; }
    char m[64];
    snprintf(m, sizeof m, "stairs: %d steps of up to %d", (int)n, (int)riser);
    say(ui, m);
}

static void merge_up(bn_edui *ui, int32_t s)
{
    if (s < 0) { say(ui, "! aim at a floor or ceiling (2D: point inside a sector)"); return; }
    check(ui, bn_edit_merge_up(ui->ed, s), "open to the floor above: the sector is two floors high (H, then T or SHIFT+T)");
}

static void key_3d(bn_edui *ui, int32_t key, uint32_t mods)
{
    const int ctrl = (mods & BN_UI_CTRL) != 0, shift = (mods & BN_UI_SHIFT) != 0;
    update_aim(ui);
    const int32_t i = ui->aim_index;
    switch (key) {
    case BN_K_ENTER:
        ui->mode = BN_UI_MODE_2D;
        if (ui->cam.sector >= 0 && ui->cam.sector < ui->w->numsectors) {   /* M12: этаж — пол сектора камеры */
            bn_coord cz, fz;
            bn_getzsofslope(ui->w, ui->cam.sector, ui->cam.x, ui->cam.y, &cz, &fz);
            set_level(ui, ui->lvl_on, fz);
        }
        ui->cx = ui->cam.x; ui->cy = ui->cam.y;
        ui->view.world_cx = ui->cx; ui->view.world_cy = ui->cy;
        update_hover(ui);
        say(ui, "2D");
        return;
    case BN_K_PGUP: case BN_K_PGDN: {
        if (ui->aim != AK_PLANE) { say(ui, "! aim at a floor or ceiling"); return; }
        const int32_t step = ctrl ? 128 : 1024;
        bump(ui, BN_EK_SECTOR, i, plane_field(ui, BN_EF_S_CEILZ, BN_EF_S_FLOORZ), key == BN_K_PGUP ? -step : step,
             -BN_COORD_HARD_LIMIT * 16 + 1, BN_COORD_HARD_LIMIT * 16 - 1);
        return;
    }
    case BN_K_HOME: case BN_K_END: {                /* M13: наклон — дальний от оси край вверх / вниз */
        if (ui->aim != AK_PLANE) { say(ui, "! aim at a floor or ceiling to tilt it"); return; }
        const int fl = ui->aim_plane != BN_PLANE_CEIL;
        const bn_plane *pl = fl ? &ui->w->sectors[i].floor : &ui->w->sectors[i].ceiling;
        const int32_t cur = (pl->stat & BN_PLANE_SLOPED) ? pl->heinum : 0, step = ctrl ? 64 : 512;
        const int32_t nh = shift ? 0 : bn_clamp32(cur + (key == BN_K_HOME ? -step : step), -32767, 32767);
        if (bn_edit_set_slope(ui->ed, i, fl, nh)) { check(ui, -1, NULL); return; }
        say_slope(ui, i, fl, "");
        return;
    }
    case BN_K_A + ('H' - 'A'):                     /* M13: ось наклона */
        if (ui->aim == AK_WALL) slope_axis(ui, i, -1, 0, 0);
        else if (ui->aim == AK_PLANE) slope_axis(ui, -1, i, ui->aim_x, ui->aim_y);
        else slope_axis(ui, -1, -1, 0, 0);
        return;
    case BN_K_A + ('T' - 'A'):                     /* M13: пандус (Shift — ступени, Ctrl+Shift — вдвое ниже) */
        if (ui->aim != AK_PLANE) { say(ui, "! aim at a floor (or a ceiling for a ceiling ramp)"); return; }
        if (shift) stairs(ui, i, ctrl ? 512 : 1024);
        else ramp(ui, i, ui->aim_plane != BN_PLANE_CEIL);
        return;
    case BN_K_A + ('U' - 'A'):                     /* M13: сквозной сектор в два этажа */
        merge_up(ui, ui->aim == AK_PLANE ? i : -1);
        return;
    case BN_K_PLUS: case BN_K_MINUS: {
        const int32_t d = key == BN_K_PLUS ? -1 : 1;                  /* плюс — светлее */
        if (ui->aim == AK_WALL) bump(ui, BN_EK_WALL, i, BN_EF_W_SHADE, d, -128, 127);
        else if (ui->aim == AK_SPRITE) bump(ui, BN_EK_SPRITE, i, BN_EF_P_SHADE, d, -128, 127);
        else if (ui->aim == AK_PLANE) bump(ui, BN_EK_SECTOR, i, plane_field(ui, BN_EF_S_CEILSHADE, BN_EF_S_FLOORSHADE), d, -128, 127);
        return;
    }
    case BN_K_PERIOD: case BN_K_COMMA: {
        const int32_t d = key == BN_K_PERIOD ? 1 : -1;
        if (ui->aim == AK_WALL) bump(ui, BN_EK_WALL, i, BN_EF_W_PICNUM, d, 0, 32767);
        else if (ui->aim == AK_SPRITE) bump(ui, BN_EK_SPRITE, i, BN_EF_P_PICNUM, d, 0, 32767);
        else if (ui->aim == AK_PLANE) bump(ui, BN_EK_SECTOR, i, plane_field(ui, BN_EF_S_CEILPIC, BN_EF_S_FLOORPIC), d, 0, 32767);
        return;
    }
    case BN_K_LBRACKET: case BN_K_RBRACKET: {
        const int32_t d = (key == BN_K_RBRACKET ? 8 : -8) * 256;      /* 8 текселей */
        if (ui->aim == AK_WALL) bump(ui, BN_EK_WALL, i, shift ? BN_EF_W_YPAN : BN_EF_W_XPAN, d, 0, 65535);
        else if (ui->aim == AK_PLANE)
            bump(ui, BN_EK_SECTOR, i, shift ? plane_field(ui, BN_EF_S_CEILYPAN, BN_EF_S_FLOORYPAN)
                                            : plane_field(ui, BN_EF_S_CEILXPAN, BN_EF_S_FLOORXPAN), d, 0, 65535);
        return;
    }
    case BN_K_SEMICOLON: case BN_K_QUOTE: {
        const int32_t d = key == BN_K_QUOTE ? 1 : -1;
        if (ui->aim == AK_WALL) bump(ui, BN_EK_WALL, i, shift ? BN_EF_W_YREPEAT : BN_EF_W_XREPEAT, d, 1, 255);
        else if (ui->aim == AK_SPRITE) bump(ui, BN_EK_SPRITE, i, shift ? BN_EF_P_YREPEAT : BN_EF_P_XREPEAT, d, 1, 255);
        return;
    }
    case BN_K_A + ('F' - 'A'):
        if (ui->aim == AK_WALL) toggle(ui, BN_EK_WALL, i, BN_EF_W_CSTAT, BN_WALL_XFLIP);
        else if (ui->aim == AK_SPRITE) toggle(ui, BN_EK_SPRITE, i, BN_EF_P_CSTAT, BN_SPR_XFLIP);
        else if (ui->aim == AK_PLANE) toggle(ui, BN_EK_SECTOR, i, plane_field(ui, BN_EF_S_CEILSTAT, BN_EF_S_FLOORSTAT), BN_PLANE_XFLIP);
        return;
    case BN_K_A + ('B' - 'A'):
        if (ui->aim == AK_WALL) toggle(ui, BN_EK_WALL, i, BN_EF_W_CSTAT, BN_WALL_BLOCK);
        else if (ui->aim == AK_SPRITE) toggle(ui, BN_EK_SPRITE, i, BN_EF_P_CSTAT, BN_SPR_BLOCK);
        return;
    case BN_K_A + ('M' - 'A'):
        if (ui->aim == AK_WALL) toggle(ui, BN_EK_WALL, i, BN_EF_W_CSTAT, BN_WALL_MASKED);
        return;
    case BN_K_A + ('R' - 'A'):                     /* тип спрайта по кругу: лицо → стена → пол → воксели (M9.6) */
        if (ui->aim == AK_SPRITE) {
            int32_t v;
            if (bn_edit_get(ui->w, BN_EK_SPRITE, i, BN_EF_P_CSTAT, &v)) return;
            const int32_t t = (int32_t)(((uint32_t)v & BN_SPR_TYPE_MASK) + (1u << 4)) & (int32_t)BN_SPR_TYPE_MASK;
            static const char *const names[4] = { "face sprite", "wall sprite", "floor sprite", "voxel sprite" };
            check(ui, bn_edit_set(ui->ed, BN_EK_SPRITE, i, BN_EF_P_CSTAT, (v & ~(int32_t)BN_SPR_TYPE_MASK) | t), names[t >> 4]);
        }
        return;
    case BN_K_A + ('P' - 'A'):
        if (ui->aim == AK_PLANE) toggle(ui, BN_EK_SECTOR, i, plane_field(ui, BN_EF_S_CEILSTAT, BN_EF_S_FLOORSTAT), BN_PLANE_PARALLAX);
        return;
    case BN_K_SLASH:
        if (ui->aim == AK_WALL) align_walls(ui, i);
        else say(ui, "! aim at a wall to align");
        return;
    case BN_K_A + ('C' - 'A'): if (ctrl) copy_paste(ui, 0); return;
    case BN_K_A + ('V' - 'A'):
        if (ctrl) copy_paste(ui, 1);
        else open_browser(ui, shift, 0);           /* M12: браузер тайлов для поверхности под прицелом */
        return;
    case BN_K_A + ('G' - 'A'): take_brush(ui, shift); return;
    case BN_K_A + ('K' - 'A'):                     /* M12.3: портал */
        if (shift) portal_unlink(ui, aim_link_kind(ui), i);
        else portal_pick(ui, aim_link_kind(ui), i, ctrl);
        return;
    case BN_K_A + ('X' - 'A'):                     /* M12.3: этаж выше (потолок) или ниже (пол) — проём */
        if (ui->aim == AK_PLANE) extend_sector(ui, i, ui->aim_plane == BN_PLANE_CEIL);
        else extend_sector(ui, -1, 0);
        return;
    case BN_K_ESC:
        if (ui->link_kind) { ui->link_kind = LK_NONE; say(ui, "cancelled"); }
        return;
    case BN_K_A + ('S' - 'A'): if (ctrl) ui->req |= BN_UI_REQ_SAVE; return;
    case BN_K_A + ('E' - 'A'): if (ctrl) ui->req |= BN_UI_REQ_EXPORT; return;
    case BN_K_TAB:
        if (ui->aim == AK_WALL) open_panel(ui, BN_EK_WALL, i, 0);
        else if (ui->aim == AK_SPRITE) open_panel(ui, BN_EK_SPRITE, i, 0);
        else if (ui->aim == AK_PLANE) open_panel(ui, BN_EK_SECTOR, i, ui->aim_plane == BN_PLANE_CEIL ? BN_EF_S_CEILZ : BN_EF_S_FLOORZ);
        else say(ui, "! aim at something");
        return;
    default: return;
    }
}

void bn_edui_hold(bn_edui *ui, uint32_t hold)
{
    if (ui->browse) return;
    if (ui->mode != BN_UI_MODE_3D || !hold || ui->panel) {
        if (ui->mode == BN_UI_MODE_2D && hold && !ui->panel) {
            const bn_coord step = (bn_coord)bn_muldiv64((hold & BN_UI_HOLD_FAST) ? 16 : 6, 65536, ui->view.scale_q16);
            if (hold & BN_UI_HOLD_FWD) ui->view.world_cy -= step;
            if (hold & BN_UI_HOLD_BACK) ui->view.world_cy += step;
            if (hold & BN_UI_HOLD_LEFT) ui->view.world_cx -= step;
            if (hold & BN_UI_HOLD_RIGHT) ui->view.world_cx += step;
        }
        return;
    }
    const int32_t sp = (hold & BN_UI_HOLD_FAST) ? 96 : 32;
    const int64_t c = bn_cos_lerp(ui->cam.ang), s = bn_sin_lerp(ui->cam.ang);
    int64_t dx = 0, dy = 0, dz = 0;
    if (hold & BN_UI_HOLD_FWD)   { dx += (c * sp) >> 30; dy += (s * sp) >> 30; }
    if (hold & BN_UI_HOLD_BACK)  { dx -= (c * sp) >> 30; dy -= (s * sp) >> 30; }
    if (hold & BN_UI_HOLD_RIGHT) { dx -= (s * sp) >> 30; dy += (c * sp) >> 30; }
    if (hold & BN_UI_HOLD_LEFT)  { dx += (s * sp) >> 30; dy -= (c * sp) >> 30; }
    if (hold & BN_UI_HOLD_UP)    dz -= sp * 16;
    if (hold & BN_UI_HOLD_DOWN)  dz += sp * 16;
    bn_angle ang = ui->cam.ang;
    if (hold & BN_UI_HOLD_TURNL) ang -= 0x02000000u;
    if (hold & BN_UI_HOLD_TURNR) ang += 0x02000000u;
    set_cam(ui, (bn_coord)(ui->cam.x + dx), (bn_coord)(ui->cam.y + dy), (bn_coord)(ui->cam.z + dz), ang, ui->cam.horiz);
}

/* ---- панель свойств ---- */

static void key_panel(bn_edui *ui, int32_t key)
{
    const int32_t nf = bn_edit_field_count(ui->pkind);
    switch (key) {
    case BN_K_ESC: case BN_K_TAB: ui->panel = 0; return;
    case BN_K_UP:   ui->pfield = (ui->pfield + nf - 1) % nf; ui->ptext[0] = '\0'; return;
    case BN_K_DOWN: ui->pfield = (ui->pfield + 1) % nf; ui->ptext[0] = '\0'; return;
    case BN_K_HOME: ui->pfield = 0; ui->ptext[0] = '\0'; return;
    case BN_K_BACKSPACE: { const size_t n = strlen(ui->ptext); if (n) ui->ptext[n - 1] = '\0'; return; }
    case BN_K_MINUS: if (!ui->ptext[0]) { ui->ptext[0] = '-'; ui->ptext[1] = '\0'; } return;
    case BN_K_ENTER: {
        if (!ui->ptext[0] || (ui->ptext[0] == '-' && !ui->ptext[1])) return;
        int64_t v = 0;
        int neg = ui->ptext[0] == '-';
        for (const char *p = ui->ptext + neg; *p; ++p) v = v * 10 + (*p - '0');
        if (neg) v = -v;
        ui->ptext[0] = '\0';
        if (v < INT32_MIN || v > INT32_MAX) { say(ui, "! number out of range"); return; }
        char m[64];
        snprintf(m, sizeof m, "%s = %d", bn_edit_field_name(ui->pkind, ui->pfield), (int)v);
        check(ui, bn_edit_set(ui->ed, ui->pkind, ui->pindex, ui->pfield, (int32_t)v), m);
        return;
    }
    default:
        if (key >= BN_K_0 && key <= BN_K_9) {
            const size_t n = strlen(ui->ptext);
            if (n < 11) { ui->ptext[n] = (char)('0' + key - BN_K_0); ui->ptext[n + 1] = '\0'; }
        }
        return;
    }
}

/* ---- события ---- */

void bn_edui_event(bn_edui *ui, const bn_ui_event *e)
{
    /* M12: браузер тайлов забирает указатель, кнопку и колесо; щелчок по тайлу — событие «pick N» (журнал) */
    if (ui->browse && (e->type == BN_UI_PTR || e->type == BN_UI_BUTTON || e->type == BN_UI_WHEEL)) {
        if (e->type == BN_UI_PTR) ui->bhover = browse_cell(ui, e->x, e->y);
        else if (e->type == BN_UI_WHEEL) { ui->bscroll += e->a > 0 ? -1 : 1; browse_clamp_scroll(ui); }
        else if (e->a && e->key == 1 && ui->bhover >= 0 && ui->bhover < ui->bcount) {
            bn_ui_event pk;
            memset(&pk, 0, sizeof pk);
            pk.type = BN_UI_PICK;
            pk.a = ui->blist[ui->bhover];
            bn_edui_event(ui, &pk);
        }
        return;
    }
    jevent(ui, e);
    switch (e->type) {
    case BN_UI_PICK:
        if (ui->browse) {
            const int32_t k = blist_find(ui, e->a);
            if (k >= 0 && ui->blist[k] == e->a) { ui->bsel = k; browse_apply(ui); }
            else say(ui, "! no such tile");
        }
        return;
    case BN_UI_PTR:
        if (ui->mode == BN_UI_MODE_2D) pointer_screen(ui, e->x, e->y);
        return;
    case BN_UI_PTR_WORLD:
        ui->cx = bn_clamp32(e->x, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        ui->cy = bn_clamp32(e->y, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        update_hover(ui);
        return;
    case BN_UI_LOOK:
        if (ui->mode == BN_UI_MODE_3D) set_cam(ui, e->x, e->y, e->z, bn_angle_from_build(e->a & 2047), e->b);
        return;
    case BN_UI_WHEEL:
        if (ui->mode == BN_UI_MODE_2D) zoom(ui, e->a > 0);
        return;
    case BN_UI_VIEW:
        ui->view.world_cx = bn_clamp32(e->x, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        ui->view.world_cy = bn_clamp32(e->y, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        ui->view.scale_q16 = bn_clamp32(e->a, 16, 1 << 22);
        if (ui->mode == BN_UI_MODE_2D) update_hover(ui);
        return;
    case BN_UI_TEXT:
        if (!ui->panel) return;
        for (const char *p = e->text; *p; ++p) {
            if (*p == '-') key_panel(ui, BN_K_MINUS);
            else if (*p >= '0' && *p <= '9') key_panel(ui, BN_K_0 + (*p - '0'));
        }
        return;
    case BN_UI_BUTTON:
        if (ui->mode == BN_UI_MODE_3D) {                /* M12: левая кнопка — покрасить кистью */
            if (e->key == 1 && e->a && !ui->panel) paint(ui);
            return;
        }
        if (e->key != 1) return;
        if (e->a) {
            update_hover(ui);
            if (ui->hover == HK_VERTEX) { ui->drag = 1; ui->dragx = ui->hvx; ui->dragy = ui->hvy; }
            else if (ui->hover == HK_SPRITE) { ui->drag = 2; ui->drag_sprite = ui->hover_index; }
            else if (ui->hover == HK_WALL) { ui->drag = 3; ui->drag_index = ui->hover_index; ui->dragx = ui->cx; ui->dragy = ui->cy; }
            else if (ui->hover == HK_SECTOR) { ui->drag = 4; ui->drag_index = ui->hover_index; ui->dragx = ui->cx; ui->dragy = ui->cy; }
        } else if (ui->drag == 1) {
            ui->drag = 0;
            if (ui->cx != ui->dragx || ui->cy != ui->dragy) check(ui, bn_edit_move_point(ui->ed, ui->dragx, ui->dragy, ui->cx, ui->cy), "corner moved");
        } else if (ui->drag == 3 || ui->drag == 4) {      /* M12.4: стена или сектор целиком */
            const int wall = ui->drag == 3;
            ui->drag = 0;
            const bn_coord dx = (bn_coord)((int64_t)ui->cx - ui->dragx), dy = (bn_coord)((int64_t)ui->cy - ui->dragy);
            if (dx || dy) {
                if (wall) check(ui, bn_edit_move_wall(ui->ed, ui->drag_index, dx, dy), "wall moved");
                else check(ui, bn_edit_move_sector(ui->ed, ui->drag_index, dx, dy), "sector moved");
            }
        } else if (ui->drag == 2) {
            ui->drag = 0;
            const bn_sprite *sp = &ui->w->sprites[ui->drag_sprite];
            if (bn_sprite_is_used(ui->w, ui->drag_sprite)) {
                bn_coord cz, fz;
                const int32_t s = bn_updatesector(ui->w, ui->cx, ui->cy, sp->sectnum);
                if (s >= 0) {                       /* высота — в пределах нового сектора */
                    bn_getzsofslope(ui->w, s, ui->cx, ui->cy, &cz, &fz);
                    const bn_coord z = sp->z > fz ? fz : sp->z < cz ? cz : sp->z;
                    check(ui, bn_edit_move_sprite(ui->ed, ui->drag_sprite, ui->cx, ui->cy, z), "sprite moved");
                } else {
                    say(ui, "! a sprite must be inside a sector");
                }
            }
        }
        update_hover(ui);
        return;
    case BN_UI_KEY:
        break;
    default:
        return;
    }
    const int32_t key = e->key;
    const int ctrl = (e->mods & BN_UI_CTRL) != 0;
    if (ui->panel) { key_panel(ui, key); return; }
    if (ui->browse) { key_browse(ui, key); return; }
    /* общие клавиши */
    if (key == BN_K_F1) { ui->help = !ui->help; return; }
    if (key == BN_K_F9) { ui->req |= BN_UI_REQ_PLAY; return; }
    if (ctrl && key == BN_K_A + ('Z' - 'A')) { check(ui, bn_edit_undo(ui->ed), "undone"); if (ui->mode == BN_UI_MODE_2D) update_hover(ui); return; }
    if (ctrl && key == BN_K_A + ('Y' - 'A')) { check(ui, bn_edit_redo(ui->ed), "redone"); if (ui->mode == BN_UI_MODE_2D) update_hover(ui); return; }
    if (ctrl && key == BN_K_A + ('Q' - 'A')) { ui->req |= BN_UI_REQ_QUIT; return; }
    if (ui->mode == BN_UI_MODE_2D) { key_2d(ui, key, e->mods); update_hover(ui); }
    else key_3d(ui, key, e->mods);
}

/* ---- журнал: воспроизведение ---- */

int bn_edui_play_line(bn_edui *ui, const char *line)
{
    char cmd[16] = "", a[32] = "", b[16] = "", c[16] = "", d[16] = "";
    while (*line == ' ' || *line == '\t') ++line;
    if (!*line || *line == '#' || *line == '\n' || *line == '\r') return 0;
    const int n = sscanf(line, "%15s %31s %15s %15s %15s", cmd, a, b, c, d);
    if (strcmp(cmd, "wait") == 0 && n == 2) return 0;      /* пауза — забота проигрывателя (кадры) */
    bn_ui_event e;
    memset(&e, 0, sizeof e);
    if (strcmp(cmd, "key") == 0 && n >= 2) {
        e.type = BN_UI_KEY;
        e.key = bn_ui_key_by_name(a);
        if (!e.key) return -1;
        const char *mods[3] = { b, c, d };
        for (int k = 0; k < 3 && k + 3 <= n; ++k) {
            if (strcmp(mods[k], "ctrl") == 0) e.mods |= BN_UI_CTRL;
            else if (strcmp(mods[k], "shift") == 0) e.mods |= BN_UI_SHIFT;
            else if (strcmp(mods[k], "alt") == 0) e.mods |= BN_UI_ALT;
        }
    } else if (strcmp(cmd, "ptr") == 0 && n == 3) {
        e.type = BN_UI_PTR_WORLD;
        e.x = (int32_t)strtol(a, NULL, 10);
        e.y = (int32_t)strtol(b, NULL, 10);
    } else if (strcmp(cmd, "btn") == 0 && n == 3) {
        e.type = BN_UI_BUTTON;
        e.key = (int32_t)strtol(a, NULL, 10);
        e.a = (int32_t)strtol(b, NULL, 10);
    } else if (strcmp(cmd, "view") == 0 && n == 4) {
        e.type = BN_UI_VIEW;
        e.x = (int32_t)strtol(a, NULL, 10);
        e.y = (int32_t)strtol(b, NULL, 10);
        e.a = (int32_t)strtol(c, NULL, 10);
    } else if (strcmp(cmd, "pick") == 0 && n == 2) {
        e.type = BN_UI_PICK;
        e.a = (int32_t)strtol(a, NULL, 10);
    } else if (strcmp(cmd, "text") == 0 && n == 2) {
        e.type = BN_UI_TEXT;
        snprintf(e.text, sizeof e.text, "%.15s", a);
    } else if (strcmp(cmd, "look") == 0) {
        long v[5];
        if (sscanf(line, "%*s %ld %ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3], &v[4]) != 5) return -1;
        e.type = BN_UI_LOOK;
        e.x = (int32_t)v[0]; e.y = (int32_t)v[1]; e.z = (int32_t)v[2]; e.a = (int32_t)v[3]; e.b = (int32_t)v[4];
    } else {
        return -1;
    }
    bn_edui_event(ui, &e);
    return 0;
}

int32_t bn_edui_play(bn_edui *ui, const char *text, size_t len)
{
    int32_t bad = 0;
    char line[256];
    size_t i = 0;
    while (i < len) {
        size_t n = 0;
        while (i < len && text[i] != '\n') { if (n + 1 < sizeof line) line[n++] = text[i]; ++i; }
        line[n] = '\0';
        ++i;
        if (bn_edui_play_line(ui, line) != 0) ++bad;
    }
    return bad;
}

/* ---- рисование ---- */

/* Шрифт SW8 — заглавные латинские буквы, цифры и знаки: строчные выводятся заглавными. */
static void text(bn_frame8 *f, int32_t x, int32_t y, uint8_t c, const char *s)
{
    char up[192];
    size_t n = 0;
    for (; *s && n + 1 < sizeof up; ++s) up[n++] = (*s >= 'a' && *s <= 'z') ? (char)(*s - 'a' + 'A') : *s;
    up[n] = '\0';
    bn_sw8_text(f, x, y, 1, c, up);
}

static void draw_grid(bn_edui *ui, bn_frame8 *f)
{
    if (ui->grid <= 0) return;
    const int64_t px = ((int64_t)ui->grid * ui->view.scale_q16) >> 16;
    if (px < 8) return;
    int64_t x0, y0, x1, y1;
    s2w(ui, 0, 0, &x0, &y0);
    s2w(ui, f->width, f->height, &x1, &y1);
    const int64_t g = ui->grid;
    for (int64_t x = (x0 / g - 1) * g; x <= x1 + g; x += g) {
        int64_t sx, sy;
        w2s(ui, x, 0, &sx, &sy);
        for (int64_t y = 0; y < f->height; y += 2) if (sx >= 0 && sx < f->width) f->pixels[y * f->pitch + sx] = C_GRID;
    }
    for (int64_t y = (y0 / g - 1) * g; y <= y1 + g; y += g) {
        int64_t sx, sy;
        w2s(ui, 0, y, &sx, &sy);
        if (sy < 0 || sy >= f->height) continue;
        for (int64_t x = 0; x < f->width; x += 2) f->pixels[sy * f->pitch + x] = C_GRID;
    }
}

static void wall_line(bn_edui *ui, bn_frame8 *f, int32_t i, uint8_t c)
{
    const bn_wall *a = &ui->w->walls[i], *b = &ui->w->walls[a->point2];
    int64_t x0, y0, x1, y1;
    w2s(ui, a->x, a->y, &x0, &y0);
    w2s(ui, b->x, b->y, &x1, &y1);
    bn_sw8_line(f, x0, y0, x1, y1, c);
    bn_sw8_line(f, x0 + 1, y0, x1 + 1, y1, c);
}

/* ---- M12 (ADR-0020): 2D-карта этажа и порталы ---- */

static void dashed(bn_frame8 *f, int64_t x0, int64_t y0, int64_t x1, int64_t y1, uint8_t c)
{
    const int64_t dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    const int64_t n = adx > ady ? adx : ady;
    if (n > 4096) return;
    for (int64_t k = 0; k <= n; ++k) {
        if ((k >> 2) & 1) continue;
        const int64_t x = x0 + (n ? dx * k / n : 0), y = y0 + (n ? dy * k / n : 0);
        if (x >= 0 && x < f->width && y >= 0 && y < f->height) f->pixels[y * f->pitch + x] = c;
    }
}

static void wall_mid(const bn_edui *ui, int32_t i, int64_t *sx, int64_t *sy)
{
    const bn_wall *a = &ui->w->walls[i], *b = &ui->w->walls[a->point2];
    w2s(ui, ((int64_t)a->x + b->x) / 2, ((int64_t)a->y + b->y) / 2, sx, sy);
}

/* Этаж включён: чужие этажи — бледно, этаж — как bn_sw8_map2d (стены, проёмы, подсветка, спрайты, старт). */
static void draw_map_level(bn_edui *ui, bn_frame8 *f)
{
    const bn_world *w = ui->w;
    for (int pass = 0; pass < 4; ++pass)
        for (int32_t s = 0; s < w->numsectors; ++s) {
            const int on = sector_on_lvl(ui, s);
            if ((pass == 0) == on || (pass == 3 && s != ui->hover_sector)) continue;
            const bn_sector *sec = &w->sectors[s];
            for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
                const bn_wall *a = &w->walls[i];
                const int portal = a->nextwall >= 0;
                if ((pass == 1 && portal) || (pass == 2 && !portal)) continue;
                if (pass == 2 && a->nextwall < i && sector_on_lvl(ui, a->nextsector)) continue;
                static const uint8_t col[4] = { C_OFFLVL, C_MWALL, C_MPORTAL, C_MHILITE };
                const bn_wall *b = &w->walls[a->point2];
                int64_t x0, y0, x1, y1;
                w2s(ui, a->x, a->y, &x0, &y0);
                w2s(ui, b->x, b->y, &x1, &y1);
                bn_sw8_line(f, x0, y0, x1, y1, col[pass]);
            }
        }
    for (int32_t i = 0; i < w->sprite_hiwater; ++i) {
        const bn_sprite *sp = &w->sprites[i];
        if (sp->statnum == BN_STAT_FREE || !sector_on_lvl(ui, sp->sectnum)) continue;
        int64_t x, y;
        w2s(ui, sp->x, sp->y, &x, &y);
        bn_sw8_line(f, x - 2, y, x + 2, y, C_MSPRITE);
        bn_sw8_line(f, x, y - 2, x, y + 2, C_MSPRITE);
    }
    if (w->start.sector >= 0 && sector_on_lvl(ui, w->start.sector)) {
        int64_t x, y;
        w2s(ui, w->start.x, w->start.y, &x, &y);
        const int64_t dx = ((int64_t)bn_cos(w->start.ang) * 10) >> 30, dy = ((int64_t)bn_sin(w->start.ang) * 10) >> 30;
        bn_sw8_line(f, x, y, x + dx, y + dy * 5 / 6, C_MSTART);
        bn_sw8_fill_rect(f, (int32_t)x - 1, (int32_t)y - 1, 3, 3, C_MSTART);
    }
}

/* Порталы M8: стены-порталы — розовые, у стены под курсором — связь с парной; плоскости — подписи. */
static void draw_portals(bn_edui *ui, bn_frame8 *f)
{
    const bn_world *w = ui->w;
    if (w->numportals <= 0) return;
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const int32_t p = w->walls[i].portal;
        if (p >= 0 && p < w->numportals && wall_on_lvl(ui, i)) wall_line(ui, f, i, C_WPORTAL);
    }
    for (int32_t s = 0; s < w->numsectors; ++s) {
        const bn_sector *sec = &w->sectors[s];
        const int32_t pf = sec->floor.portal, pc = sec->ceiling.portal;
        if ((pf < 0 && pc < 0) || !sector_on_lvl(ui, s) || sec->wallnum <= 0) continue;
        int64_t ax = 0, ay = 0;
        int32_t n = 0, i = sec->wallptr;
        do { ax += w->walls[i].x; ay += w->walls[i].y; ++n; i = w->walls[i].point2; } while (i != sec->wallptr && n < 4096);
        int64_t sx, sy;
        w2s(ui, ax / n, ay / n, &sx, &sy);
        const int water = (pf >= 0 && pf < w->numportals && (w->portals[pf].flags & BN_PORTAL_WATER)) ||
                          (pc >= 0 && pc < w->numportals && (w->portals[pc].flags & BN_PORTAL_WATER));
        const char *lbl = water ? (pf >= 0 ? "WATER" : "SURFACE") : pf >= 0 && pc >= 0 ? "UP+DOWN" : pc >= 0 ? "UP" : "DOWN";
        text(f, (int32_t)sx - 3 * (int32_t)strlen(lbl), (int32_t)sy - 3, water ? C_WATER : C_TROR, lbl);
    }
    if (ui->hover == HK_WALL && ui->hover_index >= 0) {
        const int32_t p = w->walls[ui->hover_index].portal;
        if (p >= 0 && p < w->numportals && w->portals[p].dst_wall >= 0 && w->portals[p].dst_wall < w->numwalls) {
            int64_t x0, y0, x1, y1;
            wall_mid(ui, ui->hover_index, &x0, &y0);
            wall_mid(ui, w->portals[p].dst_wall, &x1, &y1);
            dashed(f, x0, y0, x1, y1, C_WLINK);
            wall_line(ui, f, w->portals[p].dst_wall, C_ACCENT);
        }
    }
}

static void draw_panel(bn_edui *ui, bn_frame8 *f)
{
    const int32_t nf = bn_edit_field_count(ui->pkind);
    const int32_t x = f->width - 190, y = 8, h = 16 + nf * 9;
    bn_sw8_fill_rect(f, x - 4, y - 4, 186, h + 8, C_PANEL);
    static const char *const kinds[BN_EK_COUNT] = { "SECTOR", "WALL", "SPRITE", "START" };
    char line[64];
    snprintf(line, sizeof line, "%s %d  (UP/DOWN, number, ENTER)", kinds[ui->pkind], (int)ui->pindex);
    text(f, x, y, C_ACCENT, line);
    for (int32_t k = 0; k < nf; ++k) {
        int32_t v = 0;
        bn_edit_get(ui->w, ui->pkind, ui->pindex, k, &v);
        if (k == ui->pfield) snprintf(line, sizeof line, "> %-13s %d  [%s_]", bn_edit_field_name(ui->pkind, k), (int)v, ui->ptext);
        else snprintf(line, sizeof line, "  %-13s %d", bn_edit_field_name(ui->pkind, k), (int)v);
        text(f, x, y + 12 + k * 9, k == ui->pfield ? C_TEXT : C_DIM, line);
    }
}

static void rect(bn_frame8 *f, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c)
{
    bn_sw8_line(f, x, y, x + w - 1, y, c);
    bn_sw8_line(f, x, y + h - 1, x + w - 1, y + h - 1, c);
    bn_sw8_line(f, x, y, x, y + h - 1, c);
    bn_sw8_line(f, x + w - 1, y, x + w - 1, y + h - 1, c);
}

/* Миниатюра тайла в квадрате size×size: «ближайший пиксель», пропорции сохраняются, прозрачное — шашка. */
static void draw_thumb(bn_frame8 *f, const bn_tile *t, int32_t x0, int32_t y0, int32_t size)
{
    const int32_t tw = 1 << t->wlog, th = 1 << t->hlog, m = tw > th ? tw : th;
    int32_t dw = (int32_t)((int64_t)tw * size / m), dh = (int32_t)((int64_t)th * size / m);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    const int32_t ox = x0 + (size - dw) / 2, oy = y0 + (size - dh) / 2;
    for (int32_t dy = 0; dy < dh; ++dy) {
        const int32_t py = oy + dy;
        if (py < 0 || py >= f->height) continue;
        const int32_t v = (int32_t)((int64_t)dy * m / size);
        for (int32_t dx = 0; dx < dw; ++dx) {
            const int32_t px = ox + dx;
            if (px < 0 || px >= f->width) continue;
            const int32_t u = (int32_t)((int64_t)dx * m / size);
            const uint8_t c = t->data[((uint32_t)u << t->hlog) | (uint32_t)v];
            f->pixels[(size_t)py * (size_t)f->pitch + (size_t)px] = c != 255 ? c : (((dx >> 2) ^ (dy >> 2)) & 1) ? C_GRID : C_PANEL;
        }
    }
}

static void draw_browser(bn_edui *ui, bn_frame8 *f)
{
    blayout L;
    browse_layout(ui, &L);
    memset(f->pixels, C_BG, (size_t)f->pitch * (size_t)f->height);
    char line[160];
    for (int32_t r = 0; r < L.rows; ++r)
        for (int32_t c = 0; c < L.cols; ++c) {
            const int32_t k = (ui->bscroll + r) * L.cols + c;
            if (k >= ui->bcount) break;
            const int32_t x = L.left + c * L.cell + 4, y = L.top + r * L.rowh;
            draw_thumb(f, &ui->tiles->tiles[ui->blist[k]], x, y, L.thumb);
            if (k == ui->bsel) { rect(f, x - 3, y - 3, L.thumb + 6, L.thumb + 6, C_ACCENT); rect(f, x - 2, y - 2, L.thumb + 4, L.thumb + 4, C_ACCENT); }
            else if (k == ui->bhover) rect(f, x - 2, y - 2, L.thumb + 4, L.thumb + 4, C_TEXT);
            snprintf(line, sizeof line, "%d", (int)ui->blist[k]);
            text(f, x, y + L.thumb + 3, k == ui->bsel ? C_TEXT : C_DIM, line);
        }
    static const char *const kinds[BN_EK_COUNT] = { "SECTOR", "WALL", "SPRITE", "START" };
    char target[48] = "BRUSH ONLY";
    if (ui->bkind >= 0 && ui->bkind < BN_EK_COUNT) {
        const char *part = ui->bfield == BN_EF_S_CEILPIC && ui->bkind == BN_EK_SECTOR ? " CEILING"
                         : ui->bfield == BN_EF_S_FLOORPIC && ui->bkind == BN_EK_SECTOR ? " FLOOR"
                         : ui->bfield == BN_EF_W_OVERPIC && ui->bkind == BN_EK_WALL ? " MASK" : "";
        snprintf(target, sizeof target, "FOR %s %d%s", kinds[ui->bkind], (int)ui->bindex, part);
    }
    const bn_tile *t = ui->bsel >= 0 && ui->bsel < ui->bcount ? &ui->tiles->tiles[ui->blist[ui->bsel]] : NULL;
    snprintf(line, sizeof line, "TILES %d/%d   TILE %d  %dX%d%s%s   %s%s%s", (int)(ui->bsel + 1), (int)ui->bcount,
             t ? (int)ui->blist[ui->bsel] : -1, t ? 1 << t->wlog : 0, t ? 1 << t->hlog : 0,
             t && (t->flags & BN_TILE_ROT5) ? "  8 DIR" : t && (t->flags & BN_TILE_ROT8) ? "  8 DIR" : "",
             t && (t->flags & BN_TILE_MASKED) ? "  MASKED" : "", target, ui->bnum[0] ? "   NUMBER " : "", ui->bnum);
    text(f, 6, 6, C_ACCENT, line);
    bn_sw8_fill_rect(f, 0, f->height - 22, f->width, 22, C_PANEL);
    text(f, 6, f->height - 19, C_TEXT, "ARROWS PGUP PGDN WHEEL  0-9 NUMBER  ENTER/CLICK PUT AND TAKE INTO BRUSH  V/ESC CLOSE");
}

static void draw_help(bn_edui *ui, bn_frame8 *f)
{
    if (ui->help_ru) { bn_edhelp_ru_draw(f, ui->mode != BN_UI_MODE_2D, 1); return; }
    static const char *const k2d[] = {
        "2D MODE", "SPACE  add corner / close on first / split from corner to corner",
        "BACKSPACE ESC  undo corner / cancel", "drag corner or sprite with the left button",
        "INSERT  corner on wall    DELETE  corner, sprite    CTRL+DELETE  sector",
        "J  join two sectors       S  sprite    P  player start", "TAB/E  properties   SHIFT+TAB  sector   SHIFT+P  start   G  grid",
        "+ - wheel  zoom   arrows  pan   HOME  fit", "ENTER  3D mode   F9  play   CTRL+Z/Y  undo/redo",
        "V  tiles for the wall/sprite/floor under the cursor (SHIFT: ceiling, mask)",
        "PGUP PGDN  one floor (others dim; rooms above rooms)   L  all floors",
        "K K  wall portal: two solid walls of equal length (CTRL - window)   SHIFT+K  remove",
        "X  new floor above, open to this room (SHIFT+X below)",
        "H  slope axis: the wall under the cursor   T  floor ramp   SHIFT+T  stairs (CTRL: low steps)",
        "U  open to the floor above: the sector becomes two floors high (stairwell, ramp)",
        "drag a wall or a sector (inside it) with the left button   CTRL+C/V  copy/paste a sector",
        "CTRL+S  save   CTRL+E  export BNMAP   CTRL+Q  quit", NULL
    };
    static const char *const k3d[] = {
        "3D MODE", "W S A D / arrows  fly   E Q  up/down   SHIFT  fast", "PGUP PGDN  floor/ceiling height (CTRL fine)",
        "+ -  shade   , .  tile   [ ]  pan (SHIFT vertical)   ; '  repeat", "F flip   B block   M masked   P parallax sky   R sprite type",
        "/  align textures along the walls   CTRL+C/V  copy/paste look",
        "V  tiles for the surface under the crosshair (SHIFT: mask)   LEFT CLICK  paint with the brush",
        "G  take the tile under the crosshair into the brush",
        "K K  portal: wall + wall, or floor + ceiling (CTRL: window / water)   SHIFT+K  remove the portal",
        "X  new floor above the ceiling (below the floor) under the crosshair, open to this room",
        "H  slope axis (the wall, or the wall nearest the crosshair)   HOME END  tilt (CTRL fine, SHIFT flat)",
        "T  ramp to the neighbours   SHIFT+T  stairs (CTRL: low steps)   U  open to the floor above",
        "TAB  properties   ENTER  2D mode", NULL
    };
    const char *const *k = ui->mode == BN_UI_MODE_2D ? k2d : k3d;
    int32_t n = 0;
    while (k[n]) ++n;
    bn_sw8_fill_rect(f, 6, 6, f->width - 12, 12 + n * 10, C_PANEL);
    for (int32_t i = 0; i < n; ++i) text(f, 12, 12 + i * 10, i ? C_TEXT : C_ACCENT, k[i]);
}

void bn_edui_draw(bn_edui *ui, bn_frame8 *f, bn_sw8_renderer *r, const bn_paldata *pd)
{
    (void)pd;
    bn_world *w = ui->w;
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    char line[160];
    if (ui->mode == BN_UI_MODE_3D && r && ui->cam.sector >= 0 && ui->cam.sector < w->numsectors) {
        update_aim(ui);
        bn_sw8_render_view(r, f, w, &ui->cam, NULL, NULL);
        const int32_t cx = f->width / 2, cy = f->height / 2;
        bn_sw8_line(f, cx - 6, cy, cx + 6, cy, C_TEXT);
        bn_sw8_line(f, cx, cy - 6, cx, cy + 6, C_TEXT);
        int32_t v = 0;
        switch (ui->aim) {
        case AK_WALL:
            snprintf(line, sizeof line, "WALL %d  tile %d shade %d rep %d,%d pan %d,%d tags %d,%d", (int)ui->aim_index,
                     (int)w->walls[ui->aim_index].picnum, (int)w->walls[ui->aim_index].shade, (int)w->walls[ui->aim_index].xrepeat,
                     (int)w->walls[ui->aim_index].yrepeat, (int)(w->walls[ui->aim_index].xpan >> 8), (int)(w->walls[ui->aim_index].ypan >> 8),
                     (int)w->walls[ui->aim_index].lotag, (int)w->walls[ui->aim_index].hitag);
            break;
        case AK_PLANE: {
            const int ceil = ui->aim_plane == BN_PLANE_CEIL;
            const bn_plane *p = ceil ? &w->sectors[ui->aim_index].ceiling : &w->sectors[ui->aim_index].floor;
            snprintf(line, sizeof line, "SECTOR %d %s  z %d tile %d shade %d  tags %d,%d", (int)ui->aim_index, ceil ? "CEILING" : "FLOOR",
                     (int)p->z, (int)p->picnum, (int)p->shade, (int)w->sectors[ui->aim_index].lotag, (int)w->sectors[ui->aim_index].hitag);
            break;
        }
        case AK_SPRITE:
            bn_edit_get(w, BN_EK_SPRITE, ui->aim_index, BN_EF_P_ANG, &v);
            snprintf(line, sizeof line, "SPRITE %d  tile %d shade %d ang %d tags %d,%d", (int)ui->aim_index, (int)w->sprites[ui->aim_index].picnum,
                     (int)w->sprites[ui->aim_index].shade, (int)v, (int)w->sprites[ui->aim_index].lotag, (int)w->sprites[ui->aim_index].hitag);
            break;
        default: snprintf(line, sizeof line, "-"); break;
        }
        {                                                       /* M12.3: портал под прицелом */
            int32_t pp = -1;
            if (ui->aim == AK_WALL) pp = w->walls[ui->aim_index].portal;
            else if (ui->aim == AK_PLANE) pp = ui->aim_plane == BN_PLANE_CEIL ? w->sectors[ui->aim_index].ceiling.portal
                                                                               : w->sectors[ui->aim_index].floor.portal;
            if (pp >= 0 && pp < w->numportals) {
                const size_t n = strlen(line);
                if (ui->aim == AK_WALL) snprintf(line + n, sizeof line - n, "  PORTAL TO WALL %d", (int)w->portals[pp].dst_wall);
                else snprintf(line + n, sizeof line - n, "  %s TO SECTOR %d", (w->portals[pp].flags & BN_PORTAL_WATER) ? "WATER" : "PORTAL",
                              (int)w->portals[pp].dst_sector);
            }
        }
        if (ui->brush >= 0) {                                   /* M12: кисть */
            const size_t n = strlen(line);
            snprintf(line + n, sizeof line - n, "   BRUSH %d", (int)ui->brush);
        }
        if (ui->link_kind) {
            const size_t n = strlen(line);
            snprintf(line + n, sizeof line - n, "   K: %s %d", ui->link_kind == LK_WALL ? "WALL" : ui->link_kind == LK_FLOOR ? "FLOOR" : "CEILING",
                     (int)ui->link_index);
        }
        bn_sw8_fill_rect(f, 0, f->height - 22, f->width, 22, C_PANEL);
        text(f, 6, f->height - 19, C_TEXT, line);
    } else {
        memset(f->pixels, C_BG, (size_t)f->pitch * (size_t)f->height);
        draw_grid(ui, f);
        ui->view.highlight_sector = ui->hover_sector;
        if (ui->lvl_on) draw_map_level(ui, f);
        else bn_sw8_map2d(f, w, &ui->view);
        draw_portals(ui, f);
        if (ui->join_first >= 0 && ui->join_first < w->numsectors)
            for (int32_t i = w->sectors[ui->join_first].wallptr; i < w->sectors[ui->join_first].wallptr + w->sectors[ui->join_first].wallnum; ++i)
                wall_line(ui, f, i, C_JOIN);
        if (ui->hover == HK_WALL) wall_line(ui, f, ui->hover_index, C_ACCENT);
        int64_t sx, sy;
        if (ui->hover == HK_VERTEX) {
            w2s(ui, ui->hvx, ui->hvy, &sx, &sy);
            bn_sw8_fill_rect(f, (int32_t)sx - 3, (int32_t)sy - 3, 7, 7, C_ACCENT);
        }
        if (ui->hover == HK_SPRITE) {
            w2s(ui, w->sprites[ui->hover_index].x, w->sprites[ui->hover_index].y, &sx, &sy);
            bn_sw8_line(f, sx - 5, sy - 5, sx + 5, sy - 5, C_ACCENT); bn_sw8_line(f, sx - 5, sy + 5, sx + 5, sy + 5, C_ACCENT);
            bn_sw8_line(f, sx - 5, sy - 5, sx - 5, sy + 5, C_ACCENT); bn_sw8_line(f, sx + 5, sy - 5, sx + 5, sy + 5, C_ACCENT);
        }
        if ((ui->drag == 3 || ui->drag == 4) && (ui->cx != ui->dragx || ui->cy != ui->dragy)) {   /* M12.4: куда переедет */
            const int64_t ddx = (int64_t)ui->cx - ui->dragx, ddy = (int64_t)ui->cy - ui->dragy;
            int32_t first = ui->drag_index, last = ui->drag_index + 1;
            if (ui->drag == 4 && ui->drag_index < w->numsectors) { first = w->sectors[ui->drag_index].wallptr; last = first + w->sectors[ui->drag_index].wallnum; }
            for (int32_t i = first; i < last && i < w->numwalls; ++i) {
                const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
                int64_t ax, ay, bx, by;
                w2s(ui, a->x + ddx, a->y + ddy, &ax, &ay);
                w2s(ui, b->x + ddx, b->y + ddy, &bx, &by);
                bn_sw8_line(f, ax, ay, bx, by, C_DRAW);
            }
        }
        for (int32_t i = 0; i < ui->ndraw; ++i) {
            int64_t ax, ay, bx, by;
            w2s(ui, ui->draw[i].x, ui->draw[i].y, &ax, &ay);
            if (i + 1 < ui->ndraw) w2s(ui, ui->draw[i + 1].x, ui->draw[i + 1].y, &bx, &by);
            else w2s(ui, ui->cx, ui->cy, &bx, &by);
            bn_sw8_line(f, ax, ay, bx, by, C_DRAW);
            bn_sw8_fill_rect(f, (int32_t)ax - 2, (int32_t)ay - 2, 5, 5, C_DRAW);
        }
        w2s(ui, ui->cx, ui->cy, &sx, &sy);
        bn_sw8_line(f, sx - 6, sy, sx + 6, sy, C_TEXT);
        bn_sw8_line(f, sx, sy - 6, sx, sy + 6, C_TEXT);
        static const char *const hk[] = { "", "corner", "wall", "sprite", "sector" };
        char hov[32] = "";
        if (ui->hover != HK_NONE && ui->hover != HK_SECTOR) snprintf(hov, sizeof hov, "%s %d  ", hk[ui->hover], (int)ui->hover_index);
        snprintf(line, sizeof line, "2D  x %d y %d  grid %d  %ssector %d   map: %d sectors %d walls %d sprites  undo %d",
                 (int)ui->cx, (int)ui->cy, (int)ui->grid, hov, (int)ui->hover_sector,
                 (int)w->numsectors, (int)w->numwalls, (int)w->sprites_used, (int)bn_edit_undo_count(ui->ed));
        if (ui->lvl_on || (ui->hover == HK_WALL && w->walls[ui->hover_index].portal >= 0)) {   /* M12: этаж, портал */
            char extra[96] = "";
            if (ui->hover == HK_WALL && w->walls[ui->hover_index].portal >= 0 && w->walls[ui->hover_index].portal < w->numportals) {
                const bn_portal *pr = &w->portals[w->walls[ui->hover_index].portal];
                snprintf(extra, sizeof extra, "PORTAL TO WALL %d SECTOR %d  ROT %d  DZ %d", (int)pr->dst_wall, (int)pr->dst_sector,
                         (int)(((uint32_t)pr->rot >> 30) * 90), (int)pr->dz);
            }
            snprintf(line, sizeof line, "2D  x %d y %d  %s  sector %d  %s", (int)ui->cx, (int)ui->cy,
                     ui->lvl_on ? "" : "ALL FLOORS", (int)ui->hover_sector, extra);
            if (ui->lvl_on) {
                char lv[24];
                snprintf(lv, sizeof lv, "FLOOR Z %d", (int)ui->lvl_z);
                snprintf(line, sizeof line, "2D  x %d y %d  %s  sector %d  %s", (int)ui->cx, (int)ui->cy, lv, (int)ui->hover_sector, extra);
            }
        }
        bn_sw8_fill_rect(f, 0, f->height - 22, f->width, 22, C_PANEL);
        text(f, 6, f->height - 19, C_TEXT, line);
    }
    text(f, 6, f->height - 9, ui->msg[0] == '!' ? C_ACCENT : C_DIM, ui->msg);
    if (ui->panel) draw_panel(ui, f);
    if (ui->browse && ui->tiles) draw_browser(ui, f);
    if (ui->help) draw_help(ui, f);
}
