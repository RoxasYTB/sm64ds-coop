/* coop_world/w_star_lvl.inc: WP-S's parts that some levels have, too many
   for one level's overlay (a part of w_star.inc, its hooks coop_wps_lvl_*):
   - secret coins: a replayed pass never plays on a collider already off (the
     leader's, counted twice). A console arriving gets the ones passed and the
     leader's count.
   - star switches: our press goes out, the others press theirs.
   - the blue coin switch (BC_SWITCH, 13 levels, one each): a press here goes
     out with its clock frame (PRESS); the others press theirs, its time (its
     coins take the switch's) shortened by the frames since, so its coins go
     at the same clock frame everywhere. Two presses: the first one's frame,
     everywhere. Its event bit is ours while it is there (coop_wps_evbits: a
     meeting's union leaves it, the press brings it). A console arriving
     gets the press from each console where the switch still runs.
   (The water rings, the chests: their levels' overlays, w_star_rings.inc,
   w_star_tbox.inc.)
   COOP_WPS_LVL 0: none of it. */
#ifndef COOP_WPS_LVL
#define COOP_WPS_LVL 1
#endif
#if COOP_WPS_LVL
#include "game/actors/trigger/secret_spot.h"
#include "game/actors/object/star_switch.h"
#include "game/actors/object/blue_coin_switch.h"

#define COOP_WPS_C_SCOIN 0x22 /* secret coins passed: arg[1] the leader's count, arg[2..7] three wids (none: 0xffff) */
#define COOP_WPS_C_PRESS 0x24 /* a star switch pressed (the event's wid: the switch) */
#define COOP_WPS_C_BCSW  0x28 /* the blue coin switch pressed: arg[1..2] its clock frame (coop_world_clock, low 16 bits) */
#define COOP_WPS_SCS   8
#define COOP_WPS_SWS   4
static struct {
    u16 sc[COOP_WPS_SCS];     /* the secret coins gone (passed: their wids) */
    u16 scSeen[COOP_WPS_SCS]; /* the level's secret coins with an id (COOP_WID_NONE: no more) */
    u16 swId[COOP_WPS_SWS];   /* the star switches (unique_id & 0xffff) */
    s8 swSt[COOP_WPS_SWS];    /* their state a frame ago */
    u8 nSc, scCount, alive, swForced; /* (alive, swForced: bits) */
    u16 bcId;                 /* the blue coin switch (unique_id & 0xffff; 0: none seen) */
    s16 bcF;                  /* its press's clock frame, as it stands here */
    u8 bcOn;                  /* 1: pressed here (ours seen, or theirs played); 2: ours, its frame not known yet (x166) */
} s_wpl;

static void coop_wps_lvl_clear(void) {
    MI_CpuClear8(&s_wpl, sizeof(s_wpl));
    MI_CpuFill8(s_wpl.scSeen, 0xff, sizeof(s_wpl.scSeen)); /* (COOP_WID_NONE) */
}
static int coop_wps_u16_has(const u16 *l, int n, u32 v) {
    while (n-- > 0)
        if (l[n] == (u16)v)
            return 1;
    return 0;
}

/* ---- secret coins ---- */
static void coop_wps_scoin_frame(daSCoin_c *c) {
    CoopWid w = coop_world_wid(c);
    int k;
    if ((c->md_cc_ac_c.flags & DCC_DISABLED) && c->md_cc_ac_c.other_owner != 0) {
        c->md_cc_ac_c.other_owner = 0; /* (a replayed pass on a collider off: the leader's, taken already) */
        c->md_cc_ac_c.hit_flags = 0;
    }
    if (c->m_group_role == 1 && c->m_collected_count > s_wpl.scCount && c->m_collected_count <= 5)
        s_wpl.scCount = (u8)c->m_collected_count;
    if (w == COOP_WID_NONE)
        return;
    for (k = 0; k < COOP_WPS_SCS && s_wpl.scSeen[k] != w && s_wpl.scSeen[k] != COOP_WID_NONE; k++)
        ;
    if (k == COOP_WPS_SCS)
        return;
    s_wpl.scSeen[k] = w;
    if (!(c->md_cc_ac_c.flags & DCC_DISABLED) && !c->should_be_killed)
        s_wpl.alive |= (u8)(1u << k);
}
static void coop_wps_scoin_gone(u32 w) {
    if (!coop_wps_u16_has(s_wpl.sc, s_wpl.nSc, w) && s_wpl.nSc < COOP_WPS_SCS)
        s_wpl.sc[s_wpl.nSc++] = (u16)w;
}
/* (WP-S 29/12, x106, Wet-Dry World's 5: three in item blocks, two under push blocks) a block's coin (link_to_block,
   its collider off) collect()s when the block breaks or goes 300 from home (question_block.cpp, push_block.cpp),
   the block's pointer to it kept till then: one passed here before that counted again (a follower's: gone, read
   where it was). Each passed here has no leader now (a collect() of it counts nothing: find_with_id(0), unique ids
   from 1), and a block's is left (off, it draws nothing, as the leader's) */
static void coop_wps_scoin_in(const CoopWorldEv *e) { /* what a console there had passed: passed here */
    dActor_c *a;
    int k;
    for (k = 0; k < 3; k++) {
        CoopWid w = (CoopWid)(e->arg[2 + 2 * k] | e->arg[3 + 2 * k] << 8);
        daSCoin_c *c = w != COOP_WID_NONE ? (daSCoin_c *)coop_world_find(w) : 0;
        if (c == 0 || c->actor_id_value != PROFILE_SECRET_COIN || (c->md_cc_ac_c.flags & DCC_DISABLED))
            continue;
        coop_wps_scoin_gone(w);
        c->md_cc_ac_c.flags |= DCC_DISABLED;
        c->m_leader_unique_id = 0;
        if (c->m_group_role != 1 && !c->m_clsn_disabled)
            c->mark_for_destruction();
    }
    if (e->arg[1] != 0 && e->arg[1] < 5) /* the leader's count */
        for (a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_SECRET_COIN, a))
            if (((daSCoin_c *)a)->m_group_role == 1 && ((daSCoin_c *)a)->m_collected_count < e->arg[1])
                ((daSCoin_c *)a)->m_collected_count = e->arg[1];
}
/* to a console arriving: the k-th three passed (1 sent, 0 the queue full, -1 no more) */
static int coop_wps_bc_out(void);
static int coop_wps_lvl_resend(int k) {
    CoopWorldEv e;
    int j;
    if (k * 3 >= s_wpl.nSc)
        return k == (s_wpl.nSc + 2) / 3 ? coop_wps_bc_out() : -1;
    e.arg[0] = COOP_WPS_C_SCOIN;
    e.arg[1] = s_wpl.scCount;
    for (j = 0; j < 3; j++)
        coop_wps_put16(e.arg + 2 + 2 * j, k * 3 + j < s_wpl.nSc ? s_wpl.sc[k * 3 + j] : COOP_WID_NONE);
    return coop_wps_send(&e, COOP_WID_NONE);
}

/* ---- star switches ---- */
/* the switch and its star: whose press (its cinematic's player: the camera rule, coop_native/cine.inc) */
static void coop_wps_switch_mark(daObjSwitch_c *w, u8 t) {
    dActor_c *s = w->m_target_actor_id != 0 ? dActor_c::find_with_id(w->m_target_actor_id) : 0;
    COOP_ACTOR_CINE(w) = (u8)((COOP_ACTOR_CINE(w) & ~7) | t);
    if (s != 0)
        COOP_ACTOR_CINE(s) = (u8)((COOP_ACTOR_CINE(s) & ~7) | t);
}
/* (x168) the switch's own bytes, free in retail's (fBase_c's new zeroes them) */
#define COOP_WPS_SW_TOLD(w) (*(u16 *)(w)->pad_31e) /* a press told to us arriving: its ticking's frames there, our ticking's start */
#define COOP_WPS_SW_ONCE(w) ((w)->pad_352[0])      /* pressed here once (a press told to a console arriving then is not ours: ours ended first) */
static void coop_wps_switch_frame(daObjSwitch_c *w) {
    int k, f = -1;
    s32 t = -1;
    daStar_c *s;
    /* (x170) its star taken by another player: our copy in that player's hands (coop_wps_star_other), its behavior
       off, its state never STATE_COLLECT_BEGIN, where retail's ticking stops at its taker's take (state_ticking_main):
       its tick and the music ducked went on here through the whole dance there (3 s). Here it stops as retail's
       does then: expired, up again (its star kept: m_player), idle, the music back up */
    if (w->m_state == 2) {
        if ((s = (daStar_c *)dActor_c::find_with_id(w->m_target_actor_id)) != 0 && s->m_player != 0 && s->m_player != g_players[0])
            w->set_state(4); /* (SWITCH_STATE_EXPIRED) */
        else if (COOP_WPS_SW_TOLD(w) != 0)
            w->m_timer = COOP_WPS_SW_TOLD(w); /* (x168) */
    }
    if (w->m_state != 1)
        COOP_WPS_SW_TOLD(w) = 0; /* (x168: its ticking begun, or ended before) */
    for (k = 0; k < COOP_WPS_SWS; k++) {
        if (s_wpl.swId[k] == (u16)w->unique_id)
            break;
        if (s_wpl.swId[k] == 0 && f < 0)
            f = k;
    }
    if (k == COOP_WPS_SWS) {
        if (f >= 0) {
            s_wpl.swId[f] = (u16)w->unique_id;
            s_wpl.swSt[f] = (s8)w->m_state;
        }
        return;
    }
    if (s_wpl.swSt[k] == 0 && w->m_state == 1) { /* (SWITCH_STATE_IDLE to _PRESSED) */
        if (!(s_wpl.swForced >> k & 1)) {
            coop_wps_switch_mark(w, 0); /* (our press: its star's cinematic ours) */
            t = 0;
        }
        s_wpl.swForced &= (u8)~(1u << k);
        COOP_WPS_SW_ONCE(w) = 1;
    } else if (s_wps.resendT == 1 && (u32)(w->m_state - 1) <= 1)
        t = w->m_timer + 3; /* (x168) to a console arriving, as its level's state goes out (the next frame,
                               coop_wps_resend_step): its ticking's frames at its start there, 3 frames on (its press's) */
    if (t >= 0) {
        CoopWorldEv e;
        CoopWid id = coop_world_wid(w);
        MI_CpuClear8(e.arg, sizeof(e.arg));
        e.arg[0] = COOP_WPS_C_PRESS;
        coop_wps_put16(e.arg + 1, t);
        if (id != COOP_WID_NONE && coop_wps_send(&e, id))
            WST(14);
    }
    s_wpl.swSt[k] = (s8)w->m_state;
}
static void coop_wps_press_in(dActor_c *a, const CoopWorldEv *e) {
    int k;
    u16 t = (u16)coop_wps_get16(e->arg + 1); /* (x168: its frames there, a press told to a console arriving; 0 a press now) */
    if (a == 0 || a->actor_id_value != PROFILE_STAR_SWITCH || ((daObjSwitch_c *)a)->m_state != 0 ||
        (t != 0 && COOP_WPS_SW_ONCE((daObjSwitch_c *)a)))
        return;
    COOP_WPS_SW_TOLD((daObjSwitch_c *)a) = t;
    for (k = 0; k < COOP_WPS_SWS; k++)
        if (s_wpl.swId[k] == (u16)a->unique_id)
            s_wpl.swForced |= (u8)(1u << k);
    coop_wps_switch_mark((daObjSwitch_c *)a, g_coop_cine_ctx); /* (the presser's: its star's cinematic its own) */
    ((daObjSwitch_c *)a)->set_state(1); /* (on_ground_pounded's) */
    WSTN(14, 1 << 8);
}

/* ---- the blue coin switch ---- */
static daObjBC_Switch_c *coop_wps_bc(void) { /* the level's (0: none, or gone) */
    dActor_c *a = dActor_c::find_with_actor_id(PROFILE_BC_SWITCH, 0);
    return a != 0 && !a->should_be_killed ? (daObjBC_Switch_c *)a : 0;
}
/* (WP-B1 29/12, x166, WP-C's find) our press none of our frames saw (bcOn 2: made while we were alone, these hooks
   idle with the world off) dated from its switch's own time at its first word out or its first meeting with
   another's, the clock then the one of all (a non-authority's eased or jumped to the authority's in a session's first
   frames): its fall 5 frames (20 a frame over 100), its timer set and counted at its stop's (blue_coin_switch.cpp's
   behavior), seed - timer since; still falling, just pressed: clock - 1, as one seen at its next frame. Undated
   before: frame 0 at a first session (a newcomer's coins at 1, never gone: coin.cpp's state_rest counts down to 1
   and then tests it), or a later session's first frame, theirs a whole time longer */
static void coop_wps_bc_date(const daObjBC_Switch_c *w) {
    if (s_wpl.bcOn != 2)
        return;
    s_wpl.bcOn = 1;
    s_wpl.bcF = (s16)(coop_world_clock() - 1 - (w->m_coin_timer != 0 ? w->m_coin_timer_seed - w->m_coin_timer + 4 : 0));
}
/* our press out (and to a console arriving, while it still runs): 1 sent, 0 the queue full, -1 none to send */
static int coop_wps_bc_out(void) {
    CoopWorldEv e;
    daObjBC_Switch_c *w = coop_wps_bc();
    if (w == 0 || !s_wpl.bcOn || (u16)w->unique_id != s_wpl.bcId || (w->m_coin_timer == 1 && w->m_pos.y <= w->m_stop_pos_y))
        return -1;
    coop_wps_bc_date(w);
    MI_CpuClear8(e.arg, sizeof(e.arg));
    e.arg[0] = COOP_WPS_C_BCSW;
    coop_wps_put16(e.arg + 1, s_wpl.bcF);
    return coop_wps_send(&e, COOP_WID_NONE);
}
static void coop_wps_bc_frame(daObjBC_Switch_c *w) {
    if ((u16)w->unique_id != s_wpl.bcId) {
        s_wpl.bcId = (u16)w->unique_id;
        s_wpl.bcOn = (u8)(w->m_pressed << 1); /* (x166: pressed already, while we were alone: coop_wps_bc_date) */
        return;
    }
    if (s_wpl.bcOn || !w->m_pressed)
        return;
    s_wpl.bcOn = 2; /* (pressed in the stage's last frame: by our player; G6's 1f0beb9 on, a puppet presses
                       nothing here (before it, a puppet's prediction, whose own console's press comes with an
                       earlier frame: the first one stands). Or while we were alone since our last look, x166:
                       dated by coop_wps_bc_date, in coop_wps_bc_out now) */
    if (coop_world_on() && coop_wps_bc_out() > 0)
        WST(14);
}
/* the coins out and the switch's time d frames shorter (at least 2 left: x166, a coin's state_rest counts down then
   tests 1, one at 1 never went) */
static u16 coop_wps_bc_less(u32 t, s32 d) { return (u16)(t > (u32)d + 2 ? t - (u32)d : 2); }
static void coop_wps_bc_in(const CoopWorldEv *e) {
    daObjBC_Switch_c *w = coop_wps_bc();
    s32 f = coop_wps_get16(e->arg + 1), d;
    dActor_c *a;
    if (w == 0)
        return;
    if ((u16)w->unique_id != s_wpl.bcId) {
        s_wpl.bcId = (u16)w->unique_id;
        s_wpl.bcOn = 0;
    }
    if (!w->m_pressed) { /* pressed here now: its time shortened by the frames since theirs */
        d = (s16)((s16)coop_world_clock() - (s16)f);
        w->m_coin_timer_seed = coop_wps_bc_less(w->m_coin_timer_seed, d > 0 ? d : 0);
        w->m_pressed = 1;
        s_wpl.bcOn = 1;
        s_wpl.bcF = (s16)f;
        WSTN(14, 1 << 8);
        return;
    }
    if (!s_wpl.bcOn)
        s_wpl.bcOn = 2; /* (x166: ours, pressed while we were alone, none of our looks since: its own frame first, then
                           the first one stands, as for two presses; a puppet presses none here since G6's 1f0beb9) */
    coop_wps_bc_date(w);
    if ((d = (s16)(s_wpl.bcF - (s16)f)) <= 0)
        return; /* (ours came first, or the same) */
    s_wpl.bcF = (s16)f;
    w->m_coin_timer_seed = coop_wps_bc_less(w->m_coin_timer_seed, d);
    if (w->m_coin_timer > 2) /* (x166: one over, 1, left as it is: no tick again) */
        w->m_coin_timer = coop_wps_bc_less(w->m_coin_timer, d);
    for (a = dActor_c::find_with_actor_id(PROFILE_BLUE_COIN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_BLUE_COIN, a))
        if (((daCoin_c *)a)->m_coin_flags & 1) /* (out: CoinFlagBits.active) */
            ((daCoin_c *)a)->m_disappear_timer = coop_wps_bc_less(((daCoin_c *)a)->m_disappear_timer, d);
}
/* (coop_world_pkg_evbits) the blue coin switch's event bit while it is there */
static u32 coop_wps_evbits(void) {
    daObjBC_Switch_c *w = coop_wps_bc();
    return w != 0 ? 1u << (w->m_event_bit & 31) : 0;
}

/* ---- the hooks (w_star.inc) ---- */
static void coop_wps_lvl_actor(dActor_c *a) {
    switch (a->actor_id_value) {
    case PROFILE_SECRET_COIN:
        coop_wps_scoin_frame((daSCoin_c *)a);
        break;
    case PROFILE_STAR_SWITCH:
        coop_wps_switch_frame((daObjSwitch_c *)a);
        break;
    case PROFILE_BC_SWITCH:
        coop_wps_bc_frame((daObjBC_Switch_c *)a);
        break;
    }
}
static void coop_wps_lvl_frame_end(void) { /* the secret coins gone this frame */
    int k;
    for (k = 0; k < COOP_WPS_SCS && s_wpl.scSeen[k] != COOP_WID_NONE; k++)
        if (!(s_wpl.alive >> k & 1))
            coop_wps_scoin_gone(s_wpl.scSeen[k]);
    s_wpl.alive = 0;
}
static void coop_wps_lvl_ev(dActor_c *a, const CoopWorldEv *e) {
    switch (e->arg[0]) {
    case COOP_WPS_C_SCOIN:
        coop_wps_scoin_in(e);
        break;
    case COOP_WPS_C_PRESS:
        coop_wps_press_in(a, e);
        break;
    case COOP_WPS_C_BCSW:
        coop_wps_bc_in(e);
        break;
    }
}
#else
static void coop_wps_lvl_clear(void) {}
static void coop_wps_lvl_actor(dActor_c *a) { (void)a; }
static void coop_wps_lvl_frame_end(void) {}
static void coop_wps_lvl_ev(dActor_c *a, const CoopWorldEv *e) { (void)a; (void)e; }
static int coop_wps_lvl_resend(int k) { (void)k; return -1; }
static u32 coop_wps_evbits(void) { return 0; }
#endif
