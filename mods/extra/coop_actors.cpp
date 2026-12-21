/* sm64ds-coop: actor CPU, the same results for less work. A mods/extra file:
   no retail slot, the relocatable link places it (tools/fast_mod_build.py).
   Every path here leaves the world bit for bit as the code it stands for
   (lockstep: both consoles must still compute the same); what it leaves out
   is work whose answer is already known. */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
#include "base_types.h"
#include "coop.h"
#include "game/game_common.h"
#include "nitro/fx/fx_types.h"
#include "nitro/os/os_cache_ops.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "game/actors/item/coin.h"
#include "game/actors/item/extra_life_mushroom.h"
#include "game/actors/boss/king_bob_omb.h"
#include "game/player/player_actor.h"
#include "engine/collision/terrain_query_ray.h"
#include "engine/collision/terrain_query_sphere.h"
#include "engine/collision/terrain_query_ground.h"
#include "engine/collision/terrain_world.h"
#include "engine/collision/terrain_mesh_moving.h"
#include "engine/collision/surface_hit.h"
#include "audio/sound_player.h"
#include "game/actors/object/painting.h"
#include "nitro/fx/fx_trigonometry.h"
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/cp/cp_divide.h"
#include "nitro/cp/cp_square_root.h"
#include "game/actor/profile_ids.h"
#include "nitro/gx/gx_3d_immediate_commands.h"

extern "C" fx32 coop_coin_mag(const VecFx32 *camSpace);
extern unsigned char g_game_mode;
extern signed char g_current_sublevel;
extern u32 s_actor_death_table[3][16];        /* d_s_stage_methods.cpp's (a global symbol) */
extern const signed char s_level_part_table[];  /* get_level_part's table */
typedef void (daCoin_c::*CoopCoinFn)();
extern CoopCoinFn s_coin_states[9];  /* mods/d_a_coin.cpp's handlers, by m_behavior_type */

#if COOP_PERF
static u32 s_actors_coin_main, s_actors_coin_slow, s_actors_coin_ray; /* coins past the ITCM path, slow ones; find_floor rays */
static u32 s_actors_far_cut, s_actors_far_sqrt;                /* collider pre-tests: answered without the root, with it */
static u32 s_actors_shadow_cut_one_up, s_actors_shadow_cut_king;            /* shadow probes left out */
static u16 s_actors_log_frame;
static u32 s_actors_pic_gate_t, s_actors_pic_gate_n, s_actors_pic_gate_c; /* the picture's normals: ticks, calls, cells (log 78) */
extern "C" u16 OS_GetTickLo(void);
#endif

/* ---- the coin (log 75) ----
   daCoin_c::behavior is `b coop_coin_behavior` (mods/d_a_coin.cpp). Most coins
   are the placed ones idling: run_idle (behavior 1 or 7), active, no launch
   sound due, not in a mouth, untouched, not blue, not VS, not collected. For
   them every step of Behavior but four is known to do nothing:
     launch sound (bit 1 clear), blue area (not blue), kill_if_collected (bit
     clear: 0), check_in_yoshi_mouth (0xe0000 clear: m_eating_player = 0, its
     m_flags store a no-op), check_player_hit (other_owner 0: 0), run_idle
     (link_to_block done or not red, then active: return);
   what is left runs in the same order: the spin, m_eating_player, find_floor
   (on view and FLOOR_UNPROBED: its own two tests), the model and the
   collider tail. m_flags is read once: nothing in between writes it.
   m_eating_player is stored once: find_floor neither reads nor writes it.
   ITCM takes the yellow coin off view (the most of them), the rest
   coop_coin_main. Yellow (m_coin_type 0): link_to_block returns, no brick, and
   not blue (init_resources, m_coin_type's one writer, sets 0 for an actor_id_value
   other than 0x121 / 0x122). */
unsigned int death_table_get_bit(int id);
#define COOP_COIN_MOUTH_BITS 0xe0000 /* m_flags: in a Yoshi's mouth (coin.cpp's COIN_YOSHI_MOUTH_BITS) */
static inline int coop_coin_idle(const daCoin_c *c, u32 fl) {
    s32 bt = c->m_behavior_type, id = c->m_death_table_id;
    return (bt == 1 || bt == 7) && (c->m_coin_flags & 3) == 1 && (fl & COOP_COIN_MOUTH_BITS) == 0 &&
           c->md_cc_c.other_owner == 0 && c->actor_id_value != PROFILE_BLUE_COIN && (c->m_coin_type != 1 || c->m_block_scanned) &&
           g_game_mode != 1 && /* death_table_get_bit(id) == 0, inline: */
           (id < 0 || (s_actor_death_table[s_level_part_table[g_current_sublevel]][id >> 5] & (1u << (id & 0x1f))) == 0);
}
static s32 coop_coin_main(daCoin_c *c);
static s32 coop_coin_off(daCoin_c *c);
#pragma section ITCM begin /* hot: every coin, every frame (fast_mod_build ITCM) */
extern "C" s32 coop_coin_behavior(daCoin_c *c) {
    u32 fl = c->m_flags;
    s32 bt = c->m_behavior_type;
    if ((fl & 8) == 0 || (fl & COOP_COIN_MOUTH_BITS) != 0 || (bt != 1 && bt != 7) || (c->m_coin_flags & 3) != 1 ||
        c->md_cc_c.other_owner != 0 || c->m_coin_type != 0 || g_game_mode == 1 ||
        death_table_get_bit(c->m_death_table_id) != 0)
        return coop_coin_main(c);
    c->m_angle.y += DEG(16.875);
    c->m_eating_player = 0;
    return coop_coin_off(c);
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static s32 coop_coin_off(daCoin_c *c) { /* off view: find_floor returned, the collider near a player */
    c->md_cc_c.clear();
    if (c->m_no_clsn_timer == 0 && coop_coin_mag(&c->m_cam_space_pos) < COOP_COIN_MAG_NEAR &&
        (c->m_coin_type != 1 || c->m_in_brick_block == 0))
        c->md_cc_c.refresh_frame();
    return 1;
}
#pragma section ITCM end
static s32 coop_coin_slow(daCoin_c *c);
/* update_model_matrix for an idle coin this console does not draw this frame
   (coop_sync_cull's view of it, which before_render reads: a room not shown, or
   off screen with the profile's skip bit): its matrices and shadow are the
   drawing's alone, a coin seen by another player only (4P L21: 0.8 % of the
   DS's time). Its clip radius is the logic's (the players' views): set as
   update_model_matrix sets it. */
static void coop_coin_matrix(daCoin_c *c) {
    u8 cb = ((const u8 *)c)[197], fs;
    if (!coop_native_running() || !((cb & 4) || ((cb & 1) && (c->m_flags & 2)))) {
        c->update_model_matrix();
        return;
    }
    if ((c->m_flags & MFLAG_YOSHI_MOUTH_B) || !(c->m_coin_flags & 1) || (c->m_coin_type == 1 && c->m_in_brick_block))
        return;
    fs = c->m_coin_flags >> 5;
    if (fs == 0) /* FLOOR_DYNAMIC */
        c->m_clip_radius = FX32_CONST(62.5);
    else if (fs == 1) /* FLOOR_FIXED */
        c->m_clip_radius = (c->m_pos.y - c->m_floor_pos_y + FX32_CONST(80)) >> 3;
}
static s32 coop_coin_main(daCoin_c *c) {
    u32 fl = c->m_flags;
#if COOP_PERF
    s_actors_coin_main++;
#endif
    if (!coop_coin_idle(c, fl))
        return coop_coin_slow(c);
    c->m_angle.y += DEG(16.875);
    c->m_eating_player = 0;
    if (fl & 8)
        return coop_coin_off(c);
    if ((c->m_coin_flags >> 5) == 7) { /* FLOOR_UNPROBED */
#if COOP_PERF
        s_actors_coin_ray++;
#endif
        c->find_floor();
    }
    coop_coin_matrix(c);
    c->md_cc_c.clear();
    if (c->m_no_clsn_timer == 0 && (c->m_coin_type != 1 || c->m_in_brick_block == 0))
        c->md_cc_c.refresh_frame();
    return 1;
}
/* mods/d_a_coin.cpp's Behavior as it was, word for word */
static s32 coop_coin_slow(daCoin_c *c) {
#if COOP_PERF
    s_actors_coin_slow++;
#endif
    if ((unsigned int)(c->m_coin_flags << 30) >> 31) {
        c->m_coin_flags &= ~2;
        Audio::play_bank3(48, c->m_cam_space_pos);
    }
    if (c->actor_id_value == PROFILE_BLUE_COIN) {
        if ((unsigned int)(c->m_coin_flags << 31) >> 31)
            c->m_area_id = -1;
    }
    if (c->kill_if_collected() != 0)
        return 1;
    c->m_angle.y += DEG(16.875);
    if (c->check_in_yoshi_mouth() != 0) {
        c->update_model_matrix();
        c->md_cc_c.clear();
        return 1;
    }
    c->find_floor();
    c->m_eating_player = 0;
    if (c->check_player_hit() != 0)
        return 1;
    (c->*s_coin_states[c->m_behavior_type])();
    if (g_game_mode != 1 && (c->m_flags & 8) != 0) {
        c->md_cc_c.clear();
        if (c->m_no_clsn_timer == 0 && coop_coin_mag(&c->m_cam_space_pos) < COOP_COIN_MAG_NEAR) {
            if (c->m_coin_type != 1 || c->m_in_brick_block == 0)
                c->md_cc_c.refresh_frame();
        }
    } else {
        c->update_model_matrix();
        c->md_cc_c.clear();
        if (c->m_no_clsn_timer == 0) {
            if (c->m_coin_type != 1 || c->m_in_brick_block == 0)
                c->md_cc_c.refresh_frame();
        }
    }
    return 1;
}

/* ---- the collider scans (log 76) ----
   dBgCh_Lin / dBgCh_SphCrr / dBgCh_Gnd's detect_clsn walk the 23 actor
   colliders and skip one whose owner's sphere is out of reach,
   vec3_dist(a, b) > r (a 64-bit square and the hardware root). One axis
   alone farther than r answers it: |d| >= r + 1 gives 4 * sq >= (2r + 2)^2,
   a root of at least 2r + 2, a distance of at least r + 1. Only while every
   axis is under 2^29, where vec3_dist's square, shift and s32 result cannot
   wrap; else it is asked. The scans are src's, copied with the test put in. */
/* dBgW's get_actor / get_actor_unique_id / get_clip_radius / get_clip_offset_y are
   one-field getters and dBgCh::is_owned_by two compares; read here in place
   (the same fields, the same answers) instead of a call per collider. */
static inline int coop_own_by(const dBgCh *q, const dActor_c *a) { /* dBgCh::is_owned_by */
    return a != 0 && q->m_owner == a && q->m_owner_unique_id == (s32)a->unique_id;
}
#define COOP_ACTORS_NEAR 0x20000000u /* 2^29 */
static inline int coop_actors_near(s32 d) { return (u32)d + (COOP_ACTORS_NEAR - 1) < 2 * COOP_ACTORS_NEAR - 1; } /* |d| < 2^29 */
/* coop_actors_far (coop_actors_far_c below, the reference: COOP_O1_VERIFY) in ARM asm,
   step for step: |d| < 2^29 as d < 2^29 and d + 2^29 > 0 (the same s32 set
   as (u32)d + 0x1fffffff < 0x3fffffff), -d > r as d + r < 0 (signed flags:
   exact), then its square test and vec3_dist. */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
extern "C" asm int coop_actors_far_a(const FxVec3 *a, const FxVec3 *b, s32 r) {
    stmdb   sp!, {r4, r5, lr}
    ldmia   r0, {r3, r4, r5}
    ldmia   r1, {r12, lr}
    sub     r3, r3, r12
    sub     r4, r4, lr
    ldr     r12, [r1, #8]
    cmp     r3, #0x20000000
    bge     AF_dist
    cmn     r3, #0x20000000
    ble     AF_dist
    sub     r5, r5, r12
    cmp     r4, #0x20000000
    bge     AF_dist
    cmn     r4, #0x20000000
    ble     AF_dist
    cmp     r5, #0x20000000
    bge     AF_dist
    cmn     r5, #0x20000000
    ble     AF_dist
    cmp     r3, r2
    bgt     AF_one
    cmn     r3, r2
    blt     AF_one
    cmp     r4, r2
    bgt     AF_one
    cmn     r4, r2
    blt     AF_one
    cmp     r5, r2
    bgt     AF_one
    cmn     r5, r2
    blt     AF_one
    cmp     r2, #0x40000000
    movge   r0, #0
    ldmgeia sp!, {r4, r5, pc}
    smull   r12, lr, r4, r4
    smlal   r12, lr, r3, r3
    smlal   r12, lr, r5, r5
    mov     r2, r2, lsl #1
    add     r2, r2, #1
    umull   r3, r4, r2, r2
    mov     lr, lr, lsl #2
    orr     lr, lr, r12, lsr #30
    mov     r12, r12, lsl #2
    cmp     lr, r4
    cmpeq   r12, r3
    movhs   r0, #1
    movlo   r0, #0
    ldmia   sp!, {r4, r5, pc}
AF_one:
    mov     r0, #1
    ldmia   sp!, {r4, r5, pc}
AF_dist:
    mov     r4, r2
    bl      vec3_dist
    cmp     r0, r4
    movgt   r0, #1
    movle   r0, #0
    ldmia   sp!, {r4, r5, pc}
}
#pragma section ITCM end
#define coop_actors_far(a, b, r) coop_actors_far_a(a, b, r)
#ifndef COOP_O1_VERIFY
#define COOP_O1_VERIFY 0 /* 1: coop_actors_far_a checked against coop_actors_far_c (lab: log 250 400000+bad, n) */
#endif
#if COOP_O1_VERIFY
static int coop_actors_far_c(const FxVec3 *a, const FxVec3 *b, s32 r) {
    s32 dx = (s32)((u32)a->x - (u32)b->x), dy = (s32)((u32)a->y - (u32)b->y);
    s32 dz = (s32)((u32)a->z - (u32)b->z); /* (vec3_dist's own s32 differences) */
    if (coop_actors_near(dx) && coop_actors_near(dy) && coop_actors_near(dz)) {
        u64 sq;
        if (dx > r || -dx > r || dy > r || -dy > r || dz > r || -dz > r) {
#if COOP_PERF
            s_actors_far_cut++;
#endif
            return 1;
        }
#if COOP_PERF
        s_actors_far_sqrt++;
#endif
        /* vec3_dist = (floor(sqrt(4 sq)) + 1) >> 1 (sq < 2^60 here) is over
           r exactly when 4 sq >= (2r + 1)^2: its answer without the root
           (r >= 0 here: one axis's |d| is not over it) */
        if (r >= 1 << 30)
            return 0; /* ((2r + 1)^2 > 2^62 > 4 sq) */
        sq = (u64)((s64)dx * dx + (s64)dy * dy + (s64)dz * dz);
        return 4 * sq >= (u64)(u32)(2 * r + 1) * (u32)(2 * r + 1);
    }
    return vec3_dist(a, b) > r;
}
static u32 s_o1_af_n, s_o1_af_bad;
static int coop_o1_af_v(const FxVec3 *a, const FxVec3 *b, s32 r) {
    int r1 = coop_actors_far_c(a, b, r), r2 = coop_actors_far_a(a, b, r);
    s_o1_af_n++;
    if (r1 != r2)
        s_o1_af_bad++;
    if (s_o1_af_n >= 4096) {
        coop_log(250, 0, 400000 + (int)s_o1_af_bad, (int)s_o1_af_n);
        s_o1_af_n = s_o1_af_bad = 0;
    }
    return r2;
}
#undef coop_actors_far
#define coop_actors_far(a, b, r) coop_o1_af_v(a, b, r)
#endif
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_actors_horz_far(const FxVec3 *a, const FxVec3 *b, s32 r) { /* vec3_horz_dist's, the same way */
    s32 dx = (s32)((u32)a->x - (u32)b->x), dz = (s32)((u32)a->z - (u32)b->z);
    if (coop_actors_near(dx) && coop_actors_near(dz) && (dx > r || -dx > r || dz > r || -dz > r)) {
#if COOP_PERF
        s_actors_far_cut++;
#endif
        return 1;
    }
#if COOP_PERF
    s_actors_far_sqrt++;
#endif
    return vec3_horz_dist(a, b) > r;
}
#pragma section ITCM end
/* the owner's clip sphere (centre into p, radius returned), as every scan reads it */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_actors_clip(dBgW *o, dActor_c *owner, FxVec3 *p) {
    int clip_dist;
    p->x = owner->m_pos.x;
    p->y = owner->m_pos.y;
    p->z = owner->m_pos.z;
    clip_dist = o->clip_radius;
    if (clip_dist == -FX32_CONST(1)) {
        int clip_offset_y = owner->m_clip_offset_y;
        int clip_radius = owner->m_clip_radius;
        p->y += clip_offset_y;
        clip_dist = clip_radius << 3;
    } else {
        p->y += o->clip_offset_y;
    }
    return clip_dist;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_line_scan(dBgCh_Lin *q, int result) { /* slots 1..23 */
    FxVec3 *base = &q->m_bound_sphere.centre;
    int reach = q->m_bound_sphere.radius;
    int i;
    for (i = 1; i < 24; i++) {
        dBgW *o = g_active_mesh_colliders[i];
        dActor_c *owner;
        if (o == 0)
            continue;
        owner = o->owner;
        if (coop_own_by(q, owner))
            continue;
        if (owner != 0 && (owner->m_flags & 2) != 0) {
            FxVec3 owner_pos;
            int clip_dist = coop_actors_clip(o, owner, &owner_pos);
            if (coop_actors_far(base, &owner_pos, clip_dist + reach))
                continue;
        }
        if (o->detect_clsn(*q) != 0) {
            q->dBgPi::set_collider(i, o->owner_unique_id, o->owner, o);
            result = 1;
        }
    }
    return result;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static bool coop_line_collision(dBgCh_Lin *q) { /* dBgCh_Lin::detect_clsn */
    int result = 0;
    dBgW *e = g_active_mesh_colliders[0];
    if (e != 0 && !coop_own_by(q, e->owner) && e->detect_clsn(*q) != 0) {
        q->dBgPi::set_collider(0, e->owner_unique_id, e->owner, e);
        result = 1;
    }
    return coop_line_scan(q, result) != 0;
}
#pragma section ITCM end
static int coop_line_collision_x_0(dBgCh_Lin *q) { /* dBgCh_Lin::detect_clsn_except_slot0 */
    return coop_line_scan(q, 0);
}
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
static void coop_sphere_hit(dBgCh_SphCrr *q, int i, dBgW *o, int hits) {
    q->dBgPi::set_collider(i, o->owner_unique_id, o->owner, o);
    if (hits & 1)
        q->set_floor_collider(i, o->owner_unique_id, o->owner, o);
    if (hits & 2)
        q->set_wall_collider(i, o->owner_unique_id, o->owner, o);
    if (hits & 4)
        q->set_under_collider(i, o->owner_unique_id, o->owner, o);
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_sphere_scan(dBgCh_SphCrr *q, int result) { /* slots 1..23, then the displacement */
    FxVec3 *centre = &((dM3dGSph &)*q).centre;
    int reach = ((dM3dGSph &)*q).radius + FX32_CONST(1);
    int i;
    for (i = 1; i < 24; i++) {
        dBgW *o = g_active_mesh_colliders[i];
        dActor_c *owner;
        int hits;
        if (o == 0)
            continue;
        owner = o->owner;
        if (coop_own_by(q, owner))
            continue;
        if (owner != 0 && (owner->m_flags & 2) != 0) {
            FxVec3 owner_pos;
            int clip_dist = coop_actors_clip(o, owner, &owner_pos);
            if (coop_actors_far(centre, &owner_pos, clip_dist + reach))
                continue;
        }
        hits = o->detect_clsn(*q);
        if (hits != 0) {
            coop_sphere_hit(q, i, o, hits);
            result = 1;
        }
    }
    q->update_displacement();
    return result;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_sphere_collision(dBgCh_SphCrr *q) { /* dBgCh_SphCrr::detect_clsn */
    int result = 0;
    dBgW *e = g_active_mesh_colliders[0];
    if (e != 0 && !coop_own_by(q, e->owner)) {
        int hits = e->detect_clsn(*q);
        if (hits != 0) {
            coop_sphere_hit(q, 0, e, hits);
            result = 1;
        }
    }
    return coop_sphere_scan(q, result);
}
#pragma section ITCM end
static int coop_sphere_collision_x_0(dBgCh_SphCrr *q) { /* dBgCh_SphCrr::detect_clsn_except_slot0 */
    return coop_sphere_scan(q, 0);
}
/* (lab, cmd 5, debug builds) g_coop_perf_ab bits that turn the COOP_OPT_*
   collision switches off at run time, retail's path back: 0x80
   KCGND_DIV, 0x200 KCGND_NZ, 0x400 CC_HORZSQ (coop_native.cpp), 0x800
   GM_BIG. Release: always on. g_coop_perf_ab is coop_memo.cpp's (cmd 5). */
#if COOP_LOG
extern "C" u32 g_coop_perf_ab;
#define COOP_COLL_OFF(b) (g_coop_perf_ab & (b))
#else
#define COOP_COLL_OFF(b) 0
#endif
/* ---- the level mesh's ground probes, remembered ----
   dBgW_Kc::detect_clsn(dBgCh_Gnd&) on the level's own mesh (slot 0, a plain
   dBgW_Kc) reads the probe's pos >> 6, clsn_y >> 6 and m_detect_flags (the
   should_pass_through_impl rules), the KCL file and the mesh's surface table,
   which do not change while the level runs; it writes clsn_y, has_clsn and,
   through record_hit (the last one wins: triangle_id and the surface copy),
   the hit record. A probe that stands still asks the same every frame and
   walks the octree down to its bottom each time (KCL data: D-cache misses).
   Its answer is kept by those inputs (64 entries) and written back the same
   way; the table is emptied whenever slot 0, its file, the file's pointers
   or the surface table change (a level change), checked every frame. */
struct CoopGm {
    s32 x, y, z, b;
    dBgW *o;
    u8 f, ret;
    u16 tri;
    fx32 cy;
    u32 s[5];
};
#if COOP_OPT_GM_BIG
#define COOP_GM_N 128 /* (a power of two: the index mask) */
#else
#define COOP_GM_N 64
#endif
/* the entries in use: COOP_GM_N, or 64 (COOP_OPT_GM_BIG off at run time) */
#if COOP_OPT_GM_BIG
#define COOP_GM_USE (COOP_COLL_OFF(0x800) ? 64 : COOP_GM_N)
#else
#define COOP_GM_USE COOP_GM_N
#endif
static u32 s_gm_use = COOP_GM_N; /* (the size the table was filled at: emptied when it changes) */
#if COOP_LOG
#define COOP_GM_MASK (s_gm_use - 1)
#else
#define COOP_GM_MASK (COOP_GM_N - 1)
#endif
static CoopGm s_gm[COOP_GM_N];
static u32 s_gm_sig[7];
#if COOP_PERF || COOP_GM_VERIFY
u32 g_coop_gm_hit, g_coop_gm_miss, g_coop_gm_bad; /* (lab: read in RAM) */
#endif
#ifndef COOP_GM_VERIFY
#define COOP_GM_VERIFY 0 /* 1: a hit is computed again and compared (g_coop_gm_bad: lab) */
#endif
extern "C" char _ZTV7dBgW_Kc[];
static void coop_gm_check(void) { /* every frame (coop_actor_hooks) */
    dBgW *o = g_active_mesh_colliders[0];
    u32 sig[7];
    int i, same = 1;
    sig[0] = (u32)o;
    sig[1] = sig[2] = sig[3] = sig[4] = sig[5] = sig[6] = 0;
    if (o != 0 && *(char **)o == _ZTV7dBgW_Kc) { /* (mwcc: the vptr is the table's address) */
        const KCLFile *f = ((dBgW_Kc *)o)->kcl_file;
        sig[1] = (u32)f;
        if (f != 0) {
            sig[2] = (u32)f->positions;
            sig[3] = (u32)f->tris;
            sig[4] = (u32)f->octree;
            sig[5] = (u32)f->origin.y ^ f->y_mask;
            sig[6] = *(const u32 *)&((dBgW_Kc *)o)->clps; /* (the surface table) */
        }
    }
    for (i = 0; i < 7; i++)
        if (sig[i] != s_gm_sig[i])
            same = 0;
    if (s_gm_use != (u32)COOP_GM_USE) {
        s_gm_use = COOP_GM_USE;
        same = 0;
    }
    if (same && sig[1] != 0)
        return;
    for (i = 0; i < 7; i++)
        s_gm_sig[i] = sig[i];
    for (i = 0; i < COOP_GM_N; i++)
        s_gm[i].o = 0;
    if (sig[1] == 0)
        s_gm_sig[0] = 0; /* (off: no entry matches o == 0's key, none is filled) */
}
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_gm_probe(dBgW *o, dBgCh_Gnd *q) {
    s32 x = q->pos.x >> 6, y = q->pos.y >> 6, z = q->pos.z >> 6, b = q->clsn_y >> 6;
    u8 f = ((dBgCh *)q)->m_detect_flags;
    u32 h = (u32)x * COOP_HASH_GOLDEN ^ (u32)y * COOP_HASH_MIX1 ^ (u32)z * COOP_HASH_MIX2 ^ f;
    CoopGm *e = &s_gm[(h ^ h >> 15) & COOP_GM_MASK];
    dBgPi &pi = *q;
    int r;
    if ((u32)o != s_gm_sig[0] || s_gm_sig[1] == 0)
        return o->detect_clsn(*q);
    if (e->o == o && e->x == x && e->y == y && e->z == z && e->b == b && e->f == f) {
#if COOP_PERF || COOP_GM_VERIFY
        g_coop_gm_hit++;
#endif
#if COOP_GM_VERIFY
        {
            const u32 *d = (const u32 *)&pi.surface;
            r = o->detect_clsn(*q);
            if (r != e->ret || (r && (q->clsn_y != e->cy || q->has_clsn != 1 || pi.triangle_id != e->tri ||
                                      d[0] != e->s[0] || d[1] != e->s[1] || d[2] != e->s[2] || d[3] != e->s[3] ||
                                      d[4] != e->s[4])))
                g_coop_gm_bad++;
            return r;
        }
#endif
        if (e->ret) {
            u32 *d = (u32 *)&pi.surface;
            q->clsn_y = e->cy;
            q->has_clsn = 1;
            pi.triangle_id = e->tri;
            d[0] = e->s[0];
            d[1] = e->s[1];
            d[2] = e->s[2];
            d[3] = e->s[3];
            d[4] = e->s[4];
        }
        return e->ret;
    }
#if COOP_PERF || COOP_GM_VERIFY
    g_coop_gm_miss++;
#endif
    r = o->detect_clsn(*q);
    e->o = o;
    e->x = x;
    e->y = y;
    e->z = z;
    e->b = b;
    e->f = f;
    e->ret = (u8)r;
    if (r) {
        const u32 *d = (const u32 *)&pi.surface;
        e->cy = q->clsn_y;
        e->tri = pi.triangle_id;
        e->s[0] = d[0];
        e->s[1] = d[1];
        e->s[2] = d[2];
        e->s[3] = d[3];
        e->s[4] = d[4];
    }
    return r;
}
#pragma section ITCM end
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_ground_collision(dBgCh_Gnd *q) { /* dBgCh_Gnd::detect_clsn */
    int ret = 0, i;
    dBgW *o;
    q->reset_result();
    o = g_active_mesh_colliders[0];
    if (o != 0 && !coop_own_by(q, o->owner) && coop_gm_probe(o, q) != 0) {
        q->dBgPi::set_collider(0, o->owner_unique_id, o->owner, o);
        ret = 1;
    }
    for (i = 1; i < 24; i++) {
        dActor_c *owner;
        o = g_active_mesh_colliders[i];
        if (o == 0)
            continue;
        owner = o->owner;
        if (coop_own_by(q, owner))
            continue;
        if (owner != 0 && (owner->m_flags & 2) != 0) {
            FxVec3 owner_pos;
            int clip_dist = coop_actors_clip(o, owner, &owner_pos);
            if (q->pos.y < owner_pos.y - clip_dist)
                continue;
            if (coop_actors_horz_far(&q->pos, &owner_pos, clip_dist))
                continue;
        }
        if (o->detect_clsn(*q) != 0) {
            q->dBgPi::set_collider(i, o->owner_unique_id, o->owner, o);
            ret = 1;
        }
    }
    return ret;
}
#pragma section ITCM end

/* ---- moving meshes' line and ground tests ----
   dBgW_KcMbg::detect_clsn(Gnd / Lin) takes the query into the mesh's own
   space, builds a local line in its scratch (g_kc_mbg_scratch_line: set_obj_and_line,
   a square root among it) and hands it to dBgW_Kc::detect_clsn(Lin), whose
   first step returns 0 when the line's box, widened by 0x40, misses the
   KCL octree's box (no write anywhere). Every query meets every such mesh
   its owner's clip test lets through (~150 a frame in 4 players). That
   box test is made here first, on the same two local points, and on a miss
   it is retail's 0: the scratch is set up before each use (its only
   readers are these functions, after their set_obj_and_line). Else the rest
   is src's body. */
extern dBgCh_Lin g_kc_mbg_scratch_line;
/* one coordinate of MTX_MultVec43(v, m): its own sum, shift and add */
static inline s32 coop_move(const FxVec3 &v, const fx32 *m, int j) {
    return (fx32)(((s64)v.x * m[j] + (s64)v.y * m[3 + j] + (s64)v.z * m[6 + j]) >> 12) + m[9 + j];
}
/* dBgW_Kc::detect_clsn(dBgCh_Lin&)'s box test on one axis (local a, b; the
   octree's origin and mask on it): 1 = its return 0 */
static inline int coop_kc_ax(s32 a, s32 b, s32 o, u32 mask) {
    s32 s = a >> 6, e = b >> 6, mn = s, mx = s, lo, hi;
    if (s > e) mn = e; else mx = e;
    lo = (mn - 64 - o) >> 6;
    if (lo < 0) lo = 0;
    hi = (mx + 64 - o) >> 6;
    if (hi > (s32)~mask) hi = ~mask;
    return lo >= hi;
}
/* the same for dBgW_Kc::detect_clsn(dBgCh_SphCrr&) (local centre c, radius >> 6) */
static inline int coop_kc_sx(s32 c, s32 rad6, s32 o, u32 mask) {
    s32 d = (c >> 6) - o, lo, hi;
    lo = (d - (rad6 + 64)) >> 6;
    if (lo < 0) lo = 0;
    hi = (d + (rad6 + 64)) >> 6;
    if (hi > (s32)~mask) hi = ~mask;
    return lo >= hi;
}
/* The two points into the mesh's space (world_to_local_position's arithmetic)
   an axis at a time, the box tested on each as it comes: 1 = out (retail's
   0), else ls, le hold both whole. */
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_moving_mesh_local(const dBgW_KcMbg *w, const FxVec3 &p, const FxVec3 &q, FxVec3 &ls, FxVec3 &le) {
    const fx32 *m = w->inv_scaled_mat.m;
    const KCLFile *f = w->kcl_file;
    ls.x = coop_move(p, m, 0);
    le.x = coop_move(q, m, 0);
    if (coop_kc_ax(ls.x, le.x, f->origin.x, f->x_mask))
        return 1;
    ls.z = coop_move(p, m, 2);
    le.z = coop_move(q, m, 2);
    if (coop_kc_ax(ls.z, le.z, f->origin.z, f->z_mask))
        return 1;
    ls.y = coop_move(p, m, 1);
    le.y = coop_move(q, m, 1);
    return coop_kc_ax(ls.y, le.y, f->origin.y, f->y_mask);
}
static int coop_moving_mesh_ground(dBgW_KcMbg *w, dBgCh_Gnd &ray) { /* dBgW_KcMbg::detect_clsn(dBgCh_Gnd&) */
    FxVec3 local_start;
    FxVec3 probe_pos;
    FxVec3 local_end;
    FxVec3 line_end;
    FxVec3 world_pos;
    int probe_height, hit;

    ray.get_clsn_pos(probe_pos);
    line_end = probe_pos;
    probe_height = ray.m_probe_height;
    if (ray.has_clsn != 0) {
        int distance_to_hit = probe_pos.y - ray.clsn_y;
        if (distance_to_hit < probe_height)
            probe_height = distance_to_hit;
    }
    line_end.y -= probe_height;
    if (coop_moving_mesh_local(w, probe_pos, line_end, local_start, local_end))
        return 0;
    g_kc_mbg_scratch_line.set_obj_and_line(local_start, local_end, 0);
    (dBgCh &)g_kc_mbg_scratch_line = ray;
    hit = w->dBgW_Kc::detect_clsn(g_kc_mbg_scratch_line);
    if (hit != 0) {
        w->local_to_world_position(g_kc_mbg_scratch_line.line_end, world_pos);
        (dBgPi &)ray = (g_kc_mbg_scratch_line);
        ray.clsn_y = world_pos.y;
        ray.has_clsn = 1;
    }
    return hit;
}
static int coop_moving_mesh_line(dBgW_KcMbg *w, dBgCh_Lin &ray) { /* dBgW_KcMbg::detect_clsn(dBgCh_Lin&) */
    FxVec3 start;
    FxVec3 end;
    FxVec3 world_pos;
    u8 had_clsn;
    int hit;

    if (coop_moving_mesh_local(w, ray.start, ray.line_end, start, end))
        return 0;
    had_clsn = ray.has_clsn;
    g_kc_mbg_scratch_line.set_obj_and_line(start, end, 0);
    if (had_clsn != 0)
        g_kc_mbg_scratch_line.has_clsn = 1;
    (dBgCh &)g_kc_mbg_scratch_line = ray;
    hit = w->dBgW_Kc::detect_clsn(g_kc_mbg_scratch_line);
    if (hit != 0) {
        fx32 distance = g_kc_mbg_scratch_line.clsn_dist;
        w->local_to_world_position(g_kc_mbg_scratch_line.line_end, world_pos);
        ray.set_clsn_pos(world_pos);
        ray.clsn_dist = distance;
        (dBgPi &)ray = g_kc_mbg_scratch_line;
        ray.has_clsn = 1;
    }
    return hit;
}
/* dBgW_KcMbg::detect_clsn(dBgCh_SphCrr&): the sphere into the mesh's space
   (centre, radius * inv_scale) as a whole dBgCh_SphCrr built on the stack
   (its constructors, set_obj_and_sphere, the copies), then dBgW_Kc's, whose
   first step is the same box test with the radius: 0 with no write. That
   test first, here, an axis at a time; else the retail body (s_moving_mesh_sphere_t: its
   first two words, then back into it). */
#pragma section ITCM end
static u32 s_moving_mesh_sphere_t[4];
#pragma section ITCM begin /* (lab LAB_CACHE 4P profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_moving_mesh_sphere(dBgW_KcMbg *w, dBgCh_SphCrr &sphere) {
    const FxVec3 &c = ((dM3dGSph &)sphere).centre;
    const fx32 *m = w->inv_scaled_mat.m;
    const KCLFile *f = w->kcl_file;
    s32 rad6 = FX_MUL(((dM3dGSph &)sphere).radius, w->inv_scale) >> 6;
    if (coop_kc_sx(coop_move(c, m, 0), rad6, f->origin.x, f->x_mask) ||
        coop_kc_sx(coop_move(c, m, 2), rad6, f->origin.z, f->z_mask) ||
        coop_kc_sx(coop_move(c, m, 1), rad6, f->origin.y, f->y_mask))
        return 0;
    return ((int (*)(dBgW_KcMbg *, dBgCh_SphCrr &))(void *)s_moving_mesh_sphere_t)(w, sphere);
}
#pragma section ITCM end
extern "C" char _ZN10dBgW_KcMbg11detect_clsnER12dBgCh_SphCrr[];
static const u32 s_actors_w_moving_mesh_sphere[] = {0xe92d4070u, 0xe24ddf56u, 0xe1a06000u, 0xe28d0048u, 0xe1a05001u};
extern "C" char _ZN10dBgW_KcMbg11detect_clsnER9dBgCh_Gnd[];
extern "C" char _ZN10dBgW_KcMbg11detect_clsnER9dBgCh_Lin[];
static const u32 s_actors_w_moving_mesh_ground[] = {0xe92d4070u, 0xe24dd040u, 0xe1a04001u, 0xe1a05000u, 0xe28d100cu, 0xe1a00004u};
static const u32 s_actors_w_moving_mesh_line[] = {0xe92d40f0u, 0xe24dd024u, 0xe1a04001u, 0xe28d2000u, 0xe2841038u, 0xe1a07000u};

/* ---- shadow-only ground probes (log 77) ----
   A dBgCh_Gnd probe whose only use is the radius and depth handed to
   drop_shadow_rad_height, which returns at once while m_flags has 0x10 (beyond
   the far distance: no drop shadow). Then the probe is left out; it writes
   only its own stack query (the KCL scratch, g_kc_scratch_pc / g_kc_mbg_scratch_line,
   is filled before every read). The rest of each body is src's. */
extern "C" void coop_one_up_pose(da1up_c *u) { /* da1up_c::update_model_and_shadow */
    int depth, radius;
    FxVec3 v2, v1;
    if ((unsigned)(u->m_mushroom_type - 11) <= 1) {
        matrix4_x3_from_rotation_y(&u->m_model.mat4x3, u->m_angle.y);
        u->m_model.mat4x3.t.x = u->m_pos.x >> 3;
        u->m_model.mat4x3.t.y = u->m_pos.y >> 3;
        u->m_model.mat4x3.t.z = u->m_pos.z >> 3;
    } else {
        vec3_asr(&v1, &u->m_pos, 3);
        matrix4_x3_from_translation(&u->m_model.mat4x3, v1.x, v1.y, v1.z);
    }
    if (u->m_shown == 0)
        return;
    if (u->m_flags & ACTOR_MFLAG_BEYOND_FAR) {
#if COOP_PERF
        s_actors_shadow_cut_one_up++;
#endif
        return;
    }
    if ((unsigned)(u->m_mushroom_type - 11) <= 1) {
        radius = FX32_CONST(80);
        depth = FX32_CONST(80);
    } else if (!u->m_with_mesh_clsn.is_on_ground()) {
        dBgCh_Gnd rg;
        v2.x = u->m_pos.x;
        v2.y = u->m_pos.y + FX32_CONST(40);
        v2.z = u->m_pos.z;
        rg.set_obj_and_pos(v2, 0);
        depth = v2.y;
        if (rg.detect_clsn())
            depth = rg.clsn_y;
        depth = u->m_pos.y - depth;
        if (depth <= FX32_CONST(1))
            depth = FX32_CONST(1);
        radius = (u->md_cc_ac_c.radius - FX32_CONST(10)) * 2 - FX_MUL(depth, 384);
        if (radius < FX32_CONST(10))
            radius = FX32_CONST(10);
        depth += FX32_CONST(60);
    } else {
        depth = FX32_CONST(60);
        radius = (u->md_cc_ac_c.radius - FX32_CONST(10)) * 2;
    }
    u->drop_shadow_rad_height(u->m_shadow_model, u->m_model.mat4x3, radius, depth, 15);
}
extern "C" void coop_king_shadow(daBombking_c *k) { /* daBombking_c::update_shadow */
    int h = k->m_pos.y, ip, scale;
    int beyond = (k->m_flags & ACTOR_MFLAG_BEYOND_FAR) != 0; /* (h only sizes the shadow; m_shadow_mtx is from m_pos) */
    if (!beyond && k->m_with_mesh_clsn.is_on_ground() == 0) {
        dBgCh_Gnd rg;
        rg.set_obj_and_pos(k->m_pos, 0);
        if (rg.detect_clsn() != 0)
            h = rg.clsn_y;
    }
    if ((k->m_flags & ACTOR_FLAG_CARRIED) != 0) {
        daPly_c *p = k->m_held_actor;
        if (p != 0)
            h = p->m_pos.y;
    }
    ip = k->m_pos.y - h;
    if (ip <= 4096)
        ip = 4096;
    scale = FX32_CONST(350) - FX_MUL(ip, 384);
    if (scale < FX32_CONST(10))
        scale = FX32_CONST(10);
    k->m_shadow_mtx = g_identity_matrix4x3;
    k->m_shadow_mtx.t.x = k->m_pos.x >> 3;
    k->m_shadow_mtx.t.y = k->m_pos.y >> 3;
    k->m_shadow_mtx.t.z = k->m_pos.z >> 3;
    if (beyond) {
#if COOP_PERF
        if (k->m_with_mesh_clsn.is_on_ground() == 0)
            s_actors_shadow_cut_king++;
#endif
        return;
    }
    k->drop_shadow_rad_height(k->m_shadow_model, k->m_shadow_mtx, scale, ip + FX32_CONST(40), 15);
}

/* ---- the rippling picture (daPicGate_c, ov080: Hazy Maze Cave's, the castle's) ----
   Every frame of a ripple, every cell (up to 30 x 30) is given its height
   (ripple_height) and its normal (build_normals). ripple_height's two FX_Div,
   and in the proximity state two integer divisions, depend on the wave
   only, not on the cell: worked out once per frame here (the same values,
   so the same heights). build_normals' calls (two subtractions, the cross
   product, VEC_Normalize) are here in line, the same arithmetic. */
struct CoopPicGateK {
    const daPicGate_c *g;
    const daPicGate_c::RippleParams *w;
    u32 create_param;
    u16 timer;
    s16 phase;
    u8 front;  /* state 0: past the wavefront, flat */
    s32 lim, speed, amp, fall;
};
static CoopPicGateK s_pic_gate_k;
static s32 coop_pic_gate_ripple(daPicGate_c *g, s32 r6) { /* daPicGate_c::ripple_height */
    CoopPicGateK *k = &s_pic_gate_k;
    const daPicGate_c::RippleParams *w = g->m_wave_params;
    u16 r4 = g->m_wave_timer;
    s32 r5res, sum;
    if (r4 == 0)
        return 0;
    if (k->g != g || k->w != w || k->timer != r4 || k->phase != g->m_wave_phase || k->create_param != g->create_param) {
        k->g = g;
        k->w = w;
        k->timer = r4;
        k->phase = g->m_wave_phase;
        k->create_param = g->create_param;
        k->front = ((unsigned char)((g->create_param >> 13) & 3)) == 0;
        if (k->front) {
            int a = 65535 / w->phase_step;
            int b = w->wavelength / a;
            k->lim = b * (w->duration - r4);
        }
        k->speed = FX_Div(65535, w->wavelength); /* advance_wave's */
        {
            int r = w->amplitude / w->duration; /* wave_amplitude(duration - timer) */
            k->amp = w->amplitude - r * (w->duration - r4);
        }
        k->fall = FX_Div(k->amp, w->radius);
    }
    if (k->front && r6 > k->lim)
        return 0;
    r5res = (s16)(FX_MUL(r6, k->speed) - k->phase);
    sum = k->amp + FX_MUL(-k->fall, r6);
    if (sum < 0)
        sum = 0;
    return FX_MUL(FX_SinIdx((unsigned short)r5res >> 4), sum);
}
/* s64 * s32 as the compiler's s64 * s64 gives it (mod 2^64), with one UMULL
   and one MUL in place of the runtime's 64-bit multiply */
static inline s64 coop_pic_gate_mul(s64 a, s32 b) {
    u32 lo = (u32)a, hi = (u32)((u64)a >> 32);
    u64 p = (u64)lo * (u32)b;
    u32 ph = (u32)(p >> 32) + hi * (u32)b - (b < 0 ? lo : 0u);
    return (s64)((u64)ph << 32 | (u32)p);
}
/* (main RAM: the ITCM has no room left for it) */
static void coop_pic_gate_normals(daPicGate_c *g) { /* daPicGate_c::build_normals */
    daPicGate_c::PaintingVertex *p = g->m_cells;
    int rows = g->m_rows, cols = g->m_cols, i, j;
#if COOP_PERF
    u16 t0 = OS_GetTickLo();
    s_actors_pic_gate_n++;
    s_actors_pic_gate_c += (u32)(rows * cols);
#endif
    for (i = 0; i < rows; i++) {
        const daPicGate_c::PaintingVertex *u = i == 0 ? p : p - rows, *d = i != 0 && i == rows - 1 ? p : p + rows;
        for (j = 0; j < cols; j++, p++, u++, d++) {
            const daPicGate_c::PaintingVertex *l = j == 0 ? p : p - 1, *r = j != 0 && j == cols - 1 ? p : p + 1; /* (j == 0 first, as there) */
            s32 ax = l->pos.x - r->pos.x, ay = l->pos.y - r->pos.y, az = l->pos.z - r->pos.z; /* ej */
            s32 bx = u->pos.x - d->pos.x, by = u->pos.y - d->pos.y, bz = u->pos.z - d->pos.z; /* ei */
            s32 nx = (s32)(((s64)ay * bz - (s64)az * by + FX32_CONST(0.5)) >> 12);
            s32 ny = (s32)(((s64)az * bx - (s64)ax * bz + FX32_CONST(0.5)) >> 12);
            s32 nz = (s32)(((s64)ax * by - (s64)ay * bx + FX32_CONST(0.5)) >> 12) >> 1;
            s64 sq = (s64)nx * nx + (s64)ny * ny + (s64)nz * nz, scale;
            CP_SetDiv64_64((u64)(FX32_ONE * FX32_ONE) << 32, (u64)sq); /* VEC_Normalize's */
            CP_SetSqrt64((u64)(sq << 2));
            scale = coop_pic_gate_mul(CP_GetDivResult64(), (s32)CP_GetSqrtResult32());
            nx = (s32)((coop_pic_gate_mul(scale, nx) + (1LL << 44)) >> 45);
            ny = (s32)((coop_pic_gate_mul(scale, ny) + (1LL << 44)) >> 45);
            nz = (s32)((coop_pic_gate_mul(scale, nz) + (1LL << 44)) >> 45);
            p->normal = GX_VECFX10(nx, ny, nz);
        }
    }
#if COOP_PERF
    s_actors_pic_gate_t += (u16)(OS_GetTickLo() - t0);
#endif
}

/* ---- the hooks ----
   ldr pc, [pc, #-4] and the address over the first two words, once the
   leading words are the retail ones: an overlay's slot holds another
   overlay's code while that one is in (and its load puts the retail words
   back: put in again the next frame). The words compared hold no branch
   (the relocatable link moves its target; a literal's offset stays). A
   function already sent elsewhere (0xe51ff004) is left alone. */
extern "C" char _ZN9dBgCh_Lin11detect_clsnEv[], _ZN9dBgCh_Lin24detect_clsn_except_slot0Ev[];
extern "C" char _ZN12dBgCh_SphCrr11detect_clsnEv[], _ZN12dBgCh_SphCrr24detect_clsn_except_slot0Ev[];
extern "C" char _ZN9dBgCh_Gnd11detect_clsnEv[];
extern "C" char _ZN7da1up_c23update_model_and_shadowEv[]; /* ov002 */
extern "C" char _ZN12daBombking_c13update_shadowEv[];   /* ov078 */
static const u32 s_actors_w_line[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd01cu, 0xe59f11d8u, 0xe1a0a000u, 0xe5915000u};
static const u32 s_actors_w_line_x_0[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd01cu, 0xe1a0a000u, 0xe28a0064u};
static const u32 s_actors_w_sphere[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd01cu, 0xe59f1318u, 0xe1a09000u, 0xe5914000u};
static const u32 s_actors_w_sphere_x_0[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd01cu, 0xe1a09000u, 0xe5990048u};
static const u32 s_actors_w_ground[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd01cu, 0xe3a01000u, 0xe1a0a000u, 0xe58d1004u};
static const u32 s_actors_w_one_up[] = {0xe92d4070u, 0xe24dd070u, 0xe1a05000u, 0xe5950384u, 0xe240000bu, 0xe3500001u};
extern "C" char _ZN11daPicGate_c13ripple_heightEi[]; /* ov080 */
/* The picture's mesh (heights, normals, border) feeds only its drawing, and
   is a function of the wave's state alone (phase, timer, origin): the update
   keeps its logic (the hit test, the slide, the timer, the phase) and the
   mesh is worked out where it is drawn, from the phase and timer its update
   had, once per picture drawn. In a session a picture runs for every player
   near it (every console runs the same logic), so pictures off our screen
   rebuilt a 15x15 mesh every frame: ~45 % of a 2-player frame in the castle
   with the caches' cost (lab LAB_CACHE). The same mesh, the same picture. */
struct CoopPicGateP {
    daPicGate_c *g;
    daPicGate_c::PaintingVertex *cells;
    s16 phase;
    u16 timer;
    u8 on;
};
#define COOP_PG_N 16
static CoopPicGateP s_pic_gate_p[COOP_PG_N];
static u32 s_pic_gate_original[4]; /* update_proximity_ripple, update_continuous_ripple, draw_ripple_image, draw_ripple_env_mapped */
typedef void (*CoopPicGateFn)(daPicGate_c *);
static CoopPicGateP *coop_pic_gate_slot(daPicGate_c *g, int make) {
    int i, fr = -1;
    for (i = 0; i < COOP_PG_N; i++) {
        if (s_pic_gate_p[i].g == g && s_pic_gate_p[i].cells == g->m_cells)
            return &s_pic_gate_p[i];
        if (fr < 0 && !s_pic_gate_p[i].on)
            fr = i;
    }
    if (!make || fr < 0)
        return 0;
    s_pic_gate_p[fr].g = g;
    s_pic_gate_p[fr].cells = g->m_cells;
    return &s_pic_gate_p[fr];
}
extern "C" void coop_limb_rig_reset(void); /* (coop_two.cpp) */
extern "C" void coop_ping_reset(void) { /* a new stage */
    coop_limb_rig_reset();
    int i;
    for (i = 0; i < COOP_PG_N; i++)
        s_pic_gate_p[i].g = 0, s_pic_gate_p[i].on = 0;
}
static void coop_pic_gate_upd(daPicGate_c *g, int k) {
    s16 ph = g->m_wave_phase;
    u16 n = g->m_num_cells;
    u8 rows = g->m_rows;
    CoopPicGateP *sl = coop_pic_gate_slot(g, 1);
    if (sl == 0) { /* (no slot: as it was) */
        ((CoopPicGateFn)s_pic_gate_original[k])(g);
        return;
    }
    g->m_num_cells = 0; /* its cell loops run none */
    g->m_rows = 0;
    ((CoopPicGateFn)s_pic_gate_original[k])(g);
    g->m_num_cells = n;
    g->m_rows = rows;
    if (g->m_wave_phase != ph) { /* it went through its mesh: that one is due */
        sl->phase = ph;
        sl->timer = g->m_wave_timer;
        sl->on = 1;
    }
}
static void coop_pic_gate_draw(daPicGate_c *g, int k) {
    CoopPicGateP *sl = coop_pic_gate_slot(g, 0);
    if (sl != 0 && sl->on) {
        s16 ph = g->m_wave_phase;
        u16 t = g->m_wave_timer;
        int i;
        g->m_wave_phase = sl->phase;
        g->m_wave_timer = sl->timer;
        for (i = 0; i < g->m_num_cells; i++)
            g->m_cells[i].pos.z = coop_pic_gate_ripple(g, g->m_cells[i].dist);
        coop_pic_gate_normals(g);
        g->flatten_frame();
        g->m_wave_phase = ph;
        g->m_wave_timer = t;
        sl->on = 0;
    }
    ((CoopPicGateFn)s_pic_gate_original[k])(g);
}
static void coop_pic_gate_upd_p(daPicGate_c *g) { coop_pic_gate_upd(g, 0); }
static void coop_pic_gate_upd_c(daPicGate_c *g) { coop_pic_gate_upd(g, 1); }
static void coop_pic_gate_draw_i(daPicGate_c *g) { coop_pic_gate_draw(g, 2); }
static void coop_pic_gate_draw_e(daPicGate_c *g) { coop_pic_gate_draw(g, 3); }
extern "C" char _ZN11daPicGate_c23update_proximity_rippleEv[], _ZN11daPicGate_c24update_continuous_rippleEv[];
extern "C" char _ZN11daPicGate_c17draw_ripple_imageEv[], _ZN11daPicGate_c22draw_ripple_env_mappedEv[];
extern "C" u32 s_states[24]; /* ov080 .bss: 4 rows of 3 member pointers (function, adjust) */
static const u32 s_actors_w_pic_gate_up_p[] = {0xe92d41f0u, 0xe1a05000u, 0xebfffb4cu, 0xe59f0084u};
static const u32 s_actors_w_pic_gate_up_c[] = {0xe92d41f0u, 0xe1a05000u, 0xe5950008u, 0xe1a00420u};
/* every frame: the state table's handlers ours, once ov080 is the overlay
   there (its code is checked first: another overlay's .bss shares the address) */
static void coop_pic_gate_table(void) {
    const u32 *a = (const u32 *)(void *)_ZN11daPicGate_c23update_proximity_rippleEv, *b = (const u32 *)(void *)_ZN11daPicGate_c24update_continuous_rippleEv;
    u32 orig[4], to[4];
    int i, k;
    for (i = 0; i < 4; i++)
        if (a[i] != s_actors_w_pic_gate_up_p[i] || b[i] != s_actors_w_pic_gate_up_c[i])
            return;
    orig[0] = (u32)a;
    orig[1] = (u32)b;
    orig[2] = (u32)(void *)_ZN11daPicGate_c17draw_ripple_imageEv;
    orig[3] = (u32)(void *)_ZN11daPicGate_c22draw_ripple_env_mappedEv;
    to[0] = (u32)&coop_pic_gate_upd_p;
    to[1] = (u32)&coop_pic_gate_upd_c;
    to[2] = (u32)&coop_pic_gate_draw_i;
    to[3] = (u32)&coop_pic_gate_draw_e;
    for (i = 0; i < 24; i++)
        for (k = 0; k < 4; k++)
            if (s_states[i] == orig[k]) {
                s_pic_gate_original[k] = orig[k];
                s_states[i] = to[k];
            }
}

extern "C" char _ZN11daPicGate_c13build_normalsEv[];
static const u32 s_actors_w_pic_gate_rip[] = {0xe92d40f0u, 0xe24dd004u, 0xe1a07000u, 0xe2870c01u, 0xe1d04bb6u, 0xe1a06001u};
static const u32 s_actors_w_pic_gate_normal[] = {COOP_ARM_PUSH_R4_R11_LR, 0xe24dd02cu, 0xe1a0a000u, 0xe5da01bbu, 0xe59a91a0u, 0xe3a08000u};
static const u32 s_actors_w_king[] = {0xe92d41f0u, 0xe24dd058u, 0xe1a04000u, 0xe2840e11u, 0xe5945060u};
static void coop_actors_hook(void *fn, void *to, const u32 *w, int n) {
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
#define COOP_AC_HOOK(fn, to, w) coop_actors_hook((void *)(fn), (void *)&(to), (w), sizeof(w) / sizeof((w)[0]))
/* the same, the function's first two words (no pc-relative one) kept in
   `tramp` with a jump back past them: its retail body, callable */
static void coop_actors_hook_t(void *fn, void *to, const u32 *w, int n, u32 *tramp) {
    volatile u32 *f = (volatile u32 *)fn;
    int i;
    if (f[0] == COOP_ARM_LDR_PC_NEXT)
        return;
    for (i = 0; i < n; i++)
        if (f[i] != w[i])
            return;
    tramp[0] = f[0];
    tramp[1] = f[1];
    tramp[2] = COOP_ARM_LDR_PC_NEXT;
    tramp[3] = (u32)fn + 8;
    DC_FlushRange(tramp, 16);
    IC_InvalidateRange(tramp, 16);
    coop_actors_hook(fn, to, w, n);
}
/* dBgW_Kc::detect_clsn(dBgCh_Gnd&) (ITCM): each floor prism's plane height
   under the probe, H = vtx.y + dy, is known right after its FX_Div, but
   retail tests it (above the octree's floor, above the best so far, below
   the probe) only after the 3 edge dots, the front-side test, the surface
   lookup and should_pass_through_impl: the probe walks down to the octree's
   bottom, so most prisms are lower floors that fail it. Those tests are
   pure but for get_surface_info's fill of the scratch g_kc_scratch_pc.surface,
   which every reader fills first. Patched at +0x25c (after dy = r6): a jump
   to sKcGndT, the H tests (continue = +0x418), the displaced ldrh, back. */
extern "C" char _ZN7dBgW_Kc11detect_clsnER9dBgCh_Gnd[];
/* the trampoline's 14 words, in the ITCM (no I-cache miss): written at the patch */
#pragma section ITCM begin
extern "C" asm void coop_kc_ground_t(void) {
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
    mov r0, r0
}
#pragma section ITCM end
static const u32 s_actors_w_kc_ground[] = {0xe1a00140u, 0xe2606000u, 0xe1d710b8u, 0xe3a02006u}; /* +0x254 */
static const u32 s_actors_w_kc_ground_h[] = {0xe59b1004u, 0xe5990018u, 0xe0861001u, 0xe1510000u, 0xba00000fu,
                                 0xe59d0014u, 0xe1500001u, 0xaa00000cu, 0xe59d0028u, 0xe1500001u}; /* +0x3c4 */
/* its offsets */
#define COOP_KG_CHECK    0x254 /* s_actors_w_kc_ground's words */
#define COOP_KG_AT       0x25c /* the patched word (the ldrh after dy = r6) */
#define COOP_KG_BACK     0x260 /* the trampoline's way back */
#define COOP_KG_H_CHECK  0x3c4 /* s_actors_w_kc_ground_h: retail's own H tests */
#define COOP_KG_CONTINUE 0x418 /* the next prism */
#define COOP_KG_WORD(o)  ((o) / 4)
/* the trampoline's words */
#define COOP_KG_LDR_R1_FP_4     0xe59b1004u /* ldr r1, [fp, #4]     vtx.y */
#define COOP_KG_LDR_R0_SB_18    0xe5990018u /* ldr r0, [sb, #0x18]  origin.y */
#define COOP_KG_ADD_R1_R6_R1    0xe0861001u /* add r1, r6, r1       H */
#define COOP_KG_CMP_R1_R0       0xe1510000u /* cmp r1, r0 */
#define COOP_KG_BLT_OUT         0xba000007u /* blt t[13] */
#define COOP_KG_LDR_R0_SP_14    0xe59d0014u /* ldr r0, [sp, #0x14]  best_y */
#define COOP_KG_CMP_R0_R1       0xe1500001u /* cmp r0, r1 */
#define COOP_KG_BGE_OUT         0xaa000004u /* bge t[13] */
#define COOP_KG_LDR_R0_SP_28    0xe59d0028u /* ldr r0, [sp, #0x28]  raw_y */
#define COOP_KG_BLE_OUT         0xda000001u /* ble t[13] */
#define COOP_KG_LDRH_R1_R7_8    0xe1d710b8u /* ldrh r1, [r7, #8]    (displaced) */
static u32 coop_arm_b(u32 at, u32 to, u32 cond) {
    return cond << COOP_ARM_COND_SHIFT | COOP_ARM_B_ANY_COND | (((to - (at + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
}
static void coop_kc_ground_patch(void) {
    volatile u32 *f = (volatile u32 *)_ZN7dBgW_Kc11detect_clsnER9dBgCh_Gnd;
    u32 base = (u32)f, *t = (u32 *)(void *)&coop_kc_ground_t;
    int i;
    if (f[COOP_KG_WORD(COOP_KG_AT)] != s_actors_w_kc_ground[2])
        return; /* (patched, or not this body) */
    for (i = 0; i < 4; i++)
        if (f[COOP_KG_WORD(COOP_KG_CHECK) + i] != s_actors_w_kc_ground[i])
            return;
    for (i = 0; i < 10; i++)
        if (f[COOP_KG_WORD(COOP_KG_H_CHECK) + i] != s_actors_w_kc_ground_h[i])
            return;
    t[0] = COOP_KG_LDR_R1_FP_4;
    t[1] = COOP_KG_LDR_R0_SB_18;
    t[2] = COOP_KG_ADD_R1_R6_R1;
    t[3] = COOP_KG_CMP_R1_R0;
    t[4] = COOP_KG_BLT_OUT;
    t[5] = COOP_KG_LDR_R0_SP_14;
    t[6] = COOP_KG_CMP_R0_R1;
    t[7] = COOP_KG_BGE_OUT;
    t[8] = COOP_KG_LDR_R0_SP_28;
    t[9] = COOP_KG_CMP_R0_R1;
    t[10] = COOP_KG_BLE_OUT;
    t[11] = COOP_KG_LDRH_R1_R7_8;
    t[12] = coop_arm_b((u32)&t[12], base + COOP_KG_BACK, COOP_ARM_COND_AL);
    t[13] = coop_arm_b((u32)&t[13], base + COOP_KG_CONTINUE, COOP_ARM_COND_AL);
    DC_FlushRange(t, 14 * 4);
    IC_InvalidateRange(t, 14 * 4);
    f[COOP_KG_WORD(COOP_KG_AT)] = coop_arm_b(base + COOP_KG_AT, (u32)t, COOP_ARM_COND_AL);
    DC_FlushRange((const void *)&f[COOP_KG_WORD(COOP_KG_AT)], 4);
    IC_InvalidateRange((void *)&f[COOP_KG_WORD(COOP_KG_AT)], 4);
}
#if COOP_OPT_KCGND_DIV
/* The same function, one step earlier: each floor prism's
   dy = -(FX_Div(N, ny) >> 2) (+0x250: N in r0, ny in r1, ny >= 9 there), then
   H = vtx.y + dy must pass H >= origin.y, H > best_y and H < raw_y, or the
   prism is left (continue = +0x418), all three pure. FX_Div is
   (trunc(N << 32 / ny) + 2^19) >> 20, within 1 of X = 4096 N / ny while
   |X| < 2^31 (|N| < 2^20 here), so with L = max(best_y, origin.y - 1):
     ny * (vtx.y - L + 4) <= 1024 N      gives H <= L - 3 (fails the first two),
     ny * (vtx.y - raw_y - 4) >= 1024 N   gives H >= raw_y + 4 (fails the last),
   in 64 bits. Either one: the prism goes on as retail's continue, before
   the division (nothing else written: dx, dz kept, r6 rewritten by the next
   prism). Else FX_Div itself, its result back at +0x254. The hardware
   divider then holds the last division made: the same on every console,
   since the bound reads only the probe and the prism. */
extern "C" fx32 FX_Div(fx32, fx32);
extern "C" asm void coop_kc_ground_div(void) {
    add     r2, r0, #0x100000
    cmp     r2, #0x200000
    bhs     GD_div
    cmp     r1, #9
    blt     GD_div
    stmdb   sp!, {r4, r5}
    ldr     r2, [r11, #4]
    ldr     r3, [sp, #0x1c]
    ldr     r12, [r9, #0x18]
    sub     r12, r12, #1
    cmp     r3, r12
    movlt   r3, r12
    sub     r3, r2, r3
    add     r3, r3, #4
    smull   r4, r5, r3, r1
    mov     r12, r0, asr #22
    mov     r3, r0, lsl #10
    subs    r3, r3, r4
    sbcs    r12, r12, r5
    bge     GD_out
    ldr     r3, [sp, #0x30]
    sub     r3, r2, r3
    sub     r3, r3, #4
    smull   r4, r5, r3, r1
    mov     r12, r0, asr #22
    mov     r3, r0, lsl #10
    subs    r4, r4, r3
    sbcs    r5, r5, r12
    bge     GD_out
    ldmia   sp!, {r4, r5}
GD_div:
    b       FX_Div
GD_out:
    ldmia   sp!, {r4, r5}
    add     pc, lr, #0x1c4
}
/* bl FX_Div at +0x250 becomes bl coop_kc_ground_div (its neighbours checked) */
#define COOP_KG_DIV_CALL     0x250
#define COOP_KG_ADD_R0_R0_R3 0xe0800003u /* add r0, r0, r3 (before) */
#define COOP_KG_MOV_R0_ASR_2 0xe1a00140u /* mov r0, r0, asr #2 (after) */
#define COOP_KG_RSB_R6_R0    0xe2606000u /* rsb r6, r0, #0 */
static u32 coop_arm_blob(u32 at, u32 to) {
    return COOP_ARM_BL | (((to - (at + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
}
static void coop_kc_ground_div_patch(void) {
    volatile u32 *f = (volatile u32 *)_ZN7dBgW_Kc11detect_clsnER9dBgCh_Gnd;
    u32 at = (u32)f + COOP_KG_DIV_CALL;
    if (f[COOP_KG_WORD(COOP_KG_DIV_CALL) - 1] != COOP_KG_ADD_R0_R0_R3 || f[COOP_KG_WORD(COOP_KG_DIV_CALL) + 1] != COOP_KG_MOV_R0_ASR_2 ||
        f[COOP_KG_WORD(COOP_KG_DIV_CALL) + 2] != COOP_KG_RSB_R6_R0)
        return; /* (not this body) */
    u32 from = coop_arm_blob(at, (u32)&FX_Div), to = coop_arm_blob(at, (u32)(void *)&coop_kc_ground_div);
    if (COOP_COLL_OFF(128)) { /* (retail's call back) */
        u32 t = from;
        from = to;
        to = t;
    }
    if (f[COOP_KG_WORD(COOP_KG_DIV_CALL)] != from)
        return; /* (as it should be already) */
    f[COOP_KG_WORD(COOP_KG_DIV_CALL)] = to;
    DC_FlushRange((const void *)&f[COOP_KG_WORD(COOP_KG_DIV_CALL)], 4);
    IC_InvalidateRange((void *)&f[COOP_KG_WORD(COOP_KG_DIV_CALL)], 4);
}
#endif
#if COOP_OPT_KCGND_NZ
/* The same function's is_near_zero_divisor(ny) at +0x208 (bl, then cmp r0, #0
   and bne continue at +0x418), every floor prism: ny > 0 there (ble at
   +0x1d8), so |ny| <= 8 is ny <= 8: cmp r0, #8 (r0 = ny), ble continue,
   a nop. r0..r3 and r12 are written before they are read again after it
   (+0x214..+0x230), as after the call. */
extern "C" char _ZN7dBgW_Kc20is_near_zero_divisorEi[];
#define COOP_KG_NZ_CHECK      0x1d0 /* ldrsh, cmp, ble: ny > 0 */
#define COOP_KG_NZ_CALL       0x208 /* bl is_near_zero_divisor, cmp, bne */
#define COOP_KG_LDRSH_R0_R0_2 0xe1d000f2u /* ldrsh r0, [r0, #2] */
#define COOP_KG_CMP_R0_0      0xe3500000u /* cmp r0, #0 */
#define COOP_KG_BLE_CONTINUE  0xda00008eu /* ble +0x418 */
#define COOP_KG_BNE_CONTINUE  0x1a000080u /* bne +0x418 */
#define COOP_KG_CMP_R0_8      0xe3500008u /* cmp r0, #8 */
static void coop_kc_ground_nz_patch(void) {
    volatile u32 *f = (volatile u32 *)_ZN7dBgW_Kc11detect_clsnER9dBgCh_Gnd;
    u32 base = (u32)f;
    if (f[COOP_KG_WORD(COOP_KG_NZ_CHECK)] != COOP_KG_LDRSH_R0_R0_2 || f[COOP_KG_WORD(COOP_KG_NZ_CHECK) + 1] != COOP_KG_CMP_R0_0 ||
        f[COOP_KG_WORD(COOP_KG_NZ_CHECK) + 2] != COOP_KG_BLE_CONTINUE)
        return; /* (not this body) */
    u32 retail[3], fast[3];
    const u32 *from, *to;
    int i;
    retail[0] = COOP_ARM_BL | ((((u32)_ZN7dBgW_Kc20is_near_zero_divisorEi - (base + COOP_KG_NZ_CALL + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
    retail[1] = COOP_KG_CMP_R0_0;
    retail[2] = COOP_KG_BNE_CONTINUE;
    fast[0] = COOP_KG_CMP_R0_8;
    fast[1] = coop_arm_b(base + COOP_KG_NZ_CALL + 4, base + COOP_KG_CONTINUE, COOP_ARM_COND_LE); /* ble +0x418 */
    fast[2] = COOP_ARM_NOP;                                /* mov r0, r0 */
    from = retail;
    to = fast;
    if (COOP_COLL_OFF(512)) { /* (retail's call back) */
        from = fast;
        to = retail;
    }
    for (i = 0; i < 3; i++)
        if (f[COOP_KG_WORD(COOP_KG_NZ_CALL) + i] != from[i])
            return; /* (as it should be already) */
    for (i = 0; i < 3; i++)
        f[COOP_KG_WORD(COOP_KG_NZ_CALL) + i] = to[i];
    DC_FlushRange((const void *)&f[COOP_KG_WORD(COOP_KG_NZ_CALL)], 12);
    IC_InvalidateRange((void *)&f[COOP_KG_WORD(COOP_KG_NZ_CALL)], 12);
}
#endif
/* every frame (coop_cap_hook_in) */
extern "C" void coop_anim_tick(void); /* coop_anim.cpp: the kept animation files */
extern "C" void coop_actor_index_tick(void); /* coop_alist.cpp: the actor list's index */
extern "C" void coop_fast_tick(void); /* coop_fast.cpp: faster retail hot spots */
extern "C" void coop_memo_tick(void); /* coop_memo.cpp: results kept between frames */
extern "C" void coop_draw_tick(void); /* coop_draw.cpp: the draw path's hooks */
extern "C" void coop_bones_tick(void); /* coop_bones.cpp: the bone-tree walks */
#if COOP_FIX_TPSYNC
/* every player's warp request kept in a session (coop_two.cpp): LinkSettings' three */
extern "C" u8 is_player_warping(int);
extern "C" void warp_player(int, int);
extern "C" void clear_player_warp(int);
extern "C" u8 coop_warp_is_warping(int player);
extern "C" void coop_warp_warp(int player, int destination);
extern "C" void coop_warp_clear(int player);
static const u32 s_actors_w_warp_is[] = {0xe92d4000u, 0xe24dd004u};
static const u32 s_actors_w_warp_warp[] = {0xe92d4030u, 0xe24dd004u};
static const u32 s_actors_w_warp_clear[] = {0xe92d4010u, 0xe1a04000u};
#endif
extern "C" void coop_actor_hooks(void) {
    coop_anim_tick();
    coop_actor_index_tick();
    coop_fast_tick();
    coop_memo_tick();
    coop_draw_tick();
    coop_bones_tick();
    COOP_AC_HOOK(_ZN9dBgCh_Lin11detect_clsnEv, coop_line_collision, s_actors_w_line);
    COOP_AC_HOOK(_ZN9dBgCh_Lin24detect_clsn_except_slot0Ev, coop_line_collision_x_0, s_actors_w_line_x_0);
    COOP_AC_HOOK(_ZN12dBgCh_SphCrr11detect_clsnEv, coop_sphere_collision, s_actors_w_sphere);
    COOP_AC_HOOK(_ZN12dBgCh_SphCrr24detect_clsn_except_slot0Ev, coop_sphere_collision_x_0, s_actors_w_sphere_x_0);
    COOP_AC_HOOK(_ZN9dBgCh_Gnd11detect_clsnEv, coop_ground_collision, s_actors_w_ground);
    COOP_AC_HOOK(_ZN10dBgW_KcMbg11detect_clsnER9dBgCh_Gnd, coop_moving_mesh_ground, s_actors_w_moving_mesh_ground);
    COOP_AC_HOOK(_ZN10dBgW_KcMbg11detect_clsnER9dBgCh_Lin, coop_moving_mesh_line, s_actors_w_moving_mesh_line);
    coop_actors_hook_t((void *)_ZN10dBgW_KcMbg11detect_clsnER12dBgCh_SphCrr, (void *)&coop_moving_mesh_sphere, s_actors_w_moving_mesh_sphere,
                 sizeof(s_actors_w_moving_mesh_sphere) / sizeof(s_actors_w_moving_mesh_sphere[0]), s_moving_mesh_sphere_t);
    COOP_AC_HOOK(_ZN7da1up_c23update_model_and_shadowEv, coop_one_up_pose, s_actors_w_one_up);
    COOP_AC_HOOK(_ZN12daBombking_c13update_shadowEv, coop_king_shadow, s_actors_w_king);
    COOP_AC_HOOK(_ZN11daPicGate_c13ripple_heightEi, coop_pic_gate_ripple, s_actors_w_pic_gate_rip);
    COOP_AC_HOOK(_ZN11daPicGate_c13build_normalsEv, coop_pic_gate_normals, s_actors_w_pic_gate_normal);
#if COOP_FIX_TPSYNC
    COOP_AC_HOOK(is_player_warping, coop_warp_is_warping, s_actors_w_warp_is);
    COOP_AC_HOOK(warp_player, coop_warp_warp, s_actors_w_warp_warp);
    COOP_AC_HOOK(clear_player_warp, coop_warp_clear, s_actors_w_warp_clear);
#endif
    coop_kc_ground_patch();
#if COOP_OPT_KCGND_DIV
    coop_kc_ground_div_patch();
#endif
#if COOP_OPT_KCGND_NZ
    coop_kc_ground_nz_patch();
#endif
    coop_gm_check();
    coop_pic_gate_table();
#if COOP_PERF
    if (++s_actors_log_frame >= 256) { /* totals over 256 frames */
        s_actors_log_frame = 0;
        coop_log(75, (int)(s_actors_coin_main % 1000000), (int)(s_actors_coin_slow % 1000000), (int)(s_actors_coin_ray % 1000000));
        coop_log(76, (int)(s_actors_far_cut % 1000000), (int)(s_actors_far_sqrt % 1000000), 0);
        coop_log(77, (int)(s_actors_shadow_cut_one_up % 1000000), (int)(s_actors_shadow_cut_king % 1000000), 0);
        coop_log(78, (int)(s_actors_pic_gate_t % 1000000), (int)s_actors_pic_gate_n, (int)(s_actors_pic_gate_c % 1000000)); /* 78 normals: ticks calls cells */
        s_actors_pic_gate_t = s_actors_pic_gate_n = s_actors_pic_gate_c = 0;
        s_actors_coin_main = s_actors_coin_slow = s_actors_coin_ray = 0;
        s_actors_far_cut = s_actors_far_sqrt = 0;
        s_actors_shadow_cut_one_up = s_actors_shadow_cut_king = 0;
    }
#endif
}
