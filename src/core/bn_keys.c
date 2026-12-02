/*
 * bn_keys.c — имена клавиш (bn_keys.h).
 */
#include "bn_keys.h"
#include <string.h>

static const char *const k_names[BN_K_COUNT] = {
    [BN_K_SPACE] = "SPACE", [BN_K_ENTER] = "ENTER", [BN_K_ESC] = "ESC", [BN_K_TAB] = "TAB",
    [BN_K_BACKSPACE] = "BACKSPACE", [BN_K_DELETE] = "DELETE", [BN_K_INSERT] = "INSERT", [BN_K_LEFT] = "LEFT",
    [BN_K_RIGHT] = "RIGHT", [BN_K_UP] = "UP", [BN_K_DOWN] = "DOWN", [BN_K_PGUP] = "PGUP", [BN_K_PGDN] = "PGDN",
    [BN_K_HOME] = "HOME", [BN_K_END] = "END", [BN_K_PLUS] = "PLUS", [BN_K_MINUS] = "MINUS", [BN_K_COMMA] = "COMMA",
    [BN_K_PERIOD] = "PERIOD", [BN_K_SLASH] = "SLASH", [BN_K_LBRACKET] = "LBRACKET", [BN_K_RBRACKET] = "RBRACKET",
    [BN_K_SEMICOLON] = "SEMICOLON", [BN_K_QUOTE] = "QUOTE", [BN_K_F1] = "F1", [BN_K_F2] = "F2", [BN_K_F3] = "F3",
    [BN_K_F4] = "F4", [BN_K_F5] = "F5", [BN_K_F6] = "F6", [BN_K_F7] = "F7", [BN_K_F8] = "F8", [BN_K_F9] = "F9",
    [BN_K_F10] = "F10", [BN_K_F11] = "F11", [BN_K_F12] = "F12", [BN_K_SHIFT] = "SHIFT", [BN_K_CTRL] = "CTRL",
    [BN_K_ALT] = "ALT", [BN_K_BACKQUOTE] = "BACKQUOTE", [BN_K_BACKSLASH] = "BACKSLASH", [BN_K_MOUSE1] = "MOUSE1",
    [BN_K_MOUSE2] = "MOUSE2", [BN_K_MOUSE3] = "MOUSE3", [BN_K_MOUSE4] = "MOUSE4", [BN_K_MOUSE5] = "MOUSE5",
    [BN_K_WHEEL_UP] = "WHEELUP", [BN_K_WHEEL_DOWN] = "WHEELDOWN",
};

const char *bn_key_name(int32_t key)
{
    static const char letters[] = "A\0B\0C\0D\0E\0F\0G\0H\0I\0J\0K\0L\0M\0N\0O\0P\0Q\0R\0S\0T\0U\0V\0W\0X\0Y\0Z";
    static const char digits[] = "0\0" "1\0" "2\0" "3\0" "4\0" "5\0" "6\0" "7\0" "8\0" "9";
    if (key >= BN_K_A && key <= BN_K_Z) return letters + 2 * (key - BN_K_A);
    if (key >= BN_K_0 && key <= BN_K_9) return digits + 2 * (key - BN_K_0);
    return key > 0 && key < BN_K_COUNT && k_names[key] ? k_names[key] : "?";
}

static int same_nocase(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b) {
        const char x = (char)(*a >= 'a' && *a <= 'z' ? *a - 'a' + 'A' : *a);
        if (x != *b) return 0;
    }
    return *a == *b;
}

int32_t bn_key_by_name(const char *name)
{
    if (!name || !name[0]) return BN_K_NONE;
    for (int32_t k = 1; k < BN_K_COUNT; ++k) {
        const char *n = bn_key_name(k);
        if (n[0] != '?' && same_nocase(name, n)) return k;
    }
    return BN_K_NONE;
}
