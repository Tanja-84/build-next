/*
 * bnmaptool — инструмент для карт (ADR-0006).
 *
 *   bnmaptool info     <map>                 счётчики, bbox, хэш, отчёт валидатора
 *   bnmaptool validate <map>                 только отчёт; код возврата 1 при ошибках
 *   bnmaptool dump     <map>                 JSONL в stdout
 *   bnmaptool import   <in.map> <out.bnmap> [--repair]  MAP v7/v8 (Build) → BNMAP;
 *                      --repair разрывает несимметричные порталы (bn_map_repair_portals)
 *   bnmaptool export   <in>     <out.map>    → MAP v7/v8
 *   bnmaptool convert  <in>     <out.bnmap>  любой поддерживаемый формат → BNMAP
 *   bnmaptool gen      <testbed|overlap|grid[:N]> <out.bnmap>
 *
 * <map> — BNMAP или MAP v7/v8 (определяется по содержимому). ADR-0001: карты чужих игр
 * обрабатываются только локально, в репозиторий не попадают.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "world/bn_world.h"
#include "world/bn_geom.h"
#include "world/bn_map_io.h"
#include "world/bn_map_validate.h"
#include "world/bn_testmaps.h"
#include "core/bn_hash.h"

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); return NULL; }
    size_t cap = 1 << 16, n = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    while (buf) {
        size_t got = fread(buf + n, 1, cap - n, f);
        n += got;
        if (n < cap) break;
        uint8_t *nb = (uint8_t *)realloc(buf, cap * 2);
        if (!nb) { free(buf); buf = NULL; break; }
        buf = nb;
        cap *= 2;
    }
    fclose(f);
    *size = n;
    return buf;
}

static int write_file(const char *path, const bn_wbuf *b)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return 0; }
    size_t n = fwrite(b->data, 1, b->size, f);
    int ok = fclose(f) == 0 && n == b->size;
    if (ok) printf("wrote %s (%zu bytes)\n", path, b->size);
    return ok;
}

static int load(bn_world *w, const char *path)
{
    size_t size = 0;
    uint8_t *data = read_file(path, &size);
    if (!data) return 0;
    bn_mapio_info info;
    bn_mapio_status st = bn_map_read_any(w, data, size, &info);
    free(data);
    if (st != BN_MAPIO_OK) {
        fprintf(stderr, "%s: load failed: %s (%s)\n", path, bn_mapio_status_name(st), info.message);
        return 0;
    }
    if (info.dropped_sprites || info.unknown_chunks || info.unknown_fields)
        printf("note: dropped_sprites=%d unknown_chunks=%d unknown_fields=%d\n",
               (int)info.dropped_sprites, (int)info.unknown_chunks, (int)info.unknown_fields);
    return 1;
}

static int report(const bn_world *w)
{
    bn_val_report r;
    bn_map_validate(w, &r);
    for (int32_t i = 0; i < r.stored; ++i)
        printf("  %s %-20s %s\n", r.issues[i].level == BN_VAL_ERROR ? "ERROR" : "warn ",
               bn_val_code_name(r.issues[i].code), r.issues[i].msg);
    if (r.errors + r.warnings > r.stored) printf("  … and %d more\n", (int)(r.errors + r.warnings - r.stored));
    printf("validate: %d error(s), %d warning(s)\n", (int)r.errors, (int)r.warnings);
    return r.errors == 0;
}

static void info(const bn_world *w)
{
    bn_wbuf b;
    bn_wbuf_init(&b);
    bn_bnmap_write(w, &b);
    uint64_t h = bn_hash_bytes(BN_HASH_INIT, b.data, b.size);
    printf("sectors=%d walls=%d sprites=%d portals=%d\n", (int)w->numsectors, (int)w->numwalls,
           (int)w->sprites_used, (int)w->numportals);
    printf("bbox=(%d,%d)-(%d,%d) grid=%dx%d cell=%d\n", (int)w->map_bbox.x0, (int)w->map_bbox.y0,
           (int)w->map_bbox.x1, (int)w->map_bbox.y1, (int)w->grid_n, (int)w->grid_n, (int)w->grid_cell);
    printf("start=(%d,%d,%d) sector=%d ang_build=%d\n", (int)w->start.x, (int)w->start.y, (int)w->start.z,
           (int)w->start.sector, (int)bn_angle_to_build(w->start.ang));
    printf("bnmap: %zu bytes, FNV-1a64=0x%016llx\n", b.size, (unsigned long long)h);
    bn_wbuf_free(&b);
}

static int usage(void)
{
    fprintf(stderr, "usage: bnmaptool info|validate|dump <map>\n"
                    "       bnmaptool import|export|convert <in> <out> [--repair]\n"
                    "       bnmaptool gen <testbed|overlap|grid[:N]> <out.bnmap>\n");
    return 2;
}

int main(int argc, char **argv)
{
    if (argc < 3) return usage();
    const char *cmd = argv[1];
    bn_world *w = bn_world_create();
    if (!w) { fprintf(stderr, "out of memory\n"); return 1; }
    int rc = 0;

    if (!strcmp(cmd, "gen")) {
        bn_testmap_id id;
        int32_t param;
        if (argc != 4 || bn_testmap_parse(argv[2], &id, &param) || bn_testmap_build(w, id, param)) {
            rc = usage();
        } else {
            bn_wbuf b;
            bn_wbuf_init(&b);
            rc = (bn_bnmap_write(w, &b) == BN_MAPIO_OK && write_file(argv[3], &b) && report(w)) ? 0 : 1;
            bn_wbuf_free(&b);
        }
    } else if (!load(w, argv[2])) {
        rc = 1;
    } else if (!strcmp(cmd, "info") && argc == 3) {
        info(w);
        rc = report(w) ? 0 : 1;
    } else if (!strcmp(cmd, "validate") && argc == 3) {
        rc = report(w) ? 0 : 1;
    } else if (!strcmp(cmd, "dump") && argc == 3) {
        bn_wbuf b;
        bn_wbuf_init(&b);
        bn_map_dump_jsonl(w, &b);
        fwrite(b.data, 1, b.size, stdout);
        bn_wbuf_free(&b);
    } else if ((!strcmp(cmd, "import") || !strcmp(cmd, "convert")) &&
               (argc == 4 || (argc == 5 && !strcmp(argv[4], "--repair")))) {
        bn_wbuf b;
        bn_wbuf_init(&b);
        if (argc == 5) {
            int32_t cut = bn_map_repair_portals(w);
            printf("repair: cut %d asymmetric portal link(s)\n", (int)cut);
            if (cut) bn_world_rebuild_derived(w);
        }
        int ok = report(w);
        if (!ok) fprintf(stderr, "refusing to save: map has validation errors\n");
        rc = (ok && bn_bnmap_write(w, &b) == BN_MAPIO_OK && write_file(argv[3], &b)) ? 0 : 1;
        bn_wbuf_free(&b);
    } else if (!strcmp(cmd, "export") && argc == 4) {
        bn_wbuf b;
        bn_wbuf_init(&b);
        bn_mapio_info inf;
        bn_mapio_status st = bn_mapv7_write(w, &b, &inf);
        if (st != BN_MAPIO_OK) { fprintf(stderr, "export failed: %s (%s)\n", bn_mapio_status_name(st), inf.message); rc = 1; }
        else {
            if (inf.lossy_fields) printf("note: %d value(s) did not fit MAP v7 and were clamped\n", (int)inf.lossy_fields);
            rc = write_file(argv[3], &b) ? 0 : 1;
        }
        bn_wbuf_free(&b);
    } else {
        rc = usage();
    }
    bn_world_destroy(w);
    return rc;
}
