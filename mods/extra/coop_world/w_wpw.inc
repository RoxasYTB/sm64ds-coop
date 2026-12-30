/* coop_world/w_wpw.inc (coop_world.cpp's part, through classes.inc): WP-W,
   what one level holds for every player at once (1.4, no lockstep).

   - WDW's two waters (WC_MIZU: the pool's, create_param & 1 = 0, its height
     from the painting's band at the start; the town's, 1): the height a
     crystal (WC_OBJ03) set. The console whose player touched one asks the
     authority (W_CHG, with the version it had). The authority takes an ask
     made on its newest version and answers every ask with its water as it
     is (W_FULL: version, target, height). The others take the authority's
     newest; while our own ask waits, only its answer.
   - the Event bits of the level's purple switches (HANSWITCH): sent by the
     console whose player pressed the switch (E_CHG, a COOP_WEV_LEVEL: bits
     set, cleared); the switch is pressed again on the others (SW), its own
     code ticks there. A switch's copy sends nothing (the presser's timer
     rules its bit).
   - the one-way states (every member sends its own at a member's arrival,
     the union holds): the basement's pillars (C0_SWITCH: POUND; the water
     drains by its save flag), THI's cork (TT_FUTA) and SSL's pyramid (Event
     bit 0xe: E_CHG; what follows that bit is set here), the pyramid's
     plates (PLATE), the sunken ship's water (KS_MIZU: DRAIN).
   - a member's arrival: the authority's waters (at once), its switch bits
     and ticking switches (their time), and every member's one-way state.
   - TTC's band: G12 carries it; coop_wpw_band_out gives ours,
     coop_wpw_band_in takes the authority's, once an arrival (G12's
     coop_wclk_ttc_band, coordinator 26/12 09:55): TTC's part puts each
     mechanism in the band's phase, a still one as its start with it would,
     one that ran here back to its start (G12's replay) or by its decider's
     whole state.
   - two save flags the others' file brings in (coop_flags.cpp) while we
     are in their level, which retail reads at the object's start only: the
     moat drained (the castle's grounds, 01) and the wing cap's "?" switch
     pressed (its course, 31), done here as they happen there.
   Our events: the level's bits are COOP_WEV_LEVEL (keys 0x10-0x1f, played
   with no object: the level part's level_in), the rest COOP_WEV_CLASS (arg[0]
   COOP_WPW_*) about the object, alive on the receiver. Each frame, after
   coop_world_frame (coop_world_pkg_frame).
   Resident (s_wpw): the session as the level parts need it (s_wpw.arr: its
   start, a member new to us, the authority's arrival burst), our events out
   (coop_wpw_post, coop_wpw_flush), the level's bits for a meeting (s_wpw.ev),
   TTC's band. Each level's part is a level package in its own overlay
   (CORE-API.md §10, coop_world/lv_pkgs.inc): the castle's grounds (01), the
   basement (04), the sunken ship (09), SSL (16), WDW (21), THI's two islands
   (24, 25), TTC (27), the wing cap's course (31), and the switch levels (06
   08 13 18 21 25 28 35 39: lots/wpw.md, a sweep of every level): their bits
   and switches, coop_world/w_wpw_lv.inc, its code in each (one copy a
   level). */
#include "game/stage/area_ids.h"
#include "game/stage/stage_events.h"
#include "menu/hud/minimap.h"
#include "engine/math/unit_scales.h"
#include "game/actors/object/wet_dry_water.h"
#include "game/actors/object/star_switch.h"
#include "game/actors/object/tiny_island_cover.h"
#include "game/actors/object/basement_switch_pillar.h"
#include "game/actors/object/sunken_ship_water.h"
#include "game/actors/object/pyramid_top.h"
#include "game/actors/object/pyramid_top_tag.h"
#include "game/actors/platform/clockwork_pendulum.h"
#include "game/actors/platform/clockwork_conveyor_belt.h"
#include "game/actors/platform/clockwork_moving_bar.h"
#include "game/actors/platform/clockwork_moving_cube.h"
#include "game/actors/platform/clockwork_hand.h"
#include "game/actors/platform/clockwork_rotating_block.h"
#include "engine/math/course_random.h"
#include "game/actors/object/castle_moat_water.h"
#include "game/actors/object/question_switch.h"
#include "engine/save/save_section.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"
#include "game/game_mode.h"

extern u8 g_level_entry_band;
extern s32 s_event_flags; /* (the level's Event bits: stage_scene.cpp; Event::get_bit, set_bit, clear_bit are its bits alone) */
/* TTC's band tables (their mechanisms' starts), retail's types: G12's w_clock.inc, included first, declares them the
   same (w14/g12; the integrator's a3da714) */
extern u8 s_ttc_rotating_solid_initial_delays[4];
extern const s16 s_ttc_pendulum_initial_accels[4];
extern const int s_ct_mecha04_belt_speeds[4];
extern const s16 s_ttc_moving_bar_delays[4];
extern const s16 s_ct_mecha10_step_timers[2][4];
#ifndef COOP_TTC_STOPPED /* (no TTC declarations from G12 in this build: ours) */
struct CoopTtcLift { /* clockwork_moving_cube.cpp's LiftMotion */
    s32 vert_speed;
    u16 move_timer;
};
extern const CoopTtcLift s_ct_mecha08_lift_motions[4][2];
#endif

#define COOP_WPW_PROFILE_TT_FUTA 104 /* (not in profile_ids.h: between HM_BASKET and TT_WATER) */
#define COOP_WPW_PROFILE_CT_MECHA12L 121
#define COOP_WPW_N 8      /* switches a level (WDW 3) */
#define COOP_WPW_OUT 8    /* our events waiting to go out, one a frame (an arrival in WDW: 6) */
#define COOP_WPW_QMAX 12  /* the core's queue this long: ours wait */
#define COOP_WPW_ASK 60   /* frames: our ask unanswered, sent again (3 times) */
#define COOP_WPW_MONO_BIT 14 /* Event bit 0xe: THI's drained islands, SSL's sunk pyramid */
#define COOP_WPW_SW_LAG 4 /* frames: a switch's time on the way */
#define COOP_WPW_SW_IDLE 0 /* daObjSwitch_c::m_state (star_switch.cpp's own enum) */
#define COOP_WPW_SW_PRESSED 1
#define COOP_WPW_SW_TICKING 2

enum { /* arg[0]: our COOP_WEV_LEVEL keys (0x10-0x1f), then our COOP_WEV_CLASS codes */
    COOP_WPW_EFULL = 0x10, /* the authority's switch bits: 1-2 the bits, 3-4 the level's switch bits */
    COOP_WPW_ECHG,         /* bits changed here: 1-2 set, 3-4 cleared, 5 1: just now (0: a state, at an arrival) */
    COOP_WPW_WFULL = 0xa1, /* the authority's water: 1 version, 2-3 target, 4-5 height (units), 6 for (aid | 4: an answer, | 0x80: at once), 7 the ask's number */
    COOP_WPW_WCHG,         /* our player touched a crystal: 1 the version we had, 2-3 the target, 4 our ask's number */
    COOP_WPW_SW,           /* a switch pressed: 1 its state, 2-3 its timer, 4 1: a state (an arrival: ticking for that long) */
    COOP_WPW_POUND,        /* a pillar pounded */
    COOP_WPW_PLATE,        /* one of the pyramid's plates touched */
    COOP_WPW_DRAIN         /* the ship's water draining: 1 1: a state (at once) */
};
enum { /* s_wpw.arr: what came this frame (the resident part sets it each frame), for the level parts */
    COOP_WPW_A_MONO = 1,  /* a member new to us: our one-way states */
    COOP_WPW_A_BURST = 2, /* the authority's arrival burst (ours): our level state, at once */
    COOP_WPW_A_BEGIN = 4  /* a session began */
};
struct CoopWpwObj {
    dActor_c *a;  /* this frame's (0: not here now) */
    u16 wid;
    u8 kind;      /* its profile's place in its table + 1 (coop_wpw_find) */
    u8 seen;      /* 1: seen here; 2: seen, then gone */
    u8 st;        /* its state as last seen (a switch's m_state, a pillar pressed, a plate or a ship done) */
    u8 by;        /* a switch: whose player pressed it (COOP_AID_NONE: ours or nobody's) */
    u8 bit;       /* a switch: its Event bit; a water: which (0 the pool, 1 the town) */
    u8 act;       /* a switch: not idle this frame or the last (its bit's changes are its own) */
    s32 val;      /* a water: its target as last seen */
};
struct CoopWpwWater {
    u8 ver, verOk;    /* the authority's version we have (ours, the authority's) */
    u8 pend, pendN;   /* our ask, unanswered; its number */
    u8 n, tries;      /* our asks' count; the times the waiting one went */
    u16 pendF;        /* frames it waits */
    s32 pendT;        /* its target (fx32) */
    struct { u8 ok, ver, by, n; s16 t, p; } got[4]; /* each member's newest W_FULL (taken once it is the authority) */
};
typedef struct CoopWpwView { /* (lab: /api/mem at the xMAP's g_coop_wpw_view) */
    u8 magic, on, auth, n;   /* 'w', a session, the authority seen, switches */
    s8 level; u8 flags;      /* bit 0-1 pillars pressed, 2 ship drained, 3 pyramid gone, 4-7 plates gone */
    u16 bits, mask;          /* the level's shared Event bits now, which ones */
    u8 ver[2], pend[2];
    s32 wt[2], wp[2];        /* the waters' target and height (units) */
    u8 sw[4];                /* the first 4 switches' state */
    u16 F, band;
    u16 eF, wF;              /* the session frame (s_w.s.F) of the last change of the bits, of a water's target */
} CoopWpwView;
#if COOP_DEBUG
extern "C" {
u32 g_coop_wpw_st[16]; /* 0 events queued 1 sent 2 dropped 3 taken 4 water asks out 5 water fulls out 6 water taken
                          7 asks refused 8 bits out 9 bits taken 10 presses out 11 presses played 12 arrivals (ours)
                          13 one-way states out 14 one-way played 15 bands taken (TTC's part: once an arrival) */
CoopWpwView g_coop_wpw_view;
u32 g_coop_wpw_test; /* (lab, cmd 6) code | n << 8: 1 the switch of Event bit n pressed, 2 pillar n pounded, 3 the
                        cork pounded, 4 plate n touched, 5 the ship's chests open, 6 band n taken (as G12's clock
                        would hand it); done here (1, 6) or by its level part, as our player would, then 0 */
}
#define WPW_ST(i) (g_coop_wpw_st[i]++)
#define WPW_VF(f) (g_coop_wpw_view.f = (u16)s_w.s.F)
#else
#define WPW_ST(i) ((void)0)
#define WPW_VF(f) ((void)0)
#endif

/* ======== resident: the session for the level parts, our events out, the level's bits for a meeting, the band ======== */
static struct {
    s8 level;
    u8 lvlOk, gen;                 /* gen: this level start's number (never 0: a level part's BSS starts at 0) */
    u8 on, mem, auth, burstMem, monoMem;
    u8 arr;                        /* COOP_WPW_A_*: this frame's, for the level's part */
    u8 band;                       /* 1: the authority's band taken here (TTC's part: its mechanisms in its phase) */
    u8 outH, outN;
    u16 F;
    u16 ev;                        /* the level's bits our events own (its part sets them: coop_world_pkg_evbits) */
    CoopWorldEv out[COOP_WPW_OUT];
} s_wpw;
static u16 s_wpw_swprof[1] = {PROFILE_HANSWITCH};
/* A purple switch's press is its presser's console's, by its event: here only our player presses it (or not a
   player: as retail). A guard: G6 (w_ride.inc) called a puppet's floor object's stood_on with the puppet (de49536),
   retail's press then (m_player_nearby, star_switch.cpp), a press of ours here for the switches' watch, at the frame
   the puppet's records put it there, without the event's lag, or on a rim its presser stands off. Since 1f0beb9
   (w14/g6) G6 calls it for a puppet only on its carriers (path lifts, lifts, seesaws), not on a switch */
static void coop_wpw_sw_stood(dBgW *c, dActor_c *owner, dActor_c *other) {
    if (other->actor_id_value == PROFILE_PLAYER && other != (dActor_c *)g_players[0])
        return;
    daObjSwitch_c::on_stood_upon(c, owner, other);
}

/* (the authority picked with every member's frames known: B's coop_world_auth_final, m12) */
static int coop_wpw_am_auth(void) { return coop_world_auth_final() && coop_world_am_authority(); }
static struct CoopWpwObj *coop_wpw_obj_in(struct CoopWpwObj *t, int n, CoopWid w) {
    int k;
    for (k = 0; k < n; k++)
        if (t[k].wid == w)
            return &t[k];
    return 0;
}
/* (the level parts') this frame's actors of the profiles prof[0..np) in table t (*n of max, kept from a frame
   to the next): a this frame's (0: not here now), seen 1, then 2 once gone; a new one its wid, its kind (its
   profile's place + 1), by COOP_AID_NONE. Bit k of the result: t[k] new now */
static u32 coop_wpw_find(struct CoopWpwObj *t, u8 *n, int max, const u16 *prof, int np) {
    dActor_c *a;
    int k;
    u32 nw = 0;
    for (k = 0; k < *n; k++)
        t[k].a = 0;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        int j;
        CoopWid w;
        struct CoopWpwObj *o;
        if (a->should_be_killed)
            continue;
        for (j = 0; j < np && prof[j] != a->actor_id_value; j++)
            ;
        if (j == np)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE)
            continue;
        o = coop_wpw_obj_in(t, *n, w);
        if (o == 0) {
            if (*n >= max)
                continue;
            nw |= 1u << *n;
            o = &t[(*n)++];
            o->wid = w;
            o->kind = (u8)(j + 1);
            o->by = COOP_AID_NONE;
        }
        o->a = a;
        o->seen = 1;
        if (a->actor_id_value == PROFILE_HANSWITCH)
            ((daObjSwitch_c *)a)->m_mesh_collider.set_stood_on_callback(&coop_wpw_sw_stood);
    }
    for (k = 0; k < *n; k++)
        if (t[k].a == 0 && t[k].seen)
            t[k].seen = 2;
    return nw;
}
/* (coop_world_pkg_evbits, HOOKS.md wpw-meet) the bits our events set and clear: the level's switch bits and its
   one-way bit, left by a meeting's union of the members' blobs (coop_meet_sync) */
static u32 coop_wpw_evbits(void) {
    return s_wpw.level == g_current_sublevel ? (u32)s_wpw.ev : 0;
}

/* ---- our events out: one a frame (coop_wpw_flush, at the end of the level part's frame), while the core's queue has room ---- */
static void coop_wpw_post(CoopWid wid, u8 code, const u8 *p, int n) {
    CoopWorldEv *e;
    int k;
    if (!s_wpw.on || (code >= 0x20 && wid == COOP_WID_NONE))
        return;
    if (s_wpw.outN == COOP_WPW_OUT) {
        WPW_ST(2);
        return;
    }
    e = &s_wpw.out[(s_wpw.outH + s_wpw.outN++) % COOP_WPW_OUT];
    e->type = code < 0x20 ? COOP_WEV_LEVEL : COOP_WEV_CLASS;
    e->from = 0;
    e->wid = code < 0x20 ? COOP_WID_NONE : wid;
    e->arg[0] = code;
    for (k = 0; k < 7; k++)
        e->arg[1 + k] = k < n ? p[k] : 0;
    WPW_ST(0);
}
static void coop_wpw_post1(const struct CoopWpwObj *o, u8 code, u8 v) { /* one byte: 1 a state (an arrival's) */
    coop_wpw_post(o->wid, code, &v, 1);
}
static void coop_wpw_echg(u16 set, u16 clr, int now) { /* the level's bits changed here: set, cleared, 1 just now */
    u8 d[5];
    coop_w_put16(d, set);
    coop_w_put16(d + 2, clr);
    d[4] = (u8)(now != 0);
    coop_wpw_post(COOP_WID_NONE, COOP_WPW_ECHG, d, 5);
    WPW_ST(8);
}
static void coop_wpw_flush(void) {
    if (s_wpw.outN == 0)
        return;
    if (!s_wpw.on) {
        s_wpw.outN = 0;
        return;
    }
    if (s_w.qn >= COOP_WPW_QMAX)
        return;
    if (coop_world_send(&s_wpw.out[s_wpw.outH]))
        WPW_ST(1);
    s_wpw.outH = (u8)((s_wpw.outH + 1) % COOP_WPW_OUT);
    s_wpw.outN--;
}

/* ---- each frame (coop_world_pkg_frame, classes.inc; the level's part after it, coop_world_lv_frame) ---- */
static void coop_wpw_level(s8 lv) {
    u8 g = (u8)(s_wpw.gen + 1);
    MI_CpuClear8(&s_wpw, sizeof(s_wpw));
#if COOP_DEBUG
    MI_CpuClear8(&g_coop_wpw_view, sizeof(g_coop_wpw_view));
#endif
    s_wpw.level = lv;
    s_wpw.lvlOk = 1;
    s_wpw.gen = g != 0 ? g : 1;
}
/* the session, for the level's part (s_wpw.arr): its start, a member new to us, the authority's arrival burst */
static void coop_wpw_session(void) {
    int on = coop_world_on();
    u8 me = (u8)coop_world_me();
    u8 mem = on ? (u8)coop_world_members() : 0, others = (u8)(mem & ~(1u << me));
    if (on && !s_wpw.on) { /* a session begins: the authority's state to take, ours to give */
        s_wpw.burstMem = s_wpw.monoMem = 0;
        s_wpw.auth = COOP_AID_NONE;
        s_wpw.arr |= COOP_WPW_A_BEGIN;
    }
    s_wpw.on = (u8)on;
    s_wpw.mem = mem;
    if (!on)
        return;
    if (others & ~s_wpw.monoMem)
        s_wpw.arr |= COOP_WPW_A_MONO; /* (a member new to us: our one-way state) */
    s_wpw.monoMem = others;
    if (coop_world_auth_final()) {
        u8 au = coop_world_authority();
        if (au == me && ((others & ~s_wpw.burstMem) || s_wpw.auth != me)) { /* (a member new, or the authority now ours) */
            s_wpw.arr |= COOP_WPW_A_BURST;
            WPW_ST(12);
        }
        s_wpw.burstMem = au == me ? others : 0;
        s_wpw.auth = au;
    }
}
#if COOP_DEBUG
static void coop_wpw_view(void) { /* (ours; the level's part fills n, bits, mask, sw, ver, pend, wt, wp, flags) */
    CoopWpwView *v = &g_coop_wpw_view;
    v->magic = 'w';
    v->on = s_wpw.on;
    v->auth = s_wpw.on ? coop_world_authority() : COOP_AID_NONE;
    v->level = s_wpw.level;
    v->F = s_wpw.F;
    v->band = g_level_entry_band;
}
static void coop_wpw_test(void) { /* (code 6 here, the others: their level part's) */
    u32 t = g_coop_wpw_test;
    if ((t & 0xff) == 6) {
        g_coop_wpw_test = 0;
        coop_wpw_band_in((u8)((t >> 8) & 0xff));
    }
}
#else
#define coop_wpw_view() ((void)0)
#define coop_wpw_test() ((void)0)
#endif
static void coop_wpw_frame(void) { /* (coop_world_pkg_frame, classes.inc; the level's part after it) */
    s8 lv = g_current_sublevel;
    if (!s_wpw.lvlOk || lv != s_wpw.level)
        coop_wpw_level(lv);
    if (s_wpw.F < 0xffff)
        s_wpw.F++;
    s_wpw.arr = 0;
    coop_wpw_test();
    coop_wpw_session();
    coop_wpw_view();
}

/* ---- TTC's band (G12 carries it: HOOKS.md, lots/wpw.md): TTC's part puts its mechanisms in its phase ---- */
extern "C" u8 coop_wpw_band_out(void) { return g_level_entry_band; }
/* the authority's band, taken after our level's start, once an arrival (G12's coop_wclk_ttc_band: its mechanisms stand
   one frame more, TTC's part runs before they go); WDW's pool follows the authority's water, not the band */
extern "C" void coop_wpw_band_in(u8 band) {
    if (band > 3 || band == g_level_entry_band)
        return;
    g_level_entry_band = band;
    if (g_current_sublevel == SUBLEVEL_CLOCK_TOWER)
        s_wpw.band = 1;
}

/* ======== each level's part: a level package in its overlay (CORE-API.md §10: its section declared once in
   coop_world/lv_sections.inc; nothing const in a section) ======== */

/* ---- 01 the castle's grounds: the moat (MC_WATER) drained here too when the basement's flag comes in while we are
   here (coop_flags.cpp ORs the others' event_flags into our save; retail reads the flag at the moat's start only):
   lowered as the basement's own water drains (basement_water.cpp: 5 units a frame, its sound, g_water_height), the
   waterfalls' mist taken along to their low places, then the moat's grates (MC_METALNET's water ones) gone and the
   map's moat redrawn, as a start with the flag has them. The flag is the save's: no event of ours. ---- */
#pragma section coop_lv01 begin
extern FxVec3 s_mc_water_waterfall_positions[7];
extern FxVec3 s_mc_water_lowered_waterfall_positions[7];
extern int g_water_height;
extern unsigned char g_game_mode;
#define COOP_WPW_PROFILE_MC_METALNET 339 /* (not in profile_ids.h) */
#define COOP_WPW_MOAT_LOW (-FX32_CONST(700)) /* (castle_moat_water.cpp: a start with the flag) */
#define COOP_WPW_MOAT_STEP FX32_CONST(5)     /* (basement_water.cpp's drain, a frame) */
static struct { u32 uid; u8 k; } s_wpw_lv01_wf[16]; /* the moats' waterfalls (spawn_waterfalls: 7 a moat), their place k */
static u8 s_wpw_lv01_nwf, s_wpw_lv01_st; /* st: 0 up (or not here yet), 1 draining, 2 down (here, or at our start) */
static u16 s_wpw_lv01_i, s_wpw_lv01_n;   /* the drain's frame, its frames (the highest moat's) */
static u32 s_wpw_lv01_snd;
static void coop_lv01_wpw_frame(void) {
    dActor_c *a;
    int k, high = 0;
    if (s_wpw_lv01_st == 2 || g_game_mode == GAME_MODE_VS || !(g_save_block.file.event_flags & FILE_EVENT_BASEMENT_WATER_DRAINED))
        return;
    if (s_wpw_lv01_st == 0) { /* the flag new here: the moats up, their waterfalls at their places */
        for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
            if (a->should_be_killed)
                continue;
            if (a->actor_id_value == PROFILE_MC_WATER) {
                k = (a->m_pos.y - COOP_WPW_MOAT_LOW) / COOP_WPW_MOAT_STEP;
                high |= 1;
                if (k > (int)s_wpw_lv01_n)
                    s_wpw_lv01_n = (u16)k;
            } else if (a->actor_id_value == PROFILE_WATERFALL && s_wpw_lv01_nwf < 16) {
                for (k = 0; k < 7; k++)
                    if (a->m_pos.x == s_mc_water_waterfall_positions[k].x && a->m_pos.z == s_mc_water_waterfall_positions[k].z) {
                        s_wpw_lv01_wf[s_wpw_lv01_nwf].uid = a->unique_id;
                        s_wpw_lv01_wf[s_wpw_lv01_nwf++].k = (u8)k;
                        break;
                    }
            }
        }
        if (!high)
            return; /* (no moat yet: the level's start) */
        if (s_wpw_lv01_n == 0) {
            s_wpw_lv01_st = 2; /* (down at its start: the flag was in our save) */
            return;
        }
        s_wpw_lv01_st = 1;
        WPW_VF(wF);
    }
    s_wpw_lv01_i++;
    high = 0;
    for (a = dActor_c::find_with_actor_id(PROFILE_MC_WATER, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_MC_WATER, a)) {
        daObjMcWater_c *w = (daObjMcWater_c *)a;
        if (a->should_be_killed || w->m_pos.y <= COOP_WPW_MOAT_LOW)
            continue;
        w->m_pos.y -= COOP_WPW_MOAT_STEP;
        if (w->m_pos.y <= COOP_WPW_MOAT_LOW)
            w->m_pos.y = COOP_WPW_MOAT_LOW;
        else
            high = 1;
        w->update_model_pos_and_rot_y();
        w->update_clsn_pos_and_rot();
        if (g_water_height > w->m_pos.y - FX32_CONST(100))
            g_water_height = w->m_pos.y - FX32_CONST(100);
        s_wpw_lv01_snd = (u32)Audio::play_long(s_wpw_lv01_snd, NCS_SEQARC_SCENE, NCS_SE_SCL_WATERLEVEL_UPDOWN, w->m_cam_space_pos, 0);
#if COOP_DEBUG
        g_coop_wpw_view.wp[0] = w->m_pos.y >> 12;
#endif
    }
    for (k = 0; k < s_wpw_lv01_nwf; k++) { /* the mist along, from its place to its low one as the water goes */
        const FxVec3 *f = &s_mc_water_waterfall_positions[s_wpw_lv01_wf[k].k], *t = &s_mc_water_lowered_waterfall_positions[s_wpw_lv01_wf[k].k];
        int i = high ? s_wpw_lv01_i : s_wpw_lv01_n;
        a = dActor_c::find_with_id(s_wpw_lv01_wf[k].uid);
        if (a == 0 || i > s_wpw_lv01_n)
            continue;
        a->m_pos.x = f->x + (t->x - f->x) / s_wpw_lv01_n * i;
        a->m_pos.y = f->y + (t->y - f->y) / s_wpw_lv01_n * i;
        a->m_pos.z = f->z + (t->z - f->z) / s_wpw_lv01_n * i;
        if (!high)
            a->m_pos = *t;
    }
#if COOP_DEBUG
    g_coop_wpw_view.wt[0] = COOP_WPW_MOAT_LOW >> 12;
    g_coop_wpw_view.sw[0] = s_wpw_lv01_nwf;
#endif
    if (high)
        return;
    s_wpw_lv01_st = 2; /* down: the grates the water held go, the map's moat */
    for (a = dActor_c::find_with_actor_id(COOP_WPW_PROFILE_MC_METALNET, 0); a != 0; a = dActor_c::find_with_actor_id(COOP_WPW_PROFILE_MC_METALNET, a))
        if (!a->should_be_killed && (a->create_param & 0xff) == 0xff) { /* (castle_metal_net.cpp's water one: not made with the flag) */
            a->mark_for_destruction();
#if COOP_DEBUG
            g_coop_wpw_view.sw[1]++;
#endif
        }
    dMap_c::update_level_specific();
    WPW_VF(eF);
}
CoopLvPkg coop_lv01_wpw = {COOP_LV_MAGIC, SUBLEVEL_MAIN_CASTLE, {0, 0, 0}, 0, coop_lv01_wpw_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv01 end

/* ---- 04 the castle's basement: the pillars (C0_SWITCH; the water drains by its save flag) ---- */
#pragma section coop_lv04 begin
static struct CoopWpwObj s_wpw_lv04_o[4];
static u8 s_wpw_lv04_n;
static u16 s_wpw_lv04_prof[1] = {PROFILE_C0_SWITCH};
static void coop_lv04_wpw_event(dActor_c *a, const CoopWorldEv *e) { /* a pillar pounded elsewhere */
    struct CoopWpwObj *o = coop_wpw_obj_in(s_wpw_lv04_o, s_wpw_lv04_n, coop_world_wid(a));
    daObjC0_Switch_c *c = (daObjC0_Switch_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPW_POUND || o == 0)
        return;
    WPW_ST(3);
    o->a = a;
    if (!c->m_pressed) {
        daPly_c *p = coop_world_player(e->from & 3);
        c->on_ground_pounded(p != 0 ? *(dActor_c *)p : *a);
        WPW_ST(14);
    }
    o->st = 1;
}
static CoopWorldClass s_wpw_lv04_cls = {PROFILE_C0_SWITCH, 0, 0, 0, 0, coop_lv04_wpw_event, 0};
static const CoopWorldClass *coop_lv04_wpw_cls(u16 profile) { return profile == PROFILE_C0_SWITCH ? &s_wpw_lv04_cls : 0; }
static void coop_lv04_wpw_frame(void) {
    int k, pi = 0;
    u32 nw = coop_wpw_find(s_wpw_lv04_o, &s_wpw_lv04_n, 4, s_wpw_lv04_prof, 1);
    u8 arr = s_wpw.arr;
#if COOP_DEBUG
    if ((g_coop_wpw_test & 0xff) == 2) { /* (lab: pillar n pounded by our player) */
        int n = (int)((g_coop_wpw_test >> 8) & 0xff);
        g_coop_wpw_test = 0;
        if (n < s_wpw_lv04_n && s_wpw_lv04_o[n].a != 0 && g_players[0] != 0)
            ((daObjC0_Switch_c *)s_wpw_lv04_o[n].a)->on_ground_pounded(*(dActor_c *)g_players[0]);
    }
    g_coop_wpw_view.flags = 0;
#endif
    for (k = 0; k < s_wpw_lv04_n; k++) {
        struct CoopWpwObj *o = &s_wpw_lv04_o[k];
        daObjC0_Switch_c *c = (daObjC0_Switch_c *)o->a;
        if ((nw >> k) & 1) {
            o->st = c->m_pressed != 0;
        } else if (c != 0 && !o->st && c->m_pressed) { /* pounded by our player */
            o->st = 1;
            coop_wpw_post(o->wid, COOP_WPW_POUND, 0, 0);
            WPW_ST(13);
        }
        if ((arr & COOP_WPW_A_MONO) && o->st) {
            coop_wpw_post1(o, COOP_WPW_POUND, 1);
            WPW_ST(13);
        }
#if COOP_DEBUG
        if (o->st && pi < 2)
            g_coop_wpw_view.flags |= (u8)(1u << pi);
        pi++;
#endif
    }
    (void)pi;
    coop_wpw_flush();
}
CoopLvPkg coop_lv04_wpw = {COOP_LV_MAGIC, SUBLEVEL_CASTLE_B1, {0, 0, 0}, coop_lv04_wpw_cls, coop_lv04_wpw_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv04 end

/* ---- 06 BoB: its purple switch (one, permanent: param 0xff00, bit 0) ---- */
#pragma section coop_lv06 begin
static const CoopWorldClass *coop_lv06_b4_ibl_cls(u16 profile); /* (B4: its two rolling iron balls, w_b4_lv.inc) */
#define WPW_L(x) coop_lv06_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 0
#define WPW_SW_EV 0 /* (1: its switch's events too, wpw10's copy, ~1.5 KB lean) */
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv06_wpw_frame(void) {
    coop_lv06_g7a_come(); /* (G7a: the iron balls at a member's arrival, w_g7a_lv.inc) */
    coop_lv06_wpw_bframe();
    coop_wpw_flush();
}
#if WPW_SW_EV
CoopLvPkg coop_lv06_wpw = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, coop_lv06_wpw_bcls, coop_lv06_wpw_frame, 0, coop_lv06_wpw_blevel_in, 0, 0, 0,
                           0, &s_lv06_g7a_tab}; /* (G7a: the iron balls born shared, w_g7a_lv.inc) */
#else
CoopLvPkg coop_lv06_wpw = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, coop_lv06_b4_ibl_cls, coop_lv06_wpw_frame, 0,
                           coop_lv06_wpw_blevel_in, 0, 0, 0, 0, &s_lv06_g7a_tab}; /* (G7a: the iron balls born shared,
                           w_g7a_lv.inc; B4: the two rolling ones' class) */
#endif
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#undef WPW_SW_EV
#pragma section coop_lv06 end

/* ---- 08 JRB: its purple switch ---- */
#pragma section coop_lv08 begin
#define WPW_L(x) coop_lv08_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv08_wpw_frame(void) {
    coop_lv08_wpw_bframe();
    coop_wpw_flush();
}
CoopLvPkg coop_lv08_wpw = {COOP_LV_MAGIC, SUBLEVEL_KAIZOKU_IRIE, {0, 0, 0}, coop_lv08_wpw_bcls, coop_lv08_wpw_frame, 0, coop_lv08_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv08 end

/* ---- 09 the sunken ship: its water (KS_MIZU), drained once its chests are open ---- */
#pragma section coop_lv09 begin
static struct CoopWpwObj s_wpw_lv09_o[2];
static u8 s_wpw_lv09_n;
static u16 s_wpw_lv09_prof[1] = {PROFILE_KS_MIZU};
static void coop_lv09_wpw_event(dActor_c *a, const CoopWorldEv *e) { /* the water draining elsewhere (arg 1: a state, at once) */
    struct CoopWpwObj *o = coop_wpw_obj_in(s_wpw_lv09_o, s_wpw_lv09_n, coop_world_wid(a));
    daObjKsWater_c *s = (daObjKsWater_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPW_DRAIN || o == 0)
        return;
    WPW_ST(3);
    if (!s->m_chests_open) {
        s->m_chests_open = 1;
        if (e->arg[1]) {
            s->m_pos.y = s->m_original_pos_y - FX32_CONST(2350);
            s->m_prev_pos.y = s->m_pos.y;
        }
        WPW_ST(14);
    }
    o->st = 1;
}
static CoopWorldClass s_wpw_lv09_cls = {PROFILE_KS_MIZU, 0, 0, 0, 0, coop_lv09_wpw_event, 0};
static const CoopWorldClass *coop_lv09_wpw_cls(u16 profile) { return profile == PROFILE_KS_MIZU ? &s_wpw_lv09_cls : 0; }
static void coop_lv09_wpw_frame(void) {
    int k;
    u32 nw = coop_wpw_find(s_wpw_lv09_o, &s_wpw_lv09_n, 2, s_wpw_lv09_prof, 1);
    u8 arr = s_wpw.arr;
#if COOP_DEBUG
    if ((g_coop_wpw_test & 0xff) == 5) { /* (lab: the ship's chests open, by our player) */
        g_coop_wpw_test = 0;
        if (s_wpw_lv09_n != 0 && s_wpw_lv09_o[0].a != 0)
            ((daObjKsWater_c *)s_wpw_lv09_o[0].a)->m_chests_open = 1;
    }
    g_coop_wpw_view.flags = 0;
#endif
    for (k = 0; k < s_wpw_lv09_n; k++) {
        struct CoopWpwObj *o = &s_wpw_lv09_o[k];
        daObjKsWater_c *s = (daObjKsWater_c *)o->a;
        if ((nw >> k) & 1) {
            o->st = s->m_chests_open != 0;
        } else if (s != 0 && !o->st && s->m_chests_open) {
            o->st = 1;
            coop_wpw_post(o->wid, COOP_WPW_DRAIN, 0, 0);
            WPW_ST(13);
        }
        if ((arr & COOP_WPW_A_MONO) && o->st) {
            coop_wpw_post1(o, COOP_WPW_DRAIN, 1);
            WPW_ST(13);
        }
#if COOP_DEBUG
        if (o->st)
            g_coop_wpw_view.flags |= 4;
#endif
    }
    coop_wpw_flush();
}
CoopLvPkg coop_lv09_wpw = {COOP_LV_MAGIC, SUBLEVEL_KAIZOKU_SHIP, {0, 0, 0}, coop_lv09_wpw_cls, coop_lv09_wpw_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv09 end

/* ---- 13 HMC: its purple switch (one, permanent: param 0xff08, bit 1, area 5) ---- */
#pragma section coop_lv13 begin
#define WPW_L(x) coop_lv13_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 0
#define WPW_SW_EV 0
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv13_wpw_frame(void) {
    coop_lv13_wpw_bframe();
    coop_wpw_flush();
    coop_lv13_g7a_frame(); /* (G7a: the star rock, w_g7a_lv.inc) */
}
static int coop_lv13_wpw_level_in(const CoopWorldEv *e) { return coop_lv13_g7a_level_in(e) || coop_lv13_wpw_blevel_in(e); }
CoopLvPkg coop_lv13_wpw = {COOP_LV_MAGIC, SUBLEVEL_CAVE, {0, 0, 0}, 0, coop_lv13_wpw_frame, 0, coop_lv13_wpw_level_in, 0, 0, 0,
                           coop_lv13_g7a_clk, /* (G7a: the rock launchers' gap) */
                           &s_lv13_rock_tab}; /* (B 28/12, the coordinator's: the Monty Moles' rocks, w_rock.inc) */
#undef WPW_L
#undef WPW_SW
#undef WPW_SW_EV
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv13 end

/* ---- 16 SSL: the pyramid's plates (DL_PYRAMID_DUMMY) and its top (DL_PYRAMID), Event bit 0xe ---- */
#pragma section coop_lv16 begin
#define WPW_L(x) coop_lv16_wpw_##x
#define WPW_SW 0
#define WPW_SW_N 1
#define WPW_SW_TIMED 0
#define WPW_MONO 1
#include "coop_world/w_wpw_lv.inc"
static struct CoopWpwObj s_wpw_lv16_o[6];
static u8 s_wpw_lv16_n;
static u16 s_wpw_lv16_prof[2] = {PROFILE_DL_PYRAMID_DUMMY, PROFILE_DL_PYRAMID}; /* (kind 1 a plate, 2 the top) */
static void coop_lv16_wpw_event(dActor_c *a, const CoopWorldEv *e) { /* a plate touched elsewhere */
    struct CoopWpwObj *o = coop_wpw_obj_in(s_wpw_lv16_o, s_wpw_lv16_n, coop_world_wid(a));
    daObjDlPyramidDummy_c *d = (daObjDlPyramidDummy_c *)a;
    if (e->type != COOP_WEV_CLASS || e->arg[0] != COOP_WPW_PLATE || o == 0 || o->kind != 1)
        return;
    WPW_ST(3);
    o->st = 1; /* (gone here too: not sent again) */
    if (d->m_cylinder.other_owner == 0) { /* (met here this frame: its own code counts it) */
        daObjDlPyramid_c *top = (daObjDlPyramid_c *)dActor_c::find_with_id(d->m_pyramid_top_id);
        if (top != 0)
            ++top->m_num_tags_triggered;
        d->mark_for_destruction();
        WPW_ST(14);
    }
}
static CoopWorldClass s_wpw_lv16_cls = {PROFILE_DL_PYRAMID_DUMMY, 0, 0, 0, 0, coop_lv16_wpw_event, 0};
static const CoopWorldClass *coop_lv16_wpw_cls(u16 profile) {
    return profile == PROFILE_DL_PYRAMID_DUMMY ? &s_wpw_lv16_cls : coop_lv16_g7a_cls(profile); /* (G7a: the tornado, w_g7a_lv.inc) */
}
static void coop_lv16_wpw_frame(void) {
    int k, pl = 0;
    u8 arr, now;
    int sunk;
    coop_lv16_wpw_bframe();
    arr = s_wpw.arr;
    now = coop_lv16_wpw_b.now;
    sunk = ((coop_lv16_wpw_b.eSeen & coop_lv16_wpw_b.eMono) >> COOP_WPW_MONO_BIT) & 1;
    coop_lv16_wpw_b.now = 0;
    coop_wpw_find(s_wpw_lv16_o, &s_wpw_lv16_n, 6, s_wpw_lv16_prof, 2);
#if COOP_DEBUG
    if ((g_coop_wpw_test & 0xff) == 4) { /* (lab: plate n touched by our player) */
        int n = (int)((g_coop_wpw_test >> 8) & 0xff), m = 0;
        g_coop_wpw_test = 0;
        for (k = 0; k < s_wpw_lv16_n; k++) {
            daObjDlPyramidDummy_c *d = (daObjDlPyramidDummy_c *)s_wpw_lv16_o[k].a;
            if (s_wpw_lv16_o[k].kind == 1 && d != 0 && m++ == n) {
                daObjDlPyramid_c *top = (daObjDlPyramid_c *)dActor_c::find_with_id(d->m_pyramid_top_id);
                if (top != 0)
                    ++top->m_num_tags_triggered;
                d->mark_for_destruction();
            }
        }
    }
    g_coop_wpw_view.flags = 0;
#endif
    for (k = 0; k < s_wpw_lv16_n; k++) {
        struct CoopWpwObj *o = &s_wpw_lv16_o[k];
        daObjDlPyramid_c *t = (daObjDlPyramid_c *)o->a;
        if (o->kind == 1) {
            if (o->seen == 2 && !o->st) { /* (touched by our player: gone at once) */
                o->st = 1;
                coop_wpw_post(o->wid, COOP_WPW_PLATE, 0, 0);
                WPW_ST(13);
            }
            if ((arr & COOP_WPW_A_MONO) && o->seen == 2) {
                coop_wpw_post1(o, COOP_WPW_PLATE, 1);
                WPW_ST(13);
            }
#if COOP_DEBUG
            if (o->seen == 2 && pl < 4)
                g_coop_wpw_view.flags |= (u8)(16u << pl);
            pl++;
#endif
            continue;
        }
#if COOP_DEBUG
        if (o->seen == 2)
            g_coop_wpw_view.flags |= 8;
#endif
        if (t == 0 || t->should_be_killed || t->m_state != 0)
            continue;
        if (now) { /* (its end just now elsewhere: as there) */
            t->finish_descent();
            o->st = 1;
        } else if (sunk) { /* (sunk elsewhere: its plates and itself gone, as at its end) */
            int j;
            for (j = 0; j < s_wpw_lv16_n; j++)
                if (s_wpw_lv16_o[j].kind == 1 && s_wpw_lv16_o[j].a != 0 && !s_wpw_lv16_o[j].a->should_be_killed) {
                    s_wpw_lv16_o[j].a->mark_for_destruction();
                    s_wpw_lv16_o[j].st = 1;
                }
            t->mark_for_destruction();
            o->st = 1;
            dMap_c::update_level_specific();
            WPW_ST(14);
        }
    }
    (void)pl;
    coop_wpw_flush();
}
CoopLvPkg coop_lv16_wpw = {COOP_LV_MAGIC, SUBLEVEL_DESERT_LAND, {0, 0, 0}, coop_lv16_wpw_cls, coop_lv16_wpw_frame, 0, coop_lv16_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv16 end

/* ---- 18 DDD: its purple switch (SUBLEVEL_WATER_LAND) ---- */
#pragma section coop_lv18 begin
#define WPW_L(x) coop_lv18_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv18_wpw_frame(void) {
    coop_lv18_wpw_bframe();
    coop_wpw_flush();
}
CoopLvPkg coop_lv18_wpw = {COOP_LV_MAGIC, SUBLEVEL_WATER_LAND, {0, 0, 0}, coop_lv18_wpw_bcls, coop_lv18_wpw_frame, 0, coop_lv18_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv18 end

/* ---- 21 WDW: the two waters (WC_MIZU), a crystal's height, the authority's ---- */
#pragma section coop_lv21 begin
#define WPW_L(x) coop_lv21_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 3
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static struct CoopWpwObj s_wpw_lv21_o[2];
static u8 s_wpw_lv21_n;
static struct CoopWpwWater s_wpw_lv21_w[2]; /* (by o->bit: the pool's, the town's) */
static u16 s_wpw_lv21_prof[1] = {PROFILE_WC_MIZU};
static void coop_lv21_wpw_wfull(const struct CoopWpwObj *o, u8 by, u8 n, int atOnce) {
    const daObjWc_Mizu_c *m = (const daObjWc_Mizu_c *)o->a;
    struct CoopWpwWater *w = &s_wpw_lv21_w[o->bit & 1];
    u8 d[7];
    if (m == 0)
        return;
    d[0] = w->ver;
    coop_w_put16(d + 1, (u32)(m->m_target_pos_y >> 12));
    coop_w_put16(d + 3, (u32)(m->m_pos.y >> 12));
    d[5] = (u8)((by < 4 ? by | 4 : 0) | (atOnce ? 0x80 : 0));
    d[6] = n;
    coop_wpw_post(o->wid, COOP_WPW_WFULL, d, 7);
    WPW_ST(5);
}
/* the authority's newest W_FULL for this water, taken if it is ours to take */
static void coop_lv21_wpw_wtake(struct CoopWpwObj *o) {
    struct CoopWpwWater *w = &s_wpw_lv21_w[o->bit & 1];
    daObjWc_Mizu_c *m = (daObjWc_Mizu_c *)o->a;
    u8 au, me = (u8)coop_world_me();
    if (m == 0 || !coop_world_auth_final() || coop_world_am_authority())
        return;
    au = coop_world_authority();
    if (au >= 4 || !w->got[au].ok)
        return;
    if (w->pend) { /* our ask waits: only its answer */
        if ((w->got[au].by & 7) != (me | 4) || w->got[au].n != w->pendN)
            return;
        w->pend = 0;
    } else if (w->verOk && (s8)(w->got[au].ver - w->ver) <= 0) {
        return;
    }
    m->m_target_pos_y = (s32)w->got[au].t << 12;
    if (!w->verOk || (w->got[au].by & 0x80)) { /* (at once: a newcomer's, an arrival's) */
        m->m_pos.y = (s32)w->got[au].p << 12;
        m->m_prev_pos.y = m->m_pos.y;
    }
    o->val = m->m_target_pos_y;
    WPW_VF(wF);
    w->ver = w->got[au].ver;
    w->verOk = 1;
    WPW_ST(6);
}
static void coop_lv21_wpw_wask(struct CoopWpwObj *o) { /* our ask (again) */
    struct CoopWpwWater *w = &s_wpw_lv21_w[o->bit & 1];
    u8 d[4];
    w->tries++;
    d[0] = w->ver;
    coop_w_put16(d + 1, (u32)(w->pendT >> 12));
    d[3] = w->pendN;
    coop_wpw_post(o->wid, COOP_WPW_WCHG, d, 4);
    WPW_ST(4);
}
/* our player's crystal changed it here */
static void coop_lv21_wpw_wlocal(struct CoopWpwObj *o, s32 t) {
    struct CoopWpwWater *w = &s_wpw_lv21_w[o->bit & 1];
    o->val = t;
    WPW_VF(wF);
    if (!s_wpw.on)
        return; /* (no session: ours; the authority's at the next one) */
    if (coop_wpw_am_auth()) {
        w->ver++;
        w->verOk = 1;
        coop_lv21_wpw_wfull(o, COOP_AID_NONE, 0, 0);
        return;
    }
    w->n++;
    w->pend = 1;
    w->pendN = w->n;
    w->pendF = 0;
    w->pendT = t;
    w->tries = 0;
    coop_lv21_wpw_wask(o);
}
static void coop_lv21_wpw_wwait(struct CoopWpwObj *o) { /* our ask, unanswered: again, or ours if we are the authority now */
    struct CoopWpwWater *w = &s_wpw_lv21_w[o->bit & 1];
    if (!w->pend || ++w->pendF < COOP_WPW_ASK)
        return;
    w->pendF = 0;
    if (coop_wpw_am_auth()) {
        w->pend = 0;
        if (o->a != 0 && ((daObjWc_Mizu_c *)o->a)->m_target_pos_y == w->pendT) {
            w->ver++;
            w->verOk = 1;
            coop_lv21_wpw_wfull(o, COOP_AID_NONE, 0, 0);
        }
        return;
    }
    if (w->tries >= 3) {
        w->pend = 0; /* (lost three times: the authority's newest, as the others) */
        return;
    }
    coop_lv21_wpw_wask(o);
}
static void coop_lv21_wpw_event(dActor_c *a, const CoopWorldEv *e) {
    struct CoopWpwObj *o = coop_wpw_obj_in(s_wpw_lv21_o, s_wpw_lv21_n, coop_world_wid(a));
    daObjWc_Mizu_c *m = (daObjWc_Mizu_c *)a;
    struct CoopWpwWater *w;
    u8 me = (u8)coop_world_me(), from = (u8)(e->from & 3);
    if (e->type != COOP_WEV_CLASS || o == 0)
        return;
    WPW_ST(3);
    w = &s_wpw_lv21_w[o->bit & 1];
    if (e->arg[0] == COOP_WPW_WFULL) {
        if (!w->got[from].ok || (s8)(e->arg[1] - w->got[from].ver) >= 0 || (e->arg[6] & 7) == (me | 4)) {
            w->got[from].ok = 1;
            w->got[from].ver = e->arg[1];
            w->got[from].t = (s16)coop_w_get16(e->arg + 2);
            w->got[from].p = (s16)coop_w_get16(e->arg + 4);
            w->got[from].by = e->arg[6];
            w->got[from].n = e->arg[7];
        }
        if (o->a == 0)
            o->a = a;
        coop_lv21_wpw_wtake(o);
    } else if (e->arg[0] == COOP_WPW_WCHG && coop_wpw_am_auth()) { /* (the authority: the first ask on its newest version holds) */
        s32 t = (s32)(s16)coop_w_get16(e->arg + 2) << 12;
        o->a = a;
        if (e->arg[1] == w->ver && m->m_target_pos_y != t) {
            m->m_target_pos_y = t;
            o->val = t;
            w->ver++;
            WPW_VF(wF);
        } else if (m->m_target_pos_y != t) {
            WPW_ST(7);
        }
        coop_lv21_wpw_wfull(o, from, e->arg[4], 0);
    }
}
static CoopWorldClass s_wpw_lv21_cls = {PROFILE_WC_MIZU, 0, 0, 0, 0, coop_lv21_wpw_event, 0};
static const CoopWorldClass *coop_lv21_wpw_cls(u16 profile) { return profile == PROFILE_WC_MIZU ? &s_wpw_lv21_cls : coop_lv21_wpw_bcls(profile); }
static void coop_lv21_wpw_frame(void) {
    int k;
    u8 arr = s_wpw.arr;
    u32 nw;
    coop_lv21_wpw_bframe();
    nw = coop_wpw_find(s_wpw_lv21_o, &s_wpw_lv21_n, 2, s_wpw_lv21_prof, 1);
    for (k = 0; k < s_wpw_lv21_n; k++) {
        struct CoopWpwObj *o = &s_wpw_lv21_o[k];
        daObjWc_Mizu_c *m = (daObjWc_Mizu_c *)o->a;
        struct CoopWpwWater *w;
        if ((nw >> k) & 1) {
            o->bit = m->m_use_spawn_pos_y & 1;
            o->val = m->m_target_pos_y;
        }
        w = &s_wpw_lv21_w[o->bit & 1];
        if (arr & COOP_WPW_A_BEGIN) { /* (a session begins: the authority's to take) */
            w->verOk = 0;
            w->pend = 0;
            MI_CpuClear8(w->got, sizeof(w->got));
        }
        if (m != 0) {
            if (m->m_target_pos_y != o->val)
                coop_lv21_wpw_wlocal(o, m->m_target_pos_y);
            coop_lv21_wpw_wwait(o);
        }
        if (coop_wpw_am_auth())
            w->verOk = 1;
        if (arr & COOP_WPW_A_BURST)
            coop_lv21_wpw_wfull(o, COOP_AID_NONE, 0, 1);
        coop_lv21_wpw_wtake(o);
#if COOP_DEBUG
        g_coop_wpw_view.ver[o->bit & 1] = w->ver;
        g_coop_wpw_view.pend[o->bit & 1] = w->pend;
        if (m != 0) {
            g_coop_wpw_view.wt[o->bit & 1] = m->m_target_pos_y >> 12;
            g_coop_wpw_view.wp[o->bit & 1] = m->m_pos.y >> 12;
        }
#endif
    }
    coop_wpw_flush();
}
CoopLvPkg coop_lv21_wpw = {COOP_LV_MAGIC, SUBLEVEL_WATER_CITY, {0, 0, 0}, coop_lv21_wpw_cls, coop_lv21_wpw_frame, 0, coop_lv21_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv21 end

/* ---- 24 THI, the huge island: its cover and water (TD_FUTA, TD_WATER), gone with Event bit 0xe ---- */
#pragma section coop_lv24 begin
#define WPW_L(x) coop_lv24_wpw_##x
#define WPW_SW 0
#define WPW_SW_N 1
#define WPW_SW_TIMED 0
#define WPW_MONO 1
#include "coop_world/w_wpw_lv.inc"
static struct CoopWpwObj s_wpw_lv24_o[4];
static u8 s_wpw_lv24_n;
static u16 s_wpw_lv24_prof[2] = {PROFILE_TD_FUTA, PROFILE_TD_WATER};
static void coop_lv24_wpw_frame(void) {
    int k;
    coop_lv24_g7a_frame(); /* (G7a: the fire piranha plants' star, w_g7a_lv.inc) */
    coop_lv24_wpw_bframe();
    coop_lv24_wpw_b.now = 0;
    coop_wpw_find(s_wpw_lv24_o, &s_wpw_lv24_n, 4, s_wpw_lv24_prof, 2);
    coop_wpw_flush();
    if (!(((coop_lv24_wpw_b.eSeen & coop_lv24_wpw_b.eMono) >> COOP_WPW_MONO_BIT) & 1))
        return;
    for (k = 0; k < s_wpw_lv24_n; k++) { /* (drained elsewhere: as their start does with the bit) */
        dActor_c *a = s_wpw_lv24_o[k].a;
        if (a != 0 && !a->should_be_killed) {
            a->mark_for_destruction();
            s_wpw_lv24_o[k].st = 1;
            WPW_ST(14);
        }
    }
}
static int coop_lv24_wpw_level_in(const CoopWorldEv *e) { return coop_lv24_g7a_level_in(e) || coop_lv24_wpw_blevel_in(e); }
CoopLvPkg coop_lv24_wpw = {COOP_LV_MAGIC, SUBLEVEL_TIBI_DEKA_D, {0, 0, 0}, coop_lv24_g7a_cls, coop_lv24_wpw_frame, 0, coop_lv24_wpw_level_in, 0,
                           coop_lv24_jugem_out, coop_lv24_jugem_in, 0, &s_lv24_g7a_tab}; /* (G7a: the plants' fireballs
                           born shared, w_g7a_lv.inc; their star's BORN; their phase, their class; its Lakitus' stream) */
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv24 end

/* ---- 25 THI, the tiny island: the cork (TT_FUTA), Event bit 0xe (TT_WATER drains by itself) ---- */
#pragma section coop_lv25 begin
#define WPW_L(x) coop_lv25_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 1
#define WPW_MONO 1
#include "coop_world/w_wpw_lv.inc"
static struct CoopWpwObj s_wpw_lv25_o[2];
static u8 s_wpw_lv25_n;
static u16 s_wpw_lv25_prof[1] = {COOP_WPW_PROFILE_TT_FUTA};
static void coop_lv25_wpw_frame(void) {
    int k;
    u8 now;
    int drained;
    coop_lv25_g7a_come(); /* (G7a: the iron balls at a member's arrival, w_g7a_lv.inc) */
    coop_lv25_wpw_bframe();
    now = coop_lv25_wpw_b.now;
    drained = ((coop_lv25_wpw_b.eSeen & coop_lv25_wpw_b.eMono) >> COOP_WPW_MONO_BIT) & 1;
    coop_lv25_wpw_b.now = 0;
    coop_wpw_find(s_wpw_lv25_o, &s_wpw_lv25_n, 2, s_wpw_lv25_prof, 1);
    coop_wpw_flush();
    for (k = 0; k < s_wpw_lv25_n; k++) {
        daObjTtFuta_c *c = (daObjTtFuta_c *)s_wpw_lv25_o[k].a;
        if (c == 0 || c->should_be_killed)
            continue;
#if COOP_DEBUG
        if ((g_coop_wpw_test & 0xff) == 3 && g_players[0] != 0) { /* (lab: the cork pounded by our player) */
            g_coop_wpw_test = 0;
            c->on_ground_pounded(*(dActor_c *)g_players[0]);
            continue;
        }
#endif
        if (now) { /* (pounded just now elsewhere: as there) */
            daPly_c *p = coop_world_player(now & 3);
            c->on_ground_pounded(p != 0 ? *(dActor_c *)p : *(dActor_c *)c);
            s_wpw_lv25_o[k].st = 1;
        } else if (drained) { /* (drained elsewhere: as its start does with the bit) */
            c->mark_for_destruction();
            s_wpw_lv25_o[k].st = 1;
            WPW_ST(14);
        }
    }
}
CoopLvPkg coop_lv25_wpw = {COOP_LV_MAGIC, SUBLEVEL_TIBI_DEKA_T, {0, 0, 0}, coop_lv25_wpw_bcls, coop_lv25_wpw_frame, 0, coop_lv25_wpw_blevel_in, 0, 0, 0,
                           0, &s_lv25_g7a_tab}; /* (G7a: the iron balls born shared, w_g7a_lv.inc) */
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv25 end

/* ---- 27 TTC: the authority's band taken (coop_wpw_band_in, once an arrival; WP-W owns the mechanisms' state then,
   coordinator 26/12 09:55): each mechanism in the band's phase. One still at its start (its local tick 0: it never ran
   here, G12's hold) gets what its start (init_resources) read of the band; G12's clock then replays it to its decider's
   tick. One that ran here ran in our old band: a pendulum, a bar or a cube goes back to its start in this one, its
   tick 0, for that replay; a belt, a hand or a rotating block asks its decider's whole state (G12's net, coop_wclk_copy:
   every band mechanism is under its 0x5a0 bytes). The same in every band: the random one's draws (a belt's way, a
   hand's step, a block's wait, a pendulum's pull, a bar's or a cube's timer) are all in their Behavior(), which G12's
   clock seeds by its tick (coop_native/clock.inc's coop_wclk_rng, w14/g12): a replay draws as its decider did ---- */
#ifdef coop_wclk_tick
#define COOP_WPW_TICK(a) coop_wclk_tick(a)         /* (G12's, 21 bits) */
#define COOP_WPW_TICK0(a) coop_wclk_tick_set(a, 0) /* (its CamBits kept) */
#else
#define COOP_WPW_TICK(a) ((u32)COOP_ACTOR_TICK(a))
#define COOP_WPW_TICK0(a) (COOP_ACTOR_TICK(a) = 0)
#endif
#pragma section coop_lv27 begin
static void coop_lv27_wpw_frame(void) {
    dActor_c *a;
    u8 band = g_level_entry_band;
    if (!s_wpw.band || band > 3)
        return;
    s_wpw.band = 0;
    WPW_ST(15);
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u16 pr = a->actor_id_value;
        int ran, k = pr == PROFILE_CT_MECHA03                               ? 1  /* the pendulums */
                   : pr == PROFILE_CT_MECHA04L || pr == PROFILE_CT_MECHA04S ? 2  /* the belts */
                   : pr == PROFILE_CT_MECHA05                               ? 3  /* the bars */
                   : pr == PROFILE_CT_MECHA08A || pr == PROFILE_CT_MECHA08B ? 4  /* the lifting cubes */
                   : pr == PROFILE_CT_MECHA10 || pr == COOP_WPW_PROFILE_CT_MECHA12L || pr == PROFILE_CT_MECHA12S ? 5 /* the hands */
                   : pr == PROFILE_CT_MECHA01 || pr == PROFILE_CT_MECHA02   ? 6  /* the rotating blocks */
                   : 0; /* (the others' start reads no band) */
        if (k == 0 || a->should_be_killed)
            continue;
        ran = COOP_WPW_TICK(a) != 0;
        if (k == 1) /* (3: stopped, no collision move) */
            ((daObjCtMecha03_c *)a)->m_mesh_collider.set_before_clsn_callback(band != 3 ? &dBgW::update_pos_with_transform : 0);
        if (ran && (k == 1 || k == 3 || k == 4)) { /* back to its start in this band, for the replay */
            /* (every member its behavior() writes, as its init_resources leaves it: G12's audit 10:16) */
            if (k == 1) {
                daObjCtMecha03_c *p = (daObjCtMecha03_c *)a;
                p->m_swing_dir = 1;
                p->m_swing_accel = s_ttc_pendulum_initial_accels[band];
                p->m_swing_angle = (s16)DEG(35.706);
                p->m_swing_speed = 0;
                p->m_sound_timer = 0;
                p->m_pause_timer = 0;
                p->m_angle.z = p->m_swing_angle;
            } else if (k == 3) {
                daObjCtMecha05_c *p = (daObjCtMecha05_c *)a;
                int seed = g_actor_rng.value;
                p->reset_to_home(); /* (its state, travel, speed, place, timer) */
                g_actor_rng.value = seed; /* (the random band's draw there: not ours to take) */
                p->m_state_timer = (u16)s_ttc_moving_bar_delays[band]; /* (its init's, in every band) */
                p->m_prev_travel = 0;
            } else {
                daObjCtMecha08_c *p = (daObjCtMecha08_c *)a;
                p->m_pos = p->m_home_pos;
                p->m_move_dir = 0;
                p->m_move_timer = s_ct_mecha08_lift_motions[band][0].move_timer;
                p->m_speed.y = s_ct_mecha08_lift_motions[band][0].vert_speed;
            }
            COOP_WPW_TICK0(a);
            continue;
        }
        /* what its start read of the band (one that ran: until its copy comes) */
        if (k == 1) {
            ((daObjCtMecha03_c *)a)->m_swing_accel = s_ttc_pendulum_initial_accels[band];
        } else if (k == 2) {
            daObjCtMecha04_c *p = (daObjCtMecha04_c *)a;
            p->m_target_belt_speed = s_ct_mecha04_belt_speeds[band];
            p->m_belt_speed = p->m_target_belt_speed;
            p->m_texture_transformer.speed = p->m_belt_speed;
        } else if (k == 3) {
            ((daObjCtMecha05_c *)a)->m_state_timer = (u16)s_ttc_moving_bar_delays[band];
        } else if (k == 4) {
            daObjCtMecha08_c *p = (daObjCtMecha08_c *)a;
            p->m_move_timer = s_ct_mecha08_lift_motions[band][p->m_move_dir & 1].move_timer;
            p->m_speed.y = s_ct_mecha08_lift_motions[band][p->m_move_dir & 1].vert_speed;
        } else if (k == 5) {
            daObjCtMecha10_c *p = (daObjCtMecha10_c *)a;
            p->m_step_timer = (u16)s_ct_mecha10_step_timers[p->m_rotation_state & 1][band];
        } else {
            daObjCtRotateBlock_c *p = (daObjCtRotateBlock_c *)a;
            if (p->m_state == 0)
                p->m_wait_timer = s_ttc_rotating_solid_initial_delays[band];
        }
        if (ran)
            coop_wclk_copy(a); /* (its decider's whole state) */
    }
}
CoopLvPkg coop_lv27_wpw = {COOP_LV_MAGIC, SUBLEVEL_CLOCK_TOWER, {0, 0, 0}, 0, coop_lv27_wpw_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv27 end

/* ---- 28 RR: its purple switch ---- */
#pragma section coop_lv28 begin
#define WPW_L(x) coop_lv28_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv28_wpw_frame(void) {
    coop_lv28_wpw_bframe();
    coop_wpw_flush();
}
CoopLvPkg coop_lv28_wpw = {COOP_LV_MAGIC, SUBLEVEL_RAINBOW_CRUISE, {0, 0, 0}, coop_lv28_wpw_bcls, coop_lv28_wpw_frame, 0, coop_lv28_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv28 end

/* ---- 31 the wing cap's course: its "?" switch (HATENA_SWITCH) pressed here too when its flag comes in (coop_flags.cpp
   ORs the others' file_flags into our save; retail reads the flag at the switch's start only): it goes down as at a
   press (its moving collider, then its own animation and sound, the press's particles here), with no talk (the
   presser's alone). Only our own player presses it here (its stood_on: question_switch.cpp's handle_clsn for our
   player or a crate, not a puppet: G6 called it for one on de49536, no more since 1f0beb9): the presser's console
   decides, its flag tells the others.
   Its talk (the save prompt) goes to our player too: retail gives it to closest_player(), here a puppet that stands
   nearer on the switch (two players on it at its press); we start it instead (the same start_talk, our player
   on the ground), its talk off till then. ---- */
#pragma section coop_lv31 begin
static u8 s_wpw_lv31_st;   /* 0 not seen yet, 1 up (its stood_on ours), 2 down */
static u8 s_wpw_lv31_talk; /* 1: its press's talk, our player's to start */
static void coop_lv31_wpw_stood(dBgW *c, dActor_c *owner, dActor_c *other) {
    daObjHatenaSwitch_c *s = (daObjHatenaSwitch_c *)owner;
    (void)c;
    if (other->actor_id_value == PROFILE_PLAYER ? other != (dActor_c *)g_players[0] : other->actor_id_value != PROFILE_BLOCK_S)
        return;
    if (other->m_pos.y > s->m_pos.y + FX32_CONST(100))
        s->m_pressed_this_frame = 1;
}
static void coop_lv31_wpw_frame(void) {
    daObjHatenaSwitch_c *s;
    daPly_c *p;
    dActor_c *a;
    a = dActor_c::find_with_actor_id(PROFILE_HATENA_SWITCH, 0);
    if (a == 0 || a->should_be_killed)
        return;
    s = (daObjHatenaSwitch_c *)a;
    if (s_wpw_lv31_st == 0) {
        s->m_static_mesh_collider.set_stood_on_callback(&coop_lv31_wpw_stood);
        s_wpw_lv31_st = 1;
    }
    if (s_wpw_lv31_st != 2 && (g_save_block.file.file_flags & FILE_FLAG_QUESTION_SWITCH_PRESSED)) {
        s_wpw_lv31_st = 2;
        WPW_VF(eF);
        if (s->m_active_mesh_collider == &s->m_static_mesh_collider) { /* (not pressed here, nor down at its start) */
            if (s->m_static_mesh_collider.is_enabled())
                s->m_static_mesh_collider.disable();
            s->m_active_mesh_collider = &s->m_moving_mesh_collider;
            ParticleFx::EffectSystem::new_simple(PTCL_HATENA_SWITCH_PRESS_A, s->m_pos.x, s->m_pos.y + FX32_CONST(100), s->m_pos.z);
            ParticleFx::EffectSystem::new_simple(PTCL_HATENA_SWITCH_PRESS_B, s->m_pos.x, s->m_pos.y + FX32_CONST(100), s->m_pos.z);
            ParticleFx::EffectSystem::new_simple(PTCL_HATENA_SWITCH_PRESS_C, s->m_pos.x, s->m_pos.y + FX32_CONST(100), s->m_pos.z);
            ParticleFx::EffectSystem::new_simple(PTCL_HATENA_SWITCH_PRESS_D, s->m_pos.x, s->m_pos.y, s->m_pos.z);
#if COOP_DEBUG
            g_coop_wpw_view.flags |= 1; /* (down by the flag: another's press) */
#endif
        }
    }
    if (s->m_talking != 0 && s->m_talking_player == 0) { /* (its press here, last frame: its talk not started) */
        s->m_talking = 0;
        s_wpw_lv31_talk = 1;
    }
    p = g_players[0];
    if (s_wpw_lv31_talk != 0 && p != 0 && p->m_is_airborne == 0 && p->start_talk(*s, true) != 0) {
        s->m_talking = 1;
        s->m_talking_player = p;
        s_wpw_lv31_talk = 0;
    }
#if COOP_DEBUG
    g_coop_wpw_view.sw[0] = s_wpw_lv31_st;
    g_coop_wpw_view.sw[1] = s->m_active_mesh_collider == &s->m_moving_mesh_collider;
    g_coop_wpw_view.sw[2] = (u8)(s->m_anm_model.curr_frame >> 12);
    g_coop_wpw_view.sw[3] = (u8)(s_wpw_lv31_talk | (s->m_talking_player == 0 ? 0 : s->m_talking_player == p ? 2 : 4));
#endif
}
CoopLvPkg coop_lv31_wpw = {COOP_LV_MAGIC, SUBLEVEL_HABATAKE, {0, 0, 0}, 0, coop_lv31_wpw_frame, 0, 0, 0, 0, 0};
#pragma section coop_lv31 end

/* ---- 35 Bowser in the Dark World: its purple switches ---- */
#pragma section coop_lv35 begin
#define WPW_L(x) coop_lv35_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 2
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv35_wpw_frame(void) {
    coop_lv35_wpw_bframe();
    coop_wpw_flush();
}
CoopLvPkg coop_lv35_wpw = {COOP_LV_MAGIC, SUBLEVEL_KOOPA1_MAP, {0, 0, 0}, coop_lv35_wpw_bcls, coop_lv35_wpw_frame, 0, coop_lv35_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv35 end

/* ---- 39 Bowser in the Sky: its purple switch ---- */
#pragma section coop_lv39 begin
#define WPW_L(x) coop_lv39_wpw_##x
#define WPW_SW 1
#define WPW_SW_N 1
#define WPW_SW_TIMED 1
#define WPW_MONO 0
#include "coop_world/w_wpw_lv.inc"
static void coop_lv39_wpw_frame(void) {
    coop_lv39_wpw_bframe();
    coop_wpw_flush();
}
CoopLvPkg coop_lv39_wpw = {COOP_LV_MAGIC, SUBLEVEL_KOOPA3_MAP, {0, 0, 0}, coop_lv39_wpw_bcls, coop_lv39_wpw_frame, 0, coop_lv39_wpw_blevel_in, 0, 0, 0};
#undef WPW_L
#undef WPW_SW
#undef WPW_MONO
#undef WPW_SW_N
#undef WPW_SW_TIMED
#pragma section coop_lv39 end

