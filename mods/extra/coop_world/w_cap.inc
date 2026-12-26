/* coop_world.cpp's part (WP-K): the character caps with no lockstep
   (OBJ_MARIO_CAP). Included by classes.inc (one translation unit).

   Who decides (INVENTAIRE-1.4.md §0): a player's change of character and
   its lost cap are its own console's (the victim's: the lost bits come with
   its records, coop_native/cap_loss.inc); a cap on the ground is shared, its
   take is the taker's console's (the actor), two at once the authority's
   (coop_world_take, coop_world/w_take.inc: with another player near, the
   first take the authority hears of; coop_wcap_race).
   - Each cap has an id the same everywhere: a level cap its death id, the
     cap a respawning one makes again the same (coop_wcap_spawn_id), the one
     an enemy or a '?' block lets go 447 - its maker's id (the 64 ids from
     511 down are WP-P's shared doors'), the one knocked
     off our player (a hit, the wind) one of ours just above the level's ids
     (s_next_death_table_id), announced with its heading and speed
     (COOP_WEV_LEVEL key 0x30: the others make it from our puppet).
   - A puppet's touch is dropped (coop_wcap_gate): only our player takes a
     cap here, as retail; its take goes out (COOP_WEV_CLASS code 1, its step)
     once the cap is taken, and the others play it with the taker's puppet:
     the cap follows it and puts itself on, a respawning one comes back.
   - A cap with an id of its own (let go, knocked off) lies where one console
     says (code 2: its place, once on the ground): the authority's for an
     enemy's, ours for our player's.
   - Each puppet wears the form its owner's world block gives (coop_wcap_frame,
     until G7a's coop_g7a_expose does it: the same calls).
   - A power flower or a feather (POWER_UP_ITEM, FEATHER) on the ground is
     the same: one out of a '?' block has 447 - the block's id; our player's
     touch (coop_wcap_meet, where the core would send it) goes out as its
     take when check_pickup takes it, and the others' copy goes: no power
     given to a puppet here, no power music for another's (its look is its
     owner's: G7a).
   Its flags are the cap's own (COOP_WCAP_FL): a cap made again starts clean. */
#include "game/actors/item/cap.h"
#include "engine/file/shared_file_ref.h"
#include "engine/animation/frame_control.h"
extern char s_mario_cap_taken_state[];   /* (ov002 cap.cpp: the taken state's record) */
extern AnimationFileRef g_mario_cap_puton_animation_file, g_mario_cap_puton_true_animation_file;
extern s16 s_next_death_table_id;        /* (ov002 stage_object_list.cpp: the level's ids so far) */
#define COOP_WCAP_FORM 1                 /* each puppet's form from its world block (G7a's when it lands) */
#define COOP_WCAP_EV_TAKEN 1             /* COOP_WEV_CLASS: taken by its sender's player, arg[1] its step */
#define COOP_WCAP_EV_POS 2               /* ...lies here: arg[1..6] x, y, z (units), arg[7] its horizontal speed */
#define COOP_WCAP_EV_GONE 3              /* ...(a flower, a feather) taken by its sender's player: gone here */
#define COOP_WCAP_KEY_SPAWN 0x30         /* COOP_WEV_LEVEL (HOOKS.md wpk-level): knocked off its sender's player */
#define COOP_WCAP_DOORS 64               /* (WP-P doors_nols.inc COOP_WD_N: the ids from 511 down are the shared doors') */
#define COOP_WCAP_LUIGI 0xffff           /* (power_flower.cpp FLOWER_PARAM_PERSISTENT: the mirror room's, Luigi's) */
#define COOP_WCAP_MOUTH_A 0x20000        /* (MFLAG_YOSHI_MOUTH_A: being eaten) */
#define COOP_WCAP_STEP_PUT_ON 1          /* (cap.cpp TAKEN_STEP_PUT_ON: waits for the player) */
#define COOP_WCAP_STEP_WAIT_ANIM 2       /* (TAKEN_STEP_WAIT_ANIM: a lost cap put back on) */
#define COOP_WCAP_TAKEN_FRAMES 150       /* (cap.cpp OBJ_MARIO_CAP_INIT_TAKEN_STATE_TIMER_FRAMES) */
#define COOP_WCAP_MOUTH_B 0x40000        /* (MFLAG_YOSHI_MOUTH_B) */
#define COOP_WCAP_T_WIND 1               /* (types: TIMED_WAIT, the wind's) */
#define COOP_WCAP_T_BREATH 3             /* (TIMED_WAIT2: the big snowman's breath) */
#define COOP_WCAP_T_DROPPED 5            /* (SLIDE_TIMED: knocked off) */
#define COOP_WCAP_T_SPAWNED 18           /* (SLIDE_SPAWNED: an enemy's, a '?' block's) */
#define COOP_WCAP_NEAR (2000 << 12)      /* a maker this near its cap (COOP_HOT.nsCur is the actor whose update runs) */
#define COOP_WCAP_OURS (400 << 12)       /* a knocked-off cap this near our player is ours */
/* each cap's own byte (daObjMarioCap_c pad_3f8[0]: no retail code reads it; an actor is zeroed at its new) */
#define COOP_WCAP_SENT 0x01              /* our player's take sent */
#define COOP_WCAP_POS  0x02              /* its place sent */
#define COOP_WCAP_MINE 0x04              /* knocked off our player: we announce it and send its place */
#define COOP_WCAP_REL  0x08              /* let go by an enemy, a '?' block: its place is the authority's */
#define COOP_WCAP_ANN  0x10              /* to announce at its first update (its maker sets its heading and speed after the spawn) */
#define COOP_WCAP_WON  0x20              /* ours by the authority's verdict: our player's touch put back till taken */
#define COOP_WCAP_FL(c) ((c)->pad_3f8[0])
static u8 s_wcap_n;                      /* our knocked-off caps' count (their ids) */
static u8 s_wcap_kind;                   /* coop_wcap_spawn_id's kind for the cap of id s_wcap_kid, made next */
static s16 s_wcap_kid;
static int coop_wcap_near(const FxVec3 *a, const FxVec3 *b, s32 r) {
    s32 dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
    return dx < r && dx > -r && dy < r && dy > -r && dz < r && dz > -r;
}
static void coop_wcap_ev(CoopWorldEv *e, u8 type, CoopWid w, u8 code) {
    MI_CpuClear8(e, sizeof(*e));
    e->type = type;
    e->wid = w;
    e->arg[0] = code;
}
/* dActor_c::spawn of a cap, a flower or a feather with no death id (title.inc coop_spawn): its id (-1: its own here) */
extern "C" s16 coop_wcap_spawn_id(u32 profile, dActor_c *parent, u32 param, const FxVec3 *pos) {
    int type = (int)(param & 0xff), id = -1, n = s_next_death_table_id, kind = 0, cap = profile == PROFILE_OBJ_MARIO_CAP;
    s_wcap_kind = 0;
    if (!coop_world_on() || g_players[0] == 0)
        return -1;
    if (cap && parent != 0 && parent->actor_id_value == PROFILE_OBJ_MARIO_CAP && ((daObjMarioCap_c *)parent)->m_taken &&
        parent->create_param == param && (u32)parent->m_death_table_id < COOP_WID_DIDS)
        return parent->m_death_table_id; /* a respawning cap made again: its place's id */
    if ((!cap || type == COOP_WCAP_T_SPAWNED) && parent != 0 && parent->actor_id_value != PROFILE_PLAYER &&
        coop_wcap_near(&parent->m_pos, pos, COOP_WCAP_NEAR)) {
        CoopWid pw = coop_world_wid(parent);
        if (pw != COOP_WID_NONE)
            id = (COOP_WID_DIDS - 1 - COOP_WCAP_DOORS) - pw; /* let go by an enemy, out of a '?' block, a landed wind cap's */
        kind = !cap ? 0 : parent->actor_id_value != PROFILE_OBJ_MARIO_CAP ? COOP_WCAP_REL
                         : (COOP_WCAP_FL((daObjMarioCap_c *)parent) & COOP_WCAP_MINE);
    } else if (cap && (type == COOP_WCAP_T_DROPPED || type == COOP_WCAP_T_WIND || type == COOP_WCAP_T_BREATH) &&
               coop_wcap_near(&g_players[0]->m_pos, pos, COOP_WCAP_OURS)) {
        id = n + (coop_world_me() & 3) * 4 + (s_wcap_n++ & 3); /* knocked off our player */
        kind = COOP_WCAP_MINE | COOP_WCAP_ANN;
    }
    if (id < n || id >= COOP_WID_DIDS || coop_world_find((CoopWid)id) != 0)
        return -1;
    s_wcap_kind = (u8)kind;
    s_wcap_kid = (s16)id;
    return (s16)id;
}
/* ...made (every cap's spawn under a session): its kind */
extern "C" void coop_wcap_spawned(dActor_c *o) {
    if (s_wcap_kind != 0 && o->m_death_table_id == s_wcap_kid)
        COOP_WCAP_FL((daObjMarioCap_c *)o) = s_wcap_kind;
    s_wcap_kind = 0;
}
static void coop_wcap_announce(daObjMarioCap_c *cap, CoopWid w) {
    CoopWorldEv e;
    s32 y = (cap->m_pos.y - g_players[0]->m_pos.y) >> 12;
    u16 h = (u16)cap->m_prev_angle.y;
    coop_wcap_ev(&e, COOP_WEV_LEVEL, w, COOP_WCAP_KEY_SPAWN);
    e.arg[1] = (u8)((cap->m_type & 31) | (cap->m_model_index & 3) << 5);
    e.arg[2] = (u8)h;
    e.arg[3] = (u8)(h >> 8);
    e.arg[4] = (u8)(cap->m_horz_speed >> 12);
    e.arg[5] = (u8)(s8)(cap->m_speed.y >> 12);
    e.arg[6] = (u8)y;
    e.arg[7] = (u8)(y >> 8);
    coop_world_send(&e);
}
/* taken by p here (its console took it): retail's taken state, as check_touch
   and init_taken enter it, with no call on p (its owner's console made the
   change) and no 1-up; the put-on animation from the start (p's own
   no-control state is not here) */
static void coop_wcap_taken_by(daObjMarioCap_c *cap, daPly_c *p, int step) {
    AnimationFileRef *f = step == COOP_WCAP_STEP_WAIT_ANIM ? &g_mario_cap_puton_true_animation_file : &g_mario_cap_puton_animation_file;
    if (cap->m_taken || cap->should_be_killed)
        return;
    if (p == 0 || f->file_ptr == 0) {
        if (cap->m_type != daObjMarioCap_c::TYPE_RESPAWNING)
            cap->mark_for_destruction();
        return;
    }
    cap->m_player = p;
    cap->m_speed.x = cap->m_speed.y = cap->m_speed.z = 0;
    cap->m_vert_accel = 0;
    cap->m_taken_step = (u8)(step == COOP_WCAP_STEP_WAIT_ANIM ? COOP_WCAP_STEP_WAIT_ANIM : 0);
    cap->m_blink_hidden = 0;
    cap->m_carry_matrix = 0;
    cap->m_taken = 1;
    cap->m_flags &= ~COOP_WCAP_MOUTH_B;
    cap->md_cc_ac_c.vuln_flags &= ~DCC_YOSHI_TONGUE;
    cap->m_state_timer = COOP_WCAP_TAKEN_FRAMES;
    cap->m_scale.x = cap->m_scale.y = cap->m_scale.z = FX32_ONE;
    cap->m_state_entry = (s32)(void *)s_mario_cap_taken_state;
    cap->m_anm_model.set_anim((BCAFile *)f->file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    cap->m_anim_started = 1;
}
/* our player's touch, one it may take (coop_native/caps.inc coop_cap_gate): 1, not now (coop_world_take) */
extern "C" int coop_wcap_race(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    if (cap->m_taken || g_players[0]->has_no_cap() || coop_world_take(a))
        return 0; /* (with no cap: its own, no one else's: caps.inc coop_cap_refused) */
    COOP_WCAP_FL(cap) &= ~COOP_WCAP_WON;
    return 1;
}
/* the class's event (COOP_WEV_CLASS on a cap's id) */
static void coop_wcap_class_ev(dActor_c *a, const CoopWorldEv *e) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    if (e->type == COOP_WEV_TAKE && a->actor_id_value == PROFILE_OBJ_MARIO_CAP) {
        if (e->arg[0] == 1 && e->arg[1] == coop_world_me())
            COOP_WCAP_FL(cap) |= COOP_WCAP_WON; /* (our player's touch put back: coop_wcap_gate) */
        return;
    }
    if (e->type != COOP_WEV_CLASS)
        return;
    if (a->actor_id_value != PROFILE_OBJ_MARIO_CAP) { /* a flower, a feather */
        if (e->arg[0] == COOP_WCAP_EV_GONE && !a->should_be_killed) {
            a->small_poof_dust();
            a->mark_for_destruction();
        }
        return;
    }
    if (e->arg[0] == COOP_WCAP_EV_TAKEN) {
        coop_wcap_taken_by(cap, coop_world_player(e->from), e->arg[1]);
    } else if (e->arg[0] == COOP_WCAP_EV_POS && !cap->m_taken) {
        cap->m_pos.x = (s32)(s16)(e->arg[1] | e->arg[2] << 8) << 12;
        cap->m_pos.y = (s32)(s16)(e->arg[3] | e->arg[4] << 8) << 12;
        cap->m_pos.z = (s32)(s16)(e->arg[5] | e->arg[6] << 8) << 12;
        cap->m_prev_pos = cap->m_pos;
        cap->m_horz_speed = (s32)e->arg[7] << 12;
    }
}
/* our player's collider met t's (w its id: classes.inc coop_world_pkg_meet): 1, no HIT out. A cap's take
   goes out once taken (coop_wcap_gate); a flower's, a feather's now, if check_pickup takes it (its tests) */
static int coop_wcap_meet(dActor_c *t, CoopWid w) {
    daPly_c *p = g_players[0];
    CoopWorldEv e;
    if (t->actor_id_value != PROFILE_OBJ_MARIO_CAP && t->actor_id_value != PROFILE_POWER_UP_ITEM &&
        t->actor_id_value != PROFILE_FEATHER)
        return 0;
    if (t->actor_id_value == PROFILE_OBJ_MARIO_CAP || p == 0 || (t->m_flags & (COOP_WCAP_MOUTH_A | COOP_WCAP_MOUTH_B)))
        return 1;
    if (t->actor_id_value == PROFILE_POWER_UP_ITEM) {
        u32 ch = p->create_param & PLAYER_PARAM_CHAR_MASK;
        dActor_c *h = p->m_held_obj, *m = p->m_obj_in_mouth;
        if (p->is_collecting_cap() || (h != 0 && h->actor_id_value == PROFILE_MONKEY_THIEF) ||
            (ch == PLAYER_CHAR_YOSHI && m != 0 && m->actor_id_value == PROFILE_MONKEY_STAR) ||
            (t->create_param == COOP_WCAP_LUIGI && ch != PLAYER_CHAR_LUIGI))
            return 1;
    }
    coop_wcap_ev(&e, COOP_WEV_CLASS, w, COOP_WCAP_EV_GONE);
    coop_world_send(&e);
    return 1;
}
/* a COOP_WEV_LEVEL of ours (keys 0x30-0x37): a cap knocked off its sender's player, made here from its puppet */
static void coop_wcap_level_in(const CoopWorldEv *e) {
    daPly_c *p = coop_world_player(e->from);
    dActor_c *o;
    FxVec3 pos;
    CoopWid w = e->wid;
    if (e->arg[0] != COOP_WCAP_KEY_SPAWN || p == 0 || w >= COOP_WID_DIDS || (s32)w < s_next_death_table_id ||
        coop_world_find(w) != 0)
        return;
    pos = p->m_pos;
    pos.y += (s32)(s16)(e->arg[6] | e->arg[7] << 8) << 12;
    o = dActor_c::spawn(PROFILE_OBJ_MARIO_CAP, (u32)(e->arg[1] & 31) | (u32)((e->arg[1] >> 5) & 3) << 8, pos, 0, p->m_area_id, (s16)w);
    if (o == 0)
        return;
    o->m_prev_angle.y = (s16)(e->arg[2] | e->arg[3] << 8);
    o->m_angle.y = o->m_prev_angle.y;
    o->m_horz_speed = (s32)e->arg[4] << 12;
    o->m_speed.y = (s32)(s8)e->arg[5] << 12;
}
/* before each cap's update (coop_native/caps.inc coop_cap_gate): 1, a puppet's touch dropped */
extern "C" int coop_wcap_gate(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    CoopWid w;
    CoopWorldEv e;
    u32 who;
    u8 fl;
    if (!coop_world_on())
        return 0;
    w = coop_world_wid(a);
    fl = COOP_WCAP_FL(cap);
    if (w != COOP_WID_NONE && !a->should_be_killed && g_players[0] != 0) {
        if (fl & COOP_WCAP_ANN) {
            fl &= ~COOP_WCAP_ANN;
            coop_wcap_announce(cap, w);
        }
        if ((fl & COOP_WCAP_WON) && !cap->m_taken && cap->md_cc_ac_c.other_owner == 0)
            cap->md_cc_ac_c.other_owner = g_players[0]->unique_id; /* ours by the verdict: taken as touched */
        if (cap->m_taken && !(fl & COOP_WCAP_SENT) && cap->m_player == g_players[0] && cap->m_taken_step != COOP_WCAP_STEP_PUT_ON) {
            coop_wcap_ev(&e, COOP_WEV_CLASS, w, COOP_WCAP_EV_TAKEN);
            e.arg[1] = cap->m_taken_step;
            if (coop_world_send(&e))
                fl |= COOP_WCAP_SENT;
            fl &= ~COOP_WCAP_WON;
        }
        if (!cap->m_taken && !(fl & COOP_WCAP_POS) && ((fl & COOP_WCAP_MINE) || ((fl & COOP_WCAP_REL) && coop_world_am_authority())) &&
            cap->m_with_mesh_clsn.is_on_ground()) {
            s32 x = cap->m_pos.x >> 12, y = cap->m_pos.y >> 12, z = cap->m_pos.z >> 12;
            coop_wcap_ev(&e, COOP_WEV_CLASS, w, COOP_WCAP_EV_POS);
            e.arg[1] = (u8)x; e.arg[2] = (u8)(x >> 8);
            e.arg[3] = (u8)y; e.arg[4] = (u8)(y >> 8);
            e.arg[5] = (u8)z; e.arg[6] = (u8)(z >> 8);
            e.arg[7] = (u8)(cap->m_horz_speed >> 12);
            if (coop_world_send(&e))
                fl |= COOP_WCAP_POS;
        }
        COOP_WCAP_FL(cap) = fl;
    }
    who = cap->md_cc_ac_c.other_owner;
    if (who != 0) {
        dActor_c *p = dActor_c::find_with_id(who);
        if (p != 0 && coop_world_is_puppet(p)) {
            cap->md_cc_ac_c.other_owner = 0;
            return 1;
        }
    }
    return 0;
}
/* each frame (coop_world_pkg_frame): every puppet in the form its owner wears,
   once that form held COOP_WCAP_FORM_HOLD frames (its owner's change flickers
   create_param between the two forms every 2-3 frames: G7a's 078d164 note) */
#define COOP_WCAP_FORM_HOLD 8
#if COOP_WCAP_FORM
static u8 s_wcap_ch[4], s_wcap_hold[4]; /* by aid: its form last seen, frames it held */
#endif
static void coop_wcap_frame(void) {
#if COOP_WCAP_FORM
    int aid, k;
    if (!coop_world_on())
        return;
    for (aid = 0; aid < 4; aid++) {
        daPly_c *p;
        int ch;
        if (aid == coop_world_me() || !((coop_world_members() >> aid) & 1))
            continue;
        ch = coop_world_char_of(aid);
        if (ch < 0)
            continue;
        if ((u8)(ch & 3) != s_wcap_ch[aid]) {
            s_wcap_ch[aid] = (u8)(ch & 3);
            s_wcap_hold[aid] = 0;
            continue;
        }
        if (s_wcap_hold[aid] < COOP_WCAP_FORM_HOLD) {
            s_wcap_hold[aid]++;
            continue;
        }
        p = coop_world_player(aid);
        if (p == 0 || !coop_world_is_puppet((dActor_c *)p) || (u32)(ch & 3) == (p->create_param & 3) || p->m_cap_flags != 0)
            continue;
        p->set_new_hat_character((u32)(ch & 3), 0, 1); /* (a cap change run to its end at once: players.inc coop_cap_change_now) */
        for (k = 0; k < 8 && (p->m_cap_flags & 7) != 0; k++) {
            p->m_cap_timer = 0;
            p->update_character_change();
        }
        p->m_cap_palette_blend = 0;
    }
#endif
}
