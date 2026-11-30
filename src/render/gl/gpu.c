/*
 * gpu.c — GPU-бэкенд «Millennium», режим палитры (M9.2, ADR-0010), см. bn_gpu.h.
 *
 * Данные:
 *   - атлас тайлов R8 (столбец тайла — X атласа) и таблица тайлов (x, y, wlog, hlog);
 *   - palookup R8 256 × (32·перекрасок) — те же таблицы, что у SW8;
 *   - сетка карты из bn_mapmesh: вершины полов и потолков (точка стены × 2 плоскости), части
 *     стен (4 вершины: начало и конец, верх и низ); перестраиваются, только когда изменилось XY;
 *   - таблицы плоскостей (8 texel) и частей стен (4 texel) RGBA32F — каждый кадр: свет,
 *     высоты дверей и лифтов, панорамирование меняются по тикам.
 * Кадр: свой кадровый буфер (R8 + глубина и стенсил) размером с кадр SW8, два вызова
 * отрисовки (плоскости, стены), чтение индексов обратно в bn_frame8.
 */
#include "bn_gpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render/bn_gl.h"
#include "render/mesh/bn_mesh.h"
#include "core/bn_fixed.h"
#include "core/bn_hash.h"
#include "world/bn_geom.h"

extern const char bn_shader_world_vert[];
extern const char bn_shader_world_frag[];

#define TEXW          4096         /* ширина таблиц данных (texel) */
#define PLANE_TEXELS  8
#define PART_TEXELS   4
#define GPU_NEAR      0.25f        /* как BN_VIS_NEAR у SW8 */
#define GPU_FAR       1048576.0f   /* глубина пишется линейно: f / FAR */

typedef struct { float x, y; int32_t plane; } pvert;
typedef struct { float x, y, ox, oy; int32_t part, corner; } wvert;

struct bn_gpu {
    const bn_tileset *ts;
    const bn_paldata *pd;
    GLuint prog;
    GLint  u_planes, u_parts, u_atlas, u_tiles, u_lookup, u_mode, u_cam, u_dir, u_proj, u_size, u_turns;
    GLuint tex_planes, tex_parts, tex_atlas, tex_tiles, tex_lookup;
    int32_t planes_rows, parts_rows;
    GLuint vao_p, vao_w, vbo_p, vbo_w, ibo_p, ibo_w;
    int32_t np_idx, nw_idx;
    GLuint fbo, tex_color, rb_depth;
    int32_t fw, fh;
    bn_mapmesh mesh;
    int32_t have_mesh;
    uint64_t parts_hash;
    bn_wall_part *parts;          /* части стен текущего кадра */
    int32_t nparts;
    size_t  parts_cap;
    float  *pbuf, *wbuf;          /* таблицы плоскостей и частей */
    size_t  pbuf_cap, wbuf_cap;
    uint8_t *rb;
    size_t   rb_cap;
    int32_t  tiles_dirty;
};

/* ---- шейдеры ---- */

static GLuint compile(GLenum type, const char *body)
{
    const GLchar *src[2] = { BN_GL_SHADER_HEADER, body };
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 2, src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GLsizei n = 0;
        glGetShaderInfoLog(sh, (GLsizei)sizeof log, &n, log);
        fprintf(stderr, "[bn] gpu: shader compile failed (%s):\n%.*s\n", type == GL_VERTEX_SHADER ? "vert" : "frag", (int)n, log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint link_program(void)
{
    GLuint vs = compile(GL_VERTEX_SHADER, bn_shader_world_vert), fs = compile(GL_FRAGMENT_SHADER, bn_shader_world_frag);
    if (!vs || !fs) { if (vs) glDeleteShader(vs); if (fs) glDeleteShader(fs); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GLsizei n = 0;
        glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        fprintf(stderr, "[bn] gpu: program link failed:\n%.*s\n", (int)n, log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static GLuint new_texture(void)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

/* ---- атлас тайлов ---- */

static void upload_tiles(bn_gpu *g)
{
    const bn_tileset *ts = g->ts;
    const int32_t n = ts->count;
    int32_t *order = (int32_t *)malloc((size_t)(n ? n : 1) * sizeof(int32_t));
    float *info = (float *)calloc((size_t)TEXW * 4, sizeof(float));
    if (!order || !info) { free(order); free(info); return; }
    /* полки: тайлы по убыванию высоты, затем по номеру — раскладка одинакова везде */
    int32_t m = 0;
    for (int32_t i = 0; i < n; ++i) if (ts->tiles[i].data) order[m++] = i;
    for (int32_t i = 1; i < m; ++i) {
        const int32_t t = order[i];
        int32_t j = i - 1;
        while (j >= 0 && (ts->tiles[order[j]].hlog < ts->tiles[t].hlog ||
                          (ts->tiles[order[j]].hlog == ts->tiles[t].hlog && order[j] > t))) { order[j + 1] = order[j]; --j; }
        order[j + 1] = t;
    }
    int32_t aw = 2048, ah = 0;
    for (int pass = 0; pass < 2; ++pass) {
        int32_t x = 0, y = 0, shelf = 0;
        for (int32_t k = 0; k < m; ++k) {
            const bn_tile *t = &ts->tiles[order[k]];
            const int32_t tw = 1 << t->wlog, th = 1 << t->hlog;
            if (x + tw > aw) { x = 0; y += shelf; shelf = 0; }
            float *e = info + 4 * order[k];
            e[0] = (float)x; e[1] = (float)y; e[2] = (float)t->wlog; e[3] = (float)t->hlog;
            x += tw;
            if (th > shelf) shelf = th;
        }
        ah = y + shelf;
        if (ah <= 4096 || aw == 4096) break;
        aw = 4096;                                    /* не влезло в 2048×4096 — шире */
    }
    if (ah < 1) ah = 1;
    uint8_t *atlas = (uint8_t *)calloc((size_t)aw * (size_t)ah, 1);
    if (atlas) {
        for (int32_t k = 0; k < m; ++k) {
            const bn_tile *t = &ts->tiles[order[k]];
            const float *e = info + 4 * order[k];
            const int32_t x0 = (int32_t)e[0], y0 = (int32_t)e[1], tw = 1 << t->wlog, th = 1 << t->hlog;
            for (int32_t u = 0; u < tw; ++u)
                for (int32_t v = 0; v < th; ++v) atlas[(size_t)(y0 + v) * (size_t)aw + (size_t)(x0 + u)] = t->data[((size_t)u << t->hlog) + (size_t)v];
        }
        glBindTexture(GL_TEXTURE_2D, g->tex_atlas);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, aw, ah, 0, GL_RED, GL_UNSIGNED_BYTE, atlas);
    }
    glBindTexture(GL_TEXTURE_2D, g->tex_tiles);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, TEXW, 1, 0, GL_RGBA, GL_FLOAT, info);
    free(atlas);
    free(info);
    free(order);
    g->tiles_dirty = 0;
}

static void upload_lookup(bn_gpu *g)
{
    const int32_t rows = 32 * (g->pd->nremaps > 0 ? g->pd->nremaps : 1);
    glBindTexture(GL_TEXTURE_2D, g->tex_lookup);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, rows, 0, GL_RED, GL_UNSIGNED_BYTE, &g->pd->lookup[0][0][0]);
}

bn_gpu *bn_gpu_create(const bn_tileset *ts, const bn_paldata *pd)
{
    bn_gpu *g = (bn_gpu *)calloc(1, sizeof *g);
    if (!g) return NULL;
    g->ts = ts;
    g->pd = pd;
    g->prog = link_program();
    if (!g->prog) { free(g); return NULL; }
    g->u_planes = glGetUniformLocation(g->prog, "u_planes");
    g->u_parts = glGetUniformLocation(g->prog, "u_parts");
    g->u_atlas = glGetUniformLocation(g->prog, "u_atlas");
    g->u_tiles = glGetUniformLocation(g->prog, "u_tiles");
    g->u_lookup = glGetUniformLocation(g->prog, "u_lookup");
    g->u_mode = glGetUniformLocation(g->prog, "u_mode");
    g->u_cam = glGetUniformLocation(g->prog, "u_cam");
    g->u_dir = glGetUniformLocation(g->prog, "u_dir");
    g->u_proj = glGetUniformLocation(g->prog, "u_proj");
    g->u_size = glGetUniformLocation(g->prog, "u_size");
    g->u_turns = glGetUniformLocation(g->prog, "u_cam_turns");
    g->tex_planes = new_texture();
    g->tex_parts = new_texture();
    g->tex_atlas = new_texture();
    g->tex_tiles = new_texture();
    g->tex_lookup = new_texture();
    upload_tiles(g);
    upload_lookup(g);
    glGenVertexArrays(1, &g->vao_p);
    glGenVertexArrays(1, &g->vao_w);
    glGenBuffers(1, &g->vbo_p);
    glGenBuffers(1, &g->vbo_w);
    glGenBuffers(1, &g->ibo_p);
    glGenBuffers(1, &g->ibo_w);
    glBindVertexArray(g->vao_p);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo_p);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo_p);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(pvert), (const void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribIPointer(1, 1, GL_INT, (GLsizei)sizeof(pvert), (const void *)offsetof(pvert, plane));
    /* WebGL2: отключённый целочисленный атрибут шейдера — INVALID_OPERATION при отрисовке.
     * Атрибуты стен (2, 3) в режиме плоскостей не читаются — указывают на те же данные. */
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(pvert), (const void *)0);
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(3, 1, GL_INT, (GLsizei)sizeof(pvert), (const void *)offsetof(pvert, plane));
    glBindVertexArray(g->vao_w);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo_w);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo_w);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(wvert), (const void *)0);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(wvert), (const void *)offsetof(wvert, ox));
    glEnableVertexAttribArray(1);
    glVertexAttribIPointer(1, 1, GL_INT, (GLsizei)sizeof(wvert), (const void *)offsetof(wvert, part));
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(3, 1, GL_INT, (GLsizei)sizeof(wvert), (const void *)offsetof(wvert, corner));
    glBindVertexArray(0);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) fprintf(stderr, "[bn] gpu: GL error after init: 0x%04x\n", (unsigned)err);
    return g;
}

void bn_gpu_destroy(bn_gpu *g)
{
    if (!g) return;
    GLuint tex[6] = { g->tex_planes, g->tex_parts, g->tex_atlas, g->tex_tiles, g->tex_lookup, g->tex_color };
    glDeleteTextures(6, tex);
    GLuint buf[4] = { g->vbo_p, g->vbo_w, g->ibo_p, g->ibo_w };
    glDeleteBuffers(4, buf);
    GLuint vao[2] = { g->vao_p, g->vao_w };
    glDeleteVertexArrays(2, vao);
    if (g->fbo) glDeleteFramebuffers(1, &g->fbo);
    if (g->rb_depth) glDeleteRenderbuffers(1, &g->rb_depth);
    glDeleteProgram(g->prog);
    bn_mapmesh_free(&g->mesh);
    free(g->parts); free(g->pbuf); free(g->wbuf); free(g->rb);
    free(g);
}

void bn_gpu_tiles_changed(bn_gpu *g) { if (g) g->tiles_dirty = 1; }

/* ---- сетка ---- */

/* Рост буферов: новый размер — степень двойки не меньше need. */
static size_t grow_size(size_t cap, size_t need)
{
    size_t c = cap ? cap : 1024;
    while (c < need) c *= 2;
    return c;
}

static int grow_f(float **p, size_t *cap, size_t need)
{
    if (need <= *cap) return 0;
    const size_t c = grow_size(*cap, need);
    float *q = (float *)realloc(*p, c * sizeof(float));
    if (!q) return -1;
    *p = q;
    *cap = c;
    return 0;
}

static int grow_u8(uint8_t **p, size_t *cap, size_t need)
{
    if (need <= *cap) return 0;
    const size_t c = grow_size(*cap, need);
    uint8_t *q = (uint8_t *)realloc(*p, c);
    if (!q) return -1;
    *p = q;
    *cap = c;
    return 0;
}

static int grow_parts(bn_wall_part **p, size_t *cap, size_t need)
{
    if (need <= *cap) return 0;
    const size_t c = grow_size(*cap, need);
    bn_wall_part *q = (bn_wall_part *)realloc(*p, c * sizeof(bn_wall_part));
    if (!q) return -1;
    *p = q;
    *cap = c;
    return 0;
}

/* Вершины и индексы полов и потолков: вершина 2i + пол — точка стены i. */
static int upload_planes_mesh(bn_gpu *g, const bn_world *w)
{
    const bn_mapmesh *m = &g->mesh;
    pvert *v = (pvert *)malloc((size_t)(w->numwalls ? w->numwalls : 1) * 2 * sizeof(pvert));
    uint32_t *ix = (uint32_t *)malloc((size_t)(m->ntri_total ? m->ntri_total : 1) * 6 * sizeof(uint32_t));
    if (!v || !ix) { free(v); free(ix); return -1; }
    for (int32_t s = 0; s < w->numsectors; ++s) {
        const bn_sector *sec = &w->sectors[s];
        for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i)
            for (int fl = 0; fl < 2; ++fl) {
                pvert *p = &v[2 * i + fl];
                p->x = (float)w->walls[i].x;
                p->y = (float)w->walls[i].y;
                p->plane = 2 * s + fl;
            }
    }
    int32_t n = 0;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        const int32_t *t = m->tri + 3 * (size_t)m->sec_tri0[s];
        for (int32_t k = 0; k < 3 * m->sec_ntri[s]; k += 3)
            for (int fl = 0; fl < 2; ++fl) {
                ix[n++] = (uint32_t)(2 * t[k] + fl);
                ix[n++] = (uint32_t)(2 * t[k + 1] + fl);
                ix[n++] = (uint32_t)(2 * t[k + 2] + fl);
            }
    }
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo_p);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)w->numwalls * 2 * sizeof(pvert)), v, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo_p);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * sizeof(uint32_t)), ix, GL_DYNAMIC_DRAW);
    g->np_idx = n;
    free(v);
    free(ix);
    return 0;
}

/* Части стен: 4 вершины (0 — начало верх, 1 — конец верх, 2 — начало низ, 3 — конец низ). */
static int upload_walls_mesh(bn_gpu *g, const bn_world *w)
{
    const int32_t np = g->nparts;
    wvert *v = (wvert *)malloc((size_t)(np ? np : 1) * 4 * sizeof(wvert));
    uint32_t *ix = (uint32_t *)malloc((size_t)(np ? np : 1) * 6 * sizeof(uint32_t));
    if (!v || !ix) { free(v); free(ix); return -1; }
    for (int32_t k = 0; k < np; ++k) {
        const bn_wall *a = &w->walls[g->parts[k].wall], *b = &w->walls[a->point2];
        for (int c = 0; c < 4; ++c) {
            wvert *p = &v[4 * k + c];
            const bn_wall *own = (c & 1) ? b : a, *oth = (c & 1) ? a : b;
            p->x = (float)own->x; p->y = (float)own->y;
            p->ox = (float)oth->x; p->oy = (float)oth->y;
            p->part = k;
            p->corner = c;
        }
        uint32_t *q = ix + 6 * k, b0 = (uint32_t)(4 * k);
        q[0] = b0; q[1] = b0 + 1; q[2] = b0 + 2;
        q[3] = b0 + 2; q[4] = b0 + 1; q[5] = b0 + 3;
    }
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo_w);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)np * 4 * sizeof(wvert)), v, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo_w);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)np * 6 * sizeof(uint32_t)), ix, GL_DYNAMIC_DRAW);
    g->nw_idx = 6 * np;
    free(v);
    free(ix);
    return 0;
}

/* Части стен этого кадра; изменились (редактор, другая карта) — перезалить. */
static int update_parts(bn_gpu *g, const bn_world *w, int force)
{
    if (grow_parts(&g->parts, &g->parts_cap, (size_t)w->numwalls * 3 + 1)) return -1;
    g->nparts = 0;
    uint64_t h = bn_hash_u64(BN_HASH_INIT, (uint64_t)(uint32_t)w->numwalls);
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const int32_t n = bn_wall_parts(w, i, g->parts + g->nparts);
        for (int32_t k = 0; k < n; ++k) {
            const bn_wall_part *p = &g->parts[g->nparts + k];
            h = bn_hash_u64(h, ((uint64_t)(uint32_t)p->wall << 8) ^ ((uint64_t)p->kind << 1) ^ p->sky);
            h = bn_hash_u64(h, ((uint64_t)(uint32_t)p->top << 32) ^ (uint32_t)p->bot);
        }
        g->nparts += n;
    }
    if (force || h != g->parts_hash) {
        g->parts_hash = h;
        return upload_walls_mesh(g, w);
    }
    return 0;
}

/* ---- таблицы ---- */

static int32_t vis_factor(uint8_t visibility)
{
    int32_t v = visibility;
    if (v >= 240) v -= 256;
    return v + 16;
}

static void upload_table(GLuint tex, int32_t *rows_alloc, const float *data, int32_t texels)
{
    const int32_t rows = (texels + TEXW - 1) / TEXW > 0 ? (texels + TEXW - 1) / TEXW : 1;
    glBindTexture(GL_TEXTURE_2D, tex);
    if (rows > *rows_alloc) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, TEXW, rows, 0, GL_RGBA, GL_FLOAT, NULL);
        *rows_alloc = rows;
    }
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TEXW, rows, GL_RGBA, GL_FLOAT, data);
}

static int32_t pic_index(const bn_gpu *g, int32_t picnum) { return (int32_t)((uint32_t)picnum % (uint32_t)g->ts->count); }
static int32_t pal_index(const bn_gpu *g, int32_t pal) { return (int32_t)((uint32_t)pal % (uint32_t)(g->pd->nremaps > 0 ? g->pd->nremaps : 1)); }

static int fill_planes(bn_gpu *g, const bn_world *w)
{
    const int32_t texels = 2 * w->numsectors * PLANE_TEXELS;
    const size_t need = (size_t)((texels + TEXW - 1) / TEXW + 1) * TEXW * 4;
    if (grow_f(&g->pbuf, &g->pbuf_cap, need)) return -1;
    memset(g->pbuf, 0, need * sizeof(float));
    for (int32_t s = 0; s < w->numsectors; ++s) {
        const bn_sector *sec = &w->sectors[s];
        const bn_wall *w0 = &w->walls[sec->wallptr], *w1 = &w->walls[w0->point2];
        const float ex = (float)((int64_t)w1->x - w0->x), ey = (float)((int64_t)w1->y - w0->y);
        const float len = (float)bn_isqrt64((uint64_t)((int64_t)(w1->x - w0->x) * (w1->x - w0->x) + (int64_t)(w1->y - w0->y) * (w1->y - w0->y)));
        for (int fl = 0; fl < 2; ++fl) {
            const bn_plane *pl = fl ? &sec->floor : &sec->ceiling;
            bn_plane_eq e;
            bn_plane_eq_of(w, s, fl, &e);
            float *t = g->pbuf + (size_t)(2 * s + fl) * PLANE_TEXELS * 4;
            t[0] = (float)e.a_q16 / 65536.0f; t[1] = (float)e.b_q16 / 65536.0f; t[2] = (float)e.z0;
            t[4] = (float)e.x0; t[5] = (float)e.y0;
            t[8] = (float)pic_index(g, pl->picnum); t[9] = (float)pl->shade; t[10] = (float)pal_index(g, pl->pal); t[11] = (float)pl->stat;
            t[12] = (float)pl->xpan; t[13] = (float)pl->ypan; t[14] = (float)vis_factor(sec->visibility);
            t[15] = pl->portal >= 0 && pl->portal < w->numportals ? 1.0f : 0.0f;   /* окно TROR — M9.4 */
            if (len > 0.0f) { t[16] = ex / len; t[17] = ey / len; }
            t[18] = 1.0f;
            if ((pl->stat & BN_PLANE_SLOPED) && pl->heinum != 0) {
                const int64_t hn = pl->heinum;
                t[18] = (float)bn_isqrt64((uint64_t)(4096 * 4096 + hn * hn)) / 4096.0f;
            }
        }
    }
    upload_table(g->tex_planes, &g->planes_rows, g->pbuf, texels);
    return 0;
}

static int fill_parts(bn_gpu *g, const bn_world *w)
{
    const int32_t texels = g->nparts * PART_TEXELS;
    const size_t need = (size_t)((texels + TEXW - 1) / TEXW + 1) * TEXW * 4;
    if (grow_f(&g->wbuf, &g->wbuf_cap, need)) return -1;
    memset(g->wbuf, 0, need * sizeof(float));
    for (int32_t k = 0; k < g->nparts; ++k) {
        const bn_wall_part *p = &g->parts[k];
        const bn_wall *wl = &w->walls[p->wall];
        const bn_sector *sec = &w->sectors[p->sector];
        const int32_t ns = wl->nextsector;
        const bn_sector *nsec = ns >= 0 && ns < w->numsectors ? &w->sectors[ns] : NULL;
        const int align = (wl->cstat & BN_WALL_ALIGN_BOTTOM) != 0;
        /* как draw_wall в SW8: источник свойств, тайл и высота привязки строки 0 тайла */
        const bn_wall *src = wl;
        int32_t zalign;
        if (p->kind == BN_WP_LOWER) {
            if ((wl->cstat & BN_WALL_BOTTOM_SWAP) && wl->nextwall >= 0) src = &w->walls[wl->nextwall];
            zalign = (src->cstat & BN_WALL_ALIGN_BOTTOM) ? sec->ceiling.z : nsec->floor.z;
        } else if (nsec) {
            zalign = align ? sec->ceiling.z : nsec->ceiling.z;
        } else {
            zalign = align ? sec->floor.z : sec->ceiling.z;
        }
        float *t = g->wbuf + (size_t)k * PART_TEXELS * 4;
        t[0] = (float)p->top; t[1] = (float)p->bot; t[2] = (float)p->sector; t[3] = (float)p->kind;
        t[4] = (float)pic_index(g, p->picnum); t[5] = (float)src->shade; t[6] = (float)pal_index(g, src->pal); t[7] = (float)src->cstat;
        t[8] = (float)wl->xrepeat; t[9] = (float)src->yrepeat; t[10] = (float)src->xpan; t[11] = (float)src->ypan;
        t[12] = (float)zalign; t[13] = (float)vis_factor(sec->visibility);
        t[14] = p->sky ? 1.0f : 0.0f;
        t[15] = (float)(p->kind == BN_WP_LOWER ? 2 * p->sector + 1 : 2 * p->sector);
    }
    upload_table(g->tex_parts, &g->parts_rows, g->wbuf, texels);
    return 0;
}

/* ---- кадр ---- */

static int ensure_fbo(bn_gpu *g, int32_t w, int32_t h)
{
    if (g->fbo && g->fw == w && g->fh == h) return 0;
    if (!g->fbo) glGenFramebuffers(1, &g->fbo);
    if (!g->tex_color) g->tex_color = new_texture();
    if (!g->rb_depth) glGenRenderbuffers(1, &g->rb_depth);
    glBindTexture(GL_TEXTURE_2D, g->tex_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    glBindRenderbuffer(GL_RENDERBUFFER, g->rb_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex_color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g->rb_depth);
    const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "[bn] gpu: framebuffer incomplete: 0x%04x\n", (unsigned)st);
        return -1;
    }
    g->fw = w;
    g->fh = h;
    return 0;
}

int bn_gpu_render_view(bn_gpu *g, bn_frame8 *f, const bn_world *w, const bn_camera *cam, bn_gpu_stats *stats)
{
    bn_gpu_stats st;
    memset(&st, 0, sizeof st);
    if (!g || !f || !w || w->numsectors <= 0) return -1;
    const int32_t W = f->width, H = f->height;
    if (ensure_fbo(g, W, H)) return -1;
    if (g->tiles_dirty) upload_tiles(g);

    /* сетка: перестроить изменённые секторы (сдвиг точек, другая карта) */
    int32_t rebuilt;
    if (!g->have_mesh) {
        if (bn_mapmesh_build(&g->mesh, w)) return -1;
        rebuilt = w->numsectors;
        g->have_mesh = 1;
    } else {
        rebuilt = bn_mapmesh_update(&g->mesh, w);
        if (rebuilt < 0) return -1;
    }
    if (update_parts(g, w, rebuilt > 0)) return -1;
    if (rebuilt > 0 && upload_planes_mesh(g, w)) return -1;
    st.rebuilt = rebuilt;
    if (fill_planes(g, w) || fill_parts(g, w)) return -1;

    bn_view view;
    bn_view_setup(&view, cam, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glViewport(0, 0, W, H);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glUseProgram(g->prog);
    const GLuint tex[5] = { g->tex_planes, g->tex_parts, g->tex_atlas, g->tex_tiles, g->tex_lookup };
    const GLint loc[5] = { g->u_planes, g->u_parts, g->u_atlas, g->u_tiles, g->u_lookup };
    for (int i = 0; i < 5; ++i) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)i);
        glBindTexture(GL_TEXTURE_2D, tex[i]);
        glUniform1i(loc[i], i);
    }
    glUniform3f(g->u_cam, (float)cam->x, (float)cam->y, (float)cam->z);
    glUniform2f(g->u_dir, (float)view.cos_q30 / 1073741824.0f, (float)view.sin_q30 / 1073741824.0f);
    glUniform4f(g->u_proj, (float)view.focal, (float)view.focal_y_q16 / 65536.0f, (float)view.cx, (float)view.horizon);
    glUniform4f(g->u_size, (float)W, (float)H, GPU_NEAR, GPU_FAR);
    glUniform1f(g->u_turns, (float)((double)cam->ang / 4294967296.0));

    glUniform1i(g->u_mode, 0);
    glBindVertexArray(g->vao_p);
    if (g->np_idx > 0) { glDrawElements(GL_TRIANGLES, g->np_idx, GL_UNSIGNED_INT, (const void *)0); st.draws++; st.triangles += g->np_idx / 3; }
    glUniform1i(g->u_mode, 1);
    glBindVertexArray(g->vao_w);
    if (g->nw_idx > 0) { glDrawElements(GL_TRIANGLES, g->nw_idx, GL_UNSIGNED_INT, (const void *)0); st.draws++; st.triangles += g->nw_idx / 3; }
    glBindVertexArray(0);

    /* индексы обратно в кадр (строки GL — снизу вверх) */
    const size_t need = (size_t)W * (size_t)H * 4;
    if (grow_u8(&g->rb, &g->rb_cap, need) == 0) {
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, g->rb);
        for (int32_t y = 0; y < H; ++y) {
            const uint8_t *src = g->rb + (size_t)(H - 1 - y) * (size_t)W * 4;
            uint8_t *dst = f->pixels + (size_t)y * (size_t)f->pitch;
            for (int32_t x = 0; x < W; ++x) dst[x] = src[4 * x];
        }
    }
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    if (stats) *stats = st;
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        fprintf(stderr, "[bn] gpu: GL error 0x%04x\n", (unsigned)err);
        return -1;
    }
    return 0;
}
