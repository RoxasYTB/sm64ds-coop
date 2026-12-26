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
      once up looks round until its decider's move comes (no rock of its
      own). By hooks on the mole's own code (ov080: only while a mole is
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
/* ---- RR's Lakitu (JUGEM): a walker (classes.inc), and its way round by RR's own package. Within 400 of
   its player it circles it (daJgm_c::update_flight: its heading m_angle.y plus or minus
   turn_offset_from_dist, by m_turn_dir), and each wall it meets turns it the other way
   (update_wall_and_water: m_turn_dir ^= 1). RR's east turntable carries a block round with it: a copy
   that meets a wall the other does not goes round the other way till another wall (lab p3k, l10lean,
   26/12 23:09: gap p95 160, max 256, jumps of 110-120 in 0.2 s). The console deciding a Lakitu streams
   its m_turn_dir (its wid, then it) in each record with room for it; a copy takes it on from its
   decider's word only. In RR's overlay, nothing resident but its line in lv_pkgs.inc (27/12, for l13's
   heap: its first take, d6a9e6f, put it in the Lakitu's snapshot, 68 resident bytes) ---- */
#pragma section coop_lv28 begin
static int coop_lv28_jugem_out(u8 *d, int room) {
    dActor_c *a = 0;
    int n = 0;
    if (!coop_world_on())
        return 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_JUGEM, a)) != 0 && n + 3 <= room) {
        CoopWid w = coop_world_wid(a);
        if (w == COOP_WID_NONE || !coop_world_decides(a))
            continue;
        d[n] = (u8)w;
        d[n + 1] = (u8)(w >> 8);
        d[n + 2] = ((daJgm_c *)a)->m_turn_dir;
        n += 3;
    }
    return n;
}
static void coop_lv28_jugem_in(int aid, const u8 *d, int len, s16 f) {
    int k;
    (void)f;
    for (k = 0; k + 3 <= len; k += 3) {
        CoopWid w = (CoopWid)(d[k] | d[k + 1] << 8);
        dActor_c *a = coop_world_find(w);
        u8 o = coop_world_owner(w);
        if (a == 0 || a->actor_id_value != PROFILE_JUGEM || coop_world_decides(a) ||
            (o == COOP_AID_NONE ? coop_world_authority() : o) != aid)
            continue; /* (ours, or not its decider's word) */
        ((daJgm_c *)a)->m_turn_dir = (u8)(d[k + 2] & 1);
    }
}
CoopLvPkg coop_lv28_g7a = {COOP_LV_MAGIC, SUBLEVEL_RAINBOW_CRUISE, {0, 0, 0}, 0, 0, 0, 0, 0, coop_lv28_jugem_out, coop_lv28_jugem_in, 0};
#pragma section coop_lv28 end
/* ---- the Fly Guy: its decider's fireballs only (a copy's own st_fire_main spits none: each
   copy picked its own target, and its decider's, never fired, burnt nobody) ---- */
extern "C" char _ZN19daPropeller_Heyho_c12st_fire_mainEv[], _ZN8dActor_c14spawn_fireballERK6FxVec3PK9Vector316iij[];
#define COOP_G7A_HEYHO_FIRE 5   /* COOP_WEV_STATE key: wid spat at arg[1]'s player (its aid; 4: none), facing arg[2..3] */
#define COOP_G7A_HEYHO_AT 0x10c /* st_fire_main's call of dActor_c::spawn_fireball, as built (fly_guy.cpp) */
#define COOP_ARM_BL_BIT 0x01000000u /* b -> bl */
/* (st_fire_main's call, by coop_g7a_heyho_fire) ours spits and tells whom it aimed at; a copy, nothing */
static dActor_c *coop_g7a_heyho_spit(dActor_c *a, const FxVec3 *pos, const Vector316 *rot, fx32 hs, fx32 ts, u32 cp) {
    CoopWid w = coop_world_wid(a);
    if (s_w.on && w != COOP_WID_NONE) {
        daPly_c *p;
        int aid;
        if (!coop_world_decides(a))
            return 0; /* (a copy: its decider's word spits here) */
        p = a->closest_player(); /* (st_fire_main's aim) */
        aid = p != 0 ? coop_world_aid_of(p) : -1;
        coop_g7a_foe_send(w, COOP_G7A_HEYHO_FIRE, (u32)(aid < 0 ? 4 : aid) | (u32)(u16)rot->y << 8);
    }
    return a->spawn_fireball(*pos, rot, hs, ts, cp);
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
    a->spawn_fireball(a->m_pos, &r, FX32_CONST(30), FX32_CONST(10), 1); /* (st_fire_main's) */
}
#pragma thumb off /* (st_fire_main's bl lands here: ARM, tools/arm_only.txt) */
extern "C" dActor_c *coop_g7a_heyho_fire(dActor_c *a, const FxVec3 *pos, const Vector316 *rot, fx32 hs, fx32 ts, u32 cp) {
    return coop_g7a_heyho_spit(a, pos, rot, hs, ts, cp);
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
   out, once each */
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
        if (a->actor_id_value == PROFILE_MORAY) {
            coop_g7a_moray_cine(a);
            continue;
        }
        if (a->actor_id_value != PROFILE_EYEKUN || ((daEykn_c *)a)->mStateID != COOP_G7A_EYK_STATE_DIE)
            continue;
        w = coop_world_wid(a);
        if (w == COOP_WID_NONE || !coop_world_decides(a))
            continue;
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
    } else if (ev->arg[0] == COOP_G7A_MOLE_UP && ev->arg[3] == m->m_times_hit) { /* (else a hit came first: a late word) */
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
