/*
 * cpu.c - the processor of the virtual EOS R. See cpu.h.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "cpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

void cpu_forget(cpu *c)
{
    int i, k;
    memset(c->dc, 0, sizeof c->dc); memset(c->ic, 0, sizeof c->ic);
    for (i = 0; i < 256; i++) for (k = 0; k < 4; k++) c->dc[i].tag[k] = c->ic[i].tag[k] = 1;
    c->ic_last = 1;
}

int cpu_init(cpu *c)
{
    memset(c, 0, sizeof *c);
    c->low = calloc(1, LOW_N); c->high = calloc(1, HIGH_N);
    c->mode = 0x13;
    cpu_forget(c);
    return !c->low || !c->high;
}

void cpu_free(cpu *c) { free(c->low); free(c->high); free(c->prof); memset(c, 0, sizeof *c); }

static uint32_t wrong(cpu *c, const char *what, uint32_t a, uint32_t pc)
{
    if (!c->fault[0]) snprintf(c->fault, sizeof c->fault, "%s %08x, at %08x (called from %08x)", what, a, pc, c->r[14]);
    return 0;
}

/* -------------------------------------------------------------- memory */

static inline uint8_t *place(const cpu *c, uint32_t p)
{
    if (LIKELY(p - HIGH_AT < HIGH_N)) return c->high + (p - HIGH_AT);
    if (LIKELY(p < LOW_N)) return c->low + p;
    return NULL;
}

uint8_t *cpu_at(const cpu *c, uint32_t a, uint32_t n)
{
    const uint32_t p = a & ~PAST;
    uint8_t *at = a >> 31 ? NULL : place(c, p);
    if (!at || (n && !place(c, p + n - 1))) return NULL;
    return at;
}

uint32_t cpu_get(const cpu *c, uint32_t a) { uint32_t v = 0; const uint8_t *p = cpu_at(c, a, 4); if (p) memcpy(&v, p, 4); return v; }
void cpu_put(cpu *c, uint32_t a, uint32_t v) { uint8_t *p = cpu_at(c, a, 4); if (p) memcpy(p, &v, 4); }       /* their own code writes through the same cache */

static inline cpu_set *set_of(const cpu *c, uint32_t p) { return (cpu_set *)&c->dc[p >> 5 & 255]; }
static inline int way_of(const cpu_set *s, uint32_t tag)
{
    int k = s->last;
    if (LIKELY(s->tag[k] == tag)) return k;
    for (k = 0; k < 4; k++) if (s->tag[k] == tag) return k;
    return -1;
}

/* the processor uses a line: it comes into the cache, if it isn't there */
static inline void line(cpu *c, uint32_t p, int write, uint32_t pc)
{
    cpu_set *s = set_of(c, p); const uint32_t tag = p & ~31u; int k = way_of(s, tag);
    if (UNLIKELY(k < 0)) {
        k = s->next; s->next = (uint8_t)((k + 1) & 3);
        s->tag[k] = tag; s->is[k] = 0;
        c->t += LINE_COST; c->misses++;
    }
    s->last = (uint8_t)k;
    if (UNLIKELY(s->is[k] & LINE_OLD)) wrong(c, "it uses what is in the cache, but the memory has changed since:", p, pc);
    if (write) s->is[k] |= LINE_DIRTY;
}

static inline int allowed(cpu *c, uint32_t a, int n, int write)
{
    int i;
    for (i = 0; i < 6; i++) if (LIKELY(a - c->room[i].lo < c->room[i].n)) { if (!write || c->room[i].write) return 1; break; }
    return c->may && c->may(c->ctx, a, n, write);
}

static inline uint32_t ld(cpu *c, uint32_t a, int size, uint32_t pc)
{
    const uint32_t p = a & ~PAST; const uint8_t *at; uint32_t v;
    if (UNLIKELY(a & (uint32_t)(size - 1))) return wrong(c, "it reads a word that isn't at a round address:", a, pc);
    if (UNLIKELY(a >> 31) || !(at = place(c, p))) return wrong(c, "it reads where there is no memory:", a, pc);
    if (UNLIKELY(!allowed(c, a, size, 0))) return wrong(c, "it reads what isn't its own:", a, pc);
    if (LIKELY(!(a & PAST))) line(c, p, 0, pc);
    else {
        const cpu_set *s = set_of(c, p); const int k = way_of(s, p & ~31u);
        if (UNLIKELY(k >= 0 && s->is[k] & LINE_DIRTY)) return wrong(c, "it reads past the cache what is only in the cache yet:", a, pc);
        c->t += PAST_READ; c->past++;
    }
    if (size == 4) { memcpy(&v, at, 4); return v; }
    if (size == 2) return (uint32_t)(at[0] | at[1] << 8);
    return at[0];
}

static inline void st(cpu *c, uint32_t a, uint32_t v, int size, uint32_t pc)
{
    const uint32_t p = a & ~PAST; uint8_t *at;
    if (UNLIKELY(a & (uint32_t)(size - 1))) { wrong(c, "it writes a word that isn't at a round address:", a, pc); return; }
    if (UNLIKELY(a >> 31) || !(at = place(c, p))) { wrong(c, "it writes where there is no memory:", a, pc); return; }
    if (UNLIKELY(!allowed(c, a, size, 1))) { wrong(c, "it writes to what isn't its own:", a, pc); return; }
    if (LIKELY(!(a & PAST))) line(c, p, 1, pc);
    else {
        cpu_set *s = set_of(c, p); const int k = way_of(s, p & ~31u);
        if (UNLIKELY(k >= 0)) { if (s->is[k] & LINE_DIRTY) { wrong(c, "it writes past the cache what is in the cache, too:", a, pc); return; } s->is[k] |= LINE_OLD; }
        c->t += PAST_WRITE; c->past++;
    }
    memcpy(at, &v, (size_t)size);
}

static uint8_t *whole(cpu *c, uint32_t a, uint32_t n, int write)
{
    uint32_t p; uint8_t *at = cpu_at(c, a, n);
    if (!n) return at;
    if (!at) { wrong(c, "one of Canon's functions gets an address without memory:", a, c->r[14]); return NULL; }
    for (p = a; p < a + n; p++) {
        if ((p == a || !(p & 31)) && !(a & PAST)) line(c, p, write, c->r[14]);
        if (!allowed(c, p, 1, write)) { wrong(c, "one of Canon's functions gets memory that isn't the program's:", p, c->r[14]); return NULL; }
    }
    return at;
}
uint8_t *cpu_reads(cpu *c, uint32_t a, uint32_t n) { return whole(c, a, n, 0); }
uint8_t *cpu_writes(cpu *c, uint32_t a, uint32_t n) { return whole(c, a, n, 1); }

void cpu_behind(cpu *c, uint32_t a, uint32_t n)
{
    int i, k; const uint32_t p = a & ~PAST;
    for (i = 0; i < 256; i++) for (k = 0; k < 4; k++) if (c->dc[i].tag[k] != 1 && c->dc[i].tag[k] + 31 >= p && c->dc[i].tag[k] < p + n) {
        /* a line that is dirty holds something newer than what has been written now, and will write it back */
        c->dc[i].is[k] |= LINE_OLD;
    }
}

static int lines(const cpu *c, uint32_t a, uint32_t n, int is)
{
    int i, k, sum = 0; const uint32_t p = a & ~PAST;
    for (i = 0; i < 256; i++) for (k = 0; k < 4; k++) sum += c->dc[i].tag[k] != 1 && c->dc[i].tag[k] + 31 >= p && c->dc[i].tag[k] < p + n && (!is || c->dc[i].is[k] & is);
    return sum;
}
int cpu_dirty(const cpu *c, uint32_t a, uint32_t n) { return lines(c, a, n, LINE_DIRTY); }
int cpu_held(const cpu *c, uint32_t a, uint32_t n) { return lines(c, a, n, 0); }

/* -------------------------------------------------------------- status */

uint32_t cpu_cpsr(const cpu *c) { return c->n << 31 | c->z << 30 | c->c << 29 | c->v << 28 | c->q << 27 | c->mode; }
void cpu_set_cpsr(cpu *c, uint32_t v) { c->n = v >> 31; c->z = v >> 30 & 1; c->c = v >> 29 & 1; c->v = v >> 28 & 1; c->q = v >> 27 & 1; c->mode = v & 0xFF; }

static inline int holds(const cpu *c, uint32_t cond)
{
    switch (cond) {
    case 0:  return (int)c->z;
    case 1:  return !c->z;
    case 2:  return (int)c->c;
    case 3:  return !c->c;
    case 4:  return (int)c->n;
    case 5:  return !c->n;
    case 6:  return (int)c->v;
    case 7:  return !c->v;
    case 8:  return c->c && !c->z;
    case 9:  return !c->c || c->z;
    case 10: return c->n == c->v;
    case 11: return c->n != c->v;
    case 12: return !c->z && c->n == c->v;
    case 13: return c->z || c->n != c->v;
    default: return 1;
    }
}

/* one line of the cache, by its address: c7, c14, 1 writes it back and throws it out; c10 only the first, c6 only the second */
static void cache_line(cpu *c, uint32_t crm, uint32_t a, uint32_t pc)
{
    cpu_set *s; int k;
    if (a >> 30) { wrong(c, "it cleans an address that the cache doesn't know:", a, pc); return; }
    if (!allowed(c, a, 1, 1)) { wrong(c, "it cleans what isn't its own:", a, pc); return; }
    s = set_of(c, a); k = way_of(s, a & ~31u);
    if (k < 0) return;
    if (crm == 6 && s->is[k] & LINE_DIRTY) { wrong(c, "it throws away what is only in the cache yet:", a, pc); return; }
    if (crm != 6 && (s->is[k] & (LINE_DIRTY | LINE_OLD)) == (LINE_DIRTY | LINE_OLD)) { wrong(c, "what was in the cache goes over what is newer in the memory:", a, pc); return; }
    if (s->is[k] & LINE_DIRTY) c->t += LINE_COST / 3;
    s->is[k] &= (uint8_t)~LINE_DIRTY;
    if (crm != 10) { s->tag[k] = 1; s->is[k] = 0; }
}

/* ------------------------------------------------------------- decoding */

enum { I_UND, I_DPI, I_DPR, I_DPS, I_MUL, I_MULL, I_SMUL, I_QADD, I_CLZ, I_REV, I_BX, I_MRS, I_MSR, I_LDST, I_LDSTH, I_LDM, I_B, I_CP };
static uint8_t kind[4096];

static void kinds(void)
{
    uint32_t k;
    if (kind[0]) return;
    for (k = 0; k < 4096; k++) {
        const uint32_t hi = k >> 4, lo = k & 15; uint32_t op = I_UND;
        if (hi < 0x20) {
            if (lo == 9) { if (hi < 4) op = I_MUL; else if (hi >= 8 && hi < 16) op = I_MULL; }
            else if ((lo & 9) == 9) op = I_LDSTH;           /* halves, signed, double */
            else if ((hi & 0x19) == 0x10) {
                if (!lo) op = hi & 2 ? I_MSR : I_MRS;
                else if (lo == 1) op = hi == 0x12 ? I_BX : hi == 0x16 ? I_CLZ : I_UND;
                else if (lo == 3 && hi == 0x12) op = I_BX;
                else if (lo == 5) op = I_QADD;
                else if (lo & 8) op = I_SMUL;
            } else op = lo & 1 ? I_DPS : I_DPR;
        } else if (hi < 0x40) op = hi == 0x32 || hi == 0x36 ? I_MSR : hi == 0x30 || hi == 0x34 ? I_UND : I_DPI;
        else if (hi < 0x80) op = hi == 0x6B && (lo == 3 || lo == 11) ? I_REV : hi >= 0x60 && lo & 1 ? I_UND : I_LDST;        /* of what is newer than ARMv5 only rev and rev16 */
        else if (hi < 0xA0) op = I_LDM;
        else if (hi < 0xC0) op = I_B;
        else if (hi >= 0xE0 && hi < 0xF0) op = I_CP;
        kind[k] = (uint8_t)op;
    }
}

static inline uint32_t shifted(const cpu *c, uint32_t v, uint32_t how, uint32_t n, uint32_t *co)
{
    switch (how) {
    case 0:
        if (LIKELY(!n)) { *co = c->c; return v; }
        *co = v >> (32 - n) & 1; return v << n;
    case 1:
        if (!n) { *co = v >> 31; return 0; }
        *co = v >> (n - 1) & 1; return v >> n;
    case 2:
        if (!n) { *co = v >> 31; return (uint32_t)((int32_t)v >> 31); }
        *co = v >> (n - 1) & 1; return (uint32_t)((int32_t)v >> n);
    default:
        if (!n) { *co = v & 1; return c->c << 31 | v >> 1; }
        *co = v >> (n - 1) & 1; return v >> n | v << (32 - n);
    }
}

static uint32_t shifted_by(const cpu *c, uint32_t v, uint32_t how, uint32_t n, uint32_t *co)
{
    n &= 0xFF;
    if (!n) { *co = c->c; return v; }
    switch (how) {
    case 0:
        if (n < 32) { *co = v >> (32 - n) & 1; return v << n; }
        *co = n == 32 ? v & 1 : 0; return 0;
    case 1:
        if (n < 32) { *co = v >> (n - 1) & 1; return v >> n; }
        *co = n == 32 ? v >> 31 : 0; return 0;
    case 2:
        if (n < 32) { *co = v >> (n - 1) & 1; return (uint32_t)((int32_t)v >> n); }
        *co = v >> 31; return (uint32_t)((int32_t)v >> 31);
    default:
        n &= 31;
        if (!n) { *co = v >> 31; return v; }
        *co = v >> (n - 1) & 1; return v >> n | v << (32 - n);
    }
}

static int32_t held(cpu *c, int64_t v)
{
    if (v > INT32_MAX) { c->q = 1; return INT32_MAX; }
    if (v < INT32_MIN) { c->q = 1; return INT32_MIN; }
    return (int32_t)v;
}

/* ------------------------------------------------------------- running */

#define REG(i) ((i) == 15 ? pc + 8 : c->r[i])

int cpu_run(cpu *c, uint64_t until)
{
    kinds();
    while (c->t < until) {
        const uint32_t pc = c->r[15]; const uint64_t from = c->t; uint32_t in, cond, rn, rd;
        if (UNLIKELY(pc - c->code_lo >= c->code_hi - c->code_lo)) return CPU_OUT;
        if (UNLIKELY(pc & 3)) { wrong(c, "a jump to", pc, pc); return CPU_FAULT; }
        if ((pc ^ c->ic_last) & ~31u) {
            const uint32_t tag = pc & ~31u; cpu_set *s = &c->ic[pc >> 5 & 255];
            c->ic_last = tag;
            if (s->tag[0] != tag && s->tag[1] != tag && s->tag[2] != tag && s->tag[3] != tag) {
                s->tag[s->next] = tag; s->next = (uint8_t)((s->next + 1) & 3);
                c->t += LINE_COST; c->code_misses++;
            }
        }
        memcpy(&in, c->low + pc, 4);
        c->r[15] = pc + 4;
        c->insns++; c->t++;
        cond = in >> 28;
        if (UNLIKELY(cond != 14)) {
            if (cond == 15) {
                if ((in & 0x0D70F000u) == 0x0550F000u || in == 0xF57FF04Fu) goto next;         /* pld, dsb */
                wrong(c, "an instruction that nobody expected:", in, pc);
                return CPU_FAULT;
            }
            if (!holds(c, cond)) goto next;
        }
        rn = in >> 16 & 15; rd = in >> 12 & 15;
        switch (kind[(in >> 16 & 0xFF0) | (in >> 4 & 15)]) {

        case I_DPI: case I_DPR: case I_DPS: {
            const uint32_t what = in >> 21 & 15, flags = in >> 20 & 1, how = kind[(in >> 16 & 0xFF0) | (in >> 4 & 15)]; uint32_t a, b, r, co;
            if (how == I_DPI) {
                const uint32_t rot = in >> 7 & 30;
                b = in & 0xFF; co = c->c;
                if (rot) { b = b >> rot | b << (32 - rot); co = b >> 31; }
                a = REG(rn);
            } else if (how == I_DPR) { b = shifted(c, REG(in & 15), in >> 5 & 3, in >> 7 & 31, &co); a = REG(rn); }
            else {
                b = shifted_by(c, (in & 15) == 15 ? pc + 12 : c->r[in & 15], in >> 5 & 3, c->r[in >> 8 & 15], &co);
                a = rn == 15 ? pc + 12 : c->r[rn];
            }
            switch (what) {
            case 0: case 8:  r = a & b; break;
            case 1: case 9:  r = a ^ b; break;
            case 2: case 10: r = a - b; if (flags) { co = a >= b; c->v = ((a ^ b) & (a ^ r)) >> 31; } break;
            case 3:          r = b - a; if (flags) { co = b >= a; c->v = ((a ^ b) & (b ^ r)) >> 31; } break;
            case 4: case 11: r = a + b; if (flags) { co = r < a; c->v = (~(a ^ b) & (a ^ r)) >> 31; } break;
            case 5: { const uint64_t t = (uint64_t)a + b + c->c; r = (uint32_t)t; if (flags) { co = (uint32_t)(t >> 32); c->v = (~(a ^ b) & (a ^ r)) >> 31; } break; }
            case 6: { const uint64_t t = (uint64_t)a - b - (1 - c->c); r = (uint32_t)t; if (flags) { co = t >> 32 ? 0 : 1; c->v = ((a ^ b) & (a ^ r)) >> 31; } break; }
            case 7: { const uint64_t t = (uint64_t)b - a - (1 - c->c); r = (uint32_t)t; if (flags) { co = t >> 32 ? 0 : 1; c->v = ((a ^ b) & (b ^ r)) >> 31; } break; }
            case 12: r = a | b; break;
            case 13: r = b; break;
            case 14: r = a & ~b; break;
            default: r = ~b; break;
            }
            if (flags) {
                if (UNLIKELY(rd == 15 && (what < 8 || what > 11))) { wrong(c, "a return from an exception", in, pc); return CPU_FAULT; }
                c->n = r >> 31; c->z = r == 0; c->c = co;
            }
            if (what < 8 || what > 11) c->r[rd] = r;
            break;
        }

        case I_MUL: {
            uint32_t r = c->r[in & 15] * c->r[in >> 8 & 15];
            if (in & 1u << 21) r += c->r[rd];
            if (in & 1u << 20) { c->n = r >> 31; c->z = r == 0; }
            c->r[rn] = r;
            break;
        }
        case I_MULL: {
            const uint32_t a = c->r[in & 15], b = c->r[in >> 8 & 15];
            uint64_t r = in & 1u << 22 ? (uint64_t)((int64_t)(int32_t)a * (int32_t)b) : (uint64_t)a * b;
            if (in & 1u << 21) r += (uint64_t)c->r[rn] << 32 | c->r[rd];
            if (in & 1u << 20) { c->n = (uint32_t)(r >> 63); c->z = r == 0; }
            c->r[rd] = (uint32_t)r; c->r[rn] = (uint32_t)(r >> 32);
            break;
        }
        case I_SMUL: {
            const uint32_t what = in >> 21 & 3, a = c->r[in & 15], b = c->r[in >> 8 & 15]; const int32_t y = in & 0x40 ? (int32_t)b >> 16 : (int16_t)b;
            if (what == 1) {                            /* smlaw, smulw */
                int32_t r = (int32_t)(((int64_t)(int32_t)a * y) >> 16);
                if (!(in & 0x20)) { const int64_t t = (int64_t)r + (int32_t)c->r[rd]; if (t != (int32_t)t) c->q = 1; r = (int32_t)t; }
                c->r[rn] = (uint32_t)r;
            } else {
                const int32_t x = in & 0x20 ? (int32_t)a >> 16 : (int16_t)a; int32_t p = x * y;
                if (what == 2) { const uint64_t sum = ((uint64_t)c->r[rn] << 32 | c->r[rd]) + (uint64_t)(int64_t)p; c->r[rd] = (uint32_t)sum; c->r[rn] = (uint32_t)(sum >> 32); }
                else {
                    if (!what) { const int64_t t = (int64_t)p + (int32_t)c->r[rd]; if (t != (int32_t)t) c->q = 1; p = (int32_t)t; }
                    c->r[rn] = (uint32_t)p;
                }
            }
            break;
        }
        case I_QADD: {
            const uint32_t what = in >> 21 & 3; const int32_t a = (int32_t)c->r[in & 15]; int32_t b = (int32_t)c->r[rn];
            if (what & 2) b = held(c, (int64_t)b * 2);
            c->r[rd] = (uint32_t)(what & 1 ? held(c, (int64_t)a - b) : held(c, (int64_t)a + b));
            break;
        }
        case I_CLZ: { const uint32_t v = c->r[in & 15]; c->r[rd] = v ? (uint32_t)__builtin_clz(v) : 32u; break; }

        case I_REV: { const uint32_t v = __builtin_bswap32(c->r[in & 15]); c->r[rd] = in & 0x80 ? v << 16 | v >> 16 : v; break; }

        case I_BX: {
            const uint32_t to = REG(in & 15);
            if (in & 0x20) c->r[14] = pc + 4;
            if (UNLIKELY(to & 1 && to - c->code_lo < c->code_hi - c->code_lo)) { wrong(c, "it calls itself as Thumb:", to, pc); return CPU_FAULT; }
            c->r[15] = to & ~1u;
            break;
        }
        case I_MRS: c->r[rd] = cpu_cpsr(c); break;
        case I_MSR: {
            uint32_t v, m = 0;
            if (in & 1u << 22) { wrong(c, "it writes SPSR", in, pc); return CPU_FAULT; }
            if (in & 1u << 25) { const uint32_t rot = in >> 7 & 30; v = in & 0xFF; if (rot) v = v >> rot | v << (32 - rot); } else v = c->r[in & 15];
            if (in & 1u << 16) m |= 0x000000FFu;
            if (in & 1u << 19) m |= 0xFF000000u;
            v = (cpu_cpsr(c) & ~m) | (v & m);
            if ((v & 0x3F) != 0x13) { wrong(c, "it changes the processor's mode", v, pc); return CPU_FAULT; }
            if (!(c->mode & 0x80) && v & 0x80) c->off_at = c->t;
            if (c->mode & 0x80 && !(v & 0x80) && c->t - c->off_at > c->off_most) { c->off_most = c->t - c->off_at; c->off_who = c->r[14]; }
            cpu_set_cpsr(c, v);
            if (in & 1u << 16) { c->t += 10; if (!(v & 0x80)) return CPU_TIME; }        /* somebody else may have been waiting for that */
            break;
        }

        case I_LDST: {
            const uint32_t base = REG(rn), before = in & 1u << 24; const int size = in & 1u << 22 ? 1 : 4; uint32_t off, a, co;
            off = in & 1u << 25 ? shifted(c, c->r[in & 15], in >> 5 & 3, in >> 7 & 31, &co) : in & 0xFFF;
            if (!(in & 1u << 23)) off = 0u - off;
            a = before ? base + off : base;
            if (in & 1u << 20) {
                const uint32_t v = ld(c, a, size, pc);
                if (!before || in & 1u << 21) c->r[rn] = base + off;
                if (UNLIKELY(rd == 15)) { if (v & 1 && v - c->code_lo < c->code_hi - c->code_lo) wrong(c, "it goes on as Thumb at", v, pc); c->r[15] = v & ~1u; }
                else c->r[rd] = v;
            } else {
                st(c, a, rd == 15 ? pc + 12 : c->r[rd], size, pc);
                if (!before || in & 1u << 21) c->r[rn] = base + off;
            }
            if (UNLIKELY(c->fault[0])) return CPU_FAULT;
            break;
        }
        case I_LDSTH: {
            const uint32_t how = in >> 5 & 3, base = REG(rn), before = in & 1u << 24, load = in & 1u << 20; uint32_t off, a;
            off = in & 1u << 22 ? (in >> 4 & 0xF0) | (in & 15) : c->r[in & 15];
            if (!(in & 1u << 23)) off = 0u - off;
            a = before ? base + off : base;
            if (!load && how >= 2) {                    /* ldrd, strd */
                if (a & 7) { wrong(c, "a double word at an odd address:", a, pc); return CPU_FAULT; }
                if (how == 2) { const uint32_t v0 = ld(c, a, 4, pc), v1 = ld(c, a + 4, 4, pc); if (!before || in & 1u << 21) c->r[rn] = base + off; c->r[rd] = v0; c->r[rd + 1] = v1; }
                else { st(c, a, c->r[rd], 4, pc); st(c, a + 4, c->r[rd + 1], 4, pc); if (!before || in & 1u << 21) c->r[rn] = base + off; }
            } else if (load) {
                uint32_t v = ld(c, a, how == 2 ? 1 : 2, pc);
                if (how == 2) v = (uint32_t)(int32_t)(int8_t)v; else if (how == 3) v = (uint32_t)(int32_t)(int16_t)v;
                if (!before || in & 1u << 21) c->r[rn] = base + off;
                c->r[rd] = v;
            } else {
                st(c, a, c->r[rd], 2, pc);
                if (!before || in & 1u << 21) c->r[rn] = base + off;
            }
            if (UNLIKELY(c->fault[0])) return CPU_FAULT;
            break;
        }
        case I_LDM: {
            const uint32_t base = c->r[rn], n = 4u * (uint32_t)__builtin_popcount(in & 0xFFFF); uint32_t list = in & 0xFFFF, a, end;
            if (in & 1u << 22) { wrong(c, "a load of many with ^", in, pc); return CPU_FAULT; }
            if (in & 1u << 23) { a = base + (in & 1u << 24 ? 4 : 0); end = base + n; } else { end = base - n; a = end + (in & 1u << 24 ? 0 : 4); }
            if (in & 1u << 20) {
                if (in & 1u << 21) c->r[rn] = end;
                for (; list; list &= list - 1, a += 4) {
                    const int i = __builtin_ctz(list); const uint32_t v = ld(c, a, 4, pc);
                    if (i == 15) { if (v & 1 && v - c->code_lo < c->code_hi - c->code_lo) wrong(c, "it goes on as Thumb at", v, pc); c->r[15] = v & ~1u; }
                    else c->r[i] = v;
                }
            } else {
                for (; list; list &= list - 1, a += 4) { const int i = __builtin_ctz(list); st(c, a, i == 15 ? pc + 12 : c->r[i], 4, pc); }
                if (in & 1u << 21) c->r[rn] = end;
            }
            if (UNLIKELY(c->fault[0])) return CPU_FAULT;
            break;
        }
        case I_B:
            if (in & 1u << 24) c->r[14] = pc + 4;
            c->r[15] = pc + 8 + (uint32_t)((int32_t)(in << 8) >> 6);
            break;

        case I_CP: {
            const uint32_t crm = in & 15, op2 = in >> 5 & 7;
            if ((in >> 8 & 15) != 15 || !(in & 0x10) || in & 1u << 20 || rn != 7 || op2 != 1 || (crm != 14 && crm != 10 && crm != 6)) { wrong(c, "it asks the processor for something that nobody expected:", in, pc); return CPU_FAULT; }
            cache_line(c, crm, c->r[rd], pc);
            c->t += 4;
            if (UNLIKELY(c->fault[0])) return CPU_FAULT;
            break;
        }
        default:
            wrong(c, "an instruction that nobody expected:", in, pc);
            return CPU_FAULT;
        }
next:
        if (UNLIKELY(c->prof != NULL)) c->prof[(pc - c->code_lo) >> 2] += c->t - from;
    }
    return CPU_TIME;
}
