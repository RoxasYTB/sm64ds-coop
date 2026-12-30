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
   - Each puppet wears the form its owner's world block gives: G7a's
     coop_g7a_expose (ours, the same calls, taken out since).
   - A capped Goomba of the level (its id W) that dies is made again at its
     home, dormant (respawn_if_has_cap): its copy has W too. Its cap let go
     (a cap shown) and its end go out (COOP_WEV_LEVEL key 0x31, wid W) and
     play on each console where it still lives, awake: its cap let go there
     too (the cap 447 - W), then its own stomp death at once (its copy made
     there: W). Where it died already (its HIT played first) or sleeps:
     nothing (the echoes too). A copy wakes on each console by its own cap
     logic (retail's: that console's player), not while a player wears its
     cap (taken, the cap's map slot goes at once: coop_wcap_gate); one Yoshi
     swallows is its console's own (-1), as before (WP-Y's GONE ends it
     elsewhere).
   - A power flower or a feather (POWER_UP_ITEM, FEATHER) on the ground is
     the same: one out of a '?' block has 447 - the block's id; our player's
     touch (coop_wcap_meet, where the core would send it) goes out as its
     take when check_pickup takes it, and the others' copy goes: no power
     given to a puppet here, no power music for another's (its look is its
     owner's: G7a).
   Its flags are the cap's own (COOP_WCAP_FL): a cap made again starts clean. */
#include "game/actors/item/cap.h"
#include "game/actors/enemy/goomba.h"
#include "engine/file/shared_file_ref.h"
#include "engine/animation/frame_control.h"
extern char s_mario_cap_taken_state[];   /* (ov002 cap.cpp: the taken state's record) */
extern AnimationFileRef g_mario_cap_puton_animation_file, g_mario_cap_puton_true_animation_file;
extern s16 s_next_death_table_id;        /* (ov002 stage_object_list.cpp: the level's ids so far) */
#define COOP_WCAP_EV_TAKEN 1             /* COOP_WEV_CLASS: taken by its sender's player, arg[1] its step */
#define COOP_WCAP_EV_POS 2               /* ...lies here: arg[1..6] x, y, z (units), arg[7] its horizontal speed */
#define COOP_WCAP_EV_GONE 3              /* ...(a flower, a feather) taken by its sender's player: gone here */
#define COOP_WCAP_KEY_SPAWN 0x30         /* COOP_WEV_LEVEL (HOOKS.md wpk-level): knocked off its sender's player */
#define COOP_WCAP_KEY_KRB 0x31           /* ...a capped Goomba's (wid: its id) cap let go or end on its sender's console */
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
static dActor_c *s_wkrb_by;              /* a Goomba whose cap is let go here (coop_wcap_level_in): its maker */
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
/* a capped Goomba g's cap let go or end, out (asleep 1: its copy asleep here, told at an arrival, w_dyn.inc) */
static void coop_wkrb_send(dActor_c *g, u32 asleep) {
    CoopWorldEv e;
    coop_wcap_ev(&e, COOP_WEV_LEVEL, (CoopWid)g->m_death_table_id, COOP_WCAP_KEY_KRB);
    e.arg[1] = (u8)asleep;
    coop_world_send(&e);
}
/* dActor_c::spawn of a cap, a flower, a feather or a Goomba with no death id (title.inc coop_spawn): its id (-1: its own here) */
extern "C" s16 coop_wcap_spawn_id(u32 profile, dActor_c *parent, u32 param, const FxVec3 *pos) {
    int type = (int)(param & 0xff), id = -1, n = s_next_death_table_id, kind = 0, cap = profile == PROFILE_OBJ_MARIO_CAP;
    s_wcap_kind = 0;
    if (s_wkrb_by != 0)
        parent = s_wkrb_by; /* (a Goomba's cap let go here: its) */
    if (profile - PROFILE_KURIBO < 3u) { /* respawn_if_has_cap: a capped Goomba's copy, its maker's id (one swallowed:
        made in its eater's update, its own), in a session even with nobody else in the level. Made with no id there
        (the world off), the copy of one killed before a member came was ours alone: at the meeting, two capped
        Goombas at its home, each console's own, each walking its own way, a hit on one nothing to the other
        (BOT-S2's hmc.4, HMC's entrance: 12 to 28 s, up to 600 apart) */
        if (!coop_is_active() || parent == 0 || parent->actor_id_value != profile || (u32)parent->m_death_table_id >= (u32)n)
            return -1;
        parent->untrack_in_death_table(); /* (its death's bit, cleared by retail just after: set, no copy would be made) */
        coop_wkrb_send(parent, 0); /* (one played here goes out again: a copy there, asleep; none with the world off) */
        return parent->m_death_table_id;
    }
    if (!coop_world_on() || g_players[0] == 0)
        return -1;
    if (cap && parent != 0 && parent->actor_id_value == PROFILE_OBJ_MARIO_CAP && ((daObjMarioCap_c *)parent)->m_taken &&
        parent->create_param == param && (u32)parent->m_death_table_id < COOP_WID_DIDS)
        return parent->m_death_table_id; /* a respawning cap made again: its place's id */
    if ((!cap || type == COOP_WCAP_T_SPAWNED) && parent != 0 && parent->actor_id_value != PROFILE_PLAYER &&
        coop_wcap_near(&parent->m_pos, pos, COOP_WCAP_NEAR)) {
        CoopWid pw = coop_world_wid(parent);
        if (pw < COOP_WID_DIDS) { /* (a level object's: not a born one's, COOP_WID_DYN, G7a 27/12) */
            id = (COOP_WID_DIDS - 1 - COOP_WCAP_DOORS) - pw; /* let go by an enemy, out of a '?' block, a landed wind cap's */
            if (parent->actor_id_value - PROFILE_KURIBO < 3u) {
                coop_wkrb_send(parent, 0); /* (a Goomba's cap, the only thing one lets go: let go there too, and its end) */
                /* its icon's kind (create_param's bits 8-11) back for its copy, made by respawn_if_has_cap from it:
                   masked off at its init, so retail's copy has kind 0 and the cap's next carrier was the oldest
                   kind-0 one or this copy by the order of each console's own spawns (27/12 gbc5: BoB's 188
                   punched, 187 back on the other console instead). Kept, it is this copy again on every console
                   once its cap is gone (cap_icon_mgr_dispatch: the highest kind first) */
                parent->create_param |= (u32)((daKrb_c *)parent)->m_had_bank1_cap << 8;
            }
        }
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
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc: once no player has it) */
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
            if (a->actor_id_value == PROFILE_FEATHER) /* (WP-K 29/12, x96) what its taker's screen shows: a feather's
                sparkle (wing_feather.cpp's touch: PTCL_ITEM_VANISH), a flower none (check_pickup). A puff before, here
                alone, on every screen but its taker's */
                ParticleFx::EffectSystem::new_simple(PTCL_ITEM_VANISH, a->m_pos.x, a->m_pos.y, a->m_pos.z);
            coop_sync_kill(a); /* (taken by its sender while on our Yoshi's tongue or in its mouth: it goes once let go,
                swallowed there as the base game's; killed at once, that Yoshi's pointer to it dangled. G7b, 27/12) */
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
    if (t->actor_id_value == PROFILE_OBJ_MARIO_CAP || p == 0 || (t->m_flags & (COOP_WCAP_MOUTH_A | COOP_WCAP_MOUTH_B)) ||
        (t->actor_id_value == PROFILE_FEATHER && (p->create_param & PLAYER_PARAM_CHAR_MASK) != PLAYER_CHAR_MARIO))
        return 1; /* (WP-K 29/12, x83) a feather is Mario's (a '?' block's prize for Mario alone): another's touch takes
            nothing, as G5's FEATHER pre in coop_sync_cull clears it there (its own touch would end it for anyone,
            init_wing_feathers refusing the wings alone) */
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
/* a COOP_WEV_LEVEL of ours (keys 0x30-0x37): a cap knocked off its sender's player, made here from its puppet;
   key 0x31, a capped Goomba's cap let go or end there: ours of its id, awake, lets its cap go and dies */
static void coop_wcap_level_in(const CoopWorldEv *e) {
    daPly_c *p;
    dActor_c *o;
    FxVec3 pos;
    CoopWid w = e->wid;
    if (e->arg[0] == COOP_WCAP_KEY_KRB) {
        daKrb_c *g = (daKrb_c *)coop_world_find(w);
        if (g == 0 || g->actor_id_value - PROFILE_KURIBO >= 3u || g->m_is_dormant || g->m_eating_player != 0)
            return; /* (dead here, its copy asleep: an echo's too) */
        if (e->arg[1]) { /* (B 28/12, d14's b45) asleep at its decider's, awake here: this console came into the level
            after its death, its level from its start. Asleep here too, as respawn_if_has_cap's copy (unseen, held by
            w_dyn.inc's coop_world_dyn_hold, woken by its decider's first place), no death nor cap let go */
            g->m_is_dormant = 1;
            g->m_dormant_flags = g->m_flags;
            g->m_flags &= ~0x10000001u;
            return;
        }
        pos.x = pos.z = 0;
        pos.y = 108 << 12; /* (its cap's place on it: release_cap's callers') */
        s_wkrb_by = g;
        g->release_cap(pos); /* (a cap shown: out, its id 447 - W; hidden or let go already: none) */
        s_wkrb_by = 0;
        if (g->m_death_state == 0) { /* its stomp death, retail's whole start (kill_by_attack, as react_to_collision
            after DEATH_STOMPED; no attacker: G7b's hook plays retail's body alone): 15 frames, still, no egg's target.
            Ended at once before, its copy W was made before a hit on it from there came (the key goes out as it
            reacts, G7b's meeting 2 frames later), which marked the copy asleep: kept, played at its wake, it died
            there (27/12 gbc14, Luigi's dive 0x40140a on Yoshi's console; gbc10b). Now it falls on the dying one,
            which no longer reacts (a hit more than 15 frames late, resent after a loss, still marks the copy) */
            g->m_death_state = daKrb_c::DEATH_STOMPED;
            g->kill_by_attack(0, 0);
        }
        return;
    }
    p = coop_world_player(e->from);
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
/* (CoopWorldClass.want, classes.inc) a Goomba's place out from its decider: not while it sleeps, a capped one's copy
   at its home (respawn_if_has_cap; c1be59b: the dead one's id W), nor while it dies, its death each console's own.
   Retail's copy never moves; the place sent for W was the dead one's, rolling away from where it died there, and the
   copy asleep elsewhere took it: it woke there, off its home (27/12 gbc10a: 1 490 units off on Yoshi's console, dead
   at its wake; gbc12b: the test map's 42). The copy's home sent pulled a dying one there */
static int coop_wkrb_want(const dActor_c *a) {
    const daKrb_c *g = (const daKrb_c *)a;
    return !(g->m_is_dormant | g->m_death_state);
}
/* (CoopWorldClass.take) its decider's place. (B 28/12, d14) A copy asleep here while another console decides it has no
   update (w_dyn.inc's coop_world_dyn_hold: its own cap list's wake, this console's alone, not taken). Its decider
   sends its place awake only (above): the first one wakes it, at its next update, as retail's (get_cap_state: the
   icon's REAL bit; its puff 290 too), its hold ended (its dormancy 2) */
static void coop_wkrb_take(dActor_c *a, const u8 *d, s32 age) {
    daKrb_c *g = (daKrb_c *)a;
    coop_world_take_pos(a, d, age); /* (first: a alone kept over the call) */
    if (g->m_is_dormant) {
        g->m_is_dormant = 2;
        g->m_cap_icon.m_flags |= CAPICON_FLAG_REAL;
    }
}
/* before each cap's update (coop_native/caps.inc coop_cap_gate): 1, a puppet's touch dropped */
extern "C" int coop_wcap_gate(dActor_c *a) {
    daObjMarioCap_c *cap = (daObjMarioCap_c *)a;
    CoopWid w;
    CoopWorldEv e;
    u32 who;
    u8 fl;
    daPly_c *me = g_players[0];
    if (!coop_world_on())
        return 0;
    /* Our player with no cap: its own character's resting caps (kind 4, CAPICON_KIND_RESET: the thief Ukiki's
       give-back, TOUCH_WAIT) shown, as retail's cap_icon_mgr_dispatch_no_cap shows them. A session's dispatch
       (coop_cap_tick, as a neutral player) never looks again at a list set aside at the level's start, none of its
       caps there: TTM's give-back lay dormant at its taker's feet, on the host and on the guest (BOT-S4 s4zg 092758,
       s4zi 101637, l51). No map icon for it (no slot taken) */
    if (me != 0 && cap->m_icon_kind == CAPICON_KIND_RESET && cap->m_cap_icon.m_character == me->m_character &&
        me->has_no_cap())
        cap->m_cap_icon.m_flags |= CAPICON_FLAG_REAL;
    w = coop_world_wid(a);
    fl = COOP_WCAP_FL(cap);
    if (w != COOP_WID_NONE && !a->should_be_killed && g_players[0] != 0) {
        if (cap->m_taken && (fl & COOP_WCAP_REL))
            cap->m_cap_icon.m_slot = -1; /* an enemy's cap taken, by our player or a puppet: its map slot given back
                now (coop_cap_slots_check), so its end no longer has its list looked at again (dCapIcon_c::unlink, a
                slot held: cap_icon_mgr_clear_dispatched). Looked at again with the dispatchers' neutral player
                (coop_cap_tick), the copy its Goomba left at its home woke there with that cap while a player wore
                it: on the console of a player who was not its character, at once (QA 27/12, capkey2 l31lean: Luigi
                took Mario's, the copy woke at Yoshi's), at the taker's once its change ended. It sleeps now till the
                list is looked at again for another reason (a cap knocked off that player, its end), as the base game's */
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
