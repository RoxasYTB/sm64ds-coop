/* coop_native.cpp's part: the other player's talks, the bosses, the link lost. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- the other player's talks with a scene change at the end (log 81) ----
   The rec room's cupboard (PL_CLOSET) and a rabbit's key (OBJ_MIP_KEY) read
   the answer to their message from this console's message state
   (g_msg_choice_result, g_msg_box_open). In a session the other player's box opens
   on its own console only, so here that answer is stale (0 after any
   message without a choice) and the cupboard's 0 starts the minigame menu:
   this console left the level with it. The minigame menu and the saving
   banner belong to the talker's console. Here its talk ends as with "no", at
   the frame its console reads the answer (its box count, coop_talk_waiting).
   When it went to the minigames, its console's scene change ends the
   session, as for a star (coop_star_other). The no-control message
   (st_no_control steps 0x14/0x15: a rabbit's key, a message star) opens only
   for our own player. The other player stands still here while its box is
   up on its console. Returns 1 when the actor's update is skipped. */
#include "game/actors/object/rec_room_cupboard.h"
#include "game/actors/item/rabbit_key.h"
#include "nitro/fx/fx_types.h"
extern daPly_c::MachineState st_no_control; /* st_no_control */
extern RabbitKeyState s_mip_key_carried_state;    /* the key carried (state_carried) */
/* A yes/no NPC whose answer starts something for both players (Koopa the
   Quick RACE_NOKO 188, the racing penguin 259): while it updates, the answer
   it reads (g_msg_choice_result) is the other player's, from the lockstep record,
   at the frame its talk reaches step 3 on both consoles; put back after. */
#define s_answer_set COOP_HOT.ansSet
#define s_message_set COOP_HOT.msgSet
static u8 s_answer_keep, s_answer_put;
static u8 s_message_keep, s_message_put;
#define s_logic COOP_HOT.logic /* the boss whose update runs (coop_boss_view) */
/* (a few actors a frame: out of ITCM) */
static void coop_answer_slow(void) {
    if (COOP_HOT.keySet) { /* the rabbit's view of Lakitu's talk: the save's own back */
        COOP_HOT.keySet = 0;
        g_save_block.file.event_flags = (g_save_block.file.event_flags & ~FILE_EVENT_LAKITU_TALK_DONE) | (s_sync.keyKeep & FILE_EVENT_LAKITU_TALK_DONE);
    }
    if (s_message_set) {
        s_message_set = 0;
        if (g_msg_box_open == s_message_put)
            g_msg_box_open = s_message_keep;
    }
    if (s_answer_set & 4) { /* the other's talk bit, hidden from our pause check (coop_sync_step) */
        s_answer_set &= ~4;
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
        g_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
    }
    if (s_answer_set & 2) { /* an NPC's talk with the other player: our camera, its step (coop_talk.cpp) */
        s_answer_set &= ~2;
        coop_talk_after();
    }
    if (!s_answer_set)
        return;
    s_answer_set = 0;
    if (g_msg_choice_result == s_answer_put)
        g_msg_choice_result = s_answer_keep;
}
/* (bit 1 of s_answer_set: the ITCM gate of coop_answer_restore unchanged) */
static void coop_talk_later(void) { s_answer_set |= 2; }
static void coop_other_answer(dActor_c *a) {
    daPly_c *q = 0;
    int slot;
    if (a->actor_id_value != 188 && a->actor_id_value != 259)
        return;
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) { /* (the other player talking to it) */
        q = g_players[slot];
        if (q != 0 && (dActor_c *)q->m_talk_actor == a && q->get_talk_state() == 2)
            break;
    }
    if (slot >= COOP_MAX_PLAYERS)
        return;
    s_answer_keep = g_msg_choice_result;
    s_answer_put = s_sync.ansNow[slot];
    g_msg_choice_result = s_answer_put;
    s_answer_set = 1;
    coop_log(81, s_sync.F, 2, s_answer_put);
}
/* ---- bosses (King Whomp, Big Boo and the Boos, Bowser) ----
   While one of them updates, it sees the same world on both consoles:
   - "a message box is open" (g_msg_box_open, this console's own box) becomes
     its talker's box as the lockstep has it: up from its talk's step 2 until
     its closed-box count moves (coop_talk_waiting), for either player;
   - the camera easing it waits on (camera_ease_out_toward, the local camera, behind a
     different player on each console) reports "arrived" at once.
   The Whomps' player list (filled once at their init_resources, before the
   session) is refilled every frame by aid. No session starts during a boss
   fight (its music on layer 3): the newcomer's boss would be a fresh one. */
#include "game/actors/enemy/whomp.h"
extern daPly_c::MachineState st_talk; /* st_talk */
/* (out of ITCM: coop_sync_cull asks only for its own IDs, s_sync_own) */
#pragma section ITCM begin /* (lab LAB_CACHE profile: I-cache misses per byte, fast_mod_build ITCM) */
static int coop_is_boss(int id) {
    return id == PROFILE_BATANKING || id == PROFILE_TERESA || id == PROFILE_BOSS_TERESA || id == PROFILE_T_BASKET || id == PROFILE_KOOPA;
}
#pragma section ITCM end
#if COOP_FIX_TRSPOSE
#include "game/actors/enemy/boo.h"
#include "game/actor/enemy_defeat_ids.h"
#define COOP_TRS_DYING 3       /* boo.cpp's BOO_STATE_DYING: drawn without the animation */
#define COOP_TRS_MIN_OPACITY 8 /* boo.cpp's TRS_MIN_VISIBLE_OPACITY: not drawn below */
/* A Boo's pose as its render would leave it (daTrs_c::render's gates, the
   same frame): before its update, so update_clsn_offset reads the same root
   matrix on every console, drawn here or not (COOP_FIX_TRSPOSE). Where this
   console draws it the render makes the same one again. */
static void coop_trs_pose(dActor_c *a) {
    daTrs_c *t = (daTrs_c *)a;
    if ((a->actor_id_value != PROFILE_TERESA && a->actor_id_value != PROFILE_BOSS_TERESA) || (a->m_flags & MFLAG_YOSHI_MOUTH_B) ||
        !t->m_boo_flags.visible || t->m_opacity < COOP_TRS_MIN_OPACITY ||
        (t->m_death_state != ENEMY_DEATH_INVINCIBLE_CHAR && t->m_state == COOP_TRS_DYING))
        return;
    t->m_anm_model.update_verts();
}
#endif
static void coop_boss_view(dActor_c *a) {
    int i;
    if (!coop_is_boss(a->actor_id_value))
        return;
#if COOP_FIX_TRSPOSE
    coop_trs_pose(a);
#endif
    s_logic = a;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = coop_session_player(i);
        if (p == 0 || (dActor_c *)p->m_talk_actor != a || (u32)p->m_state != (u32)&st_talk)
            continue;
        s_message_keep = g_msg_box_open;
        s_message_put = (u8)(p->m_state_step == 2 && coop_talk_waiting(p));
        g_msg_box_open = s_message_put;
        s_message_set = 1;
        return;
    }
}
static void coop_whomp_players(dActor_c *a) {
    daBtn_c *w = (daBtn_c *)a;
    int me = coop_get_local_aid() & 1, aid;
    if (!s_four) {
        w->m_players[me] = g_players[0];
        w->m_players[me ^ 1] = coop_native_running() ? g_players[1] : 0;
        return;
    }
    for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) { /* by aid: the session's players, the same list everywhere */
        int slot = coop_slot_of_aid(aid);
        w->m_players[aid] = aid == coop_get_local_aid() ? g_players[0]
                           : coop_native_running() && coop_sync_member_of(slot) != 0 ? g_players[slot] : 0;
    }
}
extern "C" char _ZN5Audio25load_and_set_music_layer3Ej[];
#define COOP_ARM_LDR_R0_PC   0xe59f0000u /* ldr r0, [pc, #n] */
#define COOP_ARM_LDR_PC_MASK 0xffff0000u
#define COOP_ARM_LDR_IMM12   0xfff
static int coop_boss_on(void) { /* its first ldr rX, [pc, #n] names s_layer3_music */
    const u32 *f = (const u32 *)(void *)_ZN5Audio25load_and_set_music_layer3Ej;
    if ((f[0] & COOP_ARM_LDR_PC_MASK) != COOP_ARM_LDR_R0_PC)
        return 0;
    return **(volatile s32 **)((const u8 *)f + 8 + (f[0] & COOP_ARM_LDR_IMM12)) >= 0;
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void coop_after_behavior(fBase_c *b, u32 vf_success) {
    (void)b; (void)vf_success; /* (fBase_c's own is empty) */
#if COOP_FIX_WATERH
    if ((void *)b == s_water_height_current)
        coop_water_height_out();
#endif
    coop_answer_restore();
    COOP_RNG_BACK();
#if COOP_PERF
    if (b == s_actors_current && b->actor_id_value < COOP_ACN) {
        u16 t = (u16)(OS_GetTickLo() - s_actors_t_0);
        s_actors_e[b->actor_id_value] += t;
        s_actors_n[b->actor_id_value]++;
        if (coop_native_running())
            coop_perf_two((const dActor_c *)(const void *)b, t); /* (log 80) */
    }
    s_perf_oth_a = 0;
    s_actors_current = 0;
#endif
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM end
#endif
/* coop_tick from the player's and the HUD's updates: under a session the
   lockstep step sends (coop_sync_step); a second send queued after it made the
   next frame's fresh input wait behind a stale copy. */
/* ---- the link lost (issue #8, log 255 3) ----
   With no other console linked, dMeter_c's coop_lobby_step holds the game
   under message 711 (host: "Partner disconnected") or 712 (guest: "Host
   disconnected") until packets flow again. It said "Restart your DS": a dead
   end when the other had quit (Save & Quit). Now A, pressed at least 1.5 s
   into the box, closes it: the host plays on alone (the link down, a plain
   adventure from here, as "practice alone"). A guest (its progress is the
   host's file) gets the error screen at once (coop_error.cpp, CONNECTION
   LOST: v1.3.4; it went back to the title on A before). */
extern "C" u8 g_msg_box_open, g_msg_closing; /* a message up; its close request */
extern "C" s16 g_current_msg_id;
extern "C" void coop_stop_x(void);
extern "C" int coop_peer_linked(void);
static u16 s_lost_n;
static u8 s_lost_a;
static void coop_link_lost(void) {
    u16 k;
    if (g_msg_box_open == 0 || (g_current_msg_id != COOP_MSG_HOST && g_current_msg_id != COOP_MSG_GUEST) ||
        coop_peer_linked()) {
        s_lost_n = 0;
        s_lost_a = 1;
        return;
    }
    if (g_current_msg_id == COOP_MSG_GUEST)
        coop_error_host_lost(); /* the host gone: the error screen (coop_error.cpp), for good */
    if (s_lost_n < 65535)
        s_lost_n++; /* (two calls a frame: the player's and the HUD's updates) */
    k = PAD_Read();
    if (!(k & PAD_BUTTON_A)) {
        s_lost_a = 0;
        return;
    }
    if (s_lost_a || s_lost_n < 180)
        return; /* (A held from before the box, or the box just up) */
    s_lost_a = 1;
    coop_log(255, 3, g_current_msg_id, 0);
    g_msg_closing = 1; /* the box closes (update_window: the actors run again) */
    coop_stop_x(); /* (the host's box: a guest left above) */
}
/* A guest that found a host of another version (coop_four.cpp
   coop_host_ver_ok: not joined) leaves its "LOADING GAME DATA..." for the
   error screen (coop_error.cpp: both versions), once that scene's load is
   done (its job mounts the 2D archive the screen's fonts come from, and
   fills the heap the scene keeps). Each console needs the same version. */
extern "C" int coop_ver_bad(void);
extern "C" u16 coop_ver_host(void);
extern "C" int async_job_is_done(void);
extern mHeap::Heap_t *g_sound_memory_heap;
extern "C" void coop_error_version(u16 host);
extern "C" void coop_ver_signal(void) {
    if (coop_ver_bad() && g_sound_memory_heap != 0 && async_job_is_done())
        coop_error_version(coop_ver_host());
}
void coop_tick_outside(void) {
    if (!coop_native_running())
        coop_tick();
    coop_link_lost();
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM begin /* hot: every actor, every frame (fast_mod_build ITCM) */
#endif
extern "C" void coop_after_render(fBase_c *b, u32 vf_success) {
    (void)b; (void)vf_success; /* (fBase_c's own is empty) */
#if COOP_PERF
    if (b == s_actors_r_current && b->actor_id_value < COOP_ACN)
        s_actors_d[b->actor_id_value] += (u16)(OS_GetTickLo() - s_actors_r_0);
    s_actors_r_current = 0;
#endif
}
#if !COOP_PERF /* (the diagnostic build's timers: no room) */
#pragma section ITCM end
#endif
static int coop_other_box_up(daPly_c *q) {
    return (u32)q->m_state == (u32)&st_no_control && (q->m_state_step != 21 || coop_talk_waiting(q));
}
static int coop_other_talk(dActor_c *a) {
    daPly_c *q = coop_other_slot(a) ? (daPly_c *)a : 0;
    int j, k;
    if (q != 0) { /* its no-control message */
        if ((u32)q->m_state != (u32)&st_no_control)
            return 0;
        if (q->m_state_step == 20) { /* open_no_control_message: on its console only */
            coop_talk_opened(q);
            q->m_state_step = 21;
        }
        if (q->m_state_step != 21 || !coop_talk_waiting(q))
            return 0; /* wait_no_control_message: on with its anim */
        q->md_cc_ac_pos_c.clear();
        q->m_attack_clsn.clear();
        q->update_player_matrices();
        return 1;
    }
    if (a->actor_id_value == 182) { /* PL_CLOSET */
        daObjCloset_c *c = (daObjCloset_c *)a;
        daPly_c *t = c->m_talking_player;
        if (!coop_other_slot(t))
            return 0;
        k = t->get_talk_state();
        if (k == 0 || k == 1)
            return 0; /* it turns to the cupboard, then its message */
        if (c->mMessageID == 2825) {
            t->has_finished_talking(); /* step 3 to 4, as its "no" there */
            DialogMessage::end_talk();      /* the music prepare_talk lowered here */
        }
        c->m_talking_player = 0;
        c->m_sound_started = 0;
        for (j = 0; j < 5; j++) { /* the rest of Behavior: the five cylinders */
            FxVec3 cp = c->m_pos;
            s16 side = (s16)(c->m_angle.y + DEG(90));
            s32 dist = ((2 - j) * 100) << 12;
            cp.x += FX_MUL(FX_SinIdx((u16)side >> 4), dist);
            cp.z += FX_MUL(FX_CosIdx((u16)side >> 4), dist);
            c->m_colliders[j].pos = cp;
            c->m_colliders[j].clear();
            c->m_colliders[j].refresh_frame();
        }
        coop_log(81, s_sync.F, 0, k);
        return 1;
    }
    if (a->actor_id_value == 229) { /* OBJ_MIP_KEY */
        daObj_Mip_Key_c *m = (daObj_Mip_Key_c *)a;
        k = m->m_talk_state;
        q = coop_other_slot(m->m_player) ? m->m_player : 0;
        if (q == 0)
            return 0;
        /* 0 and 6 fall into the answer once their jingle has started */
        if (m->m_state != &s_mip_key_carried_state || m->m_player != q || (k != 0 && k != 1 && k != 2 && k != 3 && k != 6))
            return 0;
        if (coop_other_box_up(q))
            return 1; /* above it while its box is up */
        q->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE; /* finish_conversation, without our camera */
        m->mark_for_destruction();
        coop_log(81, s_sync.F, 1, k);
        return 1;
    }
    return 0;
}
