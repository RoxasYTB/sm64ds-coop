/* coop_world.cpp's part (classes.inc includes it): WP-B4 with no lockstep (INVENTAIRE-1.4.md §4):
   the Big Bully (LLL), the Chill Bully (SL), Chief Chilly and his arena's ice (EXwb).

   Who decides (INVENTAIRE §0):
    - what our player does to the boss (a hit, a push) and what the boss does to our player (a bump
      that hurts it): our console, at once, as retail plays it. The boss's answer then goes out (its
      course, its speed, where it was: B4_KNOCK, B4_CHIT, B4_CBUMP, aged the link's way) and every other console
      plays it on its copy as retail would take it (a Bully knocked back takes no second knock;
      Chief Chilly only while he chases). The hurt stays its victim's. A puppet marks nothing here
      (cc.inc), and coop_b4_meet keeps the core's COOP_WEV_HIT of these out: the answer is the only
      thing sent.
    - what is decisive: the level authority alone. A Bully's fall in the lava or a pit (B4_DIE);
      Chief Chilly off the edge, at the edge, back from it, beaten (B4_CSTATE); the arena's ice he
      lands on (B4_ICE). Elsewhere those transitions wait for its event (a hit on Chief Chilly at the
      edge goes to the authority: B4_CHIT 1).
    - the rest (the chase, the turns, the hops): each console's own retail code, a prediction, eased
      to the authority's snapshot. Its snapshot goes first in its record (coop_world_snap_now: 1 frame
      in 2, every frame for a second after a change), not through the core's scan (40 actors a frame).
   Each console plays the talks with its own player (intro, defeat) and spawns its own star or key
   when its copy is beaten (once everywhere: the authority's event). The camera rule (WP-S, user
   26/12): the star's or the key's cinematic, Chief Chilly's talk at his end, are the console's whose
   player beat the boss (its last hitter, named by the authority: B4_LAVA, B4_MEGA, B4_CSTATE); every
   other console sees them with its own camera and controls (COOP_ACTOR_CINE, coop_native/cine.inc).
   The Big Bully's three (LLL star 2, PROFILE_DONKETU spawned by it, no id of their own) are each
   console's, but a knock and a fall in the lava on one console go to the others on the Big Bully's
   id (B4_MKNOCK, B4_MDIE: the console whose copy fell decides, the first one), so it comes down
   everywhere once they are beaten. The other Bullies (PROFILE_DONKETU with an id: LLL, its volcano,
   BFS) are the nearest player's console's (COOP_WCF_NEAREST, hysteresis; ours once our player hits
   one: COOP_WCF_CLAIM): the same answers out (B4_KNOCK, B4_MEGA), the same snapshot from their
   decider through the core's scan, their fall in the lava or a pit their decider's (B4_LAVA,
   B4_DIE), told again to a newcomer. Each console spawns its own coin when its copy sinks, as for a
   broken box.
   Resident here: what every level with Bullies runs (LLL, its volcano, SL, BFS: our player's doing
   and a fall out, their answers played, the other Bullies' class). Each boss's own (its class, its
   snapshot, what a console that came finds of it) is its level's, in that level's overlay: the Big
   Bully and its three w_b4_lv.inc (LLL), the Chill Bully w_b4_lv.inc (SL), Chief Chilly and the
   ice w_b4_ex.inc (level 49). */
#include "game/actors/enemy/bully_base.h"
#include "game/actors/enemy/bully.h"
#include "game/actor/enemy_defeat_ids.h"
#include "game/actors/boss/big_bully.h"
#include "game/actors/enemy/chill_bully.h"
#include "game/player/player_dialog_ids.h"
#include "game/actors/boss/chief_chilly.h"
#include "game/actors/object/chilly_arena_ice.h"
#include "game/actors/object/rolling_iron_ball.h" /* (w_b4_lv.inc: BoB's two rolling iron balls) */
#include "engine/collision/terrain_query_ground.h"
#include "engine/collision/surface_params.h"
#include "engine/file/shared_file_ref.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "nitro/fx/fx_trigonometry.h"

extern daPly_c *g_closest_player_cache;             /* closest_player's answer, this actor */
extern "C" int coop_ply_vulnerable(daPly_c *p);     /* (cc.inc: daPly_c::is_vulnerable, hurt()'s first test) */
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
   released 14 locks run out 15 snapshots dropped (another state, or ours held) 16 a console that
   came put where the fight is (Chief Chilly's intro skipped, the Big Bully down at once) 17 frames
   Chief Chilly's intro waited 18 bosses gone at once (beaten before we came) 19 Chief Chilly's end
   another player's here (no talk, no camera: his end at once) */
/* the boss here, each frame (the lab: /api/mem): x, y, z (units), state, hits | back << 4 | mark << 8
   (Chief Chilly) or the Big Bully's count, our frame, its id, the ice broken here (bit: B index, C 8 +
   index, A 16).
   Test builds only (COOP_DEBUG): the release keeps none of them */
#if COOP_DEBUG
u32 g_coop_b4_st[20];
s32 g_coop_b4_dbg[8];
#define B4_ST(i) (g_coop_b4_st[i]++)
#define B4_DBG(i, v) (g_coop_b4_dbg[i] = (v))
#define B4_DBGOR(i, v) (g_coop_b4_dbg[i] |= (v))
#else
#define B4_ST(i) ((void)0)
#define B4_DBG(i, v) ((void)0)
#define B4_DBGOR(i, v) ((void)0)
#endif

#define COOP_B4_BSNAP 12   /* a Bully's snapshot */
#define COOP_B4_CSNAP 13   /* Chief Chilly's */
#define COOP_B4_HOT   30   /* frames of a snapshot every frame after a change */
#define COOP_B4_LOCK  12   /* frames our own answer holds against the authority's older snapshots */
#define COOP_B4_MIS    6   /* the authority's snapshots in another state: its state put here */
#define COOP_B4_DK_NEW 12  /* (B4 28/12, DESYNC's LLL star 1 in 4J on l45q, BOT-S3's lll.1-4p 034912) an ordinary
   Bully's copy in another state than its decider's snapshot keeps its own while either state is newer than this, in
   frames (its m_state_timer, d[11] for its decider's): a turn or a chase one side began first and the other follows
   by itself, or a knock of ours against its decider's older snapshots (its slide and hops keep its timer at 0, then
   10 frames to get up and its chase's first 12). After that, its decider's state and place at once, whatever the pace
   of its snapshots: they come from the core's scan, not every frame or two like a boss's, and six of them in a row
   (COOP_B4_MIS) were seconds of its copy left where it was (did 16 at two places 450 apart for 4.8 s, on screen).
   A knock from its decider (CoopB4Dk.mis) is no state of ours to keep: its decider's next other state at once
   (B4 28/12, BOT-S3's lll.1-2p 064622 on l49lean: did 16 knocked from Luigi's bumps, its copy at Mario's
   pinned under the platform's side by them, its slide keeping its timer at 0: 2.5 s 203 off, on Luigi's screen) */
#define COOP_B4_EASE_FAR (400 << 12)

/* CoopWorldEv.arg[0] of a COOP_WEV_CLASS about one of these */
enum {
    B4_KNOCK = 0x41,  /* (a Bully) knocked back: [1] walk anim (1) | no flash (2: x23), [2] its course >> 8,
                         [3] its speed (units), [4..7] x, z where it was (units) */
    B4_MEGA = 0x42,   /* (a Bully) sent flying by a mega player: [1] its aid, [2..3] its course */
    B4_DIE = 0x43,    /* (a Bully, its decider: a boss's, the authority) in a pit (1), or gone long ago
                         (2: the authority to a newcomer): [1] how | height over the lava << 2 (how 0,
                         the lava: B4_LAVA), [2..7] x, y, z (units) */
    B4_MKNOCK = 0x44, /* | k (1..3): one of the Big Bully's three knocked back (on the Big Bully's id): as B4_KNOCK */
    B4_MDIE = 0x48,   /* | k (1..3): one of the three in the lava or a pit (the console whose copy fell): as B4_DIE;
                         [1] bit 1: told again for a newcomer (gone at once, counted) */
    B4_LAVA = 0x4c,   /* | aid (0..3): (a Bully, its decider) in the lava, as B4_DIE how 0; aid the player whose
                         knock sent it there (a boss's star: that player's cinematic, coop_b4_ots_by) */
    B4_CHIT = 0x51,   /* (Chief Chilly) hit: [1] 0 while he chases (A), 1 at the edge (asked of the
                         authority), [2] course >> 8, [3] speed, [4..7] x, z */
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
    u8 tell;         /* 1: its level's part to tell too (w_b4_lv.inc, w_b4_ex.inc: their own count in their bss) */
    u8 gen;          /* +1 a member that came (the levels' parts: their count again from 0) */
    u8 gone;         /* 1: the boss Bully here beaten (fell, or flew off): told again to a newcomer */
} s_b4 = {0, COOP_WID_NONE, 0, 0, 0, 0, 0, 0, 0, -128, 0, 0, 0, 0, 0, 0, 0};

/* the other Bullies here, each by its id (COOP_B4_DKN at most, a spare past them) */
#define COOP_B4_DKN 24
typedef struct CoopB4Dk {
    u16 wid;
    u8 mis;          /* 1: knocked by its decider (coop_b4_ots_take's *mis: its decider's next other state taken at
                        once, not on the states' timers), till that take */
    u8 gone;         /* 1: fallen, or sent flying (told again to a newcomer) */
} CoopB4Dk;
static CoopB4Dk s_b4dk[COOP_B4_DKN + 1];
static u8 s_b4dkN;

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
/* a knock from another console (a Bully's B4_KNOCK, Chief Chilly's B4_CHIT 0): our frames since the sender's hit,
   about: the link's way, as the core's snapshots (coop_w_snap_in's 2), never our F against the sender's: F differs
   by up to 6 frames between consoles (k7b4c4, 4J: its decider put him 6 frames too far down his slide, a witness 377
   in a frame; A2, 2J: the frames really gone by put him where the hitter's console had him, 1 unit off). Chief
   Chilly's, on F: our F 4 behind the hitter's made it -1, 127 in 7 bits, held at 20: 19 frames down his slide at
   once (418 at his 32 of speed, past 600 at his 65: not put at all) */
#define COOP_B4_AGE 2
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
    if (a->actor_id_value != PROFILE_KING_DONKETU && !coop_world_decides(a)) {
        ex >>= 1; /* (a Bully on a console that only watches it: half the way now, its decider's snapshots the rest; */
        ez >>= 1; /*  k7b4c3, 3J: the whole way was 287 in a frame there; Chief Chilly's as before) */
    }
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
        ex -= ex >> 2; ez -= ez >> 2; /* (three quarters now; its height the whole way: a copy under a ledge, eased
            into it, was pushed back out under it, BOT-S3's lll.1-2p 064622) */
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
/* (dead, l48) OV064, the Bullies' bank: see "the Bullies (daOts_c)" below */
#pragma define_section coop_ov064 ".coop_ov064" ".coop_ov064_bss" RWX
#pragma section coop_ov064 begin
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
    B4_DBG(0, a->m_pos.x >> 12);
    B4_DBG(1, a->m_pos.y >> 12);
    B4_DBG(2, a->m_pos.z >> 12);
    B4_DBG(5, s_w.s.F);
    B4_DBG(6, w);
    return 1;
}
#pragma section coop_ov064 end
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
/* another Bully's event out (the boss's snapshot not hurried by it) */
static int coop_b4_send_dk(CoopWid w, const u8 *arg, int counter) {
    u8 hot = s_b4.hot;
    int r = coop_b4_send(w, arg, counter);
    s_b4.hot = hot;
    return r;
}
#pragma section coop_ov064 begin
/* (CoopWorldClass.want) never through the core's scan: coop_b4_frame sends it */
static int coop_b4_want(const dActor_c *a) { (void)a; return 0; }
#pragma section coop_ov064 end
/* another Bully's line (its id w): the spare if every line is taken */
static CoopB4Dk *coop_b4_dk_of(CoopWid w) {
    int k;
    for (k = 0; k < s_b4dkN; k++)
        if (s_b4dk[k].wid == w)
            return &s_b4dk[k];
    if (k == COOP_B4_DKN) {
        k = COOP_B4_DKN;
        if (s_b4dk[k].wid == w)
            return &s_b4dk[k];
    } else {
        s_b4dkN++;
    }
    s_b4dk[k].wid = w;
    s_b4dk[k].mis = 0;
    s_b4dk[k].gone = 0;
    return &s_b4dk[k];
}

/* ======== the Bullies (daOts_c) ======== */
static BCAFile *coop_b4_bca(daOts_c *o, int k) { return (BCAFile *)o->m_file_table->files[k]->file_ptr; }
static int coop_b4_ots_anim(daOts_c *o) {
    int k;
    for (k = B4_OTS_DEATH; k <= B4_OTS_WALK; k++)
        if (o->m_anm_model.file == coop_b4_bca(o, k))
            return k;
    return 0;
}
/* (dead, l39) daOts_c's hooks (mods/bully_base.cpp: OV064, the Bullies' bank) and what they alone call: in
   OV064 (tools/fast_mod_build.py OV_SECTIONS), not resident. Every reference to them comes from OV064
   (move/movescan.py on l38: coop_b4_ots_floor_a from daOts_c::StepProc, coop_b4_ots_contact_a from
   daOts_c::behavior_common); none from a table, a pointer or a hook of ours: they run only with OV064 loaded.
   Code only (s_b4, s_b4dk: resident). The regions below: coop_b4_ots_by stays out (the events' code calls it).
   (dead, l48) coop_b4_minion in too, with coop_b4_shared and coop_b4_want above, coop_b4_snap_due and
   coop_b4_snap_out below: since c7c2768 LLL's code (w_b4_lv.inc) is in OV064, and their other callers are the
   levels that load it (SL's, EX_WARIO's Chief Chilly: s_level_actor_banks, bank 0's third), coop_b4_want by
   address in those levels' class tables (move/movescan.py --two and move/multibank.py on l47). */
#pragma section coop_ov064 begin
static int coop_b4_ots_shared(daOts_c *o) {
    if (o->actor_id_value != PROFILE_BOSS_DONKETU && o->actor_id_value != PROFILE_ICE_DONKETU)
        return 0;
    if (!coop_b4_shared(o))
        return 0;
    B4_DBG(3, o->tail().m_state);
    B4_DBG(4, o->actor_id_value == PROFILE_BOSS_DONKETU ? ((daBDonketu_c *)o)->m_num_bullies_killed : 0);
    return 1;
}

/* another Bully in a session (PROFILE_DONKETU with an id of its own: not one of the Big Bully's
   three): its id (COOP_WID_NONE: none, or alone) */
static CoopWid coop_b4_dk(daOts_c *o) {
    if (!s_w.on || o->actor_id_value != PROFILE_DONKETU || ((daDonketu_c *)o)->m_big_bully_id != 0)
        return COOP_WID_NONE;
    return coop_world_wid(o);
}
#pragma section coop_ov064 end

/* (WP-S's camera rule) a boss Bully's last hitter, aid: its mark (COOP_ACTOR_CINE), which its star takes
   as it comes out (coop_native/cine.inc: the star's cinematic on that player's console alone). The
   others spawn no star: no mark */
static void coop_b4_ots_by(daOts_c *o, int aid) {
    if (o->actor_id_value != PROFILE_DONKETU)
        COOP_ACTOR_CINE(o) = (u8)((COOP_ACTOR_CINE(o) & ~7) | (aid + 1));
}
#pragma section coop_ov064 begin
/* check_floor_death, its fall its decider's alone (bully_base.cpp's, + B4_DIE, B4_LAVA on its id w): a
   boss's, the authority's */
static void coop_b4_ots_floor(daOts_c *o, CoopWid w) {
    daOts_c::BullyTail &t = o->tail();
    dBgCh_Gnd rg;
    FxVec3 v;
    s32 dy;
    int r, by;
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
    if (!coop_world_decides(o)) {
        B4_ST(11); /* (its fall is its decider's: its B4_DIE) */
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
    if (r == SURFACE_TYPE_LAVA) { /* (its star its last hitter's: ours if our player's attack met it last, or none) */
        by = COOP_ACTOR_CINE(o) & 7;
        if (by == 0)
            by = (s_w.s.me & 3) + 1;
        coop_b4_ots_by(o, by - 1);
        arg[0] = (u8)(B4_LAVA | (by - 1));
    }
    arg[1] = (u8)((r == SURFACE_TYPE_LAVA ? 0 : 1) | (dy > 31 ? 31 : dy) << 2);
    coop_b4_put_xyz(&o->m_pos, arg + 2);
    if (o->actor_id_value == PROFILE_DONKETU) {
        coop_b4_dk_of(w)->gone = 1;
        coop_b4_send_dk(w, arg, 7);
    } else {
        s_b4.gone = 1;
        coop_b4_send(w, arg, 7);
    }
}
/* check_mario_collision, and our player's doing out (its answer: B4_KNOCK, B4_MEGA; for one of the
   Big Bully's three, code B4_MKNOCK | k on the Big Bully's id w) */
static void coop_b4_ots_contact(daOts_c *o, CoopWid w, int code) {
    daOts_c::BullyTail &t = o->tail();
    daPly_c *me = g_players[0];
    s32 st0 = t.m_state, ds0 = o->m_death_state;
    int mine = me != 0 && o->md_cc_ac_c.other_owner == me->unique_id;
    int lit = mine && coop_ply_vulnerable(me); /* (x23) its bump's flash: hurt()'s answer, as it is before it */
    u8 arg[8];
    o->check_mario_collision();
    if (!mine)
        return;
    MI_CpuClear8(arg, sizeof(arg));
    if (code == B4_KNOCK && o->m_death_state != ds0 && o->m_death_state == ENEMY_DEATH_INVINCIBLE_CHAR) {
        coop_b4_ots_by(o, s_w.s.me & 3);
        arg[0] = B4_MEGA;
        arg[1] = (u8)(s_w.s.me & 3);
        coop_w_put16(arg + 2, (u16)o->m_prev_angle.y);
        if (o->actor_id_value == PROFILE_DONKETU) {
            coop_b4_dk_of(w)->gone = 1;
            coop_b4_send_dk(w, arg, 4);
        } else {
            s_b4.gone = 1; /* (the Chill Bully: retail flies no Big Bully off) */
            coop_b4_send(w, arg, 4);
        }
        return;
    }
    if (t.m_state != daOts_c::STATE_KNOCKED_BACK || st0 == daOts_c::STATE_KNOCKED_BACK)
        return;
    coop_b4_ots_by(o, s_w.s.me & 3);
    arg[0] = (u8)code;
    /* (G5 29/12, x23) bit 1: no flash. Its walk's two (bully_base.cpp's check_mario_collision): on a shell, its
       flash always; a bump, its flash only if our player was hurt (not if invincible, already hurt, a cap's power).
       Without, ours flashed and theirs never (LLL 2 2J, BOT-NAV's l66 034220: 246 at Luigi's alone 1.3 s, his bump
       by one of the Big Bully's three, at Mario's alone twice 0.5 s) */
    arg[1] = (u8)(coop_b4_ots_anim(o) == B4_OTS_WALK ? 1 | (!lit && !me->is_on_shell()) << 1 : 0);
    arg[2] = (u8)((u16)o->m_prev_angle.y >> 8);
    arg[3] = (u8)((u32)o->m_horz_speed >> 12);
    coop_w_put16(arg + 4, (u32)(o->m_pos.x >> 12));
    coop_w_put16(arg + 6, (u32)(o->m_pos.z >> 12));
    if (o->actor_id_value == PROFILE_DONKETU) {
        if (code == B4_KNOCK)
            coop_b4_dk_of(w)->mis = 0; /* (our knock: the timers' rule keeps it, not its decider's knock before
                                          it; one of the Big Bully's three: w his, no line of its own) */
        coop_b4_send_dk(w, arg, 4); /* (its decider plays it, or we decide: its knock's new state holds
                                       ours against its decider's older snapshots meanwhile, COOP_B4_DK_NEW) */
        return;
    }
    coop_b4_send(w, arg, 4);
    if (code == B4_KNOCK)
        s_b4.lock = COOP_B4_LOCK;
}
/* one of the Big Bully's three: k 1..3 by where it came out (the ring of daBDonketu_c::init_resources: 0, 120,
   240 degrees, 500 units out), its Big Bully in *boss; 0: not one. Session or not (coop_b4_minion: in one) */
static int coop_b4_minion_k(daOts_c *o, daOts_c **boss) {
    daOts_c *b;
    s32 dx, dz;
    if (o->actor_id_value != PROFILE_DONKETU || ((daDonketu_c *)o)->m_big_bully_id == 0)
        return 0;
    b = (daOts_c *)dActor_c::find_with_id((u32)((daDonketu_c *)o)->m_big_bully_id);
    if (b == 0 || b->actor_id_value != PROFILE_BOSS_DONKETU || coop_world_wid(b) == COOP_WID_NONE)
        return 0;
    *boss = b;
    dx = (o->tail().m_home_pos.x - b->tail().m_home_pos.x + FX32_CONST(100)) >> 12;
    dz = (o->tail().m_home_pos.z - b->tail().m_home_pos.z) >> 12;
    return dz < 0 ? 1 : dx > 0 ? 2 : 3;
}
static int coop_b4_minion(daOts_c *o, daOts_c **boss) { return s_w.on ? coop_b4_minion_k(o, boss) : 0; }
/* (x95, WP-H 29/12) a Bully's fall with no session here (our player alone in the level): noted as a fall in a
   session is (another one gone, the Big Bully's three in mdead, the boss gone), so that a member that comes is told
   (coop_b4_tell_newcomer, the level's part on s_b4.tell) by the authority, this console then (the longest in the
   level, coop_w_pick_auth): its copy there gone at once, the boss's star still out coming from WP-S
   (COOP_WPS_C_BORN_OLD). All gone from the level, all anew (s_b4 at each level, coop_b4_frame). Solo, VS: noted,
   never told (no session). Not noted: one flown off by an invincible player alone (check_mario_collision's) */
static void coop_b4_alone_gone(daOts_c *o) {
    daOts_c *b;
    int k = coop_b4_minion_k(o, &b);
    CoopWid w = coop_world_wid(o);
    if (k != 0)
        s_b4.mdead |= (u8)(1u << k);
    else if (w == COOP_WID_NONE)
        return;
    else if (o->actor_id_value == PROFILE_DONKETU)
        coop_b4_dk_of(w)->gone = 1;
    else if (o->actor_id_value == PROFILE_BOSS_DONKETU || o->actor_id_value == PROFILE_ICE_DONKETU) {
        s_b4.wid = w;
        s_b4.prof = o->actor_id_value;
        s_b4.gone = 1;
    }
}
/* (bully_base.cpp's behavior_common: its check_mario_collision) our player's contact with a boss Bully
   or one of the Big Bully's three, and its answer out; the others' retail */
static void coop_b4_ots_contact_h(daOts_c *o) {
    daOts_c *boss = 0;
    CoopWid w;
    int mk;
    if (coop_b4_ots_shared(o)) {
        coop_b4_ots_contact(o, s_b4.wid, B4_KNOCK);
        return;
    }
    w = coop_b4_dk(o);
    if (w != COOP_WID_NONE) {
        coop_b4_ots_contact(o, w, B4_KNOCK);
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
    CoopWid w = coop_b4_dk(o);
    int mk;
    if (s_w.on && (o->actor_id_value == PROFILE_BOSS_DONKETU || o->actor_id_value == PROFILE_ICE_DONKETU)
        && coop_world_wid(o) != COOP_WID_NONE)
        w = coop_world_wid(o);
    if (w != COOP_WID_NONE) {
        coop_b4_ots_floor(o, w);
        return;
    }
    mk = coop_b4_minion(o, &boss);
    o->check_floor_death();
    if (!s_w.on && st0 < daOts_c::STATE_DYING && t.m_state >= daOts_c::STATE_DYING)
        coop_b4_alone_gone(o); /* (x95: no session here) */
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
#pragma section coop_ov064 end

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
/* toward its decider's snapshot: a boss's (lock: our answer held while s_b4.lock runs) state after *mis
   of its snapshots in another state in a row, an ordinary Bully's once neither state is new (COOP_B4_DK_NEW) */
static void coop_b4_ots_take(daOts_c *o, const u8 *d, s32 age, u8 *mis, int lock) {
    daOts_c::BullyTail &t = o->tail();
    s32 st = d[10] & 7, an = d[10] >> 5, hs = (s32)(s8)d[8] << 12, vy = (s32)(s8)d[9] << 12;
    s16 c = (s16)(d[7] << 8 | 0x80), ang = (s16)(d[6] << 8 | 0x80);
    B4_ST(1);
    if (o->m_death_state != 0 || t.m_state >= daOts_c::STATE_DYING || st >= daOts_c::STATE_DYING)
        return; /* (dying: its own way, from its decider's event) */
    if (lock && s_b4.lock) {
        if (st != t.m_state || coop_b4_adiff(o->m_prev_angle.y, c) > 0x2000) {
            B4_ST(15);
            return; /* (ours shown until the authority's snapshot has it too) */
        }
        s_b4.lock = 0;
        B4_ST(13);
    }
    if (st != t.m_state) {
        B4_ST(15);
        if (lock) {
            if (++*mis < COOP_B4_MIS)
                return;
        } else if (!*mis && (o->m_state_timer < COOP_B4_DK_NEW || d[11] < COOP_B4_DK_NEW))
            return;
        t.m_state = st; /* (its state, after a few: a turn, a ledge we did not see) */
        t.m_hop_count = (u8)((d[10] >> 3) & 3);
        o->m_state_timer = d[11];
        if (an >= B4_OTS_DEATH && an <= B4_OTS_WALK)
            o->m_anm_model.set_anim(coop_b4_bca(o, an), ANIM_LOOP, st == daOts_c::STATE_CHASE ? 0x2000 : FX32_ONE, 0);
        B4_ST(3);
        *mis = 0;
    } else if (lock)
        *mis = 0; /* (an ordinary Bully's knock by its decider kept through the same state's snapshots) */
    coop_b4_ease(o, d, c, hs, age);
    coop_b4_ease_rest(o, ang, c, hs, vy);
}
static void coop_b4_dk_take(dActor_c *a, const u8 *d, s32 age) {
    coop_b4_ots_take((daOts_c *)a, d, age, &coop_b4_dk_of(coop_world_wid(a))->mis, 0);
}
/* a Bully knocked back by another console's player (B4_KNOCK, B4_MKNOCK): from where it was there,
   carried as far as it slid since; 0: retail's no (no second knock while knocked back) */
static int coop_b4_knock_in(daOts_c *o, const CoopWorldEv *e) {
    daOts_c::BullyTail &t = o->tail();
    s16 c = (s16)(e->arg[2] << 8 | 0x80);
    daPly_c *by = coop_world_player(e->from);
    s32 now, d;
    int r = 0;
    /* (G5 29/12, x23) knocked back here already (an earlier knock, or its decider's as its snapshot has it): no
       second knock here, but the hit landed at its hitter's, its flash and sound here too, as on that screen (SL 2
       4J: the Chill Bully's 246 at one console alone 1.3 s, BOT-NAV's l64 013004; LLL 2 2J: one of the Big
       Bully's three, 001345) */
    if (t.m_state != daOts_c::STATE_KNOCKED_BACK) {
        coop_b4_ots_by(o, e->from);
        d = coop_b4_slide((s32)e->arg[3] << 12, t.m_horz_decel, COOP_B4_AGE, &now);
        coop_b4_put_at(o, coop_b4_g16(e->arg + 4) << 12 | 0x800, coop_b4_g16(e->arg + 6) << 12 | 0x800, c, d);
        o->m_prev_angle.y = c;
        o->m_horz_speed = now;
        o->m_anm_model.set_anim(coop_b4_bca(o, (e->arg[1] & 1) ? B4_OTS_WALK : B4_OTS_HIT), ANIM_LOOP, FX32_ONE, 0);
        t.m_state = daOts_c::STATE_KNOCKED_BACK;
        t.m_hop_count = 0;
        o->m_state_timer = 0;
        r = 1;
    }
    if (!(e->arg[1] & 2) && by != 0) /* (its hitter's flash, B4_KNOCK's bit 1: an attack's always, its walk's told) */
        o->spawn_hit_particles((char *)by);
    o->play_hit_sound();
    if (e->arg[1] & 1)
        o->play_shell_hit_sound();
    return r;
}
/* a Bully's fall (B4_DIE, B4_MDIE): where it fell there, as check_floor_death has it; gone at once
   for a newcomer (B4_DIE how 2: it fell long ago) */
static void coop_b4_die_in(daOts_c *o, const CoopWorldEv *e) {
    daOts_c::BullyTail &t = o->tail();
    FxVec3 p;
    if ((e->arg[1] & 3) == 2) {
        t.m_state = daOts_c::STATE_REMOVE;
        o->m_state_timer = 0;
        return;
    }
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
/* a Bully's event: another console's answer (its player's doing), or its decider's fall (dk: another
   Bully's line, 0: a boss: its level's part, w_b4_lv.inc, calls here once it is down) */
static void coop_b4_bully_in(daOts_c *o, const CoopWorldEv *e, CoopB4Dk *dk) {
    daOts_c::BullyTail &t = o->tail();
    FxVec3 p;
    int c = e->arg[0];
    if (o->m_death_state != 0 || t.m_state >= daOts_c::STATE_DYING) {
        B4_ST(6);
        return;
    }
    if ((c & 0xfc) == B4_LAVA) { /* (in the lava: its star its hitter's) */
        coop_b4_ots_by(o, c & 3);
        c = B4_DIE;
    }
    switch (c) {
    case B4_KNOCK:
        if (!coop_b4_knock_in(o, e)) {
            B4_ST(6); /* (retail's: no second knock while knocked back) */
            return;
        }
        break;
    case B4_MEGA: /* kill_by_invincible_char, its 1-up count its player's own (its star its player's) */
        coop_b4_ots_by(o, e->arg[1] & 3);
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
        if (dk != 0)
            dk->gone = 1;
        else
            s_b4.gone = 1;
        break;
    case B4_DIE:
        coop_b4_die_in(o, e);
        B4_ST(8);
        if (dk != 0) {
            dk->gone = 1;
            dk->mis = 0;
        } else {
            s_b4.gone = 1;
            s_b4.mis = 0;
            s_b4.lock = 0;
        }
        return;
    default:
        return;
    }
    if (dk != 0) {
        u8 ow = coop_world_owner(dk->wid);
        dk->mis = e->from == (ow != COOP_AID_NONE ? ow : coop_world_authority()); /* (its decider's knock) */
    } else
        s_b4.mis = 0;
    B4_ST(5);
}

/* ======== the core's hooks (classes.inc) ======== */
static void coop_b4_dk_event(dActor_c *a, const CoopWorldEv *e) {
    if (e->type != COOP_WEV_CLASS || ((daDonketu_c *)a)->m_big_bully_id != 0)
        return;
    coop_b4_bully_in((daOts_c *)a, e, coop_b4_dk_of(coop_world_wid(a)));
}
/* (coop_world_pkg_meet) our player met a boss: its answer goes out, not the core's COOP_WEV_HIT */
static int coop_b4_meet(const dActor_c *t, int kind) {
    if (kind == 2 || t == 0)
        return 0;
    return t->actor_id_value == PROFILE_BOSS_DONKETU || t->actor_id_value == PROFILE_ICE_DONKETU
           || t->actor_id_value == PROFILE_KING_DONKETU || t->actor_id_value == PROFILE_DONKETU;
}
/* (the authority, a second after a member came) what is done for good here, again: the other
   Bullies gone (B4_DIE, gone at once; the boss, the Big Bully's three, the arena's ice: their
   level's part, on s_b4.tell). 1: the queue was full, the rest later (s_b4.told sent already) */
static int coop_b4_tell_newcomer(void) {
    u8 arg[8];
    int n = 0, k;
    for (k = 0; k <= COOP_B4_DKN; k++) {
        if ((k < s_b4dkN || k == COOP_B4_DKN) && s_b4dk[k].gone && s_b4dk[k].wid != COOP_WID_NONE
            && n++ >= s_b4.told) {
            MI_CpuClear8(arg, sizeof(arg));
            arg[0] = B4_DIE;
            arg[1] = 2; /* (a newcomer's: gone long ago, gone at once) */
            if (!coop_b4_send_dk(s_b4dk[k].wid, arg, 7))
                return 1;
            s_b4.told++;
        }
    }
    return 0;
}
#pragma section coop_ov064 begin /* (OV064 too: above) */
/* (the authority) the boss whose snapshot is due this frame (0: none): its code ran lately (near a
   player), 1 frame in 2, every frame for a while after a change */
static dActor_c *coop_b4_snap_due(void) {
    dActor_c *a;
    if (!s_w.on || s_b4.wid == COOP_WID_NONE || !coop_world_am_authority() || (u32)(s_w.s.F - s_b4.F) > 2)
        return 0; /* (not the authority, or its code did not run lately: far from every player, or gone) */
    if (s_b4.hot == 0 && (s_w.s.F & 1))
        return 0;
    a = coop_world_find(s_b4.wid);
    return a != 0 && a->actor_id_value == s_b4.prof ? a : 0;
}
/* its snapshot d (n bytes, the state byte d[10]) first in our record */
static void coop_b4_snap_out(const u8 *d, int n) {
    if (d[10] != s_b4.last) { /* (another state: every frame for a while) */
        s_b4.last = d[10];
        s_b4.hot = COOP_B4_HOT;
    }
    if (coop_world_snap_now(s_b4.wid, d, n))
        B4_ST(0);
}
#pragma section coop_ov064 end
/* (coop_world_pkg_frame) each frame before the stage, before the level's part (the boss's snapshot) */
static void coop_b4_frame(void) {
    if (s_b4.level != s_w.s.level) {
        s_b4.level = s_w.s.level;
        s_b4.wid = COOP_WID_NONE;
        s_b4.lock = s_b4.hot = s_b4.mis = s_b4.ask = s_b4.bypass = s_b4.mdead = s_b4.rejoin = s_b4.tell = s_b4.gone = 0;
        s_b4dkN = 0;
        s_b4dk[COOP_B4_DKN].wid = COOP_WID_NONE;
        s_b4dk[COOP_B4_DKN].gone = 0;
        B4_DBG(7, 0);
    }
    if (s_w.on && (s_w.s.mask & ~s_b4.mask & 15) != 0) {
        s_b4.rejoin = 60; /* (a member came: what is done for good, to it, in a second) */
        s_b4.told = 0;
        s_b4.gen++;
    }
    s_b4.mask = s_w.on ? s_w.s.mask : 0;
    if (s_b4.rejoin != 0 && --s_b4.rejoin == 0 && s_w.on && coop_world_am_authority()) {
        s_b4.tell = 1; /* (the boss, its three, the arena's ice: its level's frame, just after this one) */
        if (coop_b4_tell_newcomer())
            s_b4.rejoin = 15; /* (the queue full: the rest a bit later) */
    }
    if (s_b4.lock != 0 && --s_b4.lock == 0)
        B4_ST(14);
    if (s_b4.hot != 0)
        s_b4.hot--;
    if (s_b4.ask != 0)
        s_b4.ask--;
}

/* the ARM entry points (mods/*.cpp are ARM: their calls and asm b land here), on to the Thumb bodies */
#pragma push /* (HOOKS.md thumb: an ARM zone, the state before it back after) */
#pragma thumb off
#pragma dont_inline on
#pragma section coop_ov064 begin /* (OV064 too: above) */
extern "C" void coop_b4_ots_contact_a(daOts_c *o) { coop_b4_ots_contact_h(o); }
extern "C" void coop_b4_ots_floor_a(daOts_c *o) { coop_b4_ots_floor_h(o); }
#pragma section coop_ov064 end
#pragma dont_inline reset
#pragma pop

/* each boss's own: its level's alone, in that level's overlay (the Big Bully LLL's, the Chill Bully
   SL's, Chief Chilly and his arena's ice level 49's) */
#include "coop_world/w_b4_lv.inc"
#include "coop_world/w_b4_ex.inc"
