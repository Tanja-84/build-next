/* замена стандартной string.h для сборки без библиотеки: эмулятору нужны только эти три */
#ifndef STRING_H
#define STRING_H
#include <stddef.h>
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
#endif
