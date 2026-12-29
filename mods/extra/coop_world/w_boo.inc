/* coop_world/w_boo.inc (WP-B3): the Boos, Big Boo, King Boo and the manor's
   traps with no lockstep (classes.inc includes it: coop_world.cpp's Thumb part).
   Who decides what (include/coop_world.h):
   - an ordinary Boo (TERESA): its nearest player's console (NEAREST | CLAIM),
     its place in its snapshots; its death by the death table (COOP_WEV_KILL),
     played first by its killer's hit (COOP_WEV_HIT);
   - a ghost hunt Boo (variant 2) dies with no death table bit: its killer's
     console says so (B3_KEY_HUNT), every console counts it once on its Big
     Boo (each Boo dies once here), so the count is the same everywhere and the
     Big Boo comes at the fifth. Its talk and message stay on the killer's
     console: a member's kill played here skips them (B3_STEP_PARKED until the
     killer's word, then the count). Where its room is not shown it is counted
     and gone at once (its own code would send it home, alive again);
   - a Big Boo, King Boo (BOSS_TERESA): the level authority (ALWAYS), its place
     and hit points in its snapshots; its defeat on any console is everyone's
     (B3_KEY_BIG_DOWN: one way), the staircase and the star follow on each;
   - the cage Boo (variant 5, the courtyard): its killer's word too (B3_KEY_HUNT),
     its cage falls on every console (its death has no death table bit either);
   - the bookshelf (BOOKSHELF): a book our player pushes is pushed everywhere
     (B3_KEY_BOOK: the same order), its opening is everyone's (B3_KEY_SHELF);
   - Big Mr. I (EYEKUN_BOSS): its death on any console is everyone's (B3_KEY_EYE:
     no death table bit out of Luigi's course), each its own star; its shots its
     authority's, as each Mr. I's its decider's (w_boo_eye.inc: B3_LV_EYE_BLINK, 27/12);
   - a member who comes in later gets every one-way state again (each member
     sends its own: B3_RESYNC, the union), counted with no talk.
   Where the code is (CORE-API.md §10): resident, only what several levels run
   (an ordinary Boo's class: the castle, the courtyard, the manor, Luigi's
   course; a Boo made in play's setting); the rest in the overlays of the levels
   that run it: the one-way states' words and their resending (w_boo_word.inc)
   in the courtyard's (coop_lv03_boo, with the cage Boo), Big Boo's Haunt's
   (coop_lv12_boo) and King Boo's arena's (coop_lv47_boo); in Big Boo's
   Haunt's its Big Boos' class (w_boo_big.inc), the ghost hunt, the staircase,
   the bookshelf, Big Mr. I, the merry-go-round and the tilting floor
   (w_boo_mgr.inc); in Luigi's course's (coop_lv46_boo) its merry-go-round and
   tilting floor; in King Boo's arena's King Boo's class. A word for a Boo
   comes to its class, which marks it; its level's frame (right after the
   core's, before the stage) plays it and notes it.
   The merry-go-round turns by the level clock; stopped (its Big Boo's star), it
   is where the authority's stopped on every console (B3_KEY_MGR). The Boos a
   Boo makes in play (the merry-go-round's, the courtyard's three, a capped
   Boo's dormant copy) are made by their maker's decider only and given to the
   others by the core (CORE-API.md §11: dyn.inc's TERESA line, coop_b3_boo_born),
   their deaths as a placed Boo's (the replayed HIT).
   King Boo (w_boo_big.inc): the authority's leads his fight; a member who
   comes in the middle of it has no intro and no talk; his key is taken once
   (B3_LV_KING_KEY: on the others it goes with the taker's puppet).
   What waits (lots/b3.md). */
#include "game/actors/enemy/boo.h"
#include "game/actors/object/mansion_trap_door.h"
#include "game/actors/enemy/flying_book.h"
#include "game/actors/enemy/coffin.h"
#include "game/actors/enemy/mr_i.h"
#include "game/actors/enemy/mr_i_projectile.h"
#include "game/actors/enemy/piranha_fireball.h"
#include "game/stage/area_ids.h"
#include "game/actors/item/key.h"
#include "game/actors/item/star_marker.h"
#include "game/actors/object/big_boo_icon.h"
#include "game/camera/camera.h"
#include "audio/sound_player.h"
u8 is_area_showing(int areaId);
extern "C" {
extern signed char g_current_sublevel;
extern short g_player_health[]; /* by m_player_no (sync_state.inc's): its POWER in its high byte */
extern dCamera_c *g_camera; /* (boo.cpp's, King Boo's) */
extern void sound_set_range0(void);
}
void play_bank3_sound_at_position(unsigned int a, const FxVec3 *p);
extern void sound_set_range6(void);
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc: once no player has it) */

/* boo.cpp's (its own defines) */
#define B3_TRS_INACTIVE 0
#define B3_TRS_CHASE 1
#define B3_TRS_BOUNCED 2 /* BOO_STATE_BOUNCED_ON: its attack met a player, it is knocked back (update_after_bounced_on) */
#define B3_TRS_DYING 3
#define B3_TRS_DEFEATED 5
#define B3_TRS_EMERGE 6
#define B3_CAGE 5                /* TRS_VARIANT_CAGE */
#define B3_HUNT 2                /* TRS_VARIANT_GHOST_HUNT */
#define B3_BIG_FIRST 12          /* TRS_VARIANT_BIG_GHOST_HUNT: the Big Boos 12..14, King Boo 15 */
#define B3_BIG_MGR 13            /* TRS_VARIANT_BIG_MERRY_GO_ROUND */
#define B3_BIG_LOBBY 14          /* TRS_VARIANT_BIG_BALCONY (the ghost hunt's) */
#define B3_KING 15               /* TRS_VARIANT_BIG_KEY */
#define B3_STEP_COUNT_KILL 2     /* DEFEATED_STEP_COUNT_KILL */
#define B3_STEP_PARKED 4         /* (ours: no case of update_defeated, it waits) */
#define B3_BOOS_TO_DEFEAT 5      /* TRS_BOOS_TO_DEFEAT */
#define B3_BIG_CHASE 1           /* BIG_BOO_STATE_CHASE (KEY_BOO_STATE_CHASE too) */
#define B3_BIG_HIT 3             /* BIG_BOO_STATE_HIT (KEY_BOO_STATE_HIT too) */
#define B3_BIG_DEFEATED 4        /* BIG_BOO_STATE_DEFEATED */
#define B3_BIG_APPROACH 5        /* BIG_BOO_STATE_APPROACH */
#define B3_KING_ATTACK 4         /* KEY_BOO_STATE_ATTACK */
#define B3_KING_CHASE 1          /* KEY_BOO_STATE_CHASE */
#define B3_KING_DEFEATED 5       /* KEY_BOO_STATE_DEFEATED */
#define B3_KING_RELOCATE 6       /* KEY_BOO_STATE_RELOCATE */
#define B3_KING_INTRO 7          /* KEY_BOO_STATE_INTRO */
#define B3_KING_TALK 8           /* KEY_BOO_STATE_TALK (his defeat's) */
#define B3_KING_INTRO_WAIT 1     /* INTRO_STEP_WAIT */
#define B3_KING_INTRO_TALK 2     /* INTRO_STEP_START_TALK */
#define B3_KING_TALKING 3        /* INTRO_STEP_CAMERA_TO_PLAYER: his talk begun */
#define B3_KING_PLACED 6         /* INTRO_STEP_PAUSE: his place set (INTRO_STEP_WAIT_MIRROR_FADE: by his talker's) */
#define B3_OPACITY_FULL 0xff     /* TRS_OPACITY_FULL */
#define B3_KING_WARP_FRAMES 120  /* TRS_UPDATE_KEY_BOO_HIT_RELOCATE_TIMER_FRAMES */
#define B3_KING_OUT_FRAMES 120   /* TRS_UPDATE_KEY_BOO_CHASE_RELOCATE_TIMER_FRAMES (his fade from 90 down) */
#define B3_KING_HOLD 16          /* (frames: a timer of ours kept above 0 while the authority's runs) */
#define B3_KING_TALK_MAX 1024    /* (frames, about 34 s at 30 a second: his defeat's talk on another console waited for at most here) */
#define B3_KING_ATTACK_FRAMES 212   /* TRS_ATTACK_FRAMES + TRS_ATTACK_JITTER_MASK / 2 (its draw's middle) */
#define B3_KING_RELOCATE_FRAMES 375 /* TRS_RELOCATE_MIN_FRAMES + TRS_RELOCATE_RANGE_FRAMES / 2 */
#define B3_D9_MIRRORED 0x40      /* (his snapshot's d[9]: his side of the mirror) */
#define B3_D9_BACK 0x80          /* (his relocation's second half: on his way back) */
#define B3_BGM_BOSS 45           /* NCS_BGM_BOSS */
#define B3_SE_KING_DAMAGE 338    /* NCS_SE_SCT_KTL_DAMAGE */
#define B3_SE_KING_WARP_IN 339   /* NCS_SE_SCT_KTL_WARP_IN */
#define B3_SE_KING_WARP_OUT 340  /* NCS_SE_SCT_KTL_WARP_OUT */
#define B3_SE_KING_FIRE_OUT 343  /* NCS_SE_SCT_KTL_FIRE_GO_OUT (his fireball's at its end) */
#define B3_KEY_CARRY 3           /* daObjKey_c's carry (start_collect's: KEY_ANIM_CARRY) */
#define B3_KEY_HIDDEN 0x40000    /* its hidden flag (w_b1_body.inc's COOP_B1_KEY_HIDDEN) */
#define B3_HIT_SHRINK 0x255      /* TRS_HIT_SHRINK */
#define B3_TRAP_STEP_SHIFT 8     /* TRS_TRAP_STEP_SHIFT (the staircase's step: create_param >> 8 & 3) */
#define B3_EYE_DIE 2             /* mr_i.cpp's STATE_DIE */
#define B3_EYE_ATTACK 1          /* mr_i.cpp's STATE_ATTACK */
#define B3_EYE_SHOT_DELAY 83     /* mr_i.cpp's EYKN_SHOT_DELAY: set as its blink begins, and at its shot */
#define B3_EYE_GONE 224          /* units: a beam gone with life left this near our player burst on it (w_boo_eye.inc;
                                    its cylinder on our player's at our head: 35 + 40 across, 150 + 25 up, and a frame's 10) */
#define B3_EYE_NEAR 300          /* units: a member's beam end, ours this near it ends (w_boo_eye.inc), */
#define B3_EYE_YOUNG 16          /* frames: if its life is at most 16 over the one told */
#define B3_EYE_OLD 64            /* frames: and at most 64 under it (a Mr. I's next beam 83 on: never that one) */
typedef struct B3Beam { u32 id; s16 p[3]; u16 life; } B3Beam; /* a beam last frame: unique_id, place, life */
/* flying_book.cpp's / mansion_trap_door.cpp's */
#define B3_BOOK_HIT_ATTACKED 1   /* its collider's "pushed" flag (flying_book.cpp HIT_ATTACKED) */
#define B3_BOOK_RETRACT_Z (40 << 12)
#define B3_CAP_MASK 0xf          /* TRS_CAP_ID_MASK */
#define B3_NO_CAP 6              /* TRS_NO_CAP */
#define B3_CARRYING 0x2          /* TRS_FLAG_CARRYING */
/* an actor still in its update's world: connect_proc clears should_be_killed when it moves a marked
   actor to the delete list (alive_state FBASE_STATE_DYING), still in the actor list a frame more */
#define B3_LIVE(a) ((a)->alive_state == 1 && !(a)->should_be_killed) /* (FBASE_STATE_ALIVE) */

/* our marks in their spare bytes (no retail code reads them) */
#define B3F(t) ((t)->pad_5d6[0]) /* a Boo's */
#define B3F_SENT   1 /* ours: its word went out (our player's kill, its defeat here) */
#define B3F_WORD   2 /* its killer's word came (B3_KILLER: who) */
#define B3F_TAKEN  4 /* a member's kill counted here */
#define B3F_RSY    8 /* that word sent again (a member who came: its end at once, unseen) */
#define B3F_PLAYED 16 /* that word played here (its level's frame) */
#define B3F_INTRO  32 /* King Boo: his fight begun here, out (B3_KEY_KING_IN) */
#define B3F_SKIP   64 /* King Boo: a member's fight begun while ours was not yet in his intro: skipped there */
#define B3F_TALK  128 /* King Boo: his intro's talk begun here, out (B3_KEY_KING_TALK: the cinematic ours) */
#define B3F_OVER   2  /* King Boo: his defeat's talk over, ours out or a member's in (B3_KEY_KING_OVER; a hunt Boo's B3F_WORD) */
#define B3F_AT     4  /* King Boo: his intro's place out (B3_KEY_KING_AT; a small Boo's B3F_TAKEN) */
#define B3_KILLER(t) ((t)->pad_5d6[1]) /* its killer's aid (B3F_WORD) */
#define B3_BOOKF(b) ((b)->pad_44a[0]) /* a book switch's: 1 its push is known (ours sent, or theirs played) */
#define B3_SHELFF(s) ((s)->pad_13e[0]) /* the bookshelf's: 1 its opening went out */

/* COOP_WEV_STATE keys on our classes' objects (arg[1..4]; arg[2] >> 4: the cinematic's player, aid + 1: the camera
   rule, WP-S's COOP_ACTOR_CINE; what it sets off here plays on that player's console, ours keeps its camera) */
#define B3_KEY_HUNT     0x30 /* a hunt Boo killed: arg[1] its killer's aid, arg[2] B3_RESYNC */
#define B3_KEY_BIG_DOWN 0x31 /* a Big Boo, King Boo defeated: arg[1] aid, arg[2] B3_RESYNC */
#define B3_KEY_BOOK     0x32 /* a book pushed: arg[1] its switch (create_param), arg[2] aid */
#define B3_KEY_SHELF    0x33 /* the bookshelf open: arg[1] aid, arg[2] B3_RESYNC */
#define B3_KEY_EYE      0x34 /* Big Mr. I dead: arg[1] aid, arg[2] B3_RESYNC */
#define B3_KEY_MGR      0x35 /* the merry-go-round stopped: arg[1] aid, arg[2] B3_RESYNC, arg[3..4] its angle y */
#define B3_KEY_KING_IN  0x36 /* King Boo's fight begun on a member's console (his intro over): arg[1] aid */
#define B3_KEY_KING_TALK 0x37 /* King Boo's intro begun on a member's console (its talk): arg[1] aid, his intro its */
#define B3_KEY_KING_OVER 0x38 /* King Boo's defeat's talk over on a member's console: arg[1] aid (the others' keys fall) */
#define B3_KEY_KING_AT  0x39 /* King Boo's intro place on his talk's console (WAIT_MIRROR_FADE's): arg[1..2] x, arg[3..4] z */
#define B3_LV_KING_KEY  0x50 /* (COOP_WEV_LEVEL, WP-B3's keys 0x50-0x57: HOOKS.md b3-level) his key taken: arg[1] aid */
#define B3_LV_EYE_BLINK 0x51 /* (COOP_WEV_LEVEL on a Mr. I's wid: its level's packages' level_in) its decider's
                                begins the blink before a shot: arg[1] at that player (aid), arg[2..3] facing (w_boo_eye.inc) */
#define B3_LV_BOO_WAKE  0x52 /* (COOP_WEV_LEVEL on a courtyard Boo's wid: coop_lv03_level_in) woken by its decider */
#define B3_LV_EYE_END   0x53 /* (COOP_WEV_LEVEL, no wid) a beam burst on its sender's player: arg[1..6] its place x, y, z, [7] its life */
#define B3_LV_FIRE_END  0x54 /* (COOP_WEV_LEVEL, no wid) King Boo's fireball burst on its sender's player: arg[1..2] its wid (w_boo_big.inc) */
#define B3_LV_MGR_COUNT 0x55 /* (COOP_WEV_LEVEL, no wid) a member came: the merry-go-round's counts on its sender's console,
                                arg[1] its Big Boo's Boos defeated, arg[2] its spawner's Boos ended (coop_lv12_level_in) */
#define B3_LV_RED_COIN  0x56 /* (COOP_WEV_LEVEL on a courtyard red coin Boo's coin's wid, 317-380: coop_lv03_level_in) a
                                member came: that coin out on its sender's console, arg[1..6] its place x, y, z, [7] its area */
#define B3_RESYNC 1          /* (sent again to a member who came: no talk, no star, at once) */
#define B3_REVERT_FRAMES 90  /* a member's kill played here with no word from its killer: alive again */
#define B3_RESYNC_DELAY 60   /* frames after a member comes, the one-way states again */
#define B3_GONE_MAX 8 /* (a level's: 5 hunt Boos and a Big Boo, the bookshelf, Big Mr. I, the cage Boo) */

/* lab counters (COOP_DEBUG only, the xMAP's address): 0 HUNT out 1 HUNT in 2 counted (a member's kill)
   3 killed here by the word 4 reverted 5 BIG_DOWN, EYE out 6 BIG_DOWN, EYE in 7 BOOK out 8 BOOK in
   9 SHELF out 10 SHELF in 11 resent 12 Boo snapshots taken 13 Big Boo snapshots taken
   14 hit points taken 15 the merry-go-round's stop (ours out, a member's in) */
#if COOP_DEBUG
extern "C" {
u32 g_coop_wboo_st[16];
}
#define B3ST(i) (g_coop_wboo_st[i]++)
#else
#define B3ST(i) ((void)0)
#endif

/* ======== resident: what several levels run ======== */
static daTrs_c *coop_wboo_trs(dActor_c *a) {
    return a != 0 && (a->actor_id_value == PROFILE_TERESA || a->actor_id_value == PROFILE_BOSS_TERESA) ? (daTrs_c *)a : 0;
}
/* ---- the classes ---- */
/* a Boo whose chase runs: its place may come from its decider. Its knockback too (BOUNCED_ON: its attack met a
   player): each console's own, at its own time and way (its puppet a link behind that player, or not met there),
   put it 366 to 589 apart for 1.0 to 1.5 s till its chase again (QA's yard0 and yard1 on l48lean, 06:39-06:43) */
#define B3_CHASERS 0x747 /* the variants update_boo / update_leashed_boo run: 0, 1, 2, 6, 8, 9, 10 */
static int coop_wboo_free(const daTrs_c *t) {
    return t->m_variant < 16 && ((B3_CHASERS >> t->m_variant) & 1) &&
           ((u32)(t->m_state - B3_TRS_CHASE) < 2u || t->m_state == B3_TRS_EMERGE) && is_area_showing(t->m_area_idx);
}
static int coop_wboo_want(const dActor_c *a) { return coop_wboo_free((const daTrs_c *)a); }
static void coop_wboo_put(const dActor_c *a, u8 *d) {
    coop_world_put_pos(a, d);
    d[9] = ((const daTrs_c *)a)->m_state; /* (its vertical step: a Boo floats, small) */
}
static void coop_wboo_take(dActor_c *a, const u8 *d, s32 age) {
    daTrs_c *t = (daTrs_c *)a;
    u8 b[COOP_WSNAP_POS];
    if (!coop_wboo_free(t) || ((u32)(d[9] - B3_TRS_CHASE) >= 2u && d[9] != B3_TRS_EMERGE)) /* (chase, knockback, emerge) */
        return;
    MI_CpuCopy8(d, b, COOP_WSNAP_POS);
    b[9] = 0;
    coop_world_take_pos(a, b, age);
    if (t->m_boo_flags.follow_heading)
        t->m_prev_angle.y = t->m_angle.y; /* (its heading: behavior copies it back) */
    B3ST(12);
}
static void coop_wboo_event(dActor_c *a, const CoopWorldEv *e) {
    daTrs_c *t = coop_wboo_trs(a);
    if (t == 0 || e->type != COOP_WEV_STATE)
        return;
    if (e->arg[0] == B3_KEY_HUNT) { /* a hunt Boo's, the cage Boo's killer's word: its level's frame plays it */
        if (B3F(t) & (B3F_SENT | B3F_WORD | B3F_TAKEN))
            return;
        B3F(t) |= (u8)(B3F_WORD | ((e->arg[2] & B3_RESYNC) ? B3F_RSY : 0));
        B3_KILLER(t) = e->arg[1]; /* (noted for a member who comes as its level's frame plays it) */
        B3ST(1);
    }
}
#ifdef COOP_WDF_ONE
/* ---- the Boos a Boo makes in play (CORE-API.md §11, dyn.inc's TERESA line: ONE | MAKE | PLACE) ----
   only its maker's decider makes one (elsewhere its spawn gives 0: update_child_spawner, respawn_if_has_cap
   and its callers take it); the others get their copy from the core, at its place (made 1), set here as its
   maker sets it: the merry-go-round's Boo its spawner's marks, a capped Boo's dormant copy its dormancy */
#define B3_SPAWNER 3           /* TRS_VARIANT_CHILD_SPAWNER (the merry-go-round's) */
#define B3_MGR_BOO 0xfff1      /* TRS_SPAWN_HIGH_BITS | 1: update_child_spawner's Boo */
#define B3_TRIO_BOO 0xfff6     /* TRS_SPAWN_HIGH_BITS | TRS_VARIANT_COIN: spawn_courtyard_boo_triplet's */
static daTrs_c *coop_wboo_spawner(void) {
    dActor_c *f = 0;
    while ((f = dActor_c::find_with_actor_id(PROFILE_TERESA, f)) != 0)
        if (B3_LIVE(f) && ((daTrs_c *)f)->m_variant == B3_SPAWNER)
            return (daTrs_c *)f;
    return 0;
}
extern "C" void coop_b3_boo_born(dActor_c *a, dActor_c *parent, int made) {
    daTrs_c *t = (daTrs_c *)a, *s = coop_wboo_trs(parent);
    if (!made)
        return; /* (its maker's code made it here: what it sets is set) */
    if ((a->create_param & 0xffff) == B3_MGR_BOO) {
        if (s == 0 || s->actor_id_value != PROFILE_TERESA || s->m_variant != B3_SPAWNER)
            s = coop_wboo_spawner();
        if (s != 0) { /* (its count: coop_lv12_spawner) */
            t->m_spawner_id = s->unique_id;
            t->m_cached_actor_id = s->m_cached_actor_id;
        }
        return;
    }
    if ((a->create_param & 0xffff) == B3_TRIO_BOO)
        return; /* (its place and its turn: the PLACE) */
    t->m_is_dormant = 1; /* (respawn_if_has_cap's, its callers' carrying flag) */
    t->m_dormant_flags = a->m_flags;
    t->m_coin_type = 0;
    a->m_flags &= ~(1u | 0x10000000u);
    t->m_trs_flags &= ~B3_CARRYING;
}
#endif

/* ======== Big Boo's Haunt (SUBLEVEL_TERESA_HOUSE): in its overlay, run only there (nothing const) ======== */
#pragma section coop_lv12 begin
static u8 s_lv12_eye; /* Big Mr. I's death known (its bss: 0 at each entry) */
static u8 s_lv12_mgr;    /* the merry-go-round stopped: 1 its angle there known (s_lv12_mgr_y), 2 ours out */
static u16 s_lv12_mgr_y;
#define B3P(n) coop_lv12_##n
#define B3_WITH_BIG 1   /* (its Big Boos) */
#define B3_WITH_KING 0
#define B3_WITH_TRAPS 1 /* (the bookshelf, Big Mr. I, the merry-go-round) */
#include "coop_world/w_boo_word.inc" /* (the one-way states' words, their resending) */
#include "coop_world/w_boo_big.inc" /* (its three Big Boos' class) */
#include "coop_world/w_boo_mgr.inc" /* (the merry-go-round's turn, the tilting floor) */
#include "coop_world/w_boo_eye.inc" /* (its three Mr. I's shots and Big Mr. I's, their decider's) */
#undef B3_WITH_TRAPS
#undef B3_WITH_KING
#undef B3_WITH_BIG
#undef B3P

/* ---- the merry-go-round stopped (its Big Boo's star, award_star_and_arm_trap, as its defeat plays on each
   console: a latency apart): where the authority's stopped, on every console (B3_KEY_MGR), ours eased to it ---- */
static void coop_lv12_mgr_event(dActor_c *a, const CoopWorldEv *e) {
    if (e->type != COOP_WEV_STATE || e->arg[0] != B3_KEY_MGR)
        return;
    s_lv12_mgr_y = (u16)(e->arg[3] | e->arg[4] << 8);
    s_lv12_mgr |= 1;
    coop_lv12_note(coop_world_wid(a), B3_KEY_MGR);
    B3ST(15);
}
static void coop_lv12_mgr_stop(void) {
    daTrsTrap_c *m = (daTrsTrap_c *)dActor_c::find_with_actor_id(PROFILE_MERRYGOROUND, 0);
    s32 e;
    if (m == 0 || !B3_LIVE(m) || m->m_state == 0)
        return;
    if (coop_world_am_authority()) {
        if (!(s_lv12_mgr & 2) && coop_lv12_say(m, B3_KEY_MGR)) {
            s_lv12_mgr |= 2;
            B3ST(15);
        }
        return;
    }
    if (!(s_lv12_mgr & 1))
        return;
    e = (s16)(s_lv12_mgr_y - (u16)m->m_angle.y); /* (the short way round) */
    m->m_angle.y = (e > -4 && e < 4) ? (s16)s_lv12_mgr_y : (s16)(m->m_angle.y + e - (e >> 2));
}

/* ---- the merry-go-round's Boos, born shared (CORE-API.md §11; B3 28/12). Each console's spawner made its own five
   (no wid: no class), so two players in its room fought each their own Boos, each console's Big Boo woken by its own
   five deaths. Now only the spawner's decider (NEAREST: the console of the player nearest it) makes one
   (update_child_spawner); elsewhere its spawn gives 0 (ONE: it tests it), the core makes the copy at its place
   (MAKE, PLACE), and its born (made 1) marks it as its spawner does: its spawner (its count; cleanup_resources
   counts its end there) and its merry-go-round (is_trap_occupied). Its decider is then its maker's console (no claim,
   no give: the core's), its chase eased to it by the class's snapshots, its death the HIT replayed. A member who
   comes is not told the ones born before (the core's rule), and the ones its console made before it went (dead,
   its level again) stay elsewhere as its, frozen, it has them no more (BOT-S2's b43 on l52: 40 to 50 s, two Boos
   its spawner's count kept): when a member comes, they go on every console, no death counted, and its spawner's
   decider makes them again for all (coop_lv12_frame) ---- */
#define B3_SPAWNER 3      /* TRS_VARIANT_CHILD_SPAWNER (the merry-go-round's) */
#define B3_MGR_BOO 0xfff1 /* TRS_SPAWN_HIGH_BITS | 1: update_child_spawner's Boo */
static daTrs_c *coop_lv12_spawner_of(void) {
    dActor_c *f = 0;
    while ((f = dActor_c::find_with_actor_id(PROFILE_TERESA, f)) != 0)
        if (B3_LIVE(f) && ((daTrs_c *)f)->m_variant == B3_SPAWNER)
            return (daTrs_c *)f;
    return 0;
}
static void coop_lv12_mgr_born(dActor_c *a, dActor_c *parent, int made) {
    daTrs_c *t = (daTrs_c *)a, *s;
    dActor_c *m;
    if (!made)
        return; /* (its spawner's code made it here: what it sets is set) */
    s = coop_lv12_spawner_of();
    m = dActor_c::find_with_actor_id(PROFILE_MERRYGOROUND, 0);
    if (s != 0)
        t->m_spawner_id = s->unique_id;
    if (m != 0) /* (find_trap's, as its spawner's: that one maybe not yet run here, an unseen spawner culled) */
        t->m_cached_actor_id = m->unique_id;
}
/* ---- the library's flying books (SHOOT_BOOK, flying_book.cpp). A BOOK_GENERATOR (4 in the manor) throws one
   straight on its course every 40 frames and more while its nearest player is within 600 and 45 degrees of its
   aim: each console threw its own at its own frames (its count from its level's load), two players side by side
   saw other books. Now its decider's alone (NEAREST: s_lv12_cls), the others' spawn gives 0 (ONE: its result not
   read); their copy at its place on its course (PLACE: m_prev_angle.y, its flight's), its face turned as its init
   turns it (DEG(180) past the spawn's rot, none for a copy); it ends by its own code on each console (a wall, the
   floor, a player: the HIT replayed). A book switch's (one pushed out of order: spawn_shoot_book, param 0 too) stays
   its pusher's alone, as before: its maker has no wid (its shelf made it, death id -1), so the core leaves it ---- */
static void coop_lv12_book_born(dActor_c *a, dActor_c *parent, int made) {
    if (made)
        a->m_angle.y = (s16)(a->m_prev_angle.y + 0x8000);
}
static CoopWorldDyn s_lv12_dyn[] = {
    {PROFILE_TERESA, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 0, 0, coop_lv12_mgr_born, 0, 0xffff, B3_MGR_BOO, 0, 0, 0, 0},
    {PROFILE_SHOOT_BOOK, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 0, 0, coop_lv12_book_born, 0, 0xffff, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv12_tab = {s_lv12_dyn};
/* ---- the merry-go-round's spawner: its count of the Boos it made. Only its decider makes them (ONE); the
   others count each try that made none. When it turns to us (NEAREST) its count is made again from its Boos
   here and their deaths, its spawns held while a SPAWN the console before us sent may still come ---- */
static u8 s_lv12_sdec, s_lv12_shold; /* its decider us last frame; frames its spawns wait */
#define B3_SPAWNER_HOLD 45 /* COOP_WDYN_WAIT */
#define B3_SP_SPAWN 0      /* SPAWNER_STATE_SPAWN */
#define B3_SP_COOLDOWN 1   /* SPAWNER_STATE_COOLDOWN */
#define B3_SP_WAIT 60      /* TRS_UPDATE_CHILD_SPAWNER_STATE_TIMER_FRAMES_LIMIT */
static void coop_lv12_spawner(void) {
    daTrs_c *s = coop_lv12_spawner_of();
    dActor_c *f = 0;
    int d, n = 0;
    if (s == 0)
        return;
    d = coop_world_decides(s);
    if (d && !s_lv12_sdec)
        s_lv12_shold = B3_SPAWNER_HOLD;
    s_lv12_sdec = (u8)d;
    if (!d || s_lv12_shold == 0)
        return;
    s_lv12_shold--;
    while ((f = dActor_c::find_with_actor_id(PROFILE_TERESA, f)) != 0)
        if (B3_LIVE(f) && ((daTrs_c *)f)->m_spawner_id == s->unique_id)
            n++;
    s->m_spawn_count = (u8)(n + s->m_child_deaths);
    if (s->m_state == B3_SP_SPAWN) /* (held at its cooldown's end: its next try right after) */
        s->m_state = B3_SP_COOLDOWN;
    if (s->m_state == B3_SP_COOLDOWN && s->m_state_timer > B3_SP_WAIT)
        s->m_state_timer = B3_SP_WAIT;
}
/* the merry-go-round's counts, a member come: its Big Boo's (update_big_boo_inactive: out at TRS_BOOS_TO_DEFEAT)
   and its spawner's (update_child_spawner: done at TRS_NUM_CHILD_BOOS) are each console's own, counted at each
   of its Boos' ends; one whose level began again (dead, BOT-S2's b43) counts from 0, its Big Boo late or never out.
   Each member says its own as its one-way states go again (coop_lv12_resend's frame before), each takes the most */
static daTrs_c *coop_lv12_big_mgr(void) {
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOSS_TERESA, a)) != 0)
        if (((daTrs_c *)a)->m_variant == B3_BIG_MGR)
            return (daTrs_c *)a;
    return 0;
}
static void coop_lv12_counts_out(void) {
    daTrs_c *b = coop_lv12_big_mgr(), *s = coop_lv12_spawner_of();
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_LEVEL;
    e.wid = COOP_WID_NONE;
    e.arg[0] = B3_LV_MGR_COUNT;
    e.arg[1] = (u8)(b != 0 ? b->m_boo_defeat_count : 0);
    e.arg[2] = (u8)(s != 0 ? s->m_child_deaths : 0);
    coop_world_send(&e);
}
static void coop_lv12_counts_in(const CoopWorldEv *e) {
    daTrs_c *b = coop_lv12_big_mgr(), *s = coop_lv12_spawner_of();
    if (b != 0 && b->m_boo_defeat_count < e->arg[1])
        b->m_boo_defeat_count = e->arg[1];
    if (s != 0 && s->m_child_deaths < e->arg[2]) {
        s->m_child_deaths = e->arg[2];
        s_lv12_sdec = 0; /* (its count again: coop_lv12_spawner) */
    }
}

/* ---- the ghost hunt ---- */
/* its Big Boo (find_parent_big_boo's, as its message step finds it: its inactive state may never have run here) */
static daTrs_c *coop_lv12_big_of(daTrs_c *t) {
    if (t->m_big_boo_id == 0)
        t->find_parent_big_boo();
    return t->m_big_boo_id != 0 ? coop_wboo_trs(dActor_c::find_with_id(t->m_big_boo_id)) : 0;
}
static void coop_lv12_count(daTrs_c *t) { /* update_defeated's message step, without its message */
    daTrs_c *b = coop_lv12_big_of(t);
    if (b != 0)
        b->m_boo_defeat_count++;
    B3F(t) |= B3F_TAKEN;
    B3ST(2);
}
static void coop_lv12_gone(daTrs_c *t) { /* its count step and its end, at once (no sound: not seen here) */
    daTrs_c *b = coop_lv12_big_of(t);
    dActor_c *r;
    if (b != 0 && b->m_boo_defeat_count == B3_BOOS_TO_DEFEAT)
        b->spawn_star_marker();
    t->mark_for_destruction();
    if ((t->m_cap_id & B3_CAP_MASK) >= B3_NO_CAP)
        return;
    /* a cap on it: its dormant copy at its home, the cap on it, as update_defeated's end
       makes on its killer's console (respawn_if_has_cap: a new actor, no death id) */
    t->m_pos.x = t->m_home_pos.x;
    t->m_pos.y = t->m_home_pos.y;
    t->m_pos.z = t->m_home_pos.z;
    t->m_area_id = t->m_area_idx;
    t->m_prev_angle.x = t->m_home_angle_x;
    t->m_prev_angle.y = t->m_home_angle_y;
    t->m_prev_angle.z = t->m_home_angle_z;
    t->m_angle.x = t->m_prev_angle.x;
    t->m_angle.y = t->m_prev_angle.y;
    t->m_angle.z = t->m_prev_angle.z;
#ifdef COOP_WDF_ONE
    coop_world_parent_set(t); /* (its maker: only its decider makes the copy, the others get it: CORE-API.md §11) */
#endif
    r = t->respawn_if_has_cap();
#ifdef COOP_WDF_ONE
    coop_world_parent_set(0);
#endif
    if (r != 0)
        ((daTrs_c *)r)->m_trs_flags &= ~B3_CARRYING;
}
static void coop_lv12_revert(daTrs_c *t) { /* its inactive state: it comes again (update_inactive, emerge) */
    t->m_state = B3_TRS_INACTIVE;
    t->m_sub_state = 0;
    t->m_talk_player = 0;
    B3F(t) = 0;
    B3ST(4);
}
/* its killer's word (coop_wboo_event marked it), once: a member's kill */
static void coop_lv12_word(daTrs_c *t, int dead) {
    daPly_c *by;
    B3F(t) |= B3F_PLAYED;
    coop_lv12_note(coop_world_wid(t), B3_KEY_HUNT); /* (for a member who comes) */
    if (t->m_state == B3_TRS_DEFEATED && t->m_sub_state == B3_STEP_PARKED) {
        coop_lv12_count(t); /* (its hit played here first) */
        t->m_sub_state = B3_STEP_COUNT_KILL;
        return;
    }
    if (dead)
        return; /* (its death plays here: coop_lv12_hunt counts it at its end) */
    by = coop_world_player(B3_KILLER(t));
    B3ST(3);
    if (!(B3F(t) & B3F_RSY) && by != 0 && t->m_sound_count == 0 && is_area_showing(t->m_area_idx)) {
        t->md_cc_ac_pos_c.flags |= DCC_DISABLED; /* its death as its killer's hit (get_attack_status, begin_defeat) */
        t->m_talk_player = by;
        t->m_boo_flags.hit_by_param3_player = 0;
        /* (B 28/12) its coin's maker this Boo, its decider's alone (its killer's: CLAIM): played here from the
           level's frame, no actor's process runs, the coin was each console's own (a blue one at the 3 others
           6.9 s, its killer's taken, BBH 4J, BOT-NAV's all45 on l62). Here the others' spawn gives 0 (ONE), their
           copy its decider's at its place, its take gone for all (dyn.inc's BLUE_COIN line) */
        coop_world_parent_set((dActor_c *)t);
        t->begin_defeat();
        coop_world_parent_set(0);
        t->m_state_timer = 0;
        return;
    }
    coop_lv12_count(t);
    coop_lv12_gone(t);
}
/* a hunt Boo, each frame before its update */
static void coop_lv12_hunt(daTrs_c *t) {
    daPly_c *k = t->m_talk_player;
    int dead = t->m_state == B3_TRS_DYING || t->m_state == B3_TRS_DEFEATED;
    if (t->m_eating_player != 0)
        return; /* (our Yoshi carries it: its word once it is dropped, as coop_lv12_gone's kill would leave
                   that Yoshi's pointer dangling; its defeat waits in the mouth too, behavior's yoshi-eat step) */
    if (dead && k == g_players[0]) { /* our player's: its talk, its message here, as alone */
        if (!(B3F(t) & B3F_SENT) && coop_lv12_say(t, B3_KEY_HUNT)) {
            B3F(t) |= B3F_SENT;
            B3ST(0);
        }
        return;
    }
    if (B3F(t) & B3F_SENT)
        return;
    if ((B3F(t) & (B3F_WORD | B3F_PLAYED)) == B3F_WORD) {
        coop_lv12_word(t, dead);
        return;
    }
    if ((B3F(t) & B3F_PLAYED) && !dead) { /* its death undone here (sent home by its update: is_player_beyond_limit) */
        if (!(B3F(t) & B3F_TAKEN))
            coop_lv12_count(t);
        coop_lv12_gone(t); /* (at once) */
        return;
    }
    if (t->m_sound_count == 0 && !is_area_showing(t->m_area_idx)) { /* its update would send it home */
        if (B3F(t) & (B3F_WORD | B3F_TAKEN)) {
            if (!(B3F(t) & B3F_TAKEN))
                coop_lv12_count(t);
            coop_lv12_gone(t);
        }
        return;
    }
    if (!dead || k == 0 || !coop_world_is_puppet((const dActor_c *)k) || t->m_state != B3_TRS_DEFEATED ||
        (B3F(t) & B3F_TAKEN))
        return;
    if (B3F(t) & B3F_WORD) { /* a member's kill, played here: counted, no talk (its console has it) */
        coop_lv12_count(t);
        t->m_sub_state = B3_STEP_COUNT_KILL;
    } else if (t->m_sub_state != B3_STEP_PARKED) {
        t->m_sub_state = B3_STEP_PARKED; /* (its killer's word first) */
    } else if (t->m_state_timer > B3_REVERT_FRAMES) {
        coop_lv12_revert(t); /* (no word: its hit did not kill it there) */
    }
}

/* ---- Big Boo: its fight over before we came (coop_lv12_big_event), what it leaves ---- */
/* its star out here too, where it ends on its fighter's console (state_fly_to_marker's: its marker, 200 above),
   as it stands: no flight, no cutscene (WP-S's BORN_OLD way). Out of its room here, ours had none: its fighter's
   star, not taken there yet, was nowhere here (27/12, H8j). One taken over there goes as it comes (w_star.inc:
   coop_wps_star_frame, its save too) */
static void coop_lv12_big_star(daTrs_c *t) {
    u32 id = (t->create_param >> 8) & 15; /* (TRS_STAR_ID_PARAM_SHIFT: its icon's star, from its param) */
    dActor_c *a = 0;
    daStar_c *s;
    FxVec3 p;
    while ((a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) != 0)
        if (((daStar_c *)a)->mStarID == id)
            return; /* (out here already) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_STARBASE, a)) != 0)
        if (((daStarBase_c *)a)->mStarID == id && ((daStarBase_c *)a)->m_state == 0)
            break; /* (daStar_c::find_marker's) */
    if (a == 0)
        return; /* (no marker: its star would go there too, state_launch) */
    p = a->m_pos;
    p.y += FX32_CONST(200);
    s = (daStar_c *)dActor_c::spawn(PROFILE_STAR, id, p, 0, t->m_area_id, -1); /* (its room's, as untrack_and_spawn_star) */
    if (s != 0)
        s->add_star_marker();
}
static void coop_lv12_big(daTrs_c *t) {
    dActor_c *a = 0;
    if ((B3F(t) & (B3F_RSY | B3F_PLAYED)) != B3F_RSY)
        return;
    B3F(t) |= B3F_PLAYED;
    if (t->m_variant == B3_BIG_LOBBY) { /* update_big_boo_defeated's: the staircase's first step goes up */
        while ((a = dActor_c::find_with_actor_id(PROFILE_KAIDAN, a)) != 0)
            if (((a->create_param >> B3_TRAP_STEP_SHIFT) & 3) == 0) {
                ((daTrsTrap_c *)a)->m_triggered = 1;
                break;
            }
    } else if (t->m_variant == B3_BIG_MGR && t->m_cached_actor_id != 0) {
        a = dActor_c::find_with_id(t->m_cached_actor_id);
        if (a != 0)
            ((daTrsTrap_c *)a)->m_state = 1; /* (award_star_and_arm_trap's) */
    }
    coop_lv12_big_star(t);
    coop_lv12_big_leave(t);
}

/* ---- the bookshelf and its books ---- */
static daBook_c *coop_lv12_book(const daTrsTrap_c *s, int idx) {
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOOK_SWITCH, a)) != 0)
        if (((daBook_c *)a)->m_linked_actor_id == s->unique_id && (int)a->create_param == idx)
            return (daBook_c *)a;
    return 0;
}
static void coop_lv12_book_in(daTrsTrap_c *s, int idx) { /* a member's push: this book pushed here too */
    daBook_c *b = coop_lv12_book(s, idx);
    B3ST(8);
    if (b == 0 || s->m_state != BOOKSHELF_STATE_WAIT_BOOKS || !is_area_showing(s->m_saved_area_id))
        return; /* (its room not shown here: the shelf forgets its books every frame) */
    if (b->m_state == daBook_c::STATE_SWITCH_PUSH || b->m_state == daBook_c::STATE_SWITCH_DONE)
        return; /* (pushed here too) */
    B3_BOOKF(b) = 1;
    b->m_pos.z = b->m_home_pos_z - B3_BOOK_RETRACT_Z;
    b->m_state = daBook_c::STATE_SWITCH_PUSH; /* (update_switch_book's push: its order checked at its end) */
    b->md_cc_ac_pos_c.flags |= B3_BOOK_HIT_ATTACKED;
    s->m_book_flags |= BOOKSHELF_FLAG_PLAYER_NEAR;
}
static void coop_lv12_shelf_in(daTrsTrap_c *s, int resync) { /* open: all books in, or gone at once */
    dActor_c *a = 0;
    B3_SHELFF(s) = 1;
    coop_lv12_note(coop_world_wid(s), B3_KEY_SHELF);
    B3ST(10);
    if (s->m_state != BOOKSHELF_STATE_WAIT_BOOKS)
        return;
    if (!resync && is_area_showing(s->m_saved_area_id)) { /* seen: its chime and its slide, the books with it */
        s->m_book_flags = BOOKSHELF_FLAG_PLAYER_NEAR | BOOKSHELF_BOOKS_ALL;
        while ((a = dActor_c::find_with_actor_id(PROFILE_BOOK_SWITCH, a)) != 0)
            if (((daBook_c *)a)->m_linked_actor_id == s->unique_id) {
                daBook_c *b = (daBook_c *)a;
                B3_BOOKF(b) = 1;
                b->m_pos.z = b->m_home_pos_z;
                b->m_state = daBook_c::STATE_SWITCH_DONE;
            }
        return;
    }
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOOK_SWITCH, a)) != 0)
        if (((daBook_c *)a)->m_linked_actor_id == s->unique_id)
            a->mark_for_destruction();
    s->mark_for_destruction(); /* (where its slide ends: gone) */
}
static void coop_lv12_shelf_event(dActor_c *a, const CoopWorldEv *e) {
    if (a->actor_id_value != PROFILE_BOOKSHELF || e->type != COOP_WEV_STATE)
        return;
    if (e->arg[0] == B3_KEY_BOOK)
        coop_lv12_book_in((daTrsTrap_c *)a, e->arg[1]);
    else if (e->arg[0] == B3_KEY_SHELF)
        coop_lv12_shelf_in((daTrsTrap_c *)a, e->arg[2] & B3_RESYNC);
}
/* each frame: our player's pushes out (a book's collider meets ours only), the opening out */
static void coop_lv12_books(void) {
    dActor_c *a = 0;
    daTrsTrap_c *s = (daTrsTrap_c *)dActor_c::find_with_actor_id(PROFILE_BOOKSHELF, 0);
    CoopWid w;
    if (s == 0 || !B3_LIVE(s))
        return;
    w = coop_world_wid(s);
    if (s->m_state != BOOKSHELF_STATE_WAIT_BOOKS && !B3_SHELFF(s) && coop_lv12_say(s, B3_KEY_SHELF)) {
        B3_SHELFF(s) = 1;
        B3ST(9);
    }
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOOK_SWITCH, a)) != 0) {
        daBook_c *b = (daBook_c *)a;
        if (b->m_linked_actor_id != s->unique_id)
            continue;
        if (b->m_state != daBook_c::STATE_SWITCH_PUSH) {
            if (b->m_state != daBook_c::STATE_SWITCH_DONE)
                B3_BOOKF(b) = 0;
            continue;
        }
        if (B3_BOOKF(b) == 0 && coop_lv12_send(w, B3_KEY_BOOK, (u8)b->create_param, (u8)coop_world_me())) {
            B3_BOOKF(b) = 1; /* (ours: no puppet's collider marks a book) */
            B3ST(7);
        }
    }
}

/* ---- Big Mr. I ---- */
static void coop_lv12_eye(void) { /* our copy's death out (its circling, a hit, an egg: here) */
    daEykn_c *m = (daEykn_c *)dActor_c::find_with_actor_id(PROFILE_EYEKUN_BOSS, 0);
    int aid;
    if (m == 0 || m->mStateID != B3_EYE_DIE || s_lv12_eye)
        return;
    aid = coop_world_aid_of(m->m_target); /* (the player it watched died it: its star's cinematic, the camera rule) */
    if (aid >= 0)
        COOP_ACTOR_CINE(m) = (u8)((COOP_ACTOR_CINE(m) & ~7) | (aid + 1));
    if (coop_lv12_say(m, B3_KEY_EYE)) {
        s_lv12_eye = 1;
        B3ST(5);
    }
}
static void coop_lv12_eye_event(dActor_c *a, const CoopWorldEv *e) {
    daEykn_c *m = (daEykn_c *)a;
    if (a->actor_id_value != PROFILE_EYEKUN_BOSS || e->type != COOP_WEV_STATE || e->arg[0] != B3_KEY_EYE)
        return;
    s_lv12_eye = 1;
    coop_lv12_note(coop_world_wid(a), B3_KEY_EYE);
    B3ST(6);
    if (m->mStateID == B3_EYE_DIE)
        return;
    if (e->arg[2] & B3_RESYNC) {
        a->mark_for_destruction(); /* (dead before we came: its star, if still out, comes from WP-S) */
        return;
    }
    coop_lv12_cine(a, e); /* (its star's cinematic: its killer's) */
    m->set_state(B3_EYE_DIE); /* (its spin, its star here) */
}

/* ---- the coffins (CASKET, 6 in the manor, coffin.cpp). Lying, one stands up as its nearest player comes within
   300 of its foot and its count (60 frames there since its last fall, none before the first) is out: up 60 frames,
   shaking its last 30, then down with a quake and its dust. Each console's stood up at its own frames (its nearest
   player there, a latency apart; its count its own). Now its nearest player's console decides it (NEAREST): it
   tells its state as it changes (B3_CASKETF: the state told, + 1) and at its snapshot's turn (one byte). The others
   go to its state where its word changes (B3_CASKETW: the last state heard, + 1; an old word after their own fall
   is no new rise): set_state, its sound, its own rise or fall from where it is. Theirs lies with its count held
   (up on its decider's word only), given back to 60 once theirs (alone too). A fixed one (param 1): no snapshot ---- */
#define B3_CASKET_UP 1      /* CASKET_STATE_STAND_UP (0: CASKET_STATE_WAIT) */
#define B3_CASKET_COUNT 60  /* OBJ_CASKET_ST_WAIT_INIT_STATE_TIMER_FRAMES */
#define B3_CASKET_FIXED 1   /* OBJ_CASKET_FIXED_SETTING (param & 0xff) */
#define B3_CASKETF(c) (((u8 *)(c))[0x32a]) /* (its last two bytes: padding, sizeof 0x32c) */
#define B3_CASKETW(c) (((u8 *)(c))[0x32b])
static void coop_lv12_casket_put(const dActor_c *a, u8 *d) {
    d[0] = (u8)((const daObjCasket_c *)a)->m_state;
}
static void coop_lv12_casket_take(dActor_c *a, const u8 *d, s32 age) {
    daObjCasket_c *c = (daObjCasket_c *)a;
    int st = d[0] & B3_CASKET_UP;
    (void)age;
    if (B3_CASKETW(c) == st + 1)
        return; /* (no change in its decider's: ours went on alone) */
    B3_CASKETW(c) = (u8)(st + 1);
    if (c->m_state != st)
        c->set_state(st);
}
static int coop_lv12_casket_want(const dActor_c *a) {
    return (a->create_param & 0xff) != B3_CASKET_FIXED;
}
static void coop_lv12_caskets(void) { /* (each frame, alone too: its count ours again) */
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_CASKET, a)) != 0) {
        daObjCasket_c *c = (daObjCasket_c *)a;
        u8 d = (u8)c->m_state;
        if (!B3_LIVE(a))
            continue;
        if (!coop_world_decides(a)) {
            B3_CASKETF(c) = 0; /* (told again once ours) */
            if (d != B3_CASKET_UP)
                c->m_state_timer = 0xffff; /* (lying: up on its decider's word only) */
            continue;
        }
        B3_CASKETW(c) = 0; /* (its next decider's first word taken as a change) */
        if (c->m_state_timer > B3_CASKET_COUNT)
            c->m_state_timer = B3_CASKET_COUNT; /* (held as a copy: its own count again) */
        if (B3_CASKETF(c) != d + 1 && coop_lv12_casket_want(a) && coop_world_snap_now(coop_world_wid(a), &d, 1))
            B3_CASKETF(c) = (u8)(d + 1);
    }
}

/* ---- the package ---- */
static CoopWorldClass s_lv12_cls[7] = { /* (the bookshelf, Big Mr. I, the merry-go-round: events only; the tilting floor, the Big Boos;
                                           the book generators: their nearest player's, no state; the coffins) */
    {PROFILE_BOOKSHELF, 0, 0, 0, 0, coop_lv12_shelf_event, 0},
    {PROFILE_EYEKUN_BOSS, 0, 0, 0, 0, coop_lv12_eye_event, 0},
    {PROFILE_TERESAPIT, B3_PIT_SNAP, COOP_WCF_NEAREST, coop_lv12_pit_put, coop_lv12_pit_take, 0, coop_lv12_pit_want},
    {PROFILE_MERRYGOROUND, 0, COOP_WCF_CLOCK, 0, 0, coop_lv12_mgr_event, 0},
    {PROFILE_BOSS_TERESA, COOP_WSNAP_POS, COOP_WCF_ALWAYS, coop_lv12_big_put, coop_lv12_big_take, coop_lv12_big_event, coop_lv12_big_want},
    {PROFILE_BOOK_GENERATOR, 0, COOP_WCF_NEAREST, 0, 0, 0, 0},
    {PROFILE_CASKET, 1, COOP_WCF_NEAREST, coop_lv12_casket_put, coop_lv12_casket_take, 0, coop_lv12_casket_want},
};
static const CoopWorldClass *coop_lv12_cls(u16 profile) {
    if (profile == PROFILE_BOOKSHELF)
        return &s_lv12_cls[0];
    if (profile == PROFILE_BOOK_GENERATOR)
        return &s_lv12_cls[5];
    if (profile == PROFILE_CASKET)
        return &s_lv12_cls[6];
    if (profile == PROFILE_TERESAPIT)
        return &s_lv12_cls[2];
    if (profile == PROFILE_MERRYGOROUND)
        return &s_lv12_cls[3];
    if (profile == PROFILE_BOSS_TERESA)
        return &s_lv12_cls[4];
    return profile == PROFILE_EYEKUN_BOSS ? &s_lv12_cls[1] : 0;
}
static void coop_lv12_frame(void) {
    dActor_c *a = 0;
    int come;
    coop_lv12_resend(); /* (a session on or not: the members it saw last) */
    coop_lv12_mgr();    /* (alone too: no jump when a session begins) */
    coop_lv12_caskets(); /* (alone too: a count held as a copy given back) */
    if (!coop_world_on())
        return;
    come = coop_lv12_w.rsT == B3_RESYNC_DELAY - 1; /* (a member came this frame: coop_lv12_resend's) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_TERESA, a)) != 0)
        if (B3_LIVE(a)) {
            if (((daTrs_c *)a)->m_variant == B3_HUNT && coop_world_wid(a) != COOP_WID_NONE)
                coop_lv12_hunt((daTrs_c *)a); /* (no death id: a capped Boo's dormant copy, its console's own) */
            else if (come && (a->create_param & 0xffff) == B3_MGR_BOO) {
                ((daTrs_c *)a)->m_spawner_id = 0; /* (no death at its spawner: cleanup_resources) */
                coop_sync_kill(a); /* (one in our Yoshi's mouth, its message up, goes once he lets it go: gone now,
                                      his pointers to it would point at a freed actor) */
            }
        }
    if (come)
        s_lv12_sdec = 0; /* (its spawner's count again from the Boos here, its spawns held: coop_lv12_spawner) */
    if (coop_lv12_w.rsT == 1)
        coop_lv12_counts_out(); /* (a member came 59 frames ago: our one-way states again next frame) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOSS_TERESA, a)) != 0)
        if (B3_LIVE(a)) {
            coop_lv12_big_pre((daTrs_c *)a);
            coop_lv12_big((daTrs_c *)a);
        }
    coop_lv12_books();
    coop_lv12_eye();
    coop_lv12_eyes();
    coop_lv12_mgr_stop();
    coop_lv12_spawner();
}
static int coop_lv12_level_in(const CoopWorldEv *e) { /* (COOP_WEV_LEVEL) the merry-go-round's counts, the Mr. I's words */
    if (e->type == COOP_WEV_LEVEL && e->arg[0] == B3_LV_MGR_COUNT) {
        coop_lv12_counts_in(e);
        return 1;
    }
    return coop_lv12_eye_in(e);
}
CoopLvPkg coop_lv12_boo = {COOP_LV_MAGIC, SUBLEVEL_TERESA_HOUSE, {0, 0, 0}, coop_lv12_cls, coop_lv12_frame, 0, coop_lv12_level_in, 0, 0, 0,
                           0, &s_lv12_tab}; /* (its tab: the merry-go-round's Boos born shared) */
#pragma section coop_lv12 end

/* ======== the castle's courtyard (SUBLEVEL_MAIN_GARDEN): the cage Boo, in its overlay ======== */
#pragma section coop_lv03 begin
#define B3P(n) coop_lv03_##n
#define B3_WITH_BIG 0
#define B3_WITH_KING 0
#define B3_WITH_TRAPS 0
#include "coop_world/w_boo_word.inc" /* (the cage Boo's word, its resending) */
#undef B3_WITH_TRAPS
#undef B3_WITH_KING
#undef B3_WITH_BIG
#undef B3P
/* our player's kill out; a member's (coop_wboo_event marked it): its cage falling here (update_cage_chase's) */
static void coop_lv03_cage(daTrs_c *t) {
    dActor_c *r;
    if (t->m_state == B3_TRS_DYING) {
        if (t->m_talk_player == g_players[0] && !(B3F(t) & B3F_SENT) && coop_lv03_say(t, B3_KEY_HUNT)) {
            B3F(t) |= B3F_SENT;
            B3ST(0);
        }
        return;
    }
    if ((B3F(t) & (B3F_WORD | B3F_SENT)) != B3F_WORD)
        return;
    B3F(t) |= B3F_SENT;
    coop_lv03_note(coop_world_wid(t), B3_KEY_HUNT); /* (for a member who comes) */
    B3ST(3);
    t->md_cc_ac_pos_c.flags |= DCC_DISABLED;
    t->m_state = B3_TRS_DYING;
    t->m_state_timer = 0;
    if (t->m_boo_flags.carrying) {
        r = dActor_c::spawn(t->m_carried_id, 0, t->m_carried_pos, 0, t->m_area_idx, -1);
        if (r != 0) {
            r->m_speed.x = r->m_speed.z = 0;
            r->m_speed.y = 50 << 12;
        }
        t->m_boo_flags.carrying = 0;
    }
}
/* The courtyard's chasers: the red coins' eight (placed) and the three spawn_courtyard_boo_triplet makes (did -1:
   no wid, so no class, each console its own: DESYNC.md's courtyard line, 48 s in 2J, all of its 4J lines; G7a's
   study, champs/teresa.md). The three get the same wid on every console as they are born (their maker's order),
   a death table id no object of the courtyard has (its table cleared at each castle room's entry, so never
   another room's). Each console's update_inactive wakes a Boo at 1500 from its closest player: a copy woke on its
   own (its puppet nearer, or later than the truth) or never (a console come after), and an asleep copy takes no
   place (coop_wboo_take). So its decider's wake is the only one: a copy's own is held (back to INACTIVE before its
   next update), its decider's word wakes it, told again every 64 frames while it is awake (a member who comes) */
#define B3_COIN_BOO 6        /* TRS_VARIANT_COIN (the three) */
#define B3_RED_BOO 10        /* TRS_VARIANT_RED_COIN */
#define B3_TRIO_PARAM 0xfff6 /* TRS_SPAWN_HIGH_BITS | TRS_VARIANT_COIN: spawn_courtyard_boo_triplet's three */
#define B3_TRIO_DID (COOP_WID_DOORS - 64 - 3) /* the three's death table ids, 381-383: under the doors'
   (448-511, coop_wd_ids: the courtyard's 511) and the caps a level object lets go (447 - its id, w_cap.inc:
   402-447 at most here), over the level's ids (46 at most) and our knocked-off caps' (the 16 after them) */
static u8 coop_lv03_t;       /* (frames: the words again) */
static void coop_lv03_wake(dActor_c *a) { /* its decider's: woken */
    CoopWorldEv ev;
    ev.type = COOP_WEV_LEVEL;
    ev.wid = coop_world_wid(a);
    ev.arg[0] = B3_LV_BOO_WAKE;
    coop_world_send(&ev);
}
/* (WP-B3 29/12, x151) a red coin Boo's coin, out of its begin_defeat on each console (its HIT replayed there), had no
   id (-1): each console's own, its take its taker's alone, a copy gone only at the taker's puppet's touch at its own
   pace there (Mario's taken 0.3 s after it came out stood at Luigi's 331 s, castle1 2J on l69lean, BOT-S2), and out
   of WP-S's set (coop_wps_red_count: no star at the eighth in a session). Its Boo's id now, the same everywhere: its
   take everyone's (coop_world_take, its KILL after), in the set. Its next frame, before its 10 with no touch end.
   One coin a Boo, once (B3F_RED): the nearest with no id within B3_RED_NEAR (x and z) of its carried place, so two
   Boos beaten together never give one id to both coins (their pairing may differ from one console to another, their
   count never). A session on or not: one beaten before a member came has its coin named too. Alone, its take stays
   retail's (coop_world_take, coop_wps_red_count, the star at the eighth: num_red_coins), its death table bit set
   (kill_and_track_in_death_table), every castle entry clearing the tables (no placed object with these ids) */
#define B3_RED_DID(d) (B3_TRIO_DID - 1 - (d)) /* 317-380: under the three's, over our knocked-off caps' */
#define B3_RED_NEAR (128 << 12)
#define B3F_RED 32 /* a red coin Boo's: its coin named (King Boo's B3F_INTRO: no King Boo in the courtyard) */
static void coop_lv03_red(daTrs_c *t) {
    dActor_c *c = 0, *n = 0;
    s32 d, e, best = B3_RED_NEAR;
    if ((B3F(t) & B3F_RED) || (u32)t->m_death_table_id >= 64)
        return;
    while ((c = dActor_c::find_with_actor_id(PROFILE_RED_COIN, c)) != 0) {
        if (c->m_death_table_id != -1)
            continue;
        d = c->m_pos.x - t->m_carried_pos.x;
        e = c->m_pos.z - t->m_carried_pos.z;
        if (d < 0)
            d = -d;
        if (e < 0)
            e = -e;
        if (d < e)
            d = e;
        if (d < best) {
            best = d;
            n = c;
        }
    }
    if (n != 0) {
        n->m_death_table_id = (s16)B3_RED_DID(t->m_death_table_id);
        B3F(t) |= B3F_RED;
    }
}
/* (WP-B3 29/12, x189) a red coin Boo's coin left out when a member comes: its Boo beaten before, dead there with no
   defeat played (its KILL, its blob's bit), so no coin there, its take everyone's all the same but its coin seen by
   its maker's alone. Each member tells its own again (B3_LV_RED_COIN), with the one-way states' resend (B3_RESYNC_DELAY
   frames on: coop_lv03_resend), one a frame (8 at most here) while our queue is under half full (a full one pushes our
   oldest event out: coop_world_send), none taken, nor in a Yoshi's mouth (COOP_WTAKE_MOUTH). A console with no copy of
   it, nor its death table bit, makes it at that place with its id, falling to rest as its maker's lies (no launch, no
   launch sound; its time limit off, begin_defeat's 0). One here already: left (each member tells its own) */
static u8 coop_lv03_rr;     /* (x189) the red coins told again: on */
static u32 coop_lv03_rm[2]; /* (x189) those told this time (their id - B3_RED_DID(63)) */
static void coop_lv03_reds(void) {
    dActor_c *c = 0;
    CoopWorldEv ev;
    u32 k;
    if (!coop_world_on()) {
        coop_lv03_rr = 0;
        return;
    }
    if (s_w.qn >= COOP_WQ / 2)
        return; /* (the queue half full: later, so that no older event of ours is pushed out, coop_world_send) */
    while ((c = dActor_c::find_with_actor_id(PROFILE_RED_COIN, c)) != 0) {
        k = (u32)(c->m_death_table_id - B3_RED_DID(63));
        if (k >= 64 || c->should_be_killed || (c->m_flags & COOP_WTAKE_MOUTH) || ((coop_lv03_rm[k >> 5] >> (k & 31)) & 1))
            continue;
        MI_CpuClear8(&ev, sizeof(ev));
        ev.type = COOP_WEV_LEVEL;
        ev.wid = (CoopWid)c->m_death_table_id;
        ev.arg[0] = B3_LV_RED_COIN;
        coop_w_put16(ev.arg + 1, (u32)(c->m_pos.x >> 12));
        coop_w_put16(ev.arg + 3, (u32)(c->m_pos.y >> 12));
        coop_w_put16(ev.arg + 5, (u32)(c->m_pos.z >> 12));
        ev.arg[7] = (u8)c->m_area_id;
        coop_world_send(&ev);
        coop_lv03_rm[k >> 5] |= 1u << (k & 31);
        return; /* (one a frame) */
    }
    coop_lv03_rr = 0;
}
static void coop_lv03_red_in(const CoopWorldEv *ev) {
    FxVec3 p;
    daCoin_c *c;
    if ((u32)(ev->wid - B3_RED_DID(63)) >= 64 || coop_world_find(ev->wid) != 0 || death_table_get_bit(ev->wid))
        return;
    p.x = (s32)(s16)coop_w_get16(ev->arg + 1) << 12;
    p.y = (s32)(s16)coop_w_get16(ev->arg + 3) << 12;
    p.z = (s32)(s16)coop_w_get16(ev->arg + 5) << 12;
    c = (daCoin_c *)dActor_c::spawn(PROFILE_RED_COIN, 0x10, p, 0, (s8)ev->arg[7], -1); /* (its fall, state_drop: down to
                                                                       rest; spawn filter 1, begin_defeat's) */
    if (c != 0) {
        c->m_death_table_id = (s16)ev->wid;
        c->m_speed.y = 0;
        c->m_coin_flags &= ~2; /* (COIN_FLAG_LAUNCH_SOUND) */
        c->m_disappear_timer = 0;
    }
}
static void coop_lv03_frame(void) {
    dActor_c *a = 0;
    daTrs_c *t;
    int k = 0;
    u8 f = coop_lv03_t++, r = coop_lv03_w.rsT;
    coop_lv03_resend();
    if (r == 1) { /* (x189) the one-way states told again now (a member came): our red coins left out too */
        coop_lv03_rr = 1;
        coop_lv03_rm[0] = coop_lv03_rm[1] = 0;
    }
    if (coop_lv03_rr)
        coop_lv03_reds();
    while ((a = dActor_c::find_with_actor_id(PROFILE_TERESA, a)) != 0) {
        t = (daTrs_c *)a;
        if ((a->create_param & 0xffff) == B3_TRIO_PARAM && k < 3) { /* (one of the three: born, a session on or not) */
            if (a->m_death_table_id == -1) {
                a->m_death_table_id = (s16)(B3_TRIO_DID + k);
                a->m_angle.y = t->m_prev_angle.y = t->m_home_angle_y = (s16)(k * 0x5555); /* (its course: drawn on each
                                                                                    console; home too, its return there) */
            }
            k++;
        }
        if (!B3_LIVE(a))
            continue;
        if (t->m_variant == B3_RED_BOO && t->m_state == B3_TRS_DYING)
            coop_lv03_red(t); /* (x151: a session on or not) */
        if (!coop_world_on())
            continue;
        if (t->m_variant == B3_CAGE) {
            coop_lv03_cage(t);
            continue;
        }
        if (t->m_variant != B3_COIN_BOO && t->m_variant != B3_RED_BOO)
            continue;
        if (t->m_state == B3_TRS_EMERGE && t->m_prev_state == B3_TRS_INACTIVE && t->m_state_timer == 0) {
            if (!coop_world_decides(a)) /* (woken by its own last update: a copy's, held) */
                t->m_state = B3_TRS_INACTIVE;
            else
                coop_lv03_wake(a);
        } else if ((f & 3) == 0 && ((f >> 2) & 15) == (coop_world_wid(a) & 15) &&
                   (t->m_state == B3_TRS_CHASE || t->m_state == B3_TRS_EMERGE) && coop_world_decides(a))
            coop_lv03_wake(a);
    }
}
static int coop_lv03_level_in(const CoopWorldEv *ev) { /* its decider's word: woken here too, as update_inactive does */
    daTrs_c *t;
    if (ev->type != COOP_WEV_LEVEL)
        return 0;
    if (ev->arg[0] == B3_LV_RED_COIN) { /* (x189) */
        coop_lv03_red_in(ev);
        return 1;
    }
    if (ev->arg[0] != B3_LV_BOO_WAKE)
        return 0;
    t = coop_wboo_trs(coop_world_find(ev->wid));
    if (t != 0 && t->m_state == B3_TRS_INACTIVE) {
        t->m_state = t->m_prev_state = B3_TRS_EMERGE; /* (its prev too: not one woken here) */
        t->m_state_timer = 0;
    }
    return 1;
}
CoopLvPkg coop_lv03_boo = {COOP_LV_MAGIC, SUBLEVEL_MAIN_GARDEN, {0, 0, 0}, 0, coop_lv03_frame, 0, coop_lv03_level_in, 0, 0, 0};
#pragma section coop_lv03 end

/* ======== Luigi's course (SUBLEVEL_EX_L_MAP): its merry-go-round and its tilting floor, in its overlay ======== */
#pragma section coop_lv46 begin
#define B3P(n) coop_lv46_##n
#include "coop_world/w_boo_mgr.inc"
#include "coop_world/w_boo_eye.inc" /* (its Mr. I's shots, its decider's) */
#undef B3P
static CoopWorldClass s_lv46_cls[1] = {
    {PROFILE_TERESAPIT, B3_PIT_SNAP, COOP_WCF_NEAREST, coop_lv46_pit_put, coop_lv46_pit_take, 0, coop_lv46_pit_want},
};
static const CoopWorldClass *coop_lv46_cls(u16 profile) { return profile == PROFILE_TERESAPIT ? &s_lv46_cls[0] : 0; }
static void coop_lv46_frame(void) {
    coop_lv46_mgr(); /* (alone too: no jump when a session begins) */
    coop_lv46_eyes();
}
CoopLvPkg coop_lv46_boo = {COOP_LV_MAGIC, SUBLEVEL_EX_L_MAP, {0, 0, 0}, coop_lv46_cls, coop_lv46_frame, 0, coop_lv46_eye_in, 0, 0, 0};
#pragma section coop_lv46 end

/* ======== Lethal Lava Land (SUBLEVEL_FIRE_LAND): its two Mr. I's shots, in its overlay (no package of
   ours: its six at most, and its room in the levels' slot; WP-B4's runs them, w_b4_lv.inc) ======== */
#pragma section coop_lv14 begin
#define B3P(n) coop_lv14_##n
#include "coop_world/w_boo_eye.inc"
#undef B3P
#pragma section coop_lv14 end

/* ======== King Boo's arena (SUBLEVEL_EX_LUIGI): King Boo's class, in its overlay ======== */
#pragma section coop_lv47 begin
#define B3P(n) coop_lv47_##n
#define B3_WITH_BIG 1
#define B3_WITH_KING 1  /* (King Boo: his intro, relocations, talk and key) */
#define B3_WITH_TRAPS 0
#include "coop_world/w_boo_word.inc"
#include "coop_world/w_boo_big.inc"
#undef B3_WITH_TRAPS
#undef B3_WITH_KING
#undef B3_WITH_BIG
#undef B3P
static CoopWorldClass s_lv47_cls[1] = {
    {PROFILE_BOSS_TERESA, COOP_WSNAP_POS, COOP_WCF_ALWAYS, coop_lv47_big_put, coop_lv47_big_take, coop_lv47_big_event, coop_lv47_big_want},
};
static const CoopWorldClass *coop_lv47_cls(u16 profile) { return profile == PROFILE_BOSS_TERESA ? &s_lv47_cls[0] : 0; }
static void coop_lv47_frame(void) {
    dActor_c *a = 0;
    coop_lv47_resend();
    coop_lv47_king_key(); /* (he is gone once it falls; a session on or not) */
    if (!coop_world_on()) {
        while ((a = dActor_c::find_with_actor_id(PROFILE_BOSS_TERESA, a)) != 0)
            if (B3_LIVE(a) && ((daTrs_c *)a)->m_variant == B3_KING)
                coop_lv47_king_alone((daTrs_c *)a);
        return;
    }
    coop_lv47_balls(); /* (his fireballs' ends) */
    while ((a = dActor_c::find_with_actor_id(PROFILE_BOSS_TERESA, a)) != 0)
        if (B3_LIVE(a)) {
            if (((daTrs_c *)a)->m_variant == B3_KING)
                coop_lv47_king_frame((daTrs_c *)a);
            coop_lv47_big_pre((daTrs_c *)a);
        }
}
/* King Boo's fireballs (update_key_boo_attack: spawn_fireball at his breath's frame, FPAKUN_BALL variant 4: it
   turns toward its console's nearest player and leaves a coin): each console spat its own at its own attack (his
   timer drawn there), so they burned on one screen alone (G12 on l42lean, k1: two lasting, up to 4.3 s, 54 from a
   player). His decider (the level's authority: ALWAYS) makes them now; elsewhere they are born dead (DEAD: his code
   writes in the ball it gets, m_mirrored and m_max_distance), and the core makes their copy at its place, set here
   as his code and spawn_fireball set his */
static void coop_lv47_fball(dActor_c *a, dActor_c *parent, int made) {
    daTrs_c *k = coop_wboo_trs(parent);
    if (!made)
        return;
    a->m_angle.y = a->m_prev_angle.y;
    a->m_angle.x = a->m_prev_angle.x = (s16)DEG(22.5);
    a->m_horz_speed = FX32_CONST(20);
    ((daFPknBall_c *)a)->m_target_speed = 0x6999; /* (TRS_FIREBALL_TARGET_SPEED) */
    ((daFPknBall_c *)a)->m_mirrored = (u8)(k != 0 && k->m_boo_flags.mirrored);
    ((daFPknBall_c *)a)->m_max_distance = FX32_CONST(1000);
}
static CoopWorldDyn s_lv47_dyn[] = {
    {PROFILE_FPAKUN_BALL, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE, 0, 0, coop_lv47_fball, 0, 7, 4, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
static CoopLvTab s_lv47_tab = {s_lv47_dyn};
CoopLvPkg coop_lv47_boo = {COOP_LV_MAGIC, SUBLEVEL_EX_LUIGI, {0, 0, 0}, coop_lv47_cls, coop_lv47_frame, 0, coop_lv47_level_in, 0, 0, 0,
                           0, &s_lv47_tab};
#pragma section coop_lv47 end
