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
   every console. What a block holds (its BLK_*_TAG's item, a red coin, a star)
   comes out of each console's own copy, from the same code: those are spawned
   objects (no id: the identities package's).

   An object broken for good (not a switch's block, which comes back with its
   switch) has its id in this level's bitmap, on every console. A console
   arriving in the level gets the bitmap (COOP_WPD_K_SET, a chunk an event) and
   the plank's fall; what it has of those goes there with no sound and no
   prize (the others took them). An id that comes before its object (a console
   still loading) waits, looked for every 8 frames, 10 s at most.

   Posts (PILE) and the Chain Chomp's gate (WANWAN_SHUTTER) are also shared
   by the 1.3.9 blob (coop_native/health_objects.inc, coop_object_fill): how
   far a post is pounded, every 45 frames, with no coins. Both bring a post to
   a depth, never further than asked, so neither plays twice: the event comes
   first (its coins and sound with it), the blob finds nothing left to do, and
   it still brings a console arriving up to date. The Chomp's own post has no
   id: it stays the blob's.

   COOP_WEV_LEVEL, keys 0x48-0x4f (HOOKS.md wpd-level), played whether the
   object lives here or not. */
#include "game/actors/object/brick_block.h"
#include "game/actors/object/question_block.h"
#include "game/actors/object/stump.h"
#include "game/actors/object/knock_down_plank.h"
#include "game/actors/object/ice_block.h"
#include "game/actors/platform/ice_sheet.h"
#include "game/actors/item/coin.h"
#include "game/stage/stage_events.h"
#include "engine/math/course_random.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"

#define COOP_WPD_K_HIT 0x48 /* a hit's result: e.wid the object, arg[1] the code (COOP_WPD_*), arg[6] its
                               profile's low byte, arg[7] bit 0 broken for good (its id in the bitmap) */
#define COOP_WPD_K_SET 0x49 /* the level's broken ones (a console arriving): e.wid the chunk's first id,
                               arg[1..6] the next 48 ids' bits, arg[7] the level */
#define COOP_WPD_BREAK 1 /* its kill(): arg[2..5] the hitter's g_actor_rng before it (its coins) */
#define COOP_WPD_POP   2 /* a "?" block bounces: arg[2] its hitter's character (m_hitter_param, its
                            prize), arg[3] bit 0 hit from underneath (its jump), arg[4..5] its coins' seed */
#define COOP_WPD_SINK  3 /* a post sinks: arg[2..5] the rng (its coins), arg[7] (bit 0 off) its steps
                            left << 1 */
#define COOP_WPD_PLANK 4 /* the plank: arg[2] m_state, arg[3] m_knock_dir, arg[4..5] m_wobble_timer */
#define COOP_WPD_CHUNK 48  /* ids a COOP_WPD_K_SET carries */
#define COOP_WPD_WAIT  30  /* frames from a new member to our bitmap out to it */
#define COOP_WPD_PEND  75  /* looks (8 frames apart) for an id's object before it is dropped */
#define COOP_WPD_ROOM  12  /* our events queued past this: no chunk of the bitmap this frame */
#define COOP_WPD_WATCH 4   /* "?" blocks with a star bouncing at once (watched till they go) */
#define COOP_WPD_POPS  4   /* "?" blocks bouncing at once with their coins' seed (coop_wpd_coins) */
#ifdef COOP_WDF_MAKE
/* (identities, CORE-API §11.1) a break's coins are born, over there, in its hitter's player's code: here
   from its puppet, so that each copy takes the wid its hitter gave it, in order */
#define COOP_WPD_PARENT(p) coop_world_parent_set((dActor_c *)(p))
#else
#define COOP_WPD_PARENT(p) ((void)0)
#endif

/* lab counters (/api/mem at the xMAP's address): 0 results sent, 1 results played here,
   2 results with no object here (its id kept), 3 bitmap chunks sent, 4 ids taken from them,
   5 objects gone quietly (an id before or without its result), 6 sends refused (queue full),
   7 results dropped (another kind of object under that id) */
extern "C" u32 g_coop_wpd_st[8];
u32 g_coop_wpd_st[8];
#define COOP_WPD_ST(i) (g_coop_wpd_st[i]++)

static struct {
    u32 gone[COOP_WID_DIDS / 32]; /* broken for good, this level: ours and the others' */
    u32 pend[COOP_WID_DIDS / 32]; /* ...not found here yet (looked for in the frames after) */
    u32 plyId;                    /* our player's unique_id: another one, another stage */
    u32 mask;                     /* the members our bitmap went to */
    u16 watch[COOP_WPD_WATCH];    /* "?" blocks with a star, bouncing: gone for good when they go */
    u16 popW[COOP_WPD_POPS], popS[COOP_WPD_POPS]; /* "?" blocks bounced (wid, their coins' seed); popK the next */
    u8 popK, popPad[3];
    u8 resendT, resend, cursor;   /* a console arriving: the wait, then chunk by chunk */
    u8 pendN, t, board, pad[2];   /* board: the bitmap went out, WF's plank next (coop_lv07_wpd) */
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
    if (profile == PROFILE_BK_FUTA || profile == PROFILE_ICE_BOARD)
        return COOP_WPD_KILLS;
    return profile == PROFILE_BK_BOTAOSI ? COOP_WPD_BOARD : COOP_WPD_NONE; /* (Whomp's plank: coop_lv07_wpd) */
}
/* (HOOKS.md g12-class) our profiles' class: no snapshot, no owner (the hitter's console decides each hit) */
static const CoopWorldClass s_wpd_class = {PROFILE_BLOCK_L, 0, 0, 0, 0, 0, 0};

static u32 coop_wpd_bit(const u32 *m, u32 w) { return (m[w >> 5] >> (w & 31)) & 1; }
static void coop_wpd_set(u32 *m, u32 w) { m[w >> 5] |= 1u << (w & 31); }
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

/* a "?" block whose star comes out (its prize ends it with no death bit: a console arriving would
   still have it): watched from its bounce on, gone for good once it is gone (bob-omb instead: stays) */
static void coop_wpd_watch(dActor_c *a, CoopWid w) {
    int i;
    if ((a->actor_id_value != PROFILE_HATENA_BLOCK && a->actor_id_value != PROFILE_ITEM_BLOCK) ||
        ((daObjHatenaBlock_c *)a)->m_content_type != daObjHatenaBlock_c::CONTENT_STAR)
        return;
    for (i = 0; i < COOP_WPD_WATCH; i++)
        if (s_wpd.watch[i] == COOP_WID_NONE || s_wpd.watch[i] == w) {
            s_wpd.watch[i] = w;
            return;
        }
}
static void coop_wpd_watch_step(void) {
    int i;
    for (i = 0; i < COOP_WPD_WATCH; i++) {
        CoopWid w = s_wpd.watch[i];
        dActor_c *a;
        if (w == COOP_WID_NONE)
            continue;
        a = coop_world_find(w);
        if (a == 0)
            coop_wpd_set(s_wpd.gone, w); /* (its star out: gone) */
        else if (coop_wpd_kind(a->actor_id_value) == COOP_WPD_HATENA &&
                 ((daObjHatenaBlock_c *)a)->m_state == daObjHatenaBlock_c::STATE_BOUNCING)
            continue;
        s_wpd.watch[i] = COOP_WID_NONE;
    }
}

/* ---- a "?" block's coins: the same spray on every console ----
   Its prize comes out 7 frames after its bounce, in its own code (update_bouncing), on each console
   at its own frame, with its own g_actor_rng: its coins would fly off differently on each. The coins'
   row of s_hatena_block_prize_spawners (question_block.cpp's PMF table, in .bss, filled when its code
   loads: {function, this adjustment << 1 | virtual}, called with blx) goes through coop_wpd_coins,
   which sprays them from the seed its bounce came with (the hitter's), the same on every console. */
extern "C" void _ZN18daObjHatenaBlock_c17spawn_prize_coinsEv(void);
extern u32 s_hatena_block_prize_spawners[8][4][2];
static void coop_wpd_pop_note(CoopWid w, u16 seed) {
    int k = s_wpd.popK;
    s_wpd.popW[k] = w;
    s_wpd.popS[k] = seed;
    s_wpd.popK = (u8)((k + 1) % COOP_WPD_POPS);
}
extern "C" void coop_wpd_coins(daObjHatenaBlock_c *h) {
    CoopWid w = coop_world_wid(h);
    s32 r = g_actor_rng.value;
    int k;
    for (k = 0; k < COOP_WPD_POPS && (s_wpd.popW[k] != w || w == COOP_WID_NONE); k++)
        ;
    if (k < COOP_WPD_POPS) {
        g_actor_rng.value = (s32)(s_wpd.popS[k] * 0x10001u ^ 0x5bd1e995u);
        s_wpd.popW[k] = COOP_WID_NONE;
    }
    h->spawn_prize_coins();
    if (k < COOP_WPD_POPS)
        g_actor_rng.value = r;
}
static void coop_wpd_coins_hook(void) {
    u32 *t = s_hatena_block_prize_spawners[0][0];
    int k;
    for (k = 0; k < 4; k++, t += 2)
        if (t[0] == (u32)_ZN18daObjHatenaBlock_c17spawn_prize_coinsEv && t[1] == 0)
            t[0] = (u32)coop_wpd_coins; /* (its code loaded again: its table filled again) */
}

/* ---- our player's hit: the retail on_* here, then its result out ---- */
extern "C" void coop_wpd_hit(dActor_c *o, dActor_c *by, int kind) {
    s32 seed = g_actor_rng.value; /* (its kill's coins: the others start from the same) */
    int k = COOP_WPD_NONE;
    u32 was = 0, now;
    CoopWorldEv e;
    if (by == (dActor_c *)g_players[0] && coop_world_on() && coop_world_wid(o) != COOP_WID_NONE)
        k = coop_wpd_kind(o->actor_id_value);
    if (k != COOP_WPD_NONE)
        was = coop_wpd_state(o, k);
    switch (kind) {
    case COOP_OBJ_POUND: o->on_ground_pounded(*by); break;
    case COOP_OBJ_ATK1: o->on_attacked1(*by); break;
    case COOP_OBJ_ATK2: o->on_attacked2(*by); break;
    case COOP_OBJ_KICK: o->on_kicked(*by); break;
    case COOP_OBJ_PUSH: o->on_pushed(*by); break;
    case COOP_OBJ_CANNON: o->on_hit_by_cannon_blasted_char(*by); break;
    case COOP_OBJ_MEGA: o->on_hit_by_mega_char(*(daPly_c *)by); break;
    default: o->on_hit_from_underneath(*by); break;
    }
    if (k == COOP_WPD_NONE || (now = coop_wpd_state(o, k)) == was)
        return;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = coop_world_wid(o);
    e.arg[0] = COOP_WPD_K_HIT;
    e.arg[6] = (u8)o->actor_id_value;
    switch (k) {
    case COOP_WPD_KILLS:
        coop_wpd_set(s_wpd.gone, e.wid);
        e.arg[7] = 1;
        /* fall through */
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
        coop_wpd_watch(o, e.wid);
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

/* an object of ours gone here with no sound, no prize: the others' result, before we
   saw it (a console arriving, or one still loading) */
static void coop_wpd_quiet(dActor_c *a) {
    dBgActor_c *b = (dBgActor_c *)a;
    if (a->actor_id_value == PROFILE_BLOCK_L) { /* (a red coin inside: out, as its break does) */
        dActor_c *l = ((daObjBlockL_c *)a)->m_linked_actor;
        if (l != 0 && l->actor_id_value == PROFILE_RED_COIN)
            ((daCoin_c *)l)->m_in_brick_block = 0;
    }
    if (b->m_mesh_collider.is_enabled())
        b->m_mesh_collider.disable();
    a->mark_for_destruction();
    COOP_WPD_ST(5);
}

/* ---- the others' results, on our copy ---- */
static void coop_wpd_play(const CoopWorldEv *e) {
    dActor_c *a;
    s32 r;
    int k;
    if (e->wid >= COOP_WID_DIDS)
        return;
    if (e->arg[7] & 1)
        coop_wpd_set(s_wpd.gone, e->wid);
    a = coop_world_find(e->wid);
    if (a == 0) {
        COOP_WPD_ST(2);
        if (e->arg[7] & 1) { /* (its object later, or never: looked for a while) */
            coop_wpd_set(s_wpd.pend, e->wid);
            s_wpd.pendN = 0;
        }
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
        } else if (k != COOP_WPD_KILLS) {
            return;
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
        if (k != COOP_WPD_HATENA || h->m_state == daObjHatenaBlock_c::STATE_BOUNCING)
            return; /* (bouncing already: two hits at once, one prize) */
        if (e->arg[3] & 1) { /* (from underneath: its jump, as on_hit_from_underneath) */
            h->m_vert_accel = -FX32_CONST(8);
            h->m_speed.y = FX32_CONST(30);
        }
        h->m_hitter_param = e->arg[2];
        h->change_state(daObjHatenaBlock_c::STATE_BOUNCING);
        coop_wpd_pop_note(e->wid, (u16)(e->arg[4] | e->arg[5] << 8));
        coop_wpd_watch(a, e->wid);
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
/* a chunk of the others' bitmap: what is new to us, gone (when its object comes) */
static void coop_wpd_set_in(const CoopWorldEv *e) {
    u32 i, w;
    if (e->arg[7] != (u8)g_current_sublevel || e->wid >= COOP_WID_DIDS)
        return;
    for (i = 0; i < COOP_WPD_CHUNK && (w = e->wid + i) < COOP_WID_DIDS; i++)
        if (((e->arg[1 + (i >> 3)] >> (i & 7)) & 1) && !coop_wpd_bit(s_wpd.gone, w)) {
            coop_wpd_set(s_wpd.gone, w);
            coop_wpd_set(s_wpd.pend, w);
            s_wpd.pendN = 0;
            COOP_WPD_ST(4);
        }
}
extern "C" void coop_wpd_level_in(const CoopWorldEv *e) {
    if (e->arg[0] == COOP_WPD_K_HIT)
        coop_wpd_play(e);
    else if (e->arg[0] == COOP_WPD_K_SET)
        coop_wpd_set_in(e);
}

/* ---- a console arriving: our bitmap, a chunk a frame, then the plank's fall ---- */
static void coop_wpd_resend_step(void) {
    CoopWorldEv e;
    u32 i, w;
    if (s_w.qn >= COOP_WPD_ROOM)
        return; /* (the others' turn first: again next frame) */
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    for (; s_wpd.cursor * COOP_WPD_CHUNK < COOP_WID_DIDS; s_wpd.cursor++) {
        e.wid = (u16)(s_wpd.cursor * COOP_WPD_CHUNK);
        e.arg[0] = COOP_WPD_K_SET;
        e.arg[7] = (u8)g_current_sublevel;
        for (i = 0; i < COOP_WPD_CHUNK && (w = e.wid + i) < COOP_WID_DIDS; i++)
            if (coop_wpd_bit(s_wpd.gone, w))
                e.arg[1 + (i >> 3)] |= (u8)(1u << (i & 7));
        if ((e.arg[1] | e.arg[2] | e.arg[3] | e.arg[4] | e.arg[5] | e.arg[6]) == 0)
            continue;
        if (!coop_world_send(&e)) {
            COOP_WPD_ST(6);
            return;
        }
        COOP_WPD_ST(3);
        s_wpd.cursor++;
        return;
    }
    s_wpd.resend = 0;
    s_wpd.board = 1; /* (WF: its plank's fall next, coop_lv07_wpd) */
}
/* the ids we have and their objects do not: gone, quietly (one walk of the list) */
static void coop_wpd_pend_step(void) {
    dActor_c *a;
    u32 any = 0;
    int k;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        u32 w = (u32)(s32)a->m_death_table_id;
        if (w >= COOP_WID_DIDS || !coop_wpd_bit(s_wpd.pend, w) || a->should_be_killed || a->alive_state == FBASE_STATE_DYING ||
            a->actor_id_value == PROFILE_PLAYER)
            continue;
        k = coop_wpd_kind(a->actor_id_value);
        if (k == COOP_WPD_KILLS || k == COOP_WPD_HATENA) /* (a "?" block: one whose star came out) */
            coop_wpd_quiet(a);
        s_wpd.pend[w >> 5] &= ~(1u << (w & 31)); /* (another kind under that id: not ours to end) */
    }
    for (k = 0; k < COOP_WID_DIDS / 32; k++)
        any |= s_wpd.pend[k];
    if (any != 0 && ++s_wpd.pendN >= COOP_WPD_PEND)
        any = 0; /* (10 s and still none: never here) */
    if (any == 0)
        MI_CpuClear8(s_wpd.pend, sizeof(s_wpd.pend));
}

/* ---- each frame, before the stage runs (coop_world_pkg_frame) ---- */
extern "C" void coop_wpd_frame(void) {
    daPly_c *me = g_players[0];
    u32 m;
    int k;
    if (me == 0)
        return;
    if (me->unique_id != s_wpd.plyId) { /* another stage: this level's bitmap starts over */
        MI_CpuClear8(&s_wpd, sizeof(s_wpd));
        MI_CpuFill8(s_wpd.watch, 0xff, sizeof(s_wpd.watch)); /* (COOP_WID_NONE) */
        MI_CpuFill8(s_wpd.popW, 0xff, sizeof(s_wpd.popW));
        s_wpd.plyId = me->unique_id;
    }
    if ((s_wpd.watch[0] & s_wpd.watch[1] & s_wpd.watch[2] & s_wpd.watch[3]) != COOP_WID_NONE)
        coop_wpd_watch_step();
    coop_wpd_coins_hook();
    s_wpd.t++;
    if ((s_wpd.t & 7) == 0) {
        u32 any = 0;
        for (k = 0; k < COOP_WID_DIDS / 32; k++)
            any |= s_wpd.pend[k];
        if (any != 0)
            coop_wpd_pend_step();
    }
    if (!coop_world_on()) {
        s_wpd.mask = 0; /* (the next session's members get our bitmap) */
        s_wpd.resend = s_wpd.resendT = 0;
        return;
    }
    m = coop_world_members() & ~(1u << coop_world_me());
    if (m & ~s_wpd.mask) { /* (a new member: our bitmap once it has settled in) */
        s_wpd.resendT = COOP_WPD_WAIT;
        s_wpd.resend = 0;
    }
    s_wpd.mask = m;
    if (s_wpd.resendT != 0 && --s_wpd.resendT == 0) {
        s_wpd.resend = 1;
        s_wpd.cursor = 0;
    }
    if (s_wpd.resend)
        coop_wpd_resend_step();
}

/* ---- Whomp's Fortress (its overlay, OV015: CORE-API.md §10): the plank (BK_BOTAOSI, this
   level only). The others' knock on our copy (its hitter's console decides: knocked down or
   wobbling, which side), and its fall to a console arriving (it stays down: no id in the bitmap) */
extern CoopLvPkg coop_lv07_wpd;
#pragma section coop_lv07 begin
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
    if (!s_wpd.board || s_w.qn >= COOP_WPD_ROOM)
        return;
    s_wpd.board = 0;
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
        if (coop_world_send(&e))
            COOP_WPD_ST(0);
    }
}
CoopLvPkg coop_lv07_wpd = {COOP_LV_MAGIC, SUBLEVEL_BATTAN_KING_MAP, {0, 0, 0}, 0, coop_lv07_wpd_frame, 0, coop_lv07_wpd_in, 0, 0, 0};
#pragma section coop_lv07 end
