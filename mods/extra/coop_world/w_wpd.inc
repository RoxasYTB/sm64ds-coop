/* coop_world.cpp's part (classes.inc): WP-D, the scenery a player hits -- bricks,
   "?" blocks, posts, ice, Wario's black blocks, Whomp's Fortress' plank (1.4,
   COOP_NOLS; ~/youtube/drafts/stability-139/lots/wpd.md).

   A hit on level geometry (TerrainContactEvent::notify_*: a punch, a kick, a
   ground pound, a head bump, Mega, the cannon) is no collider meeting: no
   COOP_WEV_HIT goes out for it, and only our own player's state code calls
   them (a puppet's code does not run). So a brick broken over there stayed
   solid here, and a "?" block's prize came out on its hitter's console only.

   The hitter's console decides. coop_wpd_hit (mods/terrain_actor.cpp's
   notify_*, daPly_c::check_ceiling_hit in mods/player_states.cpp) plays the
   retail on_* here first, then, when our own player's hit changed one of these
   objects (broken, bounced, sunk, knocked over), sends that result. The others
   play the RESULT on their copy, not the hit: their puppet of the hitter is
   late and elsewhere, and the hit's verdict reads the hitter (its character,
   Mega, under water: is_hit_blocked reads the nearest player). A break runs
   with the hitter's g_actor_rng, as its kill did: its coins fly the same way on
   every console, and a "?" block's prize comes out from its hitter's seed
   (coop_wpd_bounce). What a block holds (its BLK_*_TAG's item, a red coin, a
   star) comes out of each console's own copy, from the same code: those are
   spawned objects (no id: the identities package's).

   What is broken for good goes in the death table, as an enemy killed does:
   our player's break (bricks, black blocks, ice: their kill() leaves no bit),
   and a "?" block whose star came out (no bit either; its coins' or 1-up's
   block has one), in a session even with nobody else in the level (a member
   arriving later). The core takes it from there (nols.inc, boss_arena.inc):
   its COOP_WEV_KILL to the others (60 frames later, nothing left to do: they
   played the break), the death rows to a console arriving or still loading
   (coop_gone_apply: gone with no sound, or never made). A red coin in a brick
   gone that way stays inside (no kill(), no notify_linked_actor): it comes
   out (coop_wpd_red_step). A switch's block (SW_BLOCK_L) has no bit: it comes
   back with its switch, as in retail. Out of a session nothing changes.

   Posts (PILE) and the Chain Chomp's gate (WANWAN_SHUTTER) are also shared
   by the 1.3.9 blob (coop_native/health_objects.inc, coop_object_fill): how
   far a post is pounded, every 45 frames, with no coins. Both bring a post to
   a depth, never further than asked, so neither plays twice: the event comes
   first (its coins and sound with it), the blob finds nothing left to do, and
   it still brings a console arriving up to date. The Chomp's own post has no
   id: Bob-omb Battlefield's package plays its pounds and the Chomp's release
   (coop_lv06_wpd, at the end).

   COOP_WEV_LEVEL, keys 0x48-0x4f (HOOKS.md wpd-level), played whether the
   object lives here or not. */
#include "game/actors/object/brick_block.h"
#include "game/actors/object/question_block.h"
#include "game/actors/object/stump.h"
#include "game/actors/object/knock_down_plank.h"
#include "game/actors/object/ice_block.h"
#include "game/actors/platform/ice_sheet.h"
#include "game/actors/enemy/chain_chomp.h"
#include "game/actors/item/coin.h"
#include "game/stage/stage_events.h"
#include "engine/math/course_random.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"

#define COOP_WPD_K_HIT 0x48 /* a hit's result: e.wid the object, arg[1] the code (COOP_WPD_*), arg[6] its
                               profile's low byte */
#define COOP_WPD_BREAK 1 /* its kill(): arg[2..5] the hitter's g_actor_rng before it (its coins) */
#define COOP_WPD_POP   2 /* a "?" block bounces: arg[2] its hitter's character (m_hitter_param, its
                            prize), arg[3] bit 0 hit from underneath (its jump), arg[4..5] its prize's seed */
#define COOP_WPD_SINK  3 /* a post sinks: arg[2..5] the rng (its coins), arg[7] (bit 0 off) its steps
                            left << 1 */
#define COOP_WPD_PLANK 4 /* the plank: arg[2] m_state, arg[3] m_knock_dir, arg[4..5] m_wobble_timer
                            (coop_lv07_wpd) */
#define COOP_WPD_POPS  4   /* "?" blocks bouncing at once with their prize's seed (coop_wpd_bounce) */
#define COOP_WPD_RED   32  /* frames between two looks for a red coin left in a brick that is no more */
#define COOP_WPD_WAIT  30  /* (WF) frames from a member's arrival to the plank's fall out to it */
/* (identities, CORE-API §11.1) a break's or a sink's coins are born in its hitter's player's code: here from
   its puppet, whose spawn gives 0 (dyn.inc's COIN line, ONE), its copies the hitter's. (WP-K 28/12: it sat under
   #ifdef COOP_WDF_MAKE, an enum, so off: a brick broken over there gave its 3 coins here too, ours alone, no
   wid, taken twice; the Secret of the Fort's front brick, l61 2J) */
#define COOP_WPD_PARENT(p) coop_world_parent_set((dActor_c *)(p))

#if COOP_DEBUG
/* lab counters (/api/mem at the xMAP's address): 0 results sent, 1 results played here,
   2 results with no object here (the core's KILL ends it when it comes), 3 death bits ours set
   (a break for good, a "?" block's star out), 4 red coins let out of a brick gone quietly,
   5 (WF) the plank's fall sent to a member arriving, 6 sends refused (queue full),
   7 results dropped (another kind of object under that id) */
extern "C" u32 g_coop_wpd_st[8];
u32 g_coop_wpd_st[8];
#define COOP_WPD_ST(i) (g_coop_wpd_st[i]++)
#else
#define COOP_WPD_ST(i) ((void)0)
#endif

static struct {
    u32 plyId;                    /* our player's unique_id: another one, another stage */
    u32 stump;                    /* (BoB) our player's pound on a post with no id, this frame: its unique_id (0: none) */
    u16 popW[COOP_WPD_POPS], popS[COOP_WPD_POPS]; /* "?" blocks bounced (wid, their prize's seed); popK the next */
    u8 popK, t, stumpLeft, pad;   /* (stumpLeft: that post's steps left) */
} s_wpd;

enum { COOP_WPD_NONE, COOP_WPD_KILLS, COOP_WPD_SWITCHED, COOP_WPD_HATENA, COOP_WPD_POST, COOP_WPD_BOARD };
/* what kind of ours a profile is (0: not ours): BLOCK_L to PILE (15..27), then three more */
static const u8 s_wpd_kinds[PROFILE_PILE - PROFILE_BLOCK_L + 1] = {
    COOP_WPD_KILLS,    /* BLOCK_L (kill(): gone for good) */
    COOP_WPD_KILLS,    /* DP_BLOCK_L */
    COOP_WPD_KILLS,    /* BLOCK_LL */
    COOP_WPD_KILLS,    /* ICE_BLOCK_LL */
    COOP_WPD_SWITCHED, /* SW_BLOCK_L (kill() hides it until its switch's bit changes) */
    COOP_WPD_HATENA,   /* HATENA_BLOCK */
    COOP_WPD_HATENA,   /* ITEM_BLOCK */
    COOP_WPD_HATENA,   /* VS_ITEM_BLOCK */
    COOP_WPD_HATENA,   /* CAP_BLOCK_M */
    COOP_WPD_HATENA,   /* CAP_BLOCK_W */
    COOP_WPD_HATENA,   /* CAP_BLOCK_L */
    COOP_WPD_NONE,     /* (HATENA_SWITCH) */
    COOP_WPD_POST,     /* PILE */
};
static int coop_wpd_kind(u32 profile) {
    if (profile - PROFILE_BLOCK_L <= PROFILE_PILE - PROFILE_BLOCK_L)
        return s_wpd_kinds[profile - PROFILE_BLOCK_L];
    if (profile == PROFILE_BK_FUTA || profile == PROFILE_ICE_BOARD ||
        profile - PROFILE_BK_LIFT01 <= PROFILE_BK_DOSSUNBAR_S - PROFILE_BK_LIFT01)
        return COOP_WPD_KILLS; /* (G7a 27/12: WF's tower steps and bars, 52-54, broken by a Mega player: kill() there and
                                  here; their class stays the CLOCK one, coop_world_pkg_class) */
    return profile == PROFILE_BK_BOTAOSI ? COOP_WPD_BOARD : COOP_WPD_NONE; /* (Whomp's plank: coop_lv07_wpd) */
}
/* (HOOKS.md g12-class) our profiles' class: no snapshot, no owner (the hitter's console decides each hit) */
static const CoopWorldClass s_wpd_class = {PROFILE_BLOCK_L, 0, 0, 0, 0, 0, 0};

static u32 coop_wpd_get32(const u8 *d) { return (u32)(d[0] | d[1] << 8 | d[2] << 16 | (u32)d[3] << 24); }
static void coop_wpd_put32(u8 *d, u32 v) { d[0] = (u8)v; d[1] = (u8)(v >> 8); d[2] = (u8)(v >> 16); d[3] = (u8)(v >> 24); }

/* what a hit may change, before and after it */
static u32 coop_wpd_state(const dActor_c *a, int k) {
    switch (k) {
    case COOP_WPD_KILLS:
        return a->should_be_killed;
    case COOP_WPD_SWITCHED:
        return ((const daObjBlockL_c *)a)->m_broken;
    case COOP_WPD_HATENA:
        return (u32)((const daObjHatenaBlock_c *)a)->m_state;
    case COOP_WPD_POST:
        return ((const daObjPile_c *)a)->m_steps_left;
    default: {
        const daObjBk_Botaosi_c *b = (const daObjBk_Botaosi_c *)a;
        return b->m_state | (u32)(u8)b->m_knock_dir << 8 | (u32)(u16)b->m_wobble_timer << 16;
    }
    }
}

/* ---- a "?" block's prize: the same on every console ----
   Its prize comes out 7 frames after its bounce, in its own code (update_bouncing), on each console
   at its own frame, with its own g_actor_rng: its coins (and a cap) would fly off differently on each.
   Its BOUNCING state's update in s_hatena_block_states (question_block.cpp's PMF table, filled when its
   code loads: {function, this adjustment << 1 | virtual}, called with blx) goes through coop_wpd_bounce,
   which runs its prize's frame from the seed its bounce came with (the hitter's), the same on every
   console. A block whose star comes out ends there with no death bit (its coins' and its 1-up's have
   one): in a session it gets one, so that a console arriving has no second star to take out of it. */
extern "C" void _ZN18daObjHatenaBlock_c15update_bouncingEv(void);
extern u32 s_hatena_block_states[3][2][2];
static void coop_wpd_pop_note(CoopWid w, u16 seed) {
    int k = s_wpd.popK;
    s_wpd.popW[k] = w;
    s_wpd.popS[k] = seed;
    s_wpd.popK = (u8)((k + 1) % COOP_WPD_POPS);
}
extern "C" void coop_wpd_bounce(daObjHatenaBlock_c *h) {
    CoopWid w = coop_world_wid(h);
    s32 r = g_actor_rng.value;
    u8 gone = h->should_be_killed;
    int k = COOP_WPD_POPS;
    if (h->m_bounce_timer <= 1 && w != COOP_WID_NONE) /* (its prize this frame) */
        for (k = 0; k < COOP_WPD_POPS && s_wpd.popW[k] != w; k++)
            ;
    if (k < COOP_WPD_POPS) {
        g_actor_rng.value = (s32)(s_wpd.popS[k] * 0x10001u ^ 0x5bd1e995u);
        s_wpd.popW[k] = COOP_WID_NONE;
    }
    h->update_bouncing();
    if (k < COOP_WPD_POPS)
        g_actor_rng.value = r;
    if (!gone && h->should_be_killed && coop_is_active()) {
        h->track_in_death_table(); /* (its star out: gone for good, as a coins' or a 1-up's block; in a
                                       session even alone in the level) */
        COOP_WPD_ST(3);
    }
}
static void coop_wpd_hook(void) {
    u32 *t = s_hatena_block_states[1][1];
    if (t[0] == (u32)_ZN18daObjHatenaBlock_c15update_bouncingEv && t[1] == 0)
        t[0] = (u32)coop_wpd_bounce; /* (its code loaded again: its table filled again) */
}

/* ---- our player's hit: the retail on_* here, then its result out ---- */
extern "C" void coop_wpd_hit(dActor_c *o, dActor_c *by, int kind) {
    s32 seed = g_actor_rng.value; /* (its kill's coins: the others start from the same) */
    int k = COOP_WPD_NONE;
    u32 was = 0, now;
    CoopWorldEv e;
    if (by == (dActor_c *)g_players[0] && coop_is_active())
        k = coop_wpd_kind(o->actor_id_value);
    if (k != COOP_WPD_NONE)
        was = coop_wpd_state(o, k);
    switch (kind) {
    case COOP_OBJ_POUND: o->on_ground_pounded(*by); break;
    case COOP_OBJ_ATK1: o->on_attacked1(*by); break;
    case COOP_OBJ_ATK2: o->on_attacked2(*by); break;
    case COOP_OBJ_KICK: o->on_kicked(*by); break; /* (COOP_OBJ_PUSH: no notify_* sends it) */
    case COOP_OBJ_CANNON: o->on_hit_by_cannon_blasted_char(*by); break;
    case COOP_OBJ_MEGA: o->on_hit_by_mega_char(*(daPly_c *)by); break;
    default: o->on_hit_from_underneath(*by); break;
    }
    if (k == COOP_WPD_NONE || (now = coop_wpd_state(o, k)) == was)
        return;
    if (k == COOP_WPD_KILLS) { /* broken for good: in a session even alone in the level (the death rows take
                                  it to a member arriving: coop_gone_apply), with the others here their KILL */
        o->track_in_death_table();
        COOP_WPD_ST(3);
    }
    if (!coop_world_on() || coop_world_wid(o) == COOP_WID_NONE) {
        if (k == COOP_WPD_POST) { /* (a post with no id: the Chain Chomp's, its pound told by BoB's package) */
            s_wpd.stump = o->unique_id;
            s_wpd.stumpLeft = (u8)now;
        }
        return; /* (nobody else in the level: nothing to play over there) */
    }
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = coop_world_wid(o);
    e.arg[0] = COOP_WPD_K_HIT;
    e.arg[6] = (u8)o->actor_id_value;
    switch (k) {
    case COOP_WPD_KILLS:
    case COOP_WPD_SWITCHED:
        e.arg[1] = COOP_WPD_BREAK;
        coop_wpd_put32(e.arg + 2, (u32)seed);
        break;
    case COOP_WPD_HATENA:
        if (now != daObjHatenaBlock_c::STATE_BOUNCING)
            return;
        e.arg[1] = COOP_WPD_POP;
        e.arg[2] = ((daObjHatenaBlock_c *)o)->m_hitter_param;
        e.arg[3] = kind == COOP_OBJ_UNDER;
        e.arg[4] = (u8)seed;
        e.arg[5] = (u8)(seed >> 8);
        coop_wpd_pop_note(e.wid, (u16)seed);
        break;
    case COOP_WPD_POST:
        if (now > was)
            return;
        e.arg[1] = COOP_WPD_SINK;
        coop_wpd_put32(e.arg + 2, (u32)seed);
        e.arg[7] = (u8)(now << 1);
        break;
    default:
        e.arg[1] = COOP_WPD_PLANK;
        e.arg[2] = (u8)now;
        e.arg[3] = (u8)(now >> 8);
        e.arg[4] = (u8)(now >> 16);
        e.arg[5] = (u8)(now >> 24);
        break;
    }
    if (coop_world_send(&e))
        COOP_WPD_ST(0);
    else
        COOP_WPD_ST(6);
}

/* ---- the others' results, on our copy ---- */
extern "C" void coop_wpd_level_in(const CoopWorldEv *e) {
    dActor_c *a;
    s32 r;
    int k;
    if (e->arg[0] != COOP_WPD_K_HIT)
        return;
    a = coop_world_find(e->wid);
    if (a == 0) {
        COOP_WPD_ST(2); /* (not made here yet: the core's KILL ends it, or never makes it) */
        return;
    }
    k = coop_wpd_kind(a->actor_id_value);
    if (k == COOP_WPD_NONE || (u8)a->actor_id_value != e->arg[6]) {
        COOP_WPD_ST(7);
        return;
    }
    COOP_WPD_ST(1);
    switch (e->arg[1]) {
    case COOP_WPD_BREAK:
        if (k == COOP_WPD_SWITCHED) {
            daObjBlockL_c *s = (daObjBlockL_c *)a;
            if (s->m_broken || Event::get_bit(s->mEventID) == 0)
                return; /* (already, or not out here: its switch's bit decides) */
        } else if (k != COOP_WPD_KILLS || a->should_be_killed) {
            return; /* (broken here too: two hits at once, one break) */
        }
        r = g_actor_rng.value;
        g_actor_rng.value = (s32)coop_wpd_get32(e->arg + 2);
        COOP_WPD_PARENT(coop_world_player(e->from));
        ((dBgActor_c *)a)->kill();
        COOP_WPD_PARENT(0);
        g_actor_rng.value = r;
        break;
    case COOP_WPD_POP: {
        daObjHatenaBlock_c *h = (daObjHatenaBlock_c *)a;
        if (k != COOP_WPD_HATENA || h->m_state != daObjHatenaBlock_c::STATE_IDLE || a->should_be_killed)
            return; /* (bounced or popped here already: two hits at once, one prize. A popped block is
                       hidden, out of reach, till it comes back: update_popped) */
        if (e->arg[3] & 1) { /* (from underneath: its jump, as on_hit_from_underneath) */
            h->m_vert_accel = -FX32_CONST(8);
            h->m_speed.y = FX32_CONST(30);
        }
        h->m_hitter_param = e->arg[2];
        h->change_state(daObjHatenaBlock_c::STATE_BOUNCING);
        coop_wpd_pop_note(e->wid, (u16)(e->arg[4] | e->arg[5] << 8));
        break;
    }
    case COOP_WPD_SINK: {
        daObjPile_c *p = (daObjPile_c *)a;
        int left = e->arg[7] >> 1;
        if (k != COOP_WPD_POST || p->m_busy || left >= p->m_steps_left)
            return; /* (as deep already: the blob, or our own pound) */
        Audio::play_bank3(NCS_SE_SCT_PILE_HIT, p->m_cam_space_pos);
        r = g_actor_rng.value;
        g_actor_rng.value = (s32)coop_wpd_get32(e->arg + 2);
        COOP_WPD_PARENT(coop_world_player(e->from));
        if (left == 0 && p->m_steps_left > 1)
            p->sink(1); /* (Wario's or Mega's: all at once) */
        while (p->m_steps_left > left)
            p->sink(0);
        COOP_WPD_PARENT(0);
        g_actor_rng.value = r;
        break;
    }
    } /* (COOP_WPD_PLANK: WF's package's, coop_lv07_wpd) */
}

/* a red coin in a brick (daCoin_c::link_to_block) that the core ended with no kill() (coop_gone_apply:
   a console arriving, or still loading): no brick of ours holds it any more, it comes out */
static void coop_wpd_red_step(void) {
    dActor_c *c, *b;
    for (c = dActor_c::find_with_actor_id(PROFILE_RED_COIN, 0); c != 0; c = dActor_c::find_with_actor_id(PROFILE_RED_COIN, c)) {
        if (((daCoin_c *)c)->m_in_brick_block == 0)
            continue;
        for (b = dActor_c::find_with_actor_id(PROFILE_BLOCK_L, 0); b != 0; b = dActor_c::find_with_actor_id(PROFILE_BLOCK_L, b))
            if (((daObjBlockL_c *)b)->m_linked_actor == c && !b->should_be_killed)
                break;
        if (b == 0) {
            ((daCoin_c *)c)->m_in_brick_block = 0;
            COOP_WPD_ST(4);
        }
    }
}

/* ---- each frame, before the stage runs (coop_world_pkg_frame) ---- */
extern "C" void coop_wpd_frame(void) {
    daPly_c *me = g_players[0];
    if (me == 0)
        return;
    if (me->unique_id != s_wpd.plyId) { /* another stage: no bounce of the last one's left */
        MI_CpuFill8(s_wpd.popW, 0xff, sizeof(s_wpd.popW)); /* (COOP_WID_NONE) */
        s_wpd.plyId = me->unique_id;
    }
    coop_wpd_hook();
    if (coop_world_on() && (++s_wpd.t % COOP_WPD_RED) == 0)
        coop_wpd_red_step();
}

/* ---- Whomp's Fortress (its overlay, OV015: CORE-API.md §10): the plank (BK_BOTAOSI, this
   level only). The others' knock on our copy (its hitter's console decides: knocked down or
   wobbling, which side), and its fall to a member arriving (it stays down, with no death bit) */
extern CoopLvPkg coop_lv07_wpd;
#pragma section coop_lv07 begin
static struct {
    u8 mask, t, pad[2]; /* (its BSS: from 0 at each entry) the members here, the wait for the newest */
} s_lv07_wpd;
static int coop_lv07_wpd_in(const CoopWorldEv *e) {
    dActor_c *a;
    daObjBk_Botaosi_c *b;
    if (e->arg[0] != COOP_WPD_K_HIT || e->arg[1] != COOP_WPD_PLANK)
        return 0;
    a = coop_world_find(e->wid);
    if (a == 0 || a->actor_id_value != PROFILE_BK_BOTAOSI)
        return 1;
    b = (daObjBk_Botaosi_c *)a;
    if (b->m_state >= 2 || e->arg[2] < b->m_state)
        return 1; /* (falling or down here: its own fall) */
    b->m_knock_dir = (s8)e->arg[3];
    b->m_wobble_timer = (s16)(e->arg[4] | e->arg[5] << 8);
    b->m_state = (u8)(e->arg[2] > 2 ? 2 : e->arg[2]); /* (down over there: it falls here) */
    return 1;
}
static void coop_lv07_wpd_frame(void) {
    dActor_c *a;
    CoopWorldEv e;
    u8 m = 0;
    if (coop_world_on())
        m = (u8)(coop_world_members() & ~(1u << coop_world_me()));
    if (m & ~s_lv07_wpd.mask)
        s_lv07_wpd.t = COOP_WPD_WAIT; /* (a member came: once it has settled in) */
    s_lv07_wpd.mask = m;
    if (s_lv07_wpd.t == 0 || --s_lv07_wpd.t != 0)
        return;
    for (a = dActor_c::find_with_actor_id(PROFILE_BK_BOTAOSI, 0); a != 0; a = dActor_c::find_with_actor_id(PROFILE_BK_BOTAOSI, a)) {
        daObjBk_Botaosi_c *b = (daObjBk_Botaosi_c *)a;
        if (b->m_state < 2 || a->should_be_killed || coop_world_wid(a) == COOP_WID_NONE)
            continue;
        MI_CpuClear8(&e, sizeof(e));
        e.type = COOP_WEV_LEVEL;
        e.wid = coop_world_wid(a);
        e.arg[0] = COOP_WPD_K_HIT;
        e.arg[1] = COOP_WPD_PLANK;
        e.arg[2] = 2;
        e.arg[3] = (u8)b->m_knock_dir;
        e.arg[6] = (u8)a->actor_id_value;
        if (coop_world_send(&e)) {
            COOP_WPD_ST(5);
        } else {
            s_lv07_wpd.t = 1; /* (the queue full: again next frame) */
            COOP_WPD_ST(6);
        }
    }
}
CoopLvPkg coop_lv07_wpd = {COOP_LV_MAGIC, SUBLEVEL_BATTAN_KING_MAP, {0, 0, 0}, 0, coop_lv07_wpd_frame, 0, coop_lv07_wpd_in, 0, 0, 0};
#pragma section coop_lv07 end

/* ---- Bob-omb Battlefield (its overlay: coop_lv06): the Chain Chomp's release (PILE, WANWAN_SHUTTER;
   the camera rule, user 26/12: its cinematic its pounder's only). Retail: its post (born from the chomp,
   no id) sinks a notch a pound (Wario's or Mega's: all three), and at 0 daWanwan_c's
   try_start_release_cutscene locks its nearest player (no-control kind 4), breaks out (state 3, its chain
   broken), takes the camera, smashes its gate (WANWAN_SHUTTER, step 6) and frees its nearest player at
   step 8. Before, the others saw its post sink and the chomp put away with its gate open, silently, 45 to
   90 frames late (the 1.3.9 blob: coop_native/health_objects.inc), and no release.
   Here our player's pounds on that post go out as they happen: their sound and depth over there, never its
   last notch (a post at 0 there would lock their nearest player). The console where the chomp breaks out
   with no word from another (the pounder's, whoever its lock took) tells the others: theirs breaks out too,
   state 3 set with no lock, at the pounder's frame (its first step's wait shortened by the frames since,
   coop_world_clock), its post down to 0 with its sound. WP-S's camera rule (coop_native/cine.inc) keeps
   their camera and their player's controls: their chomp is marked the pounder's (COOP_ACTOR_CINE, with
   COOP_CINE_NEAR: the one it faces at step 0 and frees at step 8 is the pounder's puppet), the mark kept
   to its end; step 8 ends with nobody locked here (coop_chomp_pin, coop_native/view.inc). The blob stays
   for a console arriving later (its gate's 7: the chomp put away, its gate open) and finds nothing left to
   do here (state 3: its cinematic ends it). (From WP-S's coop_lv06_wps, wps-cam-wip, 26/12.)
   From its first hop (step 1) each console plays the rest of it alone: its copy is no longer shared
   (m_death_table_id -1: no snapshots; retail's death table skips an id below 0, and the chomp sets no bit).
   Its hops, the hop to its anchor and the lunge at its gate start from where it stands (its ground: a
   height, its rest's) at fixed speeds, so they are the same everywhere; step 0 stands still, and its
   snapshots bring every copy to the same spot first. While shared, the walker's pull (classes.inc) put
   a copy back on its ground just after a hop had started there, and it hopped again at once: one hop
   ahead, its lunge 1.6 s early and up to ~500 units away (2J lab, chomp-1518, 26/12). */
#define COOP_WPD_K_CHOMP   0x49 /* BoB's Chain Chomp (its event: no wid, the level's one), by the sender's player: arg[1] the code */
#define COOP_WPD_C_SINK    1    /* its post sinks: arg[7] its steps left (one at least kept here) */
#define COOP_WPD_C_OUT     2    /* it breaks out: arg[2..5] the level clock (coop_world_clock) at its first frame */
#define COOP_WPD_CHOMP_WALK 1   /* (chain_chomp.cpp STATE_WALK) */
#define COOP_WPD_CHOMP_OUT 3    /* (chain_chomp.cpp STATE_ESCAPE_DEMO) */
extern CoopLvPkg coop_lv06_wpd;
#pragma section coop_lv06 begin
static struct {
    u32 chomp; /* (its BSS: from 0 at each entry) the chomp out by our pound or by another's word (its unique_id) */
    s32 clk;   /* (ours: its first frame's level clock, told until the queue takes it) */
    u8 tell, mark, pad[2]; /* tell: ours still to tell; mark: another's, its trigger's mark (kept to its end) */
} s_lv06_wpd;
static int coop_lv06_wpd_send(u8 code, u8 left, s32 clk) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = COOP_WID_NONE;
    e.arg[0] = COOP_WPD_K_CHOMP;
    e.arg[1] = code;
    coop_wpd_put32(e.arg + 2, (u32)clk);
    e.arg[7] = left;
    if (coop_world_send(&e)) {
        COOP_WPD_ST(0);
        return 1;
    }
    COOP_WPD_ST(6);
    return 0;
}
static int coop_lv06_wpd_in(const CoopWorldEv *e) {
    daWanwan_c *w;
    daObjPile_c *p;
    s32 d;
    int left;
    if (e->arg[0] != COOP_WPD_K_CHOMP)
        return 0;
    w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
    if (w == 0 || w->should_be_killed) {
        COOP_WPD_ST(2); /* (put away here: the blob, a console arriving) */
        return 1;
    }
    p = (daObjPile_c *)dActor_c::find_with_id(w->m_stump_unique_id);
    left = e->arg[1] == COOP_WPD_C_OUT ? 0 : (e->arg[7] != 0 ? e->arg[7] : 1);
    if (w->m_state == COOP_WPD_CHOMP_OUT || w->m_chain_broken)
        return 1; /* (out here already: ours, or its word came) */
    COOP_WPD_ST(1);
    if (p != 0 && left < p->m_steps_left) { /* (its busy flag: no coins at its bottom) */
        Audio::play_bank3(NCS_SE_SCT_PILE_HIT, p->m_cam_space_pos);
        while (p->m_steps_left > left)
            p->sink(0);
    }
    if (e->arg[1] != COOP_WPD_C_OUT)
        return 1;
#ifdef COOP_ACTOR_CINE
    COOP_ACTOR_CINE(w) = s_lv06_wpd.mark = (u8)((e->from + 1) | COOP_CINE_NEAR); /* (WP-S's camera rule) */
#endif
    s_lv06_wpd.chomp = (u32)w->unique_id;
    w->set_state(COOP_WPD_CHOMP_OUT); /* (try_start_release_cutscene's, without its lock) */
    w->m_chain_broken = 1;
    s_lv06_wpd.clk = (s32)coop_wpd_get32(e->arg + 2); /* (x171) its first frame's clock: ours to tell again (below) */
    d = coop_world_clock() - s_lv06_wpd.clk;
    if (d > 0)
        w->m_action_timer = (u16)(d < w->m_action_timer ? w->m_action_timer - d : 0);
    return 1;
}
static void coop_lv06_wpd_frame(void) {
    daWanwan_c *w = (daWanwan_c *)dActor_c::find_with_actor_id(PROFILE_WANWAN, 0);
    u32 st = s_wpd.stump;
    s_wpd.stump = 0;
    if (w == 0 || w->should_be_killed)
        return;
#ifdef COOP_ACTOR_CINE
    if ((u32)w->unique_id == s_lv06_wpd.chomp && s_lv06_wpd.mark != 0) /* (the pounder's to its end: a hit of ours on it rewrites it, cc.inc) */
        COOP_ACTOR_CINE(w) = (u8)((COOP_ACTOR_CINE(w) & COOP_CINE_HOLD) | s_lv06_wpd.mark);
#endif
    if (st != 0 && st == (u32)w->m_stump_unique_id && coop_world_on() && w->m_state != COOP_WPD_CHOMP_OUT)
        (void)coop_lv06_wpd_send(COOP_WPD_C_SINK, s_wpd.stumpLeft, 0); /* (our pound on its post, last frame) */
    /* (retail's try locks its nearest player: a puppet refuses (w_g7a.inc's guard), and the chomp stayed chained for as
       long as a player of another console stood nearer than its pounder. A post at 0 is our pound's: our player's lock) */
    if (w->m_state == COOP_WPD_CHOMP_WALK) {
        daObjPile_c *p = (daObjPile_c *)dActor_c::find_with_id(w->m_stump_unique_id);
        if (p != 0 && p->m_steps_left == 0 && g_players[0] != 0 && g_players[0]->set_no_control_state(PLAYER_NOCTRL_FACE_CAMERA, -1, 0)) {
            w->set_state(COOP_WPD_CHOMP_OUT);
            w->m_chain_broken = 1;
        }
    }
    if (w->m_state == COOP_WPD_CHOMP_OUT && (u32)w->unique_id != s_lv06_wpd.chomp) {
        /* out here with no word from another: ours (whoever its lock took: our player, or a puppet nearer) */
#ifdef COOP_ACTOR_CINE
        COOP_ACTOR_CINE(w) &= (u8)~7; /* (its first step runs after this: its cinematic ours) */
#endif
        s_lv06_wpd.chomp = (u32)w->unique_id;
        s_lv06_wpd.mark = 0;
        s_lv06_wpd.clk = coop_world_clock(); /* (its first update in the release: this frame's) */
        s_lv06_wpd.tell = (u8)coop_world_on();
    }
    if (w->m_state == COOP_WPD_CHOMP_OUT && w->m_release_step != 0 && w->m_death_table_id >= 0)
        w->m_death_table_id = -1; /* (its hops on: ours alone, as on every console; see above) */
    if (s_w.s.F == 2 && (u32)w->unique_id == s_lv06_wpd.chomp && w->m_state == COOP_WPD_CHOMP_OUT &&
        (s_lv06_wpd.mark == 0 || (!coop_w_has((s_lv06_wpd.mark & 7) - 1) && coop_world_am_authority())))
        s_lv06_wpd.tell = 1; /* (x171, WP-C 29/12: another's whose pounder left, by the authority, its word's clock:
                                else nobody told it, the newcomer's stayed chained 3-5 s, then the blob's 7 put it away
                                with no sound) (B 28/12) a member came while ours is out (F from 0 again; its frame 2: the newcomer's
                                pick of its authority made): told again, its first frame's clock. Out already on the
                                others (their test); the newcomer's breaks out late, from its post, where it stayed
                                chained 11.2 s till the blob's 7 put it away (BOT-S1, BoB 7, l41lean). Gone at the
                                release's end (its despawn step): no word after it, the blob's 7 then */
    if (s_lv06_wpd.tell && (!coop_world_on() || coop_lv06_wpd_send(COOP_WPD_C_OUT, 0, s_lv06_wpd.clk)))
        s_lv06_wpd.tell = 0; /* (told, or nobody left to tell; the queue full: again next frame) */
}
CoopLvPkg coop_lv06_wpd = {COOP_LV_MAGIC, SUBLEVEL_BOMBHEI_MAP, {0, 0, 0}, 0, coop_lv06_wpd_frame, 0, coop_lv06_wpd_in, 0, 0, 0};
#pragma section coop_lv06 end
