/* coop_world/w_wpl.inc's part (WP-L, its variant WPL_USE_CORE): one copy
   for each level that has its platforms, in that level's overlay
   (CORE-API.md §10): that level's classes (their put, take and want), its
   table, its package; who decides, the wrapped callback, the snapshots'
   turn and the easing are the resident core's (w_wpl_core.inc, which says
   how). Included inside a level's section (#pragma section coop_lvNN
   begin) with WPL_SFX naming that copy, WPL_LEVEL its SUBLEVEL_*, WPL_PKG
   its CoopLvPkg's name and WPL_HAS_<kind> the kinds the level has
   (WPL_HAS_HMLOG: TTM's log); nothing const (its tables are loaded with the
   overlay). */

#if defined(WPL_HAS_GURA) || defined(WPL_HAS_FLOAT) || defined(WPL_HAS_BLOCK) || defined(WPL_HAS_AMI)
#define WPL_HOLD_ON
/* ---- a ridden platform another console decides: its rider here is a
   puppet, which calls no stood_on (G6's rule), so its retail code would
   let it level out, rise or stop sinking between two of its decider's
   snapshots (the core's scan comes back to it every 8 to 20 frames, by
   the level's actors); its decider's ridden state held instead, each
   frame (wpl_lvframe, before the stage runs), WPL_HOLD frames at most
   from its last snapshot that said ridden: a tilting platform's target, a
   raft's sinking, a board's rider (its decider's player: it sinks, bobs
   and tilts as there), a net lift's. ---- */
#define WPL_HOLD 48 /* frames (two scan rounds of JRB's, and the way) */
#define WPL_HMAX 3  /* platforms held at once: one under each other player */
static struct {
    dActor_c *a;
    CoopWid w;
    u16 prof;
    u16 F;  /* its snapshot's frame (the session's) */
    u16 in; /* our frames in the level then */
} WPL_F(s_wpl_hold)[WPL_HMAX];
/* (a held kind's take) a's snapshot, age frames old, says ridden or not */
static void WPL_F(wpl_keep)(dActor_c *a, s32 age, int ridden) {
    int k, f = WPL_HMAX;
    for (k = 0; k < WPL_HMAX && WPL_F(s_wpl_hold)[k].a != a; k++)
        if (f == WPL_HMAX && WPL_F(s_wpl_hold)[k].a == 0)
            f = k;
    if (k == WPL_HMAX)
        k = f;
    if (k == WPL_HMAX)
        return; /* (all held: this one waits for a place) */
    if (!ridden) {
        WPL_F(s_wpl_hold)[k].a = 0;
        return;
    }
    WPL_F(s_wpl_hold)[k].a = a;
    WPL_F(s_wpl_hold)[k].w = coop_world_wid(a);
    WPL_F(s_wpl_hold)[k].prof = a->actor_id_value;
    WPL_F(s_wpl_hold)[k].F = (u16)(s_w.s.F - age);
    WPL_F(s_wpl_hold)[k].in = s_w.inLvl;
}
#endif

#ifdef WPL_HAS_GURA
/* ---- the tilting platforms (daObjGuragura_c: FL_GURA in LLL and the
   Goomboss's and Chief Chilly's courses, KM2_GURA in BFS): each frame its
   tilt (a quaternion) goes a tenth of the way to its target, toward its
   rider; 10 frames after its last rider the target is level again. Its
   decider's snapshot: x and z of its tilt and of its target (y is 0, w
   comes back from them), the frames its target holds; the others play
   the frames it is old as its behavior would. ---- */
#define WPL_GURA_SNAP 9
#define WPL_GURA_ON 10 /* (the frames its target holds after a stand: OBJ_GURAGURA_TILT_TOWARD_SETTLE_DELAY_FRAMES) */
static s32 WPL_F(wpl_qw)(s32 x, s32 z) {
    s32 s = FX32_ONE - wpl_mul(x, x) - wpl_mul(z, z);
    return s > 0 ? FX_Sqrt(s) : 0;
}
static void WPL_F(wpl_gura_put)(const dActor_c *a, u8 *d) {
    const daObjGuragura_c *g = (const daObjGuragura_c *)a;
    coop_w_put16(d, (u32)g->m_tilt[0]);
    coop_w_put16(d + 2, (u32)g->m_tilt[2]);
    coop_w_put16(d + 4, (u32)g->m_tilt_target[0]);
    coop_w_put16(d + 6, (u32)g->m_tilt_target[2]);
    d[8] = g->m_settle_delay;
}
static void WPL_F(wpl_gura_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjGuragura_c *g = (daObjGuragura_c *)a;
    s32 q[4], t[4], k, s = d[8], e;
    int r = s >= WPL_GURA_ON - 1; /* (ridden when it was sent: its rider's stand sets it each frame) */
    q[0] = wpl_s16(d); q[1] = 0; q[2] = wpl_s16(d + 2); q[3] = WPL_F(wpl_qw)(q[0], q[2]);
    t[0] = wpl_s16(d + 4); t[1] = 0; t[2] = wpl_s16(d + 6); t[3] = WPL_F(wpl_qw)(t[0], t[2]);
    age = wpl_age(age, 8);
    WPL_F(wpl_keep)(a, age, r);
    for (k = 0; k < age; k++) { /* (its frames since: daObjGuragura_c::behavior's; ridden, its target held) */
        if (s > 0 && !r)
            s--;
        if (s == 0) {
            t[0] = t[1] = t[2] = 0;
            t[3] = FX32_ONE;
        }
        quaternion_s_lerp((int *)q, (int *)t, 0x199, (int *)q);
    }
    for (k = 0; k < 4; k++) { /* three quarters of the gap now */
        e = q[k] - g->m_tilt[k];
        g->m_tilt[k] += e - (e >> 2);
        g->m_tilt_target[k] = t[k];
    }
    quaternion_normalize((int *)g->m_tilt);
    g->m_settle_delay = (u8)(r ? WPL_GURA_ON : s);
    WPL_ST(8);
}
static int WPL_F(wpl_gura_want)(const dActor_c *a) {
    const daObjGuragura_c *g = (const daObjGuragura_c *)a;
    return wpl_want(a, g->m_settle_delay != 0,
                           g->m_settle_delay != 0 || coop_w_abs(g->m_tilt[0]) + coop_w_abs(g->m_tilt[2]) > 8);
}
#endif

#if defined(WPL_HAS_FLOAT) || defined(WPL_HAS_AMI)
#define WPL_BOB_STEP 0x0a00 /* (a bob's step a frame at its sink: float boards and net lifts alike) */
/* (a board's or a net lift's take) its sink age frames after its snapshot
   (units: 5 a frame down to its 40 with a rider, back up to 0 without);
   *ph, its bob's phase, stepped on each of those frames at its sink (the
   one it gets there included: ApproachLinear's nonzero) */
static s32 WPL_F(wpl_sink)(s32 s, int on, s32 age, s16 *ph) {
    s32 t = on ? -40 : 0, d = s > t ? s - t : t - s, n = (d + 4) / 5;
    if (age < n)
        return s > t ? s - 5 * age : s + 5 * age;
    *ph = (s16)(*ph + WPL_BOB_STEP * (n > 0 ? age - n + 1 : age));
    return t;
}
#endif

#ifdef WPL_HAS_FLOAT
/* ---- the rafts that float (daObjFloatBoard_c: WC_OBJ01 and WC_OBJ06 in
   WDW, KI_ITA in JRB): a rider sinks one 40 units (5 a frame) and tilts it
   toward where it stands (0xc0 a frame); it bobs at its sink and rides the
   water (WDW's: the level's water height). Its decider's snapshot: its
   tilt (x, z), its sink (units), its bob's phase, whether a rider is on
   it. ---- */
#define WPL_FLOAT_SNAP 8
static void WPL_F(wpl_float_put)(const dActor_c *a, u8 *d) {
    const daObjFloatBoard_c *f = (const daObjFloatBoard_c *)a;
    coop_w_put16(d, (u16)a->m_angle.x);
    coop_w_put16(d + 2, (u16)a->m_angle.z);
    d[4] = (u8)(s8)(f->m_sink_offset >> 12);
    coop_w_put16(d + 5, (u16)f->m_bob_phase);
    d[7] = f->m_rider != 0;
}
static void WPL_F(wpl_float_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjFloatBoard_c *f = (daObjFloatBoard_c *)a;
    s32 e;
    s16 ph = (s16)coop_w_get16(d + 5);
    age = wpl_age(age, 30);
    e = (s16)(u16)(coop_w_get16(d) - (u32)(u16)a->m_angle.x);
    a->m_angle.x = (s16)(a->m_angle.x + e - (e >> 2));
    e = (s16)(u16)(coop_w_get16(d + 2) - (u32)(u16)a->m_angle.z);
    a->m_angle.z = (s16)(a->m_angle.z + e - (e >> 2));
    f->m_sink_offset = WPL_F(wpl_sink)((s8)d[4], d[7], age, &ph) << 12;
    f->m_bob_phase = ph;
    f->m_bob_offset = 10 * FX_SinIdx((u16)ph >> 4);
    WPL_F(wpl_keep)(a, age, d[7]);
    WPL_ST(8);
}
static int WPL_F(wpl_float_want)(const dActor_c *a) {
    const daObjFloatBoard_c *f = (const daObjFloatBoard_c *)a;
    return wpl_want(a, f->m_rider != 0, f->m_rider != 0 || f->m_sink_offset != 0 || (a->m_angle.x | a->m_angle.z) != 0);
}
#endif

#if defined(WPL_HAS_LOG) || defined(WPL_HAS_HMLOG)
/* ---- the rolling logs (daObjMaruta_c: FL_MARUTA in LLL, HM_MARUTA in TTM):
   a log rolls along its heading (m_prev_angle.y) from where it rests, by
   its roll speed, which its rider speeds up or slows down by the side it
   stands on; it rolls back home when left. Its decider's snapshot: its
   place along its line (1/8 units), its roll, its roll speed, its hit
   timer; the others carry it on by its speed. ---- */
#define WPL_LOG_SNAP 7
static void WPL_F(wpl_log_put)(const dActor_c *a, u8 *d) {
    const daObjMaruta_c *g = (const daObjMaruta_c *)a;
    u32 i = (u16)g->m_prev_angle.y >> 4;
    s32 t = wpl_mul(g->m_pos.x - g->m_rest_pos.x, FX_SinIdx(i)) + wpl_mul(g->m_pos.z - g->m_rest_pos.z, FX_CosIdx(i));
    coop_w_put16(d, (u32)(t >> 9));
    coop_w_put16(d + 2, (u16)g->m_angle.x);
    coop_w_put16(d + 4, (u16)g->m_roll_ang_vel);
    d[6] = g->m_hit_timer;
}
static void WPL_F(wpl_log_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjMaruta_c *g = (daObjMaruta_c *)a;
    s32 v = wpl_s16(d + 4), t, e;
    u32 i = (u16)g->m_prev_angle.y >> 4;
    age = wpl_age(age, 8);
    t = (wpl_s16(d) + ((v / 64) << 3) * age) << 9; /* (its place now: its speed in units a frame, retail's) */
    wpl_ease(a, g->m_rest_pos.x + wpl_mul(t, FX_SinIdx(i)), g->m_pos.y,
                    g->m_rest_pos.z + wpl_mul(t, FX_CosIdx(i)), 0);
    e = (s16)(u16)(coop_w_get16(d + 2) + (u32)(v * age) - (u32)(u16)g->m_angle.x);
    g->m_angle.x = (s16)(g->m_angle.x + e - (e >> 2));
    g->m_roll_ang_vel = (s16)v;
    g->m_hit_timer = (u8)(d[6] > age ? d[6] - age : 0);
}
static int WPL_F(wpl_log_want)(const dActor_c *a) {
    const daObjMaruta_c *g = (const daObjMaruta_c *)a;
    return wpl_want(a, g->m_hit_timer != 0, g->m_roll_ang_vel != 0 || g->m_hit_timer != 0);
}
#endif

#ifdef WPL_HAS_BLOCK
/* ---- LLL's raft that sinks under its rider (daObjFl_Block_c): 2 units a
   frame down to 200 under its top while ridden, back up when left. Its
   decider's snapshot: its depth, and whether a rider is on it. ---- */
#define WPL_BLOCK_SNAP 2
static void WPL_F(wpl_block_put)(const dActor_c *a, u8 *d) {
    const daObjFl_Block_c *b = (const daObjFl_Block_c *)a;
    s32 n = (b->m_max_pos_y - a->m_pos.y) >> 12; /* (a hair above its top: -1, not 255) */
    d[0] = (u8)(n < 0 ? 0 : n > 200 ? 200 : n);
    d[1] = (u8)WPL_RIDDEN(a);
}
static void WPL_F(wpl_block_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjFl_Block_c *b = (daObjFl_Block_c *)a;
    s32 n = (s32)d[0] + (d[1] ? 2 : -2) * wpl_age(age, 100);
    if (n < 0)
        n = 0;
    if (n > 200)
        n = 200;
    wpl_ease(a, a->m_pos.x, b->m_max_pos_y - (n << 12), a->m_pos.z, 0);
    b->m_had_clsn = d[1];
    WPL_F(wpl_keep)(a, age, d[1]);
}
static int WPL_F(wpl_block_want)(const dActor_c *a) {
    const daObjFl_Block_c *b = (const daObjFl_Block_c *)a;
    int on = WPL_RIDDEN(a);
    return wpl_want(a, on, on || a->m_pos.y != b->m_max_pos_y);
}
#endif

#ifdef WPL_HAS_ARROW
/* ---- WDW's arrow lifts (daObjWc_Obj02_c): a rider sets one off; it goes
   380 units along its arrow (10 a frame, 38 frames), waits 60 frames,
   comes back, waits 60 frames, then waits for a rider again. Its decider's
   snapshot: its state, its run (frames), its wait, its place (units). ---- */
#define WPL_ARROW_SNAP 9
#define WPL_ARROW_RUN 38 /* frames of a run (375 units reached at 10 a frame) */
static void WPL_F(wpl_arrow_put)(const dActor_c *a, u8 *d) {
    const daObjWc_Obj02_c *o = (const daObjWc_Obj02_c *)a;
    d[0] = o->m_state;
    d[1] = (u8)(o->m_travel_dist / (10 << 12));
    d[2] = (u8)(o->m_state_timer > 255 ? 255 : o->m_state_timer);
    coop_w_put16(d + 3, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 5, (u32)(a->m_pos.y >> 12));
    coop_w_put16(d + 7, (u32)(a->m_pos.z >> 12));
}
static void WPL_F(wpl_arrow_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjWc_Obj02_c *o = (daObjWc_Obj02_c *)a;
    s32 tx = wpl_s16(d + 3) << 12, ty = wpl_s16(d + 5) << 12, tz = wpl_s16(d + 7) << 12;
    s32 run = d[1], wait = d[2], n;
    int st = d[0], same = st == o->m_state;
    if (st > 4)
        return;
    age = wpl_age(age, 30);
    if (!same) { /* another leg: its heading too (out in states 0 to 2, back in 3 and 4) */
        s16 out = (s16)(o->m_state >= 3 ? a->m_prev_angle.y + 0x8000 : a->m_prev_angle.y);
        a->m_prev_angle.y = (s16)(st >= 3 ? out + 0x8000 : out);
        o->m_state = (u8)st;
    } else if (st == 1 || st == 3) { /* on its way: carried on by its frames, up to its run's end */
        n = WPL_ARROW_RUN - 1 - run;
        n = age < n ? age : n > 0 ? n : 0;
        tx += a->m_speed.x * n;
        tz += a->m_speed.z * n;
        run += n;
    } else if (st == 2 || st == 4) {
        wait = wait + age < 60 ? wait + age : 60;
    }
    o->m_travel_dist = run * (10 << 12);
    o->m_state_timer = (u16)wait;
    wpl_ease(a, tx, ty, tz, !same);
}
static int WPL_F(wpl_arrow_want)(const dActor_c *a) {
    const daObjWc_Obj02_c *o = (const daObjWc_Obj02_c *)a;
    return wpl_want(a, o->m_state, o->m_state != 0 && WPL_RIDDEN(a));
}
#endif

#ifdef WPL_HAS_CAGE
/* ---- WDW's cage lifts (daObjWc_Obj05_c): a rider stepping on sets one
   off: down 2600 units (20 a frame), 110 frames at the bottom, back up (10
   a frame), then it waits for a rider stepping on again; one stays parked.
   Its decider's snapshot: its state and whether a rider was on it, its
   depth (units), its wait at the bottom. ---- */
#define WPL_CAGE_SNAP 4
static void WPL_F(wpl_cage_put)(const dActor_c *a, u8 *d) {
    const daObjWc_Obj05_c *c = (const daObjWc_Obj05_c *)a;
    d[0] = (u8)(c->m_state | (c->m_prev_player_on_top ? 0x80 : 0));
    coop_w_put16(d + 1, (u32)((c->m_rest_pos_y - a->m_pos.y) >> 12));
    d[3] = (u8)(c->m_dwell_timer > 255 ? 255 : c->m_dwell_timer);
}
static void WPL_F(wpl_cage_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjWc_Obj05_c *c = (daObjWc_Obj05_c *)a;
    s32 st = d[0] & 0x7f, deep = wpl_s16(d + 1), dw = d[3];
    int same = st == c->m_state;
    if (st > 3)
        return;
    if (deep < 0) /* (a hair above its rest: -1, not 65535) */
        deep = 0;
    age = wpl_age(age, 30);
    if (same && st == 1) { /* (going down: carried on) */
        deep += 20 * age;
        if (deep > 2600)
            deep = 2600;
    } else if (same && st == 2) { /* (at the bottom 110 frames, then up) */
        dw += age;
        if (dw > 110) {
            deep -= 10 * (dw - 110);
            dw = 110;
            if (deep < 0)
                deep = 0;
        }
    }
    c->m_state = (u8)st;
    c->m_prev_player_on_top = (u8)(d[0] >> 7);
    c->m_dwell_timer = (u16)dw;
    wpl_ease(a, a->m_pos.x, c->m_rest_pos_y - (deep << 12), a->m_pos.z, !same);
}
static int WPL_F(wpl_cage_want)(const dActor_c *a) {
    const daObjWc_Obj05_c *c = (const daObjWc_Obj05_c *)a;
    return c->m_state != 3 && wpl_want(a, c->m_state, (c->m_state == 1 || c->m_state == 2) && WPL_RIDDEN(a)); /* (3:
               parked, its param's bit 0: it never moves) */
}
#endif

#if defined(WPL_HAS_AMI) || defined(WPL_HAS_LINE)
/* node i of a path of n (clamped to it) */
static void WPL_F(wpl_node)(const PathRef *r, s32 n, s32 i, FxVec3 *v) {
    if (i >= n)
        i = n - 1;
    if (i < 0)
        i = 0;
    r->get_node(*v, (unsigned)i);
}
#endif

#ifdef WPL_HAS_AMI
/* ---- the net lifts of LLL and Chief Chilly's course (daObjFl_Amilift_c):
   node to node along its path (up to 10 units a frame, slower near each)
   and back; one waits for a rider (20 frames on it), the others run on
   once a rider set them off; a rider sinks it 40 units (5 a frame), it
   bobs at its sink. Its decider's snapshot: its state (and whether a rider
   is on it), its node, its speed (half units), its frames in that state,
   its place (x, z units), its sink, its bob's phase; sent even far from
   every other player (COOP_WCF_ALWAYS): one that runs on its own from the
   level's start (param bit 8: LLL's on path 0, did 2, and Chief Chilly's
   course's) ran on each console from its own entry in the level, two copies
   at two moments of the same legs with nobody within COOP_WNEAR (G12's
   scanner, l34lean 2J, 27/12: 500 apart, both players at the start,
   11 000 away); and a rider far from the others rode a lift that moved on
   its console alone. ---- */
#define WPL_AMI_SNAP 11
static void WPL_F(wpl_ami_put)(const dActor_c *a, u8 *d) {
    const daObjFl_Amilift_c *L = (const daObjFl_Amilift_c *)a;
    d[0] = (u8)(L->m_state | WPL_RIDDEN(a) << 7);
    d[1] = (u8)L->m_node_index;
    d[2] = (u8)(a->m_horz_speed >> 11);
    d[3] = (u8)(L->m_state_frames > 255 ? 255 : L->m_state_frames);
    coop_w_put16(d + 4, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 6, (u32)(a->m_pos.z >> 12));
    d[8] = (u8)(s8)(L->m_sink_offset >> 12);
    coop_w_put16(d + 9, (u16)L->m_bob_phase);
}
static void WPL_F(wpl_ami_take)(dActor_c *a, const u8 *d, s32 age) {
    daObjFl_Amilift_c *L = (daObjFl_Amilift_c *)a;
    s32 st = d[0] & 0x7f, node = d[1], hs = (s32)d[2] << 11, fr = d[3];
    s32 tx = wpl_s16(d + 4) << 12, tz = wpl_s16(d + 6) << 12;
    int same = st == L->m_state && node == L->m_node_index;
    s16 ph = (s16)coop_w_get16(d + 9);
    if (st > 2 || node >= L->m_node_count)
        return;
    age = wpl_age(age, 30);
    if (!same) { /* another leg: its node, where it comes from, its heading (face_toward's) */
        L->m_state = (u8)st;
        L->m_node_index = node;
        WPL_F(wpl_node)(&L->m_path_ptr, L->m_node_count, node, &L->m_to);
        WPL_F(wpl_node)(&L->m_path_ptr, L->m_node_count, st == 2 ? node + 1 : node - 1, &L->m_from);
        a->m_prev_angle.y = CoreLib::atan2(L->m_to.x - L->m_from.x, L->m_to.z - L->m_from.z);
    } else if (hs != 0) { /* (on its way: carried on, at its speed then) */
        u32 i = (u16)a->m_prev_angle.y >> 4;
        tx += wpl_mul(hs, FX_SinIdx(i)) * age;
        tz += wpl_mul(hs, FX_CosIdx(i)) * age;
    }
    a->m_horz_speed = hs;
    L->m_state_frames = (u16)(fr + age < 255 ? fr + age : 255);
    L->m_sink_offset = WPL_F(wpl_sink)((s8)d[8], d[0] >> 7, age, &ph) << 12;
    L->m_bob_phase = ph;
    L->m_bob_offset = FX_SinIdx((u16)ph >> 4) * 10;
    wpl_ease(a, tx, a->m_pos.y, tz, !same);
    WPL_F(wpl_keep)(a, age, d[0] >> 7);
}
static int WPL_F(wpl_ami_want)(const dActor_c *a) {
    const daObjFl_Amilift_c *L = (const daObjFl_Amilift_c *)a;
    int on = WPL_RIDDEN(a);
    return wpl_want(a, L->m_state == 0 && !on ? 0 : L->m_state | L->m_node_index << 2 | on << 7, on); /* (on in its
               key: a rider off, said at once. 0 at rest, m_node_index is 1 there: wpl_want's rest, every other player far) */
}
#endif

#ifdef WPL_HAS_LINE
/* ---- Bowser's lifts that ride a line (daLinelift2_c: KM2_SUSUMU in BFS,
   KM3_LIFT in BS): a rider 20 frames on one sets it off, 10 units a frame
   node to node to its last one and back; BFS's then goes back and forth
   for good, BS's waits 20 frames at the far end and, back, waits for a
   rider again. It is at a node once a step brings it within 5 units of it
   (step_along_path): a copy put off its line, or nearer its node than a
   step, would miss it and run on until a snapshot of another leg. Its
   decider's snapshot: its state, its node, its frames in that state, its
   place (units). ---- */
#define WPL_LINE_SNAP 9
#define WPL_LINE_WAIT 20 /* (its frames on hold: before it leaves, and BS's at the far end) */
#define WPL_LINE_NEAR 0x999 /* (0.6 of a step: 6 units before its node, out of step_along_path's 5) */
/* (x, y, z) along a's line, in frames of its speed (x 4096: 10 units a
   frame, RIDE_SPEED's) */
static s32 WPL_F(wpl_along)(const dActor_c *a, s32 x, s32 y, s32 z) {
    return (wpl_mul(x, a->m_speed.x) + wpl_mul(y, a->m_speed.y) + wpl_mul(z, a->m_speed.z)) / 100;
}
static void WPL_F(wpl_line_put)(const dActor_c *a, u8 *d) {
    const daLinelift2_c *L = (const daLinelift2_c *)a;
    d[0] = (u8)L->m_state;
    d[1] = (u8)L->m_node_index;
    d[2] = (u8)(L->m_state_timer > 255 ? 255 : L->m_state_timer);
    coop_w_put16(d + 3, (u32)(a->m_pos.x >> 12));
    coop_w_put16(d + 5, (u32)(a->m_pos.y >> 12));
    coop_w_put16(d + 7, (u32)(a->m_pos.z >> 12));
}
static void WPL_F(wpl_line_take)(dActor_c *a, const u8 *d, s32 age) {
    daLinelift2_c *L = (daLinelift2_c *)a;
    s32 st = d[0], node = d[1], tm = d[2], n;
    s32 tx = wpl_s16(d + 3) << 12, ty = wpl_s16(d + 5) << 12, tz = wpl_s16(d + 7) << 12;
    int same = st == L->m_state && node == L->m_node_index;
    if (st > 2 || node >= L->m_node_count)
        return;
    age = wpl_age(age, 30);
    L->m_state_timer = (u16)(tm + age < 255 ? tm + age : 255);
    if (same && st != 0) { /* on its way: carried on (after BS's hold at the far end), along its line
                              only, three quarters of the way to its decider's place now; never nearer
                              its node than WPL_LINE_NEAR, set back there if it is */
        s32 f, r;
        n = st == 2 && L->m_variant == 0 ? tm + age - WPL_LINE_WAIT : age;
        n = n < 0 ? 0 : n > age ? age : n;
        f = WPL_F(wpl_along)(a, tx + a->m_speed.x * n - a->m_pos.x, ty + a->m_speed.y * n - a->m_pos.y,
                             tz + a->m_speed.z * n - a->m_pos.z);
        r = WPL_F(wpl_along)(a, L->m_target_pos.x - a->m_pos.x, L->m_target_pos.y - a->m_pos.y,
                             L->m_target_pos.z - a->m_pos.z) - WPL_LINE_NEAR;
        f -= f >> 2;
        if (f > r)
            f = r;
        tx = wpl_mul(a->m_speed.x, f);
        ty = wpl_mul(a->m_speed.y, f);
        tz = wpl_mul(a->m_speed.z, f);
        a->m_pos.x += tx; a->m_pos.y += ty; a->m_pos.z += tz;
        a->m_prev_pos.x += tx; a->m_prev_pos.y += ty; a->m_prev_pos.z += tz;
        WPL_ST(8);
        return;
    }
    if (!same) { /* another leg: from here to its node, 10 units a frame (set_velocity_toward's) */
        FxVec3 v;
        s32 h;
        u32 yi, pi;
        L->m_state = st;
        L->m_node_index = node;
        WPL_F(wpl_node)(&L->m_path_ptr, L->m_node_count, node, &L->m_target_pos);
        L->m_base_pos.x = tx;
        L->m_base_pos.y = ty;
        L->m_base_pos.z = tz;
        a->m_horz_speed = 0xa000;
        v.x = L->m_target_pos.x - tx;
        v.y = L->m_target_pos.y - ty;
        v.z = L->m_target_pos.z - tz;
        a->m_prev_angle.y = CoreLib::atan2(v.x, v.z);
        a->m_prev_angle.x = CoreLib::atan2(v.y, vec3_horz_len(&v));
        yi = (u16)a->m_prev_angle.y >> 4;
        pi = (u16)a->m_prev_angle.x >> 4;
        h = wpl_mul(a->m_horz_speed, FX_CosIdx(pi));
        a->m_speed.x = wpl_mul(h, FX_SinIdx(yi));
        a->m_speed.y = wpl_mul(a->m_horz_speed, FX_SinIdx(pi));
        a->m_speed.z = wpl_mul(h, FX_CosIdx(yi));
        a->m_angle.y = (s16)(st == 2 ? L->m_base_angle_y + 0x8000 : L->m_base_angle_y);
    }
    wpl_ease(a, tx, ty, tz, !same);
}
static int WPL_F(wpl_line_want)(const dActor_c *a) {
    const daLinelift2_c *L = (const daLinelift2_c *)a;
    return wpl_want(a, L->m_state != 0 ? L->m_state | L->m_node_index << 2 : 0, L->m_state != 0 && WPL_RIDDEN(a)); /* (0
               at rest, at its start: m_node_index is 1 there when its path starts on it) */
}
#endif

/* ---- this level's classes, its package ---- */
/* (no COOP_WCF_NEAREST, no COOP_WCF_RIDER: wpl_want hands it on, wpl_frame claims it.) Sent even far from every
   other player (COOP_WCF_ALWAYS): they are drawn thousands of units away (WDW's arrow lifts to 4096, most to
   8192), and a rider farther than COOP_WNEAR from the others moved, tilted or sank its platform on its console
   alone; the others saw its player ride on nothing, then the platform jump to its place once they came within
   COOP_WNEAR. wpl_want keeps the rate: 5 a second under a rider, one every 2 s at rest near another player, none
   at rest far from all of them (the scan's COOP_WNEAR, its key 0 there). */
#define WPL_CF COOP_WCF_ALWAYS
static CoopWorldClass WPL_F(s_wpl_cls)[] = {
#ifdef WPL_HAS_GURA
    {PROFILE_FL_GURA, WPL_GURA_SNAP, WPL_CF, WPL_F(wpl_gura_put), WPL_F(wpl_gura_take), 0, WPL_F(wpl_gura_want)},
    {PROFILE_KM2_GURA, WPL_GURA_SNAP, WPL_CF, WPL_F(wpl_gura_put), WPL_F(wpl_gura_take), 0, WPL_F(wpl_gura_want)},
#endif
#ifdef WPL_HAS_FLOAT
    {PROFILE_WC_OBJ01, WPL_FLOAT_SNAP, WPL_CF, WPL_F(wpl_float_put), WPL_F(wpl_float_take), 0, WPL_F(wpl_float_want)},
    {PROFILE_WC_OBJ06, WPL_FLOAT_SNAP, WPL_CF, WPL_F(wpl_float_put), WPL_F(wpl_float_take), 0, WPL_F(wpl_float_want)},
    {PROFILE_KI_ITA, WPL_FLOAT_SNAP, WPL_CF, WPL_F(wpl_float_put), WPL_F(wpl_float_take), 0, WPL_F(wpl_float_want)},
#endif
#ifdef WPL_HAS_LOG
    {PROFILE_FL_MARUTA, WPL_LOG_SNAP, WPL_CF, WPL_F(wpl_log_put), WPL_F(wpl_log_take), 0, WPL_F(wpl_log_want)},
#endif
#ifdef WPL_HAS_HMLOG
    {PROFILE_HM_MARUTA, WPL_LOG_SNAP, WPL_CF, WPL_F(wpl_log_put), WPL_F(wpl_log_take), 0, WPL_F(wpl_log_want)},
#endif
#ifdef WPL_HAS_BLOCK
    {PROFILE_FL_BLOCK, WPL_BLOCK_SNAP, WPL_CF, WPL_F(wpl_block_put), WPL_F(wpl_block_take), 0, WPL_F(wpl_block_want)},
#endif
#ifdef WPL_HAS_ARROW
    {PROFILE_WC_OBJ02, WPL_ARROW_SNAP, WPL_CF, WPL_F(wpl_arrow_put), WPL_F(wpl_arrow_take), 0, WPL_F(wpl_arrow_want)},
#endif
#ifdef WPL_HAS_CAGE
    {PROFILE_WC_OBJ05, WPL_CAGE_SNAP, WPL_CF, WPL_F(wpl_cage_put), WPL_F(wpl_cage_take), 0, WPL_F(wpl_cage_want)},
#endif
#ifdef WPL_HAS_AMI
    {PROFILE_FL_AMILIFT, WPL_AMI_SNAP, WPL_CF, WPL_F(wpl_ami_put), WPL_F(wpl_ami_take), 0, WPL_F(wpl_ami_want)},
#endif
#ifdef WPL_HAS_LINE
    {PROFILE_KM2_SUSUMU, WPL_LINE_SNAP, WPL_CF, WPL_F(wpl_line_put), WPL_F(wpl_line_take), 0, WPL_F(wpl_line_want)},
    {PROFILE_KM3_LIFT, WPL_LINE_SNAP, WPL_CF, WPL_F(wpl_line_put), WPL_F(wpl_line_take), 0, WPL_F(wpl_line_want)},
#endif
    {0, 0, 0, 0, 0, 0, 0}};
static const CoopWorldClass *WPL_F(wpl_cls)(u16 profile) {
    CoopWorldClass *c;
    for (c = WPL_F(s_wpl_cls); c->profile != 0; c++)
        if (c->profile == profile)
            return c;
#ifdef WPL_CLS_MORE
    return WPL_CLS_MORE(profile); /* (another package's classes on this line: its cls) */
#else
    return 0;
#endif
}

#ifdef WPL_HOLD_ON
/* (the package's frame hook) the core's frame, then each held platform's
   ridden state (its snapshot's), as its rider's stood_on would set it: its
   own code then sinks it 5 units a frame to its 40 and bobs it there, as
   its decider's does */
static void WPL_F(wpl_lvframe)(void) {
    int k;
    u16 pr;
#if defined(WPL_HAS_GO) && defined(COOP_ACTOR_TICK)
    COOP_WRIDE_GO_ALONE(); /* (BFS's elevator, KM2_AGARU: its departure out of a session, as in RR, w_ride.inc's
                              COOP_WRIDE_GO_PKG; here, in this package's frame: no line more) */
#endif
    wpl_frame();
    for (k = 0; k < WPL_HMAX; k++) {
        dActor_c *a = WPL_F(s_wpl_hold)[k].a;
        s32 age = (u16)(s_w.s.F - WPL_F(s_wpl_hold)[k].F);
        if (a == 0)
            continue;
        if (age > WPL_HOLD || s_w.inLvl < WPL_F(s_wpl_hold)[k].in || a->actor_id_value != WPL_F(s_wpl_hold)[k].prof ||
            coop_world_wid(a) != WPL_F(s_wpl_hold)[k].w || a->should_be_killed || coop_world_decides(a)) {
            WPL_F(s_wpl_hold)[k].a = 0; /* (left, gone, or ours now: its own code plays it) */
            continue;
        }
        pr = a->actor_id_value; /* (no switch: its table would be const) */
#ifdef WPL_HAS_GURA
        if (pr == PROFILE_FL_GURA || pr == PROFILE_KM2_GURA)
            ((daObjGuragura_c *)a)->m_settle_delay = WPL_GURA_ON;
#endif
#ifdef WPL_HAS_BLOCK
        if (pr == PROFILE_FL_BLOCK)
            ((daObjFl_Block_c *)a)->m_had_clsn = 1;
#endif
#ifdef WPL_HAS_FLOAT
        if (wpl_kind(pr) == 2) { /* (its decider's player: ours here, or its puppet; its tilt toward where it stands here) */
            u8 o = coop_world_owner(WPL_F(s_wpl_hold)[k].w);
            dActor_c *r = o < 4 ? (dActor_c *)coop_world_player(o) : 0;
            ((daObjFloatBoard_c *)a)->m_rider = r;
            ((daObjFloatBoard_c *)a)->m_rider_timeout = r != 0 ? 5 : 0; /* (on_stood_on's) */
            if (r == 0)
                WPL_F(s_wpl_hold)[k].a = 0;
        }
#endif
#ifdef WPL_HAS_AMI
        if (pr == PROFILE_FL_AMILIFT)
            ((daObjFl_Amilift_c *)a)->m_rider_on = 1;
#endif
    }
}
#define WPL_FRAME WPL_F(wpl_lvframe)
#else
#define WPL_FRAME wpl_frame
#endif

CoopLvPkg WPL_PKG = {COOP_LV_MAGIC, WPL_LEVEL, {0, 0, 0}, WPL_F(wpl_cls), WPL_FRAME, 0, 0, 0, 0, 0
#ifdef WPL_TAB_MORE
    , 0, WPL_TAB_MORE /* (another package's data lines on this line: its CoopLvTab) */
#endif
};
#undef WPL_CLS_MORE
#undef WPL_TAB_MORE
#undef WPL_CF
#undef WPL_FRAME
#undef WPL_HOLD_ON
#undef WPL_HOLD
#undef WPL_HMAX
#undef WPL_GURA_ON
#undef WPL_GURA_SNAP
#undef WPL_FLOAT_SNAP
#undef WPL_LOG_SNAP
#undef WPL_BLOCK_SNAP
#undef WPL_ARROW_SNAP
#undef WPL_ARROW_RUN
#undef WPL_CAGE_SNAP
#undef WPL_AMI_SNAP
#undef WPL_LINE_SNAP
#undef WPL_LINE_WAIT
#undef WPL_LINE_NEAR
#undef WPL_BOB_STEP
#undef WPL_HAS_GURA
#undef WPL_HAS_FLOAT
#undef WPL_HAS_LOG
#undef WPL_HAS_HMLOG
#undef WPL_HAS_BLOCK
#undef WPL_HAS_ARROW
#undef WPL_HAS_CAGE
#undef WPL_HAS_AMI
#undef WPL_HAS_LINE
#undef WPL_HAS_GO
#undef WPL_SFX
#undef WPL_LEVEL
#undef WPL_PKG
