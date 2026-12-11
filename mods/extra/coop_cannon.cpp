/* sm64ds-coop native sync: the player cannon (daCnn_c variant 2, CANNON 207,
   ov098) with two players. A mods/extra file: no retail slot.

   ---- What retail does (src/game/actors/d_a_cnn.cpp) ----
   The cannon waits sunk 400 under its lid (state 2); the first player its
   collider reports climbs in (TryEnterCannonState), it rises, turns, tilts
   to 0x2000 and hands the player to the camera's first-person aim
   (func_ov002_020df300). Its Render skips load steps 3-4, so the rider
   never sees it. The aim is the camera's own: yaw from the input record
   (GetAngleToCamera, lockstep), pitch mAngleX from its stick integration
   (dCamera_c::InsideCannonState_Main), read by St_Cannon_Main at the shot.

   ---- The other player's aim ----
   Its pitch was this console's camera's. Each slot's pitch is now run here
   as InsideCannonState_Main runs it, from the slot's controller record
   (data_0209f498, lockstep): set where the camera's Init takes it (the
   rider's mAngle.x, Coop_CnnInside), stepped once per game frame in the
   link step (Coop_CnnFrame: the controllers still hold the last frame's,
   which the camera, last in the execute order, used). The other player's
   shot takes it (Coop_CnnYaw / Coop_CnnFly put it in the camera's mAngleX
   around St_Cannon_Main's read). Ours keeps the real camera; its run here
   is checked against it (log 150).

   ---- The other player's cannon ----
   Drawn by its Render (Coop_CnnPeerGate) while the other aims (load step
   3): the cannon's own model (houdai, already loaded by the actor: no new
   file, no heap), yaw = its aim (camera yaw + 0x8000: the model's barrel is
   its +z, as the water bomb shots show), barrel pitch = 0x4000 - camera
   pitch (the barrel bone's pitch counts from vertical). Retail's own step-3
   yaw (camera + 0x4000) was never seen and stays for the logic. Never for
   our player. Held (its truths are in the cannon, not our run): the
   nearest sunk cannon is drawn risen, the puppet not drawn.

   ---- One rider per cannon ----
   A cannon past state 2 takes no one, and both consoles run the same
   collider pass in the same order (players by aid, Coop_NativeOrder): when
   both touch it the same frame, the same player gets it everywhere (the
   last overlap the pass writes: aid 0). TryEnterCannonState refuses too a
   player when the other one is inside a cannon within 200 of it (our run,
   or the held other's truths: its console has that cannon taken).

   ---- The occupied cannon is solid ----
   From its rise's end to the shot (load steps 1-3, the rider still inside,
   its body collider off) the cannon's collider is on with the water-bomb
   cannon's size (variants 0/1: radius 160, height 300, flags 0x800004, a
   push-out), so the other bumps off it instead of dropping into the hole.
   Off again the frame of the shot (the rider's body collider comes on
   before the cannon's update). Lockstep state only: identical everywhere.

   ---- Stowed after the shot ----
   Retail's step 4 sinks the cannon in 8 frames while its Render hides it
   (steps 3 and up). The deployment has no animation file: steps 0-2 move
   it in code. Here it is played backwards, seen by both players: from the
   shot's aim (the barrel as Coop_CnnShow drew it), the barrel tilts down,
   the cannon turns back home, then sinks as slowly as it rose. Coop_CnnPre
   takes over step 4 before its first run, as steps 5-7, which StateLoad
   leaves alone (no case, no rider pinned) but for mTimer++ and the pose;
   a hook on the class's Render slot draws them.
     5  tilt to 0 in 16 frames, wait 10
     6  turn home in 32 frames, wait 10 (sound 0x14d at its start)
     7  sink 400 in 40 frames (0xa000 a frame, the rise's speed), quake and
        sound 0x14c at its start; then waiting again, as step 4 ends
   Fixed lengths: the frame it takes riders again is the same on both
   consoles even where the shot's pitch differs (the pitch only shows).
   mMuzzlePos (variants 0/1's) keeps the start pitch and yaw. Solid again
   from step 5 frame 16 (the shot well away) to the sink.

   Log 150 F emulated real (our pitch run here differs from our camera),
   151 F aid*10+held pitch0 (an aim starts), 152 F aid pitch (a shot's
   pitch: compare the two consoles), 153 F aid otherAid (entry refused),
   154 F cannon on (solid), 156 F cannon step (stowing: a phase starts). */
#include "common.h"
#include "types.h"
#include "coop.h"
#include "daPly_c.h"
#include "daCnn_c.h"
#include "dCamera_c.h"
#include "private/controller_input.h"
#include "math/Approach.h"
#include "math/CalcLib.h"
#include "nitro/fx/fx.h"
#include "Sound.h"

extern daPly_c *gPlayers[];
extern dCamera_c *gCamera;
extern daPly_c::State data_ov002_021102d4; /* St_Cannon */
extern "C" {
extern ControllerInput data_0209f498[];
short GetAngleToCamera(int i);
s32 Coop_DoorFrame(void); /* sNs.F in a session, else -1 (coop_native.cpp) */
u32 Coop_HeldTruth(int slot, Vector3 *pos, u8 *step); /* the held other's truth state (coop_native.cpp) */
int Coop_NsHasSlot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}
#define CNN_N 4 /* players: by gPlayers slot (the 2-player mode: 0, 1) */

#define COOP_CNN_NEAR (200 << 12) /* one cannon's reach (its collider: 80 + a player's 40) */
#define COOP_CNN_HELD (400 << 12) /* a held rider's cannon */

struct CnnAim {
    s16 pitch; /* the camera's mAngleX */
    s16 scale; /* its mInputScale */
    u8 on, held, bad;
};
static CnnAim sAim[CNN_N];
static u32 sCnnOthers[CNN_N]; /* by slot: uniqueID of the cannon that other player rides (Coop_CnnPre) */
static u32 sCnnHelds[CNN_N];  /* the cannon shown for that held other */
static s16 sCamKeep;   /* our camera's pitch, while the other's shot reads its own */
static u8 sCamSet;
static u8 sBusyN;
static s16 sShotYaw[CNN_N], sShotPitch[CNN_N]; /* each slot's last shot: the barrel's yaw and pitch */
static u8 sShotSet[CNN_N];

static int Coop_CnnAid(int slot) { return slot == 0 ? Coop_GetLocalAid() : Coop_PuppetToAid(slot); }
/* p is another player of the session: its slot, else 0 */
static int Coop_CnnSlot(const daPly_c *p) {
    int s;
    for (s = 1; s < CNN_N; s++)
        if (p != 0 && gPlayers[s] == p && Coop_NsHasSlot(s))
            return s;
    return 0;
}
/* inside a cannon: St_Cannon before the shot (IsInsideOfCannon also counts
   step 3, the wing cap's flight out) */
static int Coop_CnnRiding(daPly_c *p) {
    return (u32)p->mState == (u32)&data_ov002_021102d4 && p->mStateStep < 2;
}
/* the held other's truths: inside a cannon, at its step (-1: not) */
static int Coop_CnnTruthIn(int slot, Vector3 *at) {
    u8 step;
    if (Coop_HeldTruth(slot, at, &step) != (u32)&data_ov002_021102d4 || step >= 2)
        return -1;
    return step;
}

/* func_ov002_020df300's SetInsideCannonState: the aim starts (the camera's
   Init: mAngleX = the rider's mAngle.x, mInputScale 0) */
extern "C" void Coop_CnnInside(dCamera_c *cam, unsigned char no) {
    if (no < CNN_N && gPlayers[no] != 0) {
        CnnAim *a = &sAim[no];
        a->on = 1;
        a->held = a->bad = 0;
        a->pitch = gPlayers[no]->mAngle.x;
        a->scale = 0;
        Coop_Log(151, Coop_DoorFrame(), Coop_CnnAid(no) * 10, a->pitch);
    }
    cam->SetInsideCannonState(no);
}

/* InsideCannonState_Main's pitch for slot s, one frame */
static void Coop_CnnAimStep(CnnAim *a, const ControllerInput *c) {
    s16 mag = c->mag;
    ApproachLinear2(a->scale, mag, (s16)(mag != 0 ? 0xa0 : 0x400));
    if (mag != 0) {
        int step = c->mode == 2 ? 0x240 : 0x200;
        s16 y = (s16)FX_MUL(c->ny, a->scale);
        int p;
        a->pitch = (s16)(a->pitch + FX_MUL(step, y));
        p = a->pitch;
        if (p < 0)
            p = 0;
        else if (p > 0x38e3)
            p = 0x38e3;
        a->pitch = (s16)p;
    }
}

/* The link step, before frame F's records: each aim as the camera left it
   after frame F - 1 (paused: the frame its slot was paused in). */
extern "C" void Coop_CnnFrame(const u8 *paused) {
    int s;
    for (s = 0; s < CNN_N; s++) {
        daPly_c *p = gPlayers[s];
        CnnAim *a = &sAim[s];
        Vector3 at;
        int in = p != 0 && (u32)p->mState == (u32)&data_ov002_021102d4 && p->mStateStep == 1;
        if (!in && s != 0 && p != 0 && Coop_CnnTruthIn(s, &at) == 1) {
            in = 1; /* held: from its truths, from 45 degrees */
            if (!a->on || !a->held) {
                a->on = a->held = 1;
                a->bad = 0;
                a->pitch = 0x2000;
                a->scale = 0;
                Coop_Log(151, Coop_DoorFrame(), Coop_CnnAid(s) * 10 + 1, a->pitch);
            }
        }
        if (!in) {
            a->on = 0;
            continue;
        }
        if (!a->on || paused[s])
            continue;
        Coop_CnnAimStep(a, &data_0209f498[s]);
        if (s == 0 && gCamera != 0 && a->pitch != gCamera->mAngleX) {
            if ((a->bad++ & 31) == 0)
                Coop_Log(150, Coop_DoorFrame(), a->pitch, gCamera->mAngleX);
            a->pitch = gCamera->mAngleX; /* (ours: the camera's own) */
        }
    }
}

/* St_Cannon_Main's shot: its yaw (GetAngleToCamera), and for the other
   player its own pitch in the camera's mAngleX until SetFlyState */
extern "C" short Coop_CnnYaw(int no) {
    if (Coop_NativeRunning() && gCamera != 0 && (u32)no < CNN_N) {
        if (no != 0) {
            sCamKeep = gCamera->mAngleX;
            sCamSet = 1;
            gCamera->mAngleX = sAim[no].on ? sAim[no].pitch : 0x2000; /* (none: the cannon's tilt) */
        }
        Coop_Log(152, Coop_DoorFrame(), Coop_CnnAid(no), gCamera->mAngleX);
    }
    {
        short yaw = GetAngleToCamera(no);
        if (gCamera != 0 && (u32)no < CNN_N) { /* the barrel at the shot, for the stowing */
            sShotYaw[no] = (s16)(yaw + 0x8000);
            sShotPitch[no] = (s16)(0x4000 - gCamera->mAngleX);
            sShotSet[no] = 1;
        }
        return yaw;
    }
}
extern "C" void Coop_CnnFly(dCamera_c *cam, unsigned char no) {
    if (sCamSet) {
        cam->mAngleX = sCamKeep;
        sCamSet = 0;
    }
    cam->SetFlyState(no);
}

/* TryEnterCannonState's IsFlying: also no, the other player being inside a
   cannon this close (one rider per cannon) */
extern "C" int Coop_CnnBusy(daPly_c *p) {
    int s;
    if (p->IsFlying())
        return 1;
    if (!Coop_NativeRunning() || gPlayers[0] == 0)
        return 0;
    for (s = 0; s < CNN_N; s++) { /* every other player of the session */
        daPly_c *o = gPlayers[s];
        Vector3 at;
        if (o == 0 || o == p || !Coop_NsHasSlot(s))
            continue;
        if (Coop_CnnRiding(o))
            at = o->mPos;
        else if (s == 0 || Coop_CnnTruthIn(s, &at) < 0)
            continue;
        if (Vec3_HorzDist(&at, &p->mPos) >= COOP_CNN_NEAR)
            continue;
        if ((sBusyN++ & 31) == 0) /* (asked every frame of the touch) */
            Coop_Log(153, Coop_DoorFrame(), Coop_CnnAid(p->mPlayerNo & 3), Coop_CnnAid(s));
        return 1;
    }
    return 0;
}

/* The class's Render (vtable slot 9): steps 5-7 drawn, the rest retail's */
typedef s32 (*CnnRenderFn)(daCnn_c *);
static CnnRenderFn sCnnRenderOrig;
static s32 Coop_CnnRender(daCnn_c *c) {
    if (c->mState == 3 && c->mLoadStep >= 5) {
        c->mModel.UpdateVerts();
        c->mModel.Render(0);
        return 1;
    }
    return sCnnRenderOrig(c);
}
static void Coop_CnnHook(daCnn_c *c) { /* daCnn_c's vtable (ov098 .data, reloaded with it) */
    CnnRenderFn *vt = *(CnnRenderFn **)(void *)c;
    if (vt[9] != Coop_CnnRender) {
        sCnnRenderOrig = vt[9];
        vt[9] = Coop_CnnRender;
    }
}
static void Coop_CnnPhase(daCnn_c *c, int step) {
    c->mLoadStep = (u8)step;
    c->mTimer = 0;
    Coop_Log(156, Coop_DoorFrame(), (int)(c->uniqueID & 0xffff), step);
}
/* Steps 5-7, before the cannon's update (StateLoad then counts mTimer) */
static void Coop_CnnStow(daCnn_c *c) {
    int t;
    if (c->mLoadStep == 4) { /* the shot: from the barrel as it was aimed */
        int no = c->mPlayer != 0 ? c->mPlayer->mPlayerNo : 0;
        if ((u32)no < CNN_N && sShotSet[no]) {
            c->mMuzzlePos.x = sShotPitch[no];
            c->mMuzzlePos.y = sShotYaw[no];
            sShotSet[no] = 0;
        } else {
            c->mMuzzlePos.x = c->mAngle.x;
            c->mMuzzlePos.y = (s16)(c->mAngle.y + 0x4000); /* (step 3's yaw is the camera's + 0x4000) */
        }
        Coop_CnnPhase(c, 5);
    }
    t = c->mTimer;
    if (c->mLoadStep == 5) {
        int p0 = (s16)c->mMuzzlePos.x;
        c->mAngle.x = (s16)(t >= 16 ? 0 : p0 - p0 * t / 16);
        c->mAngle.y = (s16)c->mMuzzlePos.y;
        if (t < 26)
            return;
        Coop_CnnPhase(c, 6);
        Sound::PlayBank3(0x14d, c->mCamSpacePos);
        t = 0;
    }
    if (c->mLoadStep == 6) {
        int y0 = (s16)c->mMuzzlePos.y, d = (s16)(c->mHomeAngleY - y0);
        c->mAngle.x = 0;
        c->mAngle.y = (s16)(t >= 32 ? c->mHomeAngleY : y0 + d * t / 32);
        if (t < 42)
            return;
        Coop_CnnPhase(c, 7);
        c->Earthquake(c->mPos, 0x1f4000);
        Sound::PlayBank3(0x14c, c->mCamSpacePos);
        t = 0;
    }
    if (c->mLoadStep == 7) {
        c->mAngle.x = 0;
        c->mAngle.y = c->mHomeAngleY;
        c->mPos.y = c->mSpawnPos.y - 0xa000 * (t > 40 ? 40 : t);
        if (t < 40)
            return;
        c->mState = 2; /* as retail's step 4 ends */
        c->mdCcAc_c.flags &= ~1;
        c->mPos.y = c->mSpawnPos.y - 0x190000;
        c->mPlayer = 0;
        c->mPrevAngle.y = c->mAngle.y;
    }
}

/* Every cannon before its update (Coop_NsPre): stowed after a shot, the
   occupied one solid, and which one the other player rides */
extern "C" void Coop_CnnPre(dActor_c *a) {
    daCnn_c *c = (daCnn_c *)a;
    daPly_c *r;
    int run = Coop_NativeRunning(), solid, up;
    if (c->mVariant != 2)
        return;
    Coop_CnnHook(c);
    if (c->mState == 3 && c->mLoadStep >= 4)
        Coop_CnnStow(c);
    r = c->mState == 3 ? c->mPlayer : 0;
    up = c->mState == 3 && (c->mLoadStep == 6 || (c->mLoadStep == 5 && c->mTimer >= 16));
    solid = run && ((r != 0 && c->mLoadStep >= 1 && c->mLoadStep <= 3 && Coop_CnnRiding(r) &&
                     !r->mIsBodyClsnEnabled) || up);
    if (run && Coop_CnnSlot(r))
        sCnnOthers[Coop_CnnSlot(r)] = c->uniqueID;
    if (c->mState == 3) {
        u32 f = solid ? c->mdCcAc_c.flags & ~1u : c->mdCcAc_c.flags | 1u; /* (retail: off in state 3) */
        if (f != c->mdCcAc_c.flags)
            Coop_Log(154, Coop_DoorFrame(), (int)(c->uniqueID & 0xffff), solid);
        c->mdCcAc_c.flags = f;
        c->mdCcAc_c.radius = solid ? 0xa0000 : 0x50000;
    } else if (c->mdCcAc_c.radius != 0x50000) {
        c->mdCcAc_c.radius = 0x50000;
    }
}

/* Draw cannon c risen at `at` (0: where it is), aimed by the other player */
static void Coop_CnnShow(daCnn_c *c, const Vector3 *at, int slot) {
    dExtSimpleModel_c *m = &c->mModel;
    ModelBone *b = m->data.bones;
    VecFx32 t = m->mat4x3.t;
    u16 ry = b[0].rotY, rx = b[1].rotX;
    s32 tx = b[1].transX, ty = b[1].transY, tz = b[1].transZ;
    s16 pitch = sAim[slot].on ? sAim[slot].pitch : 0x2000;
    if (at != 0) {
        m->mat4x3.t.x = at->x >> 3;
        m->mat4x3.t.y = at->y >> 3;
        m->mat4x3.t.z = at->z >> 3;
    }
    b[0].rotY = (u16)(GetAngleToCamera(slot) + 0x8000);
    b[1].rotX = (u16)(0x4000 - pitch);
    b[1].transX = 0;
    b[1].transY = c->mBarrelRestY;
    b[1].transZ = 0;
    m->UpdateVerts();
    m->Render(0);
    m->mat4x3.t = t;
    b[0].rotY = ry;
    b[1].rotX = rx;
    b[1].transX = tx;
    b[1].transY = ty;
    b[1].transZ = tz;
}
static daCnn_c *Coop_CnnById(u32 id) {
    dActor_c *a = id != 0 ? dActor_c::FindWithID(id) : 0;
    return a != 0 && a->actorID == 0xcf ? (daCnn_c *)a : 0;
}

/* daPly_c::Render's Coop_IsPeerInStage for the other player: its cannon
   drawn first; 0 (not drawn) while held inside one */
extern "C" int Coop_CnnPeerGate(int slot, u8 levelId, s8 areaId) {
    daPly_c *q;
    daCnn_c *c;
    Vector3 at;
    u32 *held;
    if (!Coop_IsPeerInStage(slot, levelId, areaId))
        return 0;
    if (slot < 1 || slot >= CNN_N || gPlayers[slot] == 0 || !Coop_NativeRunning())
        return 1;
    q = gPlayers[slot];
    held = &sCnnHelds[slot];
    if (Coop_CnnRiding(q)) {
        c = Coop_CnnById(sCnnOthers[slot]);
        if (c != 0 && c->mState == 3 && c->mLoadStep == 3 && c->mPlayer == q)
            Coop_CnnShow(c, 0, slot);
        return 1;
    }
    if (Coop_CnnTruthIn(slot, &at) < 0)
        return 1;
    c = Coop_CnnById(*held);
    if (c == 0 || c->mVariant != 2 || Vec3_HorzDist(&c->mPos, &at) >= COOP_CNN_HELD) {
        dActor_c *e = 0;
        c = 0;
        *held = 0;
        while ((e = dActor_c::FindWithActorID(0xcf, e)) != 0) {
            daCnn_c *k = (daCnn_c *)e;
            if (k->mVariant == 2 && Vec3_HorzDist(&k->mPos, &at) < COOP_CNN_HELD) {
                c = k;
                *held = k->uniqueID;
                break;
            }
        }
    }
    if (c != 0 && c->mState == 2) /* (sunk here: shown risen; one here in use shows itself) */
        Coop_CnnShow(c, &c->mSpawnPos, slot);
    return 0;
}

#if COOP_DEBUG_LEVEL >= 0
/* DEBUG (coop.h COOP_DEBUG_LEVEL): once per boot, our player in the castle with
   control for 30 frames, this console goes to that level (Whomp's Fortress 7:
   its cannon opened, the save's bit, kept if the game saves). Called with our
   player's update (Coop_NsPre). Log 157 0 from to. */
void Coop_FollowTo(int level);
void OpenCannonInLevel(signed char level);
extern signed char gCurrentSublevel;
static u8 sDbgWarp, sDbgT;
extern "C" void Coop_CnnDebugWarp(void) {
    daPly_c *p = gPlayers[0];
    int lv = (u8)gCurrentSublevel;
    if (sDbgWarp || p == 0 || lv < 1 || lv > 5 || !p->HasControl()) {
        sDbgT = 0;
        return;
    }
    if (++sDbgT < 30)
        return;
    sDbgWarp = 1;
    if (COOP_DEBUG_LEVEL == 7)
        OpenCannonInLevel(7);
    Coop_Log(157, 0, lv, COOP_DEBUG_LEVEL);
    Coop_FollowTo(COOP_DEBUG_LEVEL);
}
#endif
