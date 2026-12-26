/*
 * link.c - puts build/filmback.mo together as the camera does it.
 *
 *     qemu-arm -B 0x100000000 vrlink R_180.sym OUT filmback.mo
 *
 * Magic Lantern links its modules in the camera, with a small compiler that it brings along
 * (TCC), against the names in its own list. This program does that with the same code, the
 * same list and the real file, and writes down what the camera then has in its memory: OUT.bin,
 * and OUT.map with where it starts. The virtual EOS R runs that.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "libtcc.h"

#define PLACE 0x00D00000u               /* somewhere that the camera's own names don't use */

/* what Magic Lantern gives to TCC */
void *__mem_malloc(size_t n, unsigned flags, const char *file, unsigned line) { (void)flags; (void)file; (void)line; return malloc(n); }
void __mem_free(void *p) { free(p); }
void _tcc_exit(int code) { printf("its linker gives up: %d\n", code); exit(3); }
int _tcc_open(const char *path, int flags) { (void)flags; return open(path, O_RDONLY); }
int _tcc_read(int f, void *to, int n) { return read(f, to, n); }
int _tcc_close(int f) { return close(f); }
int _tcc_lseek(int f, int at, int from) { return lseek(f, at, from); }

/* memory at one address, from the system that runs this */
static void *memory_at(uint32_t at, uint32_t n)
{
    register long r7 __asm__("r7") = 192, r0 __asm__("r0") = (long)at, r1 __asm__("r1") = (long)n, r2 __asm__("r2") = 7, r3 __asm__("r3") = 0x32, r4 __asm__("r4") = -1, r5 __asm__("r5") = 0;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return (void *)r0;
}

int main(int argc, char **argv)
{
    TCCState *s = tcc_new(); FILE *f; char line[256], path[512]; int i, size, names = 0; uint8_t *const place = (uint8_t *)PLACE;
    if (argc < 4) return 2;
    if (memory_at(PLACE, 0x200000) != place) { printf("no memory at %x\n", (unsigned)PLACE); return 2; }
    tcc_set_options(s, "-nostdlib");
    if (!(f = fopen(argv[1], "r"))) { printf("cannot read %s\n", argv[1]); return 2; }
    while (fgets(line, sizeof line, f)) {
        unsigned at; char name[128];
        if (sscanf(line, "%x %127s", &at, name) == 2) { tcc_add_symbol(s, name, (void *)at); names++; }
    }
    fclose(f);
    for (i = 3; i < argc; i++) if (tcc_add_file(s, argv[i]) < 0) { printf("Magic Lantern's linker cannot load %s\n", argv[i]); return 1; }
    size = tcc_relocate(s, 0);
    if (size <= 0 || size > 0x200000 || tcc_relocate(s, place) < 0) { printf("Magic Lantern's linker cannot link it\n"); return 1; }
    snprintf(path, sizeof path, "%s.bin", argv[2]);
    if (!(f = fopen(path, "wb")) || fwrite(place, 1, (size_t)size, f) != (size_t)size || fclose(f)) return 2;
    snprintf(path, sizeof path, "%s.map", argv[2]);
    if (!(f = fopen(path, "w"))) return 2;
    fprintf(f, "%08x place\n%08x end\n", (unsigned)PLACE, (unsigned)PLACE + (unsigned)size);
    { static const char *const want[] = { "__module_info_filmback", "__module_cbr_filmback", "__module_strings_filmback" };
      for (i = 0; i < 3; i++) fprintf(f, "%08x %s\n", (unsigned)(uintptr_t)tcc_get_symbol(s, want[i]), want[i]); }
    fclose(f);
    printf("linked by Magic Lantern's own linker: %d bytes in the camera's memory, %d names of the camera's\n", size, names);
    return 0;
}
