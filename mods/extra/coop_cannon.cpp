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
   rider's m_angle.x, coop_cannon_inside), stepped once per game frame in the
   link step (coop_cannon_frame: the controllers still hold the last frame's,
   which the camera, last in the execute order, used). The other player's
   shot takes it (coop_cannon_yaw / coop_cannon_fly put it in the camera's m_angle_x
   around st_cannon_main's read). Ours keeps the real camera; its run here
   is checked against it (log 150).

   ---- The other player's cannon ----
   Drawn by its Render (coop_cannon_peer_gate) while the other aims (load step
   3): the cannon's own model (houdai, already loaded by the actor: no new
   file, no heap), yaw = its aim (camera yaw + 0x8000: the model's barrel is
   its +z, as the water bomb shots show), barrel pitch = 0x4000 - camera
   pitch (the barrel bone's pitch counts from vertical). Retail's own step-3
   yaw (camera + 0x4000) was never seen and stays for the logic. Never for
   our player. Held (its truths are in the cannon, not our run): the
   nearest sunk cannon is drawn risen, the puppet not drawn.

   ---- One rider per cannon ----
   A cannon past state 2 takes no one, and both consoles run the same
   collider pass in the same order (players by aid, coop_native_order): when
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
   shot's aim (the barrel as coop_cannon_show drew it), the barrel tilts down,
   the cannon turns back home, then sinks as slowly as it rose. coop_cannon_pre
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
#include "engine/math/approach.h"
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
s32 coop_door_frame(void); /* s_sync.F in a session, else -1 (coop_native.cpp) */
u32 coop_held_truth(int slot, FxVec3 *pos, u8 *step); /* the held other's truth state (coop_native.cpp) */
int coop_sync_has_slot(int slot); /* that slot's player is in the session (coop_native.cpp) */
}
#define CNN_N 4 /* players: by g_players slot (the 2-player mode: 0, 1) */

#define COOP_CNN_NEAR (200 << 12) /* one cannon's reach (its collider: 80 + a player's 40) */
#define COOP_CNN_HELD (400 << 12) /* a held rider's cannon */

struct CnnAim {
    s16 pitch; /* the camera's m_angle_x */
    s16 scale; /* its m_input_scale */
    u8 on, held, bad;
};
static CnnAim s_aim[CNN_N];
static u32 s_cannon_others[CNN_N]; /* by slot: unique_id of the cannon that other player rides (coop_cannon_pre) */
static u32 s_cannon_helds[CNN_N];  /* the cannon shown for that held other */
static s16 s_camera_keep;   /* our camera's pitch, while the other's shot reads its own */
static u8 s_camera_set;
static u8 s_busy_n;
static s16 s_shot_yaw[CNN_N], s_shot_pitch[CNN_N]; /* each slot's last shot: the barrel's yaw and pitch */
static u8 s_shot_set[CNN_N];

static int coop_cannon_aid(int slot) { return slot == 0 ? coop_get_local_aid() : coop_puppet_to_aid(slot); }
/* p is another player of the session: its slot, else 0 */
static int coop_cannon_slot(const daPly_c *p) {
    int s;
    for (s = 1; s < CNN_N; s++)
        if (p != 0 && g_players[s] == p && coop_sync_has_slot(s))
            return s;
    return 0;
}
/* inside a cannon: st_cannon before the shot (is_inside_of_cannon also counts
   step 3, the wing cap's flight out) */
static int coop_cannon_riding(daPly_c *p) {
    return (u32)p->m_state == (u32)&st_cannon && p->m_state_step < 2;
}
/* the held other's truths: inside a cannon, at its step (-1: not) */
static int coop_cannon_truth_in(int slot, FxVec3 *at) {
    u8 step;
    if (coop_held_truth(slot, at, &step) != (u32)&st_cannon || step >= 2)
        return -1;
    return step;
}

/* player_start_cannon_aim's set_inside_cannon_state: the aim starts (the camera's
   Init: m_angle_x = the rider's m_angle.x, m_input_scale 0) */
extern "C" void coop_cannon_inside(dCamera_c *cam, unsigned char no) {
    if (no < CNN_N && g_players[no] != 0) {
        CnnAim *a = &s_aim[no];
        a->on = 1;
        a->held = a->bad = 0;
        a->pitch = g_players[no]->m_angle.x;
        a->scale = 0;
        coop_log(151, coop_door_frame(), coop_cannon_aid(no) * 10, a->pitch);
    }
    cam->set_inside_cannon_state(no);
}

/* inside_cannon_state_main's pitch for slot s, one frame */
static void coop_cannon_aim_step(CnnAim *a, const PadInputState *c) {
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
extern "C" void coop_cannon_frame(const u8 *paused) {
    int s;
    for (s = 0; s < CNN_N; s++) {
        daPly_c *p = g_players[s];
        CnnAim *a = &s_aim[s];
        FxVec3 at;
        int in = p != 0 && (u32)p->m_state == (u32)&st_cannon && p->m_state_step == 1;
        if (!in && s != 0 && p != 0 && coop_cannon_truth_in(s, &at) == 1) {
            in = 1; /* held: from its truths, from 45 degrees */
            if (!a->on || !a->held) {
                a->on = a->held = 1;
                a->bad = 0;
                a->pitch = DEG(45);
                a->scale = 0;
                coop_log(151, coop_door_frame(), coop_cannon_aid(s) * 10 + 1, a->pitch);
            }
        }
        if (!in) {
            a->on = 0;
            continue;
        }
        if (!a->on || paused[s])
            continue;
        coop_cannon_aim_step(a, &g_controller_inputs[s]);
        if (s == 0 && g_camera != 0 && a->pitch != g_camera->m_angle_x) {
            if ((a->bad++ & 31) == 0)
                coop_log(150, coop_door_frame(), a->pitch, g_camera->m_angle_x);
            a->pitch = g_camera->m_angle_x; /* (ours: the camera's own) */
        }
    }
}

/* st_cannon_main's shot: its yaw (get_angle_to_camera), and for the other
   player its own pitch in the camera's m_angle_x until set_fly_state */
extern "C" short coop_cannon_yaw(int no) {
    if (coop_native_running() && g_camera != 0 && (u32)no < CNN_N) {
        if (no != 0) {
            s_camera_keep = g_camera->m_angle_x;
            s_camera_set = 1;
            g_camera->m_angle_x = s_aim[no].on ? s_aim[no].pitch : DEG(45); /* (none: the cannon's tilt) */
        }
        coop_log(152, coop_door_frame(), coop_cannon_aid(no), g_camera->m_angle_x);
    }
    {
        short yaw = get_angle_to_camera(no);
        if (g_camera != 0 && (u32)no < CNN_N) { /* the barrel at the shot, for the stowing */
            s_shot_yaw[no] = (s16)(yaw + DEG(180));
            s_shot_pitch[no] = (s16)(DEG(90) - g_camera->m_angle_x);
            s_shot_set[no] = 1;
        }
        return yaw;
    }
}
extern "C" void coop_cannon_fly(dCamera_c *cam, unsigned char no) {
    if (s_camera_set) {
        cam->m_angle_x = s_camera_keep;
        s_camera_set = 0;
    }
    cam->set_fly_state(no);
}

/* try_enter_cannon_state's is_flying: also no, the other player being inside a
   cannon this close (one rider per cannon) */
extern "C" int coop_cannon_busy(daPly_c *p) {
    int s;
    if (p->is_flying())
        return 1;
    if (!coop_native_running() || g_players[0] == 0)
        return 0;
    for (s = 0; s < CNN_N; s++) { /* every other player of the session */
        daPly_c *o = g_players[s];
        FxVec3 at;
        if (o == 0 || o == p || !coop_sync_has_slot(s))
            continue;
        if (coop_cannon_riding(o))
            at = o->m_pos;
        else if (s == 0 || coop_cannon_truth_in(s, &at) < 0)
            continue;
        if (vec3_horz_dist(&at, &p->m_pos) >= COOP_CNN_NEAR)
            continue;
        if ((s_busy_n++ & 31) == 0) /* (asked every frame of the touch) */
            coop_log(153, coop_door_frame(), coop_cannon_aid(p->m_player_no & 3), coop_cannon_aid(s));
        return 1;
    }
    return 0;
}

/* The class's Render (vtable slot 9): steps 5-7 drawn, the rest retail's */
typedef s32 (*CnnRenderFn)(daCnn_c *);
static CnnRenderFn s_cannon_render_original;
static s32 coop_cannon_render(daCnn_c *c) {
    if (c->m_state == 3 && c->m_load_step >= 5) {
        c->m_model.update_verts();
        c->m_model.render(0);
        return 1;
    }
    return s_cannon_render_original(c);
}
static void coop_cannon_hook(daCnn_c *c) { /* daCnn_c's vtable (ov098 .data, reloaded with it) */
    CnnRenderFn *vt = *(CnnRenderFn **)(void *)c;
    if (vt[9] != coop_cannon_render) {
        s_cannon_render_original = vt[9];
        vt[9] = coop_cannon_render;
    }
}
static void coop_cannon_phase(daCnn_c *c, int step) {
    c->m_load_step = (u8)step;
    c->m_timer = 0;
    coop_log(156, coop_door_frame(), (int)(c->unique_id & U16_MAX), step);
}
/* Steps 5-7, before the cannon's update (state_load then counts m_timer) */
static void coop_cannon_stow(daCnn_c *c) {
    int t;
    if (c->m_load_step == 4) { /* the shot: from the barrel as it was aimed */
        int no = c->m_player != 0 ? c->m_player->m_player_no : 0;
        if ((u32)no < CNN_N && s_shot_set[no]) {
            c->m_muzzle_pos.x = s_shot_pitch[no];
            c->m_muzzle_pos.y = s_shot_yaw[no];
            s_shot_set[no] = 0;
        } else {
            c->m_muzzle_pos.x = c->m_angle.x;
            c->m_muzzle_pos.y = (s16)(c->m_angle.y + DEG(90)); /* (step 3's yaw is the camera's + 0x4000) */
        }
        coop_cannon_phase(c, 5);
    }
    t = c->m_timer;
    if (c->m_load_step == 5) {
        int p0 = (s16)c->m_muzzle_pos.x;
        c->m_angle.x = (s16)(t >= 16 ? 0 : p0 - p0 * t / 16);
        c->m_angle.y = (s16)c->m_muzzle_pos.y;
        if (t < 26)
            return;
        coop_cannon_phase(c, 6);
        Audio::play_bank3(333, c->m_cam_space_pos);
        t = 0;
    }
    if (c->m_load_step == 6) {
        int y0 = (s16)c->m_muzzle_pos.y, d = (s16)(c->m_home_angle_y - y0);
        c->m_angle.x = 0;
        c->m_angle.y = (s16)(t >= 32 ? c->m_home_angle_y : y0 + d * t / 32);
        if (t < 42)
            return;
        coop_cannon_phase(c, 7);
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

/* Every cannon before its update (coop_sync_pre): stowed after a shot, the
   occupied one solid, and which one the other player rides */
extern "C" void coop_cannon_pre(dActor_c *a) {
    daCnn_c *c = (daCnn_c *)a;
    daPly_c *r;
    int run = coop_native_running(), solid, up;
    if (c->m_variant != 2)
        return;
    coop_cannon_hook(c);
    if (c->m_state == 3 && c->m_load_step >= 4)
        coop_cannon_stow(c);
    r = c->m_state == 3 ? c->m_player : 0;
    up = c->m_state == 3 && (c->m_load_step == 6 || (c->m_load_step == 5 && c->m_timer >= 16));
    solid = run && ((r != 0 && c->m_load_step >= 1 && c->m_load_step <= 3 && coop_cannon_riding(r) &&
                     !r->m_is_body_clsn_enabled) || up);
    if (run && coop_cannon_slot(r))
        s_cannon_others[coop_cannon_slot(r)] = c->unique_id;
    if (c->m_state == 3) {
        u32 f = solid ? c->md_cc_ac_c.flags & ~1u : c->md_cc_ac_c.flags | 1u; /* (retail: off in state 3) */
        if (f != c->md_cc_ac_c.flags)
            coop_log(154, coop_door_frame(), (int)(c->unique_id & U16_MAX), solid);
        c->md_cc_ac_c.flags = f;
        c->md_cc_ac_c.radius = solid ? FX32_CONST(160) : FX32_CONST(80);
    } else if (c->md_cc_ac_c.radius != FX32_CONST(80)) {
        c->md_cc_ac_c.radius = FX32_CONST(80);
    }
}

/* Draw cannon c risen at `at` (0: where it is), aimed by the other player */
static void coop_cannon_show(daCnn_c *c, const FxVec3 *at, int slot) {
    dExtSimpleModel_c *m = &c->m_model;
    ModelJoint *b = m->data.bones;
    VecFx32 t = m->mat4x3.t;
    u16 ry = b[0].rot_y, rx = b[1].rot_x;
    s32 tx = b[1].trans_x, ty = b[1].trans_y, tz = b[1].trans_z;
    s16 pitch = s_aim[slot].on ? s_aim[slot].pitch : DEG(45);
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
static daCnn_c *coop_cannon_by_id(u32 id) {
    dActor_c *a = id != 0 ? dActor_c::find_with_id(id) : 0;
    return a != 0 && a->actor_id_value == PROFILE_CANNON ? (daCnn_c *)a : 0;
}

/* daPly_c::render's coop_is_peer_in_stage for the other player: its cannon
   drawn first; 0 (not drawn) while held inside one */
extern "C" int coop_peer_settling(void); /* (coop_native/players.inc) */
extern "C" int coop_cannon_peer_gate(int slot, u8 levelId, s8 areaId) {
    daPly_c *q;
    daCnn_c *c;
    FxVec3 at;
    u32 *held;
    if (!coop_is_peer_in_stage(slot, levelId, areaId))
        return 0;
    /* a body not updated yet (spawned by the meeting after the update, a
       join): m_body_model_id is still 0, Mario's model, until its update
       sets it from its character (create_param); not drawn till then, nor
       before its owner's state reached it (coop_native/players.inc) */
    if (slot >= 1 && slot < CNN_N && (q = g_players[slot]) != 0 &&
        (q->m_body_model_id != (u8)q->create_param || coop_peer_settling()))
        return 0; /* (its shadow: coop_shadow_render_all) */
    if (slot < 1 || slot >= CNN_N || g_players[slot] == 0 || !coop_native_running())
        return 1;
    q = g_players[slot];
    held = &s_cannon_helds[slot];
    if (coop_cannon_riding(q)) {
        c = coop_cannon_by_id(s_cannon_others[slot]);
        if (c != 0 && c->m_state == 3 && c->m_load_step == 3 && c->m_player == q)
            coop_cannon_show(c, 0, slot);
        return 1;
    }
    if (coop_cannon_truth_in(slot, &at) < 0)
        return 1;
    c = coop_cannon_by_id(*held);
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
        coop_cannon_show(c, &c->m_spawn_pos, slot);
    return 0;
}

#if COOP_DEBUG_LEVEL >= 0
/* DEBUG (coop.h COOP_DEBUG_LEVEL): once per boot, our player in the castle with
   control for 30 frames, this console goes to that level (Whomp's Fortress 7:
   its cannon opened, the save's bit, kept if the game saves). Called with our
   player's update (coop_sync_pre). Log 157 0 from to. */
void coop_follow_to(int level);
void open_cannon_in_level(signed char level);
extern signed char g_current_sublevel;
static u8 s_debug_warp, s_debug_t;
extern "C" void coop_cannon_debug_warp(void) {
    daPly_c *p = g_players[0];
    int lv = (u8)g_current_sublevel;
    if (s_debug_warp || p == 0 || lv < 1 || lv > 5 || !p->has_control()) {
        s_debug_t = 0;
        return;
    }
    if (++s_debug_t < 30)
        return;
    s_debug_warp = 1;
    if (COOP_DEBUG_LEVEL == 7)
        open_cannon_in_level(7);
    coop_log(157, 0, lv, COOP_DEBUG_LEVEL);
    coop_follow_to(COOP_DEBUG_LEVEL);
}
#endif
