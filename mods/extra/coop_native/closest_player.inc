/* coop_native.cpp's part: the nearest and farthest player, as retail scans them. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The nearest/farthest player: in a session, scanned in aid order (slot 0 is
   each console's own player, so a tie went to a different player on each). */
extern "C" char _ZN8dActor_c14closest_playerEv[];
extern "C" char _ZN8dActor_c25closest_non_vanish_playerEv[];
extern daPly_c *g_closest_player_cache, *g_farthest_player_cache;
extern "C" int g_farthest_player_dist, g_closest_player_dist;
#include "msl/msl_core.h"
static daPly_c *coop_closest_all(dActor_c *a, int novanish, const u8 *scan);
static const u8 s_scan_id[4] = {0, 1, 2, 3}; /* no session: slot order */
/* vec3_dist's square: the same s32 differences, the same 64-bit wrap */
static inline u64 coop_square(const FxVec3 *a, const FxVec3 *b) {
    s32 dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
    return (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
}
/* s <= t (both < 2^60): their rounded roots, (floor(sqrt(4x)) + 1) >> 1 =
   floor(sqrt(x) + 1/2), surely differ: sqrt(t) - sqrt(s) >= 1 when
   (t - s)^2 >= 4t, as sqrt(t) - sqrt(s) = (t - s) / (sqrt(t) + sqrt(s)) */
static inline int coop_square_apart(u64 s, u64 t) {
    u64 g = t - s;
    if ((u32)(g >> 32) != 0)
        return 1; /* (g^2 >= 2^64 > 4t) */
    return (u64)(u32)g * (u32)g >= 4 * t;
}
static daPly_c *coop_closest_n(daPly_c *const *pl, const u64 *sq, int c, u64 sn, u64 sf); /* (out of ITCM: ties) */
/* coop_closest_c (below, the reference: COOP_O1_VERIFY) in ARM asm, step for
   step: the same scan (COOP_HOT.scan: s_sync.scan's copy), the same squares
   (smull/smlal: the same 64-bit sums), the first least and first greatest
   square as its strict < / > keep them, then its two coop_square_apart loops:
   by index up to the nearest's / farthest's (its pl[i] != n stops there:
   pl[] holds each player once, a repeat would have the same square and be
   first), the same umull and 64-bit compares. The same stores (lzS, lzOn,
   g_farthest_player_cache, g_closest_player_cache) and the same calls for the rest:
   coop_closest_all (scan: the copy or s_scan_id), coop_closest_n (lzOn 0 first;
   mwcc's arguments: sn's low word in r3, its high word and sf on the stack).
   Frame: [sp] the call's words, +12 pl[4], +28 sq[4] (low, high), +60 a,
   +64 novanish. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#pragma push
#pragma thumb off
extern "C" asm daPly_c *coop_closest_a(dActor_c *a, int novanish) {
    ldr     r2, =g_closest_player_cache
    ldr     r3, [r2]
    cmp     r3, #0
    movne   r0, r3
    bxne    lr
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    sub     sp, sp, #68
    str     r0, [sp, #60]
    str     r1, [sp, #64]
    ldr     r12, =COOP_DTCM_HOT
    ldr     r4, =0x03020100
    ldrb    r2, [r12, #0]
    ldrb    r5, [r12, #1]
    cmp     r2, #0
    ldrne   r4, [r12, #0xfc]
    ldr     r11, =g_players
    ldr     r6, [r0, #0x5c]
    ldr     r7, [r0, #0x60]
    ldr     r8, [r0, #0x64]
    mov     r9, #0
    mov     r10, #4
CL_scan:
    and     r3, r4, #0xff
    mov     r4, r4, lsr #8
    ldr     lr, [r11, r3, lsl #2]
    cmp     lr, #0
    beq     CL_skip
    cmp     r1, #0
    beq     CL_vanok
    ldrb    r2, [lr, #0x6fb]
    cmp     r2, #0
    bne     CL_skip
CL_vanok:
    cmp     r5, #0
    beq     CL_take
    cmp     r3, #0
    beq     CL_take
    ldrb    r2, [r12, #0]
    cmp     r2, #0
    beq     CL_skip
    add     r2, r12, r3
    ldrb    r2, [r2, #9]
    cmp     r2, #0
    beq     CL_skip
CL_take:
    ldr     r3, [lr, #0x5c]
    sub     r3, r6, r3
    smull   r0, r2, r3, r3
    ldr     r3, [lr, #0x60]
    sub     r3, r7, r3
    smlal   r0, r2, r3, r3
    ldr     r3, [lr, #0x64]
    sub     r3, r8, r3
    smlal   r0, r2, r3, r3
    add     r3, sp, #12
    str     lr, [r3, r9, lsl #2]
    add     r3, sp, #28
    add     r3, r3, r9, lsl #3
    stmia   r3, {r0, r2}
    add     r9, r9, #1
CL_skip:
    subs    r10, r10, #1
    bne     CL_scan
    cmp     r9, #0
    beq     CL_all
    ldr     r0, [sp, #28]
    ldr     r1, [sp, #32]
    mov     r2, r0
    mov     r3, r1
    mov     r4, #0
    mov     r5, #0
    mov     r10, #1
CL_mm:
    cmp     r10, r9
    bge     CL_mmend
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    cmp     r7, r1
    cmpeq   r6, r0
    bhs     CL_mmf
    mov     r0, r6
    mov     r1, r7
    mov     r4, r10
    b       CL_mmn
CL_mmf:
    cmp     r7, r3
    cmpeq   r6, r2
    movhi   r2, r6
    movhi   r3, r7
    movhi   r5, r10
CL_mmn:
    add     r10, r10, #1
    b       CL_mm
CL_mmend:
    cmp     r3, #0x10000000
    bhs     CL_all
    mov     r10, #0
CL_v1:
    cmp     r10, r4
    bge     CL_v2s
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    subs    r8, r6, r0
    sbcs    r11, r7, r1
    bne     CL_v1n
    umull   r11, lr, r8, r8
    mov     r7, r7, lsl #2
    orr     r7, r7, r6, lsr #30
    cmp     lr, r7
    cmpeq   r11, r6, lsl #2
    blo     CL_n
CL_v1n:
    add     r10, r10, #1
    b       CL_v1
CL_v2s:
    mov     r10, #0
    mov     r8, r3, lsl #2
    orr     r8, r8, r2, lsr #30
CL_v2:
    cmp     r10, r5
    bge     CL_fast
    add     lr, sp, #28
    add     lr, lr, r10, lsl #3
    ldmia   lr, {r6, r7}
    subs    r6, r2, r6
    sbcs    r7, r3, r7
    bne     CL_v2n
    umull   r7, lr, r6, r6
    cmp     lr, r8
    cmpeq   r7, r2, lsl #2
    blo     CL_n
CL_v2n:
    add     r10, r10, #1
    b       CL_v2
CL_fast:
    ldr     r12, =COOP_DTCM_HOT
    str     r0, [r12, #0xc8]
    str     r1, [r12, #0xcc]
    mov     r6, #1
    strb    r6, [r12, #0xc4]
    add     lr, sp, #12
    ldr     r6, [lr, r4, lsl #2]
    ldr     r7, [lr, r5, lsl #2]
    ldr     r8, =g_farthest_player_cache
    str     r7, [r8]
    ldr     r8, =g_closest_player_cache
    str     r6, [r8]
    mov     r0, r6
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
CL_n:
    ldr     r12, =COOP_DTCM_HOT
    mov     r6, #0
    strb    r6, [r12, #0xc4]
    str     r1, [sp, #0]
    str     r2, [sp, #4]
    str     r3, [sp, #8]
    mov     r3, r0
    add     r0, sp, #12
    add     r1, sp, #28
    mov     r2, r9
    bl      coop_closest_n
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
CL_all:
    ldr     r12, =COOP_DTCM_HOT
    ldr     r2, =s_scan_id
    ldrb    r3, [r12, #0]
    cmp     r3, #0
    addne   r2, r12, #0xfc
    ldr     r0, [sp, #60]
    ldr     r1, [sp, #64]
    bl      coop_closest_all
    add     sp, sp, #68
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma pop
#pragma section ITCM end
#if COOP_O1_VERIFY
static daPly_c *coop_closest_c(dActor_c *a, int novanish) {
    daPly_c *n, *f, *pl[4];
    u64 sn, sf, sq[4];
    int i, c;
    const u8 *scan;
    if (g_closest_player_cache != 0)
        return g_closest_player_cache;
    scan = coop_native_running() ? COOP_HOT.scan : s_scan_id; /* (aid i's player: g_players[scan[i]]) */
    c = 0;
    for (i = 0; i < 4; i++) {
        daPly_c *p = g_players[scan[i]];
        u64 s;
        u32 sl = scan[i];
        if (p == 0 || (novanish && p->m_is_vanish) || (s_four && sl != 0 && !(COOP_HOT.run && COOP_HOT.mem[sl])))
            continue; /* (4 players: a console out of the session is not there; coop_sync_has_slot inline) */
        s = coop_square(&a->m_pos, &p->m_pos);
        pl[c] = p;
        sq[c] = s;
        if (c++ == 0) {
            n = f = p;
            sn = sf = s;
        } else if (s < sn) {
            sn = s;
            n = p;
        } else if (s > sf) {
            sf = s;
            f = p;
        }
    }
    /* none, or >= 2^60 apart (the root's s32 wraps): the old scan */
    if (c == 0 || (u32)(sf >> 32) >= 1u << 28)
        return coop_closest_all(a, novanish, scan);
    /* The rounded roots order the players as the squares do but for ties:
       nearest is the first of the least rounded root, farthest the first of
       the greatest. Every player listed before the least square's (sn) with
       its root surely rounded higher, and every one before the greatest's
       (sf) surely lower (coop_square_apart), and they are those two players, no
       root taken. Then the nearest's distance, g_closest_player_dist, is read by
       dist_to_c_player alone (hooked: coop_dist_to_c takes it then). */
    for (i = 0; i < c && pl[i] != n; i++)
        if (!coop_square_apart(sn, sq[i]))
            break;
    if (pl[i] == n) {
        for (i = 0; i < c && pl[i] != f; i++)
            if (!coop_square_apart(sq[i], sf))
                break;
        if (pl[i] == f) {
            COOP_HOT.lzS = sn;
            COOP_HOT.lzOn = 1;
            g_farthest_player_cache = f;
            return g_closest_player_cache = n;
        }
    }
    COOP_HOT.lzOn = 0; /* (g_farthest_player_dist, the farthest's distance, is never read: only the retail pair, hooked away) */
    return coop_closest_n(pl, sq, c, sn, sf);
}
#endif
static daPly_c *coop_closest_all(dActor_c *a, int novanish, const u8 *scan) {
    int i;
    COOP_HOT.lzOn = 0;
    g_closest_player_dist = S32_MAX;
    g_farthest_player_dist = (int)S32_MIN;
    for (i = 0; i < 4; i++) {
        daPly_c *p = g_players[scan[i]];
        s32 d;
        if (p == 0 || (novanish && p->m_is_vanish) || (s_four && !coop_sync_has_slot(scan[i])))
            continue;
        d = vec3_dist(&a->m_pos, &p->m_pos);
        if (d < g_closest_player_dist) {
            g_closest_player_dist = d;
            g_closest_player_cache = p;
        }
        if (d > g_farthest_player_dist) {
            g_farthest_player_dist = d;
            g_farthest_player_cache = p;
        }
    }
    return g_closest_player_cache;
}
/* Players whose roots may tie: two roots. The retail scan keeps the first
   (scan order) of the least rounded distance and the first of the greatest;
   rounded, d(s) = (floor(sqrt(4s)) + 1) >> 1 is <= dn exactly when
   4s < (2dn + 1)^2 and >= df exactly when 4s >= (2df - 1)^2 (df >= 1; df 0:
   all at 0, the first). Every s is under 2^60 (Coop_Closest). */
static daPly_c *coop_closest_n(daPly_c *const *pl, const u64 *sq, int c, u64 sn, u64 sf) {
    daPly_c *n = 0, *f = 0;
    s32 dn = CoreLib::sqrt(sn), df = CoreLib::sqrt(sf);
    u64 ln = (u64)(u32)(2 * dn + 1) * (u32)(2 * dn + 1);
    u64 lf = df == 0 ? 0 : (u64)(u32)(2 * df - 1) * (u32)(2 * df - 1);
    int i;
    for (i = 0; i < c; i++) {
        u64 q = 4 * sq[i];
        if (n == 0 && q < ln)
            n = pl[i];
        if (f == 0 && q >= lf)
            f = pl[i];
    }
    g_closest_player_dist = dn;
    g_farthest_player_cache = f;
    return g_closest_player_cache = n;
}
#if COOP_O1_VERIFY
extern "C" daPly_c *coop_o1_clo_v(dActor_c *a, int nv) {
    daPly_c *b458 = g_closest_player_cache, *b450 = g_farthest_player_cache, *r1, *r2, *x458, *x450;
    s32 e380 = g_closest_player_dist, e37c = g_farthest_player_dist, x380, x37c;
    u8 lz = COOP_HOT.lzOn, xlz;
    u64 lzs = COOP_HOT.lzS, xlzs;
    int i, bad = 0;
    for (i = 0; i < COOP_MAX_PLAYERS; i++)
        bad |= COOP_HOT.scan[i] != s_sync.scan[i];
    bad |= COOP_HOT.F != s_sync.F || COOP_HOT.rngF != s_sync.rngF;
    coop_o1_tick(5, bad);
    r1 = coop_closest_c(a, nv);
    x458 = g_closest_player_cache; x450 = g_farthest_player_cache; x380 = g_closest_player_dist; x37c = g_farthest_player_dist;
    xlz = COOP_HOT.lzOn; xlzs = COOP_HOT.lzS;
    g_closest_player_cache = b458; g_farthest_player_cache = b450; g_closest_player_dist = e380; g_farthest_player_dist = e37c;
    COOP_HOT.lzOn = lz; COOP_HOT.lzS = lzs;
    r2 = coop_closest_a(a, nv);
    coop_o1_tick(2, r1 != r2 || g_closest_player_cache != x458 || g_farthest_player_cache != x450 || g_closest_player_dist != x380 ||
                       g_farthest_player_dist != x37c || COOP_HOT.lzOn != xlz || COOP_HOT.lzS != xlzs);
    return r2;
}
#define coop_closest_a coop_o1_clo_v
#endif
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#pragma push
#pragma thumb off
extern "C" asm daPly_c *coop_closest_player(dActor_c *a) { /* a tail call: 8 bytes */
    mov r1, #0
    b coop_closest_a
}
#pragma pop
#pragma section ITCM end
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#pragma push
#pragma thumb off
extern "C" asm daPly_c *coop_closest_non_vanish(dActor_c *a) {
    mov r1, #1
    b coop_closest_a
}
#pragma pop
#pragma section ITCM end
/* dActor_c::dist_to_c_player: the nearest's distance, its root taken now when
   Coop_Closest left it (the same value: the same square) */
extern "C" char _ZN8dActor_c16dist_to_c_playerEv[];
extern "C" s32 coop_dist_to_c(dActor_c *a) {
    coop_closest_a(a, 0);
    if (COOP_HOT.lzOn) {
        COOP_HOT.lzOn = 0;
        g_closest_player_dist = CoreLib::sqrt(COOP_HOT.lzS);
    }
    return g_closest_player_dist;
}
extern "C" int camera_ease_out_toward(void *cam, FxVec3 *out, const FxVec3 *target);
static u32 s_camera_ease_t[4];
/* (the Thumb trial: ARM, as each caller of a code buffer: the BL of a cast stays a BL, HOOKS.md « thumb ») */
#pragma push
#pragma thumb off
extern "C" int coop_camera_ease(void *cam, FxVec3 *out, const FxVec3 *target) {
    int r = ((int (*)(void *, FxVec3 *, const FxVec3 *))(void *)s_camera_ease_t)(cam, out, target);
    return (s_logic != 0 && coop_native_running()) ? 1 : r;
}
#pragma pop
