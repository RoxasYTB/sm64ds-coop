/* sm64ds-coop: NPC talks under native sync, the same on both consoles. A
   mods/extra file: no retail slot.

   ---- the other player's talk, started here too ----
   A talk starts in the NPC's update (daPly_c::start_talk: a walk or a wait,
   A or B pressed in its talk cylinder). The other player held here (a
   puppet, coop_sync_fix) runs no state of its own, so here the NPC never talked
   and never did what it does after (a cannon, a star, a fight). Its owner's
   truth decides: in st_talk the truth's spare bits name the one talked to
   (coop_talk_id: death-table id + 1, 10 bits: state-timer bits 8-13 and step
   bits 4-7, coop_sync_take_v). A truth whose player began a talk lately (a truth
   not in a talk within COOP_TK_FRESH frames, its box not closed yet) that
   ours does not have puts ours in the same talk at once, at step 0 with the
   same NPC (coop_talk_truth), and the NPC's next update starts it: its talk
   cylinder is shown the player (coop_talk_poke), King Bob-omb's nearest player
   is that one. Ours is then some frames behind; the first box's close (the
   talker's record, coop_talk_waiting) puts both back on the same frame: its
   wait counts from the record of the truth's frame (coop_talk_base), so a box
   closed before ours opened still counts. What the talk gives (the cannon,
   Toad's star, the fight, the star after it) comes after a close: the same
   frame on both. NPCs: Bob-omb Buddy 181, KANBAN 183 and TATEFUDA 184
   signs, Toad 185, King Bob-omb 189 (coop_native.cpp s_sync_own). Log 130 F
   actor_id_value death-id.

   ---- the cannon scene (Bob-omb Buddy, state 2) ----
   Its steps 1 and 3 wait on the camera's pan (pan_camera_to_shutter,
   pan_camera_back), each console's own camera: other lengths, so the next
   message opened on other frames. The talker's console pans and, arrived,
   bumps its closed-box count (coop_talk_bump, the record's pad byte, as a box
   close); every console ends the step when that count moves, the shutter
   opening at the same frame everywhere. Till then the step is parked for
   the update (TK_PARK, put back after: coop_talk_after). Log 131 F step (the
   talker's console arrived), 132 F step talker-slot (the step ended).

   ---- the camera ----
   While an NPC updates for the other player's talk here (the Buddy's scene,
   King Bob-omb's talks), whatever it does to our camera is undone after its
   update: where the camera looks and stands, its hold bit (hold_for_script, 8) and
   the cannon view hold_for_script clears, with its circle. Shakes stay. */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "game/camera/camera.h"
#include "engine/collision/hitbox.h"
#include "game/actors/npc/bob_omb_buddy.h"
#include "game/actors/npc/toad.h"
#include "game/actors/object/wall_sign.h"
#include "game/actors/object/sign_post.h"
#include "game/actors/boss/king_bob_omb.h"
#include "game/actors/object/cannon_shutter.h"
#include "game/actors/boss/bowser.h"
#include "game/actor/profile_ids.h"
#include "game/actors/enemy/boo.h"

extern daPly_c *g_players[];
extern dCamera_c *g_camera;
extern daPly_c::MachineState st_talk; /* st_talk */
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern daPly_c *g_closest_player_cache;             /* closest_player's answer, this actor */
extern "C++" u8 g_in_cannon_view;              /* this console's cannon view */
extern struct dFdBrightness_c *g_transition_fader; /* (game_decls.h's: in the cannon view, its circle) */
dActor_c *coop_find_object(int id);             /* (mods/wbt_context.cpp) */
extern "C" {
void coop_talk_bump(void);     /* a closed box more in our record (coop_native.cpp) */
int coop_talk_message_now(int slot); /* a slot's closed-box count this frame, from the records */
s32 coop_door_frame(void);    /* s_sync.F once the other player runs here, else -1 */
}

#define TK_BUDDY  181 /* RED_BOMBHEI */
#define TK_KANBAN 183
#define TK_SIGN   184 /* TATEFUDA */
#define TK_TOAD   185 /* KINOPIO */
#define TK_KING   189 /* BOMBKING */
#define TK_PARK   0x80 /* a Buddy scene step no case runs (parked till the record moves) */
#define COOP_TK_FRESH 8
/* ---- the ghost hunt's Boos (issue #30) ----
   A hunt Boo beaten freezes its beater in a talk (update_defeated: start_talk,
   b_ 1), counts itself on the Big Boo and only then shows its message. Not
   one of the talks above: the other player's copy here never entered it,
   so the Boo waited at its first step for good and was never counted on
   this console. Each console counted its own player's Boos (3 + 2 never
   made 5): no Big Boo. Here, as a sign: the copy enters its owner's talk
   with it; the box's end is the record's (coop_boss_view). */
#define TK_BOO_HUNT 2          /* boo.cpp's TRS_VARIANT_GHOST_HUNT */
#define TK_BOO_DEFEATED 5      /* boo.cpp's BOO_STATE_DEFEATED */
#define TK_BOO_START_TALK 0    /* boo.cpp's DEFEATED_STEP_START_TALK */

static int coop_talk_talking(const daPly_c *p) { return (u32)p->m_state == (u32)&st_talk; }

/* The truth's name for the one it talks to: death-table id + 1, 0 = none. */
extern "C" u32 coop_talk_id(const daPly_c *p) {
    const dActor_c *a = (const dActor_c *)(const void *)p->m_talk_actor;
    if (a == 0 || a->m_death_table_id < 0 || a->m_death_table_id >= 1023 || a->actor_id_value == PROFILE_PLAYER)
        return 0;
    return (u32)a->m_death_table_id + 1;
}

#if !COOP_NOLS /* (no lockstep: dead, its callers are lockstep only) */
/* The NPC can start a talk with q now (idle, or King Bob-omb's own). */
static int coop_talk_ready(dActor_c *a, daPly_c *q) {
    switch (a->actor_id_value) {
    case TK_BUDDY:
        return ((daRedBombhei_c *)a)->m_state == 0;
    case TK_KANBAN:
        return ((daObjKanban_c *)a)->m_talking_player == 0;
    case TK_SIGN:
        return ((daObjTatefuda_c *)a)->m_state == daObjTatefuda_c::STATE_IDLE;
    case TK_TOAD:
        return ((daKinopio_c *)a)->m_state == 0;
    case TK_KING:
        return ((daBombking_c *)a)->m_intro_talked == 0 || ((daBombking_c *)a)->m_talking_player == q;
    case PROFILE_TERESA: {
        const daTrs_c *t = (const daTrs_c *)a;
        return t->m_variant == TK_BOO_HUNT && t->m_state == TK_BOO_DEFEATED && t->m_sub_state == TK_BOO_START_TALK &&
               t->m_talk_player == q;
    }
    }
    return 0;
}
#endif

/* by the player's slot (m_player_no): */
#if !COOP_NOLS /* (no lockstep: coop_talk_truth's only) */
static s32 s_talk_free_fs[4] = {-FX32_CONST(16), -FX32_CONST(16), -FX32_CONST(16), -FX32_CONST(16)}; /* the owner's last truth not in a talk */
static s32 s_talk_last_fs[4];
static u8 s_talk_arms[4];              /* 1 + the record count the forced talk's first box waits from */
static dActor_c *s_talk_arm_as[4];
#endif
/* coop_sync_fix, every truth with its speeds (tm, step: coop_sync_take_v's), before
   its hold: 1 = our run of the other player was put in the owner's talk.
   base: the other's closed-box count in the record of frame tf. */
#define TK_KOOPA 0x117
extern "C" int coop_talk_meet(daPly_c *c, u32 st);
#if !COOP_NOLS /* (no lockstep: dead, its callers are lockstep only) */
extern "C" int coop_talk_truth(daPly_c *q, u32 st, u16 tm, u8 step, s32 tf, u8 base) {
    dActor_c *a;
    FxVec3 pos;
    u32 id;
    int sl = q->m_player_no & 3;
#define s_talk_free_f s_talk_free_fs[sl]
#define s_talk_last_f s_talk_last_fs[sl]
#define s_talk_arm s_talk_arms[sl]
#define s_talk_arm_a s_talk_arm_as[sl]
    if (tf < s_talk_last_f)
        s_talk_free_f = -0x10000; /* a new session */
    s_talk_last_f = tf;
    if (st != (u32)&st_talk) {
        s_talk_free_f = tf;
        if (!coop_talk_talking(q))
            s_talk_arm = 0;
        return 0;
    }
    /* Bowser's intro talk, met before he came here (a newcomer: the transfer
       brought him after its meeting, coop_talk_meet found none): ours enters it
       now, still at step 0 (coop_talk_step then takes his box's step), or the
       copy stays out of it and his talk's end parts (L36 4P) */
    if (!coop_talk_talking(q) && (step & 15) <= 2 && q->m_eating_player == 0) {
        id = ((tm >> COOP_TM_TALK_SHIFT) & (u32)COOP_TM_TALK_ID) | (u32)(step >> 4) << 6;
        a = dActor_c::find_with_actor_id(TK_KOOPA, 0);
        if (a != 0 && (id == 0 || (int)id - 1 == a->m_death_table_id) && coop_talk_meet(q, st))
            return 1;
    }
    /* (a talk met mid-way, or its box already up long: not started again here) */
    if (coop_talk_talking(q) || tf - s_talk_free_f > COOP_TK_FRESH || (step & 15) > 2 || q->m_eating_player != 0)
        return 0;
    id = ((tm >> COOP_TM_TALK_SHIFT) & (u32)COOP_TM_TALK_ID) | (u32)(step >> 4) << 6;
    if (id == 0)
        return 0;
    a = coop_find_object((int)id - 1);
    if (a == 0 || !coop_talk_ready(a, q))
        return 0;
    pos = q->m_pos;
    if ((u32)q->m_state == (u32)&st_no_control && q->m_no_ctrl_kind != 17)
        q->m_is_no_control = 0; /* (change_state leaves it only for a walk or a swim) */
    q->m_pre_clsn_pos = pos;    /* (st_talk_init puts the player there) */
    q->m_state_step = 0;
    q->change_state(st_talk);
    if (!coop_talk_talking(q))
        return 0;
    q->m_pos = pos;
    q->m_talk_actor = a;       /* as start_talk */
    q->m_state_step = 0;
    s_talk_arm = (u8)(1 + (base & COOP_IN_MSG_SEQ));
    s_talk_arm_a = a;
    coop_log(130, tf, a->actor_id_value, (int)id - 1);
    return 1;
#undef s_talk_free_f
#undef s_talk_last_f
#undef s_talk_arm
#undef s_talk_arm_a
}
#endif
/* ---- Bowser's intro talk (run_intro_talk) ----
   His first update's start_talk(b_ 1) takes the player nearest, before the
   meeting: each console's own (the copies are not there yet), so each froze
   its own player and the copies spawned out of the talk (st_talk is no free
   state: coop_sync_spawn). At the meeting a copy whose owner's truth is in that
   talk, still at step 0, enters it too: every player frozen on every
   console, as alone. His message then goes to his target (closest_player, the
   same everywhere), its box on the target's console, its close the same frame
   everywhere (coop_talk_waiting); the others, still at step 0, are let go once
   his talk is over (m_talk_step 3: coop_talk_koopa_free, each frame's start, the
   same frame on every console). His defeat talk starts again from m_talk_step
   0 with his target alone. */
extern "C" int coop_talk_meet(daPly_c *c, u32 st) {
    dActor_c *a;
    FxVec3 pos;
    /* (no truth speeds before COOP_NS_VF, so no talk id: the level's
       Bowser, in his intro talk. Ours may not be in it: a newcomer whose
       Bowser came after its player's landing; the transfer brings his) */
    if (st != (u32)&st_talk || coop_talk_talking(c))
        return 0;
    a = dActor_c::find_with_actor_id(TK_KOOPA, 0);
    if (a == 0 || ((daKpa_c *)a)->m_talk_step >= 3)
        return 0;
    pos = c->m_pos;
    c->m_pre_clsn_pos = pos; /* (st_talk_init puts the player there) */
    c->m_state_step = 0;
    c->change_state(st_talk);
    if (!coop_talk_talking(c))
        return 0;
    c->m_pos = pos;
    c->m_talk_actor = a; /* as start_talk */
    c->m_state_step = 0;
    coop_log(134, c->m_player_no, a->actor_id_value, a->m_death_table_id); /* log 134 slot actor_id_value death-id */
    return 1;
}
/* A copy met in his talk at step 0 whose owner has his box open (his
   target, a newcomer meeting the others mid-box: here his message went out
   before the transfer brought him): at the box's step too, its close
   counted from the owner's record of the truth's frame (coop_talk_truth's
   base), so it ends on the frame it ends everywhere. coop_sync_fix, every
   truth with its speeds. */
#if !COOP_NOLS /* (no lockstep: dead, its callers are lockstep only) */
extern "C" void coop_talk_set_base(int slot, u8 b);
extern "C" void coop_talk_step(daPly_c *q, u32 st, u8 step, u8 base) {
    dActor_c *a;
    if (st != (u32)&st_talk || (step & 15) != 2 || !coop_talk_talking(q) || q->m_state_step != 0)
        return;
    a = (dActor_c *)(void *)q->m_talk_actor;
    if (a == 0 || a->actor_id_value != TK_KOOPA || ((daKpa_c *)a)->m_talk_step != 2)
        return;
    q->m_state_arg = 0; /* (run_intro_talk's show_message: d 0, e 0) */
    q->m_state_step = 2;
    coop_talk_set_base(q->m_player_no, (u8)(base & COOP_IN_MSG_SEQ));
    coop_log(138, q->m_player_no, a->actor_id_value, base & COOP_IN_MSG_SEQ); /* log 138 slot actor_id_value base */
}
#endif
extern daPly_c::MachineState st_walk; /* st_walk: a talk's own end (st_talk_main step 6) */
extern "C" u8 g_active_player_slot;
extern "C" void coop_talk_koopa_free(void) {
    int i;
    for (i = 0; i < 4; i++) {
        daPly_c *p = g_players[i];
        dActor_c *a;
        u8 slot;
        if (p == 0 || !coop_talk_talking(p) || p->m_state_step != 0)
            continue;
        a = (dActor_c *)(void *)p->m_talk_actor;
        if (a == 0 || a->actor_id_value != TK_KOOPA || ((daKpa_c *)a)->m_talk_step < 3)
            continue;
        slot = g_active_player_slot;
        g_active_player_slot = p->m_player_no;
        p->change_state(st_walk);
        g_active_player_slot = slot;
        coop_log(137, i, a->actor_id_value, 0); /* log 137 slot actor_id_value */
    }
}

/* coop_talk_opened: the count a talker's box waits to move from (now: this
   frame's record), the forced talk's first one counted from its owner's. */
extern "C" u8 coop_talk_base(daPly_c *p, u8 now) {
#if COOP_NOLS /* (no lockstep: no forced talk, s_talk_arms was coop_talk_truth's) */
    (void)p;
    return now;
#else
    int sl = p->m_player_no & 3;
    u8 b = s_talk_arms[sl];
    if (b == 0 || sl == 0 || p != g_players[sl])
        return now;
    s_talk_arms[sl] = 0;
    return (dActor_c *)(void *)p->m_talk_actor == s_talk_arm_as[sl] ? (u8)(b - 1) : now;
#endif
}

/* its talk cylinder met q (dCc_c::process's talk bit), read by its idle */
static void coop_talk_poke(dCc_c *c, daPly_c *q) {
    c->hit_flags |= DCC_TOUCHED;
    c->other_owner = q->unique_id;
}

/* What coop_talk_after puts back after the NPC's update. */
static dCamera_c *s_talk_camera; /* the camera guarded (0: none) */
static s32 s_talk_look[3], s_talk_pos[3]; /* (plain words: a static FxVec3 registers a destructor) */
static u32 s_talk_hold;
static u8 s_talk_view;
static struct dFdBrightness_c *s_talk_fd; /* (g_transition_fader) */
#if !COOP_NOLS /* (no lockstep: the Buddy is WP-T's, w_talk.inc) */
static daRedBombhei_c *s_talk_park;
static u8 s_talk_park_step;
#endif
static void coop_talk_guard(void) {
    dCamera_c *c = g_camera;
    if (c == 0 || s_talk_camera != 0)
        return;
    s_talk_camera = c;
    s_talk_look[0] = c->lookAt.x; s_talk_look[1] = c->lookAt.y; s_talk_look[2] = c->lookAt.z;
    s_talk_pos[0] = c->pos.x; s_talk_pos[1] = c->pos.y; s_talk_pos[2] = c->pos.z;
    s_talk_hold = c->m_flags & 8;
    s_talk_view = g_in_cannon_view;
    s_talk_fd = g_transition_fader;
}
/* (coop_answer_slow, right after the NPC's update) */
#if COOP_NOLS
extern "C" int coop_wtalk_npc(dActor_c *a);  /* (coop_world/w_talk.inc, WP-T; -1: not one of its NPCs) */
extern "C" void coop_wtalk_after(void);
#endif
extern "C" void coop_talk_after(void) {
    dCamera_c *c = s_talk_camera;
#if COOP_NOLS
    coop_wtalk_after(); /* WP-T: what its update gave our player's talk, out */
#endif
    if (c != 0) {
        s_talk_camera = 0;
        c->lookAt.x = s_talk_look[0]; c->lookAt.y = s_talk_look[1]; c->lookAt.z = s_talk_look[2];
        c->pos.x = s_talk_pos[0]; c->pos.y = s_talk_pos[1]; c->pos.z = s_talk_pos[2];
        c->m_flags = (c->m_flags & ~8u) | s_talk_hold;
        g_in_cannon_view = s_talk_view;
        if (s_talk_view) /* (hold_for_script's end_cannon_view_wipe dropped our circle) */
            g_transition_fader = s_talk_fd;
    }
#if !COOP_NOLS
    if (s_talk_park != 0) {
        if (s_talk_park->m_cutscene_step == TK_PARK)
            s_talk_park->m_cutscene_step = s_talk_park_step;
        s_talk_park = 0;
    }
#endif
}

#if !COOP_NOLS /* (no lockstep: the Buddy is WP-T's, w_talk.inc; coop_talk_npc never comes here) */
/* The Buddy's cannon scene (state 2). */
static daRedBombhei_c *s_talk_cs; /* the scene whose steps the count below times */
static u8 s_talk_base, s_talk_sent;
static int coop_talk_buddy(daRedBombhei_c *b, daPly_c *q, int start) {
    daPly_c *t = b->m_talk_player;
    int local, now, step, r = 0;
    if (start && b->m_state == 0) {
        coop_talk_poke(&b->md_cc_ac_c, q);
        return 0;
    }
    if (b->m_state != 2 || t == 0 || (t != g_players[0] && t != q))
        return 0;
    local = t == g_players[0];
    now = coop_talk_message_now(local ? 0 : t->m_player_no);
    if (!local) {
        coop_talk_guard(); /* its scene's camera is its talker's console's */
        r = 1;
    }
    step = b->m_cutscene_step;
    if (step == 0) {
        s_talk_cs = 0;
        if (t->get_talk_state() == 2) { /* the update starts the scene now (the box closed: same frame on both) */
            s_talk_cs = b;
            s_talk_base = (u8)now;
            s_talk_sent = 0;
        }
        return r;
    }
    if (!((step == 1 && b->m_shutter_id != 0) || step == 3))
        return r;
    if (s_talk_cs != b) { /* (met mid-scene) */
        s_talk_cs = b;
        s_talk_base = (u8)now;
        s_talk_sent = 0;
    }
    if (local && !s_talk_sent) {
        int done;
        if (step == 1)
            done = dActor_c::find_with_id(b->m_shutter_id) != 0 && b->pan_camera_to_shutter();
        else
            done = b->pan_camera_back();
        if (done) { /* arrived here: the step ends on every console when the record says so */
            coop_talk_bump();
            s_talk_sent = 1;
            coop_log(131, coop_door_frame(), step, 0);
        }
    }
    /* (its talk over: no count will come, e.g. a scene its console did not
       run: the step ends at once instead of waiting for good) */
    if (now != s_talk_base || t->get_talk_state() == -1) {
        s_talk_base = (u8)now;
        s_talk_sent = 0;
        if (step == 1) { /* step 1's end, as its update does it */
            daObjCannonShutter_c *sh = (daObjCannonShutter_c *)dActor_c::find_with_id(b->m_shutter_id);
            if (sh == 0)
                return r;
            sh->start_opening();
        }
        b->m_cutscene_step = (u8)(step + 1);
        coop_log(132, coop_door_frame(), step, local ? 0 : t->m_player_no);
        return r;
    }
    s_talk_park = b;
    s_talk_park_step = (u8)step;
    b->m_cutscene_step = TK_PARK;
    return 1;
}
#endif

/* coop_sync_own_run, before the update of an actor of ours (in a session):
   1 = coop_talk_after after it. */
extern "C" int coop_talk_npc(dActor_c *a) {
    daPly_c *q = 0;
    int talk, start, sl;
#if COOP_NOLS
    /* no lockstep: Toad, the Bob-omb buddy, the mother penguin and the
       snowman are WP-T's (each talk its talker's console's, w_talk.inc);
       the 1.3.9 talk below (the other player's talk played here) only for
       the others of 181..189 (signs, King Bob-omb) */
    if ((talk = coop_wtalk_npc(a)) >= 0)
        return talk;
    if (a->actor_id_value < TK_BUDDY || a->actor_id_value > TK_KING)
        return 0;
#endif
    for (sl = 1; sl < 4 && q == 0; sl++) { /* the other player in this NPC's talk (else the first one here) */
        daPly_c *c = g_players[sl];
        if (c != 0 && ((dActor_c *)(void *)c->m_talk_actor == a ||
#if !COOP_NOLS
                       (a->actor_id_value == TK_BUDDY && ((daRedBombhei_c *)a)->m_talk_player == c) ||
#endif
                       (a->actor_id_value == TK_KING && ((daBombking_c *)a)->m_talking_player == c)))
            q = c;
    }
    for (sl = 1; sl < 4 && q == 0; sl++)
        q = g_players[sl];
    if (q == 0)
        return 0;
    talk = coop_talk_talking(q) && (dActor_c *)(void *)q->m_talk_actor == a;
    start = talk && q->m_state_step == 0; /* in its talk, the NPC not yet (coop_talk_truth) */
    switch (a->actor_id_value) {
#if !COOP_NOLS /* (no lockstep: the Buddy and Toad are WP-T's, coop_wtalk_npc above) */
    case TK_BUDDY:
        return coop_talk_buddy((daRedBombhei_c *)a, q, start);
#endif
    case TK_KANBAN:
        if (start && ((daObjKanban_c *)a)->m_talking_player == 0)
            coop_talk_poke(&((daObjKanban_c *)a)->md_cc_ac_pos_c, q);
        return 0;
    case TK_SIGN:
        if (start && ((daObjTatefuda_c *)a)->m_state == daObjTatefuda_c::STATE_IDLE)
            coop_talk_poke(&((daObjTatefuda_c *)a)->md_cc_ac_c, q);
        return 0;
#if !COOP_NOLS
    case TK_TOAD:
        if (start && ((daKinopio_c *)a)->m_state == 0)
            coop_talk_poke(&((daKinopio_c *)a)->m_collider, q);
        return 0;
#endif
    case TK_KING: {
        daBombking_c *k = (daBombking_c *)a;
        if (start && k->m_intro_talked == 0)
            g_closest_player_cache = q; /* its nearest player: the one its owner's console found */
        if (k->m_talking_player != q)
            return 0;
        coop_talk_guard(); /* its talks hold the camera on their talker's console only */
        return 1;
    }
    }
    return 0;
}

/* ---- a box opened on the wrong player (daPly_c::show_message's body) ----
   An actor that froze a player in its talk (start_talk: st_talk step 0, or 3
   held between two boxes) opens its box on a player of its own choice: the
   key Boo of the Luigi boss level (daTrs_c) froze the player nearest when its
   intro began (m_talk_player) and speaks to the player nearest when its box
   opens (m_closest_player); with another player come nearer meanwhile, that one
   got the box, the talker stayed frozen and the Boo waited for its talk's end
   for good (issue #23; its re-talks and its defeat talk alike). Alone, both
   are the same player. Here the box goes to the frozen talker (of two, the
   lowest aid: the same choice on every console), unless the one asked is in
   that talk itself (Bowser's intro: every player frozen, his target too).
   The key Boo's Yoshi messages are empty in every bank: Mario's instead. */
static int coop_talk_slot_aid(int s) { return s == 0 ? coop_get_local_aid() : coop_puppet_to_aid(s); }
extern "C" int coop_show_message(daPly_c *p, fBase_c *a, unsigned int msg, const FxVec3 *v,
                                unsigned char d, unsigned char e) {
    if (coop_is_active() && !(coop_talk_talking(p) && p->m_talk_actor == a)) {
        daPly_c *t = 0;
        int i, ta = 99;
        for (i = 0; i < 4; i++) {
            daPly_c *q = g_players[i];
            int qa;
            if (q == 0 || q == p || !coop_talk_talking(q) || q->m_talk_actor != a ||
                (q->m_state_step != 0 && q->m_state_step != 3))
                continue;
            qa = coop_talk_slot_aid(i);
            if (qa < ta)
                t = q, ta = qa;
        }
        if (t != 0) {
            coop_log(274, t->m_player_no, ((dActor_c *)a)->actor_id_value, (int)msg); /* log 274 slot actor_id_value msg */
            p = t;
        }
    }
    if (((dActor_c *)a)->actor_id_value == PROFILE_BOSS_TERESA && (msg == 222 || msg == 226))
        msg -= 3; /* (s_key_boo_intro_messages[3], s_key_boo_talk_messages[3]: Mario's at [0]) */
    if (p->show_message2(*a, msg, v, d, e)) {
        p->m_state_work = 1;
        return 1;
    }
    return 0;
}
