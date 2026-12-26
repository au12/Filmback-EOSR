/* The functions of string.h that the engine and the compiler ask for, without a C library.
 * GPL-2.0-or-later. Part of Filmback. */
#include <stdint.h>
#include <string.h>

void *memcpy(void *to, const void *from, size_t n) { __asm__ volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0" : : "r"(to), "r"(from), "r"(n) : "memory"); return to; }
void *memmove(void *to, const void *from, size_t n) { return memcpy(to, from, n); }
void *memset(void *p, int c, size_t n) { __asm__ volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.fill 0" : : "r"(p), "r"(c), "r"(n) : "memory"); return p; }
int memcmp(const void *a, const void *b, size_t n) { const uint8_t *p = a, *q = b; for (; n; n--, p++, q++) if (*p != *q) return *p - *q; return 0; }
