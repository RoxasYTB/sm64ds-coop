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
   - TTC's band: G1 carries it; coop_wpw_band_out gives ours,
     coop_wpw_band_in sets the mechanisms again as their start would.
   Our events: the level's bits are COOP_WEV_LEVEL (keys 0x10-0x1f, played
   with no object: coop_world_level_in), the rest COOP_WEV_CLASS (arg[0]
   COOP_WPW_*) about the object, alive on the receiver. Each frame, after
   coop_world_frame (coop_world_pkg_frame). */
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

extern u8 g_level_entry_band;
/* TTC's band tables (their mechanisms' starts) */
extern short s_ttc_pendulum_initial_accels[];
extern short s_ttc_moving_bar_delays[];
extern u8 s_ttc_rotating_solid_initial_delays[];
extern const int s_ct_mecha04_belt_speeds[4];
extern const s16 s_ct_mecha10_step_timers[2][4];
struct CoopWpwLift { s32 vert_speed; u16 move_timer; }; /* (clockwork_moving_cube.cpp's LiftMotion) */
extern const CoopWpwLift s_ct_mecha08_lift_motions[4][2];

#define COOP_WPW_PROFILE_TT_FUTA 104 /* (not in profile_ids.h: between HM_BASKET and TT_WATER) */
#define COOP_WPW_PROFILE_CT_MECHA12L 121
#define COOP_WPW_N 24     /* objects of ours a level (WDW: 12) */
#define COOP_WPW_OUT 10   /* our events waiting to go out (one a frame) */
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
enum { /* what each object of ours is */
    COOP_WPK_WATER = 1, COOP_WPK_SWITCH, COOP_WPK_PILLAR, COOP_WPK_CORK, COOP_WPK_PLATE,
    COOP_WPK_TOP, COOP_WPK_SHIP, COOP_WPK_STILL /* (THI's huge island's cover and water: gone with the bit) */
};
struct CoopWpwObj {
    dActor_c *a;  /* this frame's (0: not here now) */
    u16 wid;
    u8 kind;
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
    u8 magic, on, auth, n;   /* 'w', a session, the authority seen, objects of ours */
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
                          13 one-way states out 14 one-way played 15 band set again */
CoopWpwView g_coop_wpw_view;
}
#define WST(i) (g_coop_wpw_st[i]++)
#define WVF(f) (g_coop_wpw_view.f = (u16)s_w.s.F)
#else
#define WST(i) ((void)0)
#define WVF(f) ((void)0)
#endif

static struct {
    s8 level;
    u8 lvlOk, on, mem, auth, burstMem, monoMem, any;
    u16 F;
    u8 n, outH, outN, eAdopt;
    u16 eMask, eMono, eSeen;       /* the level's switch bits, its one-way bits, the bits as last seen */
    u16 eGot[4];                   /* each member's newest E_FULL bits */
    u8 eGotOk;
    u8 pad[3];
    struct CoopWpwObj o[COOP_WPW_N];
    struct CoopWpwWater w[2];
    CoopWorldEv out[COOP_WPW_OUT];
} s_wp;

static int coop_wpw_known(void) { return s_w.on && s_w.authMask != 0xff; } /* (the authority picked with every member's frames known) */
static int coop_wpw_am_auth(void) { return coop_wpw_known() && coop_world_am_authority(); }
static struct CoopWpwObj *coop_wpw_obj(CoopWid w) {
    int k;
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].wid == w)
            return &s_wp.o[k];
    return 0;
}
static int coop_wpw_kind(const dActor_c *a) {
    switch (a->actor_id_value) {
    case PROFILE_WC_MIZU: return COOP_WPK_WATER;
    case PROFILE_HANSWITCH: return COOP_WPK_SWITCH;
    case PROFILE_C0_SWITCH: return COOP_WPK_PILLAR;
    case COOP_WPW_PROFILE_TT_FUTA: return COOP_WPK_CORK;
    case PROFILE_DL_PYRAMID_DUMMY: return COOP_WPK_PLATE;
    case PROFILE_DL_PYRAMID: return COOP_WPK_TOP;
    case PROFILE_KS_MIZU: return COOP_WPK_SHIP;
    case PROFILE_TD_FUTA: case PROFILE_TD_WATER:
        return COOP_WPK_STILL;
    }
    return 0;
}
static u16 coop_wpw_bits(void) {
    u16 v = 0, m = s_wp.eMask | s_wp.eMono;
    int b;
    for (b = 0; b < 16; b++)
        if (((m >> b) & 1) && Event::get_bit((u32)b) != 0)
            v |= (u16)(1u << b);
    return v;
}

/* (coop_world_pkg_evbits, HOOKS.md wpw-meet) the bits our events set and clear: the level's switch bits and its
   one-way bit, left by a meeting's union of the members' blobs (coop_meet_sync) */
static u32 coop_wpw_evbits(void) {
    return s_wp.level == g_current_sublevel ? (u32)(s_wp.eMask | s_wp.eMono) : 0;
}

/* ---- our events out: one a frame, while the core's queue has room ---- */
static void coop_wpw_post(CoopWid wid, u8 code, const u8 *p, int n) {
    CoopWorldEv *e;
    int k;
    if (!s_wp.on || (code >= 0x20 && wid == COOP_WID_NONE))
        return;
    if (s_wp.outN == COOP_WPW_OUT) {
        WST(2);
        return;
    }
    e = &s_wp.out[(s_wp.outH + s_wp.outN++) % COOP_WPW_OUT];
    e->type = code < 0x20 ? COOP_WEV_LEVEL : COOP_WEV_CLASS;
    e->from = 0;
    e->wid = code < 0x20 ? COOP_WID_NONE : wid;
    e->arg[0] = code;
    for (k = 0; k < 7; k++)
        e->arg[1 + k] = k < n ? p[k] : 0;
    WST(0);
}
static void coop_wpw_flush(void) {
    if (s_wp.outN == 0)
        return;
    if (!s_wp.on) {
        s_wp.outN = 0;
        return;
    }
    if (s_w.qn >= COOP_WPW_QMAX)
        return;
    if (coop_world_send(&s_wp.out[s_wp.outH]))
        WST(1);
    s_wp.outH = (u8)((s_wp.outH + 1) % COOP_WPW_OUT);
    s_wp.outN--;
}

/* ---- the waters ---- */
static void coop_wpw_wfull(const struct CoopWpwObj *o, u8 by, u8 n, int atOnce) {
    const daObjWc_Mizu_c *m = (const daObjWc_Mizu_c *)o->a;
    struct CoopWpwWater *w = &s_wp.w[o->bit & 1];
    u8 d[7];
    if (m == 0)
        return;
    d[0] = w->ver;
    coop_w_put16(d + 1, (u32)(m->m_target_pos_y >> 12));
    coop_w_put16(d + 3, (u32)(m->m_pos.y >> 12));
    d[5] = (u8)((by < 4 ? by | 4 : 0) | (atOnce ? 0x80 : 0));
    d[6] = n;
    coop_wpw_post(o->wid, COOP_WPW_WFULL, d, 7);
    WST(5);
}
static void coop_wpw_wset(struct CoopWpwObj *o, s32 t, s32 p, int atOnce) {
    daObjWc_Mizu_c *m = (daObjWc_Mizu_c *)o->a;
    if (m == 0)
        return;
    m->m_target_pos_y = t;
    if (atOnce) {
        m->m_pos.y = p;
        m->m_prev_pos.y = p;
    }
    o->val = t;
    WVF(wF);
}
/* the authority's newest W_FULL for this water, taken if it is ours to take */
static void coop_wpw_wtake(struct CoopWpwObj *o) {
    struct CoopWpwWater *w = &s_wp.w[o->bit & 1];
    u8 au, me = (u8)coop_world_me();
    if (o->a == 0 || !coop_wpw_known() || coop_world_am_authority())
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
    coop_wpw_wset(o, (s32)w->got[au].t << 12, (s32)w->got[au].p << 12, !w->verOk || (w->got[au].by & 0x80));
    w->ver = w->got[au].ver;
    w->verOk = 1;
    WST(6);
}
/* our player's crystal changed it here */
static void coop_wpw_wlocal(struct CoopWpwObj *o, s32 t) {
    struct CoopWpwWater *w = &s_wp.w[o->bit & 1];
    o->val = t;
    WVF(wF);
    if (!s_wp.on)
        return; /* (no session: ours; the authority's at the next one) */
    if (coop_wpw_am_auth()) {
        w->ver++;
        w->verOk = 1;
        coop_wpw_wfull(o, COOP_AID_NONE, 0, 0);
        return;
    }
    {
        u8 d[4];
        w->n++;
        w->pend = 1;
        w->pendN = w->n;
        w->pendF = 0;
        w->pendT = t;
        w->tries = 1;
        d[0] = w->ver;
        coop_w_put16(d + 1, (u32)(t >> 12));
        d[3] = w->n;
        coop_wpw_post(o->wid, COOP_WPW_WCHG, d, 4);
        WST(4);
    }
}
static void coop_wpw_wwait(struct CoopWpwObj *o) { /* our ask, unanswered: again, or ours if we are the authority now */
    struct CoopWpwWater *w = &s_wp.w[o->bit & 1];
    if (!w->pend || ++w->pendF < COOP_WPW_ASK)
        return;
    w->pendF = 0;
    if (coop_wpw_am_auth()) {
        w->pend = 0;
        if (o->a != 0 && ((daObjWc_Mizu_c *)o->a)->m_target_pos_y == w->pendT) {
            w->ver++;
            w->verOk = 1;
            coop_wpw_wfull(o, COOP_AID_NONE, 0, 0);
        }
        return;
    }
    if (w->tries >= 3) {
        w->pend = 0; /* (lost three times: the authority's newest, as the others) */
        return;
    }
    {
        u8 d[4];
        w->tries++;
        d[0] = w->ver;
        coop_w_put16(d + 1, (u32)(w->pendT >> 12));
        d[3] = w->pendN;
        coop_wpw_post(o->wid, COOP_WPW_WCHG, d, 4);
        WST(4);
    }
}

/* ---- the switches and the level's bits ---- */
static struct CoopWpwObj *coop_wpw_switch_of(int bit) {
    int k;
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].kind == COOP_WPK_SWITCH && s_wp.o[k].bit == bit)
            return &s_wp.o[k];
    return 0;
}
static void coop_wpw_bits_set(u16 set, u16 clr) {
    int b;
    for (b = 0; b < 16; b++) {
        if ((set >> b) & 1)
            Event::set_bit((u32)b);
        else if ((clr >> b) & 1)
            Event::clear_bit((u32)b);
    }
    s_wp.eSeen = (u16)((s_wp.eSeen | set) & ~clr);
    WVF(eF);
}
static void coop_wpw_echg(u16 set, u16 clr, int now) {
    u8 d[5];
    coop_w_put16(d, set);
    coop_w_put16(d + 2, clr);
    d[4] = (u8)(now != 0);
    coop_wpw_post(COOP_WID_NONE, COOP_WPW_ECHG, d, 5);
    WST(8);
}
static void coop_wpw_sw_send(const struct CoopWpwObj *o, int asState) {
    const daObjSwitch_c *s = (const daObjSwitch_c *)o->a;
    u8 d[4];
    if (s == 0)
        return;
    d[0] = (u8)s->m_state;
    coop_w_put16(d + 1, s->m_timer);
    d[3] = (u8)(asState != 0);
    coop_wpw_post(o->wid, COOP_WPW_SW, d, 4);
    WST(10);
}

/* ---- what follows the one-way bit here (an arrival's, or a console's that came first) ---- */
static void coop_wpw_follow(void) {
    int k;
    if (!((s_wp.eSeen >> COOP_WPW_MONO_BIT) & 1) || !(s_wp.eMono & (1u << COOP_WPW_MONO_BIT)))
        return;
    for (k = 0; k < s_wp.n; k++) {
        struct CoopWpwObj *o = &s_wp.o[k];
        dActor_c *a = o->a;
        if (a == 0 || a->should_be_killed)
            continue;
        if (o->kind == COOP_WPK_CORK || a->actor_id_value == PROFILE_TD_FUTA || a->actor_id_value == PROFILE_TD_WATER) {
            a->mark_for_destruction(); /* (as their start does with the bit: TT_WATER drains by itself) */
            o->st = 1;
            WST(14);
        } else if (o->kind == COOP_WPK_TOP && ((daObjDlPyramid_c *)a)->m_state == 0) {
            int j;
            for (j = 0; j < s_wp.n; j++) /* (sunk elsewhere: its plates and itself gone, as at its end) */
                if (s_wp.o[j].kind == COOP_WPK_PLATE && s_wp.o[j].a != 0 && !s_wp.o[j].a->should_be_killed) {
                    s_wp.o[j].a->mark_for_destruction();
                    s_wp.o[j].st = 1;
                }
            a->mark_for_destruction();
            o->st = 1;
            dMap_c::update_level_specific();
            WST(14);
        }
    }
}

/* ---- a member's arrival ---- */
static void coop_wpw_burst(void) { /* the authority's: its waters at once, its switch bits, its ticking switches */
    int k;
    u16 m = (u16)(s_wp.eMask & ~s_wp.eMono);
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].kind == COOP_WPK_WATER && s_wp.o[k].a != 0)
            coop_wpw_wfull(&s_wp.o[k], COOP_AID_NONE, 0, 1);
    if (m != 0) {
        u8 d[4];
        coop_w_put16(d, s_wp.eSeen & m);
        coop_w_put16(d + 2, m);
        coop_wpw_post(COOP_WID_NONE, COOP_WPW_EFULL, d, 4);
    }
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].kind == COOP_WPK_SWITCH && s_wp.o[k].a != 0 && ((daObjSwitch_c *)s_wp.o[k].a)->m_state != COOP_WPW_SW_IDLE)
            coop_wpw_sw_send(&s_wp.o[k], 1);
    WST(12);
}
static void coop_wpw_mono(void) { /* every member's: what only goes one way */
    int k;
    u8 d[1];
    u16 v = (u16)(s_wp.eSeen & s_wp.eMono);
    if (v != 0)
        coop_wpw_echg(v, 0, 0);
    d[0] = 1;
    for (k = 0; k < s_wp.n; k++) {
        const struct CoopWpwObj *o = &s_wp.o[k];
        if (o->kind == COOP_WPK_PILLAR && o->st)
            coop_wpw_post(o->wid, COOP_WPW_POUND, d, 1);
        else if (o->kind == COOP_WPK_PLATE && o->seen == 2)
            coop_wpw_post(o->wid, COOP_WPW_PLATE, d, 1);
        else if (o->kind == COOP_WPK_SHIP && o->st)
            coop_wpw_post(o->wid, COOP_WPW_DRAIN, d, 1);
        else
            continue;
        WST(13);
    }
}

/* ---- each frame ---- */
static void coop_wpw_level(s8 lv) {
    MI_CpuClear8(&s_wp, sizeof(s_wp));
    s_wp.level = lv;
    s_wp.lvlOk = 1;
    if (lv == SUBLEVEL_TIBI_DEKA_D || lv == SUBLEVEL_TIBI_DEKA_T || lv == SUBLEVEL_DESERT_LAND)
        s_wp.eMono = (u16)(1u << COOP_WPW_MONO_BIT);
    s_wp.eSeen = coop_wpw_bits();
}
/* our objects this frame (all in one walk of the actors) */
static void coop_wpw_scan(void) {
    dActor_c *a;
    int k;
    for (k = 0; k < s_wp.n; k++)
        s_wp.o[k].a = 0; /* (none kept from a frame to the next) */
    if (s_wp.F > 90 && !s_wp.any && (s_wp.F & 31) != 0)
        return; /* (a level with nothing of ours: looked at now and then) */
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        int kind;
        CoopWid w;
        struct CoopWpwObj *o;
        if (a->should_be_killed)
            continue;
        kind = coop_wpw_kind(a);
        if (kind == 0)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE)
            continue;
        o = coop_wpw_obj(w);
        if (o == 0) {
            if (s_wp.n == COOP_WPW_N)
                continue;
            o = &s_wp.o[s_wp.n++];
            o->wid = w;
            o->kind = (u8)kind;
            o->by = COOP_AID_NONE;
            if (kind == COOP_WPK_WATER) {
                o->bit = ((daObjWc_Mizu_c *)a)->m_use_spawn_pos_y & 1;
                o->val = ((daObjWc_Mizu_c *)a)->m_target_pos_y;
            } else if (kind == COOP_WPK_SWITCH) {
                o->bit = ((daObjSwitch_c *)a)->m_event_bit & 15;
                o->st = (u8)((daObjSwitch_c *)a)->m_state;
                s_wp.eMask |= (u16)(1u << o->bit);
                if (Event::get_bit(o->bit) != 0) /* (its bit as it is now: not a change) */
                    s_wp.eSeen |= (u16)(1u << o->bit);
                else
                    s_wp.eSeen &= (u16)~(1u << o->bit);
            } else if (kind == COOP_WPK_PILLAR) {
                o->st = ((daObjC0_Switch_c *)a)->m_pressed != 0;
            } else if (kind == COOP_WPK_SHIP) {
                o->st = ((daObjKsWater_c *)a)->m_chests_open != 0;
            }
            s_wp.any = 1;
        }
        o->a = a;
        o->seen = 1;
    }
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].a == 0 && s_wp.o[k].seen)
            s_wp.o[k].seen = 2;
}
static void coop_wpw_session(void) {
    int on = coop_world_on();
    u8 me = (u8)coop_world_me();
    u8 mem = on ? (u8)coop_world_members() : 0, others = (u8)(mem & ~(1u << me));
    if (on && !s_wp.on) { /* a session begins: the authority's state to take, ours to give */
        s_wp.eAdopt = 0;
        s_wp.eGotOk = 0;
        s_wp.w[0].verOk = s_wp.w[1].verOk = 0;
        s_wp.w[0].pend = s_wp.w[1].pend = 0;
        MI_CpuClear8(s_wp.w[0].got, sizeof(s_wp.w[0].got));
        MI_CpuClear8(s_wp.w[1].got, sizeof(s_wp.w[1].got));
        s_wp.burstMem = s_wp.monoMem = 0;
        s_wp.auth = COOP_AID_NONE;
    }
    s_wp.on = (u8)on;
    s_wp.mem = mem;
    if (!on)
        return;
    if (others & ~s_wp.monoMem)
        coop_wpw_mono(); /* (a member new to us: our one-way state) */
    s_wp.monoMem = others;
    if (coop_wpw_known()) {
        u8 au = coop_world_authority();
        if (au == me && ((others & ~s_wp.burstMem) || s_wp.auth != me))
            coop_wpw_burst(); /* (a member new, or the authority now ours) */
        if (au == me) {
            s_wp.w[0].verOk = s_wp.w[1].verOk = 1;
            s_wp.eAdopt = 1;
        }
        s_wp.burstMem = au == me ? others : 0;
        s_wp.auth = au;
    }
}
/* what changed here since the last frame (not by an event of ours): out */
static void coop_wpw_watch(void) {
    int k;
    u8 me = (u8)coop_world_me();
    u16 cur, diff, set = 0, clr = 0;
    for (k = 0; k < s_wp.n; k++) {
        struct CoopWpwObj *o = &s_wp.o[k];
        dActor_c *a = o->a;
        if (o->kind == COOP_WPK_PLATE) {
            if (o->seen == 2 && !o->st) { /* (touched by our player: gone at once) */
                o->st = 1;
                coop_wpw_post(o->wid, COOP_WPW_PLATE, 0, 0);
                WST(13);
            }
            continue;
        }
        if (a == 0)
            continue;
        switch (o->kind) {
        case COOP_WPK_WATER: {
            s32 t = ((daObjWc_Mizu_c *)a)->m_target_pos_y;
            if (t != o->val)
                coop_wpw_wlocal(o, t);
            coop_wpw_wwait(o);
            break;
        }
        case COOP_WPK_SWITCH: {
            u8 s = (u8)((daObjSwitch_c *)a)->m_state;
            o->act = (u8)(o->st != COOP_WPW_SW_IDLE || s != COOP_WPW_SW_IDLE);
            if (o->st == COOP_WPW_SW_IDLE && s != COOP_WPW_SW_IDLE) { /* pressed by our player */
                o->by = COOP_AID_NONE;
                o->st = s;
                coop_wpw_sw_send(o, 0);
            }
            o->st = s;
            break;
        }
        case COOP_WPK_PILLAR:
            if (!o->st && ((daObjC0_Switch_c *)a)->m_pressed) {
                o->st = 1;
                coop_wpw_post(o->wid, COOP_WPW_POUND, 0, 0);
                WST(13);
            }
            break;
        case COOP_WPK_SHIP:
            if (!o->st && ((daObjKsWater_c *)a)->m_chests_open) {
                o->st = 1;
                coop_wpw_post(o->wid, COOP_WPW_DRAIN, 0, 0);
                WST(13);
            }
            break;
        }
    }
    cur = coop_wpw_bits();
    diff = (u16)(cur ^ s_wp.eSeen);
    if (diff != 0) {
        int b;
        for (b = 0; b < 16; b++) {
            const struct CoopWpwObj *sw;
            if (!((diff >> b) & 1))
                continue;
            if ((s_wp.eMono >> b) & 1) {
                if ((cur >> b) & 1)
                    set |= (u16)(1u << b); /* (one way: only its setting goes) */
                continue;
            }
            sw = coop_wpw_switch_of(b);
            if (sw != 0 && sw->a != 0 && !sw->act) { /* (not its switch's doing: a meeting's union of the */
                if ((s_wp.eSeen >> b) & 1)            /*  bits, coop_meet_sync, from a blob taken earlier) */
                    Event::set_bit((u32)b);
                else
                    Event::clear_bit((u32)b);
                cur ^= (u16)(1u << b);
                continue;
            }
            if (sw != 0 && sw->by < 4 && sw->by != me)
                continue; /* (a copy of another's press: its presser sends) */
            if ((cur >> b) & 1)
                set |= (u16)(1u << b);
            else
                clr |= (u16)(1u << b);
        }
        if (cur != s_wp.eSeen)
            WVF(eF);
        s_wp.eSeen = cur;
        if (s_wp.on && (set | clr))
            coop_wpw_echg(set, clr, 1);
    }
}
/* the authority's stored state, once it is known */
static void coop_wpw_take(void) {
    int k;
    u8 au;
    for (k = 0; k < s_wp.n; k++)
        if (s_wp.o[k].kind == COOP_WPK_WATER)
            coop_wpw_wtake(&s_wp.o[k]);
    if (s_wp.eAdopt || !coop_wpw_known() || coop_world_am_authority())
        return;
    au = coop_world_authority();
    if (au < 4 && ((s_wp.eGotOk >> au) & 1)) {
        u16 m = (u16)(s_wp.eMask & ~s_wp.eMono), v = (u16)(s_wp.eGot[au] & m);
        coop_wpw_bits_set(v, (u16)(m & ~v));
        s_wp.eAdopt = 1;
        WST(9);
    }
}
#if COOP_DEBUG
static void coop_wpw_view(void) {
    CoopWpwView *v = &g_coop_wpw_view;
    int k, sn = 0;
    v->magic = 'w';
    v->on = s_wp.on;
    v->auth = s_wp.on ? coop_world_authority() : COOP_AID_NONE;
    v->n = s_wp.n;
    v->level = s_wp.level;
    v->bits = s_wp.eSeen;
    v->mask = (u16)(s_wp.eMask | s_wp.eMono);
    v->flags = 0;
    v->F = s_wp.F;
    v->band = g_level_entry_band;
    for (k = 0; k < 2; k++) {
        v->ver[k] = s_wp.w[k].ver;
        v->pend[k] = s_wp.w[k].pend;
    }
    {
        int pl = 0, pi = 0;
        for (k = 0; k < s_wp.n; k++) {
            const struct CoopWpwObj *o = &s_wp.o[k];
            if (o->kind == COOP_WPK_WATER && o->a != 0) {
                v->wt[o->bit & 1] = ((daObjWc_Mizu_c *)o->a)->m_target_pos_y >> 12;
                v->wp[o->bit & 1] = o->a->m_pos.y >> 12;
            } else if (o->kind == COOP_WPK_SWITCH && sn < 4) {
                v->sw[sn++] = o->st;
            } else if (o->kind == COOP_WPK_PILLAR) {
                if (o->st && pi < 2)
                    v->flags |= (u8)(1u << pi);
                pi++;
            } else if (o->kind == COOP_WPK_SHIP && o->st) {
                v->flags |= 4;
            } else if (o->kind == COOP_WPK_TOP && o->seen == 2) {
                v->flags |= 8;
            } else if (o->kind == COOP_WPK_PLATE) {
                if (o->seen == 2 && pl < 4)
                    v->flags |= (u8)(16u << pl);
                pl++;
            }
        }
    }
}
#else
#define coop_wpw_view() ((void)0)
#endif
#if COOP_DEBUG
/* (lab) what our player would do to an object of ours the bot cannot reach, poked by the lab (cmd 6):
   code | n << 8: 1 the switch of Event bit n pressed, 2 pillar n pounded, 3 the cork pounded,
   4 plate n touched, 5 the ship's chests open, 6 band n taken (as G12's clock would hand it).
   Done here as the player's own doing would, then 0. */
extern "C" { u32 g_coop_wpw_test; }
static void coop_wpw_test(void) {
    u32 t = g_coop_wpw_test;
    int k, n = (int)((t >> 8) & 0xff), m = 0;
    daPly_c *me = g_players[0];
    if (t == 0)
        return;
    g_coop_wpw_test = 0;
    if ((t & 0xff) == 6) {
        coop_wpw_band_in((u8)n);
        return;
    }
    if (me == 0)
        return;
    for (k = 0; k < s_wp.n; k++) {
        struct CoopWpwObj *o = &s_wp.o[k];
        dActor_c *a = o->a;
        if (a == 0 || a->should_be_killed)
            continue;
        if ((t & 0xff) == 1 && o->kind == COOP_WPK_SWITCH && o->bit == n) {
            if (((daObjSwitch_c *)a)->m_state == COOP_WPW_SW_IDLE)
                ((daObjSwitch_c *)a)->set_state(COOP_WPW_SW_PRESSED);
        } else if ((t & 0xff) == 2 && o->kind == COOP_WPK_PILLAR) {
            if (m++ == n)
                ((daObjC0_Switch_c *)a)->on_ground_pounded(*(dActor_c *)me);
        } else if ((t & 0xff) == 3 && o->kind == COOP_WPK_CORK) {
            ((daObjTtFuta_c *)a)->on_ground_pounded(*(dActor_c *)me);
        } else if ((t & 0xff) == 4 && o->kind == COOP_WPK_PLATE) {
            if (m++ == n) {
                daObjDlPyramid_c *top = (daObjDlPyramid_c *)dActor_c::find_with_id(((daObjDlPyramidDummy_c *)a)->m_pyramid_top_id);
                if (top != 0)
                    ++top->m_num_tags_triggered;
                a->mark_for_destruction();
            }
        } else if ((t & 0xff) == 5 && o->kind == COOP_WPK_SHIP) {
            ((daObjKsWater_c *)a)->m_chests_open = 1;
        }
    }
}
#else
#define coop_wpw_test() ((void)0)
#endif
static void coop_wpw_frame(void) { /* (coop_world_pkg_frame, classes.inc) */
    s8 lv = g_current_sublevel;
    if (!s_wp.lvlOk || lv != s_wp.level)
        coop_wpw_level(lv);
    if (s_wp.F < 0xffff)
        s_wp.F++;
    coop_wpw_scan();
    coop_wpw_test();
    coop_wpw_watch();
    coop_wpw_session();
    coop_wpw_take();
    coop_wpw_follow();
    coop_wpw_flush();
    coop_wpw_view();
}

/* ---- our events in: the level's (coop_world_level_in, classes.inc) ---- */
static void coop_wpw_level_in(const CoopWorldEv *e) {
    u8 from = (u8)(e->from & 3);
    WST(3);
    switch (e->arg[0]) {
    case COOP_WPW_EFULL:
        s_wp.eGot[from] = (u16)coop_w_get16(e->arg + 1);
        s_wp.eGotOk |= (u8)(1u << from);
        coop_wpw_take();
        break;
    case COOP_WPW_ECHG: {
        u16 set = (u16)coop_w_get16(e->arg + 1), clr = (u16)coop_w_get16(e->arg + 3);
        u16 m = (u16)(s_wp.eMask | s_wp.eMono);
        set &= m;
        clr &= (u16)(s_wp.eMask & ~s_wp.eMono); /* (a one-way bit is never cleared from elsewhere) */
        set &= (u16)~s_wp.eSeen;
        clr &= s_wp.eSeen;
        if (e->arg[5] && ((set >> COOP_WPW_MONO_BIT) & 1) && (s_wp.eMono & (1u << COOP_WPW_MONO_BIT))) {
            int k; /* just now elsewhere: the cork pounded, the pyramid at its end, as there */
            for (k = 0; k < s_wp.n; k++) {
                struct CoopWpwObj *c = &s_wp.o[k];
                if (c->a == 0 || c->a->should_be_killed)
                    continue;
                if (c->kind == COOP_WPK_CORK) {
                    daPly_c *p = coop_world_player(from);
                    ((daObjTtFuta_c *)c->a)->on_ground_pounded(p != 0 ? *(dActor_c *)p : *c->a);
                    c->st = 1;
                } else if (c->kind == COOP_WPK_TOP && ((daObjDlPyramid_c *)c->a)->m_state == 0) {
                    ((daObjDlPyramid_c *)c->a)->finish_descent();
                    c->st = 1;
                }
            }
        }
        coop_wpw_bits_set(set, clr);
        WST(9);
        break;
    }
    }
}
/* ---- our events in (CoopWorldClass.event: a is the object of the wid, alive here) ---- */
static void coop_wpw_event(dActor_c *a, const CoopWorldEv *e) {
    struct CoopWpwObj *o;
    u8 me = (u8)coop_world_me(), from = (u8)(e->from & 3);
    if (e->type != COOP_WEV_CLASS || (u32)e->arg[0] - COOP_WPW_WFULL > COOP_WPW_DRAIN - COOP_WPW_WFULL)
        return;
    o = coop_wpw_obj(coop_world_wid(a));
    WST(3);
    switch (e->arg[0]) {
    case COOP_WPW_WFULL: {
        struct CoopWpwWater *w;
        if (o == 0 || o->kind != COOP_WPK_WATER)
            return;
        w = &s_wp.w[o->bit & 1];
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
        coop_wpw_wtake(o);
        break;
    }
    case COOP_WPW_WCHG: { /* (the authority: the first ask on its newest version holds) */
        struct CoopWpwWater *w;
        daObjWc_Mizu_c *m = (daObjWc_Mizu_c *)a;
        s32 t = (s32)(s16)coop_w_get16(e->arg + 2) << 12;
        if (o == 0 || o->kind != COOP_WPK_WATER || !coop_wpw_am_auth())
            return;
        o->a = a;
        w = &s_wp.w[o->bit & 1];
        if (e->arg[1] == w->ver && m->m_target_pos_y != t) {
            m->m_target_pos_y = t;
            o->val = t;
            w->ver++;
            WVF(wF);
        } else if (m->m_target_pos_y != t) {
            WST(7);
        }
        coop_wpw_wfull(o, from, e->arg[4], 0);
        break;
    }
    case COOP_WPW_SW: {
        daObjSwitch_c *s = (daObjSwitch_c *)a;
        if (o == 0 || o->kind != COOP_WPK_SWITCH)
            return;
        o->a = a;
        if (s->m_state == COOP_WPW_SW_IDLE) {
            if (e->arg[4] && e->arg[1] == COOP_WPW_SW_TICKING) { /* (an arrival: ticking for as long as there) */
                s->set_state(COOP_WPW_SW_TICKING);
                s->m_timer = (u16)(coop_w_get16(e->arg + 2) + COOP_WPW_SW_LAG);
                s->m_draw_scale.y = FX32_CONST(0.2);
                s->m_displacement_y = FX32_CONST(48);
            } else if (!e->arg[4] || e->arg[1] == COOP_WPW_SW_PRESSED) {
                s->set_state(COOP_WPW_SW_PRESSED);
            }
            o->by = from; /* (its bit: its presser's to send) */
            WST(11);
        }
        o->st = (u8)s->m_state;
        break;
    }
    case COOP_WPW_POUND:
        if (o == 0 || o->kind != COOP_WPK_PILLAR)
            return;
        o->a = a;
        if (!((daObjC0_Switch_c *)a)->m_pressed) {
            daPly_c *p = coop_world_player(from);
            ((daObjC0_Switch_c *)a)->on_ground_pounded(p != 0 ? *(dActor_c *)p : *a);
            WST(14);
        }
        o->st = 1;
        break;
    case COOP_WPW_PLATE: {
        daObjDlPyramidDummy_c *d = (daObjDlPyramidDummy_c *)a;
        if (o == 0 || o->kind != COOP_WPK_PLATE)
            return;
        o->st = 1; /* (gone here too: not sent again) */
        if (d->m_cylinder.other_owner == 0) { /* (met here this frame: its own code counts it) */
            daObjDlPyramid_c *top = (daObjDlPyramid_c *)dActor_c::find_with_id(d->m_pyramid_top_id);
            if (top != 0)
                ++top->m_num_tags_triggered;
            d->mark_for_destruction();
            WST(14);
        }
        break;
    }
    case COOP_WPW_DRAIN: {
        daObjKsWater_c *s = (daObjKsWater_c *)a;
        if (o == 0 || o->kind != COOP_WPK_SHIP)
            return;
        if (!s->m_chests_open) {
            s->m_chests_open = 1;
            if (e->arg[1]) {
                s->m_pos.y = s->m_original_pos_y - FX32_CONST(2350);
                s->m_prev_pos.y = s->m_pos.y;
            }
            WST(14);
        }
        o->st = 1;
        break;
    }
    }
}

/* ---- TTC's band (G1 carries it: HOOKS.md, lots/wpw.md) ---- */
#ifdef COOP_ACTOR_TICK
#define COOP_WPW_TICK0(a) (COOP_ACTOR_TICK(a) = 0) /* (set back to its start: G1's clock brings it to the authority's tick) */
#else
#define COOP_WPW_TICK0(a) ((void)0)
#endif
extern "C" u8 coop_wpw_band_out(void) { return g_level_entry_band; }
/* the authority's band, taken after our level's start: TTC's mechanisms set
   again as their start (init_resources) would have with it. WDW's pool
   follows the authority's water (W_FULL), not the band. */
extern "C" void coop_wpw_band_in(u8 band) {
    dActor_c *a;
    if (band > 3 || band == g_level_entry_band) {
        if (band <= 3)
            g_level_entry_band = band;
        return;
    }
    g_level_entry_band = band;
    if (g_current_sublevel != SUBLEVEL_CLOCK_TOWER)
        return;
    WST(15);
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        if (a->should_be_killed)
            continue;
        switch (a->actor_id_value) {
        case PROFILE_CT_MECHA03: {
            daObjCtMecha03_c *p = (daObjCtMecha03_c *)a;
            p->m_swing_dir = 1;
            p->m_swing_accel = s_ttc_pendulum_initial_accels[band];
            p->m_swing_angle = (s16)DEG(35.706);
            p->m_swing_speed = 0;
            p->m_angle.z = p->m_swing_angle;
            p->m_mesh_collider.set_before_clsn_callback(band != 3 ? &dBgW::update_pos_with_transform : 0);
            COOP_WPW_TICK0(a);
            break;
        }
        case PROFILE_CT_MECHA04L:
        case PROFILE_CT_MECHA04S: {
            daObjCtMecha04_c *p = (daObjCtMecha04_c *)a;
            p->m_target_belt_speed = s_ct_mecha04_belt_speeds[band];
            p->m_belt_speed = p->m_target_belt_speed;
            p->m_texture_transformer.speed = p->m_belt_speed;
            break;
        }
        case PROFILE_CT_MECHA05: {
            daObjCtMecha05_c *p = (daObjCtMecha05_c *)a;
            p->m_state = 0;
            p->m_pos = p->m_home_pos;
            p->m_state_timer = (u16)s_ttc_moving_bar_delays[band];
            COOP_WPW_TICK0(a);
            break;
        }
        case PROFILE_CT_MECHA08A:
        case PROFILE_CT_MECHA08B: {
            daObjCtMecha08_c *p = (daObjCtMecha08_c *)a;
            p->m_pos = p->m_home_pos;
            p->m_move_dir = 0;
            p->m_move_timer = s_ct_mecha08_lift_motions[band][0].move_timer;
            p->m_speed.y = s_ct_mecha08_lift_motions[band][0].vert_speed;
            COOP_WPW_TICK0(a);
            break;
        }
        case PROFILE_CT_MECHA10:
        case COOP_WPW_PROFILE_CT_MECHA12L:
        case PROFILE_CT_MECHA12S: {
            daObjCtMecha10_c *p = (daObjCtMecha10_c *)a;
            p->m_step_timer = (u16)s_ct_mecha10_step_timers[p->m_rotation_state & 1][band];
            break;
        }
        case PROFILE_CT_MECHA01:
        case PROFILE_CT_MECHA02: {
            daObjCtRotateBlock_c *p = (daObjCtRotateBlock_c *)a;
            if (p->m_state == 0)
                p->m_wait_timer = s_ttc_rotating_solid_initial_delays[band];
            break;
        }
        }
    }
}
