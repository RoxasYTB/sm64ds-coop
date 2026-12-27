/* coop_world.cpp's part (B, CORE-API.md §11, lots/b-dyn.md): the objects born in play.
   One console makes each: the decider of its maker (coop_world_parent_set's, else the actor whose code
   runs), at once with its retail code; it gets its wid (COOP_WID_DYN | our aid << 12 | n, in its
   m_death_table_id) and its word goes out the next frame, once its maker wrote in it: COOP_WEV_SPAWN,
   COOP_WEV_PLACE and its class's first snapshot. The others never make it with their own code (its line's
   ONE, DEAD or HOLD: coop_native's coop_spawn, coop_before_init, coop_sync_cull); their copy is made here at
   the PLACE (MAKE), with the same wid. A copy ends by its own code (the HIT replayed: cc.inc); its decider's
   DESPAWN is the net. A member who comes is told again the ones still alive. Thumb, as the core. */
#if COOP_DEBUG
u32 g_coop_wdyn_st[8]; /* (lab, /api/mem) 0 births told 1 copies made 2 spawns given 0 (ONE) 3 born dead (DEAD)
                          4 DESPAWN out 5 copies ended by a DESPAWN 6 copies not made (heap) 7 told again (newcomer) */
#define WDST(i) (g_coop_wdyn_st[i]++)
#else
#define WDST(i) ((void)0)
#endif
#define COOP_WDYN_ANN 12      /* births to tell (each waits for the queue's room: two events) */
#define COOP_WDYN_OWNS 8      /* born objects another than their maker decides (claims, handovers) */
#define COOP_WDYN_GONE 4      /* DESPAWNs whose copy lives on here, for its line's wait */
#define COOP_WDYN_ROOM 0x2400 /* the actors' heap's largest block a copy needs (WP-Y's room, 9 KB): none made under it */
#define COOP_WDYN_REAN 48     /* actors looked at a frame, telling a newcomer */
#define COOP_WID_MAKER(w) ((u8)(((w) >> 12) & 3))
extern "C" dActor_c *coop_spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos, const Vector316 *rot, s8 areaID,
                                s16 death_table_id); /* (coop_native/title.inc: dActor_c::spawn's body) */
extern void *g_executing_process_node; /* (actor_core.cpp) the process whose code runs */
#include "coop_world/dyn.inc"
u8 g_coop_wdyn_dead;
static struct {
    struct { u16 w, parent; u32 param; } ann[COOP_WDYN_ANN]; /* ours to tell, oldest first */
    struct { u16 w; u8 aid, pad; } own[COOP_WDYN_OWNS];
    struct { u16 w; s16 left; } gone[COOP_WDYN_GONE];
    struct { u16 w; u8 arg[8]; u8 pad[2]; } pend[4];       /* by sender: its SPAWN, till its PLACE */
    dActor_c *parent;    /* coop_world_parent_set's (0 each frame) */
    u32 sndUid;          /* a copy whose sound plays once its place on screen is known */
    s32 at[3];           /* the PLACE of the copy made now (coop_world_dyn_at) */
    s16 atAng;
    u16 snd, n, rean;    /* that sound; our last number; telling a newcomer: its next actor + 1 (0: no) */
    u8 annN, ownN, making, sndT;
} s_wd;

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
    return a != 0 && *((const u8 *)a + 0x12) == 2 ? a : 0;
}
extern "C" void coop_world_parent_set(dActor_c *a) { s_wd.parent = a; }
extern "C" s16 coop_world_dyn_at(s32 *xyz) {
    xyz[0] = s_wd.at[0]; xyz[1] = s_wd.at[1]; xyz[2] = s_wd.at[2];
    return s_wd.atAng;
}

/* ---- who decides one: its maker, unless it changed hands (s_wd.own) ---- */
static int coop_wdyn_own_at(CoopWid w) {
    int k;
    for (k = 0; k < s_wd.ownN; k++)
        if (s_wd.own[k].w == w)
            return k;
    return -1;
}
static u8 coop_wdyn_owner(CoopWid w) {
    int k = coop_wdyn_own_at(w);
    return k >= 0 ? s_wd.own[k].aid : COOP_WID_MAKER(w);
}
static void coop_wdyn_set_owner(CoopWid w, u8 aid) {
    int k = coop_wdyn_own_at(w);
    if (k < 0) {
        if (aid == COOP_WID_MAKER(w))
            return;
        k = s_wd.ownN < COOP_WDYN_OWNS ? s_wd.ownN++ : (int)((u32)s_w.s.F & (COOP_WDYN_OWNS - 1));
        s_wd.own[k].w = w;
    }
    s_wd.own[k].aid = aid;
}

/* ---- a birth here ---- */
extern "C" int coop_world_dyn_spawn(u32 prof, u32 param, s16 did, u16 *parent) {
    const CoopWorldDyn *l;
    dActor_c *p;
    CoopWid pw;
    if (!s_w.on || s_wd.making || did >= 0 || (l = coop_wdyn_line(prof, param)) == 0 || (l->flags & COOP_WDF_KEEP) ||
        (p = coop_wdyn_parent()) == 0)
        return 0; /* (not shared, or the core's own copy) */
    if (p->actor_id_value == PROFILE_PLAYER) {
        int aid = coop_world_aid_of(p);
        if (aid < 0)
            return 0;
        pw = (CoopWid)COOP_WID_PLY(aid);
        if (aid == (s_w.s.me & 3))
            goto ours;
    } else {
        pw = coop_world_wid(p);
        if (pw == COOP_WID_NONE)
            return 0; /* (its maker is each console's own: so is it) */
        if (coop_world_decides(p))
            goto ours;
    }
    if (l->flags & COOP_WDF_ONE) {
        WDST(2);
        return 1;
    }
    WDST(3);
    return 2;
ours:
    *parent = pw;
    return 3;
}
static CoopWid coop_wdyn_next(void) { /* (one no live object has here) */
    int k;
    for (k = 0; k < 8; k++) {
        CoopWid w;
        s_wd.n = (u16)((s_wd.n + 1) & 0xfff);
        w = (CoopWid)(COOP_WID_DYN | (s_w.s.me & 3) << 12 | s_wd.n);
        if (coop_world_find(w) == 0)
            return w;
    }
    return COOP_WID_NONE;
}
static void coop_wdyn_push(CoopWid w, u16 parent, u32 param) {
    s_wd.ann[s_wd.annN].w = w;
    s_wd.ann[s_wd.annN].parent = parent;
    s_wd.ann[s_wd.annN++].param = param;
}
extern "C" void coop_world_dyn_new(dActor_c *a, u32 param, u16 parent) {
    const CoopWorldDyn *l;
    CoopWid w;
    if (s_wd.annN >= COOP_WDYN_ANN || (w = coop_wdyn_next()) == COOP_WID_NONE)
        return; /* (no room to tell it: ours alone, as one born before the session) */
    a->m_death_table_id = (s16)w;
    coop_wdyn_push(w, parent, param);
    l = coop_wdyn_line(a->actor_id_value, param);
    if (l != 0 && l->born != 0)
        l->born(a, coop_wdyn_parent(), 0);
}
/* its word: who, from whom (SPAWN), where (PLACE), its class's state now */
static void coop_wdyn_tell(dActor_c *a, CoopWid w, u16 parent, u32 param) {
    u8 g[8];
    const CoopWorldClass *c;
    coop_w_put16(g, (u32)(a->actor_id_value & 0x1ff) | (u32)((a->m_area_id + 1) & 15) << 9);
    coop_w_put16(g + 2, param);
    coop_w_put16(g + 4, param >> 16);
    coop_w_put16(g + 6, parent);
    coop_w_ev(COOP_WEV_SPAWN, w, g);
    coop_w_put16(g, (u32)(a->m_pos.x >> 12));
    coop_w_put16(g + 2, (u32)(a->m_pos.y >> 12));
    coop_w_put16(g + 4, (u32)(a->m_pos.z >> 12));
    coop_w_put16(g + 6, (u16)a->m_prev_angle.y);
    coop_w_ev(COOP_WEV_PLACE, w, g);
    c = coop_world_class(a->actor_id_value);
    if (c != 0 && c->len != 0 && c->put != 0) {
        u8 d[COOP_WSNAP_MAX];
        c->put(a, d);
        coop_world_snap_now(w, d, c->len);
    }
}
/* its cleanup: one of ours that goes, its DESPAWN (a net: none when the queue is full) */
extern "C" void coop_world_dyn_end(dActor_c *a) {
    CoopWid w = (CoopWid)a->m_death_table_id;
    if (!s_w.on || !COOP_WID_IS_DYN(w) || a->actor_id_value == PROFILE_PLAYER || s_w.qn + 1 >= COOP_WQ ||
        !coop_world_decides(a))
        return;
    coop_w_ev(COOP_WEV_DESPAWN, w, 0);
    WDST(4);
}

/* ---- a launcher held (HOLD: resident lines) ---- */
extern "C" int coop_world_dyn_hold(const dActor_c *a) {
    const CoopWorldDyn *l;
    if (!s_w.on)
        return 0;
    for (l = s_coop_world_dyn; l->profile != 0; l++)
        if ((l->flags & COOP_WDF_HOLD) && a->actor_id_value == l->hprof && (a->create_param & l->pmask) == l->hval)
            return !coop_world_decides(a);
    return 0;
}
extern "C" void coop_world_dyn_hold_mask(u32 *own) {
    const CoopWorldDyn *l;
    for (l = s_coop_world_dyn; l->profile != 0; l++)
        if ((l->flags & COOP_WDF_HOLD) && l->hprof < 384)
            own[l->hprof >> 5] |= 1u << (l->hprof & 31);
}

/* ---- the word taken ---- */
static void coop_wdyn_make(const CoopWorldEv *e) {
    const u8 *g = s_wd.pend[e->from & 3].arg;
    const CoopWorldDyn *l;
    CoopWorldEv sp;
    dActor_c *a, *par = 0;
    u32 prof = coop_w_get16(g) & 0x1ff, param = coop_w_get16(g + 2) | coop_w_get16(g + 4) << 16;
    CoopWid w = e->wid, pw = (CoopWid)coop_w_get16(g + 6);
    if (s_wd.pend[e->from & 3].w != w)
        return; /* (its SPAWN not taken: a newcomer's first events) */
    s_wd.pend[e->from & 3].w = 0;
    l = coop_wdyn_line(prof, param);
    if (l == 0 || !(l->flags & COOP_WDF_MAKE) || coop_world_find(w) != 0)
        return; /* (not ours to make, or here already: told again for a newcomer) */
    if (g_game_heap->v_max_allocatable_size() < COOP_WDYN_ROOM) {
        WDST(6); /* (no copy: not till it is told again) */
        return;
    }
    s_wd.at[0] = (s32)(s16)coop_w_get16(e->arg) << 12;
    s_wd.at[1] = (s32)(s16)coop_w_get16(e->arg + 2) << 12;
    s_wd.at[2] = (s32)(s16)coop_w_get16(e->arg + 4) << 12;
    s_wd.atAng = (s16)coop_w_get16(e->arg + 6);
    if (pw >= 0xfff0 && pw <= COOP_WID_PLY(3))
        par = (dActor_c *)coop_world_player(pw & 3);
    else if (pw != COOP_WID_NONE)
        par = coop_world_find(pw);
    s_wd.making = 1;
    if (l->make != 0) {
        sp.type = COOP_WEV_SPAWN;
        sp.from = e->from;
        sp.wid = w;
        MI_CpuCopy8(g, sp.arg, 8);
        a = l->make(par, &sp);
    } else {
        a = coop_spawn(prof, param, (const FxVec3 *)(const void *)s_wd.at, 0, (s8)(((g[1] >> 1) & 15) - 1), -1);
    }
    s_wd.making = 0;
    if (a == 0)
        return;
    a->m_death_table_id = (s16)w;
    if (l->flags & COOP_WDF_PLACE)
        a->m_prev_angle.y = s_wd.atAng;
    if (l->sfx != 0) { /* (played once it was drawn: its place on screen) */
        s_wd.sndUid = a->unique_id;
        s_wd.snd = l->sfx;
        s_wd.sndT = 2;
    }
    if (l->born != 0)
        l->born(a, par, 1);
    WDST(1);
}
/* its decider's DESPAWN: a copy here gets its line's wait to end by its own code */
static int coop_wdyn_kept(const dActor_c *a, CoopWid w) { /* (a player holds it or stands on it: never taken from it) */
    int k;
    for (k = 0; k < 4; k++)
        if ((g_players[k] != 0 && g_players[k]->m_held_obj == a) || (s_w.pup[k].on && s_w.pup[k].floorWid == w))
            return 1;
    return coop_world_pkg_floor() == w;
}
static void coop_wdyn_end_copy(dActor_c *a, CoopWid w) {
    const CoopWorldDyn *l = coop_wdyn_line(a->actor_id_value, a->create_param);
    if (coop_wdyn_kept(a, w))
        return;
    if (l != 0 && l->gone != 0)
        l->gone(a);
    else
        a->mark_for_destruction();
    WDST(5);
}
static void coop_wdyn_despawn_in(CoopWid w) {
    dActor_c *a = coop_world_find(w);
    const CoopWorldDyn *l;
    int k;
    if (a == 0)
        return;
    for (k = 0; k < COOP_WDYN_GONE && s_wd.gone[k].w != 0; k++)
        ;
    if (k == COOP_WDYN_GONE) {
        coop_wdyn_end_copy(a, w); /* (no room to wait: now) */
        return;
    }
    l = coop_wdyn_line(a->actor_id_value, a->create_param);
    s_wd.gone[k].w = w;
    s_wd.gone[k].left = (s16)(l != 0 && l->wait != 0 ? l->wait : 30);
}
/* (coop_w_play) SPAWN, PLACE, DESPAWN: 1 it was one */
static int coop_wdyn_play(const CoopWorldEv *e) {
    if (e->type == COOP_WEV_SPAWN) {
        s_wd.pend[e->from & 3].w = e->wid;
        MI_CpuCopy8(e->arg, s_wd.pend[e->from & 3].arg, 8);
    } else if (e->type == COOP_WEV_PLACE) {
        coop_wdyn_make(e);
    } else if (e->type == COOP_WEV_DESPAWN) {
        coop_wdyn_despawn_in(e->wid);
    } else {
        return 0;
    }
    return 1;
}

/* ---- each frame, after the scan (coop_world_frame) ---- */
static void coop_wdyn_frame(void) {
    u8 me = (u8)(s_w.s.me & 3);
    int k;
    while (s_wd.annN > 0 && s_w.qn + 3 < COOP_WQ) { /* (our births, oldest first, as the queue has room) */
        CoopWid w = s_wd.ann[0].w;
        u16 pw = s_wd.ann[0].parent;
        u32 param = s_wd.ann[0].param;
        dActor_c *a = coop_world_find(w);
        s_wd.annN--;
        for (k = 0; k < s_wd.annN; k++)
            s_wd.ann[k] = s_wd.ann[k + 1];
        if (a == 0)
            continue; /* (gone before its word: it was only here, a frame) */
        coop_wdyn_tell(a, w, pw, param);
        if (coop_world_owner(w) == me && COOP_WID_MAKER(w) != me)
            coop_w_ev(COOP_WEV_OWN, w, &me); /* (ours now, not its maker's: a newcomer told) */
        WDST(0);
    }
    if (s_wd.rean != 0) { /* a newcomer: the born ones we decide, told again a few a frame */
        dActor_c *a = dActor_c::next_after(0);
        int pos = 0, n = 0;
        for (; a != 0 && pos < s_wd.rean - 1; pos++)
            a = dActor_c::next_after(a);
        for (; a != 0 && n < COOP_WDYN_REAN && s_wd.annN < COOP_WDYN_ANN; n++, pos++, a = dActor_c::next_after(a))
            if (COOP_WID_IS_DYN((u16)a->m_death_table_id) && a->actor_id_value != PROFILE_PLAYER && !a->should_be_killed &&
                coop_world_decides(a)) {
                coop_wdyn_push((CoopWid)a->m_death_table_id, COOP_WID_NONE, a->create_param);
                WDST(7);
            }
        s_wd.rean = a == 0 ? 0 : (u16)(pos + 1);
    }
    for (k = 0; k < COOP_WDYN_GONE; k++) /* the DESPAWNs' copies still here */
        if (s_wd.gone[k].w != 0 && --s_wd.gone[k].left <= 0) {
            dActor_c *a = coop_world_find(s_wd.gone[k].w);
            if (a != 0)
                coop_wdyn_end_copy(a, s_wd.gone[k].w);
            s_wd.gone[k].w = 0;
        }
    if (s_wd.snd != 0 && --s_wd.sndT == 0) {
        dActor_c *a = (dActor_c *)dActor_c::find_with_id(s_wd.sndUid);
        if (a != 0)
            play_bank3_sound_at_position(s_wd.snd, &a->m_cam_space_pos);
        s_wd.snd = 0;
    }
}
/* the session over (its words with it), or its members changed */
static void coop_wdyn_end(void) {
    u16 n = (u16)s_w.clock; /* (the next session's numbers from the level's clock: none of before's) */
    MI_CpuClear8(&s_wd, sizeof(s_wd));
    s_wd.n = n;
}
static void coop_wdyn_members(u8 ch, u8 add) {
    int k;
    for (k = 0; k < s_wd.ownN; k++)
        if (s_wd.own[k].aid < 4 && ((ch >> s_wd.own[k].aid) & 1))
            s_wd.own[k].aid = COOP_AID_NONE; /* (what one that left decided: the authority's) */
    if (add & 15)
        s_wd.rean = 1;
}
