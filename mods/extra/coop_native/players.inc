/* coop_native.cpp's part: the other player: its spawn, the update order, star exits and deaths. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The other player, spawned by the link step at frame COOP_LS_MEET on every
   console: by then each holds the other's start state (the packet with the
   other's input for that frame carries it). Players stand by aid: aid 0 where
   the host's player started, aid 1 one body to its side, both facing the
   host's way. Each console puts its own player on its aid's spot. */
static void coop_peer_counters(int slot);
static void coop_voice_sync(void);
static void coop_red_prep(void);
/* (issue #41) a cap change run to its end at once: set_new_hat_character only
   starts it (m_cap_flags 1), and update_character_change then takes ~2 s,
   the old form's model drawn and the change's flicker shown (a returning
   player's copy, hidden in the cap form it left with, played the change
   there while its owner, back as itself, had none). Each step's timer is
   zero, so every step ends in one call. */
#define COOP_CAP_CHANGE_STEPS 8
static void coop_cap_change_now(daPly_c *q) {
    int k;
    for (k = 0; k < COOP_CAP_CHANGE_STEPS && (q->m_cap_flags & 7) != 0; k++) {
        q->m_cap_timer = 0;
        q->update_character_change();
    }
    q->m_cap_palette_blend = 0;
}
static void coop_sync_spawn(CoopSyncMember *pm) {
    daPly_c *me = g_players[0], *q = g_players[pm->slot];
    FxVec3 other;
    Vector316 ang;
#if COOP_MEET_ST
    const CoopLinkStepOwn *tr;
#endif
#if COOP_PERF
    u32 pt0 = OS_GetTickLo();
#endif
    if (me == 0)
        return;
#if COOP_NOLS
    coop_g7a_spawned(pm->slot); /* (the spawn's calls on it go through: G7a) */
#endif
    /* a meeting mid-level: each where it stands */
    other.x = pm->sx; other.y = pm->sy; other.z = pm->sz;
    ang.x = ang.z = 0;
    ang.y = pm->sry;
#if COOP_MEET_ST
    {   /* where it stood after frame MEET - 1 (its truth, the newest one up to there): the
           start state is its frame 0's, and it ran on alone since (a landing, a step) */
        int f;
        tr = 0;
        for (f = COOP_LS_MEET - 1; f >= 0 && tr == 0; f--)
            if (coop_frame_from_16(pm->rxr[COOP_NS_AT(f)].f) == f)
                tr = &pm->rxr[COOP_NS_AT(f)];
        if (tr != 0) {
            other.x = tr->x; other.y = tr->y; other.z = tr->z;
            ang.y = tr->ry;
        }
    }
#endif
    if (q != 0) { /* still here from a session before (hidden since): it comes back */
        q->m_pos = other;
        q->m_prev_pos = other;
        q->m_angle.y = ang.y;
        q->m_prev_angle.y = ang.y;
        q->m_speed.x = q->m_speed.y = q->m_speed.z = 0;
        q->m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
        q->m_area_id = me->m_area_id;
        if ((q->create_param & 3) != (pm->sch & 3u)) {
            /* (issue #6a) the form its owner wears now: hidden since, it kept the
               cap form it had (its owner lost it, a death), the real character's
               animations played through that model. A fresh copy gets it at its
               Spawn (sch); here the cap change, quiet (log 257) */
            coop_log(257, s_sync.F, q->create_param & 3, pm->sch & 3);
            q->set_new_hat_character(pm->sch & 3u, 0, 1);
            coop_cap_change_now(q);
        }
    } else {   /* its body: the form it wears (sch) and the one it really is (its record) */
#if COOP_NOLS
        const CoopLinkStepIn *r = &pm->in[COOP_NS_IN_AT(pm->last)]; /* (its newest: frames are not common) */
#else
        const CoopLinkStepIn *r = &pm->in[COOP_LS_MEET & 31];
#endif
        u32 real = (r->touch & COOP_IN_HAS_PLAYER) ? (u32)((r->touch >> COOP_IN_CHAR_SHIFT) & COOP_IN_CHAR_MASK) : (u32)(pm->sch & 3);
#if COOP_NOLS
        if (coop_world_char_of(pm->aid & 3) >= 0)
            real = (u32)(coop_world_char_of(pm->aid & 3) >> 2) & 3; /* (its world block's: no input frame is common) */
#endif
        u8 keep = g_carried_yoshi_egg_params;
        /* the egg carried in is our own Yoshi's: init_resources (run inside
           Spawn) would give it to any Yoshi it creates */
        g_carried_yoshi_egg_params = 0;
        coop_cap_force(COOP_CAP_NOBODY); /* its init's cap calls (the Toad's bit at a return) are its owner's */
        g_players[pm->slot] = (daPly_c *)dActor_c::spawn(PROFILE_PLAYER, ((u32)pm->slot << 6) | ((u32)(pm->sch & 3) << 3) | real, other, &ang, -1, -1);
        coop_cap_force(0);
        g_carried_yoshi_egg_params = keep;
    }
#if COOP_PERF
    u32 pt1 = OS_GetTickLo();
#endif
#if COOP_MEET_ST
    {   /* its owner's state as its newest truth (a frame before the meeting) says: the heal
           (Coop_NsTruth) takes only those from COOP_LS_MEET on, a frame (newcomer) to four
           (4P residents, the host's relay) later; the copy ran its spawn state meanwhile and
           the objects reading players (Boos) parted (L3 4P) */
        daPly_c *c = g_players[pm->slot];
        u32 st = tr != 0 ? tr->st : 0;
        if (c != 0 && st != 0 && (u32)c->m_state != st && coop_sync_free_state(st) &&
            c->m_eating_player == 0) {
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            coop_cap_force(c);
            c->change_state(*(daPly_c::MachineState *)st);
            coop_cap_force(0);
            g_active_player_slot = slot;
        } else if (c != 0 && st != 0 && (u32)c->m_state != st) {
            /* in Bowser's intro talk (coop_talk.cpp) */
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            coop_cap_force(c);
            coop_talk_meet(c, st);
            coop_cap_force(0);
            g_active_player_slot = slot;
        }
#if COOP_DEBUG
        coop_log(233, (tr != 0 ? coop_frame_from_16(tr->f) : -1) * 10 + pm->aid, (int)(st & U16_MAX), c ? (int)((u32)c->m_state & U16_MAX) : -1);
#endif
    }
#endif
    if (pm->pre != 1) /* (x86: one kept shown keeps its eggs, its owner's LAY played on it meanwhile: coop_world/w_wpy.inc) */
        coop_eggs_give(g_players[pm->slot], pm->egg); /* its owner's egg, here as on its console */
    coop_blob_for(s_four ? pm->aid : -1);
    coop_health_spawn(pm->slot); /* its owner's health, not what an earlier session left in its slot */
    coop_peer_counters(pm->slot);
    s_coin_park[pm->aid & (COOP_MAX_PLAYERS - 1)].on = 0; /* (it stayed: its own count is back) */
    coop_blob_for(-1);
#if COOP_PERF
    u32 pt2 = OS_GetTickLo();
#endif
    coop_voice_sync(); /* its character's voice, here too */
#if COOP_PERF
    u32 pt3 = OS_GetTickLo();
#endif
    coop_red_prep();
#if COOP_PERF
    /* 202 the meeting's spawn: body, the rest, voice, red coins (tenths of % of a frame) */
    coop_log(202, coop_perf_t((u16)(pt1 - pt0)), coop_perf_t((u16)(pt2 - pt1)) * 1000 + coop_perf_t((u16)(OS_GetTickLo() - pt3)) % 1000,
             coop_perf_t((u16)(pt3 - pt2)));
#endif
    coop_log(26, s_sync.F, other.x >> 12, other.z >> 12);
}

/* A player that joins (or comes back): the meeting spawns its body, or
   brings back the one parked here, and its own state reaches it a frame to
   four later (the newcomer's truth, the 4P relay: coop_sync_spawn's heal).
   Until then its body showed whatever it held (the parked body's last pose,
   a fresh body's Mario model before its first update): an instant "Mario"
   where a red Yoshi arrives. Neither it nor its shadow drawn before
   COOP_PEER_SHOWN (daPly_c::render's coop_cannon_peer_gate, coop_shadow_render_all).
   (x86) Save one shown in the session we start over from (a newcomer came, 3 and 4 players: pre 1): kept as
   it was till its truth is here again (coop_puppet_behavior), drawn all along. Pre 2: not shown then (parked,
   not here yet), a newcomer's way. Slot 0 (ours, never a member's): whether any is held back. */
#define COOP_PEER_SHOWN (COOP_LS_MEET + 6)
extern "C" int coop_peer_settling(int slot) {
    const CoopSyncMember *pm;
    if (!coop_native_running() || s_sync.F >= COOP_PEER_SHOWN)
        return 0;
    pm = coop_sync_member_of(slot);
    return pm == 0 || pm->pre != 1;
}
static int coop_peer_shadow(const dExtShadowModel_c *m) { /* another player's drop shadow, its body held back */
    int s;
    for (s = 1; s < COOP_MAX_PLAYERS; s++)
        if (g_players[s] != 0 && m == &g_players[s]->m_shadow_model)
            return coop_peer_settling(s);
    return 0;
}
/* The update order by aid too: on the guest its own player (created first
   by the level) moves behind the other one in the execute list, once that
   one is alive. Collisions between the two resolve the same way everywhere. */
struct PriorityList { struct List { void insert_by_priority(void *); }; };
extern "C" int linked_list_remove(void *list, void *node);
void coop_native_order(daPly_c *local) {
    daPly_c *o = g_players[1];
    if (s_four) { /* every player of the session to the list's end, by aid, once all are alive */
        int k, aid;
        if (s_sync.ordered == s_sync.epoch || s_sync.F <= COOP_LS_MEET)
            return;
        for (k = 0; k < s_sync.nm; k++) {
            daPly_c *q = g_players[s_sync.m[k].slot];
            if (q == 0 || q->alive_state != 1)
                return;
        }
        s_sync.ordered = s_sync.epoch;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = 0;
            if (aid == coop_get_local_aid())
                q = local;
            else
                for (k = 0; k < s_sync.nm; k++)
                    if (s_sync.m[k].aid == aid)
                        q = g_players[s_sync.m[k].slot];
            if (q == 0)
                continue;
            linked_list_remove(&FManagerC::m_execute_manage, &q->manager.behavior_node);
            ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&q->manager.behavior_node);
        }
        coop_log(24, s_sync.F, s_sync.nm, 1);
        return;
    }
    if (coop_get_local_aid() == 0 || o == 0 || o->alive_state != 1 || s_sync.ordered == s_sync.epoch)
        return;
    s_sync.ordered = s_sync.epoch;
    linked_list_remove(&FManagerC::m_execute_manage, &local->manager.behavior_node);
    ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&local->manager.behavior_node);
    coop_log(24, s_sync.F, 0, 0);
}

/* Every link step, any mode: a scene is about to be created (the old one is
   gone and the next is queued, dScene_c::spawn_if_necessary runs next frame).
   Seed the random states there, so whatever the new scene's objects draw at
   their creation is the same on every console. */
extern "C" u16 g_next_scene_id;
extern "C" u8 g_scene_alive;
static void coop_cap_enemy_hook(void);
extern "C" void coop_save_frame(void); /* coop_save.cpp: the backup writer */
extern "C" void coop_lobby_drop_old(void); /* coop_anim.cpp: the lobby's files */
extern "C" void coop_sync_pre_scene(void) {
    coop_save_frame(); /* (its hooks before coop_prof's) */
    if (g_scene_alive == 0)
        coop_lobby_drop_old(); /* (the old scene gone: the lobby's files with it) */
    MI_CpuClear8(s_kill_a, sizeof(s_kill_a)); /* (the scene's actors go) */
    if (coop_is_active())
        coop_cap_enemy_hook(); /* (before the stage's enemies are made) */
    if (!coop_native() || g_next_scene_id == 391 || g_scene_alive != 0)
        return;
    coop_sync_end(3); /* this console leaves the level */
    s_no_room_level = COOP_NO_LEVEL; /* (a new level: its room is asked again) */
    coop_log(30, g_next_scene_id, (int)(g_actor_rng & U16_MAX), 0);
    g_actor_rng = COOP_ACTOR_SEED;
    g_minigame_rng = COOP_MINIGAME_RNG_SEED;
}

/* dActor_c::before_behavior's culling under native sync. The game logic reads
   m_flags 0x08 (off screen), 0x10 (far) and 0x20 (area hidden); from the local
   camera they would differ between consoles, so for the logic they come from
   the distance to the nearest player, and nothing is skipped for being out
   of view (as in VS). The camera's own result is kept in the spare byte at
   0x0c5 for the drawing. Returns 0 when native sync is off (the normal
   culling runs), 1 to go on, 2 to skip the update. */
#include "engine/collision/view_culling.h"
extern "C++" u8 is_area_showing(int areaId);
extern "C++" Mat4x3 g_view_mtx;
extern "C++" dClipper g_clipper;
extern "C++" u8 g_in_cannon_view;
extern "C" void MTX_MultVec43(const FxVec3 *v, const Mat4x3 *m, FxVec3 *out);
#include "engine/math/calc.h"
static inline u8 &CamBits(dActor_c *a) { return ((u8 *)a)[197]; }
static void coop_cap_fix(dActor_c *a);
/* A Power Star the other player takes in a session (daStar_c::collect, the
   touching player). Its console runs the star-get and leaves the level. Here
   the star is gone (Collect has counted it in this save) and the world goes
   on: what Collect started on this console (the cutscene freeze, event bits
   0x1e/0x1d) is undone, as finish_collection would, and the star dies before
   its next update (no fanfare). The other player still dances here, in step
   with its console; its exit_level at the end is skipped (coop_star_exit_level)
   and the session ends when its console's scene changes. Only the dances that
   leave the level (talk kinds 0 and 3); silver (2) and message (1) stars stay
   in lockstep as before. */
#include "game/actors/item/power_star.h"
#include "game/stage/stage_events.h"
extern s8 g_return_sublevel;
extern u8 g_return_entrance_id;
extern unsigned int g_next_actor_update_mask, g_actor_update_mask;
void exit_level(void);
#define s_sync_current COOP_HOT.nsCur /* the actor whose update runs (coop_sync_cull) */
static u16 s_star_ep;   /* epoch + 1 of the session whose other player took a star */
static s8 s_star_ret;   /* g_return_sublevel / g_return_entrance_id at that moment */
static u8 s_star_ret_e;
#define s_star_puppet COOP_HOT.starPup /* unique_id of the star whose update runs now as a picture (coop_cine_in's,
                                          from its mark: coop_star_puppet) */
/* (WP-S 29/12, x134: at 3 or 4 players, two players' takes under 1 s apart, the 2nd one's dance here with nothing
   in its hands, no number, its count 2.5 s late from its blob) each other player's star in its hands here, one
   each, by its slot (one in all before): its unique_id and its state, one block (one base for their loads). The star
   carries COOP_CINE_PUP | its slot << 4 in its COOP_ACTOR_CINE byte: coop_cine_in, first in its update (coop_sync_cull),
   routes it there */
static struct CoopStarPup {
    u32 id;
    u16 t;
    u8 k, on;
} s_star_pup[COOP_MAX_PLAYERS];
static u8 s_star_pup_cut; /* (WP-S 29/12, x115) its end now, its taker's next take come (coop_wps_star_other) */
#define COOP_CINE_PUP 0x40 /* (x134) COOP_ACTOR_CINE's bits 4-6 (free: cine.inc's are 0-3 and 7): 0x40 | its slot << 4 */
/* star s a picture in slot i's player's hands from now (its update coop_star_puppet's, from its next one) */
static void coop_star_pup_put(daStar_c *s, int i, u8 k) {
    struct CoopStarPup *p = &s_star_pup[i];
    p->id = s->unique_id;
    p->t = 0;
    p->k = k;
    p->on = 0;
    COOP_ACTOR_CINE(s) |= (u8)(COOP_CINE_PUP | i << 4); /* (a star put once: its bits 4-6 0 till then) */
}
/* A star taken over there while its "a star appears" (or flies to its
   marker) camera runs here (daStar_c::step_camera_cutscene: the camera held
   for the script, on the star) dies before its sequence ends: the camera
   stayed held there, looking at the star's spot, until the player left the
   level (issue #44). Its end, as STAR_CAM_SEQ_RESTORE then _END do: the view
   from before the sequence back (once the sequence has saved it), the hold
   off a frame later (coop_sync_step, the next frame's start: let go the
   same frame, the camera drifted back to its player from the star's spot). */
#include "game/camera/camera.h"
extern dCamera_c *g_camera;
#define COOP_STAR_CAM_FLY_START 0
#define COOP_STAR_CAM_APPEAR_START 0x64
#define COOP_STAR_CAM_END 0x1f5
#define COOP_STAR_CAM_NONE 0xffff
static u8 s_star_cam_release; /* the hold to let go at the star's next update */
static void coop_star_camera_end(daStar_c *s) {
    u16 q = s->m_cam_seq;
    if (q == COOP_STAR_CAM_NONE)
        return;
    s->m_cam_seq = COOP_STAR_CAM_NONE;
    if (q == COOP_STAR_CAM_FLY_START || q == COOP_STAR_CAM_APPEAR_START || g_camera == 0 || COOP_CINE_QUIET(s))
        return; /* not started: nothing held yet (another player's: never held here, coop_native/cine.inc) */
    coop_log(310, s_sync.F, s->mStarID, q);
    if (q < COOP_STAR_CAM_END) {
        g_camera->set_look_at(s->m_cam_look_at);
        g_camera->set_pos(s->m_cam_pos);
        s_star_cam_release = 1;
        return;
    }
    g_camera->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
}
static void coop_star_camera_release(void) {
    if (s_star_cam_release == 0)
        return;
    s_star_cam_release = 0;
    if (g_camera != 0)
        g_camera->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
}
/* the world's hold for star s let go (another player's star), unless we
   are in a cutscene of our own (its m_flags' copy of the bit too) */
#pragma dont_inline on
static void coop_star_free(daStar_c *s) {
    daPly_c *me = g_players[0];
    s->m_flags &= ~(u32)ACTOR_UPDATE_MASK_STAR_CUTSCENE;
    if (me == 0 || (me->m_flags & (u32)ACTOR_UPDATE_MASK_STAR_CUTSCENE) == 0) {
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        g_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        Event::clear_bit(30);
        Event::clear_bit(EVENT_COLLECTING_STAR);
        coop_star_camera_end(s);
    }
}
#pragma dont_inline reset
static int coop_star_other(daStar_c *s) {
    u8 k;
    if (s->m_state != daStar_c::STATE_COLLECT_BEGIN || !coop_other_slot(s->m_player))
        return 0;
    k = s->pick_talk_state(); /* the kind Collect gave the collector */
    if (k != 0 && k != 3)
        return 0;
    s_star_ep = (u16)(s_sync.epoch + 1);
    s_star_ret = g_return_sublevel;
    s_star_ret_e = g_return_entrance_id;
    s->m_bits.visible = 0;
    s->untrack_star(s->m_marker_slot);
    s->track_in_death_table(); /* gone for good; until the dance ends, a picture on it */
    coop_star_pup_put(s, s->m_player->m_player_no, k);
    coop_star_free(s);
    coop_log(51, s_sync.F, s->mStarID, k);
    return 1;
}
/* A player parked here (its console left the session: switched off, out
   of range, gone to another level; coop_puppet_behavior) in the middle of
   a star dance: its code no longer runs here, so what the dance holds in our
   world was never let go. A star that leaves it in the level (talk kind 1,
   2: not coop_star_other's) freezes the world for the dance
   (ACTOR_UPDATE_MASK_STAR_CUTSCENE) until the star's finish_collection,
   which waits for that player; its message holds the world too
   (ACTOR_UPDATE_MASK_TALK). The host left alone after a guest went mid
   dance stood frozen for good. Its star goes (taken: as on its console),
   the holds go, ours stay (our own dance or talk). Log 314. */
static void coop_parked_release(daPly_c *p) {
    daPly_c *me = g_players[0];
    dActor_c *a = 0;
    while ((a = dActor_c::find_with_actor_id(PROFILE_STAR, a)) != 0) {
        daStar_c *s = (daStar_c *)a;
        if (s->m_player != p || !(s->m_flags & (u32)ACTOR_UPDATE_MASK_STAR_CUTSCENE))
            continue; /* (not in its hands) */
        coop_log(314, p->m_player_no, s->mStarID, s->m_state);
        s->stop_collect_sound_obj();
        s->untrack_star(s->m_marker_slot);
        s->kill_and_track_in_death_table();
        coop_star_free(s);
    }
    p->m_flags &= ~(u32)ACTOR_UPDATE_MASK_STAR_CUTSCENE;
    if ((p->m_flags & ACTOR_UPDATE_MASK_TALK) && (me == 0 || !(me->m_flags & ACTOR_UPDATE_MASK_TALK))) {
        coop_log(314, p->m_player_no, -1, 0);
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
        g_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
    }
    p->m_flags &= ~(u32)ACTOR_UPDATE_MASK_TALK;
}
/* daPly_c::update_star_exit's exit_level (end of a star dance, kinds 0/3):
   from the other player after coop_star_other in this session, it does not
   take this console out (the dance's return level, written just before, is
   put back). */
void coop_star_exit_level(void) {
    if (coop_native_running() && coop_other_slot(s_sync_current) && s_star_ep == (u16)(s_sync.epoch + 1)) {
        s_star_ep = 0;
        g_return_sublevel = s_star_ret;
        g_return_entrance_id = s_star_ret_e;
        coop_log(52, s_sync.F, 0, 0);
        return;
    }
    exit_level();
}
/* Issue #39. A star that leaves us in the level (talk kind 1: Bowser's
   courses, PLAYER_NOCTRL_STAR_STAY): its dance's camera script runs on the
   collector's console only (dCamera_c::start_dance_cutscene: the local
   player), and CutsceneScript::run freezes that console's world with it
   (ACTOR_UPDATE_MASK_KUPPA_SCRIPT). The other consoles go on, a star switch's
   clock with them: the switch, its star and the rest of the level part ways.
   Under a session the dance keeps its camera but not the freeze, as on the
   other consoles (each frame's start, before the stage runs). */
static void coop_star_dance_free(s32 F) {
    daPly_c *me = g_players[0];
    if (g_running_kuppa_script == 0 || (g_next_actor_update_mask & ACTOR_UPDATE_MASK_KUPPA_SCRIPT) == 0 || me == 0 ||
        (u32)me->m_state != (u32)&st_no_control || me->m_no_ctrl_kind != PLAYER_NOCTRL_STAR_STAY)
        return;
    g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_KUPPA_SCRIPT;
    g_actor_update_mask &= ~ACTOR_UPDATE_MASK_KUPPA_SCRIPT;
    coop_log(296, F, 0, 0);
}
/* A star switch whose star is gone (taken: daObjSwitch_c::behavior sets
   its target to 0, then runs no state again) keeps drawing its height from
   m_timer over 3 frames (scale_over_time, no clamp) with the clock where it
   stopped: hundreds of frames on a console that ran on, a pillar to the sky
   (issue #39, #42); a switch still ticking then keeps the music ducked.
   Retail never sees it (the star's console leaves, or its world froze for
   the dance). Here it rests as a switch at rest: up (clock 3), idle, the
   music back up; the same on every console once its star is gone there. */
#include "game/actors/object/star_switch.h"
#include "audio/sound_player.h"
static void coop_star_switch_pre(dActor_c *a) {
    daObjSwitch_c *w = (daObjSwitch_c *)a;
    if (w->m_target_actor_id != 0)
        return;
    if (w->m_timer != 3 || w->m_state != 0) {
        coop_log(297, s_sync.F, w->m_state, w->m_timer);
        w->m_timer = 3;
        w->m_state = 0; /* SWITCH_STATE_IDLE */
        if (w->m_music_volume != SOUND_VOLUME_MAX) {
            w->m_music_volume = SOUND_VOLUME_MAX;
            w->m_music_fade_done = 0;
        }
    }
    if (w->m_music_fade_done == 0)
        w->m_music_fade_done = (u8)Audio::change_music_volume(SOUND_VOLUME_MAX, 0x64cc); /* (its restore, OBJ_SWITCH_MUSIC_RESTORE_RATE) */
}
/* A silver star being taken ends at its collector's 5th talk frame
   (daStar_c::state_collect_talk: the count up by one, finish_collection),
   except when that player's count is already 5 there, a count only a
   silver star counted twice reaches (the 1st frame takes a 4 to 5). Then
   it never ended: the world stayed frozen for its cutscene, the star and
   its collector alone running (the enemies and objects stood still and no
   longer touched the player: Discord report, the 5th silver star), and no
   other star could be taken (event bit 30). Here it ends a frame later, the
   count as it is (each frame's start, the same on every console). */
#define COOP_SILVER_LAST_TALK_FRAME 5 /* (power_star.cpp STAR_VS_NORMAL_STAR_FRAME) */
static void coop_silver_end(s32 F) {
    dActor_c *a;
    if ((g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAR_CUTSCENE) == 0)
        return;
    for (a = dActor_c::next_after(0); a != 0; a = dActor_c::next_after(a)) {
        daStar_c *s = (daStar_c *)a;
        if (a->actor_id_value != PROFILE_SILVER_STAR || s->m_state != daStar_c::STATE_COLLECT_TALK ||
            s->m_seq_timer < COOP_SILVER_LAST_TALK_FRAME || a->should_be_killed)
            continue;
        coop_log(320, F, s->m_player != 0 ? s->m_player->m_player_no : -1, s->m_seq_timer);
        s->finish_collection();
    }
}
/* The other player's star that leaves us in the level (talk kind 1, and
   the stars given with a save prompt): once its message is over it waits
   in STATE_SAVE_MESSAGE for an answer, a "Saving" box and the star count,
   all its collector's console's own boxes: here nothing comes, the star
   never went (with its event bit 30 kept: no other star could be taken
   here) and the switch it came from still pointed at it. Here it ends at
   once, without the boxes (its SAVE_STEP_FINISH); its console saves and
   shows its count as retail does. */
static void coop_star_save_other(daStar_c *s) {
    if (s->m_state != daStar_c::STATE_SAVE_MESSAGE || !coop_other_slot(s->m_player) || s->m_talk_step == 6)
        return;
    coop_log(298, s_sync.F, s->mStarID, s->m_talk_step);
    s->m_talk_step = 6; /* SAVE_STEP_FINISH */
}
#if COOP_NOLS
#pragma push
#pragma thumb on /* (WP-S: cold, half the bytes; Thumb anyway since 9a19a7e, and kept so with COOP_XARM=1) */
/* No lockstep (WP-S, coop_world/w_star.inc): star s taken by puppet q's
   console (its event). It goes here as coop_star_other has it for a star our
   run of q took: gone for good, its hold on our world let go, and q's dance
   shows it in its hands (coop_star_puppet: while q's truth has no control).
   (WP-S 29/12, x115: BOT-S1's LLL 7 2J on l67, Mario's silver stars 1 at
   Luigi's for 2.5 s after his 5th) a silver one in q's own hands still: its
   end here now, its number and its count (its dance over there: a new take),
   and this one in them. A power star in them (its take's event again: its
   copy, coop_wps_ev): this one goes, as before. (x134) Another player's star
   in its hands stops none: one each */
static int coop_star_puppet(daStar_c *s); /* (doors.inc) */
extern "C" void coop_wps_star_other(daStar_c *s, daPly_c *q, u8 k) {
    struct CoopStarPup *p = &s_star_pup[q->m_player_no & (COOP_MAX_PLAYERS - 1)];
    dActor_c *was = p->id != 0 ? dActor_c::find_with_id(p->id) : 0;
    s->m_player = q;
    s->m_bits.visible = 0;
    s->untrack_star(s->m_marker_slot);
    s->track_in_death_table();
    s->md_cc_c.flags |= DCC_DISABLED;
    s->md_cc_c.clear();
    coop_star_free(s);
    if (was != 0 && was != s && !was->should_be_killed) {
        if (was->actor_id_value != PROFILE_SILVER_STAR) {
            s->mark_for_destruction(); /* (one star in a puppet's hands at a time) */
            return;
        }
        p->on = s_star_pup_cut = 1;
        coop_star_puppet((daStar_c *)was); /* (its end) */
        s_star_pup_cut = 0;
    }
    coop_star_pup_put(s, q->m_player_no, k);
    coop_log(51, s_sync.F, s->mStarID, k | 0x10);
}
/* its owner's player in no control now (its newest truth): 1 its dance, 2 its landing first
   (PLAYER_NOCTRL_STEP_LAND, start_no_control_facing_camera: a frame on the ground, a fall's in the air; there
   the dance and its sparkles wait for the ground. Begun here at the take, they began and ended a fall early:
   BOT-S4's TTM 4, 2P, the taker's landing 0.8 s after its take came here) */
extern "C" u32 coop_held_truth(int slot, FxVec3 *pos, u8 *step); /* (doors.inc) */
static int coop_wps_truth_noctrl(const daPly_c *q) {
    FxVec3 at;
    u8 step;
    if (q == 0 || coop_held_truth(q->m_player_no, &at, &step) != (u32)&st_no_control)
        return 0;
    return step == PLAYER_NOCTRL_STEP_LAND ? 2 : 1; /* (255: its step not sent) */
}
#pragma pop
#endif
/* daPly_c's death states call kill_player / hit_death_plane, which take this
   console out of the level whoever is dying. The other player's death in a
   session is its owner's: its console restarts and the session ends, and
   its copy here waits for that. Once the session stopped in the level
   (practice alone, a lost link) its copy stays until the next level: its
   death is still not ours (a life lost, the level left). Nor, in the ending
   (issue #63), is a cutscene's own player's (coop_script_player). Each
   credits scene poses Mario, and find_script_player gives ours for him only
   when ours is Mario (retail's taker of the last star always is: the endless
   stairs let no one else through). With any other taker the script spawns
   its own Mario, out of g_players: in Rainbow Ride's scene he falls (out of
   the camera, below the ship), and his death took this console out of its
   credits, a life lost. Ours, any other, stands at each credits level's
   entrance, its health full there (coop_puppet_behavior): its death is ours. */
extern "C" void kill_player(void);
void hit_death_plane(int arg);
extern "C" u8 g_coop_stopped; /* (title.inc) */
static int coop_death_stays(void) {
    if (g_game_mode == GAME_MODE_CASTLE_FALL && coop_script_player((const daPly_c *)s_sync_current))
        return 1;
    return (coop_native_running() || g_coop_stopped) && coop_other_slot(s_sync_current);
}
void coop_kill_player(void) {
    if (coop_death_stays()) {
        coop_log(72, s_sync.F, 0, 0);
        return;
    }
    kill_player();
}
void coop_hit_death_plane(int arg) {
    if (coop_death_stays()) {
        coop_log(72, s_sync.F, 1, arg);
        return;
    }
    hit_death_plane(arg);
}

static int coop_door_step(dActor_c *a);
extern "C" int coop_gate_step(dActor_c *a); /* (coop_door.cpp) */
static int coop_other_talk(dActor_c *a);
static void coop_cap_gate(dActor_c *a);
static void coop_flower_gate(dActor_c *a);
static int coop_star_puppet(daStar_c *s);
/* The other player, and what its door unlock puts on it (the star, kind 8;
   the key): drawn in any room. (Out of ITCM: coop_sync_cull asks only for
   those actor IDs, s_sync_own.) */
static int coop_with_other(dActor_c *a) {
    int s;
    if (coop_other_slot(a))
        return 1;
    if (!((a->actor_id_value == PROFILE_STAR && ((daStar_c *)a)->m_kind == daStar_c::KIND_OPEN_ANIM) || a->actor_id_value == PROFILE_OBJ_KEY))
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = coop_session_player(s);
        if (q != 0 && vec3_dist(&a->m_pos, &q->m_pos) < (400 << 12))
            return 1;
    }
    return 0;
}
static void coop_other_answer(dActor_c *a);
static void coop_talk_later(void);
extern "C" int coop_talk_npc(dActor_c *a);  /* (coop_talk.cpp) */
extern "C" void coop_talk_after(void);
static void coop_boss_view(dActor_c *a);
static int coop_is_boss(int id);
