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
    - Mr. Blizzard (SNOWMAN): now CCM's package (w_wpl.inc, coop_lv10_wpl):
      the ones that hop along a path (type 0, CCM's two) their whole state,
      the others none, as here before (they rise where they stand, turn to
      their player and fall dizzy when it circles them faster than they
      turn, daSnowman_c::rotate_toward_player: a yaw from their decider, a
      few frames old, would make a copy lag and fall first);
    - Mr. I (EYEKUN) stands still, turns to watch its target, and the turns
      past SMALL_TURN_LIMIT a frame add up until it falls dizzy
      (daEykn_c::update_circling). That fall writes no death table bit
      (outside SUBLEVEL_EX_L_MAP): no COOP_WEV_KILL tells it. So no yaw from
      its decider either (it would add up as turns); each snapshot of its
      decider sets a copy's count back to 0 (a fall needs ~43 frames of its
      fastest turns between two), and its decider's fall goes out as a
      COOP_WEV_STATE, once: the copies fall there too.
    - the Monty Moles (CHOROPU) of a group hand the turn to come up from one
      to the next (daChoropu_c::pass_turn: a partner drawn at random), one
      with the turn comes up when the nearest player is 250 to 1500 away
      (update_hidden), and one just up draws what it does in a random group
      (TTM's; the end of update_emerge: a rock, a look round, a leap back),
      else picks it by its player's side: each console drew its own, another
      mole and another move on each, and a player near 250 away on one is
      under it on another. Here a mole's decider runs retail's code and sends
      what it drew and did (COOP_WEV_STATE: its partner, its coming up and
      facing, its move); a copy does none of it: it hands the turn to nobody
      (its decider's word gives it), comes up by its decider's word only, and
      once up looks round until its decider's move comes (its rock then
      born dead, its decider's copied: B's w_rock.inc). By hooks on the mole's own code (ov080: only while a mole is
      here, OV079 and OV081 share its place).
   The ones that stand still and only answer the nearest player (the piranha
   plants, the Flame Chomp, the coffins, the book generator) have no line:
   their own code does the same on every console, a hit comes with its
   COOP_WEV_HIT (lots/g7a.md). */
#include "game/actors/enemy/mr_i.h"
#include "game/actors/enemy/mr_blizzard.h"
#include "game/actors/enemy/pokey.h"
#include "game/actors/enemy/monty_mole.h"
#include "game/actors/enemy/fly_guy.h"
#include "game/actors/enemy/unagi.h"
#include "game/actors/enemy/lakitu.h"
#include "game/actors/enemy/spiny.h"
#include "audio/sound_ids.h" /* (NCS_SE_SCT_ENEMYDOWN) */
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v); /* (as w_b2.inc, included after us) */
extern s8 g_next_sublevel; /* (stage_scene.cpp: the level a change goes to, -1 none; w_g7a_jgm.inc's Spinies) */
#include "game/stage/area_ids.h" /* (SUBLEVEL_*, g_current_sublevel) */
#include "engine/math/course_random.h"
#include "engine/math/calc.h"
#include "engine/math/vector3.h" /* (vec3_vert_angle) */
#include "engine/animation/frame_control.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "audio/sound_ids.h"

#define COOP_G7A_EYK_FALL 1        /* COOP_WEV_STATE key: its decider's Mr. I falls dizzy */
#define COOP_G7A_EYK_STATE_DIE 2   /* mr_i.cpp's STATE_DIE (g_eykn_states[2]) */
#define COOP_G7A_EYK_SENT 4        /* the falls sent last (a fall lasts ~100 frames: one look a frame finds it) */
#define COOP_G7A_EYK_BEAM 6        /* COOP_WEV_STATE key: its decider's Mr. I starts a shot at arg[1]'s player (aid) */
#define COOP_G7A_EYK_STATE_ATTACK 1 /* mr_i.cpp's STATE_ATTACK */
#define COOP_G7A_EYK_DELAY 83      /* its EYKN_SHOT_DELAY: its shot timer as a blink starts, and as it shoots */
#define COOP_G7A_EYK_BLINK 2       /* its m_sub_state once a blink's first frame is played (BLINK_STEP_OPEN_1) */
#define COOP_G7A_EYK_START 1       /* (BLINK_STEP_CLOSE_1: start_eye_anim's) */
#define COOP_G7A_POKEY_SEGS 8      /* a Pokey's segments (head and 4 bodies: SANBO_SPROUT_BELOW_INDEX) */

static struct {
    u16 sent[COOP_G7A_EYK_SENT]; /* the falls sent (wids) */
    u8 sentN;
    s8 level;
} s_g7a_foe = {{0}, 0, -2};

/* a COOP_WEV_STATE about w: its key, three bytes */
static void coop_g7a_foe_send(CoopWid w, u8 key, u32 v) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_STATE;
    e.wid = w;
    e.arg[0] = key;
    e.arg[1] = (u8)v;
    e.arg[2] = (u8)(v >> 8);
    e.arg[3] = (u8)(v >> 16);
    coop_world_send(&e);
}

/* (the Pokey: SSL's package, w_g7a_lv.inc) */

/* ---- Mr. I: a copy falls, and shoots, by its decider's word ---- */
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
    daPly_c *p;
    if (ev->type != COOP_WEV_STATE || e->mStateID == COOP_G7A_EYK_STATE_DIE)
        return;
    if (ev->arg[0] == COOP_G7A_EYK_FALL)
        e->set_state(COOP_G7A_EYK_STATE_DIE);
    else if (ev->arg[0] == COOP_G7A_EYK_BEAM && (p = coop_world_player(ev->arg[1])) != 0) {
        e->set_state(COOP_G7A_EYK_STATE_ATTACK); /* (its eyes open, its timer 0: held again by our next look) */
        e->m_target = p;
        e->m_sub_state = COOP_G7A_EYK_START; /* (its decider's blink, here: st_attack_main shoots as it ends, at p) */
    }
}
/* ---- RR's Lakitu (JUGEM): a walker (classes.inc), and its way round by RR's own package. Within 400 of
   its player it circles it (daJgm_c::update_flight: its heading m_angle.y plus or minus
   turn_offset_from_dist, by m_turn_dir), and each wall it meets turns it the other way
   (update_wall_and_water: m_turn_dir ^= 1). RR's east turntable carries a block round with it: a copy
   that meets a wall the other does not goes round the other way till another wall (lab p3k, l10lean,
   26/12 23:09: gap p95 160, max 256, jumps of 110-120 in 0.2 s). The console deciding a Lakitu streams
   its m_turn_dir (its wid, then it) in each record with room for it; a copy takes it on from its
   decider's word only. In RR's overlay, nothing resident but its line in lv_pkgs.inc (27/12, for l13's
   heap: its first take, d6a9e6f, put it in the Lakitu's snapshot, 68 resident bytes).
   Its Spinies (27/12, the coordinator 00:10, for l14): each console threw its own, when its own timer ran out
   with fewer than 4 Spinies about (update_hover_state), and each walked its own way (st_walk_init's
   course_random); after a minute their numbers parted and a throw came 2.5-5 s later on one console (lab p3o,
   26/12 23:54). Now only the deciding console's Lakitu picks its throws: its byte carries its throws' count too
   (bits 1-7), and a copy throws once when its decider's count goes on (lakitu.cpp's set_state(STATE_THROW): its
   state handlers, then enter_throw_state), its own timer held off zero meanwhile. Each console names each new
   Spiny by its Lakitu's wid and that throw's number (the nearest Lakitu throwing, its Spiny still to come); the
   deciding console streams its Spinies' places in turn (coop_world_put_pos), and a copy takes them while it
   spins or walks, and walks its decider's way only; a Spiny dead anywhere (a fall, a Yoshi, a mega hit) is dead
   everywhere (its wid and number told eight times; one told dead before it came dies as it comes). A newcomer's
   Spinies take their names from their decider's word, by the nearest place (G7b's review, 00:55); none is told
   dead once its Lakitu is gone (the level left: all its actors going); all in one walk of the actor list, each
   other frame. A Spiny of no throw's on its deciding console (thrown while it was alone in RR: no session, none of
   this ran) takes a late name there, 0x80 on, by the nearest Lakitu it decides; a copy with no Spiny of a name its
   decider streams makes one at that place (lab p3v, 27/12 01:28: the newcomer had none of the 3 its decider threw
   alone, 14 s of numbers apart, till they fell), unless that one died here, or its throw is still to come here.
   A late name waits for a second of the world on (a newcomer takes itself for the authority for a few frames), and a
   Spiny dead by a word keeps its name 2 s: a word sent before that death makes none (G7b's review, 01:52).
   Its throws and its Spinies are the level authority's (27/12 03:35), its way round its walk's decider's: the walker's
   decider is the nearest player's console, and with three players under it that changed every few throws; a throw
   came on one console only, 2.7 s after its last, its Spiny on the others 7 s later (lab p3z, 3J, 1 throw in 46).
   The authority stays the same while its player is in RR. Each console streams a Lakitu it walks or throws for, and
   a member takes its way round from its walk's decider's record, its count from the authority's. A count never
   goes back 1-3 (an older word come late: no throw played twice), a Spiny gets no name another one has here (that
   one of no throw's). The authority throws once the world has been on a second (a newcomer takes itself for it
   till its member's first block is taken: G7b's review of 3fcafd3), its first throw 1 s on at least ---- */
#pragma section coop_lv28 begin
#define COOP_G7A_JGM_N 4     /* a level's Lakitus followed at once (RR's, the Sunshine Isles', THI huge's) */
#define COOP_G7A_JGM_HOVER 0 /* lakitu.cpp's STATE_HOVER and STATE_THROW (s_jgm_states' order) */
#define COOP_G7A_JGM_THROW 1
#define COOP_G7A_TGZ_N 8     /* a level's Spinies followed at once (4 thrown at most, and a newcomer's) */
#define COOP_G7A_TGZ_SPIN 0  /* spiny.cpp's STATE_SPIN and STATE_WALK */
#define COOP_G7A_TGZ_WALK 1
#define COOP_G7A_NOSEQ 0xff  /* (a Spiny of no throw seen to start here: a late name on its deciding console) */
#define COOP_G7A_LATE 0x80   /* late names: 0x80 + 0..126 (never a throw's: 7 bits) */
#define COOP_G7A_RR_L 0      /* our records: our Lakitus (wids, then way round and throws' count) */
#define COOP_G7A_RR_S 1      /* one of our Spinies (its Lakitu's wid, its throw, coop_world_put_pos's 11) */
#define COOP_G7A_RR_D 2      /* Spinies dead here (wid, throw), from any console */
#define COOP_G7A_LIVE(a) ((a)->alive_state == 1 && !(a)->should_be_killed) /* (FBASE_STATE_ALIVE) */
#define COOP_G7A_DEAD_REPS 8 /* a death told at once, then every fourth turn of ours (~1 s: a burst of losses) */
#define COOP_G7A_ON_WAIT 60  /* frames of the world on before a late name: a newcomer takes itself for the authority
                                till its member's first block is taken (coop_w_pick_auth), and named its transfer's */
#define COOP_G7A_GRAVE 30    /* our walks (~2 s) a Spiny dead by a member's word keeps its name: a word on it the
                                authority sent before that death makes none here (tgz_make) */
#define COOP_G7A_JGM_TAKE 30 /* frames (1 s): a Lakitu's throws ours from now (the authority's), its first one not at
                                once (a copy's timer was held at 3) */
#define G7J(x) coop_lv28_##x /* (its names as they were) */
#define G7JS(x) s_g7a_##x
#include "coop_world/w_g7a_jgm.inc" /* (RR's Lakitus and Spinies: the Sunshine Isles' and THI huge's too) */
#undef G7J
#undef G7JS
CoopLvPkg coop_lv28_g7a = {COOP_LV_MAGIC, SUBLEVEL_RAINBOW_CRUISE, {0, 0, 0}, 0, coop_lv28_frame, 0, 0, 0, coop_lv28_jugem_out, coop_lv28_jugem_in, 0};
#pragma section coop_lv28 end
/* ---- the Fly Guy: its decider's fireballs only (a copy's own st_fire_main spits none: each
   copy picked its own target, and its decider's, never fired, burnt nobody) ---- */
extern "C" char _ZN19daPropeller_Heyho_c12st_fire_mainEv[], _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij[];
#define COOP_G7A_HEYHO_FIRE 5   /* COOP_WEV_STATE key: wid spat at arg[1]'s player (its aid; 4: none), facing arg[2..3] */
#define COOP_G7A_HEYHO_AT 0x10c /* st_fire_main's call of dActor_c::spawn_fireball, as built (fly_guy.cpp) */
#define COOP_ARM_BL_BIT 0x01000000u /* b -> bl */
#include "game/actors/enemy/piranha_fireball.h"
/* st_fire_main's spawn_fireball (the only call we take: coop_g7a_heyho_hook checks its bl), with its
   arguments, for ours and a copy: retail's ball. At a player another console runs (its puppet here; ours is
   g_players[0]) it burns nobody here and goes round that puppet till its 1 500 flown, as there round a
   player it missed; one that burnt it goes out here once its puppet burns (coop_g7a_expose: BOT-S4's TTM
   2J on l51, 3.4 s round Luigi's copy at Mario's). Cut where it met that puppet, it went out at a player it
   missed there (BOT-S4's TTM 2J on l56: 5 balls 1.0-2.4 s at Luigi's alone) */
static void coop_g7a_heyho_shot(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    a->spawn_fireball(*pos, rot, FX32_CONST(30), FX32_CONST(10), 1);
}
/* (st_fire_main's call, by coop_g7a_heyho_fire) ours spits and tells whom it aimed at; a copy, nothing */
static void coop_g7a_heyho_spit(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    CoopWid w = coop_world_wid(a);
    if (s_w.on && w != COOP_WID_NONE) {
        int aid;
        if (!coop_world_decides(a))
            return; /* (a copy: its decider's word spits here) */
        aid = coop_world_aid_of(a->closest_player()); /* (st_fire_main's aim; -1 for none) */
        coop_g7a_foe_send(w, COOP_G7A_HEYHO_FIRE, (u32)(aid < 0 ? 4 : aid) | (u32)(u16)rot->y << 8);
    }
    coop_g7a_heyho_shot(a, pos, rot);
}
/* a copy: its decider's place and heading. take_pos sets m_angle.y, but the Fly Guy flies by
   m_prev_angle.y and copies it back over m_angle.y each frame (fly_guy.cpp:217), and its wander turns it
   to its own random m_target_ang_y: both from the snapshot's, or each copy wanders its own way */
static void coop_g7a_heyho_take(dActor_c *a, const u8 *d, s32 age) {
    daPropeller_Heyho_c *h = (daPropeller_Heyho_c *)a;
    coop_world_take_pos(a, d, age);
    h->m_prev_angle.y = a->m_angle.y;
    h->m_target_ang_y = a->m_angle.y;
}
/* a copy: its decider's fireball, from here, at the same player (as st_fire_main aims: its facing, the
   pitch to the player) */
static void coop_g7a_heyho_event(dActor_c *a, const CoopWorldEv *ev) {
    Vector316 r = a->m_angle;
    daPly_c *p;
    if (ev->type != COOP_WEV_STATE || ev->arg[0] != COOP_G7A_HEYHO_FIRE)
        return;
    r.y = (s16)(ev->arg[2] | ev->arg[3] << 8);
    p = ev->arg[1] < 4 ? coop_world_player(ev->arg[1]) : 0;
    if (p != 0)
        r.x = vec3_vert_angle(&a->m_pos, &p->m_pos);
    coop_g7a_heyho_shot(a, &a->m_pos, &r);
}
#pragma thumb off /* (st_fire_main's bl lands here: ARM, tools/arm_only.txt) */
/* (its hs, ts, cp: 30, 10, 1, coop_g7a_heyho_shot's; st_fire_main drops what it returns) */
extern "C" void coop_g7a_heyho_fire(dActor_c *a, const FxVec3 *pos, const Vector316 *rot) {
    coop_g7a_heyho_spit(a, pos, rot);
}
#pragma thumb on
/* each frame: st_fire_main's call to us, once its overlay (ov070, an address ov071-074 share) is in */
static void coop_g7a_heyho_hook(void) {
    volatile u32 *p = (volatile u32 *)(void *)(_ZN19daPropeller_Heyho_c12st_fire_mainEv + COOP_G7A_HEYHO_AT);
    u32 bl = coop_g7a_b(p, (const void *)&coop_g7a_heyho_fire) | COOP_ARM_BL_BIT;
    if (*p == bl || *p != (coop_g7a_b(p, _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij) | COOP_ARM_BL_BIT))
        return; /* (in, or not ov070's code as built) */
    *p = bl;
    DC_FlushRange((const void *)p, 4);
    IC_InvalidateRange((void *)p, 4);
}
/* each frame (coop_world_pkg_frame): the moles' hooks in their levels; in Mr. I's, the falls of ours
   out, once each, and its shots */
static void coop_g7a_mole_hooks(void);
/* the moray's star, the camera rule (WP-S's cine.inc): behavior gives its star out on every console, once
   its closest_player (a puppet there too) is within 250 of it, and the star's "a star appears" took every
   camera. Each frame before the stage, the moray names that player (aid + 1) while one is near its star:
   the star born in its update takes it, and plays on that player's console alone. No lock, no talk: no
   COOP_CINE_NEAR */
#define COOP_G7A_MORAY_NEAR FX32_CONST(400) /* (its release at 250: a puppet a few frames behind) */
static void coop_g7a_moray_cine(dActor_c *a) {
    daMoray_c *m = (daMoray_c *)a;
    int k, d, best = 0x7fffffff, t = 0;
    if (m->m_star_unique_id != 0 && m->m_variant == 1) /* (its star on its tail: behavior's test) */
        for (k = 0; k < 4; k++) {
            daPly_c *p = coop_world_player(k);
            if (p == 0 || (d = vec3_dist(&a->m_pos, &p->m_pos)) >= best)
                continue;
            best = d; /* (closest_player's: the nearest to the moray, then its distance to the star) */
            t = vec3_dist(&m->m_star_pos, &p->m_pos) < COOP_G7A_MORAY_NEAR ? k + 1 : 0;
        }
    COOP_ACTOR_CINE(a) = (u8)((COOP_ACTOR_CINE(a) & ~7) | t);
}
extern "C" void coop_g7a_foes_frame(void) {
    dActor_c *a;
    int lv = g_current_sublevel, k;
    if (lv != s_g7a_foe.level) {
        s_g7a_foe.level = (s8)lv;
        s_g7a_foe.sentN = 0;
    }
    coop_g7a_heyho_hook(); /* (any level: a Fly Guy is in several) */
    if (lv == SUBLEVEL_CAVE || lv == SUBLEVEL_HIGH_MT)
        coop_g7a_mole_hooks(); /* (in or out of a session: retail's code runs on out of one) */
    if (!s_w.on || (lv != SUBLEVEL_TERESA_HOUSE && lv != SUBLEVEL_CAVE && lv != SUBLEVEL_FIRE_LAND && lv != SUBLEVEL_EX_L_MAP &&
                    lv != SUBLEVEL_KAIZOKU_IRIE))
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        CoopWid w;
        daEykn_c *e = (daEykn_c *)a;
        if (a->actor_id_value == PROFILE_MORAY) {
            coop_g7a_moray_cine(a);
            continue;
        }
        if (a->actor_id_value != PROFILE_EYEKUN || (w = coop_world_wid(a)) == COOP_WID_NONE)
            continue;
        /* its shots by its decider (SYNC-AUDIT.md's 67, 28/12: each copy shot its own, at its own target; the stars'
           bot's King Boo 2J on l61, a beam at Mario's alone 0.5 s). st_attack_main shoots as a blink ends, one
           starting as its shot timer runs out (its yaw still): a copy's held off 0, it starts none of its own; ours
           tells each start, at whom (its m_target: 0xff, none), the copies start theirs there (coop_g7a_eyk_event).
           Once each: its timer one under a start's (no part till its shot sets it again) */
        if (!coop_world_decides(a)) {
            e->m_shot_timer = 2;
            continue;
        }
        if (e->mStateID != COOP_G7A_EYK_STATE_DIE) {
            if (e->m_shot_timer == COOP_G7A_EYK_DELAY && e->m_sub_state == COOP_G7A_EYK_BLINK) {
                e->m_shot_timer = COOP_G7A_EYK_DELAY - 1;
                coop_g7a_foe_send(w, COOP_G7A_EYK_BEAM, (u32)coop_world_aid_of(e->m_target));
            }
            continue;
        }
        for (k = 0; k < s_g7a_foe.sentN && s_g7a_foe.sent[k] != w; k++)
            ;
        if (k < s_g7a_foe.sentN)
            continue; /* (sent) */
        coop_g7a_foe_send(w, COOP_G7A_EYK_FALL, 0);
        if (s_g7a_foe.sentN < COOP_G7A_EYK_SENT)
            s_g7a_foe.sent[s_g7a_foe.sentN++] = (u16)w;
        else
            s_g7a_foe.sent[(u32)s_w.s.F % COOP_G7A_EYK_SENT] = (u16)w;
    }
}

/* ---- the Monty Moles: the turn, the coming up and the move by their decider ---- */
extern AnimationFileRef g_choropu_start_animation_file, g_choropu_throw_animation_file, g_choropu_search_animation_file,
    g_choropu_end_animation_file;
extern "C" char _ZN11daChoropu_c9pass_turnEv[], _ZN11daChoropu_c13update_emergeEv[], _ZN11daChoropu_c13update_hiddenEv[];
#define COOP_G7A_MOLE_TURN 2     /* COOP_WEV_STATE key: wid handed the turn to arg[1..2]'s mole */
#define COOP_G7A_MOLE_MOVE 3     /* COOP_WEV_STATE key: wid, just up, does arg[1] (its m_state: throw_rock, wait or leap) */
#define COOP_G7A_MOLE_UP 4       /* COOP_WEV_STATE key: wid comes up facing arg[1..2] (m_angle.y), hit arg[3] times */
#define COOP_G7A_MOLE_HOOKS 3    /* pass_turn, update_emerge, update_hidden */
#define COOP_G7A_MOLE_DRAWS 16   /* retail draws until a partner without the turn: at most this here */
/* a copy's words in the mole's own padding (0 at its spawn: fBase_c::operator new) */
#define COOP_G7A_MOLE_COME(m) ((m)->pad_185[0])  /* its decider's move, come before it was up here (0: none) */
#define COOP_G7A_MOLE_WAIT(m) ((m)->pad_185[1])  /* 1: up here, it looks round for its decider's move */
#define COOP_G7A_MOLE_GO_UP(m) ((m)->pad_185[2]) /* 1: its decider's is coming up: so does it here */
static char *const s_g7a_mole_fn[COOP_G7A_MOLE_HOOKS] = {_ZN11daChoropu_c9pass_turnEv, _ZN11daChoropu_c13update_emergeEv,
                                                         _ZN11daChoropu_c13update_hiddenEv};
/* their first words, as built: stmdb sp!, {r4, r5, lr} twice, stmdb sp!, {r4, lr} */
static const u32 s_g7a_mole_w0[COOP_G7A_MOLE_HOOKS] = {0xe92d4030u, 0xe92d4030u, 0xe92d4010u};
static u32 s_g7a_mole_t[COOP_G7A_MOLE_HOOKS][4]; /* (as coop_g7a_hook's: mov r12, #k; b the common; its first word; b on) */
/* (dead, l69) from here to coop_g7a_mole_event, in OV080, the moles' bank (monty_mole.cpp; stage_scene.cpp
   s_level_actor_banks, bank 2 at 4), loaded and dropped with every mole: coop_g7a_mole_go is reached only from
   ov080's own code (its hooks, coop_g7a_mole_hooks, put again at each load), the event only with a mole here (the
   core's). Code only (tools/fast_mod_build.py OV_SECTIONS): the hooks' tables above stay resident */
#pragma define_section coop_ov080 ".coop_ov080" ".coop_ov080_bss" RWX
#pragma section coop_ov080 begin
/* a mole's move: its state and its animation, as update_emerge's end sets them */
static void coop_g7a_mole_do(daChoropu_c *m, int st) {
    AnimationFileRef *f = st == da_choropu_st_throw_rock ? &g_choropu_throw_animation_file
                        : st == da_choropu_st_wait ? &g_choropu_search_animation_file : &g_choropu_end_animation_file;
    m->m_state = st;
    m->m_anm_model.set_anim((BCAFile *)f->file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
}
/* (the hooks' route) 0: done here (the caller gets 0), else retail's code on there.
   pass_turn: ours draws (retail's draw, bounded) and tells, a copy hands the turn to nobody.
   update_hidden: ours runs retail's and tells its coming up (its facing), a copy comes up by that
   word only (no distance of its own: the nearest player's, a few frames old here, is not its).
   update_emerge: ours tells its move once up; a copy undoes its own and takes its decider's (looks
   round till it comes) */
extern "C" u32 coop_g7a_mole_go(daChoropu_c *m, u32 k) {
    u32 cont = (u32)&s_g7a_mole_t[k][2];
    CoopWid w;
    int n, st;
    if (!s_w.on || (w = coop_world_wid((dActor_c *)m)) == COOP_WID_NONE || (k == 0 && m->m_group_mode == da_choropu_group_solo))
        return cont; /* (retail's) */
    if (k == 0) {
        daChoropu_c *p = 0;
        m->m_has_turn = 0;
        n = m->m_num_partners;
        if (!coop_world_decides((dActor_c *)m) || n == 0 || n > 4)
            return 0; /* (its decider's word hands it on) */
        for (k = 0; k < COOP_G7A_MOLE_DRAWS && p == 0; k++) {
            p = (daChoropu_c *)dActor_c::find_with_id(m->m_partner_i_ds[((u32)random_int_internal(&g_actor_rng.value) >> 8) % (u32)n]);
            if (p != 0 && p->m_has_turn != 0)
                p = 0;
        }
        if (p == 0 || coop_world_wid((dActor_c *)p) == COOP_WID_NONE) {
            m->m_has_turn = 1; /* (none free: it keeps it) */
            return 0;
        }
        p->m_has_turn = 1; /* (a group may hold two: TTM's starts with two) */
        coop_g7a_foe_send(w, COOP_G7A_MOLE_TURN, coop_world_wid((dActor_c *)p));
        return 0;
    }
    if (coop_world_decides((dActor_c *)m)) {
        COOP_G7A_MOLE_COME(m) = COOP_G7A_MOLE_WAIT(m) = COOP_G7A_MOLE_GO_UP(m) = 0; /* (a copy's, from before it was ours) */
        st = m->m_state;
        ((void (*)(daChoropu_c *))cont)(m); /* (retail's) */
        if (m->m_state != st && k == 2)
            coop_g7a_foe_send(w, COOP_G7A_MOLE_UP, (u16)m->m_angle.y | (u32)m->m_times_hit << 16);
        else if (m->m_state != st)
            coop_g7a_foe_send(w, COOP_G7A_MOLE_MOVE, (u32)m->m_state);
        return 0;
    }
    if (k == 2) {
        if (COOP_G7A_MOLE_GO_UP(m) != 0) { /* (update_hidden's coming up, its decider's facing) */
            COOP_G7A_MOLE_GO_UP(m) = 0;
            m->m_state = da_choropu_st_emerge;
            m->m_anm_model.set_anim((BCAFile *)g_choropu_start_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
            m->m_prev_angle.y = m->m_angle.y;
            m->md_cc_ac_c.flags &= ~da_choropu_cc_disabled;
            m->m_flags |= da_choropu_flag_emerged;
            play_bank3_sound_at(NCS_SE_SCT_CHO_APPEAR, &m->m_cam_space_pos);
        }
        return 0;
    }
    st = g_actor_rng.value;
    ((void (*)(daChoropu_c *))cont)(m); /* (its update, retail's) */
    if (m->m_state == da_choropu_st_emerge)
        return 0; /* (not up yet) */
    g_actor_rng.value = st; /* (no draw here) */
    coop_g7a_mole_do(m, COOP_G7A_MOLE_COME(m) != 0 ? COOP_G7A_MOLE_COME(m) : da_choropu_st_wait);
    COOP_G7A_MOLE_WAIT(m) = COOP_G7A_MOLE_COME(m) == 0;
    COOP_G7A_MOLE_COME(m) = 0;
    return 0;
}
static void coop_g7a_mole_event(dActor_c *a, const CoopWorldEv *ev) {
    daChoropu_c *m = (daChoropu_c *)a;
    u32 v = (u32)(ev->arg[1] | ev->arg[2] << 8);
    if (ev->type != COOP_WEV_STATE)
        return;
    if (ev->arg[0] == COOP_G7A_MOLE_TURN) {
        daChoropu_c *p = (daChoropu_c *)coop_world_find((CoopWid)v);
        m->m_has_turn = 0;
        if (p != 0 && p->actor_id_value == PROFILE_CHOROPU)
            p->m_has_turn = 1;
    } else if (ev->arg[0] == COOP_G7A_MOLE_UP) {
        m->m_times_hit = ev->arg[3]; /* (its decider's count, knock_underground's 1-up's. Not a test: a count apart
            here, a newcomer's mole from 0 or a hit played on one side only, dropped every word after it, and the mole
            came up on its decider's screen alone: TTM's 5th, BOT-S4's 2J on l55 and l56, its 41 and 42 at Mario's
            alone. What a word late after a hit here costs: one look round up here, its leap back) */
        m->m_angle.y = (s16)v;
        if (m->m_state != da_choropu_st_emerge) /* (coming up here already: the word of a decider that took it meanwhile) */
            COOP_G7A_MOLE_GO_UP(m) = 1;
    } else if (ev->arg[0] == COOP_G7A_MOLE_MOVE && v >= da_choropu_st_throw_rock && v <= da_choropu_st_leap) {
        if (COOP_G7A_MOLE_WAIT(m) && m->m_state == da_choropu_st_wait) { /* (up here, looking round for it) */
            if (v != da_choropu_st_wait)
                coop_g7a_mole_do(m, (int)v);
        } else if (m->m_state == da_choropu_st_emerge) {
            COOP_G7A_MOLE_COME(m) = (u8)v; /* (up later here: then) */
        } /* (else gone on here meanwhile: a late word) */
        COOP_G7A_MOLE_WAIT(m) = 0;
    }
}
#pragma section coop_ov080 end
#pragma thumb off /* (the hooks' way in: ARM, as w_g7a.inc's: a C call on to the Thumb code) */
extern "C" u32 coop_g7a_mole_route(const u32 *regs, u32 k) {
    return coop_g7a_mole_go((daChoropu_c *)regs[0], k);
}
/* the hooks': the arguments kept, coop_g7a_mole_route asked; 0: return 0, else on there */
extern "C" asm void coop_g7a_mole_common(void) {
    stmdb   sp!, {r0, r1, r2, r3, r12, lr}
    mov     r0, sp
    mov     r1, r12
    bl      coop_g7a_mole_route
    str     r0, [sp, #16]
    ldmia   sp!, {r0, r1, r2, r3, r12, lr}
    cmp     r12, #0
    moveq   r0, #0
    bxeq    lr
    bx      r12
}
#pragma thumb on
/* each frame in their levels: in again once the overlay is back (a mole here: ov080 is) */
static void coop_g7a_mole_hooks(void) {
    dActor_c *a;
    int k;
    for (k = 0; k < COOP_G7A_MOLE_HOOKS; k++) {
        volatile u32 *f = (volatile u32 *)(void *)s_g7a_mole_fn[k];
        u32 *t = s_g7a_mole_t[k], b = coop_g7a_b(f, t);
        if (f[0] == b)
            continue;
        if (f[0] != s_g7a_mole_w0[k])
            return; /* (not ov080's code as built: left alone) */
        for (a = dActor_c::next_after(0); a != 0 && a->actor_id_value != PROFILE_CHOROPU; a = dActor_c::next_after(a))
            ;
        if (a == 0)
            return; /* (no mole: ov080 may not be in) */
        t[0] = COOP_ARM_MOV_R12 | (u32)k;
        t[1] = coop_g7a_b(&t[1], (const void *)&coop_g7a_mole_common);
        t[2] = s_g7a_mole_w0[k];
        t[3] = coop_g7a_b(&t[3], (const void *)(f + 1));
        DC_FlushRange(t, sizeof(s_g7a_mole_t[0]));
        IC_InvalidateRange(t, sizeof(s_g7a_mole_t[0]));
        f[0] = b;
        DC_FlushRange((const void *)f, 4);
        IC_InvalidateRange((void *)f, 4);
    }
}
