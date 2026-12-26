/* coop_native.cpp's part: what either player's camera sees: the cameras, the clip sphere. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* Could either player's camera see this actor? Retail runs what its camera
   does not see lighter (m_flags 0x18) or not at all (0x10000); a session ran
   everything near a player at full cost, two worlds' worth: 20 fps in BoB.
   The cameras themselves differ per console, so this one is made from the
   lockstep record alone, the same everywhere: each player's camera yaw
   (input_yaw, the direction from the player to its camera) puts a camera
   COOP_CAM_D behind it, and a wide wedge in front of that (~56 degrees each
   side, the DS shows ~30) plus a ring around the player count as seen. */
#define COOP_CAM_D 1000
/* (a macro: a call per test was 0.2 % of the DS's time; no side effects in its uses) */
#define coop_abs(v) ((s32)(v) < 0 ? -(s32)(v) : (s32)(v))
/* both players' virtual cameras for this frame, taken at its start (the same
   on every console whatever order the actors then run in) */
#define s_camera_view COOP_HOT.cv
static void coop_view_frame(void) {
    int i;
    /* Before a session's meeting no console has the others' records: their
       players stand where each console last put them and their yaws are
       stale, our own camera is ours alone. Cameras from those differ per
       console (a Goomba ran 3 frames on three of four, the fourth kept it
       still, a repair 600 frames later). Until COOP_LS_MEET each actor keeps
       the logic view it had, the same everywhere when the session began. */
    COOP_HOT.pre = s_sync.F < COOP_LS_MEET;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = coop_session_player(i);
        s_camera_view[i].on = p != 0;
        if (p == 0)
            continue;
        s_camera_view[i].px = p->m_pos.x >> 12; /* units */
        s_camera_view[i].pz = p->m_pos.z >> 12;
        s_camera_view[i].sn = FX_SinIdx(s_sync.camYaw[i] >> 4); /* toward the camera */
        s_camera_view[i].cs = FX_CosIdx(s_sync.camYaw[i] >> 4);
        s_camera_view[i].cx = s_camera_view[i].px + ((s_camera_view[i].sn * COOP_CAM_D) >> 12);
        s_camera_view[i].cz = s_camera_view[i].pz + ((s_camera_view[i].cs * COOP_CAM_D) >> 12);
#if COOP_DEBUG
        if (s_lab_trace_did >= 0 && s_sync.F >= s_lab_trace_f - 2 && s_sync.F <= s_lab_trace_f + 18) /* (probe) the logic's cameras */
            coop_log(219, s_sync.F * 10 + i, s_camera_view[i].px << 16 | (s_camera_view[i].pz & U16_MAX), (int)s_sync.camYaw[i]);
#endif
    }
}
/* Retail's clip_sphere result from these cameras: the depth in front of the
   nearest one that has the actor in its view (in m_clip_distance's units,
   units * 512), or 0x7fffffff when neither does. The view is a wedge of
   ~51 degrees each side (the DS shows ~38: the yaw is 3 frames old) plus
   the actor's radius; right around a player it counts as seen. `own`:
   our player's camera's alone (s_camera_view[0]; coop_fx_hide). The answer is only
   compared with thresholds >= `stop` (coop_sync_cull: the far and clip
   distances): a camera at <= stop ends the scan (same comparisons). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
/* (in ARM asm: the C's every step, its constants kept in registers, the
   camera's six words in one ldm, the near box as |v| < 300 (the same test as
   (u32)(v + 299) < 599 for every s32 v), depth < -m as depth + m < 0 (no
   wrap: |depth| <= 2^19, |m| <= 2^22 + 250), and no clamp to 0x3fffff:
   (-(s32)) >> 12 is < 2^19, the near depth 1000. c: s_camera_view) */
#pragma push
#pragma thumb off
extern "C" asm s32 coop_view_ra(const dActor_c *a, s32 *own, s32 stop, const CoopHot::CoopCameraView *c) {
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    ldr     r4, [r0, #0x5c]
    ldr     r5, [r0, #0x64]
    ldr     r6, [r0, #0xb8]
    mvn     r0, #0x80000000
    mov     lr, #0
    mov     r4, r4, asr #12
    mov     r5, r5, asr #12
    mov     r6, r6, asr #9
    add     r6, r6, #250
VR_cam:
    cmp     lr, #1
    streq   r0, [r1]
    ldrb    r7, [r3, #0x18]
    cmp     r7, #0
    beq     VR_next
    ldmia   r3, {r7, r8, r9, r10, r11, r12}
    subs    r7, r4, r7
    rsbmi   r7, r7, #0
    cmp     r7, #300
    blo     VR_nearz
VR_far:
    sub     r9, r4, r9
    sub     r10, r5, r10
    mul     r7, r9, r12
    mul     r8, r10, r11
    sub     r7, r7, r8
    mul     r8, r9, r11
    mla     r8, r10, r12, r8
    rsb     r8, r8, #0
    mov     r8, r8, asr #12
    movs    r7, r7, asr #12
    rsbmi   r7, r7, #0
    cmn     r8, r6
    blt     VR_next
    add     r9, r8, r8, asr #2
    add     r9, r9, r6
    cmp     r7, r9
    bgt     VR_next
    cmp     r8, #0
    movlt   r8, #0
VR_have:
    mov     r8, r8, lsl #9
    cmp     r8, r0
    movlt   r0, r8
    cmp     r0, r2
    bgt     VR_next
    cmp     lr, #0
    streq   r0, [r1]
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
VR_nearz:
    subs    r8, r5, r8
    rsbmi   r8, r8, #0
    cmp     r8, #300
    bhs     VR_far
    mov     r8, #1000
    b       VR_have
VR_next:
    add     lr, lr, #1
    add     r3, r3, #0x1c
    cmp     lr, #4
    blt     VR_cam
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma pop
#pragma section ITCM end
#define coop_view_r(a, own, stop) coop_view_ra(a, own, stop, s_camera_view)
/* The retail cached-plane clip_sphere (dClipper::clip_sphere with a hint),
   step for step: depth = -v.z out of [m_near_z - r, m_far_z + r] is out; then
   the side planes from the hint's (*h & 3) round to it again, each
   (x * n.x + y * n.y + z * n.z + 0x800) >> 12 as a 64-bit sum (smull/smlal:
   the same sum mod 2^64 as retail's umull/mla sign-extended products, in
   any order), out when r < that (64-bit signed); a plane out other than
   the hint's own is the new hint. Same arguments as the member call. */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#pragma push
#pragma thumb off
extern "C" asm int coop_clip_c(const dClipper *c, const FxVec3 *v, s32 r, u8 *h) {
    stmdb   sp!, {r4, r5, r6, r7, r8, r9, r11, lr}
    ldr     r8, [r1, #8]
    add     r4, r0, #0x50
    ldmia   r4, {r4, r5}
    rsb     r12, r8, #0
    sub     r4, r4, r2
    cmp     r12, r4
    blt     CC_out
    add     r5, r5, r2
    cmp     r12, r5
    bgt     CC_out
    ldmia   r1, {r6, r7}
    ldrb    r9, [r3]
    and     r9, r9, #3
    mov     lr, r9
CC_plane:
    add     r11, lr, lr, lsl #1
    add     r11, r0, r11, lsl #2
    ldmib   r11, {r1, r4, r5}
    smull   r11, r12, r6, r1
    smlal   r11, r12, r7, r4
    smlal   r11, r12, r8, r5
    adds    r11, r11, #0x800
    adc     r12, r12, #0
    mov     r11, r11, lsr #12
    orr     r11, r11, r12, lsl #20
    mov     r12, r12, asr #12
    subs    r11, r2, r11
    rscs    r12, r12, r2, asr #31
    blt     CC_side
    add     lr, lr, #1
    and     lr, lr, #3
    cmp     lr, r9
    bne     CC_plane
    rsb     r0, r8, #0
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r11, pc}
CC_side:
    cmp     lr, r9
    strneb  lr, [r3]
CC_out:
    mvn     r0, #0x80000000
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r11, pc}
}
#pragma pop
#pragma section ITCM end
/* NsCull's camera-space position: sp = (x >> 3, (y + m_clip_offset_y) >> 3,
   z >> 3), then MTX_MultVec43(&sp, m, cs) inline, step for step: each
   component (sp.x * m[j] + sp.y * m[3 + j] + sp.z * m[6 + j]) as a 64-bit
   sum (smull/smlal, the same sum mod 2^64 in any order), its low word >> 12
   (lsr | high << 20), + m[9 + j]; written to cs and to a->m_cam_space_pos (as
   the copy after the call did). The three components side by side: the
   matrix by rows in four ldm (a cached word read in sequence is cheaper than
   one ldr each). */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#pragma push
#pragma thumb off
extern "C" asm void coop_camera_spawn(const dActor_c *a, const Mat4x3 *m, FxVec3 *cs) {
    stmdb   sp!, {r0, r2, r4, r5, r6, r7, r8, r9, r10, r11, lr}
    add     r12, r0, #0x5c
    ldmia   r12, {r3, r4, r6}
    ldr     r5, [r0, #0xb4]
    mov     r3, r3, asr #3
    add     r4, r4, r5
    mov     r4, r4, asr #3
    mov     r6, r6, asr #3
    ldmia   r1!, {r0, r2, r5}
    smull   r7, r8, r3, r0
    smull   r9, r10, r3, r2
    smull   r11, r12, r3, r5
    ldmia   r1!, {r0, r2, r5}
    smlal   r7, r8, r4, r0
    smlal   r9, r10, r4, r2
    smlal   r11, r12, r4, r5
    ldmia   r1!, {r0, r2, r5}
    smlal   r7, r8, r6, r0
    smlal   r9, r10, r6, r2
    smlal   r11, r12, r6, r5
    ldmia   r1, {r0, r2, r5}
    mov     r7, r7, lsr #12
    orr     r7, r7, r8, lsl #20
    add     r7, r7, r0
    mov     r9, r9, lsr #12
    orr     r9, r9, r10, lsl #20
    add     r9, r9, r2
    mov     r11, r11, lsr #12
    orr     r11, r11, r12, lsl #20
    add     r11, r11, r5
    ldmia   sp!, {r0, r2}
    stmia   r2, {r7, r9, r11}
    add     r0, r0, #0x74
    stmia   r0, {r7, r9, r11}
    ldmia   sp!, {r4, r5, r6, r7, r8, r9, r10, r11, pc}
}
#pragma pop
#pragma section ITCM end
#ifndef COOP_O1_VERIFY
#define COOP_O1_VERIFY 0 /* 1: coop_view_ra, coop_clip_c, coop_closest_a and the DTCM copies checked
                            against the C / retail they replace (lab: log 250 k*100000+bad, n) */
#endif
#if COOP_O1_VERIFY
static u32 s_o1_n[6], s_o1_bad[6];
static void coop_o1_tick(int k, int bad) {
    s_o1_n[k]++;
    if (bad)
        s_o1_bad[k]++;
    if (s_o1_n[k] >= 4096) {
        coop_log(250, s_sync.F, k * 100000 + (int)s_o1_bad[k], (int)s_o1_n[k]);
        s_o1_n[k] = s_o1_bad[k] = 0;
    }
}
#define COOP_VIEW_DEPTH_MAX 0x3fffff /* (depth << 9 stays an s32) */
#define COOP_VIEW_UNSET 0x5a5a5a5a /* (an answer not given: the verify's) */
static s32 coop_view_rc(const dActor_c *a, s32 *own, s32 stop) {
    s32 best = S32_MAX, ax = a->m_pos.x >> 12, az = a->m_pos.z >> 12;
    s32 m = 250 + (a->m_clip_radius >> 9);
    const CoopHot::CoopCameraView *c = s_camera_view; /* (one pointer: the per-field induction pointers spilled) */
    int i;
    for (i = 0; i < COOP_MAX_PLAYERS; i++, c++) {
        s32 vx, vz, depth, side;
        if (i == 1)
            *own = best;
        if (!c->on)
            continue;
        vx = ax - c->px;
        vz = az - c->pz;
        if ((u32)(vx + 299) < 599u && (u32)(vz + 299) < 599u) { /* |vx|, |vz| < 300 */
            depth = COOP_CAM_D;
        } else {
            s32 sn = c->sn, cs = c->cs;
            vx = ax - c->cx;
            vz = az - c->cz;
            depth = -(vx * sn + vz * cs) >> 12;
            side = coop_abs((vx * cs - vz * sn) >> 12);
            if (depth < -m || side > depth + (depth >> 2) + m)
                continue;
            if (depth < 0)
                depth = 0;
        }
        if (depth > COOP_VIEW_DEPTH_MAX)
            depth = COOP_VIEW_DEPTH_MAX;
        if ((depth << 9) < best)
            best = depth << 9;
        if (best <= stop) { /* (nearer than both thresholds: no other camera changes the answer) */
            if (i == 0)
                *own = best;
            break;
        }
    }
    return best;
}
static s32 coop_o1_view_v(const dActor_c *a, s32 *own, s32 stop) {
    s32 o1 = COOP_VIEW_UNSET, o2 = COOP_VIEW_UNSET;
    s32 r1 = coop_view_rc(a, &o1, stop);
    s32 r2 = coop_view_ra(a, &o2, stop, s_camera_view);
    coop_o1_tick(1, r1 != r2 || o1 != o2);
    *own = o2;
    return r2;
}
static int coop_o1_clip_v(const dClipper *c, FxVec3 *v, s32 r, u8 *h) {
    u8 h1 = *h;
    int r1 = ((dClipper *)c)->clip_sphere(*v, r, &h1);
    int r2 = coop_clip_c(c, v, r, h);
    coop_o1_tick(0, r1 != r2 || h1 != *h);
    return r2;
}
static void coop_o1_camera_v(const dActor_c *a, const Mat4x3 *m, FxVec3 *cs) {
    FxVec3 sp, ref;
    sp.x = a->m_pos.x >> 3;
    sp.y = (a->m_pos.y + a->m_clip_offset_y) >> 3;
    sp.z = a->m_pos.z >> 3;
    MTX_MultVec43(&sp, m, &ref);
    coop_camera_spawn(a, m, cs);
    coop_o1_tick(3, cs->x != ref.x || cs->y != ref.y || cs->z != ref.z || a->m_cam_space_pos.x != ref.x ||
                       a->m_cam_space_pos.y != ref.y || a->m_cam_space_pos.z != ref.z);
}
#define coop_camera_spawn(a, m, cs) coop_o1_camera_v(a, m, cs)
#undef coop_view_r
#define coop_view_r(a, own, stop) coop_o1_view_v(a, own, stop)
#define coop_clip_c(c, v, r, h) coop_o1_clip_v(c, v, r, h)
#endif
static void coop_whomp_players(dActor_c *a);
/* The Chain Chomp's release (daWanwan_c state 3): retail locks
   closest_player() at the start (no-control kind 4) and frees closest_player()
   at step 8 (end_watch_event(4)). With two players these differ once the chomp
   is at the gate and the other stands nearer: step 8 never ends (the one
   it locked stays locked) or it takes the other out of its own no-control
   (its star dance). Only the chomp asks for kind 4: in state 3 its nearest
   player is the one it locked (before_behavior cleared the cache just before). */
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern daPly_c *g_closest_player_cache;             /* closest_player's answer, this actor */
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/item/extra_life_mushroom.h"
static void coop_chomp_pin(dActor_c *a) {
    daWanwan_c *w = (daWanwan_c *)a;
    int i, n = coop_native_running() ? (s_four ? COOP_MAX_PLAYERS : 2) : 1; /* after a session: ours only */
    if (w->m_state != 3)
        return;
    for (i = 0; i < n; i++) {
        daPly_c *p = g_players[i];
        if (p != 0 && (u32)p->m_state == (u32)&st_no_control && p->m_no_ctrl_kind == 4 &&
            (i == 0 || !s_four || coop_sync_member_of(i) != 0)) {
            g_closest_player_cache = p;
            return;
        }
    }
    /* nobody locked here (a truth healed it): step 8 has nobody to free, end it */
    if (w->m_release_step == 8 && w->m_action_timer == 0) {
        w->m_release_step = 9;
        w->m_action_timer = 60;
        coop_log(74, s_sync.F, a->unique_id & U16_MAX, 0);
    }
}
