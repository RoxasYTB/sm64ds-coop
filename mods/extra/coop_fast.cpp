/* sm64ds-coop: faster equivalents of retail hot spots (a mods/extra file: no
   retail slot). Each one gives the same results as the function it takes
   over (same reads of its inputs, same writes, same order where it shows),
   with fewer instructions and memory accesses on the DS's ARM946E-S. They
   are hooked at run time (coop_fast_tick, every frame, from coop_actor_hooks:
   the function's first words checked, then a jump written over them). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "base_types.h"
#include "coop.h"
#include "nitro/os/os_cache_ops.h"
#include "nitro/os/os_cpu_mode.h"
#include "audio/audio_capture_effect.h"

static void coop_fast_hook(void *fn, void *to, const u32 *w, int n) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    for (i = 0; i < n; i++)
        if (f[i] != w[i])
            return;
    f[0] = COOP_ARM_LDR_PC_NEXT; /* ldr pc, [pc, #-4] */
    f[1] = (u32)to;
    DC_FlushRange((const void *)f, 8);
    IC_InvalidateRange((void *)f, 8);
}

static inline s32 coop_saturate_16(s32 v) {
    if (v != (s16)v)
        v = S16_MAX ^ (v >> 31);
    return v;
}

/* capture_effect_apply_surround, the stereo widener (sound capture effect kind 1, both
   capture buffers, ~3 % of the DS's time in every level): each sample i
   >= 2 gets d = L[i-2] - R[i-2] (the samples' values before this call)
   added to L and taken from R, saturated to 16 bits (retail's per-sign
   clamps are a saturation: L + d cannot go under -0x8000 when d >= 0, nor
   over 0x7fff when d < 0); samples 0 and 1 take the previous buffer's last
   two differences (saturated) from history. Retail goes a halfword at a
   time (4 loads, 2 stores a sample); here a word holds two samples and the
   two-sample lag is one word: one load and one store a word and channel.
   Buffers not word-aligned or shorter than 4 samples go the retail way. */
static void coop_widen_slow(s16 *left, s16 *right, unsigned int len, AudioCaptureEffect *ctx) {
    s32 carry[2];
    int n = len >> 1, i;
    for (i = 0; i < 2; i++)
        carry[i] = (s16)coop_saturate_16(left[i + n - 2] - right[i + n - 2]);
    for (i = n - 1; i >= 2; i--) {
        s32 d = left[i - 2] - right[i - 2];
        left[i] = (s16)coop_saturate_16(left[i] + d);
        right[i] = (s16)coop_saturate_16(right[i] - d);
    }
    for (i = 1; i >= 0; i--) {
        left[i] = (s16)coop_saturate_16(left[i] + ctx->work.history[i]);
        right[i] = (s16)coop_saturate_16(right[i] - ctx->work.history[i]);
    }
    for (i = 0; i < 2; i++)
        ctx->work.history[i] = carry[i];
}
/* coop_widen's words k = n-1 .. 1 (pL = &L[n-1], pR = &R[n-1], L0 = &L[0]; n >= 2):
   one lane's sum v (|v| < 2^17) taken as v << 14, doubled twice by QADD
   (saturating at 2^31) is sat16(v) << 16 exactly; the high lane's carries
   the low lane's bits >> 2 below (< 2^14: no boundary of 2^14 crossed),
   cut by the shifts. Unrolled twice (no register copies). */
#pragma push
#pragma thumb off
#pragma section ITCM begin /* (dead, ITCM: hot code, out of main RAM: no heap; of the 2,560 usable bytes, B's 1,152 in lean (1,088 in release), this lot's 1,280, 128 left) */
extern "C" asm void coop_widen_loop(u32 *pL, u32 *pR, u32 *L0) {
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    ldr     r3, [r0]
    ldr     r12, [r1]
L_loop:
    ldr     r4, [r0, #-4]
    ldr     r5, [r1, #-4]
    mov     r6, r4, lsl #16
    mov     r6, r6, asr #2
    mov     r7, r5, lsl #16
    sub     r6, r6, r7, asr #2
    mov     r7, r4, asr #16
    sub     r7, r7, r5, asr #16
    mov     r7, r7, lsl #14
    mov     r8, r3, lsl #16
    add     r8, r6, r8, asr #2
    add     r9, r7, r3, asr #2
    mov     r10, r12, lsl #16
    rsb     r10, r6, r10, asr #2
    rsb     r11, r7, r12, asr #2
    qadd    r8, r8, r8
    qadd    r9, r9, r9
    qadd    r10, r10, r10
    qadd    r11, r11, r11
    qadd    r8, r8, r8
    qadd    r9, r9, r9
    qadd    r10, r10, r10
    qadd    r11, r11, r11
    mov     r8, r8, lsr #16
    mov     r9, r9, lsr #16
    orr     r9, r8, r9, lsl #16
    mov     r10, r10, lsr #16
    mov     r11, r11, lsr #16
    orr     r11, r10, r11, lsl #16
    str     r9, [r0], #-4
    str     r11, [r1], #-4
    cmp     r0, r2
    beq     L_done
    ldr     r3, [r0, #-4]
    ldr     r12, [r1, #-4]
    mov     r6, r3, lsl #16
    mov     r6, r6, asr #2
    mov     r7, r12, lsl #16
    sub     r6, r6, r7, asr #2
    mov     r7, r3, asr #16
    sub     r7, r7, r12, asr #16
    mov     r7, r7, lsl #14
    mov     r8, r4, lsl #16
    add     r8, r6, r8, asr #2
    add     r9, r7, r4, asr #2
    mov     r10, r5, lsl #16
    rsb     r10, r6, r10, asr #2
    rsb     r11, r7, r5, asr #2
    qadd    r8, r8, r8
    qadd    r9, r9, r9
    qadd    r10, r10, r10
    qadd    r11, r11, r11
    qadd    r8, r8, r8
    qadd    r9, r9, r9
    qadd    r10, r10, r10
    qadd    r11, r11, r11
    mov     r8, r8, lsr #16
    mov     r9, r9, lsr #16
    orr     r9, r8, r9, lsl #16
    mov     r10, r10, lsr #16
    mov     r11, r11, lsr #16
    orr     r11, r10, r11, lsl #16
    str     r9, [r0], #-4
    str     r11, [r1], #-4
    cmp     r0, r2
    bne     L_loop
L_done:
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma section ITCM end
#ifdef __thumb /* (mwccarm -thumb: mods/extra in Thumb) */
/* (the Thumb trial, agent « code mort ») The 64-bit products of the Thumb code: Thumb-1 has no long
   multiply, so mwccarm -thumb calls _ll_mul and _ull_mul (its runtime library's, not linked here): a in
   r0:r1, b in r2:r3, the product in r0:r1 (its low 64 bits, the same signed or not). ARM, reached by BLX;
   the other registers and the flags kept. */
#pragma section ITCM begin /* (every fx32 product of the Thumb code: 65 calls) */
extern "C" asm long long _ll_mul(long long a, long long b) {
    stmdb   sp!, {r2, r3, r12}
    mul     r3, r0, r3
    mla     r1, r2, r1, r3
    umull   r12, r3, r0, r2
    add     r1, r1, r3
    mov     r0, r12
    ldmia   sp!, {r2, r3, r12}
    bx      lr
}
#pragma section ITCM end
extern "C" asm unsigned long long _ull_mul(unsigned long long a, unsigned long long b) {
    stmdb   sp!, {r2, r3, r12}
    mul     r3, r0, r3
    mla     r1, r2, r1, r3
    umull   r12, r3, r0, r2
    add     r1, r1, r3
    mov     r0, r12
    ldmia   sp!, {r2, r3, r12}
    bx      lr
}
#endif
#pragma pop
extern "C" void coop_widen(s16 *left, s16 *right, unsigned int len, AudioCaptureEffect *ctx) {
    if ((((u32)left | (u32)right | len) & 3) != 0 || len < 8) {
        coop_widen_slow(left, right, len, ctx);
    } else {
        u32 *L = (u32 *)left, *R = (u32 *)right;
        int k = (int)(len >> 2) - 1;
        u32 l = L[k], r = R[k];
        s32 c0 = coop_saturate_16((s32)(s16)l - (s16)r);
        s32 c1 = coop_saturate_16(((s32)l >> 16) - ((s32)r >> 16));
        s32 h0, h1;
        coop_widen_loop(&L[k], &R[k], L); /* (words k..1; word 0 left as it was) */
        l = L[0];
        r = R[0];
        h0 = ctx->work.history[0];
        h1 = ctx->work.history[1];
        L[0] = (u16)coop_saturate_16((s16)l + h0) | (u32)coop_saturate_16(((s32)l >> 16) + h1) << 16;
        R[0] = (u16)coop_saturate_16((s16)r - h0) | (u32)coop_saturate_16(((s32)r >> 16) - h1) << 16;
        ctx->work.history[0] = c0;
        ctx->work.history[1] = c1;
    }
    DC_FlushRange(left, len);
    DC_FlushRange(right, len);
}
static const u32 s_fast_w_widen[] = {0xe92d41f0u, 0xe24dd008u, 0xe1a04002u, 0xe1a05001u, 0xe1a020a4u, 0xe3a01000u};

/* every frame (coop_actor_hooks) */
extern "C" void coop_fast_tick(void) {
    static u8 hooked;
    OSIntrMode e;
    if (hooked)
        return;
    hooked = 1;
    e = OS_DisableInterrupts(); /* (the capture callback runs from an interrupt) */
    coop_fast_hook((void *)&capture_effect_apply_surround, (void *)&coop_widen, s_fast_w_widen, sizeof(s_fast_w_widen) / sizeof(s_fast_w_widen[0]));
    OS_RestoreInterrupts(e);
}
