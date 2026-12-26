/* coop_world.cpp's part (classes.inc): WP-Y, what Yoshi eats, lays and throws
   (lots/wpy.md; its keys: COOP_WEV_LEVEL 0x40-0x47, HOOKS.md coord-bits).

   The Yoshi's console decides. It hooks nothing: each frame, before the
   stage runs, it looks at what its own Yoshi did in the last one (its mouth,
   its egg queue, the egg in its hand, its eggs in flight) and sends it.

   - An object in its mouth (MFLAG_YOSHI_MOUTH_B: past the tongue) is EATEN:
     here it goes into its puppet's mouth, as the base game holds it (the
     object's own code follows its eater, hidden, its collider off). OUT says
     how it left: let go, spat out (its own code launches it from the
     puppet), or gone (swallowed: gone here too, never turned into an egg a
     second time: on_turn_into_egg pays its eater). Two Yoshis on one object
     within the latency: the lower aid keeps it.
   - Its eggs have no id (B's package leaves PROFILE_YOSHI_EGG to us): they
     go by their thrower and a number. A LAY makes the egg behind the puppet;
     THROW puts it in the puppet's hand with its owner's target and heading;
     FLY lets it go where the owner's left the hand. From there the flight is
     the base game's own code on every console (seek_homing, seek_straight),
     with the owner's target at each rank (TARGET); what it meets reacts on
     each console, and each death goes out as its KILL. BURST ends it where
     it burst there.
   - A copy pays nothing (its params: its kind only; coop_eggs_give's too): its
     coins, blue coin and silver star are born at its thrower's only
     (CORE-API §2.6, §11.8). The thrower claims what its egg aims at or meets,
     so the loot of a kill is born there.
   - A copy that meets our player: we decide (the victim), as G7b: knocked
     back, no damage (the 1.4 rule). Our tongue on a copy drops it here only
     (its own code). */
#include "game/actors/item/yoshi_egg.h"
#include "game/stage/area_ids.h" /* (g_current_sublevel) */
#include "engine/heap/heap_core.h"
#include "nitro/fx/fx_trigonometry.h"

#define COOP_WPY_EATEN  0x40 /* wid: the object now in its Yoshi's mouth */
#define COOP_WPY_OUT    0x41 /* wid: out of it, arg[1] how (COOP_WPY_HOW_*) */
#define COOP_WPY_LAY    0x42 /* arg[1] the egg's number, arg[2] its kind (1 round, 2 cube) */
#define COOP_WPY_THROW  0x43 /* wid: its target (COOP_WID_NONE: none), arg[1] its number, arg[2..3] its heading, arg[4] its kind */
#define COOP_WPY_FLY    0x44 /* wid 0: thrown, 1: dropped; arg[1] its number, arg[2..7] where (x, y, z >> 12) */
#define COOP_WPY_BURST  0x45 /* arg[1] its number, arg[2..7] where it burst */
#define COOP_WPY_TARGET 0x46 /* wid: its next target (COOP_WID_NONE: none here), arg[1] its number, arg[2] its rank */
/* (0x47: free, WP-Y's) */
#define COOP_WPY_HOW_LET  0
#define COOP_WPY_HOW_SPIT 1
#define COOP_WPY_HOW_GONE 2

#define COOP_WPY_TONGUE    0x20000u /* m_flags: on the tongue (MFLAG_YOSHI_MOUTH_A) */
#define COOP_WPY_MOUTH     0x40000u /* m_flags: in the mouth (MFLAG_YOSHI_MOUTH_B) */
#define COOP_WPY_SPAT      ACTOR_FLAG_SPAT_OUT
#define COOP_WPY_NO_DAMAGE 0x248    /* g_debug_settings: take_damage takes nothing (as G7b) */
#define COOP_WPY_NO_HURT   (DCC_GROUND_POUND | DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK | DCC_DIVE | 0x800u | \
                            DCC_EGG | DCC_EXPLOSION | 0x20000u | DCC_YOSHI_TONGUE) /* YEGG_PLAYER_ATTACK_MASK, the tongue */
#define COOP_WPY_SEEK      1        /* da_yegg_state_seek */
#define COOP_WPY_STALL     15       /* YEGG_STALL_FRAMES */
#define COOP_WPY_ROOM      0x2400   /* the actors' heap's largest block kept above this by a copy (BoB, WF, SSL, RR in 4P) */
#define COOP_WPY_DOOM      8        /* frames a copy in flight has to reach where its egg burst */
#define COOP_WPY_NEAR      (300 << 12)
#define COOP_WPY_MINE      3        /* ours: one behind, two in flight */
#define COOP_WPY_CPS       6
#define COOP_WPY_ST_QUEUE  1        /* behind its Yoshi */
#define COOP_WPY_ST_HAND   2        /* in its hand (ACTOR_FLAG_HELD) */
#define COOP_WPY_ST_FLY    3

#if COOP_STATS /* (none in a lean or release build) */
extern "C" u32 g_coop_wpy_st[24];
u32 g_coop_wpy_st[24];
#define WPYST(i) (g_coop_wpy_st[i]++)
#else
#define WPYST(i) ((void)0)
#endif
/* 0-6 EATEN OUT LAY THROW FLY BURST TARGET sent; 8-14 the same played; 16 claims; 17 a copy met our
   player (no damage); 18 a copy burst where its egg did; 19 a copy gone before its BURST; 20 no room
   for a copy; 21 the queue full (sent next frame); 22 two Yoshis on one object; 23 a copy made at its
   THROW (no LAY seen) */

extern char g_debug_settings[];
extern daPly_c::MachineState st_yoshi_power;
extern "C" mHeap::Heap_t *g_game_heap;

typedef struct CoopWpyEgg {
    daYegg_c *e;
    u32 uid;       /* its unique_id (another: the egg is gone) */
    u32 tuid;      /* ours: the target announced; a copy: the one to take at rank k - 1 */
    s16 x, y, z;   /* ours: where it was in the last frame; a copy: where its egg burst there */
    u8 from, num;  /* its thrower, its number */
    u8 st;         /* COOP_WPY_ST_* */
    u8 k;          /* ours: its targets announced; a copy: the rank pending + 1 (0: none) */
    u8 doom;       /* a copy: frames left to its burst (0: none) */
    u8 pad;
} CoopWpyEgg;
static struct {
    s8 lv;         /* the level the tables are for */
    u8 on;         /* 1: a session ran in the last frame */
    u8 num;        /* our last egg's number */
    u8 seen;       /* 1: our eggs from before taken in (theirs came at the meeting: no LAY) */
    dActor_c *mouth; /* the object in our mouth, announced */
    u32 mouthUid;
    CoopWid mouthWid;
    struct { dActor_c *x; u32 uid; } pm[4]; /* what we put in each puppet's mouth */
    CoopWpyEgg mine[COOP_WPY_MINE], cp[COOP_WPY_CPS];
} s_wpy;

/* ---- helpers ---- */
static int coop_wpy_alive(const dActor_c *a, u32 uid) {
    return a != 0 && a->unique_id == uid && !a->should_be_killed && a->alive_state != 2;
}
static int coop_wpy_is_yoshi(const daPly_c *p) {
    return p != 0 && (p->create_param & PLAYER_PARAM_CHAR_MASK) == 3 && p->m_held_obj_queue != 0;
}
/* what another package (or nobody) sends: a player (G7b), a cap or power-up (WP-K), a key, a star
   (WP-S, WP-B1), what B's takes give (coins, mushrooms), the baby penguin (G5, WP-T) */
static const u16 s_wpy_skip[] = {PROFILE_PLAYER, PROFILE_OBJ_MARIO_CAP, PROFILE_POWER_UP_ITEM, PROFILE_FEATHER,
                                 PROFILE_OBJ_KEY, PROFILE_LAST_STAR, PROFILE_STAR, PROFILE_SILVER_STAR, PROFILE_COIN,
                                 PROFILE_RED_COIN, PROFILE_BLUE_COIN, PROFILE_ONEUPKINOKO, PROFILE_SCALEUP_KINOKO,
                                 PROFILE_PENGUIN_BABY, 0};
static int coop_wpy_skip(const dActor_c *x) {
    const u16 *s;
    for (s = s_wpy_skip; *s != 0; s++)
        if (x->actor_id_value == *s)
            return 1;
    return 0;
}
/* a key's event: arg[1] b, arg[2..7] d (0: none) */
static int coop_wpy_ev(CoopWid w, u32 key, u32 b, const u8 *d) {
    CoopWorldEv e;
    e.type = COOP_WEV_LEVEL;
    e.from = 0;
    e.wid = w;
    e.arg[0] = (u8)key;
    e.arg[1] = (u8)b;
    if (d != 0)
        MI_CpuCopy8(d, e.arg + 2, 6);
    else
        MI_CpuClear8(e.arg + 2, 6);
    if (!coop_world_send(&e)) {
        WPYST(21);
        return 0;
    }
    WPYST(key - COOP_WPY_EATEN);
    return 1;
}
static void coop_wpy_xyz(u8 *d, s32 x, s32 y, s32 z) { /* (units) */
    coop_w_put16(d + 0, (u32)x);
    coop_w_put16(d + 2, (u32)y);
    coop_w_put16(d + 4, (u32)z);
}
/* the object an egg aims at or met (its uid), if shared: ours to decide from now */
static CoopWid coop_wpy_claim(u32 uid) {
    dActor_c *t = uid != 0 ? dActor_c::find_with_id(uid) : 0;
    CoopWid w;
    if (t == 0 || t->actor_id_value == PROFILE_PLAYER || (w = coop_world_wid(t)) == COOP_WID_NONE)
        return COOP_WID_NONE;
    if (coop_world_owner(w) != (u8)coop_world_me()) {
        coop_world_claim(w);
        WPYST(16);
    }
    return w;
}
/* x out of holder's mouth here (ours, or a puppet's) */
static void coop_wpy_unmouth(daPly_c *holder, dActor_c *x) {
    x->m_flags &= ~(COOP_WPY_TONGUE | COOP_WPY_MOUTH | COOP_WPY_SPAT);
    x->m_eating_player = 0;
    if (holder != 0 && holder->m_obj_in_mouth == x) {
        if (holder == g_players[0])
            holder->clear_mouth_object(); /* (its cheeks too; st_yoshi_power's steps check the mouth) */
        else
            holder->m_obj_in_mouth = 0;
    }
}

/* ---- the others' eggs here ---- */
static CoopWpyEgg *coop_wpy_cp(int from, int num) {
    CoopWpyEgg *c;
    for (c = s_wpy.cp; c < s_wpy.cp + COOP_WPY_CPS; c++)
        if (c->e != 0 && c->from == from && c->num == num)
            return coop_wpy_alive(c->e, c->uid) ? c : 0;
    return 0;
}
static int coop_wpy_cp_has(const dActor_c *g) {
    CoopWpyEgg *c;
    for (c = s_wpy.cp; c < s_wpy.cp + COOP_WPY_CPS; c++)
        if (c->e == g && c->uid == g->unique_id)
            return 1;
    return 0;
}
/* the puppet's queue: g out of it (st_yoshi_power_init's shift) */
static void coop_wpy_unqueue(daPly_c *p, const daYegg_c *g) {
    dActor_c **q = p->m_held_obj_queue;
    int i;
    for (i = 0; i < 5; i++)
        if (q[i] == (const dActor_c *)g) {
            for (; i < 4; i++)
                q[i] = q[i + 1];
            q[4] = 0;
            return;
        }
}
/* a free line for aid's egg number num, g (0: none free) */
static CoopWpyEgg *coop_wpy_cp_set(daYegg_c *g, int from, int num) {
    CoopWpyEgg *c;
    for (c = s_wpy.cp; c < s_wpy.cp + COOP_WPY_CPS; c++)
        if (c->e == 0 || !coop_wpy_alive(c->e, c->uid)) {
            if (g != 0) {
                MI_CpuClear8(c, sizeof(*c));
                c->e = g;
                c->uid = g->unique_id;
                c->from = (u8)from;
                c->num = (u8)num;
                c->st = COOP_WPY_ST_QUEUE;
            }
            return c;
        }
    return 0;
}
/* the puppet's queue made its owner's: empty, then the egg it laid (as spawn_egg makes it, if the
   actors' heap has the room), followed from here as its number */
static CoopWpyEgg *coop_wpy_lay(daPly_c *p, int from, int num, int kind) {
    dActor_c **q = p->m_held_obj_queue;
    FxVec3 pos;
    Vector316 rot;
    daYegg_c *g;
    int i;
    for (i = 0; i < 5; i++) /* (a copy before it: its owner's is gone, it paid nothing) */
        if (q[i] != 0) {
            q[i]->mark_for_destruction();
            q[i] = 0;
        }
    if (coop_wpy_cp_set(0, 0, 0) == 0 || g_game_heap == 0 || g_game_heap->v_max_allocatable_size() < COOP_WPY_ROOM) {
        WPYST(20);
        return 0;
    }
    pos = p->m_pos;
    pos.x -= (s32)FX_SinIdx((u16)p->m_angle.y >> 4) * 20; /* (spawn_egg's FX_MUL by 20 units, without its 64-bit multiply) */
    pos.y -= (s32)FX_CosIdx((u16)p->m_angle.y >> 4) * 20;
    rot.x = rot.z = 0;
    rot.y = p->m_angle.y;
    g = (daYegg_c *)dActor_c::spawn(PROFILE_YOSHI_EGG, (u32)(kind & 3) << 4, pos, &rot, p->m_area_id, -1);
    if (g == 0)
        return 0;
    g->m_player = p;
    q[0] = g;
    return coop_wpy_cp_set(g, from, num);
}

/* ---- our Yoshi: what it did in the last frame, out ---- */
static void coop_wpy_mine(void) {
    daPly_c *p = g_players[0];
    int yo = coop_wpy_is_yoshi(p), i, k;
    dActor_c *x = yo ? p->m_obj_in_mouth : 0, *o;
    u32 inq = 0; /* ours seen in the queue now */
    CoopWpyEgg *m;
    u8 d[6];
    /* the mouth */
    if (x != 0 && (!(x->m_flags & COOP_WPY_MOUTH) || coop_wpy_skip(x)))
        x = 0;
    if ((o = s_wpy.mouth) != 0 && (x != o || o->unique_id != s_wpy.mouthUid)) {
        k = !coop_wpy_alive(o, s_wpy.mouthUid) ? COOP_WPY_HOW_GONE :
            (o->m_flags & COOP_WPY_SPAT) || p->m_is_taking_damage ||
            ((u32)p->m_state == (u32)&st_yoshi_power && p->m_state_step == PLAYER_YOSHI_STEP_SPIT) ? COOP_WPY_HOW_SPIT :
            COOP_WPY_HOW_LET;
        if (!coop_wpy_ev(s_wpy.mouthWid, COOP_WPY_OUT, k, 0))
            return;
        s_wpy.mouth = 0;
    }
    if (x != 0 && s_wpy.mouth == 0 && (s_wpy.mouthWid = coop_world_wid(x)) != COOP_WID_NONE) {
        if (!coop_wpy_ev(s_wpy.mouthWid, COOP_WPY_EATEN, 0, 0))
            return;
        s_wpy.mouth = x;
        s_wpy.mouthUid = x->unique_id;
    }
    /* a new egg in the queue: laid here */
    for (i = 0; yo && i < 5; i++) {
        daYegg_c *g = (daYegg_c *)p->m_held_obj_queue[i];
        if (g == 0)
            continue;
        for (k = 0; k < COOP_WPY_MINE && !(s_wpy.mine[k].e == g && s_wpy.mine[k].uid == g->unique_id); k++)
            ;
        if (k == COOP_WPY_MINE) {
            for (k = 0; k < COOP_WPY_MINE && s_wpy.mine[k].e != 0; k++)
                ;
            if (k == COOP_WPY_MINE)
                continue;
            m = &s_wpy.mine[k];
            d[0] = (u8)((g->create_param >> 4) & 3);
            if (++s_wpy.num == 0)
                s_wpy.num = 1;
            if (s_wpy.seen && !coop_wpy_ev(COOP_WID_NONE, COOP_WPY_LAY, s_wpy.num, d)) {
                s_wpy.num--;
                return;
            }
            MI_CpuClear8(m, sizeof(*m));
            m->e = g;
            m->uid = g->unique_id;
            m->num = s_wpy.num;
            m->st = COOP_WPY_ST_QUEUE;
            m->x = (s16)(g->m_pos.x >> 12);
            m->y = (s16)(g->m_pos.y >> 12);
            m->z = (s16)(g->m_pos.z >> 12);
        }
        inq |= 1u << k;
    }
    s_wpy.seen = 1;
    /* each of ours: in the hand, let go, its next target, what it met, gone */
    for (i = 0, m = s_wpy.mine; i < COOP_WPY_MINE; i++, m++) {
        daYegg_c *g = m->e;
        CoopWid w;
        if (g == 0)
            continue;
        if (!coop_wpy_alive(g, m->uid)) {
            coop_wpy_xyz(d, m->x, m->y, m->z);
            if (!coop_wpy_ev(COOP_WID_NONE, COOP_WPY_BURST, m->num, d))
                return;
            m->e = 0;
            continue;
        }
        if (m->st == COOP_WPY_ST_QUEUE && yo && !((inq >> i) & 1)) { /* out of the queue: in the hand (st_yoshi_power_init) */
            w = coop_wpy_claim(g->mTargetId); /* (its OWN out before the THROW: the order kept) */
            coop_w_put16(d, (u16)g->m_angle.y);
            d[2] = (u8)((g->create_param >> 4) & 3);
            d[3] = d[4] = d[5] = 0;
            if (!coop_wpy_ev(w, COOP_WPY_THROW, m->num, d))
                return;
            m->st = COOP_WPY_ST_HAND;
            m->tuid = g->mTargetId;
            m->k = g->m_targeted_count;
        }
        if (m->st == COOP_WPY_ST_HAND && !(g->m_flags & ACTOR_FLAG_HELD)) {
            coop_wpy_xyz(d, g->m_pos.x >> 12, g->m_pos.y >> 12, g->m_pos.z >> 12);
            if (!coop_wpy_ev((g->m_flags & (ACTOR_FLAG_DROPPED | ACTOR_FLAG_THROWN)) == ACTOR_FLAG_DROPPED, COOP_WPY_FLY, m->num, d))
                return;
            m->st = COOP_WPY_ST_FLY;
        }
        if (m->st != COOP_WPY_ST_QUEUE && g->mTargetId != 0 && g->mTargetId != m->tuid && g->m_targeted_count > m->k) {
            w = coop_wpy_claim(g->mTargetId);
            MI_CpuClear8(d, sizeof(d));
            d[0] = (u8)(g->m_targeted_count - 1);
            if (!coop_wpy_ev(w, COOP_WPY_TARGET, m->num, d))
                return;
            m->tuid = g->mTargetId;
            m->k = g->m_targeted_count;
        }
        if (m->st == COOP_WPY_ST_FLY && g->md_cc_ac_c.other_owner != 0 && g->md_cc_ac_c.other_owner != m->tuid)
            (void)coop_wpy_claim(g->md_cc_ac_c.other_owner); /* (met on its way: its death's loot born here) */
        m->x = (s16)(g->m_pos.x >> 12);
        m->y = (s16)(g->m_pos.y >> 12);
        m->z = (s16)(g->m_pos.z >> 12);
    }
}

/* ---- the others' eggs here, each frame ---- */
static void coop_wpy_copies(void) {
    daPly_c *me = g_players[0];
    CoopWpyEgg *c;
    for (c = s_wpy.cp; c < s_wpy.cp + COOP_WPY_CPS; c++) {
        daYegg_c *g = c->e;
        if (g == 0)
            continue;
        if (!coop_wpy_alive(g, c->uid)) {
            if (c->st == COOP_WPY_ST_FLY)
                WPYST(19);
            c->e = 0;
            continue;
        }
        if (c->st == COOP_WPY_ST_HAND)
            g->m_stall_timer = COOP_WPY_STALL; /* (its FLY may come late: no burst in the hand) */
        if (c->st != COOP_WPY_ST_FLY)
            continue;
        /* it met our player in the last collision pass: we decide */
        if (me != 0 && g->md_cc_ac_c.other_owner == me->unique_id && !(g->md_cc_ac_c.hit_flags & COOP_WPY_NO_HURT)) {
            int *nd = (int *)(g_debug_settings + COOP_WPY_NO_DAMAGE), nd0 = *nd;
            g->md_cc_ac_c.other_owner = 0; /* (its own code hurts no one) */
            *nd = 1;
            me->hurt(g->m_pos, 1, FX32_CONST(12), 1, 0, 1);
            *nd = nd0;
            WPYST(17);
        }
        /* its thrower's target at its rank, once it took one there itself */
        if (c->k != 0 && g->m_targeted_count >= c->k) {
            dActor_c *t = c->tuid != 0 ? dActor_c::find_with_id(c->tuid) : 0;
            g->m_targeted_ids[c->k - 1] = (s32)c->tuid;
            if (g->m_targeted_count == c->k) {
                g->mTargetId = c->tuid;
                if (t != 0 && g->is_even_param_variant()) /* (a cube egg's heading is set once, at its target) */
                    g->m_angle.y = g->m_prev_angle.y = vec3_horz_angle(&g->m_pos, &t->m_pos);
            }
            c->k = 0;
        }
        /* its egg burst there: here too, where it did */
        if (c->doom != 0) {
            FxVec3 at;
            at.x = (s32)c->x << 12;
            at.y = (s32)c->y << 12;
            at.z = (s32)c->z << 12;
            if (--c->doom == 0 || (coop_w_abs(g->m_pos.x - at.x) < COOP_WPY_NEAR && coop_w_abs(g->m_pos.y - at.y) < COOP_WPY_NEAR &&
                                   coop_w_abs(g->m_pos.z - at.z) < COOP_WPY_NEAR)) {
                g->m_pos = at;
                g->burst_and_pay_out();
                c->e = 0;
                WPYST(18);
            }
        }
    }
}

/* ---- what is in the puppets' mouths: let go when its player left, or the session ended (all) ---- */
static void coop_wpy_mouths(int all) {
    int aid;
    for (aid = 0; aid < 4; aid++) {
        dActor_c *x = s_wpy.pm[aid].x;
        daPly_c *p, *h;
        const CoopPuppet *pp;
        if (x == 0)
            continue;
        if (coop_wpy_alive(x, s_wpy.pm[aid].uid) && (x->m_flags & COOP_WPY_MOUTH) && (h = x->m_eating_player) != 0 &&
            h != g_players[0]) {
            p = coop_world_player(aid);
            pp = p != 0 ? coop_world_puppet(p) : 0;
            if (!all && h == p && pp != 0 && pp->on)
                continue; /* (still in its mouth) */
            if (p == 0 || h == p)
                coop_wpy_unmouth(h, x); /* (where it is: its eater's last place) */
        }
        s_wpy.pm[aid].x = 0;
    }
}

/* each frame, before the stage runs (coop_world_pkg_frame) */
static void coop_wpy_frame(void) {
    if (!coop_world_on() || s_wpy.lv != g_current_sublevel) {
        if (s_wpy.on && s_wpy.lv == g_current_sublevel)
            coop_wpy_mouths(1); /* (the session ended here, before the puppets are parked) */
        MI_CpuClear8(&s_wpy, sizeof(s_wpy)); /* (another level: its actors are gone) */
        s_wpy.lv = g_current_sublevel;
        if (!coop_world_on())
            return;
    }
    s_wpy.on = 1;
    coop_wpy_mine();
    coop_wpy_copies();
    coop_wpy_mouths(0);
}

/* ---- a member's, played here (coop_world_level_in, keys 0x40-0x47) ---- */
static void coop_wpy_level_in(const CoopWorldEv *e) {
    int from = e->from & 3, num = e->arg[1], k;
    daPly_c *p = coop_world_player(from), *h;
    CoopWpyEgg *c;
    daYegg_c *g;
    dActor_c *x;
    if (from == (coop_world_me() & 3) || p == 0 || !coop_world_is_puppet(p))
        return;
    s_wpy.on = 1;
    if (e->arg[0] <= COOP_WPY_OUT) { /* the mouth */
        if ((x = coop_world_find(e->wid)) == 0 || x->actor_id_value == PROFILE_PLAYER)
            return;
        h = x->m_eating_player;
        if (e->arg[0] == COOP_WPY_OUT) {
            if (h != p && (h != 0 || (x->m_flags & (COOP_WPY_TONGUE | COOP_WPY_MOUTH))))
                return; /* (another's mouth here: its own) */
            if (s_wpy.pm[from].x == x)
                s_wpy.pm[from].x = 0;
            if (num == COOP_WPY_HOW_SPIT && h == p) { /* (its own code launches it from its eater, then forgets it) */
                if (p->m_obj_in_mouth == x)
                    p->m_obj_in_mouth = 0;
                x->m_flags = (x->m_flags & ~(COOP_WPY_TONGUE | COOP_WPY_MOUTH)) | COOP_WPY_SPAT;
            } else {
                coop_wpy_unmouth(p, x);
            }
            if (num == COOP_WPY_HOW_GONE)
                x->mark_for_destruction(); /* (swallowed there: its death bit, if any, comes as its KILL) */
            WPYST(9);
            return;
        }
        if (h != 0 && h != p) { /* in another Yoshi's mouth here: the lower aid keeps it */
            k = coop_world_aid_of(h);
            WPYST(22);
            if (k >= 0 && k < from)
                return;
            coop_wpy_unmouth(h, x);
        }
        if (p->m_obj_in_mouth != 0 && p->m_obj_in_mouth != x && p->m_obj_in_mouth->actor_id_value != PROFILE_PLAYER)
            coop_wpy_unmouth(p, p->m_obj_in_mouth);
        if (p->m_obj_in_mouth == 0)
            p->m_obj_in_mouth = x;
        x->m_flags = (x->m_flags & ~(COOP_WPY_TONGUE | COOP_WPY_SPAT)) | COOP_WPY_MOUTH;
        x->m_eating_player = p;
        s_wpy.pm[from].x = x;
        s_wpy.pm[from].uid = x->unique_id;
        WPYST(8);
        return;
    }
    if (!coop_wpy_is_yoshi(p))
        return;
    c = coop_wpy_cp(from, num);
    g = c != 0 ? c->e : 0;
    switch (e->arg[0]) {
    case COOP_WPY_LAY:
        if (c == 0 && coop_wpy_lay(p, from, num, e->arg[2]) != 0)
            WPYST(10);
        return;
    case COOP_WPY_THROW:
        if (c == 0) { /* its egg from before (the meeting's), else one made now */
            g = (daYegg_c *)p->m_held_obj_queue[0];
            if (g != 0 && !coop_wpy_cp_has(g)) {
                c = coop_wpy_cp_set(g, from, num);
            } else {
                c = coop_wpy_lay(p, from, num, e->arg[4] != 0 ? e->arg[4] : 1);
                WPYST(23);
            }
            if (c == 0)
                return;
            g = c->e;
        }
        if (c->st != COOP_WPY_ST_QUEUE)
            return;
        coop_wpy_unqueue(p, g);
        g->m_flags |= ACTOR_FLAG_HELD; /* (st_yoshi_power_init's) */
        g->change_yegg_state(COOP_WPY_SEEK);
        x = e->wid != COOP_WID_NONE ? coop_world_find(e->wid) : 0; /* its owner's target, not ours */
        for (k = 0; k < 5; k++)
            g->m_targeted_ids[k] = 0;
        g->mTargetId = x != 0 ? x->unique_id : 0;
        g->m_targeted_ids[0] = (s32)g->mTargetId;
        g->m_targeted_count = x != 0 ? 1 : 0;
        g->m_angle.y = g->m_prev_angle.y = (s16)coop_w_get16(e->arg + 2);
        c->st = COOP_WPY_ST_HAND;
        WPYST(11);
        return;
    case COOP_WPY_FLY:
        if (c == 0 || c->st != COOP_WPY_ST_HAND)
            return;
        if (e->wid == 1) {
            g->m_flags = (g->m_flags & ~ACTOR_FLAG_HELD) | ACTOR_FLAG_DROPPED;
        } else {
            g->m_flags = (g->m_flags & ~ACTOR_FLAG_HELD) | ACTOR_FLAG_THROWN; /* (throw_held_obj's) */
            g->m_pos.x = (s32)(s16)coop_w_get16(e->arg + 2) << 12;
            g->m_pos.y = (s32)(s16)coop_w_get16(e->arg + 4) << 12;
            g->m_pos.z = (s32)(s16)coop_w_get16(e->arg + 6) << 12;
            g->m_last_pos = g->m_pos;
        }
        c->st = COOP_WPY_ST_FLY;
        WPYST(12);
        return;
    case COOP_WPY_BURST:
        if (c == 0)
            return;
        WPYST(13);
        c->x = (s16)coop_w_get16(e->arg + 2);
        c->y = (s16)coop_w_get16(e->arg + 4);
        c->z = (s16)coop_w_get16(e->arg + 6);
        if (c->st == COOP_WPY_ST_FLY) {
            c->doom = COOP_WPY_DOOM; /* (on its way there: when near, coop_wpy_copies) */
            return;
        }
        coop_wpy_unqueue(p, g); /* (behind its Yoshi, or in its hand: now) */
        g->m_flags &= ~ACTOR_FLAG_HELD;
        g->burst_and_pay_out();
        c->e = 0;
        return;
    case COOP_WPY_TARGET:
        if (c == 0 || c->st == COOP_WPY_ST_QUEUE)
            return;
        x = e->wid != COOP_WID_NONE ? coop_world_find(e->wid) : 0;
        c->tuid = x != 0 ? x->unique_id : 0;
        c->k = (u8)(e->arg[2] + 1);
        WPYST(14);
        return;
    }
}
