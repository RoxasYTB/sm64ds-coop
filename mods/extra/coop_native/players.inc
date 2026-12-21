/* coop_native.cpp's part: the other player: its spawn, the update order, star exits and deaths. Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* The other player, spawned by the link step at frame COOP_LS_MEET on every
   console: by then each holds the other's start state (the packet with the
   other's input for that frame carries it). Players stand by aid: aid 0 where
   the host's player started, aid 1 one body to its side, both facing the
   host's way. Each console puts its own player on its aid's spot. */
static void Coop_PeerCounters(int slot);
static void Coop_VoiceSync(void);
static void Coop_RedPrep(void);
static void Coop_NsSpawn(CoopNsMem *pm) {
    daPly_c *me = g_players[0], *q = g_players[pm->slot];
    FxVec3 other;
    Vector316 ang;
#if COOP_MEET_ST
    const CoopLsOwn *tr;
#endif
#if COOP_PERF
    u32 pt0 = OS_GetTickLo();
#endif
    if (me == 0)
        return;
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
            if (Coop_Uf(pm->rxr[f & 15].f) == f)
                tr = &pm->rxr[f & 15];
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
            Coop_Log(257, sNs.F, q->create_param & 3, pm->sch & 3);
            q->set_new_hat_character(pm->sch & 3u, 0, 1);
        }
    } else {   /* its body: the form it wears (sch) and the one it really is (its record) */
        const CoopLsIn *r = &pm->in[COOP_LS_MEET & 31];
        u32 real = (r->touch & 0x20) ? (u32)((r->touch >> 3) & 3) : (u32)(pm->sch & 3);
        u8 keep = g_carried_yoshi_egg_params;
        /* the egg carried in is our own Yoshi's: init_resources (run inside
           Spawn) would give it to any Yoshi it creates */
        g_carried_yoshi_egg_params = 0;
        g_players[pm->slot] = (daPly_c *)dActor_c::spawn(PROFILE_PLAYER, ((u32)pm->slot << 6) | ((u32)(pm->sch & 3) << 3) | real, other, &ang, -1, -1);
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
        if (c != 0 && st != 0 && (u32)c->m_state != st && Coop_NsFreeState(st) &&
            c->m_eating_player == 0) {
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            c->change_state(*(daPly_c::MachineState *)st);
            g_active_player_slot = slot;
        } else if (c != 0 && st != 0 && (u32)c->m_state != st) {
            /* in Bowser's intro talk (coop_talk.cpp) */
            u8 slot = g_active_player_slot;
            g_active_player_slot = c->m_player_no;
            Coop_TkMeet(c, st);
            g_active_player_slot = slot;
        }
#if COOP_DEBUG
        Coop_Log(233, (tr != 0 ? Coop_Uf(tr->f) : -1) * 10 + pm->aid, (int)(st & U16_MAX), c ? (int)((u32)c->m_state & U16_MAX) : -1);
#endif
    }
#endif
    Coop_EggsGive(g_players[pm->slot], pm->egg); /* its owner's egg, here as on its console */
    Coop_BlFor(sFour ? pm->aid : -1);
    Coop_HpSpawn(pm->slot); /* its owner's health, not what an earlier session left in its slot */
    Coop_PeerCounters(pm->slot);
    Coop_BlFor(-1);
#if COOP_PERF
    u32 pt2 = OS_GetTickLo();
#endif
    Coop_VoiceSync(); /* its character's voice, here too */
#if COOP_PERF
    u32 pt3 = OS_GetTickLo();
#endif
    Coop_RedPrep();
#if COOP_PERF
    /* 202 the meeting's spawn: body, the rest, voice, red coins (tenths of % of a frame) */
    Coop_Log(202, Coop_PfT((u16)(pt1 - pt0)), Coop_PfT((u16)(pt2 - pt1)) * 1000 + Coop_PfT((u16)(OS_GetTickLo() - pt3)) % 1000,
             Coop_PfT((u16)(pt3 - pt2)));
#endif
    Coop_Log(26, sNs.F, other.x >> 12, other.z >> 12);
}

/* The update order by aid too: on the guest its own player (created first
   by the level) moves behind the other one in the execute list, once that
   one is alive. Collisions between the two resolve the same way everywhere. */
struct PriorityList { struct List { void insert_by_priority(void *); }; };
extern "C" int linked_list_remove(void *list, void *node);
void Coop_NativeOrder(daPly_c *local) {
    daPly_c *o = g_players[1];
    if (sFour) { /* every player of the session to the list's end, by aid, once all are alive */
        int k, aid;
        if (sNs.ordered == sNs.epoch || sNs.F <= COOP_LS_MEET)
            return;
        for (k = 0; k < sNs.nm; k++) {
            daPly_c *q = g_players[sNs.m[k].slot];
            if (q == 0 || q->alive_state != 1)
                return;
        }
        sNs.ordered = sNs.epoch;
        for (aid = 0; aid < COOP_MAX_PLAYERS; aid++) {
            daPly_c *q = 0;
            if (aid == Coop_GetLocalAid())
                q = local;
            else
                for (k = 0; k < sNs.nm; k++)
                    if (sNs.m[k].aid == aid)
                        q = g_players[sNs.m[k].slot];
            if (q == 0)
                continue;
            linked_list_remove(&FManagerC::m_execute_manage, &q->manager.behavior_node);
            ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&q->manager.behavior_node);
        }
        Coop_Log(24, sNs.F, sNs.nm, 1);
        return;
    }
    if (Coop_GetLocalAid() == 0 || o == 0 || o->alive_state != 1 || sNs.ordered == sNs.epoch)
        return;
    sNs.ordered = sNs.epoch;
    linked_list_remove(&FManagerC::m_execute_manage, &local->manager.behavior_node);
    ((PriorityList::List *)&FManagerC::m_execute_manage)->insert_by_priority(&local->manager.behavior_node);
    Coop_Log(24, sNs.F, 0, 0);
}

/* Every link step, any mode: a scene is about to be created (the old one is
   gone and the next is queued, dScene_c::spawn_if_necessary runs next frame).
   Seed the random states there, so whatever the new scene's objects draw at
   their creation is the same on every console. */
extern "C" u16 g_next_scene_id;
extern "C" u8 g_scene_alive;
static void Coop_CapEnemyHook(void);
extern "C" void Coop_SaveFrame(void); /* coop_save.cpp: the backup writer */
extern "C" void Coop_NsPreScene(void) {
    Coop_SaveFrame(); /* (its hooks before coop_prof's) */
    MI_CpuClear8(sKillA, sizeof(sKillA)); /* (the scene's actors go) */
    if (Coop_IsActive())
        Coop_CapEnemyHook(); /* (before the stage's enemies are made) */
    if (!Coop_Native() || g_next_scene_id == 391 || g_scene_alive != 0)
        return;
    Coop_NsEnd(3); /* this console leaves the level */
    sNoRoomLv = COOP_NO_LEVEL; /* (a new level: its room is asked again) */
    Coop_Log(30, g_next_scene_id, (int)(g_actor_rng & U16_MAX), 0);
    g_actor_rng = COOP_ACTOR_SEED;
    g_minigame_rng = 0x0badcafe;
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
static void Coop_CapFix(dActor_c *a);
/* A Power Star the other player takes in a session (daStar_c::collect, the
   touching player). Its console runs the star-get and leaves the level. Here
   the star is gone (Collect has counted it in this save) and the world goes
   on: what Collect started on this console (the cutscene freeze, event bits
   0x1e/0x1d) is undone, as finish_collection would, and the star dies before
   its next update (no fanfare). The other player still dances here, in step
   with its console; its exit_level at the end is skipped (Coop_StarExitLevel)
   and the session ends when its console's scene changes. Only the dances that
   leave the level (talk kinds 0 and 3); silver (2) and message (1) stars stay
   in lockstep as before. */
#include "game/actors/item/power_star.h"
#include "game/stage/stage_events.h"
extern s8 g_return_sublevel;
extern u8 g_return_entrance_id;
extern unsigned int g_next_actor_update_mask, g_actor_update_mask;
void exit_level(void);
#define sNsCur COOP_HOT.nsCur /* the actor whose update runs (Coop_NsCull) */
static u16 sStarEp;   /* epoch + 1 of the session whose other player took a star */
static s8 sStarRet;   /* g_return_sublevel / g_return_entrance_id at that moment */
static u8 sStarRetE;
#define sStarPup COOP_HOT.starPup /* unique_id of that star, held up here as a picture (Coop_StarPup) */
static u8 sStarPupK, sStarPupOn;
static u16 sStarPupT;
static int Coop_StarOther(daStar_c *s) {
    daPly_c *me = g_players[0];
    u8 k;
    if (s->m_state != daStar_c::STATE_COLLECT_BEGIN || !Coop_OtherSlot(s->m_player))
        return 0;
    k = s->pick_talk_state(); /* the kind Collect gave the collector */
    if (k != 0 && k != 3)
        return 0;
    sStarEp = (u16)(sNs.epoch + 1);
    sStarRet = g_return_sublevel;
    sStarRetE = g_return_entrance_id;
    s->m_bits.visible = 0;
    s->untrack_star(s->m_marker_slot);
    s->track_in_death_table(); /* gone for good; until the dance ends, a picture on it */
    sStarPup = s->unique_id;
    sStarPupK = k;
    sStarPupOn = 0;
    sStarPupT = 0;
    s->m_flags &= ~0x4000000u;
    if (me == 0 || (me->m_flags & 0x4000000u) == 0) { /* not in a cutscene of its own */
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        g_actor_update_mask &= ~ACTOR_UPDATE_MASK_STAR_CUTSCENE;
        Event::clear_bit(30);
        Event::clear_bit(EVENT_COLLECTING_STAR);
    }
    Coop_Log(51, sNs.F, s->mStarID, k);
    return 1;
}
/* daPly_c::update_star_exit's exit_level (end of a star dance, kinds 0/3):
   from the other player after Coop_StarOther in this session, it does not
   take this console out (the dance's return level, written just before, is
   put back). */
void Coop_StarExitLevel(void) {
    if (Coop_NativeRunning() && Coop_OtherSlot(sNsCur) && sStarEp == (u16)(sNs.epoch + 1)) {
        sStarEp = 0;
        g_return_sublevel = sStarRet;
        g_return_entrance_id = sStarRetE;
        Coop_Log(52, sNs.F, 0, 0);
        return;
    }
    exit_level();
}
/* daPly_c's death states call kill_player / hit_death_plane, which take this
   console out of the level whoever is dying. The other player's death in a
   session is its owner's: its console restarts and the session ends, and
   its copy here waits for that. */
extern "C" void kill_player(void);
void hit_death_plane(int arg);
static int Coop_OtherDying(void) {
    return Coop_NativeRunning() && Coop_OtherSlot(sNsCur);
}
void Coop_KillPlayer(void) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 0, 0);
        return;
    }
    kill_player();
}
void Coop_HitDeathPlane(int arg) {
    if (Coop_OtherDying()) {
        Coop_Log(72, sNs.F, 1, arg);
        return;
    }
    hit_death_plane(arg);
}

static int Coop_DoorStep(dActor_c *a);
extern "C" int Coop_GateStep(dActor_c *a); /* (coop_door.cpp) */
static int Coop_OtherTalk(dActor_c *a);
static void Coop_CapGate(dActor_c *a);
#if COOP_FIX_FLOWER
static void Coop_FlowerGate(dActor_c *a);
#endif
static int Coop_StarPup(daStar_c *s);
/* The other player, and what its door unlock puts on it (the star, kind 8;
   the key): drawn in any room. (Out of ITCM: Coop_NsCull asks only for
   those actor IDs, sNsOwn.) */
static int Coop_WithOther(dActor_c *a) {
    int s;
    if (Coop_OtherSlot(a))
        return 1;
    if (!((a->actor_id_value == PROFILE_STAR && ((daStar_c *)a)->m_kind == daStar_c::KIND_OPEN_ANIM) || a->actor_id_value == PROFILE_OBJ_KEY))
        return 0;
    for (s = 1; s < COOP_MAX_PLAYERS; s++) {
        daPly_c *q = Coop_SesPly(s);
        if (q != 0 && vec3_dist(&a->m_pos, &q->m_pos) < (400 << 12))
            return 1;
    }
    return 0;
}
static void Coop_OtherAnswer(dActor_c *a);
static void Coop_TkLater(void);
extern "C" int Coop_TkNpc(dActor_c *a);  /* (coop_talk.cpp) */
extern "C" void Coop_TkAfter(void);
static void Coop_BossView(dActor_c *a);
static int Coop_IsBoss(int id);
