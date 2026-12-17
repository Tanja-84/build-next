/*
 * soundpack — пакеты звуков BNSOUNDS из файлов WAV (ADR-0019, docs/formats/BNSOUNDS.md).
 *
 *   soundpack build <out.bnsounds> <manifest.sounds>   собрать пакет по манифесту
 *   soundpack list <pack.bnsounds>                     что внутри
 *
 * Манифест — текст, строка на запись (пути — от каталога манифеста, # — комментарий):
 *   sfx <ИМЯ> <файл.wav> [volume=N] [pcm]      звук BN_SND_<ИМЯ> (sim/bn_sounds.h)
 *   music <номер> <файл.wav> [volume=N] [pcm]  дорожка музыки 0..15 (BNSOUNDS v2)
 *     volume — 0..256 (по умолчанию 200); pcm — без сжатия (по умолчанию IMA ADPCM, 4 бита)
 * WAV — PCM 16 бит, моно, 22050 Гц (так их пишет game/content/src/make_content.py из склада).
 * Всё целочисленно: тот же манифест — тот же пакет побайтно.
 */
#include "../content/bn_content.h"
#include "audio/bn_audio.h"
#include "core/bn_hash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *name; int32_t id; } k_names[] = {
    { "PISTOL", BN_SND_PISTOL }, { "LAUNCHER", BN_SND_LAUNCHER }, { "THROW", BN_SND_THROW },
    { "EXPLOSION", BN_SND_EXPLOSION }, { "RICOCHET", BN_SND_RICOCHET }, { "BOUNCE", BN_SND_BOUNCE },
    { "DOOR_MOVE", BN_SND_DOOR_MOVE }, { "DOOR_STOP", BN_SND_DOOR_STOP }, { "LIFT_MOVE", BN_SND_LIFT_MOVE },
    { "SWITCH", BN_SND_SWITCH }, { "LOCKED", BN_SND_LOCKED }, { "PICKUP", BN_SND_PICKUP },
    { "PICKUP_WEAPON", BN_SND_PICKUP_WEAPON }, { "PICKUP_KEY", BN_SND_PICKUP_KEY },
    { "PLAYER_PAIN", BN_SND_PLAYER_PAIN }, { "PLAYER_DIE", BN_SND_PLAYER_DIE }, { "SPLASH", BN_SND_SPLASH },
    { "TELEPORT", BN_SND_TELEPORT }, { "SECRET", BN_SND_SECRET }, { "LEVEL_DONE", BN_SND_LEVEL_DONE },
    { "TROOPER_ALERT", BN_SND_TROOPER_ALERT }, { "TROOPER_PAIN", BN_SND_TROOPER_PAIN },
    { "TROOPER_DIE", BN_SND_TROOPER_DIE }, { "TROOPER_SHOT", BN_SND_TROOPER_SHOT },
    { "DRONE_ALERT", BN_SND_DRONE_ALERT }, { "DRONE_DIE", BN_SND_DRONE_DIE }, { "DRONE_SHOT", BN_SND_DRONE_SHOT },
    { "PLASMA_HIT", BN_SND_PLASMA_HIT }, { "GLASS", BN_SND_GLASS }, { "QUAKE", BN_SND_QUAKE },
    { "DEMOLISH", BN_SND_DEMOLISH }, { "TRAIN", BN_SND_TRAIN }, { "EMPTY", BN_SND_EMPTY }, { "HUM", BN_SND_HUM },
    { "STARTER", BN_SND_STARTER }, { "TUBE_ON", BN_SND_TUBE_ON },
    { "STEP", BN_SND_STEP }, { "STEP2", BN_SND_STEP2 }, { "STEP_METAL", BN_SND_STEP_METAL },
    { "STEP_METAL2", BN_SND_STEP_METAL2 }, { "STEP_WOOD", BN_SND_STEP_WOOD }, { "STEP_WOOD2", BN_SND_STEP_WOOD2 },
    { "STEP_WATER", BN_SND_STEP_WATER }, { "STEP_WATER2", BN_SND_STEP_WATER2 }, { "LAND", BN_SND_LAND },
    { "PISTOL2", BN_SND_PISTOL2 }, { "PISTOL3", BN_SND_PISTOL3 }, { "PISTOL4", BN_SND_PISTOL4 },
    { "PISTOL_TAIL_IN", BN_SND_PISTOL_TAIL_IN }, { "PISTOL_TAIL_OUT", BN_SND_PISTOL_TAIL_OUT },
    { "RIFLE2", BN_SND_RIFLE2 }, { "RIFLE3", BN_SND_RIFLE3 }, { "RIFLE4", BN_SND_RIFLE4 },
    { "RIFLE5", BN_SND_RIFLE5 }, { "RIFLE_TAIL_IN", BN_SND_RIFLE_TAIL_IN },
    { "RIFLE_TAIL_IN2", BN_SND_RIFLE_TAIL_IN2 }, { "RIFLE_TAIL_OUT", BN_SND_RIFLE_TAIL_OUT },
    { "RIFLE_TAIL_OUT2", BN_SND_RIFLE_TAIL_OUT2 }, { "SHELL", BN_SND_SHELL }, { "SHELL2", BN_SND_SHELL2 },
    { "SHELL3", BN_SND_SHELL3 }, { "SHELL4", BN_SND_SHELL4 }, { "SHELL_METAL", BN_SND_SHELL_METAL },
    { "SHELL_METAL2", BN_SND_SHELL_METAL2 }, { "SHELL_METAL3", BN_SND_SHELL_METAL3 }, { "IMPACT", BN_SND_IMPACT },
    { "IMPACT2", BN_SND_IMPACT2 }, { "IMPACT3", BN_SND_IMPACT3 }, { "IMPACT_METAL", BN_SND_IMPACT_METAL },
    { "IMPACT_METAL2", BN_SND_IMPACT_METAL2 }, { "IMPACT_METAL3", BN_SND_IMPACT_METAL3 },
    { "IMPACT_WOOD", BN_SND_IMPACT_WOOD }, { "IMPACT_WOOD2", BN_SND_IMPACT_WOOD2 },
    { "IMPACT_WATER", BN_SND_IMPACT_WATER }, { "IMPACT_WATER2", BN_SND_IMPACT_WATER2 },
    { "IMPACT_FLESH", BN_SND_IMPACT_FLESH }, { "IMPACT_FLESH2", BN_SND_IMPACT_FLESH2 },
    { "IMPACT_FLESH3", BN_SND_IMPACT_FLESH3 }, { "IMPACT_GLASS", BN_SND_IMPACT_GLASS },
    { "RICOCHET2", BN_SND_RICOCHET2 }, { "RICOCHET3", BN_SND_RICOCHET3 }, { "WHIZ", BN_SND_WHIZ },
    { "WHIZ2", BN_SND_WHIZ2 }, { "WHIZ3", BN_SND_WHIZ3 },
    /* M15 (ADR-0023): пак ROOFRUN */
    { "PISTOL5", BN_SND_PISTOL5 }, { "PISTOL6", BN_SND_PISTOL6 }, { "MAG_OUT", BN_SND_MAG_OUT },
    { "MAG_IN", BN_SND_MAG_IN }, { "MAG_DROP", BN_SND_MAG_DROP }, { "SLIDE", BN_SND_SLIDE },
    { "SLIDE_RACK", BN_SND_SLIDE_RACK }, { "DRY", BN_SND_DRY }, { "EQUIP", BN_SND_EQUIP }, { "KICK", BN_SND_KICK },
    { "KICK_HIT", BN_SND_KICK_HIT }, { "SHOVE", BN_SND_SHOVE }, { "SHOVE_HIT", BN_SND_SHOVE_HIT },
    { "ZOMBIE_IDLE", BN_SND_ZOMBIE_IDLE }, { "ZOMBIE_IDLE2", BN_SND_ZOMBIE_IDLE2 },
    { "ZOMBIE_ALERT", BN_SND_ZOMBIE_ALERT }, { "ZOMBIE_ALERT2", BN_SND_ZOMBIE_ALERT2 },
    { "ZOMBIE_ATTACK", BN_SND_ZOMBIE_ATTACK }, { "ZOMBIE_ATTACK2", BN_SND_ZOMBIE_ATTACK2 },
    { "ZOMBIE_PAIN", BN_SND_ZOMBIE_PAIN }, { "ZOMBIE_PAIN2", BN_SND_ZOMBIE_PAIN2 },
    { "ZOMBIE_DIE", BN_SND_ZOMBIE_DIE }, { "ZOMBIE_DIE2", BN_SND_ZOMBIE_DIE2 },
    { "ZOMBIE_BITE", BN_SND_ZOMBIE_BITE },
    /* M15.8: стволы пака */
    { "GUN_SMG", BN_SND_GUN_SMG }, { "GUN_SMG2", BN_SND_GUN_SMG2 }, { "GUN_SMG3", BN_SND_GUN_SMG3 },
    { "GUN_AR", BN_SND_GUN_AR }, { "GUN_AR2", BN_SND_GUN_AR2 }, { "GUN_AR3", BN_SND_GUN_AR3 },
    { "GUN_KR", BN_SND_GUN_KR }, { "GUN_KR2", BN_SND_GUN_KR2 }, { "GUN_KR3", BN_SND_GUN_KR3 },
    { "GUN_SNIPER", BN_SND_GUN_SNIPER }, { "GUN_SNIPER2", BN_SND_GUN_SNIPER2 }, { "GUN_SHOTGUN", BN_SND_GUN_SHOTGUN },
    { "GUN_SHOTGUN2", BN_SND_GUN_SHOTGUN2 }, { "GUN_P19", BN_SND_GUN_P19 }, { "GUN_P19_2", BN_SND_GUN_P19_2 },
    { "RMAG_OUT", BN_SND_RMAG_OUT }, { "RMAG_IN", BN_SND_RMAG_IN }, { "RBOLT", BN_SND_RBOLT },
    { "RBOLT2", BN_SND_RBOLT2 }, { "REQUIP", BN_SND_REQUIP }, { "BATT_OUT", BN_SND_BATT_OUT },
    { "BATT_IN", BN_SND_BATT_IN }, { "SMG_ARM", BN_SND_SMG_ARM }, { "SMG_CHARGE", BN_SND_SMG_CHARGE },
    { "PUMP_BACK", BN_SND_PUMP_BACK }, { "PUMP_FWD", BN_SND_PUMP_FWD }, { "SHELL_IN", BN_SND_SHELL_IN },
    { "SG_DRY", BN_SND_SG_DRY },
    { "GRENADE_PIN", BN_SND_GRENADE_PIN },
    /* DEVLOG #060: голоса видов зомби */
    { "RUNNER_IDLE", BN_SND_RUNNER_IDLE }, { "RUNNER_IDLE2", BN_SND_RUNNER_IDLE2 }, { "RUNNER_ALERT", BN_SND_RUNNER_ALERT }, { "RUNNER_ALERT2", BN_SND_RUNNER_ALERT2 },
    { "RUNNER_ATTACK", BN_SND_RUNNER_ATTACK }, { "RUNNER_ATTACK2", BN_SND_RUNNER_ATTACK2 }, { "RUNNER_PAIN", BN_SND_RUNNER_PAIN }, { "RUNNER_PAIN2", BN_SND_RUNNER_PAIN2 },
    { "RUNNER_DIE", BN_SND_RUNNER_DIE }, { "RUNNER_DIE2", BN_SND_RUNNER_DIE2 }, { "SPRINTER_IDLE", BN_SND_SPRINTER_IDLE }, { "SPRINTER_IDLE2", BN_SND_SPRINTER_IDLE2 },
    { "SPRINTER_ALERT", BN_SND_SPRINTER_ALERT }, { "SPRINTER_ALERT2", BN_SND_SPRINTER_ALERT2 }, { "SPRINTER_ATTACK", BN_SND_SPRINTER_ATTACK }, { "SPRINTER_ATTACK2", BN_SND_SPRINTER_ATTACK2 },
    { "SPRINTER_PAIN", BN_SND_SPRINTER_PAIN }, { "SPRINTER_PAIN2", BN_SND_SPRINTER_PAIN2 }, { "SPRINTER_DIE", BN_SND_SPRINTER_DIE }, { "SPRINTER_DIE2", BN_SND_SPRINTER_DIE2 },
    { "SOLDIER_IDLE", BN_SND_SOLDIER_IDLE }, { "SOLDIER_IDLE2", BN_SND_SOLDIER_IDLE2 }, { "SOLDIER_ALERT", BN_SND_SOLDIER_ALERT }, { "SOLDIER_ALERT2", BN_SND_SOLDIER_ALERT2 },
    { "SOLDIER_ATTACK", BN_SND_SOLDIER_ATTACK }, { "SOLDIER_ATTACK2", BN_SND_SOLDIER_ATTACK2 }, { "SOLDIER_PAIN", BN_SND_SOLDIER_PAIN }, { "SOLDIER_PAIN2", BN_SND_SOLDIER_PAIN2 },
    { "SOLDIER_DIE", BN_SND_SOLDIER_DIE }, { "SOLDIER_DIE2", BN_SND_SOLDIER_DIE2 }, { "BRUTE_IDLE", BN_SND_BRUTE_IDLE }, { "BRUTE_IDLE2", BN_SND_BRUTE_IDLE2 },
    { "BRUTE_ALERT", BN_SND_BRUTE_ALERT }, { "BRUTE_ALERT2", BN_SND_BRUTE_ALERT2 }, { "BRUTE_ATTACK", BN_SND_BRUTE_ATTACK }, { "BRUTE_ATTACK2", BN_SND_BRUTE_ATTACK2 },
    { "BRUTE_PAIN", BN_SND_BRUTE_PAIN }, { "BRUTE_PAIN2", BN_SND_BRUTE_PAIN2 }, { "BRUTE_DIE", BN_SND_BRUTE_DIE }, { "BRUTE_DIE2", BN_SND_BRUTE_DIE2 },
    /* DEVLOG #061: холодное оружие */
    { "BLADE_SWING", BN_SND_BLADE_SWING }, { "BLADE_SWING2", BN_SND_BLADE_SWING2 }, { "BLADE_SWING3", BN_SND_BLADE_SWING3 }, { "BLADE_SWING4", BN_SND_BLADE_SWING4 }, { "BLADE_HEAVY", BN_SND_BLADE_HEAVY }, { "MACHETE_HIT", BN_SND_MACHETE_HIT }, { "MACHETE_HIT2", BN_SND_MACHETE_HIT2 }, { "MACHETE_HIT3", BN_SND_MACHETE_HIT3 }, { "MACHETE_HIT4", BN_SND_MACHETE_HIT4 }, { "AXE_HIT", BN_SND_AXE_HIT }, { "AXE_HIT2", BN_SND_AXE_HIT2 }, { "AXE_HIT3", BN_SND_AXE_HIT3 }, { "AXE_HIT4", BN_SND_AXE_HIT4 }, { "BLOCK", BN_SND_BLOCK }, { "BLOCK2", BN_SND_BLOCK2 },
    /* DEVLOG #062: голос ползуна */
    { "CRAWLER_IDLE", BN_SND_CRAWLER_IDLE }, { "CRAWLER_IDLE2", BN_SND_CRAWLER_IDLE2 }, { "CRAWLER_ALERT", BN_SND_CRAWLER_ALERT }, { "CRAWLER_ALERT2", BN_SND_CRAWLER_ALERT2 }, { "CRAWLER_ATTACK", BN_SND_CRAWLER_ATTACK }, { "CRAWLER_ATTACK2", BN_SND_CRAWLER_ATTACK2 }, { "CRAWLER_PAIN", BN_SND_CRAWLER_PAIN }, { "CRAWLER_PAIN2", BN_SND_CRAWLER_PAIN2 }, { "CRAWLER_DIE", BN_SND_CRAWLER_DIE }, { "CRAWLER_DIE2", BN_SND_CRAWLER_DIE2 },
};
#define NNAMES ((int32_t)(sizeof k_names / sizeof k_names[0]))
_Static_assert(sizeof k_names / sizeof k_names[0] == BN_SND_COUNT - 1, "soundpack: name every sound of sim/bn_sounds.h");

static int usage(void)
{
    fprintf(stderr, "usage:\n  soundpack build <out.bnsounds> <manifest.sounds>\n  soundpack list <pack.bnsounds>\n");
    return 2;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

/* WAV (RIFF): чанк fmt — PCM, 1 канал, 22050 Гц, 16 бит; чанк data — отсчёты. 0 — успех. */
static int read_wav(const char *path, int16_t **pcm, int32_t *len)
{
    size_t size = 0;
    uint8_t *d = bn_file_read(path, &size);
    if (!d) { fprintf(stderr, "%s: cannot read\n", path); return -1; }
    int rc = -1, fmt_ok = 0;
    if (size < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) { fprintf(stderr, "%s: not a WAV file\n", path); goto out; }
    for (size_t at = 12; at + 8 <= size;) {
        const uint32_t n = le32(d + at + 4);
        if (n > size - at - 8) { fprintf(stderr, "%s: truncated chunk\n", path); goto out; }
        const uint8_t *c = d + at + 8;
        if (!memcmp(d + at, "fmt ", 4)) {
            if (n < 16 || le16(c) != 1 || le16(c + 2) != 1 || le32(c + 4) != BN_SFX_RATE || le16(c + 14) != 16) {
                fprintf(stderr, "%s: need PCM, mono, %d Hz, 16 bit\n", path, BN_SFX_RATE);
                goto out;
            }
            fmt_ok = 1;
        } else if (!memcmp(d + at, "data", 4)) {
            if (!fmt_ok) { fprintf(stderr, "%s: data before fmt\n", path); goto out; }
            *len = (int32_t)(n / 2);
            *pcm = (int16_t *)malloc((size_t)*len * sizeof(int16_t) + 1);
            if (!*pcm) goto out;
            for (int32_t i = 0; i < *len; ++i) (*pcm)[i] = (int16_t)(uint16_t)le16(c + 2 * i);
            rc = 0;
            goto out;
        }
        at += 8 + n + (n & 1u);
    }
    fprintf(stderr, "%s: no data chunk\n", path);
out:
    free(d);
    return rc;
}

static int cmd_build(const char *out, const char *manifest)
{
    size_t size = 0;
    char *text = (char *)bn_file_read(manifest, &size);
    if (!text) { fprintf(stderr, "%s: cannot read\n", manifest); return 1; }
    char dir[512];
    bn_path_dir(manifest, dir, sizeof dir);
    static bn_soundpack_entry ent[256];
    int16_t *bufs[256];
    int32_t n = 0, line = 0, rc = 0;
    for (char *p = text; *p && !rc;) {
        char *e = strchr(p, '\n');
        if (e) *e = '\0';
        ++line;
        char *hash = strchr(p, '#');
        if (hash) *hash = '\0';
        char *tok[8];
        int32_t nt = 0;
        for (char *t = strtok(p, " \t\r"); t && nt < 8; t = strtok(NULL, " \t\r")) tok[nt++] = t;
        p = e ? e + 1 : p + strlen(p);
        if (nt == 0) continue;
        if (nt < 3 || n >= 256) { fprintf(stderr, "%s:%d: expected 'sfx NAME file.wav [flags]' or 'music N file.wav [flags]'\n", manifest, (int)line); rc = 1; break; }
        bn_soundpack_entry *en = &ent[n];
        memset(en, 0, sizeof *en);
        en->codec = BN_SND_CODEC_ADPCM;
        en->volume = 200;
        if (!strcmp(tok[0], "sfx")) {
            en->kind = BN_SND_KIND_SFX;
            en->id = -1;
            for (int32_t k = 0; k < NNAMES; ++k) if (!strcmp(tok[1], k_names[k].name)) en->id = k_names[k].id;
            if (en->id < 0) { fprintf(stderr, "%s:%d: unknown sound '%s'\n", manifest, (int)line, tok[1]); rc = 1; break; }
        } else if (!strcmp(tok[0], "music")) {
            en->kind = BN_SND_KIND_MUSIC;
            char *end = NULL;
            en->id = (int32_t)strtol(tok[1], &end, 10);
            if (!end || *end || en->id < 0 || en->id >= BN_MUSIC_TRACKS) {
                fprintf(stderr, "%s:%d: music track is 0..%d\n", manifest, (int)line, BN_MUSIC_TRACKS - 1);
                rc = 1;
                break;
            }
        } else { fprintf(stderr, "%s:%d: unknown kind '%s'\n", manifest, (int)line, tok[0]); rc = 1; break; }
        for (int32_t k = 3; k < nt; ++k) {
            if (!strcmp(tok[k], "pcm")) en->codec = BN_SND_CODEC_PCM16;
            else if (!strncmp(tok[k], "volume=", 7)) en->volume = (int32_t)strtol(tok[k] + 7, NULL, 10);
            else { fprintf(stderr, "%s:%d: unknown flag '%s'\n", manifest, (int)line, tok[k]); rc = 1; }
        }
        if (rc) break;
        for (int32_t k = 0; k < n; ++k)
            if (ent[k].kind == en->kind && ent[k].id == en->id) { fprintf(stderr, "%s:%d: '%s' is listed twice\n", manifest, (int)line, tok[1]); rc = 1; }
        if (rc) break;
        char path[1024];
        snprintf(path, sizeof path, "%s%s", dir, tok[2]);
        int16_t *pcm = NULL;
        if (read_wav(path, &pcm, &en->len)) { rc = 1; break; }
        bufs[n] = pcm;
        en->pcm = pcm;
        ++n;
    }
    free(text);
    if (!rc && n == 0) { fprintf(stderr, "%s: no sounds\n", manifest); rc = 1; }
    if (!rc) {
        bn_wbuf b;
        bn_wbuf_init(&b);
        if (bn_soundpack_write(ent, n, &b) != 0) { fprintf(stderr, "%s: cannot encode (bad volume or length?)\n", out); rc = 1; }
        else if (bn_file_write(out, b.data, b.size) != 0) { fprintf(stderr, "%s: cannot write\n", out); rc = 1; }
        else printf("%s: %d entries, %ld bytes\n", out, (int)n, (long)b.size);
        bn_wbuf_free(&b);
    }
    for (int32_t i = 0; i < n; ++i) free(bufs[i]);
    return rc;
}

static int cmd_list(const char *path)
{
    size_t size = 0;
    uint8_t *d = bn_file_read(path, &size);
    if (!d) { fprintf(stderr, "%s: cannot read\n", path); return 1; }
    bn_soundbank bank;
    memset(&bank, 0, sizeof bank);
    char err[256];
    if (bn_soundbank_load_pack(&bank, d, size, err, sizeof err)) { fprintf(stderr, "%s: %s\n", path, err); free(d); return 1; }
    for (int32_t k = 0; k < NNAMES; ++k) {
        const bn_sample *s = &bank.sfx[k_names[k].id];
        if (s->len) printf("  sfx   %-14s %6.2f s  volume %3d\n", k_names[k].name, (double)s->len / BN_SFX_RATE, (int)s->volume);
    }
    for (int32_t k = 0; k < BN_MUSIC_TRACKS; ++k)
        if (bank.music[k].len) printf("  music %-2d             %6.1f s  volume %3d\n", (int)k, (double)bank.music[k].len / BN_SFX_RATE,
                                      (int)bank.music[k].volume);
    printf("%s: %d sounds, %d music track(s), %.1f s in all, %ld bytes\n", path, (int)bank.pack_sounds, (int)bank.music_tracks,
           (double)bank.pack_samples / BN_SFX_RATE, (long)size);
    bn_soundbank_clear_packs(&bank);
    free(d);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "build")) return cmd_build(argv[2], argv[3]);
    if (argc == 3 && !strcmp(argv[1], "list")) return cmd_list(argv[2]);
    return usage();
}
