/*
 * cpu.h - the processor of the virtual EOS R: one Cortex-A9 that runs the same bytes as the
 * camera's, as far as the module for it uses them (ARMv5TE, no Thumb of its own).
 *
 * Time is counted in instructions, 285 million a second: that is what M-Film's logs from a
 * real EOS R come to. Every line of memory that isn't in its cache costs 0.36 us more, and
 * reading past the cache 1.2 us a word. So the times are good for comparing, and roughly
 * good for seconds.
 *
 * It is stricter than the real one. The program stops, and says where,
 *   - at a word that isn't at a round address
 *   - at any memory that isn't its own, unless somebody has allowed it
 *   - when it reads from its cache what something else has changed in the memory since, or
 *     past its cache what is only in there yet. A real one goes on with the wrong numbers.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef VR_CPU_H
#define VR_CPU_H

#include <stdint.h>
#include <stddef.h>

#define CPU_HZ     285000000ull
#define CPU_MS     (CPU_HZ / 1000)
#define LINE_COST  103                  /* 0.36 us                        */
#define PAST_READ  342                  /* 1.2 us                         */
#define PAST_WRITE 14

/* It has far more memory; these are the pieces that matter. Every address below 0x40000000
 * is seen a second time 0x40000000 higher, past the cache. */
#define LOW_N    0x02000000u
#define HIGH_AT  0x3B000000u            /* what Canon keeps for photos    */
#define HIGH_N   0x02000000u
#define PAST     0x40000000u

enum { CPU_TIME = 0,                    /* the time is up                 */
       CPU_OUT,                         /* the program calls something outside of itself */
       CPU_FAULT };                     /* see fault[]                    */

enum { LINE_DIRTY = 1, LINE_OLD = 2 };  /* OLD: the memory has changed behind it */

typedef struct {
    uint32_t tag[4];                    /* the line's address; 1: empty   */
    uint8_t  is[4], next, last;
} cpu_set;

typedef struct { uint32_t lo, n; int write; } cpu_room;

typedef struct cpu {
    uint32_t r[16];                     /* r[15] is the next instruction  */
    uint32_t n, z, c, v, q, mode;       /* z holds "is zero"; mode: the low byte of CPSR */
    uint64_t t;                         /* now                            */
    uint64_t insns, misses, code_misses, past;
    uint8_t  *low, *high;
    cpu_set  dc[256], ic[256];          /* 32 KB each                     */
    uint32_t ic_last;
    uint32_t code_lo, code_hi;          /* the program                    */

    /* where it may read and write; anywhere else, this is asked */
    cpu_room room[6];
    int      (*may)(void *ctx, uint32_t a, int n, int write);
    void     *ctx;

    char     fault[200];
    uint64_t off_at, off_most;          /* since when nobody else could run, and the longest; */
    uint32_t off_who;                   /* where that ended               */
    uint64_t *prof;                     /* time spent at each instruction, or NULL */
} cpu;

int      cpu_init(cpu *c);
void     cpu_free(cpu *c);
int      cpu_run(cpu *c, uint64_t until);

/* the memory itself, whatever is in the cache; NULL: there is none */
uint8_t *cpu_at(const cpu *c, uint32_t a, uint32_t n);
uint32_t cpu_get(const cpu *c, uint32_t a);
void     cpu_put(cpu *c, uint32_t a, uint32_t v);

/* What Canon's functions do with memory for the program: the same as if it did it itself. 0: it may not */
uint8_t *cpu_reads(cpu *c, uint32_t a, uint32_t n);
uint8_t *cpu_writes(cpu *c, uint32_t a, uint32_t n);

/* Something else than the processor writes to memory, or reads from it */
void     cpu_behind(cpu *c, uint32_t a, uint32_t n);
int      cpu_dirty(const cpu *c, uint32_t a, uint32_t n);      /* lines of it that are only in the cache yet */
int      cpu_held(const cpu *c, uint32_t a, uint32_t n);       /* lines of it that are in the cache */
void     cpu_forget(cpu *c);                                    /* the cache is empty */

uint32_t cpu_cpsr(const cpu *c);
void     cpu_set_cpsr(cpu *c, uint32_t v);

#endif
