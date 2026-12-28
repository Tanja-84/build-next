/* types.h — базовые типы прошивки. */
#ifndef TYPES_H
#define TYPES_H
typedef unsigned char u8;  typedef signed char s8;
typedef unsigned short u16; typedef signed short s16;
typedef unsigned int u32;  typedef signed int s32;
#define NULL ((void *)0)
#define ARRLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ABS(a) ((a) < 0 ? -(a) : (a))
#define INLINE static inline __attribute__((always_inline))
#define NOINLINE __attribute__((noinline))
#ifdef HOST
#include <string.h>
#else
void *memset(void *d, int c, unsigned long n); void *memcpy(void *d, const void *s, unsigned long n);
#endif
#endif
