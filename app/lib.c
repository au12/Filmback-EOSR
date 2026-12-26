/*
 * lib.c - text and numbers.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

int len(const char *s) { int n = 0; while (s[n]) n++; return n; }

int same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

int compare(const char *a, const char *b)
{
    while (*a && up(*a) == up(*b)) { a++; b++; }
    return up(*a) - up(*b);
}

void copy(char *to, const char *s, int room)
{
    int i;
    for (i = 0; i < room - 1 && s[i]; i++) to[i] = s[i];
    for (; i < room; i++) to[i] = 0;
}

/* A small printf: %s %c %d %u %x, a width, and zeros in front. Never writes
 * past room, and always ends the text. */
int put_list(char *out, int room, const char *f, va_list ap)
{
    int n = 0;
#define OUT(ch) do { if (n < room - 1) out[n++] = (char)(ch); } while (0)
    if (room < 1) return 0;
    for (; *f; f++) {
        char t[12]; int k = 0, zero = 0, wide = 0, minus = 0; uint32_t v; const char *s;
        if (*f != '%') { OUT(*f); continue; }
        f++;
        if (*f == '0') zero = 1;
        while (*f >= '0' && *f <= '9') wide = wide * 10 + *f++ - '0';
        switch (*f) {
        case 's':
            for (s = va_arg(ap, const char *); *s; s++, wide--) OUT(*s);
            while (wide-- > 0) OUT(' ');
            break;
        case 'c': OUT(va_arg(ap, int)); break;
        case 'd': case 'u': case 'x':
            v = va_arg(ap, uint32_t);
            if (*f == 'd' && (int32_t)v < 0) { minus = 1; v = 0u - v; }
            do {
                uint32_t b = *f == 'x' ? 16 : 10;
                t[k++] = "0123456789ABCDEF"[v % b]; v /= b;
            } while (v);
            if (minus && zero) OUT('-');
            while (wide-- > k + minus) OUT(zero ? '0' : ' ');
            if (minus && !zero) OUT('-');
            while (k) OUT(t[--k]);
            break;
        case 0: f--; break;
        default: OUT(*f);
        }
    }
    out[n] = 0;
    return n;
}

int put(char *out, int room, const char *f, ...)
{
    va_list ap; int n;
    va_start(ap, f);
    n = put_list(out, room, f, ap);
    va_end(ap);
    return n;
}

uint32_t crc32(const void *p, uint32_t n)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    const uint8_t *b = p; uint32_t c = ~0u;
    while (n--) { c ^= *b++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
    return ~c;
}
