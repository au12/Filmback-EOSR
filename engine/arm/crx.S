/*
 * crx.S - the loop that unpacks a raw, for the Cortex-A9 in a DIGIC 8.
 *
 * The same results as fb_crx_run_c in crx.c, in 41 instructions a sample. An
 * EOS R has 31 million of them in every photo: this is where a third of the time
 * goes.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .arch   armv7-a
        .arm
        .section .text.fb_render, "ax", %progbits

/* ------------------------------------------------------------------------
 * int fb_crx_run_arm(fb_bits *s, const uint16_t *up, uint16_t *to, int n)
 */
up      .req r0
to      .req r1
p       .req r2                         @ the stream
acc     .req r3                         @ its next bits, from the top
need    .req r4                         @ how many are missing to 16; below zero: how many more there are
k       .req r5
a       .req r6                         @ the sample to the left
m       .req r10                        @ how far it is from the one above to the next one
v       .req r11
t       .req r12
x       .req lr

/* One sample. b: the one above, c: the one to the left of that, d: to the right. */
.macro  SAMPLE  c, b, d
        ldrh    \d, [up], #2
        subs    m, \d, \b
        rsbmi   m, m, #0
        cmpeq   a, \b
        beq     8f                      @ all the same: a flat stretch may follow

        clz     v, acc
        add     t, v, k
        rsbs    x, t, #15
        blo     8f                      @ longer than what is there
        mov     acc, acc, lsl v
        rsb     x, k, #32
        mov     acc, acc, lsl #1        @ without the one that ends the zeros
        mov     v, v, lsl k
        orr     v, v, acc, lsr x
        mov     acc, acc, lsl k
        adcs    need, need, t           @ and one more: it left the carry set
        ldrhgt  t, [p], #2
        rev16gt t, t
        orrgt   acc, acc, t, lsl need
        subgt   need, need, #16

        /* the middle one of left, above, and left + above - corner */
        sub     x, a, \c
        sub     \c, \b, \c
        eors    t, \c, x
        addmi   x, a, \c                @ the corner is between the two
        movpl   x, a
        sub     t, \b, a
        eorspl  t, t, \c
        movpl   x, \b                   @ or the one that is farther from it

        movs    t, v, lsr #1
        mvncs   t, t                    @ 0 -1 1 -2 2 ...
        add     a, x, t
        strh    a, [to], #2

        /* longer or shorter codes from here on? */
        orr     v, v, #1
        add     v, v, m, lsl #1
        movs    x, v, lsr k
        subeq   k, k, #1
        cmp     x, #6
        addhs   k, k, #1
        cmp     x, #12
        addhs   k, k, #1
.endm

        .global fb_crx_run_arm
        .type   fb_crx_run_arm, %function
        .balign 32
fb_crx_run_arm:
        stmfd   sp!, {r0, r2, r4-r11, lr}
        ldr     r12, =0xAAAAAAAB
        umull   r12, lr, r3, r12        @ in steps of six
        mov     lr, lr, lsr #2
        add     lr, lr, lr, lsl #1
        add     lr, r2, lr, lsl #2      @ where to stop
        str     lr, [sp, #-8]!
        mov     r12, r0
        mov     up, r1
        mov     to, r2
        ldr     p, [r12]
        ldr     acc, [r12, #8]
        ldr     need, [r12, #12]
        ldr     k, [r12, #16]
        rsb     need, need, #0
        ldrh    r7, [up, #-2]
        ldrh    r8, [up], #2
        ldrh    a, [to, #-2]
        b       2f

        .balign 32
1:      SAMPLE  r7, r8, r9
        SAMPLE  r8, r9, r7
        SAMPLE  r9, r7, r8
        SAMPLE  r7, r8, r9
        SAMPLE  r8, r9, r7
        SAMPLE  r9, r7, r8
2:      ldr     x, [sp]
        cmp     to, x
        blo     1b

8:      add     sp, sp, #8
        ldmfd   sp!, {r7, r8}           @ the stream, and where the line began
        cmp     k, #15
        movgt   k, #15
        rsb     need, need, #0
        str     p, [r7]
        add     r7, r7, #8
        stmia   r7, {acc, need, k}
        sub     r0, to, r8
        mov     r0, r0, lsr #1
        ldmfd   sp!, {r4-r11, pc}
        .size   fb_crx_run_arm, . - fb_crx_run_arm
        .ltorg

        .section .note.GNU-stack, "", %progbits
