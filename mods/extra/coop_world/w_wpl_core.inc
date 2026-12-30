/* coop_world/w_wpl.inc's resident core (WP-L, its variant WPL_USE_CORE):
   the part every level's copy of the package shares, once, outside the
   level overlays: who decides while a platform is ridden (wpl_frame, every
   level's frame hook), the wrapped callback (wpl_stood), the snapshots'
   turn and the handing on (wpl_want), the easing. The level copies
   (w_wpl_lv.inc) keep their classes' put, take and want, their table, their
   package.

   Its state is the level's: cleared when another level starts (wpl_sync:
   another g_current_sublevel, or our frames in the level counted from 0
   again, coop_native_begin's), where each copy's state in its overlay was
   cleared by the overlay's load. */
#define WPL_CAT2(a, b) a##b
#define WPL_CAT(a, b) WPL_CAT2(a, b)
#define WPL_F(n) WPL_CAT(n, WPL_SFX) /* (a level copy's own name) */
#define WPL_BUSY 6    /* frames between two snapshots of one that moves under its rider (5 a second) */
#define WPL_IDLE 60   /* ...of one without a rider, or at rest */
#define WPL_TELL 60   /* frames between two tells of who decides, while a member is new in the level */
#define WPL_NEW 300   /* a member this few frames in the level is new */
#define WPL_CLAIM 30  /* frames between two claims of one platform (its decider's answer on its way) */
#define WPL_TELL_GAP 8 /* frames between two tells, of any platform */
#define WPL_FAR (400 << 12) /* a gap past this is put at once */
#define WPL_NMAX 13   /* platforms of these classes in one level, at most (WDW's, every star) */

/* ---- the helpers ---- */
#if !WPL_STATS
#define WPL_ST(i) ((void)0)
#else
/* lab counters (the xMAP's s_wpl_st): 0 claims (our player on it, not
   ours), 1 frames our player stood on another's first ride, 2 handed to a
   nearer player's console, 3 decisions told to a new member, 4 callbacks
   wrapped, 5 our player's call played (the rider that counts), 6 ...undone
   (another rider counts), 7 snapshots out, 8 snapshots in, 9 ...set at once
   (another state, or far), 10 the largest gap eased (units), 11 floors
   looked up for a puppet, 12 callbacks left alone (not the one of its kind
   seen first in the level), 13 levels started */
static u32 s_wpl_st[16];
#define WPL_ST(i) (s_wpl_st[i]++)
#endif
#pragma thumb off
static s32 wpl_mul(s32 a, s32 b) { return FX_MUL(a, b); } /* (in ARM: Thumb has no long multiply, no _ll_mul here) */
#pragma thumb on
static s32 wpl_s16(const u8 *d) { return (s32)(s16)coop_w_get16(d); }
static s32 wpl_age(s32 age, s32 max) { return age < 0 ? 0 : age > max ? max : age; }
/* toward (tx, ty, tz): three quarters of the gap now, at once past WPL_FAR
   or if now; its last place moved as much (its own step stays) */
static void wpl_ease(dActor_c *a, s32 tx, s32 ty, s32 tz, int now) {
    s32 ex = tx - a->m_pos.x, ey = ty - a->m_pos.y, ez = tz - a->m_pos.z;
    u32 g = (u32)(coop_w_abs(ex) + coop_w_abs(ey) + coop_w_abs(ez));
    if (now || g > (u32)WPL_FAR) {
        WPL_ST(9);
    } else {
#if WPL_STATS
        if ((g >> 12) > s_wpl_st[10])
            s_wpl_st[10] = g >> 12;
#endif
        ex -= ex >> 2; ey -= ey >> 2; ez -= ez >> 2;
    }
    a->m_pos.x += ex; a->m_pos.y += ey; a->m_pos.z += ez;
    a->m_prev_pos.x += ex; a->m_prev_pos.y += ey; a->m_prev_pos.z += ez;
    WPL_ST(8);
}

/* ---- the level's state ---- */
static struct {
    struct {
        CoopWid wid;
        u8 key, used;
        u16 F;    /* its last snapshot (the session frame's low bits) */
        u16 tell; /* its last tell of who decides */
    } last[WPL_NMAX];         /* (the level's platforms, in the order first seen) */
    on_stood_upon orig[4];    /* the retail callback of each kind wrapped */
    CoopWid pf[4];            /* each puppet's floor at the last look */
    CoopWid clWid;            /* our last claim */
    u16 tellF;                /* our last tell, of any platform (the core's queue holds 16 events in all) */
    s32 clF;                  /* its session frame (s_w.s.F) */
} s_wpl_lv;
static struct {
    s8 lv;  /* g_current_sublevel */
    u8 pad;
    u16 in; /* our frames in it */
} s_wpl_at; /* (at the last look) */
/* s_wpl_lv cleared if another level started since the last look */
static void wpl_sync(void) {
    if (s_w.s.level != s_wpl_at.lv || s_w.inLvl < s_wpl_at.in) {
        MI_CpuClear8(&s_wpl_lv, sizeof(s_wpl_lv));
        WPL_ST(13);
    }
    s_wpl_at.lv = s_w.s.level;
    s_wpl_at.in = s_w.inLvl;
}

/* aid's player stands on a here (ours: our floor query; another's: its truth) */
static int wpl_on(int aid, const dActor_c *a, CoopWid w) {
    const daPly_c *p = coop_world_player(aid);
    const CoopPuppet *pp;
    dActor_c *o;
    if (p == 0)
        return 0;
    if (p == g_players[0])
        return coop_wride_floor_of(p, &o) != 0 && o == a;
    pp = coop_world_puppet(p);
    return pp != 0 && pp->on && pp->floorWid == w;
}
/* the rider whose stand a plays, the same on every console: its decider's
   player while it is on it (the first rider holds), else the lowest aid on
   it; r: a rider calling now (on it even if its floor query has not ended);
   -1: no player on it */
static int wpl_winner(const dActor_c *a, const dActor_c *r) {
    CoopWid w = coop_world_wid(a);
    u32 m = coop_world_members();
    u8 o = coop_world_owner(w);
    int k;
    if (o < 4 && (wpl_on(o, a, w) || (const dActor_c *)coop_world_player(o) == r))
        return o;
    for (k = 0; k < 4; k++)
        if (((m >> k) & 1) && (wpl_on(k, a, w) || (const dActor_c *)coop_world_player(k) == r))
            return k;
    return -1;
}
/* a has a player on it (any console's) */
#define WPL_RIDDEN(a) (wpl_winner((a), 0) >= 0)

/* ---- the wrapped callback ---- */
static int wpl_kind(u32 profile) { /* 1 tilting, 2 floating, 3 rolling; 0 none of those */
    switch (profile) {
    case PROFILE_FL_GURA: case PROFILE_KM2_GURA: return 1;
    case PROFILE_WC_OBJ01: case PROFILE_WC_OBJ06: case PROFILE_KI_ITA: return 2;
    case PROFILE_FL_MARUTA: case PROFILE_HM_MARUTA: return 3;
    }
    return 0;
}
/* one of the package's classes (the frame hook's: our floor claimed) */
static int wpl_ours(u32 profile) {
    switch (profile) {
    case PROFILE_FL_AMILIFT: case PROFILE_FL_BLOCK: case PROFILE_WC_OBJ02: case PROFILE_WC_OBJ05:
    case PROFILE_KM2_SUSUMU: case PROFILE_KM3_LIFT: return 1;
    }
    return wpl_kind(profile) != 0;
}
#define WPL_TAIL_MAX 0x30 /* bytes of a platform's own past dBgActor_c's: all a callback changes of it */
typedef char WplTailFits[sizeof(daObjGuragura_c) - sizeof(dBgActor_c) <= WPL_TAIL_MAX &&
                                 sizeof(daObjFloatBoard_c) - sizeof(dBgActor_c) <= WPL_TAIL_MAX &&
                                 sizeof(daObjMaruta_c) - sizeof(dBgActor_c) <= WPL_TAIL_MAX
                             ? 1 : -1];
static u8 s_wpl_tail[4] = {0, sizeof(daObjGuragura_c) - sizeof(dBgActor_c), sizeof(daObjFloatBoard_c) - sizeof(dBgActor_c),
                           sizeof(daObjMaruta_c) - sizeof(dBgActor_c)};
static void wpl_stood(dBgW *cw, dActor_c *a, dActor_c *r) {
    int k = wpl_kind(a->actor_id_value), ra, win;
    on_stood_upon fn = s_wpl_lv.orig[k];
    u8 keep[WPL_TAIL_MAX];
    if (fn == 0)
        return;
    if (!coop_world_on()) {
        fn(cw, a, r);
        return;
    }
    ra = coop_world_aid_of(r);
    win = wpl_winner(a, ra >= 0 ? r : 0);
    if (win < 0 || ra == win) { /* (the rider that counts; or no player on it: as retail) */
        fn(cw, a, r);
        WPL_ST(5);
        return;
    }
    MI_CpuCopy8((u8 *)a + sizeof(dBgActor_c), keep, s_wpl_tail[k]);
    fn(cw, a, r); /* (what it does to its rider stays) */
    MI_CpuCopy8(keep, (u8 *)a + sizeof(dBgActor_c), s_wpl_tail[k]);
    WPL_ST(6);
}
/* a's collider calls wpl_stood from now on (the kinds whose reaction
   depends on the rider: from wpl_frame, when our player stands on it, or a
   puppet: our player's first call there is wrapped already); a callback
   other than the one its kind showed first in this level is left alone
   (not one of the retail ones wrapped) */
static void wpl_hook(dActor_c *a) {
    int k = wpl_kind(a->actor_id_value);
    dBgW *cw = &((dBgActor_c *)a)->m_mesh_collider;
    on_stood_upon fn = cw->stood_on_callback;
    if (k == 0 || fn == 0 || fn == wpl_stood)
        return;
    if (s_wpl_lv.orig[k] == 0) {
        s_wpl_lv.orig[k] = fn;
    } else if (s_wpl_lv.orig[k] != fn) {
        WPL_ST(12);
        return;
    }
    cw->stood_on_callback = wpl_stood;
    WPL_ST(4);
}

/* ---- the snapshots' turn, and who decides when nobody rides it ---- */
static u32 coop_w_dist2(const dActor_c *a, int aid); /* (coop_world.cpp's, after the classes: the scan's COOP_WNEAR test) */
/* the distance (units, |x| + |y| + |z|) from a to aid's player (big when none) */
static u32 wpl_d(const dActor_c *a, int aid) {
    const daPly_c *p = coop_world_player(aid);
    if (p == 0)
        return 0xffffffffu;
    return (u32)(coop_w_abs(p->m_pos.x - a->m_pos.x) + coop_w_abs(p->m_pos.y - a->m_pos.y) + coop_w_abs(p->m_pos.z - a->m_pos.z)) >> 12;
}
/* (the classes' want, its decider's, the core's scan) a member new in the
   level: told that ours decides it, and its snapshot with it (each platform
   every WPL_TELL, one every WPL_TELL_GAP); our player off it, the authority's own
   alone: handed to a nearer player's console, as the core's nearest rule
   (coop_w_scan, B's x1) from its one view, a quarter nearer and COOP_WHYST_MIN,
   none in a session's COOP_WARRIVE window (not while our player rides it: the
   first rider holds until it leaves); then its snapshot's turn: now if key
   (its discrete state) changed since the last one, else every WPL_BUSY frames
   while busy, WPL_IDLE at rest */
static int wpl_want(const dActor_c *a, int key, int busy) {
    CoopWid w = coop_world_wid(a);
    u32 m = coop_world_members(), dm, db = 0xffffffffu, d;
    int k, j, b = -1, me = coop_world_me();
    u16 F = (u16)s_w.s.F;
    wpl_sync();
    for (k = 0; k < WPL_NMAX - 1; k++) /* (its place: one past WPL_NMAX shares the last) */
        if (!s_wpl_lv.last[k].used || s_wpl_lv.last[k].wid == w)
            break;
    if (!s_wpl_lv.last[k].used || s_wpl_lv.last[k].wid != w) {
        s_wpl_lv.last[k].used = 1;
        s_wpl_lv.last[k].wid = w;
        s_wpl_lv.last[k].key = (u8)~key;
        s_wpl_lv.last[k].F = (u16)(F - WPL_IDLE);
        s_wpl_lv.last[k].tell = (u16)(F - WPL_TELL);
    }
    if ((u16)(F - s_wpl_lv.last[k].tell) >= WPL_TELL && (u16)(F - s_wpl_lv.tellF) >= WPL_TELL_GAP)
        for (j = 0; j < 4; j++)
            if (j != me && ((m >> j) & 1) && s_w.inL[j] < WPL_NEW) {
                if (coop_world_owner(w) == me)
                    coop_world_give(w, (u8)me); /* (an OWN of ours; none for the authority's own, theirs already) */
                s_wpl_lv.last[k].tell = F;
                s_wpl_lv.tellF = F;
                s_wpl_lv.last[k].key = (u8)~key; /* (its snapshot with it, at rest too, one platform every
                    WPL_TELL_GAP frames: the newcomer's own copy on another leg put right. BOT-S3's 4ja, LLL in 4J:
                    LLL's grid that waits for a rider (did 3) on its way back on Luigi's console, just arrived,
                    3 495 from its rest, 10,7 s; its decider, the authority with nobody near, said nothing more) */
                WPL_ST(3);
                break;
            }
    if (!wpl_on(me, a, w)) {
        int nr = 0; /* (another player within COOP_WNEAR, as the scan tells it) */
        dm = wpl_d(a, me);
        for (j = 0; j < 4; j++)
            if (j != me && ((m >> j) & 1)) {
                if (coop_w_dist2(a, j) < (u32)COOP_WNEAR * COOP_WNEAR)
                    nr = 1;
                if ((d = wpl_d(a, j)) < db) {
                    db = d;
                    b = j;
                }
            }
        /* (WP-L 29/12, the coordinator's from B's x1) each decider handed its own on from its own copy: two copies
           over 300 apart, each nearer the other console's player, could go back and forth at each pass, and a giver
           sends no snapshot (the core's Bob-omb did 16 in BoB 7 4J, BOT-NAV's l66s2). The authority alone now, its own
           alone, from its one view: a guest that decides only sends, and one handed on comes back by a ride alone
           (wpl_frame's claim, the first rider holds). None in a session's first COOP_WARRIVE frames, as the core's
           (its newcomer's copy as its level made it; the tell above sends ours first). None nearer: db stays
           0xffffffff, never under three quarters of dm */
        if (s_w.auth == me && (u32)s_w.s.F - 2 >= COOP_WARRIVE && db < dm - (dm >> 2) /* (a quarter nearer) */ &&
            dm - db > (u32)COOP_WHYST_MIN) {
            coop_world_give(w, (u8)b); /* (its player is the nearer: its console decides from now) */
            WPL_ST(2);
            return 0;
        }
        if ((key | busy) == 0 && s_wpl_lv.last[k].key == 0 && !nr)
            return 0; /* (at rest, its rest said, no other player within COOP_WNEAR: nothing to send. COOP_WCF_ALWAYS is
                         for one that moves far from them; resent every WPL_IDLE, WDW's 13 put out other things' snapshots) */
    }
    if ((u8)key == s_wpl_lv.last[k].key && (u16)(F - s_wpl_lv.last[k].F) < (busy ? WPL_BUSY : WPL_IDLE))
        return 0;
    s_wpl_lv.last[k].key = (u8)key;
    s_wpl_lv.last[k].F = F;
    WPL_ST(7);
    return 1;
}

/* ---- who decides while it is ridden: each frame (every level package's
   frame hook), our player's platform claimed unless its decider's player
   stood on it first and still does; the puppets' platforms wrapped ---- */
static void wpl_frame(void) {
    const daPly_c *p = g_players[0];
    dActor_c *a = 0;
    u32 m;
    int me, k;
    wpl_sync();
    if (!coop_world_on() || p == 0)
        return;
    me = coop_world_me();
    if (coop_wride_floor_of(p, &a) != 0 && wpl_ours(a->actor_id_value)) {
        CoopWid w = coop_world_wid(a);
        u8 o = coop_world_owner(w);
        wpl_hook(a);
        if (w != COOP_WID_NONE && o != me) {
            if (o < 4 && wpl_on(o, a, w)) {
                WPL_ST(1); /* (its first rider's, still on it) */
            } else if (s_wpl_lv.clWid != w || (u32)(s_w.s.F - s_wpl_lv.clF) >= WPL_CLAIM) {
                /* (the time since our last claim, unsigned: an arrival puts
                   the session frame back to 0, and a signed gap would wait
                   as long as the last session lasted; this one claims at once) */
                coop_world_claim(w);
                s_wpl_lv.clWid = w;
                s_wpl_lv.clF = s_w.s.F;
                WPL_ST(0);
            }
        }
    }
    m = coop_world_members();
    for (k = 0; k < 4; k++) {
        const CoopPuppet *pp;
        CoopWid f;
        if (k == me || !((m >> k) & 1))
            continue;
        pp = coop_world_puppet(coop_world_player(k));
        f = pp != 0 && pp->on ? pp->floorWid : COOP_WID_NONE;
        if (f != s_wpl_lv.pf[k]) { /* a new floor: wrapped, if it is one of ours */
            dActor_c *b = f != COOP_WID_NONE ? coop_world_find(f) : 0;
            if (b != 0 && wpl_kind(b->actor_id_value))
                wpl_hook(b);
            if (f != COOP_WID_NONE)
                WPL_ST(11);
            s_wpl_lv.pf[k] = f;
        }
    }
}
