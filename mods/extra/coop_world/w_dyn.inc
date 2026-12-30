/* coop_world.cpp's part (B, CORE-API.md §11, lots/b-dyn.md): the objects born in play.
   One console makes each: the decider of its maker (coop_world_parent_set's, else the actor whose process
   runs; the level's authority for a maker each console has its own, AUTH), at once with its retail code; it gets its wid (COOP_WID_DYN | our aid << 12 | n, in its
   m_death_table_id) and its word goes out the next frame, once its maker wrote in it: COOP_WEV_SPAWN,
   COOP_WEV_PLACE and its class's first snapshot. The others never make it with their own code (its line's
   ONE, DEAD or HOLD: coop_native's coop_spawn, coop_before_init, coop_sync_cull); their copy is made here at
   the PLACE (MAKE), with the same wid. A copy ends by its own code (the HIT replayed: cc.inc); its decider's
   DESPAWN is the net. Its maker's console decides it (the authority once its maker left). Thumb, as the core. */
#if COOP_DEBUG
u32 g_coop_wdyn_st[8]; /* (lab, /api/mem) 0 births told 1 copies made 2 spawns given 0 (ONE) 3 born dead (DEAD)
                          4 DESPAWN out 5 copies ended by a DESPAWN 6 copies not made (heap) 7 births not told (ring full) */
#define WDST(i) (g_coop_wdyn_st[i]++)
#else
#define WDST(i) ((void)0)
#endif
#define COOP_WDYN_ANN 8       /* births to tell (a power of 2; each waits for the queue's room) */
#define COOP_WDYN_GONE 4      /* DESPAWNs whose copy lives on here, for its line's wait */
#define COOP_WDYN_ROOM 0x2400 /* the actors' heap's largest block a copy needs (WP-Y's room, 9 KB): none made under it */
extern "C" dActor_c *coop_spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos, const Vector316 *rot, s8 areaID,
                                s16 death_table_id); /* (coop_native/title.inc: dActor_c::spawn's body) */
extern void *g_executing_process_node; /* (actor_core.cpp) the process whose code runs */
#include "coop_world/dyn.inc"
u8 g_coop_wdyn_dead;
static struct {
    dActor_c *parent;         /* coop_world_parent_set's (0 each frame) */
    u32 sndUid;               /* a copy whose sound plays once its place on screen is known */
    u16 snd, n;               /* that sound; our last number */
    u8 annH, annN, making, sndT;
} s_wd;
/* its rings: no heap of their own (the coordinator 27/12, l41: HMC's heap), in what the link runtime leaves of its
   block (mods/wireless_session.cpp: CoopRuntime in the Download-Play WFS work, unused since VS and Download Play
   went; never cleared past CoopRuntime there, zero from the boot, no one else's) */
typedef struct CoopWdRings {
    u32 ann[COOP_WDYN_ANN];   /* ours to tell, from annH: its wid | its maker's << 16 */
    u32 gone[COOP_WDYN_GONE]; /* a DESPAWN's copy: its wid | frames left << 16 (0: free) */
    u8 pend[4][10];           /* by sender: its SPAWN (wid, args), till its PLACE */
} CoopWdRings;
extern u8 g_wfs_work[0x2b80]; /* (WFSWork, engine/file/file_share_table.h: its size checked there) */
typedef char CoopWdRingsFit[sizeof(CoopRuntime) + sizeof(CoopWdRings) <= sizeof(g_wfs_work) ? 1 : -1];
#define s_wdr (*(CoopWdRings *)(g_wfs_work + sizeof(CoopRuntime)))

/* the line of a child (0: not shared): the resident ones, then the loaded level's packages' (read at each use) */
static const CoopWorldDyn *coop_wdyn_in(const CoopWorldDyn *l, u32 prof, u32 param) {
    for (; l != 0 && l->profile != 0; l++)
        if (l->profile == prof && (param & l->pmask) == l->pval)
            return l;
    return 0;
}
static const CoopWorldDyn *coop_wdyn_line(u32 prof, u32 param) {
    const CoopWorldDyn *l = coop_wdyn_in(s_coop_world_dyn, prof, param);
    int k, n = l != 0 ? 0 : coop_world_lv_pkgs();
    for (k = 0; k < n && l == 0; k++)
        if (s_lv_pkg[k]->tab != 0)
            l = coop_wdyn_in(s_lv_pkg[k]->tab->dyn, prof, param);
    return l;
}
/* its maker: coop_world_parent_set's, else the actor whose process runs (its node's owner, an actor: group 2) */
static dActor_c *coop_wdyn_parent(void) {
    const u8 *n = (const u8 *)g_executing_process_node;
    dActor_c *a;
    if (s_wd.parent != 0)
        return s_wd.parent;
    a = n != 0 ? *(dActor_c *const *)(n + 8) : 0;
    if (a != 0 && a->actor_id_value == PROFILE_YOSHI_EGG) /* (WP-K 27/12, B's OK: an egg's coins (pay_out, the eaten one's), its thrower's: a copy pays nothing, WP-Y) */
        a = (dActor_c *)((daYegg_c *)a)->m_player;
    return a != 0 && *((const u8 *)a + 0x12) == 2 ? a : 0;
}
extern "C" void coop_world_parent_set(dActor_c *a) { s_wd.parent = a; }

static void coop_wdyn_ann_out(void); /* (below) */
/* ---- a birth here ---- */
extern "C" int coop_world_dyn_spawn(u32 prof, u32 param, s16 did, u16 *parent) {
    const CoopWorldDyn *l;
    dActor_c *p;
    int aid;
    CoopWid pw;
    if (!s_w.on || s_wd.making || did >= 0 || (l = coop_wdyn_line(prof, param)) == 0 || (l->flags & COOP_WDF_KEEP) ||
        (p = (l->flags & COOP_WDF_OURS) ? (dActor_c *)g_players[0] : coop_wdyn_parent()) == 0)
        return 0; /* (not shared, or the core's own copy) */
    aid = coop_world_aid_of(p); /* (a player's: its console makes it) */
    pw = aid >= 0 ? (CoopWid)COOP_WID_PLY(aid) : coop_world_wid(p);
    if (pw == COOP_WID_NONE && !(l->flags & COOP_WDF_AUTH))
        return 0; /* (its maker is each console's own: so is it) */
    if (aid >= 0 ? aid == (s_w.s.me & 3) : pw == COOP_WID_NONE ? coop_world_am_authority() : coop_world_decides(p)) {
        *parent = pw;
        if (s_wd.annN >= COOP_WDYN_ANN) /* (WP-S 29/12, x158, BOT-S4's wdw.3 2J on l69) the ring full: its oldest told
            now, as the queue has room (each written by its maker: a spray's loop sets each one before the next). An item
            block's 10 coins come in one frame: the 9th and the 10th found it full, no wid, never told, their whole life
            at the breaker's console alone (WDW 3's three blocks; any burst of more than 8 the same) */
            coop_wdyn_ann_out();
        return 3;
    }
    if (l->flags & COOP_WDF_ONE) {
        WDST(2);
        return 1;
    }
    WDST(3);
    return 2;
}
/* (the coordinator 27/12 18:51: the cold code, a birth here, its word, a copy made, in the ITCM: no heap of the
   main arena, the ITCM's autoload source under the .bss; never each frame) */
#pragma section ITCM begin
extern "C" void coop_world_dyn_new(dActor_c *a, u32 param, u16 parent) {
    const CoopWorldDyn *l;
    CoopWid w;
    if (s_wd.annN >= COOP_WDYN_ANN) {
        WDST(7);
        return; /* (no room to tell it: ours alone, as one born before the session) */
    }
    s_wd.n = (u16)((s_wd.n + 1) & 0xfff);
    w = (CoopWid)(COOP_WID_DYN | (s_w.s.me & 3) << 12 | s_wd.n);
    a->m_death_table_id = (s16)w;
    s_wdr.ann[(s_wd.annH + s_wd.annN++) & (COOP_WDYN_ANN - 1)] = w | (u32)parent << 16;
    l = coop_wdyn_line(a->actor_id_value, param);
    if (l != 0 && l->born != 0)
        l->born(a, coop_wdyn_parent(), 0);
}
/* its word: who, from whom (SPAWN), where (PLACE), its class's state now */
static void coop_wdyn_tell(dActor_c *a, u32 e) {
    u8 g[8];
    const CoopWorldClass *c;
    CoopWid w = (CoopWid)e;
    int k;
    coop_w_put16(g, (u32)(a->actor_id_value & 0x1ff) | (u32)((a->m_area_id + 1) & 15) << 9);
    coop_w_put16(g + 2, a->create_param);
    coop_w_put16(g + 4, a->create_param >> 16);
    coop_w_put16(g + 6, e >> 16);
    coop_w_ev(COOP_WEV_SPAWN, w, g);
    for (k = 0; k < 3; k++)
        coop_w_put16(g + 2 * k, (u32)((&a->m_pos.x)[k] >> 12));
    coop_w_put16(g + 6, (u16)a->m_prev_angle.y);
    coop_w_ev(COOP_WEV_PLACE, w, g);
    c = coop_world_class(a->actor_id_value);
    if (c != 0 && c->len != 0 && c->put != 0) {
        u8 d[COOP_WSNAP_MAX];
        c->put(a, d);
        coop_world_snap_now(w, d, c->len);
    }
    WDST(0);
}
#pragma section ITCM end
/* its cleanup: one of ours that goes, its DESPAWN (a net: none when the queue is full). A copy that goes frees its
   DESPAWN's place at once (B 29/12): one ended by its own code (its hit replayed) kept it its whole wait, and in a
   Snufit's bursts the 4 were taken, the next copy ended at its DESPAWN with no puff, before the hit that would have
   ended it (WP-C, BOT-NAV's cotmc.1 2J on l66lean; x67) */
extern "C" void coop_world_dyn_end(dActor_c *a) {
    CoopWid w = (CoopWid)a->m_death_table_id;
    int k;
    for (k = 0; k < COOP_WDYN_GONE; k++)
        if ((u16)s_wdr.gone[k] == w)
            s_wdr.gone[k] = 0;
    if (s_w.on && COOP_WID_IS_DYN(w) && s_w.qn + 1 < COOP_WQ && coop_world_decides(a)) {
        coop_w_ev(COOP_WEV_DESPAWN, w, 0);
        WDST(4);
    }
}

/* ---- a launcher held (HOLD: resident lines); a capped Goomba's copy asleep; a wing feather's pre ---- */
extern "C" void coop_feather_pre(dActor_c *a); /* (G5 29/12, x83: coop_native/actor_fixes.inc) */
extern "C" int coop_world_dyn_hold(const dActor_c *a) {
    const CoopWorldDyn *l;
    if (a->actor_id_value == PROFILE_FEATHER) { /* (G5 29/12, x83) its closest player a Mario, others' touches off */
        coop_feather_pre((dActor_c *)a);
        return 0;
    }
    if (a->actor_id_value == PROFILE_KURIBO) { /* (B 28/12, WP-K's d14) asleep (respawn_if_has_cap's: its id W, c1be59b),
        another console its decider: no update. Its wake is its cap's (get_cap_state: the icon's REAL bit), each
        console's own cap list's (its cap taken or gone there first: the copy its best there), so it woke on one console
        alone and walked off while it slept at its decider's (BOT-S2's hmc.4 4J, l49: 4.5 s at Wario's; b46, l56: its
        jumps' dust 178 at Luigi's alone). Its decider's place, sent awake only, wakes it (w_cap.inc's coop_wkrb_take) */
        if (((const daKrb_c *)a)->m_is_dormant != 1)
            return 0;
        if (s_w.s.F == 3 && coop_world_decides(a)) /* (B 28/12, d14's b45) its sleep told once at each arrival (F: -1
            out of one): a console come into the level after its death has it fresh and awake (coop_wcap_level_in) */
            coop_wkrb_send((dActor_c *)a, 1);
    } else
        for (l = s_coop_world_dyn;; l++) {
            if (!s_w.on || l->profile == 0)
                return 0;
            if ((l->flags & COOP_WDF_HOLD) && a->actor_id_value == l->hprof && (a->create_param & l->pmask) == l->hval)
                break;
        }
    return coop_world_decides(a) ^ 1; /* (its 0 or 1: one tail for both) */
}
extern "C" void coop_world_dyn_hold_mask(u32 *own) {
    const CoopWorldDyn *l;
    for (l = s_coop_world_dyn; l->profile != 0; l++)
        if (l->flags & COOP_WDF_HOLD)
            own[l->hprof >> 5] |= 1u << (l->hprof & 31);
}

/* ---- the word taken (coop_w_play: SPAWN kept by sender till its PLACE) ---- */
#pragma section ITCM begin
static void coop_wdyn_make(const CoopWorldEv *e) {
    const u8 *g = s_wdr.pend[e->from & 3];
    const CoopWorldDyn *l;
    dActor_c *a;
    FxVec3 pos;
    u32 prof = coop_w_get16(g + 2) & 0x1ff, param = coop_w_get16(g + 4) | coop_w_get16(g + 6) << 16;
    CoopWid w = e->wid;
    int k;
    if (coop_w_get16(g) != w || (l = coop_wdyn_line(prof, param)) == 0 || !(l->flags & COOP_WDF_MAKE) || coop_world_find(w) != 0)
        return; /* (its SPAWN not taken: a newcomer's first events; not one to make; here already) */
    if (g_game_heap->v_max_allocatable_size() < COOP_WDYN_ROOM) {
        WDST(6);
        return;
    }
    for (k = 0; k < 3; k++)
        (&pos.x)[k] = (s32)(s16)coop_w_get16(e->arg + 2 * k) << 12;
    s_wd.making = 1;
    a = coop_spawn(prof, param, &pos, 0, (s8)(((g[3] >> 1) & 15) - 1), -1);
    s_wd.making = 0;
    if (a == 0)
        return;
    a->m_death_table_id = (s16)w;
    if (l->flags & COOP_WDF_PLACE)
        a->m_prev_angle.y = (s16)coop_w_get16(e->arg + 6);
    if (l->sfx != 0) { /* (played once it was drawn: its place on screen) */
        s_wd.sndUid = a->unique_id;
        s_wd.snd = l->sfx;
        s_wd.sndT = 2;
    }
    if (l->born != 0) {
        CoopWid pw = (CoopWid)coop_w_get16(g + 8);
        l->born(a, pw >= 0xfff0 && pw <= COOP_WID_PLY(3) ? (dActor_c *)coop_world_player(pw & 3) : coop_world_find(pw), 1);
    }
    WDST(1);
}
#pragma section ITCM end
/* a DESPAWN's copy, past its wait: it goes, unless a player holds it or ours stands on it */
static void coop_wdyn_end_copy(CoopWid w) {
    dActor_c *a = coop_world_find(w);
    const CoopWorldDyn *l;
    int k;
    if (a == 0 || coop_world_pkg_floor() == w)
        return;
    for (k = 0; k < 4; k++)
        if (g_players[k] != 0 && g_players[k]->m_held_obj == a)
            return;
    l = coop_wdyn_line(a->actor_id_value, a->create_param);
    if (l != 0 && l->gone != 0)
        l->gone(a);
    else
        a->mark_for_destruction();
    WDST(5);
}
static void coop_wdyn_despawn_in(CoopWid w) {
    const CoopWorldDyn *l;
    dActor_c *a = coop_world_find(w);
    int k;
    if (a == 0)
        return;
    l = coop_wdyn_line(a->actor_id_value, a->create_param);
    for (k = 0; k < COOP_WDYN_GONE; k++)
        if (s_wdr.gone[k] == 0) {
            s_wdr.gone[k] = w | (u32)(l != 0 && l->wait != 0 ? l->wait : 30) << 16;
            return;
        }
    coop_wdyn_end_copy(w); /* (no room to wait: now) */
}

/* our births' words, oldest first, as the queue has room: each frame, and at a birth that finds the ring full.
   (B 29/12, x198) never with the world off: coop_world_send takes nothing then, and a word taken from the ring is gone.
   coop_w_alone_born runs at the world's start before s_w.on (coop_world_frame): x181's drain there lost the first 8
   items born alone (their wids given, never told: a friend come to a block's 10 coins saw 2); kept, they go out at
   this frame's coop_wdyn_frame, the 9th and 10th ours alone (WDST(7)), as before x181 */
static void coop_wdyn_ann_out(void) {
    while (s_wd.annN != 0 && s_w.on && s_w.qn + 3 < COOP_WQ) {
        u32 e = s_wdr.ann[s_wd.annH];
        dActor_c *a = coop_world_find((CoopWid)e);
        s_wd.annH = (u8)((s_wd.annH + 1) & (COOP_WDYN_ANN - 1));
        s_wd.annN--;
        if (a != 0) /* (gone before its word: it was only here, a frame) */
            coop_wdyn_tell(a, e);
    }
}
/* ---- each frame, after the scan (coop_world_frame) ---- */
static void coop_wdyn_frame(void) {
    int k;
    coop_wdyn_ann_out();
    for (k = 0; k < COOP_WDYN_GONE; k++) { /* the DESPAWNs' copies still here */
        u32 g = s_wdr.gone[k];
        if (g == 0)
            continue;
        if (g >= 0x20000) {
            s_wdr.gone[k] = g - 0x10000;
            continue;
        }
        s_wdr.gone[k] = 0;
        coop_wdyn_end_copy((CoopWid)g);
    }
    if (s_wd.sndT != 0 && --s_wd.sndT == 0) {
        dActor_c *a = (dActor_c *)dActor_c::find_with_id(s_wd.sndUid);
        if (a != 0)
            play_bank3_sound_at_position(s_wd.snd, &a->m_cam_space_pos);
    }
}
/* the session over: its births' words with it; our numbers go on (a level's start too, coop_w_level: one who left
   and came back within a bomb's life never meets an old wid of ours again, G7a 27/12) */
static void coop_wdyn_end(void) {
    u16 n = s_wd.n;
    MI_CpuClear8(&s_wd, sizeof(s_wd));
    MI_CpuClear8(&s_wdr, sizeof(s_wdr));
    s_wd.n = n;
}
/* (WP-S 28/12, WP-H's st12 on l61) one of ours or a copy, its word again (SPAWN, PLACE, first snapshot) for a member
   new here: its maker gone from the level left our copy (a session's end keeps the copies) and came back to none;
   one who has it takes nothing (coop_wdyn_make: here already). No maker (no parent: no count's -1 there). By: its
   SPAWN's maker, its low 16 bits (WP-K 29/12, x136's point 3: coop_w_alone_born's, its own wid, a retold item) */
#pragma dont_inline on
static void coop_wdyn_retell(dActor_c *a, u32 by) {
    int k;
    for (k = 0; k < COOP_WDYN_GONE; k++) /* (B 29/12: a copy waiting out its DESPAWN is not told again: the newcomer's
                                             copy would never hear that DESPAWN, a ghost item for good) */
        if ((u16)s_wdr.gone[k] == (u16)a->m_death_table_id)
            return;
    if (s_wd.annN < COOP_WDYN_ANN)
        s_wdr.ann[(s_wd.annH + s_wd.annN++) & (COOP_WDYN_ANN - 1)] = (u16)a->m_death_table_id | by << 16;
}
#pragma dont_inline reset
extern "C" void coop_world_dyn_retell(dActor_c *a) { coop_wdyn_retell(a, (u32)-1); } /* (COOP_WID_NONE: its low 16 bits) */
