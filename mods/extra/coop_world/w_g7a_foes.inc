/* coop_world/classes.inc's part (G7a): the enemies no package had (COUVERTURE
   §4 group 5), their own cases. Included by classes.inc (one translation unit
   with coop_world.cpp: s_w and coop_w_put16 are in reach).

   Most of them walk, swim or fly: their lines in classes.inc are the
   walkers' (their place from their decider, the nearest player's console, as
   the Goomba's; their own code everywhere). Three need more:
    - a Pokey (SANBO): only its head is a level object (a death table id),
      and once its body has grown the head rides on top while the lowest
      segment walks (daSanbo_c::update_stacked_body): the head's snapshot is
      the lowest segment's place, and goes to the lowest segment here;
    - Mr. Blizzard (SNOWMAN): only the one that hops along a path (type 0)
      moves. The others rise where they stand, turn to their player and fall
      dizzy when it circles them faster than they turn
      (daSnowman_c::rotate_toward_player): a yaw from their decider, a few
      frames old, would make a copy lag and fall first. They send none;
    - Mr. I (EYEKUN) stands still, turns to watch its target, and the turns
      past SMALL_TURN_LIMIT a frame add up until it falls dizzy
      (daEykn_c::update_circling). That fall writes no death table bit
      (outside SUBLEVEL_EX_L_MAP): no COOP_WEV_KILL tells it. So no yaw from
      its decider either (it would add up as turns); each snapshot of its
      decider sets a copy's count back to 0 (a fall needs ~43 frames of its
      fastest turns between two), and its decider's fall goes out as a
      COOP_WEV_STATE, once: the copies fall there too.
   The ones that stand still and only answer the nearest player (the piranha
   plants, the Flame Chomp, the coffins, the book generator, the Monty Moles)
   have no line: their own code does the same on every console, a hit comes
   with its COOP_WEV_HIT (lots/g7a.md). */
#include "game/actors/enemy/mr_i.h"
#include "game/actors/enemy/mr_blizzard.h"
#include "game/actors/enemy/pokey.h"
#include "game/stage/area_ids.h" /* (SUBLEVEL_*, g_current_sublevel) */

#define COOP_G7A_EYK_FALL 1        /* COOP_WEV_STATE key: its decider's Mr. I falls dizzy */
#define COOP_G7A_EYK_STATE_DIE 2   /* mr_i.cpp's STATE_DIE (g_eykn_states[2]) */
#define COOP_G7A_EYK_SENT 4        /* the falls sent last (a fall lasts ~100 frames: one look a frame finds it) */
#define COOP_G7A_POKEY_SEGS 8      /* a Pokey's segments (head and 4 bodies: SANBO_SPROUT_BELOW_INDEX) */

static struct {
    u16 sent[COOP_G7A_EYK_SENT]; /* the falls sent (wids) */
    u8 sentN;
    s8 level;
} s_g7a_foe = {{0}, 0, -2};

/* ---- the Pokey: its lowest segment's place ---- */
static dActor_c *coop_g7a_pokey_foot(const dActor_c *a) {
    const daSanbo_c *s = (const daSanbo_c *)a;
    int k;
    for (k = 0; s->m_next_segment != 0 && k < COOP_G7A_POKEY_SEGS; k++)
        s = s->m_next_segment;
    return (dActor_c *)s;
}
static void coop_g7a_pokey_put(const dActor_c *a, u8 *d) {
    coop_world_put_pos(coop_g7a_pokey_foot(a), d);
}
static void coop_g7a_pokey_take(dActor_c *a, const u8 *d, s32 age) {
    coop_world_take_pos(coop_g7a_pokey_foot(a), d, age);
}

/* ---- Mr. Blizzard: the hopper's place only ---- */
static int coop_g7a_snowman_want(const dActor_c *a) {
    return ((const daSnowman_c *)a)->m_type == 0;
}
static void coop_g7a_snowman_take(dActor_c *a, const u8 *d, s32 age) {
    if (((daSnowman_c *)a)->m_type == 0)
        coop_world_take_pos(a, d, age);
}

/* ---- Mr. I: a copy falls by its decider's word ---- */
static void coop_g7a_eyk_put(const dActor_c *a, u8 *d) {
    d[0] = (u8)((const daEykn_c *)a)->mStateID;
}
static void coop_g7a_eyk_take(dActor_c *a, const u8 *d, s32 age) {
    daEykn_c *e = (daEykn_c *)a;
    (void)d;
    (void)age;
    if (e->mStateID != COOP_G7A_EYK_STATE_DIE)
        e->m_circle_angle = 0; /* (its own turns since the last one: not a fall) */
}
static void coop_g7a_eyk_event(dActor_c *a, const CoopWorldEv *ev) {
    daEykn_c *e = (daEykn_c *)a;
    if (ev->type == COOP_WEV_STATE && ev->arg[0] == COOP_G7A_EYK_FALL && e->mStateID != COOP_G7A_EYK_STATE_DIE)
        e->set_state(COOP_G7A_EYK_STATE_DIE);
}
/* each frame (coop_world_pkg_frame), in Mr. I's levels: the falls of ours out, once each */
extern "C" void coop_g7a_foes_frame(void) {
    dActor_c *a;
    int lv = g_current_sublevel, k;
    if (lv != s_g7a_foe.level) {
        s_g7a_foe.level = (s8)lv;
        s_g7a_foe.sentN = 0;
    }
    if (!s_w.on || (lv != SUBLEVEL_TERESA_HOUSE && lv != SUBLEVEL_CAVE && lv != SUBLEVEL_FIRE_LAND && lv != SUBLEVEL_EX_L_MAP))
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        if (a->actor_id_value != PROFILE_EYEKUN || ((daEykn_c *)a)->mStateID != COOP_G7A_EYK_STATE_DIE)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE || !coop_world_decides(a))
            continue;
        for (k = 0; k < s_g7a_foe.sentN && s_g7a_foe.sent[k] != w; k++)
            ;
        if (k < s_g7a_foe.sentN)
            continue; /* (sent) */
        {
            CoopWorldEv e;
            MI_CpuClear8(&e, sizeof(e));
            e.type = COOP_WEV_STATE;
            e.wid = w;
            e.arg[0] = COOP_G7A_EYK_FALL;
            coop_world_send(&e);
        }
        if (s_g7a_foe.sentN < COOP_G7A_EYK_SENT)
            s_g7a_foe.sent[s_g7a_foe.sentN++] = (u16)w;
        else
            s_g7a_foe.sent[(u32)s_w.s.F % COOP_G7A_EYK_SENT] = (u16)w;
    }
}
