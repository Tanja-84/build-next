/*
 * bind.c — переназначение клавиш (bn_bind.h).
 */
#include "bn_bind.h"
#include <stdio.h>
#include <string.h>

static const struct { const char *name, *title; uint8_t keys[BN_BIND_KEYS]; } k_ctl[BN_CTL_COUNT] = {
    [BN_CTL_FORWARD]      = { "forward",        "Move forward",        { BN_K_A + 'W' - 'A', BN_K_UP } },
    [BN_CTL_BACK]         = { "back",           "Move back",           { BN_K_A + 'S' - 'A', BN_K_DOWN } },
    [BN_CTL_STRAFE_LEFT]  = { "strafe_left",    "Strafe left",         { BN_K_A } },
    [BN_CTL_STRAFE_RIGHT] = { "strafe_right",   "Strafe right",        { BN_K_A + 'D' - 'A' } },
    [BN_CTL_TURN_LEFT]    = { "turn_left",      "Turn left",           { BN_K_LEFT } },
    [BN_CTL_TURN_RIGHT]   = { "turn_right",     "Turn right",          { BN_K_RIGHT } },
    [BN_CTL_RUN]          = { "run",            "Run",                 { BN_K_SHIFT } },
    [BN_CTL_JUMP]         = { "jump",           "Jump",                { BN_K_SPACE } },
    [BN_CTL_CROUCH]       = { "crouch",         "Crouch",              { BN_K_A + 'C' - 'A' } },
    [BN_CTL_USE]          = { "use",            "Use (doors, levers)", { BN_K_A + 'E' - 'A' } },
    [BN_CTL_FIRE]         = { "fire",           "Fire",                { BN_K_MOUSE1, BN_K_CTRL } },
    [BN_CTL_JETPACK]      = { "jetpack",        "Jetpack",             { BN_K_A + 'J' - 'A' } },
    [BN_CTL_WEAPON1]      = { "weapon_1",       "Weapon 1: pistol",    { BN_K_0 + 1 } },
    [BN_CTL_WEAPON2]      = { "weapon_2",       "Weapon 2: launcher",  { BN_K_0 + 2 } },
    [BN_CTL_WEAPON3]      = { "weapon_3",       "Weapon 3: grenades",  { BN_K_0 + 3 } },
    [BN_CTL_WEAPON_NEXT]  = { "weapon_next",    "Next weapon",         { BN_K_A + 'Q' - 'A', BN_K_WHEEL_UP, BN_K_WHEEL_DOWN } },
    [BN_CTL_WEAPON_RELOAD]= { "reload",         "Reload (full: inspect)", { BN_K_A + 'R' - 'A' } },
    [BN_CTL_KICK]         = { "kick",           "Kick",                { BN_K_A + 'F' - 'A' } },
    [BN_CTL_WEAPON4]      = { "weapon_4",       "Weapon 4: BREACH-12 shotgun", { BN_K_0 + 4 } },
    [BN_CTL_WEAPON5]      = { "weapon_5",       "Weapon 5: VX-9 SMG",  { BN_K_0 + 5 } },
    [BN_CTL_WEAPON6]      = { "weapon_6",       "Weapon 6: GRD-7 rifle", { BN_K_0 + 6 } },
    [BN_CTL_WEAPON7]      = { "weapon_7",       "Weapon 7: KR-47",     { BN_K_0 + 7 } },
    [BN_CTL_WEAPON8]      = { "weapon_8",       "Weapon 8: LONGSHOT sniper", { BN_K_0 + 8 } },
    [BN_CTL_WEAPON9]      = { "weapon_9",       "Weapon 9: P-19 pistol", { BN_K_0 + 9 } },
    [BN_CTL_AIM]          = { "aim",            "Aim down sights (sniper: scope; blade: block)", { BN_K_MOUSE2 } },
    [BN_CTL_MELEE]        = { "melee",          "Melee weapon: machete, axe, back", { BN_K_A + 'V' - 'A', BN_K_0 } },
    [BN_CTL_LOOK_UP]      = { "look_up",        "Look up",             { BN_K_PGUP } },
    [BN_CTL_LOOK_DOWN]    = { "look_down",      "Look down",           { BN_K_PGDN } },
    [BN_CTL_LOOK_CENTER]  = { "look_center",    "Center view",         { BN_K_HOME } },
    [BN_CTL_QUICK_SAVE]   = { "quick_save",     "Quick save",          { BN_K_F6 } },
    [BN_CTL_QUICK_LOAD]   = { "quick_load",     "Quick load",          { BN_K_F7 } },
    [BN_CTL_RESOLUTION]   = { "resolution",     "Resolution (+Shift: GPU palette)", { BN_K_F4 } },
    [BN_CTL_FPS]          = { "fps_counter",    "Frame counter",       { BN_K_F8 } },
    [BN_CTL_VIEW]         = { "view",           "View: 3D, map, card", { BN_K_F3 } },
    [BN_CTL_FREE_CAMERA]  = { "free_camera",    "Free camera",         { BN_K_A + 'N' - 'A' } },
    [BN_CTL_TILT]         = { "tilt",           "Screen tilt",         { BN_K_A + 'T' - 'A' } },
    [BN_CTL_SCANLINES]    = { "scanlines",      "Scanlines",           { BN_K_F2 } },
    [BN_CTL_RELOAD]       = { "reload_scripts", "Reload scripts (development)", { BN_K_F5 } },
};

const char *bn_ctl_name(int32_t ctl) { return ctl >= 0 && ctl < BN_CTL_COUNT ? k_ctl[ctl].name : "?"; }
const char *bn_ctl_title(int32_t ctl) { return ctl >= 0 && ctl < BN_CTL_COUNT ? k_ctl[ctl].title : "?"; }

int32_t bn_ctl_by_name(const char *name)
{
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c) if (name && strcmp(name, k_ctl[c].name) == 0) return c;
    return -1;
}

int bn_bind_key_ok(int32_t key)
{
    return key > 0 && key < BN_K_COUNT && key != BN_K_ESC && key != BN_K_F11 && bn_key_name(key)[0] != '?';
}

void bn_bind_default(bn_bindings *b)
{
    memset(b, 0, sizeof *b);
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c) memcpy(b->key[c], k_ctl[c].keys, BN_BIND_KEYS);
}

int bn_bind_set(bn_bindings *b, int32_t ctl, const int32_t *keys, int32_t n)
{
    if (ctl < 0 || ctl >= BN_CTL_COUNT || n < 0 || n > BN_BIND_KEYS) return -1;
    uint8_t k[BN_BIND_KEYS] = { 0 };
    int32_t m = 0;
    for (int32_t i = 0; i < n; ++i) {
        if (!bn_bind_key_ok(keys[i])) return -1;
        int dup = 0;
        for (int32_t j = 0; j < m; ++j) dup |= k[j] == keys[i];
        if (!dup) k[m++] = (uint8_t)keys[i];
    }
    memcpy(b->key[ctl], k, BN_BIND_KEYS);
    return 0;
}

uint64_t bn_bind_eval(const bn_bindings *b, const uint32_t *held)
{
    uint64_t m = 0;
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c)
        for (int32_t i = 0; i < BN_BIND_KEYS && b->key[c][i]; ++i)
            if (bn_keyset_has(held, b->key[c][i])) { m |= BN_CTL_BIT(c); break; }
    return m;
}

int bn_bind_conflict(const bn_bindings *b, int32_t *key, int32_t *ctl_a, int32_t *ctl_b)
{
    for (int32_t a = 0; a < BN_CTL_COUNT; ++a)
        for (int32_t i = 0; i < BN_BIND_KEYS && b->key[a][i]; ++i)
            for (int32_t c = a + 1; c < BN_CTL_COUNT; ++c)
                for (int32_t j = 0; j < BN_BIND_KEYS && b->key[c][j]; ++j)
                    if (b->key[a][i] == b->key[c][j]) {
                        if (key) *key = b->key[a][i];
                        if (ctl_a) *ctl_a = a;
                        if (ctl_b) *ctl_b = c;
                        return 1;
                    }
    return 0;
}

void bn_bind_keys_text(const bn_bindings *b, int32_t ctl, char *out, uint32_t cap)
{
    if (!cap) return;
    out[0] = 0;
    if (ctl < 0 || ctl >= BN_CTL_COUNT) return;
    uint32_t n = 0;
    for (int32_t i = 0; i < BN_BIND_KEYS && b->key[ctl][i]; ++i) {
        const int w = snprintf(out + n, cap - n, "%s%s", i ? ", " : "", bn_key_name(b->key[ctl][i]));
        if (w < 0 || (uint32_t)w >= cap - n) break;
        n += (uint32_t)w;
    }
    if (!n) snprintf(out, cap, "none");
}
