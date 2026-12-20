/*
 * test_vox.c — воксельные модели (M9.6, ADR-0014):
 *   - затенение углов (AO) по трём соседям и его добавка к тени в точке грани;
 *   - сетка: открытые грани, жадное слияние только при равных цвете и равномерном AO, площадь
 *     граней сетки = число открытых граней модели;
 *   - встроенные модели и их сетки — эталон native = wasm (BN_VOX_FNV);
 *   - KVX и MagicaVoxel .vox: запись → чтение даёт ту же модель; битые файлы — ошибка;
 *   - таблица AO граней (DEVLOG #071): у каждой грани каждого вокселя тот же байт, что считает bn_vox_face_ao.
 *
 * Эталоны BN_*_FNV меняются только намеренно и с записью в DEVLOG (CLAUDE.md, п. 7).
 */
#include "bn_test.h"
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "render/mesh/bn_mesh.h"
#include "render/sw8/sw8_pal.h"
#include "render/sw8/sw8_vox.h"
#include "world/bn_pics.h"

#define BN_VOX_FNV UINT64_C(0x6e7e72455d03a411)   /* встроенные модели и их сетки (M9.6) */

static bn_paldata g_pd;
static bn_voxset  g_vs;

static void test_ao(void)
{
    bn_voxmodel m;
    BN_CHECK(bn_voxmodel_init(&m, 3, 3, 3) == 0);
    bn_vox_set(&m, 1, 1, 1, 7);
    uint8_t ao[4];
    for (int32_t f = 0; f < 6; ++f) {
        BN_CHECK(bn_vox_face_open(&m, 1, 1, 1, f));
        bn_vox_face_ao(&m, 1, 1, 1, f, ao);
        BN_CHECK(ao[0] == 3 && ao[1] == 3 && ao[2] == 3 && ao[3] == 3);
    }
    /* грань +Z: u = X, v = Y, слой за гранью — z = 2 */
    bn_vox_set(&m, 2, 2, 2, 7);                            /* угол (iu 1, iv 1) */
    bn_vox_face_ao(&m, 1, 1, 1, BN_VOX_PZ, ao);
    BN_CHECK(ao[0] == 3 && ao[1] == 3 && ao[2] == 3 && ao[3] == 2);
    bn_vox_set(&m, 2, 1, 2, 7);                            /* сторона u+ */
    bn_vox_face_ao(&m, 1, 1, 1, BN_VOX_PZ, ao);
    BN_CHECK(ao[0] == 3 && ao[1] == 2 && ao[2] == 3 && ao[3] == 1);
    bn_vox_set(&m, 1, 2, 2, 7);                            /* сторона v+: обе стороны — 0 */
    bn_vox_face_ao(&m, 1, 1, 1, BN_VOX_PZ, ao);
    BN_CHECK(ao[0] == 3 && ao[1] == 2 && ao[2] == 2 && ao[3] == 0);
    /* сосед по нормали закрывает грань */
    bn_vox_set(&m, 1, 1, 2, 7);
    BN_CHECK(!bn_vox_face_open(&m, 1, 1, 1, BN_VOX_PZ));
    BN_CHECK(bn_vox_face_open(&m, 1, 1, 1, BN_VOX_NZ));
    bn_voxmodel_free(&m);

    /* добавка тени: (3 − ao)·2 строки, билинейно, с округлением */
    const uint8_t open[4] = { 3, 3, 3, 3 }, closed[4] = { 0, 0, 0, 0 }, one[4] = { 3, 3, 3, 0 };
    BN_CHECK_EQ_I64(bn_vox_ao_shade(open, 32768, 32768), 0);
    BN_CHECK_EQ_I64(bn_vox_ao_shade(closed, 0, 65536), 6);
    BN_CHECK_EQ_I64(bn_vox_ao_shade(one, 65536, 65536), 6);
    BN_CHECK_EQ_I64(bn_vox_ao_shade(one, 0, 0), 0);
    BN_CHECK_EQ_I64(bn_vox_ao_shade(one, 32768, 32768), 2);       /* 1,5 → 2 */
    BN_CHECK_EQ_I64(bn_vox_ao_shade(one, 32768, 0), 0);
}

/* Площадь граней сетки = число открытых граней; прямоугольники не пусты и в пределах модели. */
static int64_t mesh_check(const bn_voxmodel *m, const bn_voxmesh *mesh)
{
    int64_t open = 0, area = 0;
    for (int32_t x = 0; x < m->sx; ++x)
        for (int32_t y = 0; y < m->sy; ++y)
            for (int32_t z = 0; z < m->sz; ++z)
                for (int32_t f = 0; f < 6; ++f) open += bn_vox_face_open(m, x, y, z, f);
    const int32_t dim[3] = { m->sx, m->sy, m->sz };
    int ok = 1;
    for (int32_t i = 0; i < mesh->n; ++i) {
        const bn_vox_quad *q = &mesh->q[i];
        int32_t a, s, u, v;
        bn_vox_face_axes(q->face, &a, &s, &u, &v);
        if (q->u1 <= q->u0 || q->v1 <= q->v0 || q->u0 < 0 || q->v0 < 0 || q->u1 > dim[u] || q->v1 > dim[v] ||
            q->n < 0 || q->n > dim[a]) ok = 0;
        area += (int64_t)(q->u1 - q->u0) * (q->v1 - q->v0);
    }
    BN_CHECK(ok);
    BN_CHECK_EQ_I64(area, open);
    return area;
}

static void test_mesh(void)
{
    bn_voxmodel m;
    bn_voxmesh mesh;
    memset(&mesh, 0, sizeof mesh);
    BN_CHECK(bn_voxmodel_init(&m, 3, 3, 3) == 0);
    bn_vox_set(&m, 1, 1, 1, 5);
    BN_CHECK(bn_voxmesh_build(&mesh, &m) == 0);
    BN_CHECK_EQ_I64(mesh.n, 6);
    mesh_check(&m, &mesh);
    /* сплошной куб 3×3×3: снаружи ничего — AO везде 3, каждая сторона — одна грань 3×3 */
    for (int32_t x = 0; x < 3; ++x)
        for (int32_t y = 0; y < 3; ++y)
            for (int32_t z = 0; z < 3; ++z) bn_vox_set(&m, x, y, z, 5);
    BN_CHECK(bn_voxmesh_build(&mesh, &m) == 0);
    BN_CHECK_EQ_I64(mesh.n, 6);
    BN_CHECK_EQ_I64(mesh_check(&m, &mesh), 54);
    for (int32_t i = 0; i < mesh.n; ++i) BN_CHECK(mesh.q[i].ao == 0xff && mesh.q[i].u1 - mesh.q[i].u0 == 3);
    /* другой цвет в середине верха — верх делится, бока нет */
    bn_vox_set(&m, 1, 1, 2, 9);
    BN_CHECK(bn_voxmesh_build(&mesh, &m) == 0);
    int32_t top = 0;
    for (int32_t i = 0; i < mesh.n; ++i) top += mesh.q[i].face == BN_VOX_PZ;
    BN_CHECK(top > 1 && mesh.n == 5 + top);
    mesh_check(&m, &mesh);
    bn_voxmodel_free(&m);

    /* «ступенька»: грань у ступеньки с неравномерным AO — только 1×1 */
    BN_CHECK(bn_voxmodel_init(&m, 4, 1, 2) == 0);
    for (int32_t x = 0; x < 4; ++x) bn_vox_set(&m, x, 0, 0, 5);
    bn_vox_set(&m, 3, 0, 1, 5);
    BN_CHECK(bn_voxmesh_build(&mesh, &m) == 0);
    mesh_check(&m, &mesh);
    for (int32_t i = 0; i < mesh.n; ++i) {
        const bn_vox_quad *q = &mesh.q[i];
        const int uni = (q->ao & 3) == ((q->ao >> 2) & 3) && (q->ao & 3) == ((q->ao >> 4) & 3) && (q->ao & 3) == (q->ao >> 6);
        if (!uni) BN_CHECK((q->u1 - q->u0) * (q->v1 - q->v0) == 1);
    }
    bn_voxmodel_free(&m);
    bn_voxmesh_free(&mesh);
}

static uint64_t model_hash(uint64_t h, const bn_voxmodel *m)
{
    h = bn_hash_u64(h, (uint64_t)m->sx | ((uint64_t)m->sy << 16) | ((uint64_t)m->sz << 32));
    h = bn_hash_u64(h, (uint64_t)(uint32_t)m->pivx_q8 | ((uint64_t)(uint32_t)m->pivy_q8 << 32));
    return bn_hash_bytes(h, m->data, (size_t)m->sx * (size_t)m->sy * (size_t)m->sz);
}

static void test_builtin(void)
{
    bn_voxset_init(&g_vs);
    BN_CHECK(bn_voxset_make_builtin(&g_vs) == 0);
    BN_CHECK_EQ_I64(g_vs.count, 7);
    BN_CHECK(bn_voxset_model(&g_vs, BN_PIC_BARREL) != NULL && bn_voxset_model(&g_vs, BN_PIC_LAMP) != NULL);
    BN_CHECK(bn_voxset_model(&g_vs, BN_PIC_SENTRY) == NULL && bn_voxset_model(&g_vs, -1) == NULL);
    /* у фонаря есть светящиеся воксели (модель — источник света, ADR-0013) */
    const bn_voxmodel *lamp = bn_voxset_model(&g_vs, BN_PIC_LAMP);
    int32_t lit = 0;
    for (size_t i = 0; lamp && i < (size_t)lamp->sx * (size_t)lamp->sy * (size_t)lamp->sz; ++i)
        lit += lamp->data[i] >= BN_PAL_FULLBRIGHT && lamp->data[i] != BN_VOX_EMPTY;
    BN_CHECK(lit > 50);
    bn_voxmesh mesh;
    memset(&mesh, 0, sizeof mesh);
    uint64_t h = BN_HASH_INIT;
    int64_t quads = 0, faces = 0;
    for (int32_t k = 0; k < g_vs.count; ++k) {
        const bn_voxmodel *m = &g_vs.models[k];
        BN_CHECK(bn_voxmesh_build(&mesh, m) == 0);
        faces += mesh_check(m, &mesh);
        quads += mesh.n;
        h = model_hash(h, m);
        for (int32_t i = 0; i < mesh.n; ++i) {
            const bn_vox_quad *q = &mesh.q[i];
            h = bn_hash_u64(h, (uint64_t)q->face | ((uint64_t)q->color << 8) | ((uint64_t)q->ao << 16) |
                               ((uint64_t)(uint16_t)q->n << 24) | ((uint64_t)(uint16_t)q->u0 << 40));
            h = bn_hash_u64(h, (uint64_t)(uint16_t)q->v0 | ((uint64_t)(uint16_t)q->u1 << 16) | ((uint64_t)(uint16_t)q->v1 << 32));
        }
    }
    bn_voxmesh_free(&mesh);
    printf("builtin voxels: %d models, %lld open faces in %lld quads, FNV=0x%016llx\n", (int)g_vs.count,
           (long long)faces, (long long)quads, (unsigned long long)h);
    BN_CHECK(quads < faces);
    BN_CHECK_EQ_U64(h, BN_VOX_FNV);
}

static void test_files(void)
{
    char err[160];
    for (int32_t k = 0; k < g_vs.count; ++k) {
        const bn_voxmodel *m = &g_vs.models[k];
        for (int kind = 0; kind < 2; ++kind) {
            bn_wbuf b;
            bn_wbuf_init(&b);
            BN_CHECK((kind ? bn_vox_write_magica(m, &g_pd.pal, &b) : bn_vox_write_kvx(m, &g_pd.pal, &b)) == 0);
            bn_voxmodel r;
            err[0] = 0;
            const int rc = bn_vox_read(b.data, b.size, &g_pd.pal, &r, err, sizeof err);
            if (rc) printf("model %d %s: %s\n", (int)k, kind ? "vox" : "kvx", err);
            BN_CHECK(rc == 0);
            if (rc == 0) {
                BN_CHECK(r.sx == m->sx && r.sy == m->sy && r.sz == m->sz);
                BN_CHECK(memcmp(r.data, m->data, (size_t)m->sx * (size_t)m->sy * (size_t)m->sz) == 0);
                for (size_t i = 0; i < (size_t)m->sx * (size_t)m->sy * (size_t)m->sz; ++i)
                    if (r.data[i] != m->data[i]) { printf("model %d kind %d: voxel %d: %d -> %d\n", (int)k, kind, (int)i, m->data[i], r.data[i]); break; }
                if (!kind) BN_CHECK(r.pivx_q8 == m->pivx_q8 && r.pivy_q8 == m->pivy_q8);
                bn_voxmodel_free(&r);
            }
            /* обрезанный файл — ошибка, без утечек */
            BN_CHECK(bn_vox_read(b.data, b.size / 2, &g_pd.pal, &r, err, sizeof err) != 0);
            bn_wbuf_free(&b);
        }
    }
    /* .vox без палитры, KVX с размером 200 — ошибка */
    static const uint8_t novox[] = { 'V', 'O', 'X', ' ', 150, 0, 0, 0, 'M', 'A', 'I', 'N', 0, 0, 0, 0, 40, 0, 0, 0,
                                     'S', 'I', 'Z', 'E', 12, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
                                     'X', 'Y', 'Z', 'I', 8, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1 };
    bn_voxmodel r;
    BN_CHECK(bn_vox_read(novox, sizeof novox, &g_pd.pal, &r, err, sizeof err) != 0 && strstr(err, "RGBA") != NULL);
    uint8_t *big = (uint8_t *)calloc(2000, 1);
    BN_CHECK(big != NULL);
    if (big) {
        big[0] = 100; big[4] = 200; big[8] = 1; big[12] = 1;
        BN_CHECK(bn_vox_read(big, 2000, &g_pd.pal, &r, err, sizeof err) != 0);
        free(big);
    }
}

/* DEVLOG #071: таблица AO против прямого счёта — все клетки (и пустые: грань «вокселя» не обязана быть открытой),
 * все 6 граней; без таблицы bn_vox_face_ao8 считает на месте — тоже тот же байт. Возвращает число расхождений. */
static int64_t ao_table_mismatch(bn_voxmodel *m)
{
    int64_t bad = 0;
    for (int pass = 0; pass < 2; ++pass) {
        uint8_t *keep = m->ao;
        if (pass == 1) m->ao = NULL;
        for (int32_t x = 0; x < m->sx; ++x)
            for (int32_t y = 0; y < m->sy; ++y)
                for (int32_t z = 0; z < m->sz; ++z)
                    for (int32_t f = 0; f < 6; ++f) {
                        uint8_t ao[4];
                        bn_vox_face_ao(m, x, y, z, f, ao);
                        bad += bn_vox_face_ao8(m, x, y, z, f) != bn_vox_ao_pack(ao);
                    }
        m->ao = keep;
    }
    return bad;
}

/* исходная формула bn_vox_ao_shade (M9.6): Σ aoₖ·wᵤ·wᵥ по четырём углам — эталон для упакованной (DEVLOG #071) */
static int32_t ref_ao_shade(const uint8_t ao[4], int32_t u_q16, int32_t v_q16)
{
    if (u_q16 < 0) u_q16 = 0;
    if (u_q16 > 65536) u_q16 = 65536;
    if (v_q16 < 0) v_q16 = 0;
    if (v_q16 > 65536) v_q16 = 65536;
    const int64_t u = u_q16, v = v_q16, iu = 65536 - u, iv = 65536 - v;
    const int64_t sum = (int64_t)ao[0] * iu * iv + (int64_t)ao[1] * u * iv + (int64_t)ao[2] * iu * v + (int64_t)ao[3] * u * v;
    const int64_t occl = ((int64_t)3 << 32) - sum;
    return (int32_t)((occl * BN_VOX_AO_SHADE + ((int64_t)1 << 31)) >> 32);
}

static void test_ao_table(void)
{
    /* добавка тени по байту = исходная формула: все 256 байтов × сетка (u, v) с шагом 512 и края (вне 0…65536 — тоже) */
    {
        static const int32_t extra[] = { -70000, -1, 1, 255, 32767, 32769, 65535, 65537, 140000 };
        int64_t bad = 0, n = 0;
        for (int32_t b = 0; b < 256; ++b) {
            const uint8_t ao[4] = { (uint8_t)(b & 3), (uint8_t)((b >> 2) & 3), (uint8_t)((b >> 4) & 3), (uint8_t)(b >> 6) };
            for (int32_t i = 0; i < 129 + 9; ++i)
                for (int32_t j = 0; j < 129 + 9; ++j) {
                    const int32_t u = i < 129 ? i * 512 : extra[i - 129], v = j < 129 ? j * 512 : extra[j - 129];
                    bad += bn_vox_ao8_shade((uint8_t)b, u, v) != ref_ao_shade(ao, u, v);
                    bad += bn_vox_ao_shade(ao, u, v) != ref_ao_shade(ao, u, v);
                    ++n;
                }
        }
        printf("AO shade: %lld points, mismatches %lld\n", (long long)n, (long long)bad);
        BN_CHECK_EQ_I64(bad, 0);
    }
    /* встроенные модели (test_builtin уже собрал набор) */
    for (int32_t k = 0; k < g_vs.count; ++k) {
        BN_CHECK(g_vs.models[k].ao != NULL);
        BN_CHECK_EQ_I64(ao_table_mismatch(&g_vs.models[k]), 0);
    }
    /* случайные модели: плотность 1/8 … 7/8, размеры от 1 (вырожденные слои) до 9; свой ЛКГ — тест повторяем */
    uint32_t rng = 12345u;
    int64_t bad = 0, cells = 0;
    for (int32_t n = 0; n < 60; ++n) {
        rng = rng * 1664525u + 1013904223u;
        const int32_t sx = 1 + (int32_t)((rng >> 8) % 9u), sy = 1 + (int32_t)((rng >> 12) % 9u), sz = 1 + (int32_t)((rng >> 16) % 9u);
        const uint32_t dens = 1u + (uint32_t)n % 7u;
        bn_voxmodel m;
        BN_CHECK(bn_voxmodel_init(&m, sx, sy, sz) == 0);
        for (int32_t x = 0; x < sx; ++x)
            for (int32_t y = 0; y < sy; ++y)
                for (int32_t z = 0; z < sz; ++z) {
                    rng = rng * 1664525u + 1013904223u;
                    if ((rng >> 29) < dens) bn_vox_set(&m, x, y, z, (uint8_t)(1u + (rng >> 20) % 200u));
                }
        BN_CHECK(bn_voxmodel_prepare(&m) == 0);
        BN_CHECK(m.ao != NULL);
        bad += ao_table_mismatch(&m);
        cells += (int64_t)sx * sy * sz;
        bn_voxmodel_free(&m);
    }
    printf("AO table: %lld cells of 60 random models and %d builtin, mismatches %lld\n", (long long)cells,
           (int)g_vs.count, (long long)bad);
    BN_CHECK_EQ_I64(bad, 0);
}

int main(void)
{
    bn_pal_make_base(&g_pd);
    BN_RUN(test_ao);
    BN_RUN(test_mesh);
    BN_RUN(test_builtin);
    BN_RUN(test_ao_table);
    BN_RUN(test_files);
    bn_voxset_free(&g_vs);
    BN_TEST_MAIN_END();
}
