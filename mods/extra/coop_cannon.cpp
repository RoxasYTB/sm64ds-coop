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

   ---- No lockstep (COOP_NOLS, 1.4: WP-C) ----
   Each console runs only its own player; the others are puppets whose code
   never runs here (coop_world.h). So:
    - Who rides: a token per cannon, the level authority's to grant (its own
      player at once). Our player touching a free cannon gets in at once when
      we are the authority and it is final (coop_world_auth_final: picked
      with every member's frames known), or when no other player is near it
      here (none can be there within the link's delay); else we ask (CNN_REQ),
      it stays out till the grant (CNN_GRANT, every console keeps whose it is)
      and gets in at its next touch. A grant our player did not use goes back
      (CNN_FREE). Two grants of one cannon (two authorities for a moment, as
      when a member comes into the level: a pick made before the others'
      frames are known is itself): the earlier by the level clock holds, the
      same on every console. Neither such authority takes a cannon at once
      with another player near, so the two grants are settled before either
      player gets in. A puppet inside a
      cannon by its truth keeps it full too (a member who came after the
      grant). coop_cannon_busy is the gate (try_enter_cannon_state's).
      Nothing waits for room in the core's queue: a lost CNN_REQ goes again
      (45 frames), a lost GRANT with the next REQ, a lost FREE ends here when
      its holder is not seen at its cannon for 90 frames (CNN_HOLD_LOST), a
      lost SHOT by its rider's truth; only a wall's CNN_WALL is kept (two).
    - Its ride on the other consoles: driven from its truth (st_cannon, its
      step, where it sits: 208 above its cannon), no bytes added. A puppet
      inside a cannon here by its truth starts that cannon's ride as its own
      steps 8-11, which state_load leaves alone (no case, no rider pinned:
      the puppet shows its truth, hidden by coop_cannon_peer_gate):
        8   rise to its spawn height (from where its truth says it is), quake
        9   turn to its aim's start, 10 tilt to 45 degrees (retail's steps 0-2)
        11  aimed as its rider aims: yaw from its record (get_angle_to_camera),
            pitch run here from its pad (coop_cannon_frame) and set by its
            console's CNN_AIM (every 8 frames it moves, once a second else)
      Its shot (its truth's step 2, or CNN_SHOT with its aim then, first of
      the two) stows it (steps 5-7, from that aim) with retail's launch sound
      here. A rider gone with no shot (left, its session over) stows it too.
      Solid from step 9 (risen): the others bump off it. Coop_cannon_pre is
      the driver, before the cannon's update.
    - The aim and the shot are the rider's console's (its own camera); the
      flight is its truth.
    - A wall the shot breaks (BK_KABE00/01 of Whomp's Fortress, its only
      on_hit_by_cannon_blasted_char, vtable slot 26 hooked once a level)
      goes out (CNN_WALL on its id): every console breaks its copy with the
      puppet as the char (its sound, its pieces, BK_KABE00's star). That part
      is WF's level package, in WF's overlay (coop_lv07_cannon: its class for
      the two walls, its frame; CORE-API.md §10), the rest is resident.
    - The lid (CANNON_SHUTTER): the cannon's save bit comes from the shared
      save words (coop_flags.cpp) a while after the Bob-omb Buddy opened it
      on its talker's console; a lid still closed here then opens (its own
      slide, its sound). Retail lids read the bit only at their spawn.
   The events are COOP_WEV_CLASS ones (coop_world/w_cannon.inc's class
   lines for CANNON, BK_KABE00, BK_KABE01). g_coop_cnn_st: lab counters.

   Log 150 F emulated real (our pitch run here differs from our camera),
   151 F aid*10+held pitch0 (an aim starts), 152 F aid pitch (a shot's
   pitch: compare the two consoles), 153 F aid otherAid (entry refused;
   no lockstep: why, 1 full by a truth, 2 another's token, 3 asked),
   154 F cannon on (solid), 156 F cannon step (stowing: a phase starts),
   266 F (code & 15)*10+aid wid (one of ours out: REQ 0x, GRANT 1x, FREE 2x, AIM 3x, SHOT 4x,
   WALL 8x; in: 100 more), 267 F wid how (a ride: a puppet's starts at step*10+slot, ends at
   90+how*100+slot (how 0 no shot, 1 its truth's, 2 its CNN_SHOT); 80: ours starts),
   268 F wid aid (a wall broken by a shot: out aid, in 10+aid; 99: a lid opened by the bit). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX /* (word for word as coop_native.cpp: coop_cannon_seed) */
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
#if COOP_NOLS
#include "coop_world.h"
#include "game/actors/object/cannon_shutter.h"
#include "game/actors/object/fortress_wall.h"
#include "game/actors/object/fish.h" /* (the fish's schools: their levels' packages, at the end) */
#include "engine/file/shared_file_ref.h"
#include "game/stage/area_ids.h"
#include "nitro/mi/mi_memory_ops.h"
#include "audio/sound_ids.h"
#include "engine/math/course_random.h"
#include "engine/math/matrix_stack.h"
#include "game/actors/enemy/snufit.h" /* (the Snufits: their levels' packages, at the end) */
#include "game/actors/enemy/skeeter.h" /* (the Skeeters: their levels' packages, at the end) */
#include "game/actor/enemy_defeat_ids.h" /* (a dying Skeeter's copy: ENEMY_DEATH_NONE) */
extern daMenbo_c::state_fn s_idle_state[2], s_patrol_state[2], s_water_rest_state[2], s_water_chase_state[2]; /* (skeeter.cpp's) */
#include "game/actors/enemy/bill_blaster.h" /* (the Bill Blasters: WF's walls' package, DDD's Skeeters') */
#include "game/actors/enemy/bullet_bill.h"
#endif

#pragma thumb on /* (as the world core: half the bytes; nothing here is hot) */

#if COOP_NOLS
/* (B 27/12, DESYNC.md's BoB rows: the water bombs a player meets on the way to the Chomp are the water bomb
   cannons', WATERBOMB 3, each console's own) A water bomb cannon (variant 0, 1) draws its next aim (pick_next_aim:
   a pitch and a yaw) as it turns to it after each shot; from the frame's stream (coop_sync_rng) the consoles,
   a few frames apart, drew two aims. Here, at each of its updates (coop_sync_own_run, its stream its own then:
   coop_sync_rng's, put back at the next actor), its stream is seeded by its id and its aim now: an aim it
   reached, its last one; at its first update, its rest (45 degrees, its home's yaw), init's aim drawn again so
   (pad_17e: its mark). So each one aims the same way on every console, shot after shot, and its bombs fly
   alike (each its own, a few frames apart). One who comes once it shot: the authority's snapshot (coop_cannon_take). */
#pragma section ITCM begin /* (no heap: the ITCM's autoload source lies under the .bss; not hot) */
extern "C" void coop_cannon_seed(dActor_c *a) {
    daCnn_c *c = (daCnn_c *)a;
    u32 b = c->pad_17e[0] == 0 ? (u32)(u16)DEG(45) | (u32)(u16)c->m_home_angle_y << 16
                               : (u32)(u16)c->m_target_pitch | (u32)(u16)c->m_target_angle_y << 16;
    g_actor_rng.value = (int)coop_world_seed((u16)a->m_death_table_id, b);
    if (c->pad_17e[0] == 0) {
        c->pad_17e[0] = 1;
        if (c->m_variant != 2) /* (the player cannon draws no aim) */
            c->pick_next_aim();
    }
}
/* (B 27/12, the coordinator 19:59) A member who comes to the level once a cannon shot finds it at its first aim. So
   the level's authority sends each water bomb cannon's aim, state and count (its class line, classes.inc: 6 bytes;
   never the player cannon's, variant 2: want); its copy takes them, and from the first snapshot it shoots the same
   way at the same time; its next aims, drawn from its id and that aim (coop_cannon_seed), are the authority's. In
   step (its state, its count within 2 of the authority's, the link's 2 frames a snapshot's age), its own count goes
   on: its shot at its own 60, at the authority's frame give or take 2 (the coordinator 27/12 22:5x: ±16 before). Out
   of step, both firing, the count never crosses the shot frame: the authority's shot gone and not ours, ours at our
   next frame; ours gone and not the authority's, ours left as it is (none skipped, none twice). */
#define CNN_STATE_FIRE 1 /* (cannon.cpp's STATE_FIRE: m_timer counts the shot down from CNN_FIRE_FRAMES) */
#define CNN_SHOT_FRAME 60 /* (cannon.cpp's: the ball out when m_timer, just counted down, is 60) */
extern "C" int coop_cannon_want(const dActor_c *a) { return ((const daCnn_c *)a)->m_variant != 2; }
extern "C" void coop_cannon_put(const dActor_c *a, u8 *d) {
    const daCnn_c *c = (const daCnn_c *)a;
    d[0] = (u8)c->m_target_pitch;
    d[1] = (u8)((u16)c->m_target_pitch >> 8);
    d[2] = (u8)c->m_target_angle_y;
    d[3] = (u8)((u16)c->m_target_angle_y >> 8);
    d[4] = (u8)c->m_state;
    d[5] = (u8)(c->m_timer > 255 ? 255 : c->m_timer);
}
extern "C" void coop_cannon_take(dActor_c *a, const u8 *d, s32 age) {
    daCnn_c *c = (daCnn_c *)a;
    s32 t = d[5] - age;
    if (c->m_variant == 2)
        return;
    c->pad_17e[0] = 1; /* (its first aim not drawn here: coop_cannon_seed) */
    c->m_target_pitch = (s16)(d[0] | d[1] << 8);
    c->m_target_angle_y = (s16)(d[2] | d[3] << 8);
    if (d[4] == c->m_state) {
        if (d[4] != CNN_STATE_FIRE || (u32)(c->m_timer - t + 2) <= 4)
            return; /* (in step: its own count goes on) */
        if ((c->m_timer > CNN_SHOT_FRAME) != (t > CNN_SHOT_FRAME)) { /* (the shot frame between them: never crossed) */
            if (c->m_timer <= CNN_SHOT_FRAME)
                return; /* (ours went first: the next one is in step) */
            t = CNN_SHOT_FRAME + 1; /* (theirs went, not ours: ours at our next frame) */
        }
    }
    c->m_state = d[4];
    c->m_timer = t < 0 ? 0 : t;
    if (d[4] == CNN_STATE_FIRE) { /* (the authority's barrel on its aim: so is ours) */
        c->m_prev_angle.x = c->m_angle.x = c->m_target_pitch;
        c->m_prev_angle.y = c->m_angle.y = c->m_target_angle_y;
    }
}
#pragma section ITCM end
#endif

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
#if !COOP_NOLS
static u32 s_cannon_others[CNN_N]; /* by slot: unique_id of the cannon that other player rides (coop_cannon_pre) */
static u32 s_cannon_helds[CNN_N];  /* the cannon shown for that held other */
#endif
static s16 s_camera_keep;   /* our camera's pitch, while the other's shot reads its own */
static u8 s_camera_set;
static u8 s_busy_n;
static s16 s_shot_yaw[CNN_N], s_shot_pitch[CNN_N]; /* each slot's last shot: the barrel's yaw and pitch */
static u8 s_shot_set[CNN_N];

static int coop_cannon_aid(int slot) { return slot == 0 ? coop_get_local_aid() : coop_puppet_to_aid(slot); }
#if !COOP_NOLS
/* p is another player of the session: its slot, else 0 */
static int coop_cannon_slot(const daPly_c *p) {
    int s;
    for (s = 1; s < CNN_N; s++)
        if (p != 0 && g_players[s] == p && coop_sync_has_slot(s))
            return s;
    return 0;
}
#endif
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

#if COOP_NOLS
/* ---- no lockstep: the token, a puppet's ride (the header's last part) ---- */
extern "C" int is_cannon_open_in_cur_level(void);
extern "C" unsigned int sound_play_bank3_2_d(unsigned int);
extern signed char g_current_sublevel;
#define CNN_REQ   0x30 /* COOP_WEV_CLASS codes on the cannon's id: arg[1] the aid asking */
#define CNN_GRANT 0x31 /* arg[1] the aid it is granted to, arg[2..3] the level clock then (low bits) */
#define CNN_FREE  0x32 /* arg[1] the aid giving it back */
#define CNN_AIM   0x33 /* arg[1] the rider's aid, arg[2..3] its pitch (its camera's m_angle_x), arg[4..5] its yaw */
#define CNN_SHOT  0x34 /* the same, at its shot (the token goes with it) */
#define CNN_WALL  0x38 /* (on a BK_KABE's id) arg[1] the aid whose shot broke it */
#define CNN_TOKS 4           /* cannons followed in a level */
#define CNN_HOLD_LOST 90     /* frames: a holder not seen at its cannon this long loses it here (its FREE lost) */
#define CNN_SEEN 64          /* frames: no player cannon updated this long, none in the level (no lid, no walls) */
#define CNN_ASK_AGAIN 45     /* frames: a CNN_REQ with no answer goes again */
#define CNN_GRANT_USE 30     /* frames: a grant of ours our player did not take goes back */
#define CNN_AIM_GAP 8        /* frames between two of our CNN_AIM while it moves */
#define CNN_AIM_AGAIN 30     /* ...and while it does not (a member who came) */
#define CNN_AIM_MOVE 0x100   /* (1.4 degrees) */
#define CNN_SHOT_FRESH 60    /* frames a CNN_SHOT stands for its rider (no new ride of its from a late truth) */
#define CNN_ALONE (1500 << 12) /* no other player this near the cannon here: ours at once */
#define CNN_RIDE_UP FX32_CONST(208) /* a rider sits this far above its cannon (state_load) */
#define CNN_STEP_RISE 8      /* a puppet's ride: state_load has no case for these */
#define CNN_STEP_TURN 9
#define CNN_STEP_TILT 10
#define CNN_STEP_AIM 11
#define CNN_WALL_SLOT 26     /* dActor_c::on_hit_by_cannon_blasted_char's vtable slot */
/* lab counters (debug builds, /api/mem at its xMAP address): 0 REQ out 1 GRANT out 2 GRANT in 3 FREE out
   4 AIM out 5 SHOT out 6 events in 7 puppet rides started 8 ended by its truth 9 by CNN_SHOT 10 ended with
   no shot 11 our player kept out 12 walls out 13 walls played 14 lids opened by the bit 15 two grants of one
   (COOP_STATS: not in release builds nor in the lean ones the heap is measured on) */
#if COOP_STATS
#define CNN_ST(i) (g_coop_cnn_st[i]++)
extern "C" u32 g_coop_cnn_st[16];
u32 g_coop_cnn_st[16];
#else
#define CNN_ST(i) ((void)0)
#endif
/* Resident state, all of it zero at the boot (.bss, 76 bytes): the frame stamps are our
   session frames (s_cnn.f, never 0), 0 is none, their age is (u16)(f - stamp) */
struct CnnTok {
    u16 wid;   /* the cannon's (COOP_WID_NONE: unused) */
    u8 tok;    /* the aid it is granted to (COOP_AID_NONE: free) */
    u8 pad;
    u16 at;    /* the level clock it was granted at (its low bits: the earlier grant holds) */
    u16 stamp; /* free: our CNN_REQ's; ours: the grant's, our player not in yet (0: in);
                  another's: when its holder was last seen at it (its grant, its ride here) */
};
static struct {
    CnnTok t[CNN_TOKS];
    daCnn_c *now;    /* the cannon updating now (coop_cannon_pre) */
    u16 f;           /* our session frames (the stamps' clock) */
    u16 mine;        /* the cannon our player rides (COOP_WID_NONE) */
    s16 aimP;        /* our pitch as last sent */
    u16 aimF;
    u16 seenF;       /* a player cannon's last update (coop_cannon_pre) */
    u16 shotF[CNN_N];               /* by slot: its CNN_SHOT's stamp (0: none) */
    s16 shotP[CNN_N], shotY[CNN_N]; /* its aim then (camera pitch, yaw) */
    u8 lvl;          /* g_current_sublevel + 2, the one t[] is of (0: none yet, the boot's zeros) */
    u8 open;         /* the level's cannon open in the save, as last seen */
    u8 hid;          /* by slot (bit): not drawn, inside a cannon by its truth (coop_cannon_peer_gate) */
    u8 pad;
} s_cnn;
#define CNN_AGE(st) ((u16)(s_cnn.f - (st)))

static void cnn_put16(u8 *d, u32 v) { d[0] = (u8)v; d[1] = (u8)(v >> 8); }
static s32 cnn_get16(const u8 *d) { return (s16)(u16)(d[0] | d[1] << 8); }
/* 0: the core's queue full, not sent (the token's go again by themselves: the asker asks again,
   a lost FREE ends by CNN_HOLD_LOST, a lost SHOT by the truth; a wall's: cnn_frame again) */
static int cnn_send(CoopWid w, int code, int aid, u32 v1, u32 v2) {
    CoopWorldEv e;
    MI_CpuClear8(&e, sizeof(e));
    e.type = COOP_WEV_CLASS;
    e.wid = w;
    e.arg[0] = (u8)code;
    e.arg[1] = (u8)aid;
    cnn_put16(e.arg + 2, v1);
    cnn_put16(e.arg + 4, v2);
    coop_log(266, coop_door_frame(), (code & 15) * 10 + aid, w);
    return coop_world_send(&e);
}
static void cnn_free(CnnTok *t) {
    t->tok = COOP_AID_NONE;
    t->stamp = 0;
}
/* a new level: nothing followed */
static void cnn_level(void) {
    int k;
    if (s_cnn.lvl == (u8)(g_current_sublevel + 2))
        return;
    s_cnn.lvl = (u8)(g_current_sublevel + 2); /* (-1, none: 1) */
    for (k = 0; k < CNN_TOKS; k++) {
        s_cnn.t[k].wid = COOP_WID_NONE;
        cnn_free(&s_cnn.t[k]);
    }
    for (k = 0; k < CNN_N; k++)
        s_cnn.shotF[k] = 0;
    s_cnn.hid = 0;
    s_cnn.open = (u8)(is_cannon_open_in_cur_level() != 0);
    s_cnn.mine = COOP_WID_NONE;
    s_cnn.now = 0;
    s_cnn.seenF = 0;
}
/* cannon w's token (0: the table full) */
static CnnTok *cnn_tok(CoopWid w) {
    int k, n = -1;
    if (w == COOP_WID_NONE)
        return 0;
    cnn_level();
    for (k = 0; k < CNN_TOKS; k++) {
        if (s_cnn.t[k].wid == w)
            return &s_cnn.t[k];
        if (s_cnn.t[k].wid == COOP_WID_NONE && n < 0)
            n = k;
    }
    if (n < 0)
        return 0;
    MI_CpuClear8(&s_cnn.t[n], sizeof(CnnTok));
    s_cnn.t[n].wid = w;
    cnn_free(&s_cnn.t[n]);
    return &s_cnn.t[n];
}
static void cnn_grant(CoopWid w, CnnTok *t, int aid) {
    t->tok = (u8)aid;
    t->at = (u16)coop_world_clock();
    t->stamp = s_cnn.f; /* (ours: not in yet; another's: seen now) */
    cnn_send(w, CNN_GRANT, aid, t->at, 0);
    CNN_ST(1);
}
/* a puppet inside cannon c by its truth (its step: 0 going up, 1 aiming): its slot, else 0 */
static int cnn_truth_rider(const daCnn_c *c, u8 *step, FxVec3 *at) {
    int s;
    for (s = 1; s < CNN_N; s++) {
        int k;
        if (g_players[s] == 0 || !coop_sync_has_slot(s))
            continue;
        k = coop_cannon_truth_in(s, at);
        if (k >= 0 && vec3_horz_dist(at, &c->m_spawn_pos) < COOP_CNN_NEAR) {
            *step = (u8)k;
            return s;
        }
    }
    return 0;
}
/* another member's player near cannon c here (it might reach it within the link's delay) */
static int cnn_others_near(const daCnn_c *c) {
    int a, me = coop_world_me();
    u32 m = coop_world_members();
    for (a = 0; a < 4; a++) {
        const daPly_c *p;
        if (a == me || !((m >> a) & 1) || (p = coop_world_player(a)) == 0)
            continue;
        if (vec3_dist(&p->m_pos, &c->m_spawn_pos) < CNN_ALONE)
            return 1;
    }
    return 0;
}
/* aid's puppet's slot (0: none) */
static int cnn_slot_of(int aid) {
    int s;
    daPly_c *p = coop_world_player(aid);
    for (s = 1; s < CNN_N; s++)
        if (p != 0 && g_players[s] == p && coop_sync_has_slot(s))
            return s;
    return 0;
}
static int cnn_shot_fresh(int s) { return (u32)s < CNN_N && s_cnn.shotF[s] != 0 && CNN_AGE(s_cnn.shotF[s]) < CNN_SHOT_FRESH; }
#endif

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

/* inside_cannon_state_main's pitch for slot s, one frame (Thumb like the rest: its two FX_MULs call _ll_mul, for
   three riders at most a frame) */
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
#if COOP_NOLS
static void cnn_frame(void);
#endif
extern "C" void coop_cannon_frame(const u8 *paused) {
    int s;
    for (s = 0; s < CNN_N; s++) {
        daPly_c *p = g_players[s];
        CnnAim *a = &s_aim[s];
        FxVec3 at;
        int in = p != 0 && (u32)p->m_state == (u32)&st_cannon && p->m_state_step == 1 && (!COOP_NOLS || s == 0);
        if (!in && s != 0 && p != 0 && coop_cannon_truth_in(s, &at) == 1) { /* (no lockstep: a puppet's, always) */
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
#if COOP_NOLS
    cnn_frame();
#endif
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
#if COOP_NOLS
            if (no == 0 && coop_world_on() && s_cnn.mine != COOP_WID_NONE) { /* our shot: its aim out, the token with it */
                CnnTok *t = cnn_tok(s_cnn.mine);
                cnn_send(s_cnn.mine, CNN_SHOT, coop_world_me(), (u16)g_camera->m_angle_x, (u16)yaw);
                CNN_ST(5);
                if (t != 0 && t->tok == coop_world_me())
                    cnn_free(t);
                s_cnn.mine = COOP_WID_NONE;
            }
#endif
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
#if COOP_NOLS
/* the cannon whose touch asks (state_wait_for_rider, in its update: coop_cannon_pre's), else the nearest waiting one */
static daCnn_c *cnn_asking(const daPly_c *p) {
    dActor_c *e = 0;
    daCnn_c *c = s_cnn.now;
    if (c != 0 && c->m_variant == 2 && c->m_state == 2 && c->md_cc_ac_c.other_owner == p->unique_id)
        return c;
    while ((e = dActor_c::find_with_actor_id(PROFILE_CANNON, e)) != 0) {
        c = (daCnn_c *)e;
        if (c->m_variant == 2 && c->m_state == 2 && vec3_horz_dist(&c->m_pos, &p->m_pos) < COOP_CNN_NEAR)
            return c;
    }
    return 0;
}
static int cnn_kept_out(const daPly_c *p, int why) {
    CNN_ST(11);
    if ((s_busy_n++ & 31) == 0) /* (asked every frame of the touch) */
        coop_log(153, coop_door_frame(), coop_cannon_aid(p->m_player_no & 3), why);
    return 1;
}
#endif
extern "C" int coop_cannon_busy(daPly_c *p) {
    int s;
    if (p->is_flying())
        return 1;
    if (!coop_native_running() || g_players[0] == 0)
        return 0;
#if COOP_NOLS
    if (p != g_players[0])
        return 1; /* a puppet: its console's to decide (its ride comes here as its truth) */
    if (coop_world_on()) {
        daCnn_c *c = cnn_asking(p);
        CoopWid w = c != 0 ? coop_world_wid(c) : COOP_WID_NONE;
        CnnTok *t = cnn_tok(w);
        int me = coop_world_me();
        u8 step;
        FxVec3 at;
        if (t == 0)
            return 0; /* (not one of the level's: as alone) */
        if (cnn_truth_rider(c, &step, &at))
            return cnn_kept_out(p, 1); /* full: a puppet inside by its truth */
        if (t->tok == me)
            return 0; /* granted: in */
        if (t->tok != COOP_AID_NONE)
            return cnn_kept_out(p, 2);
        if ((coop_world_am_authority() && coop_world_auth_final()) || !cnn_others_near(c)) {
            cnn_grant(w, t, me); /* ours at once: the (final) authority's own, or nobody else near */
            return 0;
        }
        if (t->stamp == 0 || CNN_AGE(t->stamp) > CNN_ASK_AGAIN) { /* the authority's to say */
            t->stamp = s_cnn.f;
            cnn_send(w, CNN_REQ, me, 0, 0);
            CNN_ST(0);
        }
        return cnn_kept_out(p, 3);
    }
    (void)s;
    return 0;
#else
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
#endif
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

#if COOP_NOLS
/* ---- no lockstep: a puppet's ride on our copy of its cannon (steps 8-11) ---- */
/* the puppet cannon c carries in such a ride: its slot (0: gone) */
static int cnn_ride_slot(const daCnn_c *c) {
    int s;
    for (s = 1; s < CNN_N; s++)
        if (c->m_player != 0 && g_players[s] == c->m_player && coop_sync_has_slot(s))
            return s;
    return 0;
}
/* back in its hole at once, waiting (as coop_cannon_stow's end) */
static void cnn_stow_now(daCnn_c *c) {
    c->m_state = 2;
    c->md_cc_ac_c.flags &= ~1;
    c->m_pos.y = c->m_spawn_pos.y - FX32_CONST(400);
    c->m_angle.x = 0;
    c->m_angle.y = c->m_home_angle_y;
    c->m_prev_angle.y = c->m_angle.y;
    c->m_player = 0;
}
/* slot s's truth inside cannon c: it starts its ride here (its truth's step: 0 the cannon going up, 1 aiming) */
static void cnn_ride_start(daCnn_c *c, int s, int step, const FxVec3 *at) {
    s32 y = at->y - CNN_RIDE_UP, lo = c->m_spawn_pos.y - FX32_CONST(400);
    c->m_state = 3;
    c->m_player = g_players[s];
    c->md_cc_ac_c.flags |= 1; /* (as state_wait_for_rider takes its rider) */
    c->m_timer = 0;
    c->m_angle.x = 0;
    c->m_angle.y = c->m_home_angle_y;
    c->m_pos.y = c->m_spawn_pos.y;
    if (step == 0 && y < c->m_spawn_pos.y) { /* still going up there: from where it is */
        c->m_pos.y = y < lo ? lo : y;
        c->m_load_step = CNN_STEP_RISE;
        Audio::play_bank3(NCS_SE_SCT_THO_SET0, c->m_cam_space_pos);
    } else if (step == 0) { /* risen there: turning (its rider faces as it does) */
        c->m_angle.y = g_players[s]->m_angle.y;
        c->m_load_step = CNN_STEP_TURN;
    } else { /* aiming there already (we came later) */
        c->m_angle.x = DEG(45);
        c->m_angle.y = c->m_target_angle_y;
        c->m_load_step = CNN_STEP_AIM;
    }
    CNN_ST(7);
    coop_log(267, coop_door_frame(), coop_world_wid(c), c->m_load_step * 10 + s);
}
/* its ride over (how: 0 no shot, 1 its truth's shot, 2 its CNN_SHOT): stowed from where it aims */
static void cnn_ride_end(daCnn_c *c, int s, int how) {
    CnnTok *t = cnn_tok(coop_world_wid(c));
    if (t != 0 && s != 0 && t->tok == coop_cannon_aid(s))
        t->tok = COOP_AID_NONE;
    CNN_ST(how == 0 ? 10 : how == 1 ? 8 : 9);
    coop_log(267, coop_door_frame(), coop_world_wid(c), 90 + how * 100 + s);
    if (how == 0 && c->m_load_step < CNN_STEP_AIM) {
        cnn_stow_now(c); /* (left before it aimed: no barrel to bring down) */
        return;
    }
    if (how != 0 && cnn_shot_fresh(s)) { /* its aim at the shot */
        c->m_muzzle_pos.x = (s16)(DEG(90) - s_cnn.shotP[s]);
        c->m_muzzle_pos.y = (s16)(s_cnn.shotY[s] + DEG(180));
    } else {
        c->m_muzzle_pos.x = c->m_angle.x;
        c->m_muzzle_pos.y = c->m_angle.y;
    }
    c->m_pos.y = c->m_spawn_pos.y;
    coop_cannon_phase(c, 5);
    if (how != 0)
        Audio::play_bank3(NCS_SE_SCT_THO_LAUNCH, c->m_cam_space_pos); /* (its rider's st_cannon_main plays it there) */
}
/* one frame of slot s's ride (step: its truth's), before the update (state_load then counts m_timer) */
static void cnn_ride_step(daCnn_c *c, int s, int step) {
    int t = c->m_timer;
    if (step >= 1 && c->m_load_step < CNN_STEP_TILT) { /* its aim started there: risen at once */
        c->m_pos.y = c->m_spawn_pos.y;
        c->m_angle.x = DEG(45);
        c->m_angle.y = c->m_target_angle_y;
        coop_cannon_phase(c, CNN_STEP_AIM);
    }
    switch (c->m_load_step) {
    case CNN_STEP_RISE: /* retail's steps 0-2, as state_load plays them */
        c->m_pos.y += FX32_CONST(10);
        if (c->m_pos.y < c->m_spawn_pos.y)
            break;
        c->m_pos.y = c->m_spawn_pos.y;
        coop_cannon_phase(c, CNN_STEP_TURN);
        c->earthquake(c->m_pos, FX32_CONST(500));
        Audio::play_bank3(NCS_SE_SCT_THO_SET1, c->m_cam_space_pos);
        break;
    case CNN_STEP_TURN:
        if (t <= 10 || !approach_linear(c->m_angle.y, c->m_target_angle_y, 0x200))
            break;
        coop_cannon_phase(c, CNN_STEP_TILT);
        Audio::play_bank3(NCS_SE_SCT_THO_SET1_1, c->m_cam_space_pos);
        break;
    case CNN_STEP_TILT: /* (and then waits for its aim to start there) */
        if ((t <= 10 && step < 1) || !approach_linear(c->m_angle.x, (s16)DEG(45), 0x200) || step < 1)
            break;
        coop_cannon_phase(c, CNN_STEP_AIM);
        Audio::play_bank3(NCS_SE_SCT_THO_SET2, c->m_cam_space_pos);
        break;
    case CNN_STEP_AIM: /* aimed as its rider aims (the barrel as coop_cannon_show drew it) */
        c->m_angle.x = (s16)(DEG(90) - (s_aim[s].on ? s_aim[s].pitch : DEG(45)));
        c->m_angle.y = (s16)(get_angle_to_camera(s) + DEG(180));
        break;
    }
}
/* Before cannon c's update, in a session: our own ride noted, a puppet's ride run */
/* slot s's puppet at cannon c by its truth: the token of its aid here stays */
static void cnn_seen(daCnn_c *c, int s) {
    CnnTok *t = cnn_tok(coop_world_wid(c));
    if (t != 0 && t->tok == coop_cannon_aid(s))
        t->stamp = s_cnn.f;
}
static void cnn_pre(daCnn_c *c) {
    u8 step;
    FxVec3 at;
    int s;
    daPly_c *p = g_players[0];
    if (c->m_state == 3 && c->m_load_step < 4) {
        if (p != 0 && c->m_player == p && coop_cannon_riding(p)) { /* ours: its token ours, till the shot */
            CoopWid w = coop_world_wid(c);
            CnnTok *t = cnn_tok(w);
            if (s_cnn.mine != w)
                coop_log(267, coop_door_frame(), w, 80); /* (our own ride starts) */
            s_cnn.mine = w;
            if (t != 0) {
                t->tok = (u8)coop_world_me(); /* (in: whoever it was granted to here, it is ours by our ride) */
                t->stamp = 0;
            }
        }
        return; /* (one ride: a puppet inside too stays hidden) */
    }
    if (c->m_state == 3 && c->m_load_step >= CNN_STEP_RISE) { /* a puppet's ride */
        int rs = cnn_ride_slot(c);
        u32 st;
        if (rs == 0) {
            cnn_ride_end(c, 0, 0); /* (its player left the session) */
            return;
        }
        if (cnn_shot_fresh(rs)) {
            cnn_ride_end(c, rs, 2);
            return;
        }
        cnn_seen(c, rs);
        st = coop_held_truth(rs, &at, &step);
        if (st == (u32)&st_cannon && step == 255) /* (its step not known this frame) */
            step = vec3_horz_dist(&at, &c->m_spawn_pos) >= COOP_CNN_NEAR ? 2 : c->m_load_step >= CNN_STEP_AIM ? 1 : 0;
        if (st == (u32)&st_cannon && step < 2 && vec3_horz_dist(&at, &c->m_spawn_pos) < COOP_CNN_NEAR)
            cnn_ride_step(c, rs, step);
        else
            cnn_ride_end(c, rs, st == (u32)&st_cannon && step >= 2 ? 1 : 0);
        return;
    }
    s = cnn_truth_rider(c, &step, &at);
    if (s == 0 || cnn_shot_fresh(s))
        return;
    cnn_seen(c, s);
    if (c->m_state == 3) /* stowing after a shot: done at once */
        cnn_stow_now(c);
    cnn_ride_start(c, s, step, &at);
}
#endif

/* Every cannon before its update (coop_sync_pre): stowed after a shot, the
   occupied one solid, and which one the other player rides */
extern "C" void coop_cannon_pre(dActor_c *a) {
    daCnn_c *c = (daCnn_c *)a;
    daPly_c *r;
    int run = coop_native_running(), solid, up;
    if (c->m_variant != 2)
        return;
    coop_cannon_hook(c);
#if COOP_NOLS
    s_cnn.now = c;
    s_cnn.seenF = s_cnn.f;
    if (run && coop_world_on())
        cnn_pre(c);
    else if (!coop_world_on() && c->m_state == 3 && c->m_load_step >= CNN_STEP_RISE)
        cnn_ride_end(c, 0, 0); /* (x157) a puppet's ride, its session over with its console (2P: the world off at
            once, coop_world.cpp's frame, so cnn_pre never saw its rider gone): stowed as its player gone. Steps 8-11
            are no case of state_load's: risen at its last aim for good, and a cannon past state 2 takes no one */
    if (c->m_state == 3 && c->m_load_step >= 4 && c->m_load_step < CNN_STEP_RISE)
        coop_cannon_stow(c);
    r = c->m_state == 3 ? c->m_player : 0;
    up = c->m_state == 3 && (c->m_load_step == 6 || (c->m_load_step == 5 && c->m_timer >= 16) ||
                             (c->m_load_step >= CNN_STEP_TURN && c->m_load_step <= CNN_STEP_AIM));
    solid = run && ((r != 0 && r == g_players[0] && c->m_load_step >= 1 && c->m_load_step <= 3 && coop_cannon_riding(r) &&
                     !r->m_is_body_clsn_enabled) || up);
#else
    if (c->m_state == 3 && c->m_load_step >= 4)
        coop_cannon_stow(c);
    r = c->m_state == 3 ? c->m_player : 0;
    up = c->m_state == 3 && (c->m_load_step == 6 || (c->m_load_step == 5 && c->m_timer >= 16));
    solid = run && ((r != 0 && c->m_load_step >= 1 && c->m_load_step <= 3 && coop_cannon_riding(r) &&
                     !r->m_is_body_clsn_enabled) || up);
    if (run && coop_cannon_slot(r))
        s_cannon_others[coop_cannon_slot(r)] = c->unique_id;
#endif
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

#if !COOP_NOLS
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
#endif

/* daPly_c::render's coop_is_peer_in_stage for the other player: its cannon
   drawn first; 0 (not drawn) while held inside one */
extern "C" int coop_peer_settling(int slot); /* (coop_native/players.inc) */
extern "C" int coop_cannon_peer_gate(int slot, u8 levelId, s8 areaId) {
    daPly_c *q;
    daCnn_c *c = 0;
    FxVec3 at;
#if !COOP_NOLS
    u32 *held;
#endif
    /* (one of our session's is in our level: his state, which says it too, comes a slice a packet at 3-4 players, up to a
       second after his body, whose shadow was alone on the ground till then) */
    if (!coop_sync_has_slot(slot) && !coop_is_peer_in_stage(slot, levelId, areaId))
        return 0;
    /* a body not updated yet (spawned by the meeting after the update, a
       join): m_body_model_id is still 0, Mario's model, until its update
       sets it from its character (create_param); not drawn till then, nor
       before its owner's state reached it (coop_native/players.inc) */
    if (slot >= 1 && slot < CNN_N && (q = g_players[slot]) != 0 &&
        (q->m_body_model_id != (u8)q->create_param || coop_peer_settling(slot)))
        return 0; /* (its shadow: coop_shadow_render_all) */
    if (slot < 1 || slot >= CNN_N || g_players[slot] == 0 || !coop_native_running())
        return 1;
#if COOP_NOLS
    { /* no lockstep: hidden while its truth is inside a cannon (that cannon shows its ride: cnn_pre) */
        u8 step;
        u32 st = coop_held_truth(slot, &at, &step);
        if (st != (u32)&st_cannon)
            s_cnn.hid &= (u8)~(1 << slot);
        else if (step != 255)
            s_cnn.hid = (u8)((s_cnn.hid & ~(1 << slot)) | (step < 2) << slot);
        (void)q; (void)c;
        return !((s_cnn.hid >> slot) & 1);
    }
#else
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
#endif
}

#if COOP_NOLS
/* ---- no lockstep: each session frame (coop_cannon_frame), before the stage ---- */
static void cnn_frame(void) {
    int k, me, open;
    u32 m;
    daPly_c *p = g_players[0];
    FxVec3 at;
    if (++s_cnn.f == 0)
        s_cnn.f = 1; /* (never 0: a stamp of 0 is none) */
    cnn_level();
    s_cnn.now = 0;
    if (!coop_world_on())
        return;
    me = coop_world_me();
    m = coop_world_members();
    for (k = 0; k < CNN_TOKS; k++) {
        CnnTok *t = &s_cnn.t[k];
        if (t->wid == COOP_WID_NONE)
            continue;
        if (t->tok == COOP_AID_NONE) {
            if (t->stamp != 0 && CNN_AGE(t->stamp) > 4 * CNN_ASK_AGAIN)
                t->stamp = 0;
        } else if (t->tok == me) {
            if (t->stamp != 0 && s_cnn.mine != t->wid && CNN_AGE(t->stamp) > CNN_GRANT_USE) {
                cnn_free(t); /* granted, not taken: back */
                cnn_send(t->wid, CNN_FREE, me, 0, 0);
                CNN_ST(3);
            }
        } else if (t->tok > 3 || !((m >> t->tok) & 1) || CNN_AGE(t->stamp) > CNN_HOLD_LOST)
            cnn_free(t); /* its holder left, or not seen at it since its grant (its FREE lost) */
    }
    if (s_cnn.mine != COOP_WID_NONE && (p == 0 || !coop_cannon_riding(p))) { /* our ride over with no shot */
        CnnTok *t = cnn_tok(s_cnn.mine);
        if (t != 0 && t->tok == me) {
            cnn_free(t);
            cnn_send(s_cnn.mine, CNN_FREE, me, 0, 0);
            CNN_ST(3);
        }
        s_cnn.mine = COOP_WID_NONE;
    }
    if (s_cnn.mine != COOP_WID_NONE && (u32)p->m_state == (u32)&st_cannon && p->m_state_step == 1 && g_camera != 0) {
        s16 pitch = g_camera->m_angle_x; /* our aim, out: its barrel there */
        u16 gap = CNN_AGE(s_cnn.aimF);
        int d = pitch - s_cnn.aimP;
        if (d < 0)
            d = -d;
        if ((d >= CNN_AIM_MOVE && gap >= CNN_AIM_GAP) || gap >= CNN_AIM_AGAIN) {
            s_cnn.aimP = pitch;
            s_cnn.aimF = s_cnn.f;
            cnn_send(s_cnn.mine, CNN_AIM, me, (u16)pitch, (u16)get_angle_to_camera(0));
            CNN_ST(4);
        }
    }
    for (k = 1; k < CNN_N; k++) /* a CNN_SHOT stands till its rider's truth is out of the cannon */
        if (s_cnn.shotF[k] != 0 && !cnn_shot_fresh(k) && coop_cannon_truth_in(k, &at) < 0)
            s_cnn.shotF[k] = 0;
    if (s_cnn.seenF == 0 || CNN_AGE(s_cnn.seenF) > CNN_SEEN)
        return; /* no player cannon here: no lid */
    open = is_cannon_open_in_cur_level() != 0; /* the lid: opened the frame the save bit comes here (retail's
        lids read it at their spawn only; the read is 24 bytes of code, so every frame) */
    if (open && !s_cnn.open) {
        dActor_c *e = 0;
        while ((e = dActor_c::find_with_actor_id(PROFILE_CANNON_SHUTTER, e)) != 0) {
            daObjCannonShutter_c *l = (daObjCannonShutter_c *)e;
            if (l->m_cannon_open || l->m_opening)
                continue;
            sound_play_bank3_2_d(NCS_SE_SCT_TAIHOUCAP_OPEN); /* (start_opening) */
            l->m_opening = 1;
            CNN_ST(14);
            coop_log(268, coop_door_frame(), coop_world_wid(e), 99);
        }
    }
    s_cnn.open = (u8)open;
}

/* ---- no lockstep: our COOP_WEV_CLASS events on a cannon in (coop_world/classes.inc's line) ---- */
extern "C" void coop_wpc_event(dActor_c *a, const CoopWorldEv *e) {
    daCnn_c *c = (daCnn_c *)a;
    CnnTok *t;
    int code, aid, me, s;
    if (e->type != COOP_WEV_CLASS || !coop_world_on())
        return;
    code = e->arg[0];
    aid = e->arg[1];
    me = coop_world_me();
    CNN_ST(6);
    coop_log(266, coop_door_frame(), 100 + (code & 15) * 10 + aid, e->wid);
    if (a->actor_id_value != PROFILE_CANNON || c->m_variant != 2 || (t = cnn_tok(e->wid)) == 0)
        return;
    s = cnn_slot_of(e->from);
    switch (code) {
    case CNN_REQ: /* the authority's to answer: whose it is */
        if (!coop_world_am_authority())
            break;
        if (t->tok == COOP_AID_NONE) {
            u8 step;
            FxVec3 at;
            int rs = cnn_truth_rider(c, &step, &at);
            if (s_cnn.mine == e->wid)
                t->tok = (u8)me;
            else if (rs != 0)
                t->tok = (u8)coop_cannon_aid(rs);
            if (t->tok == COOP_AID_NONE) {
                cnn_grant(e->wid, t, aid);
                break;
            }
            t->at = (u16)coop_world_clock();
            t->stamp = s_cnn.mine == e->wid ? 0 : s_cnn.f;
        }
        cnn_send(e->wid, CNN_GRANT, t->tok, t->at, 0);
        break;
    case CNN_GRANT: {
        u16 at = (u16)cnn_get16(e->arg + 2);
        CNN_ST(2);
        if (aid > 3)
            break;
        if (t->tok != COOP_AID_NONE && t->tok != aid) { /* two grants: the earlier holds, everywhere */
            CNN_ST(15);
            if (!((s16)(at - t->at) < 0 || (at == t->at && aid < t->tok)))
                break;
        } else if (t->tok == aid && (s16)(t->at - at) <= 0)
            at = t->at;
        t->tok = (u8)aid;
        t->at = at;
        t->stamp = aid == me && s_cnn.mine == e->wid ? 0 : s_cnn.f; /* ours: our player gets in at its next touch */
        break;
    }
    case CNN_FREE:
        if (t->tok == e->from)
            cnn_free(t);
        break;
    case CNN_AIM:
        if (s != 0) {
            CnnAim *m = &s_aim[s];
            m->pitch = (s16)cnn_get16(e->arg + 2);
            m->on = m->held = 1;
            m->bad = 0;
        }
        break;
    case CNN_SHOT:
        if (s != 0) {
            s_cnn.shotF[s] = s_cnn.f;
            s_cnn.shotP[s] = (s16)cnn_get16(e->arg + 2);
            s_cnn.shotY[s] = (s16)cnn_get16(e->arg + 4);
            if (c->m_state == 3 && c->m_load_step == 5 && c->m_timer < 4) { /* stowed by its truth just now: from this aim */
                c->m_muzzle_pos.x = (s16)(DEG(90) - s_cnn.shotP[s]);
                c->m_muzzle_pos.y = (s16)(s_cnn.shotY[s] + DEG(180));
            }
        }
        if (t->tok == e->from)
            cnn_free(t);
        break;
    }
}
/* ---- (WP-C 28/12, the coordinator 12:26, B's study 12:38) the Bill Blasters (BK_KILLER_DAI, bill_blaster.cpp: WF
   2, DDD 3, placed nowhere else). Each console's fired its own Bullet Bill (KILLER, param 0: no other code spawns
   one) once the one before was gone and its closest player, puppets too, stood 800-1500 before it, within 45
   degrees; each Bill chased its own console's closest player: two players near one saw two Bills. Born shared
   now. The launcher's class has no state: its decider is the nearest player's console, the one it fires at as a
   rule, where its Bill is born. The others' is born dead (DEAD: the call site writes in it, its unique id and
   its launcher) and the core makes their copy at its PLACE. A copy's born gives it its course (made with no
   rotation, its m_angle 0, put back over its m_prev_angle at its behavior's end) and its launcher both ways:
   the copy's wall test passes that launcher's own mesh, as its decider's Bill's does, and that launcher waits
   for the copy's end (find_with_id) as the decider's waits for its Bill. Born dead again only between the cone's
   first frame and the copy's coming, about one latency. Its place and course its decider's snapshots (the born
   water bombs' class), each console's chase between two. In both levels' overlays, no line of their own (WF's
   walls' package, DDD's Skeeters'): arena unchanged ---- */
#define COOP_BKD_PARTS(nn)                                                                                        \
    static void coop_lv##nn##_klr_born(dActor_c *a, dActor_c *parent, int made) {                               \
        if (!made)                                                                                                \
            return; /* (ours: the spawn's course; its launcher the call site's) */                                \
        a->m_angle.y = a->m_prev_angle.y;                                                                         \
        if (parent != 0 && parent->actor_id_value == PROFILE_BK_KILLER_DAI) {                                     \
            ((daObjBkKillerdai_c *)parent)->m_spawned_unique_id = a->unique_id;                                   \
            ((daKlr_c *)a)->m_launcher = parent;                                                                  \
        }                                                                                                         \
    }                                                                                                             \
    static CoopWorldClass s_lv##nn##_bkd_class = {PROFILE_BK_KILLER_DAI, 0, COOP_WCF_NEAREST, 0, 0, 0, 0};       \
    static CoopWorldClass s_lv##nn##_klr_class = {PROFILE_KILLER, COOP_WSNAP_POS, COOP_WCF_DYN,                  \
                                                  coop_world_put_pos, coop_world_take_pos, 0, 0};                 \
    static const CoopWorldClass *coop_lv##nn##_bkd_cls(u16 profile) {                                            \
        return profile == PROFILE_BK_KILLER_DAI ? &s_lv##nn##_bkd_class                                          \
               : profile == PROFILE_KILLER      ? &s_lv##nn##_klr_class                                          \
                                                : 0;                                                              \
    }                                                                                                             \
    static CoopWorldDyn s_lv##nn##_klr_dyn[] = {                                                                  \
            {PROFILE_KILLER, COOP_WDF_MAKE | COOP_WDF_DEAD | COOP_WDF_PLACE, 0, 0, coop_lv##nn##_klr_born, 0,     \
             0xffff, 0, 0, 0, 0, 0},                                                                              \
            {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};                                                                \
    static CoopLvTab s_lv##nn##_klr_tab = {s_lv##nn##_klr_dyn};
/* ---- no lockstep, Whomp's Fortress only: the walls a shot breaks, in WF's overlay (CORE-API.md §10:
   its CoopLvPkg's class for BK_KABE00/01 and its frame; out of WF none of it runs, nor exists) ---- */
extern CoopLvPkg coop_lv07_cannon; /* (coop_world/lv_pkgs.inc's line) */
#pragma section coop_lv07 begin /* (declared in coop_world.h) */
COOP_BKD_PARTS(07) /* (the Bill Blasters: their class, their Bills' line) */
typedef void (*CnnWallFn)(dActor_c *wall, dActor_c *other);
static u16 s_wall_w[2]; /* (its bss: 0 at each load) walls our shot broke whose CNN_WALL found the core's
                           queue full, their id + 1: again */
static u8 s_wall_f;
static int cnn_wall_broken(const dActor_c *a) {
    return a->should_be_killed || (a->actor_id_value == PROFILE_BK_KABE00 && ((const daObjBk_Kabe_c *)a)->m_broken);
}
static void cnn_wall_break(dActor_c *a, dActor_c *by) { /* (retail's, not through its vtable: ours is there) */
    ((daObjBk_Kabe_c *)a)->daObjBk_Kabe_c::on_hit_by_cannon_blasted_char(*by);
}
/* daObjBk_Kabe_c::on_hit_by_cannon_blasted_char (vtable slot 26): our player's shot broke it, out */
static void cnn_wall_hit(dActor_c *a, dActor_c *other) {
    int was = cnn_wall_broken(a);
    cnn_wall_break(a, other);
    if (!was && coop_world_on() && (void *)other == (void *)g_players[0]) {
        CoopWid w = coop_world_wid(a);
        if (w != COOP_WID_NONE) {
            if (!cnn_send(w, CNN_WALL, coop_world_me(), 0, 0)) /* (the queue full: its frame, again) */
                s_wall_w[s_wall_w[0] != 0] = (u16)(w + 1);
            CNN_ST(12);
            coop_log(268, coop_door_frame(), w, coop_world_me());
        }
    }
}
static void cnn_wall_hook(dActor_c *a) { /* (the class's vtable: ov079's .data, here only with WF) */
    CnnWallFn *vt = *(CnnWallFn **)(void *)a;
    if (vt[CNN_WALL_SLOT] != cnn_wall_hit)
        vt[CNN_WALL_SLOT] = cnn_wall_hit;
}
/* another's shot broke it: ours too, as its own hit does (its sound, its pieces, BK_KABE00's star).
   That star is born in the wall's update, once the secret's jingle is over, not in kill(): the wall takes the
   shooter's mark, so its update runs in that context and the star is the shooter's cinematic (the camera rule) */
static void cnn_wall_event(dActor_c *a, const CoopWorldEv *e) {
    daPly_c *by;
    if (e->type != COOP_WEV_CLASS || !coop_world_on() || e->arg[0] != CNN_WALL)
        return;
    CNN_ST(6);
    coop_log(266, coop_door_frame(), 100 + (CNN_WALL & 15) * 10 + e->arg[1], e->wid);
    by = e->arg[1] < 4 ? coop_world_player(e->arg[1]) : 0;
    if (cnn_wall_broken(a) || by == 0)
        return;
    COOP_ACTOR_CINE(a) = (u8)(e->arg[1] + 1);
    cnn_wall_break(a, (dActor_c *)by);
    CNN_ST(13);
    coop_log(268, coop_door_frame(), e->wid, 10 + e->arg[1]);
}
static CoopWorldClass s_wall_class = {PROFILE_BK_KABE00, 0, 0, 0, 0, cnn_wall_event, 0}; /* (not const) */
static const CoopWorldClass *cnn_wall_cls(u16 profile) {
    return profile == PROFILE_BK_KABE00 || profile == PROFILE_BK_KABE01 ? &s_wall_class : coop_lv07_bkd_cls(profile);
}
static void cnn_wall_frame(void) {
    int k;
    if (!coop_world_on())
        return;
    for (k = 0; k < 2; k++) /* our walls' CNN_WALL the core had no room for */
        if (s_wall_w[k] != 0 && cnn_send((CoopWid)(s_wall_w[k] - 1), CNN_WALL, coop_world_me(), 0, 0))
            s_wall_w[k] = 0;
    if ((++s_wall_f & 31) == 1) { /* the walls' hook (the vtable of both kinds) */
        dActor_c *e = dActor_c::find_with_actor_id(PROFILE_BK_KABE00, 0);
        if (e == 0)
            e = dActor_c::find_with_actor_id(PROFILE_BK_KABE01, 0);
        if (e != 0)
            cnn_wall_hook(e);
    }
}
CoopLvPkg coop_lv07_cannon = {COOP_LV_MAGIC, SUBLEVEL_BATTAN_KING_MAP, {0, 0, 0}, cnn_wall_cls, cnn_wall_frame, 0, 0, 0, 0, 0,
                             0, &s_lv07_klr_tab};
#pragma section coop_lv07 end

/* ---- (WP-C, the coordinator 28/12: the fish) A school (a FISH spawner's fish, born in play) comes
   out the same on every console (fish.cpp: its places and its draws from its spawner's place, 9f134ca), but at
   each console's own time: as a player comes near, so at each one's own entry, and again at a re-entry (its
   level loaded again: its schools new, the others' as old as their stay). The same fish swam at two places.
   Here, as a member comes into the level's session (every console sees it, a few frames apart), each school
   out goes and is born again: its spawner back to STATE_WAIT_SCHOOL_GONE (its fish go by themselves,
   is_spawner_idle; then retail's birth near a player). So every console's schools start again together. In each
   FISH level's overlay (JRB, DDD, THI's two islands, the aquarium, the castle's hall: below), its line 12 bytes,
   resident (coop_world/lv_pkgs.inc). ---- */
/* (WP-C 28/12, BOT-S3's DDD 6 in 2P on l42lean, the guest leading: a fish 1,070 apart, gaps up to 34.6 s and 66 s;
   the aquarium's 1,118 s) Their draws alike and their schools born again together are not enough: a reactive fish
   (no wanderer) swims to the nearest player and flees him as its console sees him, another's puppet a few frames
   late, and each console has its own births and ends of a school (5000 and 6000 from a player): the same fish took
   two ways. The authority streams them, one fish a record in turn (its level stream, 15 bytes): its place, facing
   and step (coop_world_put_pos), its name (its seed's low 24 bits, the same on every console: its birth's place,
   never drawn from after its birth for a reactive fish) and its state. The others take its place (eased, put at
   once when far: coop_world_take_pos) and its state, a new one from its start (its draws, the same everywhere). */
/* (WP-C 28/12, BOT-S5's THI 1 in 2P on l43lean, DESYNC.md:207: a player dead and back) As he came back, the other
   console's school out went, but only its fish near enough to a view to run their update (4264-4379 from the
   nearest player: gone; 4770 and 4778: stayed, still): a fish leaves at its own update, when it sees its spawner
   idle. Its spawner counted those two for good, waiting in STATE_WAIT_SCHOOL_GONE, no new school there: 3 fish on
   his screen alone for 36 s. So each fish of a school going (its spawner idle, or gone) leaves now, updated or not
   (its cleanup counts it out: its spawner, back to STATE_WAIT_FOR_PLAYER at its next update, makes the new one). */
/* (WP-C 28/12, BOT-S6's aquarium 1 in 4P on l46lean, DESYNC.md:344: its 80 reactive fish, one a block, and none in a
   block a snapshot left short: each one taken every 2.7 s at best. Between two, each console's own nearest player,
   its puppets a few frames late, took them two ways: 16 fish up to 785 apart for 1.0 to 2.2 s, most out of sight)
   Now 7 bytes a fish, two in a record, one in a block a snapshot fills: its name (16 bits of its seed; two fish of
   one name, the nearest to its place), its place's x and z (its y its birth's, the same everywhere: a fish never
   moves up or down), its facing (7 bits) and its flight (bit 0). */
/* (WP-C 28/12, BOT-S5's THI 1 in 4P on l46lean: the school of the spawner at (-5700, -3300, -1200), 2,800 to 3,200
   from the nearest player, at Wario's and Yoshi's and not at Mario's for 19.4 s) A spawner out of the logic's view
   (in 4P its reach 10/16 of retail's) neither makes its school nor ends it, and that view differs from one console
   to another at its edge. So in a session its spawners always run (`run`; not in the castle's hall: its fifty
   fish left to the view, for the castle's heap in 4P; in DDD since dead's water rings in OV090 gave its overlay
   room back, its 4P peak at an arrival measured by dead first: BOT-S3's 4P there on l47lean, a coming console out
   of memory for a water ring), their births (5000 from the nearest player) and ends (6000) from the players
   alone; and the fish of a school going leave at once, their own update run or not. Alone: retail's (but the
   spawners a session made run: they keep it till the level's next load). */
#define FSH_AWAY 1 /* (fish.cpp's STATE_WAIT_PLAYER_AWAY: its school out) */
#define FSH_GONE 2 /* (STATE_WAIT_SCHOOL_GONE: its fish go, then its birth again) */
#define FSH_IDLE 3 /* (fish.cpp's STATE_IDLE and STATE_FLEE: a reactive fish's) */
#define FSH_FLEE 4
#define FSH_REC 7 /* a fish's bytes in a record (two at most: COOP_WSNAP_MAX) */
#define FSH_REACTIVE(a) (((daFish_c *)(a))->m_is_spawner == 0 && ((daFish_c *)(a))->m_variant == 0)
#define FSH_NAME(a) ((u16)((u32)((daFish_c *)(a))->m_seed ^ (u32)((daFish_c *)(a))->m_seed >> 16))
#define FSH_ABS(v) ((v) < 0 ? -(v) : (v))
extern SharedFileRef *const s_fish_swim_animation_files[3]; /* (fish.cpp, resident .rodata) by model */
#define COOP_FSH_PKG(nn, lv, run)                                                                                 \
    static u32 coop_lv##nn##_fsh_mem; /* (its bss: 0 at each load) the members last frame */                     \
    static u16 coop_lv##nn##_fsh_turn; /* (bss) the reactive fish streamed in this round */                       \
    static void coop_lv##nn##_fsh_frame(void) {                                                                  \
        u32 m = coop_world_members(), add = m & ~coop_lv##nn##_fsh_mem & ~(1u << coop_world_me()), g = 0;         \
        dActor_c *a = 0, *sp;                                                                                     \
        coop_lv##nn##_fsh_mem = m;                                                                                \
        if (run ? (m & ~(1u << coop_world_me())) == 0 : add == 0) /* (alone: retail's; run 0: an arrival only,   \
            the body before `run`, G7a 28/12: not a byte more in the hall's overlay) */                           \
            return;                                                                                               \
        while ((a = dActor_c::find_with_actor_id(PROFILE_FISH, a)) != 0)                                          \
            if (((daFish_c *)a)->m_is_spawner != 0) {                                                             \
                if (run) /* (its births and ends from the players alone, never from a console's own view) */      \
                    a->m_flags &= ~(u32)(ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_NO_FORCE_THINK);                 \
                if ((!run || add != 0) && ((daFish_c *)a)->m_state == FSH_AWAY)                                   \
                    ((daFish_c *)a)->m_state = FSH_GONE;                                                          \
                if (run)                                                                                          \
                    g |= ((daFish_c *)a)->m_state == FSH_GONE;                                                    \
            }                                                                                                     \
        if (run && g == 0)                                                                                        \
            return;                                                                                               \
        while ((a = dActor_c::find_with_actor_id(PROFILE_FISH, a)) != 0) /* (its fish: gone now, as at their     \
            own update, which one out of every view does not run) */                                              \
            if (((daFish_c *)a)->m_is_spawner == 0 &&                                                             \
                ((sp = dActor_c::find_with_id(((daFish_c *)a)->m_spawner_id)) == 0 || ((daFish_c *)sp)->m_state == FSH_GONE)) \
                a->mark_for_destruction();                                                                        \
    }                                                                                                             \
    static int coop_lv##nn##_fsh_out(u8 *d, int room) {                                                          \
        dActor_c *a = 0;                                                                                          \
        u32 k = 0, s;                                                                                             \
        int n = 0;                                                                                                \
        if (room < FSH_REC || !coop_world_am_authority())                                                         \
            return 0;                                                                                             \
        while ((a = dActor_c::find_with_actor_id(PROFILE_FISH, a)) != 0)                                          \
            if (FSH_REACTIVE(a) && k++ >= coop_lv##nn##_fsh_turn) {                                               \
                coop_lv##nn##_fsh_turn = (u16)k;                                                                  \
                s = FSH_NAME(a);                                                                                  \
                d[n] = (u8)s;                                                                                     \
                d[n + 1] = (u8)(s >> 8);                                                                          \
                s = (u32)(a->m_pos.x >> 12);                                                                      \
                d[n + 2] = (u8)s;                                                                                 \
                d[n + 3] = (u8)(s >> 8);                                                                          \
                s = (u32)(a->m_pos.z >> 12);                                                                      \
                d[n + 4] = (u8)s;                                                                                 \
                d[n + 5] = (u8)(s >> 8);                                                                          \
                d[n + 6] = (u8)(((u16)a->m_angle.y >> 8 & 0xfe) | (((daFish_c *)a)->m_state == FSH_FLEE));       \
                n += FSH_REC;                                                                                     \
                if (n + FSH_REC > room)                                                                           \
                    return n;                                                                                     \
            }                                                                                                     \
        coop_lv##nn##_fsh_turn = 0; /* (the round over: from the first again) */                                  \
        return n;                                                                                                 \
    }                                                                                                             \
    static void coop_lv##nn##_fsh_in(int aid, const u8 *d, int len, s16 f) {                                    \
        dActor_c *a, *b;                                                                                          \
        u8 t[11];                                                                                                 \
        u32 m, best;                                                                                              \
        s32 x, z;                                                                                                 \
        (void)f;                                                                                                  \
        if (aid != coop_world_authority())                                                                        \
            return;                                                                                               \
        for (; len >= FSH_REC; d += FSH_REC, len -= FSH_REC) {                                                    \
            x = (s16)(d[2] | d[3] << 8);                                                                          \
            z = (s16)(d[4] | d[5] << 8);                                                                          \
            a = b = 0;                                                                                            \
            best = 0xffffffffu;                                                                                   \
            while ((a = dActor_c::find_with_actor_id(PROFILE_FISH, a)) != 0) /* (of its name, the nearest) */     \
                if (FSH_REACTIVE(a) && (u32)FSH_NAME(a) == (u32)(d[0] | d[1] << 8) &&                             \
                    (m = (u32)FSH_ABS(x - (a->m_pos.x >> 12)) + (u32)FSH_ABS(z - (a->m_pos.z >> 12))) < best) {   \
                    best = m;                                                                                     \
                    b = a;                                                                                        \
                }                                                                                                 \
            if (b == 0)                                                                                           \
                continue;                                                                                         \
            m = (u32)(b->m_pos.y >> 12); /* (the core's snapshot: its own y, no step) */                         \
            t[0] = d[2];                                                                                          \
            t[1] = d[3];                                                                                          \
            t[2] = (u8)m;                                                                                         \
            t[3] = (u8)(m >> 8);                                                                                  \
            t[4] = d[4];                                                                                          \
            t[5] = d[5];                                                                                          \
            t[6] = 0;                                                                                             \
            t[7] = (u8)(d[6] & 0xfe);                                                                             \
            t[8] = t[9] = t[10] = 0;                                                                              \
            coop_world_take_pos(b, t, 0);                                                                         \
            b->m_prev_angle.y = b->m_angle.y; /* (its facing: its behavior puts m_angle from it) */               \
            m = d[6] & 1 ? FSH_FLEE : FSH_IDLE;                                                                   \
            if ((u32)((daFish_c *)b)->m_state != m) {                                                             \
                ((daFish_c *)b)->m_state = (s32)m;                                                                \
                ((daFish_c *)b)->m_state_timer = 0; /* (from its start: its draws, its speed) */                  \
                if (m == FSH_FLEE) /* (its swim, as run_idle puts it at its own flight; G7a) */                   \
                    ((daFish_c *)b)->m_anm_model.set_anim(                                                        \
                            (BCAFile *)s_fish_swim_animation_files[((daFish_c *)b)->m_model_index]->file_ptr,     \
                            ANIM_LOOP, FX32_ONE, 0);                                                              \
            }                                                                                                     \
        }                                                                                                         \
    }                                                                                                             \
    CoopLvPkg coop_lv##nn##_fsh = {COOP_LV_MAGIC, lv, {0, 0, 0}, 0, coop_lv##nn##_fsh_frame, 0, 0, 0,          \
                                   coop_lv##nn##_fsh_out, coop_lv##nn##_fsh_in};
extern CoopLvPkg coop_lv02_fsh, coop_lv08_fsh, coop_lv18_fsh, coop_lv24_fsh, coop_lv25_fsh, coop_lv30_fsh; /* (lv_pkgs.inc's lines) */
/* (WP-C 28/12, BOT-S3's 4J on l44lean, DESYNC.md:282-284: DDD 6, LLL 1 and 3, SSL 2) In the castle's hall, as the
   players wait for their turn to go in (arrivals 9 to 44 s apart), its aquarium's schools (area 7, ten, wanderers:
   their swim from their own seed alone) were on some consoles only, up to 85.7 s, the players at the same places:
   each console's own story (its entry, the session's reach then: a spawner out of the logic's view neither ends
   its school nor makes one). Born again together at each arrival, as in the levels below (no reactive fish here
   for their stream). */
#pragma section coop_lv02 begin
COOP_FSH_PKG(02, SUBLEVEL_CASTLE_1F, 0)
#pragma section coop_lv02 end
#pragma section coop_lv08 begin
COOP_FSH_PKG(08, SUBLEVEL_KAIZOKU_IRIE, 1)
#pragma section coop_lv08 end
#pragma section coop_lv18 begin
COOP_FSH_PKG(18, SUBLEVEL_WATER_LAND, 1)
#pragma section coop_lv18 end
#pragma section coop_lv24 begin
COOP_FSH_PKG(24, SUBLEVEL_TIBI_DEKA_D, 1)
#pragma section coop_lv24 end
#pragma section coop_lv25 begin
COOP_FSH_PKG(25, SUBLEVEL_TIBI_DEKA_T, 1)
#pragma section coop_lv25 end
#pragma section coop_lv30 begin
COOP_FSH_PKG(30, SUBLEVEL_SUISOU, 1)
#pragma section coop_lv30 end

/* ---- (WP-C 28/12, BOT-S6's cotmc.2 in 2P on l43lean, DESYNC.md:295; G7a's study, g7a-out/champs/snufit.md) the
   Snufits (YUREI_MUCHO: four in the Cavern of the Metal Cap, four in HMC, placed nowhere else). Their shots
   (PROPELLER_HEYHO_FIRE, param 1: a Snufit's alone; a Fly Guy spits FPAKUN_BALL) each console fired its own, at its
   attack's frames, at its console's nearest player (update_shoot, snufit.cpp:366): a shot flew on one screen alone,
   both ways, up to 2.0 s. Born shared now, as G7a's piranhas' fireballs (c5d23c8): the Snufit's decider fires them,
   the others' spawn gets 0 (ONE: the call site tests it, its sound inside: the line's sfx) and the core makes their
   copy at its PLACE. A shot flies by its speed, no angle: 30 along its Snufit's m_angle.y and m_angle.x, put after
   its spawn. Its decider's born puts that yaw in its m_prev_angle.y (the PLACE's; the shot's own only for its
   model, a ball) and that pitch in its param's high half (its SPAWN's; the shot reads only its low byte, at its
   init); a copy's born gives it the same speed from them, by the same matrices, its link's few frames behind. A hit
   ends it there and, replayed, here. Each of its ends puffs (update_fly: a wall, the ground, its 200 frames, a
   player; effects 295 and 296, and its sound), but a copy its decider's DESPAWN found still here went with none:
   30 frames on, or at once when the core's 4 places for those were taken (a Snufit's bursts, each held its 30
   frames), before the replayed HIT that would have ended it (BOT-NAV's cotmc.1 in 2P on l66lean, x67: a shot's
   puff at Mario's alone, 0.5 s, where it met him). Now its line's gone ends it as its own code does, puff and sound,
   3 frames on at most (its own end first: the HIT replayed the frame after its DESPAWN).
   The Snufit itself was at two places (341 for 2.3 s in Luigi's view; 572 in G12's lot g): its place sent only near
   another player (the far crown's quarter of the time past 3000), and each copy went its own way between two:
   take_pos puts m_angle.y, but it flies by m_prev_angle.y (put back over m_angle.y each frame), turning to its own
   random m_target_angle (enter_idle). Its class here now, out of the core's table: ALWAYS, and its take as the Fly
   Guy's (coop_g7a_heyho_take), its decider's heading for both. In both levels' overlays; their lines 12 bytes each,
   resident (lv_pkgs.inc), the core's class line 20 less. ---- */
extern "C++" void play_bank3_sound_at_position(unsigned int a, const FxVec3 *b); /* (retail's, door.cpp) */
#define COOP_SNF_PKG(nn, lv)                                                                                      \
    static void coop_lv##nn##_snf_shot(dActor_c *a, dActor_c *parent, int made) {                               \
        FxVec3 s;                                                                                                 \
        if (!made) { /* (ours, at its birth: its Snufit's aim, its speed's next in update_shoot) */              \
            if (parent != 0) {                                                                                    \
                a->m_prev_angle.y = parent->m_angle.y;                                                            \
                a->create_param |= (u32)(u16)parent->m_angle.x << 16;                                             \
            }                                                                                                     \
            return;                                                                                               \
        }                                                                                                         \
        s.x = 0; /* (a copy: update_shoot's speed) */                                                             \
        s.y = 0;                                                                                                  \
        s.z = FX32_CONST(30);                                                                                     \
        matrix4_x3_from_rotation_y(&g_scratch_mtx, a->m_prev_angle.y);                                            \
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, (s16)(a->create_param >> 16));                   \
        MTX_MultVec43(&s, &g_scratch_mtx, &a->m_speed);                                                           \
    }                                                                                                             \
    static void coop_lv##nn##_snf_gone(dActor_c *a) { /* (a copy, its decider's shot gone: update_fly's end) */   \
        if (a->should_be_killed)                                                                                  \
            return; /* (its own end played) */                                                                    \
        a->small_poof_dust();                                                                                     \
        play_bank3_sound_at_position(NCS_SE_SCT_DISAPPEAR, &a->m_cam_space_pos);                                  \
        a->mark_for_destruction();                                                                                \
    }                                                                                                             \
    static void coop_lv##nn##_snf_take(dActor_c *a, const u8 *d, s32 age) {                                      \
        coop_world_take_pos(a, d, age);                                                                           \
        a->m_prev_angle.y = a->m_angle.y;                                                                         \
        ((daYurei_Mucho_c *)a)->m_target_angle = a->m_angle.y;                                                    \
    }                                                                                                             \
    static CoopWorldClass s_lv##nn##_snf_class = {PROFILE_YUREI_MUCHO, COOP_WSNAP_POS,                           \
                                                  COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS,            \
                                                  coop_world_put_pos, coop_lv##nn##_snf_take, 0, 0};              \
    static const CoopWorldClass *coop_lv##nn##_snf_cls(u16 profile) {                                            \
        return profile == PROFILE_YUREI_MUCHO ? &s_lv##nn##_snf_class : 0;                                       \
    }                                                                                                             \
    static CoopWorldDyn s_lv##nn##_snf_dyn[] = {                                                                  \
            {PROFILE_PROPELLER_HEYHO_FIRE, COOP_WDF_MAKE | COOP_WDF_ONE | COOP_WDF_PLACE, 3, 0,                   \
             coop_lv##nn##_snf_shot, coop_lv##nn##_snf_gone, 0xffff, 1, 0, 0, NCS_SE_SCT_MCH_SHOT, 0},            \
            {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};                                                                \
    static CoopLvTab s_lv##nn##_snf_tab = {s_lv##nn##_snf_dyn};                                                   \
    CoopLvPkg coop_lv##nn##_snf = {COOP_LV_MAGIC, lv, {0, 0, 0}, coop_lv##nn##_snf_cls, 0, 0, 0, 0, 0, 0, 0,   \
                                   &s_lv##nn##_snf_tab};
extern CoopLvPkg coop_lv13_snf, coop_lv33_snf; /* (lv_pkgs.inc's lines) */
#pragma section coop_lv13 begin
COOP_SNF_PKG(13, SUBLEVEL_CAVE)
#pragma section coop_lv13 end
#pragma section coop_lv33 begin
COOP_SNF_PKG(33, SUBLEVEL_METAL_SWITCH)
#pragma section coop_lv33 end

/* ---- (WP-C 28/12, B's: the Skeeters, DESYNC.md:175, 192, 284, 289, 319) The Skeeter (MENBO, skeeter.cpp): its
   class here, out of the core's table. Its walk draws at random, and out of the logic's view its behavior stands
   (speed 0), which one console may see and not the other: Mario's copy stood while Luigi's swam, 1,779 apart for
   28 s (BOT-S3's DDD 6, l45lean); WDW's at two places 3.5 s, before Mario's eyes (BOT-S4). The walker's take put
   its place and m_angle.y, but behavior() puts m_angle.y back from m_prev_angle.y each frame: between two
   snapshots each copy swam its own way. Here its decider's heading is its own and its target's (m_target_angle_y,
   turned to at 7 degrees a frame on land, at 22.5 at a wall on the water), and its snapshot goes out at each pass,
   near another player or not (ALWAYS: DDD's five, WDW's four). Its line 12 bytes in each of the two levels.
   A decider whose copy stood, out of its view, sent that place at each pass, and the other's, swimming in its
   player's view, came back to it each time (WP-H, BOT-S3's l50 4J DDD: Wario's copy, its decider's, stood while
   Yoshi's swam, 703 apart for 1.5 s, did 19). Its decider's copy alone kept running then, the others' stood
   where drawn: its legs' ripples (effect 234) on one screen only, the Skeeter on both, 3.0 s (BOT-S4's l52 4J
   WDW 1). So in a session no view stops a copy: its profile's one clip flag (0x10000002: CLIP_RENDER alone;
   COOP_WCLK_STOPPED never holds for it, its behavior stops itself from OFF_SCREEN) goes at its decider's
   snapshots and at each take, every copy swims and is drawn wherever it is, as the fish spawners. (Not sent
   while it stood instead: the other's swam on with no correction, a jump when it ran.)
   Each copy then rested and dashed by its own clock: on the water a Skeeter rests 150-181 frames (its
   m_state_timer, a draw) and dashes at 25 a frame, and two copies out of phase went their own ways between two
   snapshots, a second or more apart there: the decider's dashed while Luigi's rested, 842 apart for 1.27 s,
   Skeeter 54 more than 100 apart a quarter of the time (BOT-S4's wdw.66 in 2P on l55lean, high water, players
   still). Its snapshot's byte 9 (put_pos's height step, near 0 on the water) carries its state now: idle 0,
   patrol 1, rest 2, dash 3, and its rest's frames left / 4. A copy takes the same state (its set_state: its
   init, its animation) and, resting, the same frames left, 4 down at most, about its age (2): it dashes a frame
   before its decider to two after. Not a dying one (its death's animation). Nor back into the state it just left
   on its own, by a snapshot older than its switch (G7b, l57): a rest taken in the decider's last frames of rest
   (its frames left 8 or fewer: a link that late too) to a copy dashing already, which slowed 25 frames and dashed
   again, 700 off; a dash taken in the decider's last frames of a dash to a copy resting already, still slowing (its
   speed), which dashed a whole one again. ---- */
#define COOP_MNB_PKG(nn, lv, more, tab, frm) /* (more: its level's other classes, of profile; tab its lines; frm its frame) */ \
    static daMenbo_c::state_fn *s_lv##nn##_mnb_st[4] = {s_idle_state, s_patrol_state, s_water_rest_state,        \
                                                         s_water_chase_state}; /* (its byte's 0-3; not const) */  \
    static void coop_lv##nn##_mnb_put(const dActor_c *a, u8 *d) {                                                \
        const daMenbo_c *m = (const daMenbo_c *)a;                                                                \
        u32 k = 3;                                                                                                \
        while (k != 0 && m->m_state != s_lv##nn##_mnb_st[k])                                                      \
            k--;                                                                                                  \
        ((dActor_c *)a)->m_flags &= ~(u32)ACTOR_MFLAG_CLIP_RENDER; /* (at its decider's snapshots) */            \
        coop_world_put_pos(a, d);                                                                                 \
        d[9] = (u8)(k | (m->m_state_timer & 0xfc)); /* (its rest's frames left: 181 at most) */                  \
    }                                                                                                             \
    static void coop_lv##nn##_mnb_take(dActor_c *a, const u8 *d, s32 age) {                                      \
        daMenbo_c *m = (daMenbo_c *)a;                                                                            \
        u32 k = d[9] & 3, t = d[9] & 0xfc; /* (its rest's frames left, 4 down: about its age) */                  \
        u8 p[COOP_WSNAP_POS];                                                                                     \
        MI_CpuCopy8(d, p, COOP_WSNAP_POS);                                                                        \
        p[9] = 0; /* (its state's byte: no height step) */                                                        \
        coop_world_take_pos(a, p, age);                                                                           \
        if (m->m_death_state == ENEMY_DEATH_NONE) {                                                               \
            if (m->m_state != s_lv##nn##_mnb_st[k] &&                                                             \
                !(k == 2 && t <= 8 && m->m_state == s_lv##nn##_mnb_st[3]) &&                                       \
                !(k == 3 && m->m_state == s_lv##nn##_mnb_st[2] && m->m_horz_speed > 0))                            \
                m->set_state(s_lv##nn##_mnb_st[k]); /* (not back into what it left on its own: G7b) */            \
            if (k == 2 && m->m_state == s_lv##nn##_mnb_st[2])                                                     \
                m->m_state_timer = (u16)t;                                                                        \
        }                                                                                                         \
        a->m_prev_angle.y = a->m_angle.y;                                                                         \
        m->m_target_angle_y = a->m_angle.y;                                                                       \
        a->m_flags &= ~(u32)ACTOR_MFLAG_CLIP_RENDER;                                                              \
    }                                                                                                             \
    static CoopWorldClass s_lv##nn##_mnb_class = {PROFILE_MENBO, COOP_WSNAP_POS,                                 \
                                                  COOP_WCF_NEAREST | COOP_WCF_CLAIM | COOP_WCF_ALWAYS,            \
                                                  coop_lv##nn##_mnb_put, coop_lv##nn##_mnb_take, 0, 0};           \
    static const CoopWorldClass *coop_lv##nn##_mnb_cls(u16 profile) {                                            \
        return profile == PROFILE_MENBO ? &s_lv##nn##_mnb_class : more;                                           \
    }                                                                                                             \
    CoopLvPkg coop_lv##nn##_mnb = {COOP_LV_MAGIC, lv, {0, 0, 0}, coop_lv##nn##_mnb_cls, frm, 0, 0, 0, 0, 0, 0, tab};
extern CoopLvPkg coop_lv18_mnb, coop_lv21_mnb; /* (lv_pkgs.inc's lines) */
extern "C" void coop_lv18_ddd_frame(void); /* (x172, coop_native/health_objects.inc: DDD's overlay) */
#pragma section coop_lv18 begin
COOP_BKD_PARTS(18) /* (DDD's Bill Blasters, above) */
COOP_MNB_PKG(18, SUBLEVEL_WATER_LAND, coop_lv18_bkd_cls(profile), &s_lv18_klr_tab, coop_lv18_ddd_frame) /* (x172) */
#pragma section coop_lv18 end
#pragma section coop_lv21 begin
COOP_MNB_PKG(21, SUBLEVEL_WATER_CITY, 0, 0, 0)
#pragma section coop_lv21 end
#endif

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
#pragma thumb off
