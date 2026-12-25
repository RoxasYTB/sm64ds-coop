/* coop_world.cpp's part (classes.inc includes it): WP-B4 with no lockstep (INVENTAIRE-1.4.md §4):
   the Big Bully (LLL), the Chill Bully (SL), Chief Chilly and his arena's ice (EXwb).

   Who decides (INVENTAIRE §0):
    - what our player does to the boss (a hit, a push) and what the boss does to our player (a bump
      that hurts it): our console, at once, as retail plays it. The boss's answer then goes out (its
      course, its speed, where it was, our frame: B4_KNOCK, B4_CHIT, B4_CBUMP) and every other console
      plays it on its copy as retail would take it (a Bully knocked back takes no second knock;
      Chief Chilly only while he chases). The hurt stays its victim's. A puppet marks nothing here
      (cc.inc), and coop_b4_meet keeps the core's COOP_WEV_HIT of these out: the answer is the only
      thing sent.
    - what is decisive: the level authority alone. A Bully's fall in the lava or a pit (B4_DIE);
      Chief Chilly off the edge, at the edge, back from it, beaten (B4_CSTATE); the arena's ice he
      lands on (B4_ICE). Elsewhere those transitions wait for its event (a hit on Chief Chilly at the
      edge goes to the authority: B4_CHIT 1).
    - the rest (the chase, the turns, the hops): each console's own retail code, a prediction, eased
      to the authority's snapshot. Its snapshot goes first in its record (coop_b4_snap_first: 1 frame
      in 2, every frame for a second after a change), not through the core's scan (40 actors a frame).
   Each console plays the talks with its own player (intro, defeat) and spawns its own star or key
   when its copy is beaten (once everywhere: the authority's event). The Big Bully's three
   (LLL star 2, PROFILE_DONKETU spawned by it, no id of their own) are each console's, but a knock
   and a fall in the lava on one console go to the others on the Big Bully's id (B4_MKNOCK,
   B4_MDIE: the console whose copy fell decides, the first one), so it comes down everywhere once
   they are beaten. The other Bullies run retail, unshared here. */
#include "game/actors/enemy/bully_base.h"
#include "game/actors/enemy/bully.h"
#include "game/actor/enemy_defeat_ids.h"
#include "game/actors/boss/big_bully.h"
#include "game/actors/boss/chief_chilly.h"
#include "game/actors/object/chilly_arena_ice.h"
#include "engine/collision/terrain_query_ground.h"
#include "engine/collision/surface_params.h"
#include "engine/file/shared_file_ref.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "nitro/fx/fx_trigonometry.h"

extern daPly_c *g_closest_player_cache;             /* closest_player's answer, this actor */
extern "C++" void play_bank3_sound_at_position(unsigned int a, const FxVec3 *b);
extern daKing_Donketu_c::MachineState s_king_donketu_intro_talk_state, s_intro_talk_end_state,
        s_king_donketu_chase_state, s_turn_to_spawn_state, s_hit_reaction_state, s_knocked_off_edge_state,
        s_first_waypoint_hop_state, s_waypoint_hop_state, s_leap_to_spawn_state, s_jump_end_state,
        s_edge_wobble_state, s_defeat_fall_state, s_defeat_cutscene1_state, s_defeat_cutscene2_state,
        s_defeat_cutscene3_state, s_defeat_state;
extern AnimationFileRef g_king_ice_donketu_hit_animation_file;
extern DaObjEwbIceState s_ewb_ice_report_state, s_ewb_ice_sink_state, s_ewb_ice_arena_state;

/* lab counters: 0 snapshots out 1 snapshots taken 2 eased 3 states forced 4 answers out (ours)
   5 answers played 6 answers not taken (retail's no) 7 decisive out (authority) 8 decisive played
   9 ice out 10 ice played 11 decisive held (not the authority) 12 edge hits asked 13 locks
   released 14 locks run out 15 snapshots dropped (another state, or ours held) */
u32 g_coop_b4_st[16];
#define B4_ST(i) (g_coop_b4_st[i]++)
/* the boss here, each frame (the lab: /api/mem): x, y, z (units), state, hits (Chief Chilly) or
   the Big Bully's count, our frame, its id, the ice broken here (bit: B index, C 8 + index, A 16) */
s32 g_coop_b4_dbg[8];

#define COOP_B4_BSNAP 12   /* a Bully's snapshot */
#define COOP_B4_CSNAP 13   /* Chief Chilly's */
#define COOP_B4_HOT   30   /* frames of a snapshot every frame after a change */
#define COOP_B4_LOCK  12   /* frames our own answer holds against the authority's older snapshots */
#define COOP_B4_MIS    6   /* the authority's snapshots in another state: its state put here */
#define COOP_B4_EASE_FAR (400 << 12)

/* CoopWorldEv.arg[0] of a COOP_WEV_CLASS about one of these */
enum {
    B4_KNOCK = 0x41,  /* (a Bully) knocked back: [1] walk anim (1) | our frame << 1, [2] its course >> 8,
                         [3] its speed (units), [4..7] x, z where it was (units) */
    B4_MEGA = 0x42,   /* (a Bully) sent flying by a mega player: [1] its aid, [2..3] its course */
    B4_DIE = 0x43,    /* (a Bully, the authority) in the lava (0) or a pit (1): [1] how | height over the
                         lava << 2, [2..7] x, y, z (units) */
    B4_MKNOCK = 0x44, /* | k (1..3): one of the Big Bully's three knocked back (on the Big Bully's id): as B4_KNOCK */
    B4_MDIE = 0x48,   /* | k (1..3): one of the three in the lava or a pit (the console whose copy fell): as B4_DIE;
                         [1] bit 1: told again for a newcomer (gone at once, counted) */
    B4_CHIT = 0x51,   /* (Chief Chilly) hit: [1] 0 while he chases (A), 1 at the edge (asked of the
                         authority) | our frame << 1, [2] course >> 8, [3] speed, [4..7] x, z */
    B4_CBUMP = 0x52,  /* (Chief Chilly) turned back after hurting our player: as B4_CHIT */
    B4_CSTATE = 0x53, /* (Chief Chilly, the authority) a decisive state: [1] its index | hits << 4 |
                         back from the edge << 6, [2..7] x, y, z */
    B4_ICE = 0x61     /* (an arena ice, the authority) broken (sinks, or falls: the arena) */
};

/* Chief Chilly's states, by index (the snapshot's) */
enum {
    B4C_INTRO, B4C_INTRO_END, B4C_CHASE, B4C_TURN, B4C_HIT, B4C_OFF_EDGE, B4C_HOP1, B4C_HOP, B4C_LEAP,
    B4C_JUMP_END, B4C_WOBBLE, B4C_FALL, B4C_CUT1, B4C_CUT2, B4C_CUT3, B4C_DEFEAT, B4C_N
};
static daKing_Donketu_c::MachineState *const s_b4_cst[B4C_N] = {
    &s_king_donketu_intro_talk_state, &s_intro_talk_end_state, &s_king_donketu_chase_state,
    &s_turn_to_spawn_state, &s_hit_reaction_state, &s_knocked_off_edge_state, &s_first_waypoint_hop_state,
    &s_waypoint_hop_state, &s_leap_to_spawn_state, &s_jump_end_state, &s_edge_wobble_state,
    &s_defeat_fall_state, &s_defeat_cutscene1_state, &s_defeat_cutscene2_state, &s_defeat_cutscene3_state,
    &s_defeat_state
};
#define B4C_BRAKE_AFTER_HIT 2 /* (chief_chilly.cpp's CHASE_PHASE_BRAKE_AFTER_HIT) */

/* the Bullies' files (bully_base.cpp's), states' anims */
enum { B4_OTS_DEATH = 1, B4_OTS_HIT = 2, B4_OTS_LEDGE = 3, B4_OTS_WALK = 4 };

static struct {
    s32 F;           /* our frame when the boss's code last ran */
    u16 wid, prof;   /* the boss here (wid COOP_WID_NONE: none) */
    u8 lock;         /* frames our own answer holds (the authority's snapshots from before it) */
    u8 hot;          /* frames of a snapshot every frame */
    u8 mis;          /* the authority's snapshots in another state, in a row */
    u8 bypass;       /* 1: Chief Chilly's next change is an event's (not held) */
    u8 ask;          /* frames before we ask the authority again (a hit at the edge) */
    u8 last;         /* (the authority) its state byte in the last snapshot */
    s8 level;
    u8 mdead;        /* the Big Bully's three fallen here (bit k) */
    u8 mask;         /* the session's members last frame */
    u8 rejoin;       /* frames before the authority tells a newcomer what is done for good */
    u8 told;         /* ...of it, the events out already (the queue was full) */
    u8 pad[3];
} s_b4 = {0, COOP_WID_NONE, 0, 0, 0, 0, 0, 0, 0, -128, 0, 0, 0, 0, {0, 0, 0}};

/* ---- small helpers ---- */
static s32 coop_b4_g16(const u8 *d) { return (s32)(s16)coop_w_get16(d); }
static u8 coop_b4_s8(s32 v) { return (u8)(s8)(v > 127 ? 127 : v < -127 ? -127 : v); }
static void coop_b4_put_xyz(const FxVec3 *p, u8 *d) {
    coop_w_put16(d + 0, (u32)(p->x >> 12));
    coop_w_put16(d + 2, (u32)(p->y >> 12));
    coop_w_put16(d + 4, (u32)(p->z >> 12));
}
static void coop_b4_get_xyz(const u8 *d, FxVec3 *p) {
    p->x = coop_b4_g16(d + 0) << 12 | 0x800;
    p->y = coop_b4_g16(d + 2) << 12 | 0x800;
    p->z = coop_b4_g16(d + 4) << 12 | 0x800;
}
static s32 coop_b4_adiff(s16 a, s16 b) { s16 d = (s16)(a - b); return d < 0 ? -d : d; }
/* FX_MUL without the 64-bit product (Thumb: no smull, and no _ll_mul in the link): |a| < 2^27, |b| <= 1.0 */
static s32 coop_b4_fxmul(s32 a, s32 b) { return ((a >> 4) * (b >> 4)) >> 4; }
/* our frames since the sender's (its low 7 bits): the frames its copy ran on since, about */
static s32 coop_b4_age(u32 f7) {
    s32 age = (s32)((u32)(s_w.s.F + 1 - f7) & 0x7f);
    return age > 20 ? 20 : age;
}
/* a slide of speed hs slowed by dec a frame, frames times: its way (fx32) and its speed after */
static s32 coop_b4_slide(s32 hs, s32 dec, s32 frames, s32 *now) {
    s32 d = 0;
    while (frames-- > 0 && hs > 0) {
        hs -= dec;
        if (hs < 0)
            hs = 0;
        d += hs;
    }
    *now = hs;
    return d;
}
/* a puts at x0, z0 carried d (fx32) along course c, if not far from where it is here */
static void coop_b4_put_at(dActor_c *a, s32 x0, s32 z0, s16 c, s32 d) {
    s32 x = x0 + coop_b4_fxmul(d, FX_SinIdx((u16)c >> 4)), z = z0 + coop_b4_fxmul(d, FX_CosIdx((u16)c >> 4));
    s32 ex = x - a->m_pos.x, ez = z - a->m_pos.z;
    if (coop_w_abs(ex) + coop_w_abs(ez) > (600 << 12))
        return; /* (far off here: the snapshots bring it) */
    a->m_pos.x += ex; a->m_pos.z += ez;
    a->m_prev_pos.x += ex; a->m_prev_pos.z += ez;
}
/* a eased toward the snapshot's place (d: x, y, z) carried by its course and speed */
static void coop_b4_ease(dActor_c *a, const u8 *d, s16 c, s32 hs, s32 age) {
    FxVec3 t;
    s32 ex, ey, ez;
    coop_b4_get_xyz(d, &t);
    if (hs != 0) {
        t.x += coop_b4_fxmul(hs, FX_SinIdx((u16)c >> 4)) * age;
        t.z += coop_b4_fxmul(hs, FX_CosIdx((u16)c >> 4)) * age;
    }
    ex = t.x - a->m_pos.x; ey = t.y - a->m_pos.y; ez = t.z - a->m_pos.z;
    if (coop_w_abs(ex) + coop_w_abs(ey) + coop_w_abs(ez) <= COOP_B4_EASE_FAR) {
        ex -= ex >> 2; ey -= ey >> 2; ez -= ez >> 2; /* (three quarters now) */
    }
    a->m_pos.x += ex; a->m_pos.y += ey; a->m_pos.z += ez;
    a->m_prev_pos.x += ex; a->m_prev_pos.y += ey; a->m_prev_pos.z += ez;
    B4_ST(2);
}
/* angles and speeds toward the snapshot's, past what its bytes can tell */
static void coop_b4_ease_rest(dActor_c *a, s16 ang, s16 c, s32 hs, s32 vy) {
    if (coop_b4_adiff(a->m_angle.y, ang) > 0x200)
        a->m_angle.y = ang;
    if (coop_b4_adiff(a->m_prev_angle.y, c) > 0x200)
        a->m_prev_angle.y = c;
    if (coop_w_abs(a->m_horz_speed - hs) > 0x2000)
        a->m_horz_speed = hs;
    if (coop_w_abs(a->m_speed.y - vy) > 0x3000)
        a->m_speed.y = vy;
}
/* a boss of ours in a session: its id kept for coop_b4_frame (0: retail, alone) */
static int coop_b4_shared(dActor_c *a) {
    CoopWid w;
    if (!s_w.on)
        return 0;
    w = coop_world_wid(a);
    if (w == COOP_WID_NONE)
        return 0;
    s_b4.wid = w;
    s_b4.prof = a->actor_id_value;
    s_b4.F = s_w.s.F;
    g_coop_b4_dbg[0] = a->m_pos.x >> 12;
    g_coop_b4_dbg[1] = a->m_pos.y >> 12;
    g_coop_b4_dbg[2] = a->m_pos.z >> 12;
    g_coop_b4_dbg[5] = s_w.s.F;
    g_coop_b4_dbg[6] = w;
    return 1;
}
static int coop_b4_send(CoopWid w, const u8 *arg, int counter) {
    CoopWorldEv e;
    int r;
    e.type = COOP_WEV_CLASS;
    e.from = 0;
    e.wid = w;
    MI_CpuCopy8(arg, e.arg, sizeof(e.arg));
    r = coop_world_send(&e);
    if (r)
        B4_ST(counter);
    s_b4.hot = COOP_B4_HOT;
    return r;
}
/* the authority's snapshot, the first of its record's (HOOKS.md b4-snap: coop_world_snap_now) */
static void coop_b4_snap_first(CoopWid w, const u8 *d, int n) {
    int k = s_w.snapN < COOP_WSNAPS ? s_w.snapN : COOP_WSNAPS - 1;
    for (; k > 0; k--) {
        MI_CpuCopy8(s_w.snap[k - 1], s_w.snap[k], sizeof(s_w.snap[0]));
        s_w.snapLen[k] = s_w.snapLen[k - 1];
    }
    coop_w_put16(s_w.snap[0], w);
    s_w.snap[0][2] = (u8)n;
    MI_CpuCopy8(d, s_w.snap[0] + 3, (u32)n);
    s_w.snapLen[0] = (u8)(3 + n);
    if (s_w.snapN < COOP_WSNAPS)
        s_w.snapN++;
    B4_ST(0);
}
/* (CoopWorldClass.want) never through the core's scan: coop_b4_frame sends it */
static int coop_b4_want(const dActor_c *a) { (void)a; return 0; }

/* ======== the Bullies (daOts_c) ======== */
static BCAFile *coop_b4_bca(daOts_c *o, int k) { return (BCAFile *)o->m_file_table->files[k]->file_ptr; }
static int coop_b4_ots_anim(daOts_c *o) {
    int k;
    for (k = B4_OTS_DEATH; k <= B4_OTS_WALK; k++)
        if (o->m_anm_model.file == coop_b4_bca(o, k))
            return k;
    return 0;
}
/* the Big Bully out of the sky (its three Bullies beaten), the Chill Bully always */
static int coop_b4_ots_active(daOts_c *o) {
    return o->actor_id_value != PROFILE_BOSS_DONKETU || ((daBDonketu_c *)o)->m_num_bullies_killed >= 4;
}
static int coop_b4_ots_shared(daOts_c *o) {
    if (o->actor_id_value != PROFILE_BOSS_DONKETU && o->actor_id_value != PROFILE_ICE_DONKETU)
        return 0;
    if (!coop_b4_shared(o))
        return 0;
    g_coop_b4_dbg[3] = o->tail().m_state;
    g_coop_b4_dbg[4] = o->actor_id_value == PROFILE_BOSS_DONKETU ? ((daBDonketu_c *)o)->m_num_bullies_killed : 0;
    return 1;
}

/* check_floor_death, its fall the authority's alone (bully_base.cpp's, + B4_DIE) */
static void coop_b4_ots_floor(daOts_c *o) {
    daOts_c::BullyTail &t = o->tail();
    dBgCh_Gnd rg;
    FxVec3 v;
    s32 dy;
    int r;
    u8 arg[8];
    v.x = o->m_pos.x;
    v.y = o->m_pos.y + t.m_model_y_offset + FX32_CONST(150);
    v.z = o->m_pos.z;
    rg.set_obj_and_pos(v, o);
    if (rg.detect_clsn() == 0)
        return;
    t.m_floor_y = rg.clsn_y;
    if (o->m_pos.y > rg.clsn_y + FX32_CONST(20))
        return;
    r = rg.surface.clps.get_surface_type();
    if (r != SURFACE_TYPE_DEATH_PIT && r != SURFACE_TYPE_SAFE_PIT && r != SURFACE_TYPE_WIND && r != SURFACE_TYPE_LAVA)
        return;
    if (!coop_world_am_authority()) {
        B4_ST(11); /* (its fall is the authority's: its B4_DIE) */
        return;
    }
    dy = (o->m_pos.y - rg.clsn_y) >> 12;
    if (dy < 0)
        dy = 0;
    if (r == SURFACE_TYPE_LAVA) {
        t.m_state = daOts_c::STATE_DYING;
        o->m_anm_model.set_anim(coop_b4_bca(o, B4_OTS_DEATH), ANIM_LOOP, FX32_ONE, 0);
        o->m_flags &= ~1u;
        o->play_death_sound();
        t.m_home_pos.x = o->m_pos.x;
        t.m_home_pos.y = rg.clsn_y + FX32_CONST(5);
        t.m_home_pos.z = o->m_pos.z;
    } else {
        t.m_state = daOts_c::STATE_REMOVE;
    }
    arg[0] = B4_DIE;
    arg[1] = (u8)((r == SURFACE_TYPE_LAVA ? 0 : 1) | (dy > 31 ? 31 : dy) << 2);
    coop_b4_put_xyz(&o->m_pos, arg + 2);
    coop_b4_send(s_b4.wid, arg, 7);
}
/* check_mario_collision, and our player's doing out (its answer: B4_KNOCK, B4_MEGA; for one of the
   Big Bully's three, code B4_MKNOCK | k on the Big Bully's id w) */
static void coop_b4_ots_contact(daOts_c *o, CoopWid w, int code) {
    daOts_c::BullyTail &t = o->tail();
    daPly_c *me = g_players[0];
    s32 st0 = t.m_state, ds0 = o->m_death_state;
    int mine = me != 0 && o->md_cc_ac_c.other_owner == me->unique_id;
    u8 arg[8];
    o->check_mario_collision();
    if (!mine)
        return;
    MI_CpuClear8(arg, sizeof(arg));
    if (code == B4_KNOCK && o->m_death_state != ds0 && o->m_death_state == ENEMY_DEATH_INVINCIBLE_CHAR) {
        arg[0] = B4_MEGA;
        arg[1] = (u8)(s_w.s.me & 3);
        coop_w_put16(arg + 2, (u16)o->m_prev_angle.y);
        coop_b4_send(w, arg, 4);
        return;
    }
    if (t.m_state != daOts_c::STATE_KNOCKED_BACK || st0 == daOts_c::STATE_KNOCKED_BACK)
        return;
    arg[0] = (u8)code;
    arg[1] = (u8)((coop_b4_ots_anim(o) == B4_OTS_WALK ? 1 : 0) | (u32)(s_w.s.F & 0x7f) << 1);
    arg[2] = (u8)((u16)o->m_prev_angle.y >> 8);
    arg[3] = (u8)((u32)o->m_horz_speed >> 12);
    coop_w_put16(arg + 4, (u32)(o->m_pos.x >> 12));
    coop_w_put16(arg + 6, (u32)(o->m_pos.z >> 12));
    coop_b4_send(w, arg, 4);
    if (code == B4_KNOCK)
        s_b4.lock = COOP_B4_LOCK;
}
/* one of the Big Bully's three in a session: k 1..3 by where it came out (the ring of
   daBDonketu_c::init_resources: 0, 120, 240 degrees, 500 units out), its Big Bully in *boss; 0: not one */
static int coop_b4_minion(daOts_c *o, daOts_c **boss) {
    daOts_c *b;
    s32 dx, dz;
    if (!s_w.on || o->actor_id_value != PROFILE_DONKETU || ((daDonketu_c *)o)->m_big_bully_id == 0)
        return 0;
    b = (daOts_c *)dActor_c::find_with_id((u32)((daDonketu_c *)o)->m_big_bully_id);
    if (b == 0 || b->actor_id_value != PROFILE_BOSS_DONKETU || coop_world_wid(b) == COOP_WID_NONE)
        return 0;
    *boss = b;
    dx = (o->tail().m_home_pos.x - b->tail().m_home_pos.x + FX32_CONST(100)) >> 12;
    dz = (o->tail().m_home_pos.z - b->tail().m_home_pos.z) >> 12;
    return dz < 0 ? 1 : dx > 0 ? 2 : 3;
}
/* the Big Bully's k here, still on its feet (0: gone, or falling already) */
static daOts_c *coop_b4_minion_find(daOts_c *boss, int k) {
    dActor_c *a;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daOts_c *o = (daOts_c *)a, *b = 0;
        if (a->actor_id_value != PROFILE_DONKETU || ((daDonketu_c *)a)->m_big_bully_id != (s32)boss->unique_id
            || a->should_be_killed || o->m_death_state != 0 || o->tail().m_state >= daOts_c::STATE_DYING)
            continue;
        if (coop_b4_minion(o, &b) == k && b == boss)
            return o;
    }
    return 0;
}
/* (bully_base.cpp's behavior_common: its check_mario_collision) our player's contact with a boss Bully
   or one of the Big Bully's three, and its answer out; the others' retail */
static void coop_b4_ots_contact_h(daOts_c *o) {
    daOts_c *boss = 0;
    int mk;
    if (coop_b4_ots_shared(o)) {
        coop_b4_ots_contact(o, s_b4.wid, B4_KNOCK);
        return;
    }
    mk = coop_b4_minion(o, &boss);
    if (mk)
        coop_b4_ots_contact(o, coop_world_wid(boss), B4_MKNOCK | mk);
    else
        o->check_mario_collision();
}
/* (bully_base.cpp's StepProc: its check_floor_death) a boss Bully's fall the authority's alone; one of
   the Big Bully's three falls here: the others' too, where it did */
static void coop_b4_ots_floor_h(daOts_c *o) {
    daOts_c::BullyTail &t = o->tail();
    daOts_c *boss = 0;
    s32 st0 = t.m_state;
    int mk;
    if (s_w.on && (o->actor_id_value == PROFILE_BOSS_DONKETU || o->actor_id_value == PROFILE_ICE_DONKETU)
        && coop_world_wid(o) != COOP_WID_NONE) {
        coop_b4_ots_floor(o);
        return;
    }
    mk = coop_b4_minion(o, &boss);
    o->check_floor_death();
    if (mk && st0 < daOts_c::STATE_DYING && t.m_state >= daOts_c::STATE_DYING) {
        u8 arg[8];
        s32 dy = t.m_state == daOts_c::STATE_DYING ? (o->m_pos.y - t.m_home_pos.y + FX32_CONST(5)) >> 12 : 0;
        s_b4.mdead |= (u8)(1u << mk);
        arg[0] = (u8)(B4_MDIE | mk);
        arg[1] = (u8)((t.m_state == daOts_c::STATE_DYING ? 0 : 1) | (dy < 0 ? 0 : dy > 31 ? 31 : dy) << 2);
        coop_b4_put_xyz(&o->m_pos, arg + 2);
        coop_b4_send(coop_world_wid(boss), arg, 7);
    }
}

/* the snapshot: x, y, z, angle >> 8, course >> 8, speed, speed y (units), state | hops << 3 | anim << 5, timer */
static void coop_b4_bully_put(const dActor_c *a, u8 *d) {
    daOts_c *o = (daOts_c *)a;
    daOts_c::BullyTail &t = o->tail();
    coop_b4_put_xyz(&o->m_pos, d);
    d[6] = (u8)((u16)o->m_angle.y >> 8);
    d[7] = (u8)((u16)o->m_prev_angle.y >> 8);
    d[8] = coop_b4_s8(o->m_horz_speed >> 12);
    d[9] = coop_b4_s8(o->m_speed.y >> 12);
    d[10] = (u8)((t.m_state & 7) | (t.m_hop_count & 3) << 3 | coop_b4_ots_anim(o) << 5);
    d[11] = (u8)(o->m_state_timer > 255 ? 255 : o->m_state_timer);
}
static void coop_b4_bully_take(dActor_c *a, const u8 *d, s32 age) {
    daOts_c *o = (daOts_c *)a;
    daOts_c::BullyTail &t = o->tail();
    s32 st = d[10] & 7, an = d[10] >> 5, hs = (s32)(s8)d[8] << 12, vy = (s32)(s8)d[9] << 12;
    s16 c = (s16)(d[7] << 8 | 0x80), ang = (s16)(d[6] << 8 | 0x80);
    B4_ST(1);
    if (!coop_b4_ots_active(o) || o->m_death_state != 0 || t.m_state >= daOts_c::STATE_DYING
        || st >= daOts_c::STATE_DYING)
        return; /* (dying: its own way, from the authority's event) */
    if (s_b4.lock) {
        if (st != t.m_state || coop_b4_adiff(o->m_prev_angle.y, c) > 0x2000) {
            B4_ST(15);
            return; /* (ours shown until the authority's snapshot has it too) */
        }
        s_b4.lock = 0;
        B4_ST(13);
    }
    if (st != t.m_state) {
        B4_ST(15);
        if (++s_b4.mis < COOP_B4_MIS)
            return;
        t.m_state = st; /* (its state, after a few: a turn, a ledge we did not see) */
        t.m_hop_count = (u8)((d[10] >> 3) & 3);
        o->m_state_timer = d[11];
        if (an >= B4_OTS_DEATH && an <= B4_OTS_WALK)
            o->m_anm_model.set_anim(coop_b4_bca(o, an), ANIM_LOOP, st == daOts_c::STATE_CHASE ? 0x2000 : FX32_ONE, 0);
        B4_ST(3);
    }
    s_b4.mis = 0;
    coop_b4_ease(o, d, c, hs, age);
    coop_b4_ease_rest(o, ang, c, hs, vy);
}
/* a Bully knocked back by another console's player (B4_KNOCK, B4_MKNOCK): from where it was there,
   carried as far as it slid since; 0: retail's no (no second knock while knocked back) */
static int coop_b4_knock_in(daOts_c *o, const CoopWorldEv *e) {
    daOts_c::BullyTail &t = o->tail();
    s16 c = (s16)(e->arg[2] << 8 | 0x80);
    daPly_c *by = coop_world_player(e->from);
    s32 now, d;
    if (t.m_state == daOts_c::STATE_KNOCKED_BACK)
        return 0;
    d = coop_b4_slide((s32)e->arg[3] << 12, t.m_horz_decel, coop_b4_age(e->arg[1] >> 1), &now);
    coop_b4_put_at(o, coop_b4_g16(e->arg + 4) << 12 | 0x800, coop_b4_g16(e->arg + 6) << 12 | 0x800, c, d);
    o->m_prev_angle.y = c;
    o->m_horz_speed = now;
    o->m_anm_model.set_anim(coop_b4_bca(o, (e->arg[1] & 1) ? B4_OTS_WALK : B4_OTS_HIT), ANIM_LOOP, FX32_ONE, 0);
    t.m_state = daOts_c::STATE_KNOCKED_BACK;
    t.m_hop_count = 0;
    o->m_state_timer = 0;
    if (!(e->arg[1] & 1) && by != 0)
        o->spawn_hit_particles((char *)by);
    o->play_hit_sound();
    if (e->arg[1] & 1)
        o->play_shell_hit_sound();
    return 1;
}
/* a Bully's fall (B4_DIE, B4_MDIE): where it fell there, as check_floor_death has it */
static void coop_b4_die_in(daOts_c *o, const CoopWorldEv *e) {
    daOts_c::BullyTail &t = o->tail();
    FxVec3 p;
    coop_b4_get_xyz(e->arg + 2, &p);
    o->m_pos = p;
    o->m_prev_pos = p;
    o->m_horz_speed = 0;
    if (e->arg[1] & 3) {
        t.m_state = daOts_c::STATE_REMOVE;
    } else {
        t.m_state = daOts_c::STATE_DYING;
        o->m_anm_model.set_anim(coop_b4_bca(o, B4_OTS_DEATH), ANIM_LOOP, FX32_ONE, 0);
        o->m_flags &= ~1u;
        o->play_death_sound();
        t.m_home_pos.x = p.x;
        t.m_home_pos.y = p.y - ((s32)(e->arg[1] >> 2) << 12) + FX32_CONST(5);
        t.m_home_pos.z = p.z;
    }
    o->m_state_timer = 0;
}
/* the Big Bully's event about one of its three (on its id): that one here, if still on its feet */
static void coop_b4_minion_in(daOts_c *boss, const CoopWorldEv *e) {
    daOts_c *m = coop_b4_minion_find(boss, e->arg[0] & 3);
    if (m == 0) {
        B4_ST(6); /* (fallen here too, or gone) */
        return;
    }
    if ((e->arg[0] & 0xfc) == B4_MDIE) {
        s_b4.mdead |= (u8)(1u << (e->arg[0] & 3));
        if (e->arg[1] & 2) { /* (a newcomer's: it fell long ago, counted at once) */
            m->tail().m_state = daOts_c::STATE_REMOVE;
            if (((daBDonketu_c *)boss)->m_num_bullies_killed < 3)
                ((daBDonketu_c *)boss)->m_num_bullies_killed++;
        } else {
            coop_b4_die_in(m, e);
        }
        B4_ST(8);
        return;
    }
    if (!coop_b4_knock_in(m, e)) {
        B4_ST(6);
        return;
    }
    B4_ST(5);
}
/* a Bully's event: another console's answer (its player's doing), or the authority's fall */
static void coop_b4_bully_in(daOts_c *o, const CoopWorldEv *e) {
    daOts_c::BullyTail &t = o->tail();
    FxVec3 p;
    if (o->actor_id_value == PROFILE_BOSS_DONKETU && (e->arg[0] & 3) != 0
        && ((e->arg[0] & 0xfc) == B4_MKNOCK || (e->arg[0] & 0xfc) == B4_MDIE)) {
        coop_b4_minion_in(o, e);
        return;
    }
    if (!coop_b4_ots_active(o) || o->m_death_state != 0 || t.m_state >= daOts_c::STATE_DYING) {
        B4_ST(6);
        return;
    }
    switch (e->arg[0]) {
    case B4_KNOCK:
        if (!coop_b4_knock_in(o, e)) {
            B4_ST(6); /* (retail's: no second knock while knocked back) */
            return;
        }
        break;
    case B4_MEGA: /* kill_by_invincible_char, its 1-up count its player's own */
        o->m_flags &= ~0x10000001u;
        o->m_prev_angle.y = (s16)coop_w_get16(e->arg + 2);
        o->m_horz_speed = FX32_CONST(10);
        o->m_speed.y = FX32_CONST(40);
        o->m_death_timer = 30;
        o->m_spin_rate_x = (s16)FX32_CONST(2);
        o->m_spin_rate_y = 0;
        o->m_spin_rate_z = 0;
        o->m_death_state = ENEMY_DEATH_INVINCIBLE_CHAR;
        o->m_vert_accel = -FX32_CONST(2);
        o->m_terminal_velocity = -FX32_CONST(50);
        Audio::play_bank0(NCS_SE_PT_HIT_S, o->m_cam_space_pos);
        p = o->m_pos;
        p.y += o->on_aimed_at_with_egg();
        ParticleFx::EffectSystem::new_simple(PTCL_KNOCK_AWAY_A, p.x, p.y, p.z);
        ParticleFx::EffectSystem::new_simple(PTCL_KNOCK_AWAY_B, p.x, p.y, p.z);
        o->play_hit_sound();
        break;
    case B4_DIE:
        coop_b4_die_in(o, e);
        B4_ST(8);
        s_b4.mis = 0;
        s_b4.lock = 0;
        return;
    default:
        return;
    }
    s_b4.mis = 0;
    B4_ST(5);
}

/* ======== Chief Chilly (daKing_Donketu_c) ======== */
static int coop_b4_cidx(const void *s) {
    int k;
    for (k = 0; k < B4C_N; k++)
        if (s_b4_cst[k] == s)
            return k;
    return -1;
}
/* a state each console plays with its own player (the talks), or the unknown */
static int coop_b4_ctalk(int k) {
    return k < 0 || k == B4C_INTRO || k == B4C_INTRO_END || k >= B4C_CUT1;
}
/* 1: off the edge or at it, from a hit (HP); 2: back from the edge; 3: beaten at the edge */
static int coop_b4_cdec(const void *from, const void *to) {
    if (from == &s_hit_reaction_state && (to == &s_knocked_off_edge_state || to == &s_edge_wobble_state))
        return 1;
    if (from == &s_edge_wobble_state && to == &s_leap_to_spawn_state)
        return 2;
    if (from == &s_edge_wobble_state && to == &s_defeat_fall_state)
        return 3;
    return 0;
}
static int coop_b4_cset_t(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p);
/* a state put by an event or a snapshot (not held, its enter played) */
static void coop_b4_cset(daKing_Donketu_c *k, int s) {
    daPly_c *keep = g_closest_player_cache;
    g_closest_player_cache = 0;
    s_b4.bypass = 1;
    coop_b4_cset_t(k, s_b4_cst[s]);
    s_b4.bypass = 0;
    g_closest_player_cache = keep;
}
static void coop_b4_chilly_out(daKing_Donketu_c *k, int code, int kind) {
    u8 arg[8];
    arg[0] = (u8)code;
    arg[1] = (u8)(kind | (u32)(s_w.s.F & 0x7f) << 1);
    arg[2] = (u8)((u16)k->m_prev_angle.y >> 8);
    arg[3] = (u8)((u32)k->m_horz_speed >> 12);
    coop_w_put16(arg + 4, (u32)(k->m_pos.x >> 12));
    coop_w_put16(arg + 6, (u32)(k->m_pos.z >> 12));
    coop_b4_send(s_b4.wid, arg, kind ? 12 : 4);
}
/* (the authority) its decisive change out: the state, the HP, back from the edge, where */
static void coop_b4_cstate_out(daKing_Donketu_c *k, int dec) {
    u8 arg[8];
    int s = coop_b4_cidx(k->m_state);
    if (s < 0)
        return;
    arg[0] = B4_CSTATE;
    arg[1] = (u8)(s | (k->m_hits_remaining & 3) << 4 | (dec == 2 ? 1 : k->m_edge_recovered & 1) << 6);
    coop_b4_put_xyz(s == B4C_WOBBLE ? &k->m_edge_pos : &k->m_pos, arg + 2);
    coop_b4_send(s_b4.wid, arg, 7);
}
/* chief_chilly_change_state: retail's, and in a session the decisive ones the authority's alone */
static int coop_b4_cset_t(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p) {
    int dec = 0, r;
    if (!s_b4.bypass && s_w.on && coop_world_wid(k) != COOP_WID_NONE)
        dec = coop_b4_cdec(k->m_state, p);
    if (dec != 0 && !coop_world_am_authority()) {
        B4_ST(11);
        if (dec == 1) { /* (update_hit_reaction took one: the authority's to take; he waits at the edge) */
            k->m_hits_remaining++;
            k->m_horz_speed = 0;
            k->m_speed.x = 0;
            k->m_speed.z = 0;
        } else if (dec == 2) {
            k->m_hits_remaining = 0; /* (update_edge_wobble's 1: the authority's to give) */
        } else if (s_b4.ask == 0) { /* (our player's hit at the edge: the authority's to take) */
            coop_b4_chilly_out(k, B4_CHIT, 1);
            s_b4.ask = 20;
        }
        return 1;
    }
    k->m_state = p;
    r = p->enter == 0 ? 1 : (k->*(p->enter))();
    if (dec != 0)
        coop_b4_cstate_out(k, dec);
    return r;
}
/* handle_hit (from the chase), and our player's doing out: B4_CHIT 0, B4_CBUMP */
static void coop_b4_chilly_hit(daKing_Donketu_c *k) {
    daPly_c *me = g_players[0], *keep = g_closest_player_cache;
    void *s0 = k->m_state;
    s16 c0 = k->m_prev_angle.y;
    u8 ph0 = k->m_phase;
    s32 r;
    if (me != 0 && k->md_cc_ac_pos_c.other_owner == me->unique_id)
        g_closest_player_cache = me; /* (knocked away from its hitter: our player) */
    r = k->handle_hit();
    g_closest_player_cache = keep;
    if (k->m_state == &s_hit_reaction_state && s0 != &s_hit_reaction_state) {
        coop_b4_chilly_out(k, B4_CHIT, 0);
        s_b4.lock = COOP_B4_LOCK;
    } else if (r == 0 && k->m_phase == B4C_BRAKE_AFTER_HIT && ph0 != B4C_BRAKE_AFTER_HIT
               && k->m_prev_angle.y == (s16)(c0 + 0x8000)) {
        coop_b4_chilly_out(k, B4_CBUMP, 0);
        s_b4.lock = COOP_B4_LOCK;
    }
}
/* (chief_chilly.cpp's intro talk and defeat: their closest_player) in a session, our own player: each
   console talks with its own (the rest of his frame too: the cache is this actor's, before_behavior) */
static daPly_c *coop_b4_chilly_talker_h(daKing_Donketu_c *k) {
    if (s_w.on && coop_world_wid(k) != COOP_WID_NONE && g_players[0] != 0) {
        g_closest_player_cache = g_players[0];
        return g_players[0];
    }
    return k->closest_player();
}
/* (his behavior: its handle_hit, while he chases or turns) */
static void coop_b4_chilly_hit_h(daKing_Donketu_c *k) {
    if (s_w.on && coop_world_wid(k) != COOP_WID_NONE)
        coop_b4_chilly_hit(k);
    else
        k->handle_hit();
}
/* (his behavior's end: its update_model_and_shadow) kept for the authority's snapshot */
static void coop_b4_chilly_post_h(daKing_Donketu_c *k) {
    if (coop_b4_shared(k)) {
        g_coop_b4_dbg[3] = coop_b4_cidx(k->m_state);
        g_coop_b4_dbg[4] = k->m_hits_remaining | k->m_edge_recovered << 4;
    }
    k->update_model_and_shadow();
}

/* the snapshot: x, y, z, angle >> 8, course >> 8, speed, speed y, state | hits << 4 | back << 6,
   timer, phase | waypoint << 2 | hops << 5 */
static void coop_b4_chilly_put(const dActor_c *a, u8 *d) {
    daKing_Donketu_c *k = (daKing_Donketu_c *)a;
    int s = coop_b4_cidx(k->m_state), j = k->m_jump_count;
    coop_b4_put_xyz(&k->m_pos, d);
    d[6] = (u8)((u16)k->m_angle.y >> 8);
    d[7] = (u8)((u16)k->m_prev_angle.y >> 8);
    d[8] = coop_b4_s8(k->m_horz_speed >> 12);
    d[9] = coop_b4_s8(k->m_speed.y >> 12);
    d[10] = (u8)((s < 0 ? 15 : s) | (k->m_hits_remaining & 3) << 4 | (k->m_edge_recovered & 1) << 6);
    d[11] = (u8)(k->m_state_timer > 255 ? 255 : k->m_state_timer);
    d[12] = (u8)((k->m_phase & 3) | (k->m_waypoint_cursor & 7) << 2 | (j > 7 ? 7 : j < 0 ? 0 : j) << 5);
}
static void coop_b4_chilly_take(dActor_c *a, const u8 *d, s32 age) {
    daKing_Donketu_c *k = (daKing_Donketu_c *)a;
    int s = d[10] & 15, cur = coop_b4_cidx(k->m_state);
    s32 hs = (s32)(s8)d[8] << 12, vy = (s32)(s8)d[9] << 12;
    s16 c = (s16)(d[7] << 8 | 0x80), ang = (s16)(d[6] << 8 | 0x80);
    B4_ST(1);
    if (coop_b4_ctalk(cur) || coop_b4_ctalk(s) || cur >= B4C_FALL)
        return; /* (the talks are each console's; beaten here: his own way to the end) */
    if (s_b4.lock) {
        if (s != cur || coop_b4_adiff(k->m_prev_angle.y, c) > 0x2000) {
            B4_ST(15);
            return;
        }
        s_b4.lock = 0;
        B4_ST(13);
    }
    k->m_hits_remaining = (u8)((d[10] >> 4) & 3); /* (his HP: the authority's) */
    if (s != cur) {
        B4_ST(15);
        if (++s_b4.mis < COOP_B4_MIS)
            return;
        k->m_edge_recovered = (u8)((d[10] >> 6) & 1);
        k->m_waypoint_cursor = (u8)((d[12] >> 2) & 7);
        k->m_jump_count = d[12] >> 5;
        coop_b4_get_xyz(d, &k->m_pos);
        k->m_prev_pos = k->m_pos;
        if (s == B4C_WOBBLE)
            k->m_ground_miss_pos = k->m_pos;
        coop_b4_cset(k, s);
        k->m_state_timer = d[11];
        if (s == B4C_CHASE)
            k->m_phase = (u8)(d[12] & 3);
        s_b4.mis = 0;
        B4_ST(3);
        return;
    }
    s_b4.mis = 0;
    k->m_edge_recovered = (u8)((d[10] >> 6) & 1);
    coop_b4_ease(k, d, c, hs, age);
    coop_b4_ease_rest(k, ang, c, hs, vy);
}
/* Chief Chilly's event: another console's answer, a hit at the edge (the authority), its ruling */
static void coop_b4_chilly_in(daKing_Donketu_c *k, const CoopWorldEv *e) {
    int cur = coop_b4_cidx(k->m_state), s;
    s16 c = (s16)(e->arg[2] << 8 | 0x80);
    s32 now, d;
    FxVec3 p;
    switch (e->arg[0]) {
    case B4_CHIT:
        if (e->arg[1] & 1) { /* (a hit at the edge: beaten if he still is there, the authority says) */
            if (coop_world_am_authority() && cur == B4C_WOBBLE) {
                play_bank3_sound_at_position(0x16b, &k->m_cam_space_pos);
                coop_b4_cset_t(k, &s_defeat_fall_state);
                B4_ST(5);
            } else {
                B4_ST(6);
            }
            return;
        }
        if ((cur != B4C_CHASE && cur != B4C_TURN) || k->m_hit_cooldown != 0) {
            B4_ST(6); /* (retail's: hit only while he chases or turns, not twice in 16 frames) */
            return;
        }
        k->m_hit_cooldown = 16;
        play_bank3_sound_at_position(0x16b, &k->m_cam_space_pos);
        k->spawn_hit_particles(k);
        coop_b4_cset(k, B4C_HIT);
        d = coop_b4_slide((s32)e->arg[3] << 12, FX32_ONE, coop_b4_age(e->arg[1] >> 1) - 1, &now);
        coop_b4_put_at(k, coop_b4_g16(e->arg + 4) << 12 | 0x800, coop_b4_g16(e->arg + 6) << 12 | 0x800, c, d);
        k->m_prev_angle.y = c;
        k->m_horz_speed = now;
        break;
    case B4_CBUMP:
        if (cur != B4C_CHASE && cur != B4C_TURN) {
            B4_ST(6);
            return;
        }
        k->m_prev_angle.y = c;
        play_bank3_sound_at_position(0x16a, &k->m_cam_space_pos);
        coop_b4_cset(k, B4C_CHASE);
        k->m_blend_anm_model.set_anim(*(BCAFile *)g_king_ice_donketu_hit_animation_file.file_ptr, 4,
                                      ANIM_PLAY_ONCE, FX32_ONE, 0);
        k->m_blend_anm_model.speed = FX32_ONE;
        k->m_phase = B4C_BRAKE_AFTER_HIT;
        k->m_state_param = FX32_CONST(2);
        k->m_state_timer = 30;
        break;
    case B4_CSTATE:
        s = e->arg[1] & 15;
        if (s >= B4C_N || coop_b4_ctalk(cur) || cur == s || (cur >= B4C_FALL && s < B4C_FALL)) {
            B4_ST(6); /* (his talk first here: the snapshots after) */
            return;
        }
        k->m_hits_remaining = (u8)((e->arg[1] >> 4) & 3);
        k->m_edge_recovered = (u8)((e->arg[1] >> 6) & 1);
        coop_b4_get_xyz(e->arg + 2, &p);
        k->m_pos = p;
        k->m_prev_pos = p;
        if (s == B4C_WOBBLE)
            k->m_ground_miss_pos = p;
        coop_b4_cset(k, s);
        s_b4.lock = 0;
        s_b4.mis = 0;
        B4_ST(8);
        return;
    default:
        return;
    }
    s_b4.mis = 0;
    B4_ST(5);
}

/* ======== the arena's ice (daObjEwbIce_c) ======== */
static void coop_b4_ice_break(daObjEwbIce_c *ice) {
    int bit = ice->m_variant == 0 ? 16 : (ice->m_variant == 2 ? 8 : 0) + (ice->m_spawn_index & 7);
    if (ice->m_variant != 0)
        ice->set_state(&s_ewb_ice_sink_state);
    else
        ice->set_state(&s_ewb_ice_arena_state);
    g_coop_b4_dbg[7] |= 1 << bit;
}
/* (chilly_arena_ice.cpp's on_stood_on: its set_state) Chief Chilly landed on this piece: it breaks where
   the level authority decides (B4_ICE out), the others on its event */
static int coop_b4_ice_break_h(daObjEwbIce_c *ice, DaObjEwbIceState *st) {
    CoopWid w = s_w.on ? coop_world_wid(ice) : COOP_WID_NONE;
    u8 arg[8];
    (void)st; /* (the same as coop_b4_ice_break's: the sink, or the arena's fall for A) */
    if (w != COOP_WID_NONE && !coop_world_am_authority()) {
        B4_ST(11); /* (the authority's ice: its B4_ICE) */
        return 1;
    }
    coop_b4_ice_break(ice);
    if (w != COOP_WID_NONE) {
        MI_CpuClear8(arg, sizeof(arg));
        arg[0] = B4_ICE;
        coop_b4_send(w, arg, 9);
    }
    return 1;
}
static void coop_b4_ice_event(dActor_c *a, const CoopWorldEv *e) {
    daObjEwbIce_c *ice = (daObjEwbIce_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != B4_ICE || ice->m_state != &s_ewb_ice_report_state)
        return;
    coop_b4_ice_break(ice);
    B4_ST(10);
}

/* ======== the core's hooks (classes.inc) ======== */
static void coop_b4_boss_event(dActor_c *a, const CoopWorldEv *e) {
    if (e->type != COOP_WEV_CLASS)
        return;
    s_b4.hot = COOP_B4_HOT;
    if (a->actor_id_value == PROFILE_KING_DONKETU)
        coop_b4_chilly_in((daKing_Donketu_c *)a, e);
    else
        coop_b4_bully_in((daOts_c *)a, e);
}
/* (coop_world_pkg_meet) our player met a boss: its answer goes out, not the core's COOP_WEV_HIT */
static int coop_b4_meet(const dActor_c *t, int kind) {
    if (kind == 2 || t == 0)
        return 0;
    return t->actor_id_value == PROFILE_BOSS_DONKETU || t->actor_id_value == PROFILE_ICE_DONKETU
           || t->actor_id_value == PROFILE_KING_DONKETU;
}
/* (the authority, a second after a member came) what is done for good here, again: the Big Bully's
   three that fell, the arena's ice that broke (each one's event again: where it was done already,
   the event finds nothing to do). 1: the queue was full, the rest later (s_b4.told sent already) */
static int coop_b4_tell_newcomer(void) {
    dActor_c *a;
    u8 arg[8];
    int n = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w = coop_world_wid(a);
        int k;
        if (w == COOP_WID_NONE)
            continue;
        MI_CpuClear8(arg, sizeof(arg));
        if (a->actor_id_value == PROFILE_BOSS_DONKETU && ((daBDonketu_c *)a)->m_num_bullies_killed < 4) {
            for (k = 1; k <= 3; k++) {
                if (!((s_b4.mdead >> k) & 1) || n++ < s_b4.told)
                    continue;
                arg[0] = (u8)(B4_MDIE | k);
                arg[1] = 2;
                if (!coop_b4_send(w, arg, 7))
                    return 1;
                s_b4.told++;
            }
        } else if ((a->actor_id_value == PROFILE_EWB_ICE_A || a->actor_id_value == PROFILE_EWB_ICE_B
                    || a->actor_id_value == PROFILE_EWB_ICE_C)
                   && ((daObjEwbIce_c *)a)->m_state != &s_ewb_ice_report_state) {
            if (n++ < s_b4.told)
                continue;
            arg[0] = B4_ICE;
            if (!coop_b4_send(w, arg, 9))
                return 1;
            s_b4.told++;
        }
    }
    return 0;
}
/* (coop_world_pkg_frame) each frame before the stage: the authority's snapshot first in its record */
static void coop_b4_frame(void) {
    dActor_c *a;
    u8 d[COOP_WSNAP_MAX];
    int n;
    if (s_b4.level != s_w.s.level) {
        s_b4.level = s_w.s.level;
        s_b4.wid = COOP_WID_NONE;
        s_b4.lock = s_b4.hot = s_b4.mis = s_b4.ask = s_b4.bypass = s_b4.mdead = s_b4.rejoin = 0;
        g_coop_b4_dbg[7] = 0;
    }
    if (s_w.on && (s_w.s.mask & ~s_b4.mask & 15) != 0) {
        s_b4.rejoin = 60; /* (a member came: what is done for good, to it, in a second) */
        s_b4.told = 0;
    }
    s_b4.mask = s_w.on ? s_w.s.mask : 0;
    if (s_b4.rejoin != 0 && --s_b4.rejoin == 0 && s_w.on && coop_world_am_authority() && coop_b4_tell_newcomer())
        s_b4.rejoin = 15; /* (the queue full: the rest a bit later) */
    if (s_b4.lock != 0 && --s_b4.lock == 0)
        B4_ST(14);
    if (s_b4.hot != 0)
        s_b4.hot--;
    if (s_b4.ask != 0)
        s_b4.ask--;
    if (!s_w.on || s_b4.wid == COOP_WID_NONE || !coop_world_am_authority() || (u32)(s_w.s.F - s_b4.F) > 2)
        return; /* (not the authority, or its code did not run lately: far from every player, or gone) */
    if (s_b4.hot == 0 && (s_w.s.F & 1))
        return;
    a = coop_world_find(s_b4.wid);
    if (a == 0 || a->actor_id_value != s_b4.prof)
        return;
    if (s_b4.prof == PROFILE_KING_DONKETU) {
        coop_b4_chilly_put(a, d);
        n = COOP_B4_CSNAP;
    } else {
        if (!coop_b4_ots_active((daOts_c *)a))
            return;
        coop_b4_bully_put(a, d);
        n = COOP_B4_BSNAP;
    }
    if (d[10] != s_b4.last) { /* (another state: every frame for a while) */
        s_b4.last = d[10];
        s_b4.hot = COOP_B4_HOT;
    }
    coop_b4_snap_first(s_b4.wid, d, n);
}

/* the ARM entry points (mods/*.cpp are ARM: their calls and asm b land here), on to the Thumb bodies */
#pragma thumb off
#pragma dont_inline on
extern "C" void coop_b4_ots_contact_a(daOts_c *o) { coop_b4_ots_contact_h(o); }
extern "C" void coop_b4_ots_floor_a(daOts_c *o) { coop_b4_ots_floor_h(o); }
extern "C" daPly_c *coop_b4_chilly_talker_a(daKing_Donketu_c *k) { return coop_b4_chilly_talker_h(k); }
extern "C" void coop_b4_chilly_hit_a(daKing_Donketu_c *k) { coop_b4_chilly_hit_h(k); }
extern "C" void coop_b4_chilly_post_a(daKing_Donketu_c *k) { coop_b4_chilly_post_h(k); }
extern "C" int coop_b4_chilly_change(daKing_Donketu_c *k, daKing_Donketu_c::MachineState *p) { return coop_b4_cset_t(k, p); }
extern "C" int coop_b4_ice_break_a(daObjEwbIce_c *ice, DaObjEwbIceState *st) { return coop_b4_ice_break_h(ice, st); }
#pragma dont_inline reset
#pragma thumb on
