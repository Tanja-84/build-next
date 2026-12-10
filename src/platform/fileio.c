/*
 * fileio.c — файлы по пути в UTF-8 (bn_file.h, DEVLOG #054).
 */
#include "bn_file.h"

#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#include <io.h>

/* UTF-8 → UTF-16; строка не в UTF-8 (ANSI из командной строки) — 0 */
static int widen(const char *s, wchar_t *out, int cap)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, cap) > 0;
}

FILE *bn_fopen(const char *path, const char *mode)
{
    wchar_t wp[1024], wm[16];
    if (widen(path, wp, 1024) && widen(mode, wm, 16)) return _wfopen(wp, wm);
    return fopen(path, mode);
}

int bn_path_exists(const char *path)
{
    wchar_t wp[1024];
    if (widen(path, wp, 1024)) return GetFileAttributesW(wp) != INVALID_FILE_ATTRIBUTES;
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

void bn_mkdir(const char *path)
{
    wchar_t wp[1024];
    if (widen(path, wp, 1024)) (void)_wmkdir(wp);
    else (void)_mkdir(path);
}
#else
#include <sys/stat.h>
#include <sys/types.h>

FILE *bn_fopen(const char *path, const char *mode) { return fopen(path, mode); }

int bn_path_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

void bn_mkdir(const char *path) { (void)mkdir(path, 0777); }
#endif
