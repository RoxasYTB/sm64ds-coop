/* sm64ds-coop native sync: the player cannon (daCnn_c variant 2, CANNON 207,
   ov098) with two players. A mods/extra file: no retail slot.

   ---- What retail does (src/game/actors/d_a_cnn.cpp) ----
   The cannon waits sunk 400 under its lid (state 2); the first player its
   collider reports climbs in (try_enter_cannon_state), it rises, turns, tilts
   to 0x2000 and hands the player to the camera's first-person aim
   (player_start_cannon_aim). Its Render skips load steps 3-4, so the rider
   never sees it. The aim is the camera's own: yaw from the input record
   (get_angle_to_camera, lockstep), pitch m_angle_x from its stick integration
   (dCamera_c::inside_cannon_state_main), read by st_cannon_main at the shot.

   ---- The other player's aim ----
   Its pitch was this console's camera's. Each slot's pitch is now run here
   as inside_cannon_state_main runs it, from the slot's controller record
   (g_controller_inputs, lockstep): set where the camera's Init takes it (the
   rider's m_angle.x, Coop_CnnInside), stepped once per game frame in the
   link step (Coop_CnnFrame: the controllers still hold the last frame's,
   which the camera, last in the execute order, used). The other player's
   shot takes it (Coop_CnnYaw / Coop_CnnFly put it in the camera's m_angle_x
   around st_cannon_main's read). Ours keeps the real camera; its run here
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
   last overlap the pass writes: aid 0). try_enter_cannon_state refuses too a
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
   takes over step 4 before its first run, as steps 5-7, which state_load
   leaves alone (no case, no rider pinned) but for m_timer++ and the pose;
   a hook on the class's Render slot draws them.
     5  tilt to 0 in 16 frames, wait 10
     6  turn home in 32 frames, wait 10 (sound 0x14d at its start)
     7  sink 400 in 40 frames (0xa000 a frame, the rise's speed), quake and
        sound 0x14c at its start; then waiting again, as step 4 ends
   Fixed lengths: the frame it takes riders again is the same on both
   consoles even where the shot's pitch differs (the pitch only shows).
   m_muzzle_pos (variants 0/1's) keeps the start pitch and yaw. Solid again
   from step 5 frame 16 (the shot well away) to the sink.

   Log 150 F emulated real (our pitch run here differs from our camera),
   151 F aid*10+held pitch0 (an aim starts), 152 F aid pitch (a shot's
   pitch: compare the two consoles), 153 F aid otherAid (entry refused),
   154 F cannon on (solid), 156 F cannon step (stowing: a phase starts). */
#include "game/game_common.h"
#include "base_types.h"
#include "coop.h"
#include "game/player/player_actor.h"
#include "game/actors/object/cannon.h"
#include "game/camera/camera.h"
#include "engine/input/controller_state.h"
#include "engine/math/approach_helpers.h"
#include "engine/math/calc.h"
#include "nitro/fx/fx_types.h"
#include "audio/sound_player.h"
#include "game/actor/profile_ids.h"

extern daPly_c *g_players[];
extern dCamera_c *g_camera;
extern daPly_c::MachineState st_cannon; /* st_cannon */
extern "C" {
extern PadInputState g_controller_inputs[];
short get_angle_to_camera(int i);
s32 Coop_DoorFrame(void); /* sNs.F in a session, else -1 (coop_native.cpp) */
u32 Coop_HeldTruth(int slot, FxVec3 *pos, u8 *step); /* the held other's truth state (coop_native.cpp) */
int Coop_NsHasSlot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}
#define CNN_N 4 /* players: by g_players slot (the 2-player mode: 0, 1) */

#define COOP_CNN_NEAR (200 << 12) /* one cannon's reach (its collider: 80 + a player's 40) */
#define COOP_CNN_HELD (400 << 12) /* a held rider's cannon */

struct CnnAim {
    s16 pitch; /* the camera's m_angle_x */
    s16 scale; /* its m_input_scale */
    u8 on, held, bad;
};
static CnnAim sAim[CNN_N];
static u32 sCnnOthers[CNN_N]; /* by slot: unique_id of the cannon that other player rides (Coop_CnnPre) */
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
        if (p != 0 && g_players[s] == p && Coop_NsHasSlot(s))
            return s;
    return 0;
}
/* inside a cannon: st_cannon before the shot (is_inside_of_cannon also counts
   step 3, the wing cap's flight out) */
static int Coop_CnnRiding(daPly_c *p) {
    return (u32)p->m_state == (u32)&st_cannon && p->m_state_step < 2;
}
/* the held other's truths: inside a cannon, at its step (-1: not) */
static int Coop_CnnTruthIn(int slot, FxVec3 *at) {
    u8 step;
    if (Coop_HeldTruth(slot, at, &step) != (u32)&st_cannon || step >= 2)
        return -1;
    return step;
}

/* player_start_cannon_aim's set_inside_cannon_state: the aim starts (the camera's
   Init: m_angle_x = the rider's m_angle.x, m_input_scale 0) */
extern "C" void Coop_CnnInside(dCamera_c *cam, unsigned char no) {
    if (no < CNN_N && g_players[no] != 0) {
        CnnAim *a = &sAim[no];
        a->on = 1;
        a->held = a->bad = 0;
        a->pitch = g_players[no]->m_angle.x;
        a->scale = 0;
        Coop_Log(151, Coop_DoorFrame(), Coop_CnnAid(no) * 10, a->pitch);
    }
    cam->set_inside_cannon_state(no);
}

/* inside_cannon_state_main's pitch for slot s, one frame */
static void Coop_CnnAimStep(CnnAim *a, const PadInputState *c) {
    s16 mag = c->mag;
    approach_linear2(a->scale, mag, (s16)(mag != 0 ? 160 : FX32_CONST(0.25)));
    if (mag != 0) {
        int step = c->mode == 2 ? 576 : 512;
        s16 y = (s16)FX_MUL(c->ny, a->scale);
        int p;
        a->pitch = (s16)(a->pitch + FX_MUL(step, y));
        p = a->pitch;
        if (p < 0)
            p = 0;
        else if (p > 14563)
            p = 14563;
        a->pitch = (s16)p;
    }
}

/* The link step, before frame F's records: each aim as the camera left it
   after frame F - 1 (paused: the frame its slot was paused in). */
extern "C" void Coop_CnnFrame(const u8 *paused) {
    int s;
    for (s = 0; s < CNN_N; s++) {
        daPly_c *p = g_players[s];
        CnnAim *a = &sAim[s];
        FxVec3 at;
        int in = p != 0 && (u32)p->m_state == (u32)&st_cannon && p->m_state_step == 1;
        if (!in && s != 0 && p != 0 && Coop_CnnTruthIn(s, &at) == 1) {
            in = 1; /* held: from its truths, from 45 degrees */
            if (!a->on || !a->held) {
                a->on = a->held = 1;
                a->bad = 0;
                a->pitch = DEG(45);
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
        Coop_CnnAimStep(a, &g_controller_inputs[s]);
        if (s == 0 && g_camera != 0 && a->pitch != g_camera->m_angle_x) {
            if ((a->bad++ & 31) == 0)
                Coop_Log(150, Coop_DoorFrame(), a->pitch, g_camera->m_angle_x);
            a->pitch = g_camera->m_angle_x; /* (ours: the camera's own) */
        }
    }
}

/* st_cannon_main's shot: its yaw (get_angle_to_camera), and for the other
   player its own pitch in the camera's m_angle_x until set_fly_state */
extern "C" short Coop_CnnYaw(int no) {
    if (Coop_NativeRunning() && g_camera != 0 && (u32)no < CNN_N) {
        if (no != 0) {
            sCamKeep = g_camera->m_angle_x;
            sCamSet = 1;
            g_camera->m_angle_x = sAim[no].on ? sAim[no].pitch : DEG(45); /* (none: the cannon's tilt) */
        }
        Coop_Log(152, Coop_DoorFrame(), Coop_CnnAid(no), g_camera->m_angle_x);
    }
    {
        short yaw = get_angle_to_camera(no);
        if (g_camera != 0 && (u32)no < CNN_N) { /* the barrel at the shot, for the stowing */
            sShotYaw[no] = (s16)(yaw + DEG(180));
            sShotPitch[no] = (s16)(DEG(90) - g_camera->m_angle_x);
            sShotSet[no] = 1;
        }
        return yaw;
    }
}
extern "C" void Coop_CnnFly(dCamera_c *cam, unsigned char no) {
    if (sCamSet) {
        cam->m_angle_x = sCamKeep;
        sCamSet = 0;
    }
    cam->set_fly_state(no);
}

/* try_enter_cannon_state's is_flying: also no, the other player being inside a
   cannon this close (one rider per cannon) */
extern "C" int Coop_CnnBusy(daPly_c *p) {
    int s;
    if (p->is_flying())
        return 1;
    if (!Coop_NativeRunning() || g_players[0] == 0)
        return 0;
    for (s = 0; s < CNN_N; s++) { /* every other player of the session */
        daPly_c *o = g_players[s];
        FxVec3 at;
        if (o == 0 || o == p || !Coop_NsHasSlot(s))
            continue;
        if (Coop_CnnRiding(o))
            at = o->m_pos;
        else if (s == 0 || Coop_CnnTruthIn(s, &at) < 0)
            continue;
        if (vec3_horz_dist(&at, &p->m_pos) >= COOP_CNN_NEAR)
            continue;
        if ((sBusyN++ & 31) == 0) /* (asked every frame of the touch) */
            Coop_Log(153, Coop_DoorFrame(), Coop_CnnAid(p->m_player_no & 3), Coop_CnnAid(s));
        return 1;
    }
    return 0;
}

/* The class's Render (vtable slot 9): steps 5-7 drawn, the rest retail's */
typedef s32 (*CnnRenderFn)(daCnn_c *);
static CnnRenderFn sCnnRenderOrig;
static s32 Coop_CnnRender(daCnn_c *c) {
    if (c->m_state == 3 && c->m_load_step >= 5) {
        c->m_model.update_verts();
        c->m_model.render(0);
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
    c->m_load_step = (u8)step;
    c->m_timer = 0;
    Coop_Log(156, Coop_DoorFrame(), (int)(c->unique_id & U16_MAX), step);
}
/* Steps 5-7, before the cannon's update (state_load then counts m_timer) */
static void Coop_CnnStow(daCnn_c *c) {
    int t;
    if (c->m_load_step == 4) { /* the shot: from the barrel as it was aimed */
        int no = c->m_player != 0 ? c->m_player->m_player_no : 0;
        if ((u32)no < CNN_N && sShotSet[no]) {
            c->m_muzzle_pos.x = sShotPitch[no];
            c->m_muzzle_pos.y = sShotYaw[no];
            sShotSet[no] = 0;
        } else {
            c->m_muzzle_pos.x = c->m_angle.x;
            c->m_muzzle_pos.y = (s16)(c->m_angle.y + DEG(90)); /* (step 3's yaw is the camera's + 0x4000) */
        }
        Coop_CnnPhase(c, 5);
    }
    t = c->m_timer;
    if (c->m_load_step == 5) {
        int p0 = (s16)c->m_muzzle_pos.x;
        c->m_angle.x = (s16)(t >= 16 ? 0 : p0 - p0 * t / 16);
        c->m_angle.y = (s16)c->m_muzzle_pos.y;
        if (t < 26)
            return;
        Coop_CnnPhase(c, 6);
        Audio::play_bank3(333, c->m_cam_space_pos);
        t = 0;
    }
    if (c->m_load_step == 6) {
        int y0 = (s16)c->m_muzzle_pos.y, d = (s16)(c->m_home_angle_y - y0);
        c->m_angle.x = 0;
        c->m_angle.y = (s16)(t >= 32 ? c->m_home_angle_y : y0 + d * t / 32);
        if (t < 42)
            return;
        Coop_CnnPhase(c, 7);
        c->earthquake(c->m_pos, FX32_CONST(500));
        Audio::play_bank3(332, c->m_cam_space_pos);
        t = 0;
    }
    if (c->m_load_step == 7) {
        c->m_angle.x = 0;
        c->m_angle.y = c->m_home_angle_y;
        c->m_pos.y = c->m_spawn_pos.y - FX32_CONST(10) * (t > 40 ? 40 : t);
        if (t < 40)
            return;
        c->m_state = 2; /* as retail's step 4 ends */
        c->md_cc_ac_c.flags &= ~1;
        c->m_pos.y = c->m_spawn_pos.y - FX32_CONST(400);
        c->m_player = 0;
        c->m_prev_angle.y = c->m_angle.y;
    }
}

/* Every cannon before its update (Coop_NsPre): stowed after a shot, the
   occupied one solid, and which one the other player rides */
extern "C" void Coop_CnnPre(dActor_c *a) {
    daCnn_c *c = (daCnn_c *)a;
    daPly_c *r;
    int run = Coop_NativeRunning(), solid, up;
    if (c->m_variant != 2)
        return;
    Coop_CnnHook(c);
    if (c->m_state == 3 && c->m_load_step >= 4)
        Coop_CnnStow(c);
    r = c->m_state == 3 ? c->m_player : 0;
    up = c->m_state == 3 && (c->m_load_step == 6 || (c->m_load_step == 5 && c->m_timer >= 16));
    solid = run && ((r != 0 && c->m_load_step >= 1 && c->m_load_step <= 3 && Coop_CnnRiding(r) &&
                     !r->m_is_body_clsn_enabled) || up);
    if (run && Coop_CnnSlot(r))
        sCnnOthers[Coop_CnnSlot(r)] = c->unique_id;
    if (c->m_state == 3) {
        u32 f = solid ? c->md_cc_ac_c.flags & ~1u : c->md_cc_ac_c.flags | 1u; /* (retail: off in state 3) */
        if (f != c->md_cc_ac_c.flags)
            Coop_Log(154, Coop_DoorFrame(), (int)(c->unique_id & U16_MAX), solid);
        c->md_cc_ac_c.flags = f;
        c->md_cc_ac_c.radius = solid ? FX32_CONST(160) : FX32_CONST(80);
    } else if (c->md_cc_ac_c.radius != FX32_CONST(80)) {
        c->md_cc_ac_c.radius = FX32_CONST(80);
    }
}

/* Draw cannon c risen at `at` (0: where it is), aimed by the other player */
static void Coop_CnnShow(daCnn_c *c, const FxVec3 *at, int slot) {
    dExtSimpleModel_c *m = &c->m_model;
    ModelJoint *b = m->data.bones;
    VecFx32 t = m->mat4x3.t;
    u16 ry = b[0].rot_y, rx = b[1].rot_x;
    s32 tx = b[1].trans_x, ty = b[1].trans_y, tz = b[1].trans_z;
    s16 pitch = sAim[slot].on ? sAim[slot].pitch : DEG(45);
    if (at != 0) {
        m->mat4x3.t.x = at->x >> 3;
        m->mat4x3.t.y = at->y >> 3;
        m->mat4x3.t.z = at->z >> 3;
    }
    b[0].rot_y = (u16)(get_angle_to_camera(slot) + DEG(180));
    b[1].rot_x = (u16)(DEG(90) - pitch);
    b[1].trans_x = 0;
    b[1].trans_y = c->m_barrel_rest_y;
    b[1].trans_z = 0;
    m->update_verts();
    m->render(0);
    m->mat4x3.t = t;
    b[0].rot_y = ry;
    b[1].rot_x = rx;
    b[1].trans_x = tx;
    b[1].trans_y = ty;
    b[1].trans_z = tz;
}
static daCnn_c *Coop_CnnById(u32 id) {
    dActor_c *a = id != 0 ? dActor_c::find_with_id(id) : 0;
    return a != 0 && a->actor_id_value == PROFILE_CANNON ? (daCnn_c *)a : 0;
}

/* daPly_c::render's Coop_IsPeerInStage for the other player: its cannon
   drawn first; 0 (not drawn) while held inside one */
extern "C" int Coop_CnnPeerGate(int slot, u8 levelId, s8 areaId) {
    daPly_c *q;
    daCnn_c *c;
    FxVec3 at;
    u32 *held;
    if (!Coop_IsPeerInStage(slot, levelId, areaId))
        return 0;
    if (slot < 1 || slot >= CNN_N || g_players[slot] == 0 || !Coop_NativeRunning())
        return 1;
    q = g_players[slot];
    held = &sCnnHelds[slot];
    if (Coop_CnnRiding(q)) {
        c = Coop_CnnById(sCnnOthers[slot]);
        if (c != 0 && c->m_state == 3 && c->m_load_step == 3 && c->m_player == q)
            Coop_CnnShow(c, 0, slot);
        return 1;
    }
    if (Coop_CnnTruthIn(slot, &at) < 0)
        return 1;
    c = Coop_CnnById(*held);
    if (c == 0 || c->m_variant != 2 || vec3_horz_dist(&c->m_pos, &at) >= COOP_CNN_HELD) {
        dActor_c *e = 0;
        c = 0;
        *held = 0;
        while ((e = dActor_c::find_with_actor_id(PROFILE_CANNON, e)) != 0) {
            daCnn_c *k = (daCnn_c *)e;
            if (k->m_variant == 2 && vec3_horz_dist(&k->m_pos, &at) < COOP_CNN_HELD) {
                c = k;
                *held = k->unique_id;
                break;
            }
        }
    }
    if (c != 0 && c->m_state == 2) /* (sunk here: shown risen; one here in use shows itself) */
        Coop_CnnShow(c, &c->m_spawn_pos, slot);
    return 0;
}

#if COOP_DEBUG_LEVEL >= 0
/* DEBUG (coop.h COOP_DEBUG_LEVEL): once per boot, our player in the castle with
   control for 30 frames, this console goes to that level (Whomp's Fortress 7:
   its cannon opened, the save's bit, kept if the game saves). Called with our
   player's update (Coop_NsPre). Log 157 0 from to. */
void Coop_FollowTo(int level);
void open_cannon_in_level(signed char level);
extern signed char g_current_sublevel;
static u8 sDbgWarp, sDbgT;
extern "C" void Coop_CnnDebugWarp(void) {
    daPly_c *p = g_players[0];
    int lv = (u8)g_current_sublevel;
    if (sDbgWarp || p == 0 || lv < 1 || lv > 5 || !p->has_control()) {
        sDbgT = 0;
        return;
    }
    if (++sDbgT < 30)
        return;
    sDbgWarp = 1;
    if (COOP_DEBUG_LEVEL == 7)
        open_cannon_in_level(7);
    Coop_Log(157, 0, lv, COOP_DEBUG_LEVEL);
    Coop_FollowTo(COOP_DEBUG_LEVEL);
}
#endif
