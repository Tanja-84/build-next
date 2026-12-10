/*
 * bn_file.h — файлы по пути в UTF-8 (DEVLOG #054).
 *
 * Windows: fopen из msvcrt понимает путь в кодировке ANSI (на русской Windows — CP1251), а путь к программе
 * SDL отдаёт в UTF-8 — папка с русскими буквами (имя пользователя, «Загрузки») не открывалась, и режимы меню
 * с файлами рядом с программой (мод «Шагоход», журнал «уровень строится сам») не начинались. Здесь путь в
 * UTF-8 идёт в _wfopen; строка не в UTF-8 (аргументы командной строки — в ANSI) — в обычный fopen.
 * Остальные системы: обычные fopen, stat, mkdir.
 */
#ifndef BN_FILE_H
#define BN_FILE_H

#include <stdio.h>

FILE *bn_fopen(const char *path, const char *mode);
int   bn_path_exists(const char *path);      /* файл или каталог есть: 1 */
void  bn_mkdir(const char *path);             /* создать каталог (уже есть — ничего) */

#endif /* BN_FILE_H */
