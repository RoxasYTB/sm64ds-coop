/* coop_native.cpp's part: back at the title (issue #8). Included by coop_native.cpp in its
   place (one translation unit: not built alone). */
/* ---- back at the title (issue #8, log 255) ----
   A Save & Quit (or a game over) comes back to the title with the co-op
   still active, the link up and the lobby flags set: the next HOST or JOIN
   skipped its reset and the title faded out to a white screen. At each new
   title (not the "YOU ARE" pass through it, autoStart): the link down for
   good (Coop_StopX) and the runtime and link state as at boot, once the
   radio is down (before any HOST / JOIN result is used). */
extern "C" void Coop_StopX(void);
extern "C" int Coop_WmDownWait(int ms);
extern "C" void Coop_FourReset(void);
extern "C++" fBase_c *g_current_scene;
static u32 sTitleUid;
static u8 sTitleClear;
static void Coop_JoinForget(void); /* (below, by sJoinScene) */
extern "C" u8 gCoopStopped;
u8 gCoopStopped; /* Coop_StopX ran (practice alone, a lost link, the lobby left): the next title clears */
static void Coop_TitleQuit(int result) {
    CoopRuntime *rt = (CoopRuntime *)g_mb_segment_buffer;
    if (g_current_scene != 0 && g_current_scene->unique_id != sTitleUid) { /* a new title */
        sTitleUid = g_current_scene->unique_id;
        if (rt != 0 && rt->active && rt->autoStart == 0) {
            Coop_Log(255, 1, rt->isHost * 16 + rt->connectedMask, rt->wmState);
            Coop_StopX();
        }
        if (gCoopStopped)
            sTitleClear = 1;
    }
    if (!sTitleClear)
        return;
    if (Coop_WmDownWait(((u32)(result - 3) <= 2 || result == 7) ? 500 : 0))
        return; /* (the radio not down yet: the next frame) */
    sTitleClear = 0;
    gCoopStopped = 0;
    if (rt != 0)
        MI_CpuClear8(rt, sizeof(CoopRuntime)); /* (as Coop_EnsureRt makes it) */
    Coop_FourReset();
    Coop_JoinForget();
    Coop_Log(255, 2, 0, 0);
}
int Coop_MenuHook(int result) {
    Coop_TitleQuit(result);
    result = Coop_MenuNoSolo(result);
    if ((u32)(result - 3) <= 2 || result == 7)
        Coop_SvLend(0); /* one of our files becomes the current one (a file picked, JOIN's file A) */
    if (Coop_IsSaveSelectGreen())
        Coop_FourMenu(); /* R held on the save file: the 4-player mode (coop_four.cpp) */
    if (g_menu_work->pending_choice == 6) { /* VS -> the save selector, co-op host */
        g_menu_work->pending_choice = 9;
        Coop_SetSaveSelectGreen(1);
    }
    return result;
}

/* A view direction both consoles share, for logic that aims at "the camera"
   (a cap or feather popping out of a block): the camera yaw of the player
   nearest to `pos`, as its lockstep record carries it. */
extern "C" short get_angle_to_camera(int i);
static short Coop_ViewYawAt(const FxVec3 *pos) {
    int i, best = 0;
    s32 bd = S32_MAX;
    for (i = 0; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = Coop_SesPly(i);
        s32 dx, dz, d;
        if (p == 0)
            continue;
        dx = (p->m_pos.x - pos->x) >> 12;
        dz = (p->m_pos.z - pos->z) >> 12;
        d = dx * dx + dz * dz;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return get_angle_to_camera(best);
}

/* dActor_c::spawn's hooks. The '?' block (ov102, fixed size) aims what pops
   out of it with the local camera: a feather gets rot.y = camera + 0x4000
   (fixed here before it spawns), a cap (param 0x12) gets heading = random +
   camera + 0x8000 written after the spawn (fixed at its first update,
   Coop_NsCull, by the difference). */
static s16 sCapCam;
static void Coop_EggHook(dActor_c *o); /* the red Yoshi's red shards (below) */
static void Coop_SilverTag(dActor_c *o); /* a carried silver star's carrier (below) */
struct SpawnArg { /* d_actor.cpp: the spawn position, its rotation, area and death id */
    void stage_next_spawn(const Vector316 *rot, s8 areaID, s16 death_table_id);
};
extern fBase_c *g_current_scene;
extern "C" dActor_c *Coop_Spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos,
                                const Vector316 *rot, s8 areaID, s16 death_table_id) {
    int cap = 0;
    dActor_c *o;
    if (Coop_NativeRunning() && g_camera != 0) {
        if (actor_id_value == PROFILE_FEATHER && rot != 0 && (u16)rot->y == (u16)(g_camera->m_angle_y + DEG(90)))
            ((Vector316 *)rot)->y = (s16)(Coop_ViewYawAt(pos) + DEG(90));
        cap = actor_id_value == PROFILE_OBJ_MARIO_CAP && (spawn_param & U8_MAX) == 18;
    }
    ((SpawnArg *)(void *)pos)->stage_next_spawn(rot, areaID, death_table_id);
    o = (dActor_c *)dBase_c::spawn(actor_id_value, g_current_scene, spawn_param, 2);
#if COOP_DEBUG
    if (o == 0) /* lab: a spawn that failed */
        Coop_Log(244, sNs.F, (int)actor_id_value | (o != 0) << 16, pos->x >> 12);
#endif
    if (cap && o != 0) {
        sCapFix = o;
        sCapCam = g_camera->m_angle_y;
    }
    if (o != 0 && actor_id_value == 9) /* a Yoshi egg */
        Coop_EggHook(o);
    if (o != 0 && actor_id_value == PROFILE_SILVER_STAR && death_table_id < 0 && Coop_Native())
        Coop_SilverTag(o); /* a silver star with no death id of its own */
    return o;
}
static void Coop_CapFix(dActor_c *a) {
    if (a != sCapFix)
        return;
    sCapFix = 0;
    if (a->actor_id_value == PROFILE_OBJ_MARIO_CAP)
        a->m_prev_angle.y = (s16)(a->m_prev_angle.y - sCapCam + Coop_ViewYawAt(&a->m_pos));
}

/* Independent levels, one save. Each console plays the level it is in; when
   both are in the same one they run it in lockstep (the session), alone the
   other is not there at all. The progress is shared: the save (stars, flags:
   Coop_SyncWorld) always, the counters in a session.

   Every console broadcasts its level state in echoH (a "blob", 3 bytes a
   part: ver 3 | part 5 | 24 bits), with a control part one frame in three
   (part 31: level, blob version, the version of the peer's blob held, can
   meet). The blob: level, coins, red coins, silver stars, star, the level's
   event flags and objects gone (its death table row).

   No reload, no wait at a level start: a console plays its level alone at
   once. When both are in the same level (one arrives where the other plays)
   the session starts there, mid-level (Coop_MeetNow): the guest begins and
   waits a few frames for the host, which begins as soon as it sees it. What
   one has made gone (collected, killed, broken: the death table) goes on the
   other's side too, the first time at once and then ~1 s late (both run the
   same kills in a session: only a real difference is applied). The arriving
   one takes the other's star when it loads. */
#include "game/scene/scene_base.h"
extern s8 g_next_sublevel, g_return_sublevel, g_checkpoint_sublevel;
extern u8 g_next_star_id, g_current_star_id;
extern s32 s_event_flags;
extern u32 s_actor_death_table[3][16];
s8 get_level_part(s32 level);
dActor_c *Coop_FindObj(int id);
static u32 *Coop_GoneRow(void) { /* this level's death table row */
    int part = g_current_sublevel >= 0 ? get_level_part(g_current_sublevel) : 0;
    return s_actor_death_table[part >= 0 && part < 3 ? part : 0];
}
int Coop_CurStar(void) { return g_current_star_id; }
extern const signed char g_sublevel_level_table[];
static int Coop_IsCourse(int s) { /* a main course: its objects depend on the star */
    return s >= 0 && s < 52 && g_sublevel_level_table[s] >= 0 && g_sublevel_level_table[s] < 15;
}
static int Coop_InCourse(void) { return Coop_IsCourse(g_current_sublevel); }

#define COOP_BLOB_PARTS 31        /* of 3 bytes (74: health, 75..92: object states); 31 is the control part's index */
static struct {
    u8 me[COOP_BLOB_PARTS * 3];   /* ours */
    u8 meVer, part, tick;
    u16 cool;     /* after a meeting failed: not again for a while (or until the other moves) */
    u8 coolLevel;
} sBl;
/* Another console's blob, by aid (the 2-player mode: the one other, Coop_Bl1). */
struct CoopBlPeer {
    u8 rx[COOP_BLOB_PARTS * 3];   /* being put together */
    u8 rxVer;
    u32 rxHave;
    u8 have[COOP_BLOB_PARTS * 3]; /* whole */
    u8 haveVer, haveOk;
    u8 pLevel, pVer, pHeld, pHeldOk, pMeet, pCtl; /* its control part */
    u8 pStar;      /* ...its star + 1 (0: not said), with its level: known in a
                      packet or three, its whole blob some 45 later */
    u8 ctlAge;    /* frames since its last control part */
    u8 pNextA, pBossGo; /* (issue #12) the boss arena it goes to, its arena's fight begun (Coop_BossWant) */
    /* gone-table sharing */
    u8 shFirst, shVer, shT, shLevel;
    u32 shPrev[16];  /* its row last seen */
    u32 shPend[16];  /* newly gone over there, applied at the next tick... */
    u32 shOld[16];   /* ...these at this one */
    u8 cntVer;       /* its counters last taken (Coop_BlobStep) */
    s16 hpCur, hpWant; s32 hpAt; u16 hpN; /* its player's health here / its owner's (Coop_HpStep) */
};
static CoopBlPeer sBlP[COOP_MAX_PLAYERS];
/* the other console of the 2-player mode; the 4-player mode's code sets the
   one it works for (sBlCur, Coop_BlFor) around the blob code */
static CoopBlPeer *sBlCur;
static CoopBlPeer *Coop_Bl1(void) {
    return sBlCur != 0 ? sBlCur : &sBlP[Coop_PuppetToAid(1) & (COOP_MAX_PLAYERS - 1)];
}
static void Coop_BlFor(int aid) { sBlCur = aid < 0 ? 0 : &sBlP[aid & (COOP_MAX_PLAYERS - 1)]; }
static int Coop_MyLevel(void) {
    if (g_players[0] == 0 || g_next_sublevel >= 0 || g_current_sublevel < 0)
        return COOP_NO_LEVEL; /* not playing a level (menus, star select, leaving) */
    return (u8)g_current_sublevel;
}
/* the other's newest control part says it is out of the session's level
   (0xff as soon as its level change is queued; the hold loop's test) */
static int Coop_PeerLeft(void) {
    return Coop_Bl1()->pCtl && Coop_Bl1()->pLevel != sNs.epoch;
}
