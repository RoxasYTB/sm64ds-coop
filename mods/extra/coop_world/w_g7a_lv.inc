/* coop_world/w_g7a_lv.inc (G7a 27/12, SYNC-PLAN.md step 0): what each console decided alone in five levels,
   now the same on all, in their levels' overlays (nothing resident but the lab's counters; their hooks in
   the levels' packages that were there already: HOOKS.md g7a-lv). Included after w_star.inc (its stars'
   helpers) and before w_wpw.inc, w_b4_lv.inc (their packages call ours); w_talk.inc's, before us, declares
   ours in its section.
   - SSL: the tornado (daTor_c) chased the nearest player of each console (tornado.cpp:115): its own class
     now, the nearest player's console deciding (NEAREST), sent even far from the others (ALWAYS): its place,
     its heading, its state and timers (16 bytes); a console whose player it carries takes it (CLAIM).
   - HMC: the rolling star rock (daGrock_c GROCK_STAR) has no id: its break, our player's, goes out as a
     level event (key 0x59): broken there too, its star out there as here (flying to its mark, its cinematic
     the breaker's: g_coop_cine_ctx, coop_world_in). Its launchers (CLOCK, w_clock.inc): a long gap jumped
     with no rock made (coop_lv13_g7a_clk), not ~14 rocks at once under a newcomer.
   - THI (huge): the five fire piranha plants count their deaths in their leader's copy, each console its
     own (fire_piranha_plant.cpp:470-492): one removed by the core's KILL (its HIT lost) never counts, and no
     star comes out there. None of them alive here (those beaten before we came too: killed at our meeting
     before we saw them) and no star of theirs: it comes out (flying to its mark, no one's cinematic), their
     leftover counter gone. Their leader beaten on another console stays there as their counter (STATE_DEFEATED,
     its death bit set), and its KILL took it here: the others waited for it for good, never out again
     (state_wait: find_with_id of their leader 0). The first one alive here leads them now (G7b's review).
     Their fireballs (FPAKUN_BALL, variant 3) each console spat its own (its aim, its frame): born shared now,
     their plant's decider's, the others' a copy (its line in WP-W's package: THI's tab, nothing resident).
   - BoB, THI (both islands): the iron balls a spawner sends down its slope, each console its own: born
     shared now, their spawner's decider's (the level's authority), the others' a copy (WP-W's packages' tabs).
   - SL: the big snowman's breath (daSnmBth_c) blows only after its talk with this console's player
     (big_snowman_breath.cpp:256-285; a puppet's start_talk is refused): its talk's end goes out (key 0x58),
     its breath for all; a talk begun here ends as it is.
   - CCM: the slide's star (daSCre_c, star_spawner.cpp: its player within 100 when it first runs) comes out
     only for the player back from the slide: landed, it goes to the others where it stands (key 0x5a), in the
     place of the copy WP-S's arrival made of it in flight (up in the air there). */
#include "game/actors/enemy/tornado.h"
#include "game/actors/object/rolling_rock.h"
#include "game/actors/object/rolling_iron_ball.h"
#include "game/actors/enemy/fire_piranha_plant.h"
#include "game/actors/enemy/piranha_fireball.h"
#include "game/actors/npc/big_snowman_breath.h"
#include "game/actors/item/power_star.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "audio/sound_ids.h"
#define COOP_G7A_LV_SNM  0x58 /* (COOP_WEV_LEVEL, G7a's keys 0x58-0x5f: HOOKS.md g7a-lv) SL's snowman: its talk is over */
#define COOP_G7A_LV_ROCK 0x59 /* (COOP_WEV_LEVEL) HMC's star rock broken: arg[1] its star, arg[2..7] x, z, y (units) */
#define COOP_G7A_LV_SLIDE 0x5a /* (COOP_WEV_LEVEL) CCM's slide star landed: arg[1] its star, arg[2..7] x, z, y (units) */
#define COOP_G7A_GROCK_STAR_SPAWNER 1 /* (rolling_rock.cpp's GROCK_*: not in its header) */
#define COOP_G7A_GROCK_STAR 3
#define COOP_G7A_GROCK_FAR  224 /* (GROCK_SPAWN_TIME_FAR) a launcher's period far from every player */
#define COOP_G7A_GROCK_NEAR 112 /* (GROCK_SPAWN_TIME_NEAR) within 6000 of one */
#define COOP_G7A_GROCK_FIVE 5   /* (GROCK_STAR_SPAWN_COUNT) its rocks before a star rock */
#define COOP_G7A_PKN_N 5        /* (fire_piranha_plant.cpp's PKN_GROUP_SIZE) */
#define COOP_G7A_PKN_WAIT 30    /* frames: all five dead here and no star out of them by then: ours */
#define COOP_G7A_CCM_STAR 1     /* (cool_cool_mountain.cpp's star 1 objects: the STAR_CREATE's param 0xff01) */
#if COOP_DEBUG
/* (the lab's) 0 rock breaks sent, 1 played here (our copy found), 2 their stars out here, 3 THI's star out
   here, 4 CCM's star told, 5 snowman talks taken, 6 tornado claims (it carried our player), 7 launcher gaps jumped,
   8 THI's plants led anew here (their leader gone) */
extern "C" u32 g_coop_g7a_lv_st[9];
u32 g_coop_g7a_lv_st[9];
#define G7LV_ST(i) (g_coop_g7a_lv_st[i]++)
#else
#define G7LV_ST(i) ((void)0)
#endif

/* ======== 16 SSL: the tornado ======== */
#pragma section coop_lv16 begin
/* its decider: the common place (0-10), its heading (11-12), its state | carrying << 2 (13), its timers (14, 15) */
static void coop_lv16_g7a_tor_put(const dActor_c *a, u8 *d) {
    const daTor_c *t = (const daTor_c *)a;
    u32 v;
    coop_world_put_pos(a, d);
    coop_w_put16(d + 11, (u16)a->m_prev_angle.y);
    d[13] = (u8)((t->m_state & 3) | (t->m_trigger_count != 0) << 2);
    v = t->m_state_timer;
    d[14] = (u8)(v > 510 ? 255 : v >> 1);
    v = t->m_chase_timer;
    d[15] = (u8)(v > 1020 ? 255 : v >> 2);
}
/* the others: its place eased, its heading; its state and timers only when its state is not ours (each copy's
   timers run on as its decider's, a frame apart); carrying our player, ours (it moves it) */
static void coop_lv16_g7a_tor_take(dActor_c *a, const u8 *d, s32 age) {
    daTor_c *t = (daTor_c *)a;
    daPly_c *me = g_players[0];
    u32 st = d[13] & 3, tr = d[13] >> 2 & 1;
    if (me != 0 && me->m_attached_actor == a && me->is_tornado_spinning()) {
        coop_world_claim(coop_world_wid(a));
        G7LV_ST(6);
        return;
    }
    coop_world_take_pos(a, d, age);
    a->m_prev_angle.y = (s16)coop_w_get16(d + 11);
    if ((u32)t->m_state != st || (u32)(t->m_trigger_count != 0) != tr) { /* (behavior() sets m_state alone: no state function) */
        t->m_state = (s32)st;
        t->m_trigger_count = (u8)tr;
        t->m_state_timer = (u16)((d[14] << 1) + age);
        t->m_chase_timer = (u16)((d[15] << 2) + age);
        if (st != 2)
            t->md_cc_ac_c.flags &= ~DCC_DISABLED; /* (its vanish's end cuts it, update_wait's WAIT 0 alone gives it back:
                                                    that frame not seen here, G7b's review) */
    }
}
static CoopWorldClass s_lv16_g7a_tor = {PROFILE_TORNADO, 16, COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS,
                                        coop_lv16_g7a_tor_put, coop_lv16_g7a_tor_take, 0, 0};
/* ---- (G7a 28/12, l49) the Pokey (SANBO, pokey.cpp), out of the core's table: SSL's alone (its four). Its head
   is the level's object, its place its lowest segment's (the one that walks). Its body, born of it, has no wid: a
   segment knocked off (punch, kick, fire: STATE_KNOCKBACK; Yoshi's tongue: IN_MOUTH; a mega: MEGA_KILL) went at
   the hitter's console only, the Pokey whole elsewhere in view. Its body grows back (update_leader: under a
   middle one's gap at once, the foot's 90 frames on), so its length shows a hit a frame at most. Its decider's
   place says how many of its segments are out of its chain (theirs its root, m_root_pos, the head's), whether
   one was its foot (none under it) and how many bodies its chain has (0-4), in its angle's 6 low bits (64 in
   65 536 of a turn: 11 bytes still, two in a world block). A copy knocks off as many of its own, the foot or the
   one just above it, away from its nearest player (the hitter's puppet: Wario's farther), and as many more as
   leave it its decider's length at most. Neither twice: its head's m_timer (a leader's sprout count, unread
   while stacked, set again by enter_leader) keeps the count it answered, and its own out of its chain count too
   (one that console's decider knocked off before it handed it over). Its body grows back as its decider's: its
   foot (a leader under 4, grown) sprouts at once while its decider's chain is longer, and not before it (its
   sprout count held at 2 s: alone, with no place of its decider's past that, it grows back as in solo; a decider's
   not built yet, never run there, says 4); its head alone
   (its m_timer its sprout count) not while some of its decider's are out of its chain (stacked again, its
   m_timer their count). (l51: BOT-S3's ssl.20, l49h run 1: a punch knocked off a middle one, its foot sprouted
   at once, then the foot and the new one went: 3 off and 2 left at its decider's, 3 off and 1 left at the
   copy's, whose regrowth was then 2.5 s ahead, a body on one screen 5.2 s.) (A hit by a copy's player is not
   passed on: the nearest player's console decides, the hitter's; there, its body grows back at once) */
#define COOP_G7A_PKY_KNOCKBACK 2 /* (pokey.cpp's STATE_KNOCKBACK) */
#define COOP_G7A_PKY_LEADER 1    /* (STATE_LEADER: its foot, that walks and sprouts) */
#define COOP_G7A_PKY_HOLD 60     /* (a copy's sprout count at least: 2 s) */
extern daPly_c *g_closest_player_cache; /* (closest_player's answer, its actor's: 0 before each update) */
/* its segments out of its chain here (0-3) | 4 if one was its foot */
static u32 coop_lv16_g7a_pky_gone(const daSanbo_c *h) {
    dActor_c *b = 0;
    u32 n = 0;
    while ((b = dActor_c::find_with_actor_id(PROFILE_SANBO_BODY, b)) != 0) {
        const daSanbo_c *s = (const daSanbo_c *)b;
        if ((0x2cu >> (s->m_state & 31) & 1) != 0 && s->m_root_pos.x == h->m_root_pos.x &&
            s->m_root_pos.z == h->m_root_pos.z) { /* (KNOCKBACK 2, IN_MOUTH 3, MEGA_KILL 5) */
            if ((n & 3) != 3)
                n++;
            if (s->m_next_segment == 0)
                n |= 4;
        }
    }
    return n;
}
static void coop_lv16_g7a_pky_put(const dActor_c *a, u8 *d) {
    const daSanbo_c *f = (const daSanbo_c *)a;
    u32 n;
    for (n = 0; f->m_next_segment != 0 && n < 7; n++)
        f = f->m_next_segment;
    if (((const daSanbo_c *)a)->m_instant_sprout != 0)
        n = 4; /* (not built yet here: its four at once when it first runs, enter_leader's, pokey.cpp:277-289) */
    coop_world_put_pos(f, d);
    d[6] = (u8)((d[6] & ~0x3fu) | n << 3 | coop_lv16_g7a_pky_gone((const daSanbo_c *)a));
}
static void coop_lv16_g7a_pky_take(dActor_c *a, const u8 *d, s32 age) {
    daSanbo_c *h = (daSanbo_c *)a, *f, *t;
    u32 g = d[6] & 3, L = d[6] >> 3 & 7, k = 0, n;
    int stacked = (0x11u >> (h->m_state & 31) & 1) != 0; /* (STACKED 0, STACKED_GROWING 4: its body under it) */
    if (stacked) {
        k = coop_lv16_g7a_pky_gone(h) & 3;
        if (k < h->m_timer)
            k = h->m_timer;
    }
    for (;;) { /* (f its foot, t the one above it, n its bodies) */
        for (n = 0, t = f = h; f->m_next_segment != 0 && n < 7; n++)
            t = f, f = f->m_next_segment;
        if (!stacked || f == h || (k >= g && n <= L))
            break;
        if (t == h || (d[6] & 4) != 0)
            t = f; /* (its foot; else the one just above it) */
        g_closest_player_cache = 0;
        if ((t->m_hit_actor = t->closest_player()) == 0)
            break;
        t->change_state(COOP_G7A_PKY_KNOCKBACK);
        k++;
    }
    g_closest_player_cache = 0; /* (worked out again for whoever asks next) */
    if (stacked)
        h->m_timer = (u8)g;
    else if (g != 0)
        L = n; /* (its head alone: not while its decider's are out of its chain) */
    if (f->m_state == COOP_G7A_PKY_LEADER && n < 4 && (0x13u >> (h->m_state & 31) & 1) != 0) {
        if (n < L && f->m_scale.x == FX32_ONE)
            f->m_timer = 0; /* (its decider's longer: it sprouts at its update; grown: a stacked one grows no more) */
        else if (f->m_timer < COOP_G7A_PKY_HOLD)
            f->m_timer = COOP_G7A_PKY_HOLD; /* (not before its decider's) */
    }
    coop_world_take_pos(f, d, age);
}
static CoopWorldClass s_lv16_g7a_pky = {PROFILE_SANBO, COOP_WSNAP_POS, COOP_WCF_NEAREST | COOP_WCF_CLAIM,
                                        coop_lv16_g7a_pky_put, coop_lv16_g7a_pky_take, 0, 0};
static const CoopWorldClass *coop_lv16_g7a_cls(u16 profile) {
    return profile == PROFILE_TORNADO ? &s_lv16_g7a_tor : profile == PROFILE_SANBO ? &s_lv16_g7a_pky : 0;
}
#pragma section coop_lv16 end

/* ======== 13 HMC: the star rock, its launchers ======== */
#pragma section coop_lv13 begin
static struct {
    u32 uid[2];    /* the star rocks rolling a frame ago */
    s32 at[2][3];  /* their places then (x, y, z: an FxVec3 here would have its destructor registered) */
    u8 key[2];     /* their stars */
} s_lv13_g7a;
static s32 coop_lv13_g7a_far(const dActor_c *a, s32 x, s32 z) { /* (units, x and z) */
    return coop_w_abs((a->m_pos.x - x) >> 12) + coop_w_abs((a->m_pos.z - z) >> 12);
}
/* each frame: a star rock rolling a frame ago, gone now with its star just out near it (no id, flying to its
   mark): broken here, by our player (or a puppet's punch here) */
static void coop_lv13_g7a_frame(void) {
    dActor_c *a, *s;
    CoopWorldEv e;
    FxVec3 p;
    int k, n = 0;
    if (!coop_world_on())
        return;
    for (k = 0; k < 2; k++) {
        if (s_lv13_g7a.uid[k] == 0 || ((a = dActor_c::find_with_id(s_lv13_g7a.uid[k])) != 0 && !a->should_be_killed))
            continue;
        for (s = dActor_c::find_with_actor_id(PROFILE_STAR, 0); s != 0; s = dActor_c::find_with_actor_id(PROFILE_STAR, s))
            if ((((daStar_c *)s)->mStarID & 15) == s_lv13_g7a.key[k] && (s->create_param & 0xf0) == 0x40 &&
                coop_world_wid(s) == COOP_WID_NONE && coop_lv13_g7a_far(s, s_lv13_g7a.at[k][0], s_lv13_g7a.at[k][2]) < 600)
                break;
        if (s == 0)
            continue; /* (fallen off: no star) */
        e.type = COOP_WEV_LEVEL;
        e.from = 0;
        e.wid = COOP_WID_NONE;
        e.arg[0] = COOP_G7A_LV_ROCK;
        e.arg[1] = s_lv13_g7a.key[k];
        p.x = s_lv13_g7a.at[k][0];
        p.y = s_lv13_g7a.at[k][1];
        p.z = s_lv13_g7a.at[k][2];
        coop_wps_put_pos(e.arg + 2, &p);
        if (coop_world_send(&e))
            G7LV_ST(0);
    }
    s_lv13_g7a.uid[0] = s_lv13_g7a.uid[1] = 0;
    for (a = dActor_c::find_with_actor_id(PROFILE_GORO_ROCK, 0); a != 0 && n < 2; a = dActor_c::find_with_actor_id(PROFILE_GORO_ROCK, a))
        if (((daGrock_c *)a)->m_type == COOP_G7A_GROCK_STAR && !a->should_be_killed) {
            s_lv13_g7a.uid[n] = a->unique_id;
            s_lv13_g7a.at[n][0] = a->m_pos.x;
            s_lv13_g7a.at[n][1] = a->m_pos.y;
            s_lv13_g7a.at[n][2] = a->m_pos.z;
            s_lv13_g7a.key[n++] = (u8)(((daGrock_c *)a)->mStarID & 15);
        }
}
/* (key 0x59) a member's player broke its star rock: our copy broken as there (rolling_rock.cpp's
   handle_cylinder_hit, its star below), its launcher's star rock out for good (its star is), its star out here
   from where it broke there, flying to its mark (the breaker's cinematic: coop_world_in's g_coop_cine_ctx) */
static int coop_lv13_g7a_level_in(const CoopWorldEv *e) {
    dActor_c *a, *r = 0;
    daGrock_c *g;
    FxVec3 p;
    u32 key = e->arg[1];
    s32 bd = 0x7fffffff, d;
    int k, ar = -1; /* (no copy of the rock here: its star in its launcher's area, G7b) */
    if (e->arg[0] != COOP_G7A_LV_ROCK)
        return 0;
    coop_wps_get_pos(e->arg + 2, &p);
    for (a = dActor_c::find_with_actor_id(PROFILE_GORO_ROCK, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_GORO_ROCK, a)) {
        g = (daGrock_c *)a;
        if (a->should_be_killed || (g->mStarID & 15) != key)
            continue;
        if (g->m_type == COOP_G7A_GROCK_STAR_SPAWNER) {
            g->m_star_rock_out = 1;
            ar = a->m_area_id;
        }
        else if (g->m_type == COOP_G7A_GROCK_STAR && (d = coop_lv13_g7a_far(a, p.x, p.z)) < bd) {
            bd = d;
            r = a;
        }
    }
    if (r != 0) {
        play_bank3_sound_at_position(NCS_SE_SCT_ROCK_BURST, &r->m_cam_space_pos);
        r->triple_poof_dust();
        ParticleFx::EffectSystem::new_simple(PTCL_BIG_STEELIE_BREAK, r->m_pos.x, r->m_pos.y, r->m_pos.z);
        r->untrack_star(((daGrock_c *)r)->m_track_star_id);
        r->mark_for_destruction();
        for (k = 0; k < 2; k++)
            if (s_lv13_g7a.uid[k] == r->unique_id)
                s_lv13_g7a.uid[k] = 0; /* (not ours to tell) */
        G7LV_ST(1);
    }
    if (coop_wps_taken_of(key) == 0 && coop_wps_star_near(key, 0) == 0 &&
        dActor_c::spawn(PROFILE_STAR, key | 0x40, p, 0, r != 0 ? r->m_area_id : ar, -1) != 0)
        G7LV_ST(2);
    return 1;
}
/* (its CLOCK gate, coop_native/clock.inc) a launcher behind its decider by e updates: past one period, all but
   that period jumped (its timer and count as its updates leave them, no rock made: their rocks are out of
   their way by then), the rest replayed; CAN: 1 (no net in HMC: a gap up to COOP_WCLK_FF_FAR jumped, not dropped) */
static s32 coop_lv13_g7a_clk(dActor_c *a, int op, s32 e, int n) {
    daGrock_c *g = (daGrock_c *)a;
    u32 t, th, d, k = 0, j;
    s32 dist;
    (void)n;
    if (a->actor_id_value != PROFILE_GORO_ROCK || g->m_type > COOP_G7A_GROCK_STAR_SPAWNER)
        return 0;
    if (op == COOP_LV_CLK_CAN)
        return 1;
    if (op != COOP_LV_CLK_GATE || e <= COOP_G7A_GROCK_FAR)
        return 0;
    j = (u32)e - COOP_G7A_GROCK_FAR;
    t = g->m_state_timer;
    dist = a->dist_to_c_player();
    if (dist > FX32_CONST(1500)) { /* (daGrock_c::behavior: past th, a rock and the timer back to 0, then +1) */
        th = dist < FX32_CONST(6000) ? COOP_G7A_GROCK_NEAR : COOP_G7A_GROCK_FAR;
        d = t >= th ? 0 : th - t;
        if (j > d) {
            k = 1 + (j - 1 - d) / th;
            t = 1 + (j - 1 - d) % th;
        } else {
            t += j;
        }
    } else {
        t += j;
    }
    g->m_state_timer = (u16)(t > 0xffff ? 0xffff : t);
    k += g->m_spawn_count;
    g->m_spawn_count = (u8)(k > COOP_G7A_GROCK_FIVE ? COOP_G7A_GROCK_FIVE : k); /* (5 and more: its next one a star rock) */
    coop_wclk_tick_set(a, coop_wclk_tick(a) + j);
    G7LV_ST(7);
    return (s32)j;
}
#pragma section coop_lv13 end

/* ======== 6 BoB, 22 TTM, 24 and 25 THI: the iron balls, born shared (their lines below, in each level's section) ======== */
/* (G7a 28/12) A spawner (IRONBALL variant 0) sends a ball down its slope when the player nearest it is under it and
   512 to 7000 away (rolling_iron_ball.cpp:476-533): each console its own nearest player, its own count, so their
   balls rolled at other places of the slope, or on one console alone (G12's scanner: THI's tiny island 2300 apart,
   the huge one one-sided 7.1 s; BoB's summit 19.5 s). Its decider's spawner makes them now (AUTH: the level's
   authority, none has a death id), the others' spawn none (ONE: its call site tests its spawn; their timer runs,
   their count stays 0), and the core makes their copy at its place on its course (PLACE: its angle), rolling the
   same slope by its own code (no class line: no snapshot spent). A ball's init takes its variant from its param and
   keeps the rest (create_param >>= 4, rolling_iron_ball.cpp:581-583), and its word sends create_param: its born,
   ours, puts its spawner's back (the param it was made with, read at its init alone), so the copy's init finds the
   same variant and path (ibllean's copies, without it: a spawner each, still: G7a's thit cells 28/12). TTM's since
   l54 (BOT-S4's ttm.62 2J on l51: 782 apart for 1.6 s), once its overlay had room. Their spawners out of the CLOCK
   list (w_clock.inc). The tiny island's born its own: its spawner on its path's first node (WP-B4 28/12) */
#define COOP_G7A_IBL_LINE(born) \
    {PROFILE_IRONBALL, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE | COOP_WDF_AUTH, 0, 0, born, 0, 0, 0, 0, 0, 0, 0}
#define COOP_G7A_IBL_BORN(name) \
    static void name(dActor_c *a, dActor_c *parent, int made) { \
        if (!made && parent != 0) \
            a->create_param = parent->create_param; \
    }
/* (G7a 28/12, l46) The balls born before a member came: nobody tells him of them (CORE-API.md §11: a member who
   comes is not told the ones born before, their lives being short), so each one rolled on its console alone to its
   end (BOT-S5's s5p, thi.1 2J on l43lean: from the session's start, 7.2 s at Mario's only, two places 2,464 apart
   10.2 s, 3.0 s at Luigi's only, all with no wid: born while each one was there alone). At a member's arrival every
   console ends its spawners' rolling balls (path_slope, roll_off, path_ramp: past free_roll; their spawners' counts
   back by their cleanup); the authority's spawners make the next ones, shared. BoB's two placed free-rolling ones
   (variant 1, param 0x0f01, s_bombhei_map_area0_objects: no spawner's) stay, back only at a reload (G7b's review).
   Each package's frame, at its start (WP-W's in BoB and the tiny island, ours in the huge one; in TTM, our package's
   frame alone) */
#define COOP_G7A_IBL_COME(name) \
    static u32 name##_mem; /* (its bss: 0 at each load) the members last frame (0: no session) */ \
    static void name(void) { \
        u32 m = coop_world_on() ? coop_world_members() : 0; \
        dActor_c *a = 0; \
        if (m & ~name##_mem & ~(1u << coop_world_me())) \
            while ((a = dActor_c::find_with_actor_id(PROFILE_IRONBALL, a)) != 0) \
                if (((daIbl_c *)a)->m_variant > da_ibl_kind_free_roll && !a->should_be_killed) /* (a spawner's ball: G7b) */ \
                    a->mark_for_destruction(); \
        name##_mem = m; \
    }

/* ======== 24 THI (huge): the fire piranha plants' star, their fireballs; its iron balls; its Lakitus ======== */
#pragma section coop_lv24 begin
/* (G7a 28/12, SYNC-AUDIT.md's 9) its Lakitus and their Spinies, RR's way (w_g7a_jgm.inc): each console's own
   Spinies till now (as the Sunshine Isles': 260 to 650 apart in 2J, l61). Their frame ours (coop_lv24_g7a_frame),
   their stream WP-W's package's (coop_lv24_wpw's stream_out and stream_in): no line of their own, 0 resident */
#define G7J(x) coop_lv24_##x
#define G7JS(x) s_g7a24_##x
#include "coop_world/w_g7a_jgm.inc"
#undef G7J
#undef G7JS
static struct {
    u8 seen, key, done, wait; /* (seen: one of them here, its star's id known) */
    s32 at[3];                /* the last one alive's place (x, y, z: no FxVec3 in a static) */
} s_lv24_g7a;
COOP_G7A_IBL_COME(coop_lv24_g7a_come)
/* their star out at p: those still alive here killed (their leader left as their counter, its count short: gone, as
   where its count made their star), its star out unless here already, in nobody's cinematic. After our wait, or at
   once on the BORN of a console where it came out (WP-S 28/12: BOT-S5's s5v thi.1 4J, l46lean: Luigi's out, Wario's
   2.9 s later: its fifth's death there waited its KILL, its HIT lost, the plant down there, 60 frames
   (COOP_NOLS_KILL_LATER, nols.inc), then our wait). tell: ours after our wait, its BORN to the others still waiting */
static void coop_lv24_g7a_out(const FxVec3 *p, int tell) {
    dActor_c *a;
    u8 kc;
    s_lv24_g7a.done = 1;
    for (a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, a))
        if (a->m_death_table_id >= 0 && !a->should_be_killed)
            a->kill_and_track_in_death_table();
    if (coop_wps_taken_of(s_lv24_g7a.key) != 0 || coop_wps_star_near(s_lv24_g7a.key, 0) != 0)
        return; /* (counted here: its own star) */
    kc = g_coop_cine_ctx;
    g_coop_cine_ctx = 7; /* (nobody's cinematic: cine.inc) */
    if ((a = dActor_c::spawn(PROFILE_STAR, s_lv24_g7a.key | 0x40, *p, 0, -1, -1)) != 0) {
        G7LV_ST(3);
        if (tell)
            coop_wps_born_out(COOP_WPS_C_BORN, s_lv24_g7a.key | 0x40, &a->m_pos);
    }
    g_coop_cine_ctx = kc;
}
static void coop_lv24_g7a_frame(void) {
    dActor_c *a;
    daFPkn_c *f, *ldr = 0, *up = 0;
    daStar_c *s;
    FxVec3 p;
    int live = 0, out = 0;
    u32 lid = 0;
    coop_lv24_g7a_come(); /* (its iron balls at a member's arrival) */
    coop_lv24_frame();    /* (its Lakitus and their Spinies, w_g7a_jgm.inc: each other frame, the world off too) */
    if (!coop_world_on() || s_lv24_g7a.done)
        return;
    for (a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, a)) {
        s16 w = a->m_death_table_id;
        f = (daFPkn_c *)a;
        if (w < 0)
            continue;
        s_lv24_g7a.seen = 1;
        s_lv24_g7a.key = (u8)(f->mStarID & 15);
        if (!death_table_get_bit(w)) {
            s_lv24_g7a.at[0] = a->m_pos.x;
            s_lv24_g7a.at[1] = a->m_pos.y;
            s_lv24_g7a.at[2] = a->m_pos.z;
            if (!a->should_be_killed) {
                live++;
                out += f->m_emerged != 0;
                if (up == 0)
                    up = f;
            }
        }
        if (f->m_group_leader_id != 0) { /* (state_init ran: its leader's id, the leader's its own) */
            lid = (u32)f->m_group_leader_id;
            if (lid == f->unique_id && !a->should_be_killed)
                ldr = f;
        }
    }
    if (ldr == 0 && up != 0 && lid != 0 && dActor_c::find_with_id(lid) == 0) {
        /* their leader gone here (another console's defeat of it, its KILL): the first one alive leads them, as
           state_init makes one, its counts as this console sees them (the dead: those not here alive) */
        up->m_respawn_mode = 1;
        up->m_star_marker_idx = -1;
        up->m_group_alive_count = (u8)out;
        up->m_group_defeated_count = (u8)(COOP_G7A_PKN_N - live);
        for (a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_FIREPAKUN, a))
            ((daFPkn_c *)a)->m_group_leader_id = (s32)up->unique_id;
        G7LV_ST(8);
    }
    if (!s_lv24_g7a.seen)
        return; /* (all five dead before we came, none of them here: their star, if out somewhere, came with WP-S's BORN_OLD) */
    if (live != 0) {
        s_lv24_g7a.wait = 0;
        return;
    }
    /* none of them alive here: those beaten before we came too, killed at our meeting before we saw them (BOT-S5's
       s5e, B's review: counted by the death ids seen, they were not, and no star came out for a late one) */
    if (s_lv24_g7a.wait == 0 && (s = coop_wps_star_near(s_lv24_g7a.key, 0)) != 0 &&
        !coop_wps_born_out(COOP_WPS_C_BORN, s_lv24_g7a.key | 0x40, &s->m_pos))
        return; /* (their star out here as they all died: our fifth's death made it, retail's (fire_piranha_plant.cpp:
                   470-492). Its BORN to the others, theirs out at once (below); the queue full: again next frame) */
    if (++s_lv24_g7a.wait < COOP_G7A_PKN_WAIT)
        return;
    p.x = s_lv24_g7a.at[0];
    p.y = s_lv24_g7a.at[1];
    p.z = s_lv24_g7a.at[2];
    coop_lv24_g7a_out(&p, 1);
}
/* (WP-W's package of THI, coop_lv24_wpw: its level_in) their star's BORN (w_star.inc's COOP_WPS_C_BORN, the param
   its star's: none of w_star.inc's own, which plays only the 100 coins'): out here now, at its place there */
static int coop_lv24_g7a_level_in(const CoopWorldEv *e) {
    FxVec3 p;
    if (e->arg[0] != COOP_WPS_C_BORN || e->arg[1] != (u8)(s_lv24_g7a.key | 0x40) || !s_lv24_g7a.seen || s_lv24_g7a.done)
        return 0;
    coop_wps_get_pos(e->arg + 2, &p);
    coop_lv24_g7a_out(&p, 0);
    return 1;
}
/* the plants' fireballs, born shared (G7a 28/12). Each plant spat its own at its frame of its own animation, aimed at
   its console's nearest player (fire_piranha_plant.cpp:404-427), so a fireball flew on one screen alone, burning
   there (BOT-S5's s5g, t3lean: 38 lasting, up to 3.8 s). Their plant's decider makes them now, the others' spit none
   (ONE: spawn_fireball tests its spawn, game_actor.cpp:796), and the core makes their copy at its place: spawned
   with no angle, it gets here what spawn_fireball and the plant gave the first (its speeds, 30 and 10; the plant's
   aim, its heading as PLACE's, its pitch 22.5 degrees), so it flies the same line (KEEPS_HEADING: variant 3, the
   plants' alone), its link's few frames behind. A hit on a player there ends it there and, replayed, here (cc.inc:
   its wid). (l51, B's s5y on THI 1 4J, l48: a copy's trail on two screens 0.5 and 1 s after the first had gone.) A
   copy began a new flight at its PLACE, where the first was at its tell: its speed 30 again, its distance flown 0,
   so 1,500 more to fly and the same line done faster. Its flight so far is its drop under its plant's mouth (the
   plant's m_max_scale x 0x5a, fire_piranha_plant.cpp:424) over sin 22.5 degrees (x 167/64), and its speed the
   first's after that much (30, 0x999 less a frame, down to 10: piranha_fireball.cpp:257). It ends where the first
   did, as late as its link (its DESPAWN's): it may outlive that 8 frames, no longer 30 (what a hit on a player at
   another console ended there and here) */
#define COOP_G7A_FBL_MOUTH 0x5a /* (fire_piranha_plant.cpp's PKN_MOUTH_HEIGHT) */
#define COOP_G7A_FBL_STEP 0x999 /* (piranha_fireball.cpp's FPKN_ACCEL_STEP) */
static void coop_lv24_g7a_fball(dActor_c *a, dActor_c *parent, int made) {
    s32 v = FX32_CONST(30), d = 0, w, path = 0;
    if (!made)
        return;
    a->m_angle.y = a->m_prev_angle.y;
    a->m_angle.x = a->m_prev_angle.x = (s16)DEG(22.5);
    if (parent != 0 &&
        (path = parent->m_pos.y + ((daFPkn_c *)parent)->m_max_scale * COOP_G7A_FBL_MOUTH - a->m_pos.y) > 0) {
        if (path > FX32_CONST(600)) /* (past 1,500 to fly: its end at once; no overflow below) */
            path = FX32_CONST(600);
        path = path * 167 >> 6;
        for (; v > FX32_CONST(10); v = w) {
            w = v - COOP_G7A_FBL_STEP;
            if (w < FX32_CONST(10))
                w = FX32_CONST(10);
            if ((d += w) > path)
                break;
        }
    } else
        path = 0;
    a->m_horz_speed = v;
    ((daFPknBall_c *)a)->m_distance_flown = path;
    ((daFPknBall_c *)a)->m_target_speed = FX32_CONST(10);
}
COOP_G7A_IBL_BORN(coop_lv24_g7a_ibl)
/* (G7a 28/12) the five's phase, as the small ones' (w_fpkn.inc's COOP_FPKN_PHASE): their class, their decider the
   nearest player's console (their fireballs' maker too, ONE: the authority's till now), in WP-W's package (its cls) */
COOP_FPKN_PHASE(24)
static CoopWorldClass s_lv24_g7a_fpk = {PROFILE_FIREPAKUN, 2, COOP_WCF_NEAREST, coop_lv24_fpkn_put, coop_lv24_fpkn_take, 0};
static const CoopWorldClass *coop_lv24_g7a_cls(u16 profile) { return profile == PROFILE_FIREPAKUN ? &s_lv24_g7a_fpk : 0; }
static CoopWorldDyn s_lv24_g7a_dyn[] = {
    {PROFILE_FPAKUN_BALL, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 8, 0, coop_lv24_g7a_fball, 0, 7, 3, 0, 0, 0, 0},
    COOP_G7A_IBL_LINE(coop_lv24_g7a_ibl),
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv24_g7a_tab = {s_lv24_g7a_dyn}; /* (WP-W's package of THI, coop_lv24_wpw: its tab) */
#pragma section coop_lv24 end

/* ======== 43 the Sunshine Isles: their Lakitus and their Spinies ======== */
/* (G7a 28/12, SYNC-AUDIT.md's 9) RR's way (w_g7a_jgm.inc): each console's own Spinies till now (the stars' bot's
   sunshine 2J on l61: 260 to 650 apart for 12.7, 11.0 and 5.7 s). Our package, its line in lv_pkgs.inc */
#pragma section coop_lv43 begin
#define G7J(x) coop_lv43_##x
#define G7JS(x) s_g7a43_##x
#include "coop_world/w_g7a_jgm.inc"
#undef G7J
#undef G7JS
CoopLvPkg coop_lv43_g7a = {COOP_LV_MAGIC, SUBLEVEL_VS_ISLAND, {0, 0, 0}, 0, coop_lv43_frame, 0, 0, 0, coop_lv43_jugem_out,
                           coop_lv43_jugem_in, 0};
#pragma section coop_lv43 end

/* ======== 25 THI (tiny): its iron balls ======== */
#pragma section coop_lv25 begin
/* (G7a 28/12, WP-B4's reading of the Fort's, BOT-S6's s75) Its spawner stands on its path's first node
   (tiny_huge_island_tiny.cpp: (-1355, 80, -633), path 0's node 0): the decider's ball, born there, skips that node at
   its init (rolling_iron_ball.cpp:594-597) and heads for the next, (-1415, 28, -686), down the slope; the core's
   copy, put where that ball was a frame on, does not: it headed back up for the node behind it, round it, then down,
   behind the decider's all the way (the Fort's: 300-400). The copy's path now the decider's ball's, from the first
   node for the second (WP-B4's coop_lv42_b4_ibl, w_b4_lv.inc). BoB's, the huge island's and TTM's spawners stand 129
   to 615 before their first node: both head for it there, COOP_G7A_IBL_BORN's */
static void coop_lv25_g7a_ibl(dActor_c *a, dActor_c *parent, int made) {
    daIbl_c *b = (daIbl_c *)a;
    if (!made) {
        if (parent != 0)
            a->create_param = parent->create_param;
    } else if (b->m_path_node_index == 0) { /* (the core's copy, its init past, its course PLACE's) */
        b->m_prev_node_pos = b->m_next_node_pos; /* (its init's next: the first node) */
        b->m_path_node_index = 1;
        b->m_path_ptr.get_node(b->m_next_node_pos, 1);
    }
}
static CoopWorldDyn s_lv25_g7a_dyn[] = {COOP_G7A_IBL_LINE(coop_lv25_g7a_ibl), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv25_g7a_tab = {s_lv25_g7a_dyn}; /* (WP-W's package of THI's tiny island, coop_lv25_wpw: its tab) */
COOP_G7A_IBL_COME(coop_lv25_g7a_come) /* (WP-W's frame of the tiny island calls it) */
#pragma section coop_lv25 end

/* ======== 6 BoB: its iron balls (the summit's) ======== */
#pragma section coop_lv06 begin
COOP_G7A_IBL_BORN(coop_lv06_g7a_ibl)
static CoopWorldDyn s_lv06_g7a_dyn[] = {COOP_G7A_IBL_LINE(coop_lv06_g7a_ibl), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv06_g7a_tab = {s_lv06_g7a_dyn}; /* (WP-W's package of BoB, coop_lv06_wpw: its tab) */
COOP_G7A_IBL_COME(coop_lv06_g7a_come) /* (WP-W's frame of BoB calls it) */
#pragma section coop_lv06 end

/* ======== 22 TTM: its iron balls (its one spawner, param 0x20, as the tiny island's), our package ======== */
#pragma section coop_lv22 begin
COOP_G7A_IBL_BORN(coop_lv22_g7a_ibl)
/* (B 28/12, G7a's OK) its Monty Moles' rocks (w_rock.inc) */
static CoopWorldDyn s_lv22_g7a_dyn[] = {COOP_G7A_IBL_LINE(coop_lv22_g7a_ibl), COOP_ROCK_LINE(22), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv22_g7a_tab = {s_lv22_g7a_dyn};
COOP_G7A_IBL_COME(coop_lv22_g7a_come) /* (its frame) */
CoopLvPkg coop_lv22_g7a = {COOP_LV_MAGIC, SUBLEVEL_HIGH_MT, {0, 0, 0}, 0, coop_lv22_g7a_come, 0, 0, 0, 0, 0, 0, &s_lv22_g7a_tab};
#pragma section coop_lv22 end
#undef COOP_G7A_IBL_LINE
#undef COOP_G7A_IBL_BORN
#undef COOP_G7A_IBL_COME

/* ======== 19 SL: the snowman's breath ======== */
#pragma section coop_lv19 begin
static u32 s_lv19_g7a_mem; /* the members told (its talk over here) */
static void coop_lv19_g7a_frame(void) {
    dActor_c *a;
    CoopWorldEv e;
    u32 m;
    if (!coop_world_on()) {
        s_lv19_g7a_mem = 0;
        return;
    }
    m = coop_world_members() & ~(1u << coop_world_me());
    s_lv19_g7a_mem &= m; /* (one gone: told again if it comes back) */
    if ((m & ~s_lv19_g7a_mem) == 0)
        return;
    a = dActor_c::find_with_actor_id(PROFILE_SNOWMAN_BREATH, 0);
    if (a == 0 || !((daSnmBth_c *)a)->m_talk_done)
        return;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = COOP_WID_NONE;
    e.arg[0] = COOP_G7A_LV_SNM;
    if (coop_world_send(&e))
        s_lv19_g7a_mem = m; /* (a member come since: told again) */
}
static int coop_lv19_g7a_level_in(const CoopWorldEv *e) {
    daSnmBth_c *s;
    if (e->arg[0] != COOP_G7A_LV_SNM)
        return 0;
    s = (daSnmBth_c *)dActor_c::find_with_actor_id(PROFILE_SNOWMAN_BREATH, 0);
    if (s != 0 && !s->m_talk_done && s->m_talk_state == 0) {
        s->m_talk_done = 1; /* (its breath now, as there; a talk begun here ends as it is: G12) */
        s_lv19_g7a_mem = coop_world_members() & ~(1u << coop_world_me()); /* (they know) */
        G7LV_ST(5);
    }
    return 1;
}
#pragma section coop_lv19 end

/* ======== 10 CCM: the slide's star ======== */
#pragma section coop_lv10 begin
static u8 s_lv10_g7a_told; /* its star told (cleared once it is gone) */
static void coop_lv10_g7a_frame(void) {
    dActor_c *a;
    daStar_c *s;
    CoopWorldEv e;
    int seen = 0;
    if (!coop_world_on())
        return;
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) {
        s = (daStar_c *)a;
        if ((s->mStarID & 15) != COOP_G7A_CCM_STAR || (a->create_param & 0xf0) != 0x40 || coop_world_wid(a) != COOP_WID_NONE)
            continue;
        seen = 1;
        if (s_lv10_g7a_told || s->m_state != daStar_c::STATE_IDLE || a->should_be_killed || s->m_player != 0)
            continue;
        e.type = COOP_WEV_LEVEL;
        e.from = 0;
        e.wid = COOP_WID_NONE;
        e.arg[0] = COOP_G7A_LV_SLIDE;
        e.arg[1] = COOP_G7A_CCM_STAR;
        coop_wps_put_pos(e.arg + 2, &a->m_pos);
        if (coop_world_send(&e)) {
            s_lv10_g7a_told = 1; /* (landed: where it stands there) */
            G7LV_ST(4);
        }
    }
    if (!seen)
        s_lv10_g7a_told = 0;
}
/* (key 0x5a) a member's slide star landed there: ours where it stands. WP-S's arrival made a copy of it
   in flight (our level's state out 30 frames after a new member, the player back from the slide one:
   coop_wps_born_in, as it stands, up in the air there): that copy goes, and one comes where it landed.
   Ours from our own ride (to its mark here too) stays, as does a copy already there */
static int coop_lv10_g7a_level_in(const CoopWorldEv *e) {
    dActor_c *a;
    daStar_c *s;
    FxVec3 p;
    if (e->arg[0] != COOP_G7A_LV_SLIDE)
        return 0;
    if (coop_wps_taken_of(COOP_G7A_CCM_STAR) != 0)
        return 1;
    coop_wps_get_pos(e->arg + 2, &p);
    for (a = dActor_c::find_with_actor_id(PROFILE_STAR, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) {
        s = (daStar_c *)a;
        if ((s->mStarID & 15) != COOP_G7A_CCM_STAR || a->should_be_killed || coop_world_wid(a) != COOP_WID_NONE || s->m_player != 0)
            continue;
        if ((a->create_param & 0xf0) == 0x40 || coop_w_abs((a->m_pos.x - p.x) >> 12) + coop_w_abs((a->m_pos.y - p.y) >> 12) +
                                                         coop_w_abs((a->m_pos.z - p.z) >> 12) < 100)
            return 1; /* (ours, or a copy where it landed) */
        a->mark_for_destruction(); /* (a copy made in flight) */
    }
    s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, COOP_G7A_CCM_STAR, p, 0, -1, -1);
    if (s != 0)
        s->add_star_marker(); /* (as coop_wps_born_in has it) */
    return 1;
}
#pragma section coop_lv10 end
#include "coop_world/w_g7a_fin.inc" /* (the castle grounds: the ending seen from both sides, G7a 29/12) */
