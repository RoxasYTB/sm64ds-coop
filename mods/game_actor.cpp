//cpp
/* dActor_c -- the base class of every actor
 * (97 functions).
 *
 * Source order is the reverse of the ROM's: mwccarm emits one .text section per
 * function in reverse declaration order, so the constructor tops this file and
 * the leaf helpers end it.
 *
 * ROM evidence: ~dActor_c is the key function, so one out-of-line definition
 * emits D2, D0 and D1, and the object emits
 * this class's _ZTS8dActor_c, _ZTI8dActor_c and
 * _ZTV8dActor_c. The manifest keeps those three as deadstrip-data
 * at their symbols.txt homes, so the linked table is the cartridge's.
 * dActor_c::dActor_c() emits C1 and C2.
 *
 * Merged from 91 legacy one-function sources. The declarations are their union,
 * reconciled to the headers that own each type (fBase_c, dBase_c, dCc_c,
 * daPly_c, dBgCh_Gnd/Lin, SpawnInfo, SharedFileRef, Sound) and spelled with
 * those headers' field names -- dCc_c's hit_flags/other_owner/pushback, fBase_c's
 * mark_for_destruction, SharedFileRef's Release. s_actor_list, the global actor
 * list, is defined here as ActorList (a coined name); the list helpers
 * linked_list_push_back and linked_list_remove take its address and stay free C functions.
 *
 * Measured spellings kept for the bytes:
 * - The constructor runs an unreachable ShortVec3[2], which odr-uses
 *   _ZN9ShortVec3D1Ev into its helper slot (four bytes) between C1
 *   and C2. The union and dBase_c destructors mwcc emits in the same slot have
 *   no ROM home and are deadstripped.
 */

/* Includes are the union of the 91 legacy sources' (header-guarded). */
#include "base_types.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "game/actor/spawn_params.h"
#include "game/game_decls.h"
#include "game/actor/game_actor.h"
#include "game/player/player_actor.h"
#include "game/camera/camera.h"
#include "game/game_common.h"
#include "engine/math/calc.h"
#include "engine/collision/hitbox.h"
#include "engine/collision/terrain_query_ray.h"
#include "engine/collision/terrain_query_ground.h"
#include "audio/sound_player.h"
#include "game/actors/enemy/piranha_fireball.h"
#include "game/actors/object/number_display.h"
#include "game/actors/item/coin.h"
#include "engine/model/model_simple.h"
#include "engine/file/shared_file_ref.h"
#include "engine/math/course_random.h"
#include "coop.h"
#include "engine/collision/view_culling.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "engine/math/matrix_stack.h"
#include "game/stage/area_ids.h"
#include "game/actor/profile_ids.h"

#define OBJ_NUMBER_SHOWN_PARAM    16

#define OBJ_NUMBER_VALUE_MASK     0xf

#define LANDING_FLAGS_HEAVY       0x380
#define LANDING_FLAGS_LIGHT       0x40
#define EGG_AIM_DISTANCE          FX32_CONST(20)
#define ACTOR_DIST_MAX 2147483647
#define ACTOR_DIST_MIN 0x80000000
#define ACTOR_WORLD_LIMIT 131072000
#define ACTOR_ID_STAR        178
#define ACTOR_ID_PLAYER      191
#define ACTOR_ID_FPAKUN_BALL 254
#define ACTOR_ID_COIN        288
#define ACTOR_ID_OBJ_NUMBER  330
#define ACTOR_ID_SOUND_OBJ   359
namespace CoreLib {
s16 atan2(s32, s32);
}

/* The spawn arguments stage_next_spawn stages for the constructor. */

extern FxVec3 *g_spawn_pos;
extern const Vector316 *g_spawn_rot;
extern "C" {
/* local extern: no header declares it. */
int linked_list_push_back(void *list, void *node);
int linked_list_remove(void *list, void *node);
/* Death-table id staged for the constructor, then the cached farthest and
   closest player distances. The halfword is followed by two zero pad bytes. */
s16 g_spawn_death_table_id = -1;
int g_farthest_player_dist = (int)S32_MIN;
int g_closest_player_dist = S32_MAX;
}

/* local extern: no header declares it. The actor registry, indexed by actor_id_value. */
extern void *g_actor_info_table;
/* local extern: no header declares it. Game mode; 2 pushes the clip distance. */
extern unsigned char g_game_mode;


/* The global actor list: every dActor_c links its m_actor_list_node into it. The
   inline constructor empties it (mwcc emits __sinit_d_actor.cpp for that);
   linked_list_push_back links a node and linked_list_remove unlinks one. */
struct ActorList {
    FLiNdBaC *first;
    FLiNdBaC *last;

    ActorList() : first(0), last(0) {}

    FLiNdBaC *find_by_unique_id(unsigned int key);
    FLiNdBaC *find_next_by_actor_id(unsigned int key, FLiNdBaC *after);
};
ActorList s_actor_list;

static inline int is_game_mode(int mode) {
    return g_game_mode == mode;
}

/* Constructor first in source: reverse emission puts C1/C2 above the
   destructor. Both variants are this one body. */
extern "C" int coop_new_id(int id, dActor_c *a);
dActor_c::dActor_c() : m_actor_list_node(this) {
    linked_list_push_back(&s_actor_list, &m_actor_list_node);
    {
        FxVec3 *spawn_pos = g_spawn_pos;
        if (spawn_pos) {
            m_pos.x = spawn_pos->x;
            m_pos.y = spawn_pos->y;
            m_pos.z = spawn_pos->z;
        }
    }
    {
        const Vector316 *spawn_rot = g_spawn_rot;
        if (spawn_rot) {
            m_angle.x = spawn_rot->x;
            m_angle.y = spawn_rot->y;
            m_angle.z = spawn_rot->z;
            /* The ROM reloads the global. Folding the two reads drops an ldr. */
            spawn_rot = g_spawn_rot;
            m_prev_angle.x = spawn_rot->x;
            m_prev_angle.y = spawn_rot->y;
            m_prev_angle.z = spawn_rot->z;
        }
    }
    m_area_id = g_spawn_area_id;
#if COOP_NATIVE
    m_death_table_id = g_spawn_death_table_id;
#else
    m_death_table_id = coop_new_id(g_spawn_death_table_id, this);
#endif
    {
        void **table = (void **)g_actor_info_table;
        int actor_id_value = this->actor_id_value;
        SpawnInfo<void> *info = (SpawnInfo<void> *)table[actor_id_value];
        m_flags = info->actor_flags;
        {
            int clip_distance;
            int far_distance = info->far_distance;
            if (is_game_mode(2))
                clip_distance = info->clip_distance + FX32_CONST(2000);
            else
                clip_distance = info->clip_distance;
            set_ranges(info->clip_offset_y, info->clip_radius, clip_distance, far_distance);
        }
    }
    /* Unreachable. An array cleanup has to pass the element address to
       __cxa_vec_cleanup, so mwcc emits the out-of-line ShortVec3::~ShortVec3()
       in the constructor's helper slot between C1 and C2. -O4 deletes the
       cleanup itself: both variants stay 0x148. */
    if (0) {
        ShortVec3 stack_reserve[2];
    }
}

dActor_c::~dActor_c() {
    linked_list_remove(&s_actor_list, &m_actor_list_node);
}

static inline int is_flag_set(dActor_c *actor, u32 bit) {
    return (actor->m_flags & bit) != 0;
}

/* Kills an actor born dead: unless its profile sets 0x08000000 ("spawn even if
   the death table says already killed"), a death-table hit destroys it.
   sm64ds-coop: the body is coop_before_init (mods/extra: the rabbits' init too). */
extern "C" bool coop_before_init(dActor_c *a);
asm bool dActor_c::before_init_resources()
{
    b coop_before_init
}

void dActor_c::after_init_resources(u32 vf_success)
{
    dBase_c::after_init_resources(vf_success);
    m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
}

extern "C" void coop_note_gone(dActor_c *a);
extern "C" int coop_skip_actor(dActor_c *a);
#if COOP_NATIVE
/* sm64ds-coop: the body is coop_actor_before_cleanup (coins_char_doors.inc: a
   character door's own variant back, its key models), called as retail calls
   fBase_c's: the same 36 bytes in the same place, so the code after it stays
   where it was (a 4-byte shift there cost ~21 lag frames per load, its cache
   lines). */
extern "C" int coop_actor_before_cleanup(dActor_c *a);
int dActor_c::before_cleanup_resources()
{
    if (coop_actor_before_cleanup(this) != 0)
        return 1;
    return 0;
}
#else
int dActor_c::before_cleanup_resources()
{
    coop_note_gone(this); /* sm64ds-coop: tell the others it is gone */
    if (fBase_c::before_cleanup_resources() != 0)
        return 1;
    return 0;
}
#endif

void dActor_c::after_cleanup_resources(u32 vf_success)
{
    fBase_c::after_cleanup_resources(vf_success);
}

u8 is_area_showing(int areaId);

extern int g_session_state;
/* nonzero forces the actor to think anyway */
extern Mat4x3 g_view_mtx;
/* world -> camera */
extern dClipper g_clipper;
/* the dClipper instance */
extern u8 g_in_cannon_view;
/* doubles the clip distance when set */
extern u8 g_game_paused;
extern u8 g_level_clear_screen_active;
extern u8 g_vs_exit_screen_active;
/* This frame's actor update mask, copied from g_next_actor_update_mask; see
   ACTOR_UPDATE_MASK_STAGE_ENDING in dActor_c.h. */
extern u32 g_actor_update_mask;
extern daPly_c *g_closest_player_cache;
/* the cached closest player; null makes closest_player search again */
extern daPly_c *g_farthest_player_cache;
/* the cached farthest player */

/* Culls the actor for this frame: flags 0x38 plus a far-away camera position
   when its area is hidden or the dClipper rejects it, then the pause and
   update-mask gates, then snapshots m_pos into m_prev_pos. */
/* sm64ds-coop native sync: like VS (g_session_state), what the local camera
   culls still runs, so every console runs the same actors. */
extern "C" int coop_sync_cull(dActor_c *a);
extern "C" int coop_wclk_cull(dActor_c *a); /* (G12, mods/extra/coop_native/clock.inc: coop_sync_cull, then the CLOCK actors' gate) */
extern "C" u32 coop_sync_render_flags(dActor_c *a);
int dActor_c::before_behavior()
{
#if COOP_NATIVE
    if (!fBase_c::before_behavior())
        return 0;
#else
    if (!fBase_c::before_behavior() || coop_skip_actor(this)) /* sm64ds-coop */
        return 0;
#endif

    /* sm64ds-coop native sync: what the game logic sees as off screen/far is
       measured from the players (the same everywhere), the camera's view is
       kept apart for the drawing; the whole gate there (coop_sync_cull: 2 stop,
       3 run, 0 retail's below; coop_sync_render_flags). */
#if COOP_NOLS
    int nc = coop_wclk_cull(this);
#else
    int nc = coop_sync_cull(this);
#endif
    if (nc != 0)
        return nc & 1;
    int vsLike = g_session_state;

    signed char areaId = m_area_id;
    if (areaId >= 0 && !is_area_showing(areaId)) {
        m_flags |= ACTOR_MFLAG_NOT_VISIBLE;
        m_cam_space_pos.x = ACTOR_DIST_MAX;
        m_cam_space_pos.y = ACTOR_DIST_MAX;
        m_cam_space_pos.z = ACTOR_DIST_MAX;
        if (!vsLike || (m_flags & ACTOR_MFLAG_NO_FORCE_THINK))
            return 0;
    } else {
        if (m_clip_radius != 0) {
            FxVec3 scaled_pos;
            scaled_pos.x = m_pos.x >> 3;
            scaled_pos.y = (m_pos.y + m_clip_offset_y) >> 3;
            scaled_pos.z = m_pos.z >> 3;
            MTX_MultVec43(&scaled_pos, &g_view_mtx, &m_cam_space_pos);
        }
        if (m_flags & (ACTOR_MFLAG_CLIP_BEHAVIOR | ACTOR_MFLAG_CLIP_RENDER | ACTOR_MFLAG_NO_FORCE_THINK)) {
            int r = g_clipper.clip_sphere(m_cam_space_pos, m_clip_radius, &m_clip_result);
            int thresh = m_clip_distance;
            if (g_in_cannon_view)
                thresh <<= 1;
            if (r > thresh) {
                m_flags |= (ACTOR_MFLAG_OFF_SCREEN | ACTOR_MFLAG_BEYOND_FAR);
                if (m_flags & ACTOR_MFLAG_NO_FORCE_THINK)
                    return 0;
            } else {
                m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
                if (r > m_far_distance)
                    m_flags |= ACTOR_MFLAG_BEYOND_FAR;
            }
        } else {
            m_flags &= ~ACTOR_MFLAG_NOT_VISIBLE;
        }
    }

    if (((g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0 ||
        (((m_flags & 9) == 9 || (g_actor_update_mask != 0 && (m_flags & g_actor_update_mask) == 0)) &&
         !vsLike))
        return 0;

    m_prev_pos.x = m_pos.x;
    m_prev_pos.y = m_pos.y;
    m_prev_pos.z = m_pos.z;
    return 1;
}

extern "C" void coop_after_behavior(fBase_c *b, u32 vf_success);
#if COOP_NOLS
/* (G12) its update counted, then coop_after_behavior, then a CLOCK actor's
   extra updates (mods/extra/coop_native/clock.inc) */
extern "C" void coop_wclk_after_behavior(dActor_c *a, u32 vf_success);
asm void dActor_c::after_behavior(u32 vf_success)
{
    b coop_wclk_after_behavior
}
#else
void dActor_c::after_behavior(u32 vf_success)
{
    coop_after_behavior(this, vf_success); /* fBase_c's, then the views a boss saw go back (mods/extra) */
}
#endif

/* Skips render when the area is not showing (0x20), or when the actor is off
   screen (0x08) and m_flags has the profile's 0x02 skip-render bit. */
int dActor_c::before_render()
{
    u32 flags;

    if (!fBase_c::before_render())
        return 0;

    flags = coop_sync_render_flags(this);
    if ((flags & ACTOR_MFLAG_AREA_HIDDEN) || ((flags & 8) && (flags & 2)))
        return 0;
    return 1;
}

extern "C" void coop_after_render(fBase_c *b, u32 vf_success);
void dActor_c::after_render(u32 vf_success)
{
#if COOP_PERF || !COOP_OPT_NATIVE_DIRECT
    coop_after_render(this, vf_success); /* fBase_c's (mods/extra; timed in the perf build) */
#else
    (void)vf_success;
#endif
}

dActor_c *dActor_c::find_with_id(u32 id)
{
    FLiNdBaC *node = s_actor_list.find_by_unique_id(id);
    if (node)
        return static_cast<dActor_c *>(node->owner);
    return 0;
}

dActor_c *dActor_c::find_with_actor_id(u32 actor_id_value, dActor_c *after) {
    FLiNdBaC *node;
    if (after)
        node = s_actor_list.find_next_by_actor_id(actor_id_value, &after->m_actor_list_node);
    else
        node = s_actor_list.find_next_by_actor_id(actor_id_value, 0);
    if (node)
        return static_cast<dActor_c *>(node->owner);
    return 0;
}

dActor_c *dActor_c::next_after(const dActor_c *after)
{
    FLiNdBaC *node;
    if (after)
        node = after->m_actor_list_node.next;
    else
        node = s_actor_list.first;
    if (node)
        return static_cast<dActor_c *>(node->owner);
    return 0;
}

/* Spawn's position is the receiver. FxVec3's destructor is declared in
   types.h, which this pass cannot add a method to, so the method lives on
   this stand-in. It has no fields; this is the position pointer. */
struct SpawnArg {
    void stage_next_spawn(const Vector316 *rot, s8 areaID, s16 death_table_id);
};

void SpawnArg::stage_next_spawn(const Vector316 *rot, s8 areaID, s16 death_table_id) {
    g_spawn_pos = (FxVec3 *)this;
    g_spawn_rot = rot;
    g_spawn_area_id = areaID;
    g_spawn_death_table_id = death_table_id;
    g_closest_player_cache = 0;
}

extern fBase_c *g_current_scene;
/* sm64ds-coop: the body is coop_spawn (coop_native.cpp, no budget there):
   what spawns aimed by the local camera is aimed the same on every console. */
extern "C" dActor_c *coop_spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 *pos,
                                const Vector316 *rot, s8 areaID, s16 death_table_id);
asm dActor_c *dActor_c::spawn(u32 actor_id_value, u32 spawn_param, const FxVec3 &pos,
                              const Vector316 *rot, s8 areaID, s16 death_table_id)
{
    b coop_spawn
}

/* The radius, clip distance and far distance are stored at 1/8 scale, the
   scale before_behavior projects into. */
void dActor_c::set_ranges(fx32 clip_offset_y, fx32 clip_radius, fx32 clip_distance, fx32 far_distance) {
    m_clip_offset_y = clip_offset_y;
    m_clip_radius = clip_radius >> 3;
    m_clip_distance = clip_distance >> 3;
    m_far_distance = far_distance >> 3;
}

/* Clamps each axis of m_pos to +-32000.0, the edge of the world. */
void dActor_c::clamp_pos_to_world_bounds() {
    s32 v;
    v = m_pos.x;
    if (v < -ACTOR_WORLD_LIMIT)
        m_pos.x = -ACTOR_WORLD_LIMIT;
    else if (v > ACTOR_WORLD_LIMIT)
        m_pos.x = ACTOR_WORLD_LIMIT;
    v = m_pos.y;
    if (v < -ACTOR_WORLD_LIMIT)
        m_pos.y = -ACTOR_WORLD_LIMIT;
    else if (v > ACTOR_WORLD_LIMIT)
        m_pos.y = ACTOR_WORLD_LIMIT;
    v = m_pos.z;
    if (v < -ACTOR_WORLD_LIMIT)
        m_pos.z = -ACTOR_WORLD_LIMIT;
    else if (v > ACTOR_WORLD_LIMIT)
        m_pos.z = ACTOR_WORLD_LIMIT;
}

/* Adds the velocity (m_speed) to m_pos, then the
   cylinder's horizontal push-out, then clamps to the world bounds. */
void dActor_c::update_pos_with_only_speed(dCc_c *clsn) {
    VEC_Add(&m_pos, &m_speed, &m_pos);
    if (clsn != 0) {
        m_pos.x += clsn->pushback.x;
        m_pos.z += clsn->pushback.z;
    }
    clamp_pos_to_world_bounds();
}

/* Splits m_horz_speed along m_prev_angle.y (the heading the velocity follows) into
   the x/z velocity words, x by sin and z by cos, and applies m_vert_accel to
   m_speed.y, clamped at m_terminal_velocity. */
void dActor_c::update_pos_with_horz_speed_and_ang() {
    s32 horz_speed = m_horz_speed;
    if (horz_speed == 0) {
        s32 vert_speed = m_speed.y + m_vert_accel;
        s32 terminal = m_terminal_velocity;
        if (vert_speed >= terminal)
            terminal = vert_speed;
        m_speed.x = 0;
        m_speed.y = terminal;
        m_speed.z = 0;
    } else {
        s32 vert_speed;
        s32 accel;
        s32 terminal;
        s32 speed_z;
        s16 cosv;
        s32 next;
        s16 sinv;
        s32 speed_x;
        cosv = FX_CosIdx((u16)m_prev_angle.y >> 4);
        vert_speed = m_speed.y;
        accel = m_vert_accel;
        terminal = m_terminal_velocity;
        speed_z = FX_MUL(horz_speed, cosv);
        next = vert_speed + accel;
        if (next >= terminal)
            terminal = next;
        sinv = FX_SinIdx((u16)m_prev_angle.y >> 4);
        speed_x = FX_MUL(horz_speed, sinv);
        m_speed.x = speed_x;
        m_speed.y = terminal;
        m_speed.z = speed_z;
    }
}

void dActor_c::update_pos(dCc_c *clsn)
{
    update_pos_with_horz_speed_and_ang();
    update_pos_with_only_speed(clsn);
}

void dActor_c::drop_shadow_rad_height(dExtShadowModel_c &shadow, Mat4x3 &matrix, fx32 radius,
                                   fx32 depth, u8 opacity) {
    if (m_flags & MFLAG_FAR_AWAY) /* beyond m_far_distance: no drop shadow */
        return;
    shadow.init_model(&matrix, radius, depth, radius, opacity);
}

void dActor_c::drop_shadow_scale_xyz(dExtShadowModel_c &shadow, Mat4x3 &matrix, fx32 scale_x,
                                  fx32 scale_y, fx32 scale_z, u8 opacity) {
    if (m_flags & ACTOR_MFLAG_BEYOND_FAR)
        return;
    shadow.init_model(&matrix, scale_x, scale_y, scale_z, opacity);
}

extern unsigned char g_num_players;
extern "C" int coop_is_active(void);
/* sm64ds-coop: co-op puppets live in g_players[1..3] while g_num_players stays 1,
   so enemies must scan them too to chase the nearest Yoshi. */
#define COOP_SCAN_PLAYERS 4 /* empty slots are null and skipped */
/* number of players */
extern daPly_c *g_players[];
/* the player table */

daPly_c *dActor_c::closest_player() {
    if (!g_closest_player_cache) {
        g_closest_player_dist = ACTOR_DIST_MAX;
        g_farthest_player_dist = ACTOR_DIST_MIN;
        int i;
        for (i = 0; i < COOP_SCAN_PLAYERS; i++) {
            daPly_c *player = g_players[i];
            if (!player)
                continue;
            int dist = vec3_dist(&m_pos, &player->m_pos);
            if (dist < g_closest_player_dist) {
                g_closest_player_dist = dist;
                g_closest_player_cache = player;
            }
            if (dist > g_farthest_player_dist) {
                g_farthest_player_dist = dist;
                g_farthest_player_cache = player;
            }
        }
    }
    return g_closest_player_cache;
}

daPly_c *dActor_c::closest_non_vanish_player() {
    if (!g_closest_player_cache) {
        g_closest_player_dist = ACTOR_DIST_MAX;
        g_farthest_player_dist = ACTOR_DIST_MIN;
        int i;
        for (i = 0; i < COOP_SCAN_PLAYERS; i++) {
            daPly_c *player = g_players[i];
            if (!player)
                continue;
            if (player->m_is_vanish)
                continue;
            int dist = vec3_dist(&m_pos, &player->m_pos);
            if (dist < g_closest_player_dist) {
                g_closest_player_dist = dist;
                g_closest_player_cache = player;
            }
            if (dist > g_farthest_player_dist) {
                g_farthest_player_dist = dist;
                g_farthest_player_cache = player;
            }
        }
    }
    return g_closest_player_cache;
}

s32 dActor_c::dist_to_c_player()
{
    closest_player();
    return g_closest_player_dist;
}

s16 dActor_c::horz_angle_to_c_player()
{
    closest_player();
    return vec3_horz_angle(&m_pos, &g_closest_player_cache->m_pos);
}

s16 dActor_c::horz_angle_to_c_player_or_ang()
{
    dActor_c *player;

    closest_player();
    player = g_closest_player_cache;
    if (player == 0)
        return m_angle.y;

    return vec3_horz_angle(&m_pos, &player->m_pos);
}

daPly_c *dActor_c::farthest_player() {
    closest_player();
    return g_farthest_player_cache;
}

s16 dActor_c::horz_angle_to_f_player()
{
    closest_player();
    return vec3_horz_angle(&m_pos, &g_farthest_player_cache->m_pos);
}

dActor_c *dActor_c::closest_with_actor_id(u32 actor_id_value)
{
    dActor_c *actor = 0;
    dActor_c *closest = 0;
    fx32 closest_dist = ACTOR_DIST_MAX;

    for (;;) {
        actor = find_with_actor_id(actor_id_value, actor);
        if (!actor)
            break;

        if (actor != this) {
            fx32 dist = vec3_dist(&m_pos, &actor->m_pos);
            if (dist < closest_dist) {
                closest_dist = dist;
                closest = actor;
            }
        }
    }
    return closest;
}

/* atan2 of v's horizontal length, projected onto heading `angle`, against
   v->y. The actor is only the member receiver. */
s16 dActor_c::get_pitch_along_heading(FxVec3 *v, s16 angle) {
    s32 dir;
    s32 horz_len;

    dir = CoreLib::atan2(v->x, v->z);
    angle = (s16)(dir - angle);
    horz_len = vec3_horz_len(v);
    return CoreLib::atan2(FX_MUL(horz_len, FX_CosIdx((u16)angle >> 4)), v->y);
}

/* count is SIGNED, although the old mangled name claimed unsigned: the body
   branches with `ble` and the loop closes with `blt`, which an unsigned count
   assembles as `bls`/`blo`. */
void dActor_c::spawn_coins(const FxVec3 &pos, s32 count, fx32 spread, s16 angle) {
    dActor_c *actor;
    s32 ang;
    s32 prev;
    s32 i;
    u32 r;
    s16 ang0;
    Vector316 *rot;
    s32 death_id;
    u32 id;
    u32 param;

    ang0 = angle;
    rot = 0;
    id = ACTOR_ID_COIN;
    param = 2;
    death_id = -1;
    prev = 255;

    if (count > 1) {
        if (spread < FX32_CONST(4))
            spread = FX32_CONST(4);
    }

    for (i = 0; i < count; i++) {
        actor = dActor_c::spawn(id, param, pos, rot, m_area_id, death_id);

        if (actor != 0) {
            do {
                ang = (s32)(((u32)random_int_internal(&g_actor_rng.value) >> 16) << 27) >> 16;
            } while (ang == prev);

            r = random_int_internal(&g_actor_rng.value);
            r >>= 16;

            actor->m_prev_angle.x = 0;
            spread = ((u32)spread * ((r % 50) + 100)) / 100;
            prev = ang;
            actor->m_prev_angle.y = (s16)(ang0 + ang);
            actor->m_prev_angle.z = 0;
            actor->m_horz_speed = spread;
        }
    }
}

/* Yellow, red and blue coin actor ids, then what each kind is worth. */
extern const u16 s_coin_actor_i_ds[4] = {PROFILE_COIN, PROFILE_RED_COIN, PROFILE_BLUE_COIN, 0};
extern const u32 s_coin_values[3] = {1, 2, 5};
void give_coins(s32 player_no, s32 amount);

void dActor_c::give_player_coins(daPly_c &player, u8 count, u32 coin_kind) {
    /* Null-tested on purpose: the mangled name says R6Player and the ROM's
       test is real (see dActor_c.h). */
    if (&player == 0)
        return;
    if (count == 0)
        return;
    if (coin_kind >= 3)
        return;

    if (player.m_is_underwater)
        Audio::play_bank3(NCS_SE_SCT_COIN_WATER, m_cam_space_pos);
    else
        Audio::play_bank3(NCS_SE_SCT_COIN_OUTDOOR, m_cam_space_pos);

    s32 amount = count * s_coin_values[coin_kind];
    give_coins(player.m_player_no, amount);
    player.heal(amount << 8);

    /* Through a base pointer, not three field reads: the ROM materialises
       `add r2, r5, #0x5c` once and loads [r2], [r2,#4], [r2,#8] off it.
       Reading player.m_pos.x/.y/.z directly costs one instruction less (0xf4, not
       0xf8) because the offsets fold into r5. */
    const FxVec3 *src = &player.m_pos;
    FxVec3 spawn_pos;
    spawn_pos.x = src->x;
    spawn_pos.y = src->y;
    spawn_pos.z = src->z;
    spawn_pos.y = spawn_pos.y + FX32_CONST(150);

    /* A coin of the same kind (actor 0x120, 0x121 or 0x122, all daCoin_c),
       spawned above the player; it then tracks m_follow_target every frame. */
    daCoin_c *coin =
        static_cast<daCoin_c *>(spawn(s_coin_actor_i_ds[coin_kind], 8, spawn_pos, 0, player.m_area_id, -1));
    if (coin != 0)
        coin->m_follow_target = &player;
}

/* The landing thump's sound: 0xa for 0x380, 9 for 0x40. */
void dActor_c::play_landing_sound(u32 flags) {
    if (flags & LANDING_FLAGS_HEAVY) {
        Audio::play_bank0(NCS_SE_PT_HIT_H, m_cam_space_pos);
        return;
    }
    if (flags & LANDING_FLAGS_LIGHT) {
        Audio::play_bank0(9, m_cam_space_pos);
        return;
    }
}

#if COOP_NOLS
/* sm64ds-coop 1.4 (G7b, mods/extra/coop_world/w_g7b.inc): the same tests (coop_g7b_jumped_retail,
   coop_g7b_bumped_retail), and a puppet's stomp replayed here gets its own console's answer, its
   puppet being late here (coop_g7b_ask). In Thumb */
#include "coop_world.h"
#pragma thumb on
int dActor_c::jumped_on_by_player(dCc_c &clsn, daPly_c &player) {
    return coop_g7b_ask(this, &player, coop_g7b_jumped_retail(this, &clsn, &player), COOP_G7B_VJ_ASKED);
}
int dActor_c::bumped_underneath_by_player(daPly_c &player) {
    return coop_g7b_ask(this, &player, coop_g7b_bumped_retail(this, &player), COOP_G7B_VB_ASKED);
}
#pragma thumb off
#else
int dActor_c::jumped_on_by_player(dCc_c &clsn, daPly_c &player) {
    s32 vel = player.m_speed.y;

    if (clsn.flags & 6) {
        if (vel < 0 && player.m_is_airborne != 0 && m_pos.y < player.m_pos.y - FX32_CONST(10))
            return 1;
        return 0;
    } else {
        /* The copy is what gives the function its 0x10-byte frame; only
           its y is read. */
        FxVec3 pushback = clsn.pushback;
        if (vel < 0 && pushback.y < 0 && pushback.y > vel)
            return 1;
        return 0;
    }
}

int dActor_c::bumped_underneath_by_player(daPly_c &player) {
    if (player.m_is_airborne != 0 && player.m_speed.y > 0 && player.m_pos.y < m_pos.y)
        return 1;

    return 0;
}
#endif

bool dActor_c::is_player_in_range(s32 max_dist)
{
    daPly_c *closest = closest_player();

    return vec3_dist(&m_pos, &closest->m_pos) < (max_dist << 12);
}

bool dActor_c::is_player_in_range(fx32 pos_x, fx32 pos_y, fx32 pos_z, s32 max_dist) {
    FxVec3 pos;
    pos.x = pos_x;
    pos.y = pos_y;
    pos.z = pos_z;
    daPly_c *closest = closest_player();
    return vec3_dist(&pos, &closest->m_pos) < (max_dist << 12);
}

bool dActor_c::is_player_in_range(const FxVec3 &pos, s32 max_dist)
{
    daPly_c *closest = closest_player();

    return vec3_dist(&pos, &closest->m_pos) < (max_dist << 12);
}

/* Mirrors ang_to_reflect, turned around, about the normal's heading. */
s16 dActor_c::reflect_angle(fx32 normal_x, fx32 normal_z, s16 ang_to_reflect) {
    s16 normal_angle = CoreLib::atan2(normal_x, normal_z);
    s16 delta = (s16)((ang_to_reflect + DEG(180)) - normal_angle);
    return (s16)(normal_angle - delta);
}

/* The magnitude of the shortest turn from angle a to angle b. */
int dActor_c::get_subtraction(short a, short b)
{
    int d = (short)(b - a);
    if (d == S16_MIN)
        d = -S16_MAX;
    if (d < 0)
        d = (short)(-d);
    return d;
}

dActor_c *dActor_c::find_egg(dCc_c &clsn)
{
    u32 id = clsn.other_owner;
    u32 flags;

    if (id != 0) {
        flags = clsn.hit_flags & DCC_EGG;
        if (flags != 0)
            return find_with_id(id);
    }
    return 0;
}

dActor_c *dActor_c::find_explosion_actor(dCc_c &clsn)
{
    u32 id = clsn.other_owner;
    u32 flags;

    if (id != 0) {
        flags = clsn.hit_flags & DCC_EXPLOSION;
        if (flags != 0)
            return find_with_id(id);
    }
    return 0;
}

/* Returns the player behind `clsn`'s last hit if that hit carried hit_flags
   0x1000 and the player then grabs this actor; otherwise null. 0xbf is the
   player's actor ID. */
daPly_c *dActor_c::get_grabbing_player(dCc_c *clsn) {
    u32 id = clsn->other_owner;
    dActor_c *found;
    if (id != 0 && (found = dActor_c::find_with_id(id)) != 0 && (clsn->hit_flags & DCC_GRAB)) {
        int isPlayer = found->actor_id_value == ACTOR_ID_PLAYER;
        if (isPlayer && ((daPly_c *)found)->try_grab(*this))
            return (daPly_c *)found;
    }
    return 0;
}

/* Spawns actor 0xfe, daFPknBall_c (the fire piranha plant's fireball), with
   its starting speed and the speed it then approaches. Returns the ball: r0
   holds it from the Spawn call to the `bx lr`, and daTrs_c reads it back. */
dActor_c *dActor_c::spawn_fireball(const FxVec3 &pos, const Vector316 *rot, fx32 horz_speed,
                                  fx32 target_speed, u32 create_param) {
    dActor_c *ball = dActor_c::spawn(ACTOR_ID_FPAKUN_BALL, create_param, pos, rot, m_area_id, -1);
    if (ball != 0) {
        ball->m_horz_speed = horz_speed;
        static_cast<daFPknBall_c *>(ball)->m_target_speed = target_speed;
    }
    return ball;
}

Mat4x3 *dActor_c::update_carry(daPly_c &player, const FxVec3 &vec) {
    FxVec3 t;
    t.x = 0;
    t.y = 0;
    t.z = 0;
    /* Bone 14 of the body model, carried into world space by the model's
       own matrix; only its translation survives. */
    dExtSimpleModel_c *body = (dExtSimpleModel_c *)player.get_body_model();
    Mat4x3 *bones = body->data.transforms;
    g_scratch_mtx = body->mat4x3;
    MTX_Concat43(&bones[14], &g_scratch_mtx, &g_scratch_mtx);
    t.x = g_scratch_mtx.t.x;
    t.y = g_scratch_mtx.t.y;
    t.z = g_scratch_mtx.t.z;
    m_prev_angle.y = player.m_angle.y;
    m_angle.y = m_prev_angle.y;
    matrix4_x3_from_translation(&g_scratch_mtx, t.x, t.y, t.z);
    matrix4_x3_apply_in_place_to_rotation_xyz_ext(&g_scratch_mtx, m_angle.x, m_angle.y, m_angle.z);
    FxVec3 asr;
    /* vec is a const reference; vec3_asr's definition is not const-qualified. */
    vec3_asr(&asr, const_cast<FxVec3 *>(&vec), 3);
    matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, asr.x, asr.y, asr.z);
    m_pos.x = g_scratch_mtx.t.x;
    m_pos.y = g_scratch_mtx.t.y;
    m_pos.z = g_scratch_mtx.t.z;
    FxVec3 lsl;
    vec3_lsl(&lsl, &m_pos, 3);
    m_pos.x = lsl.x;
    m_pos.y = lsl.y;
    m_pos.z = lsl.z;
    return &g_scratch_mtx;
}

extern dCamera_c *g_camera;
/* the camera */

void dActor_c::earthquake(const FxVec3 &pos, fx32 magnitude) {
    g_camera->shake_from_point(&pos, magnitude);
}

int dActor_c::on_yoshi_try_eat()
{
    return 0;
}

void dActor_c::on_turn_into_egg(daPly_c &player) {
    kill_and_track_in_death_table();
}

int dActor_c::is_egg_homing_target()
{
    return 1;
}

void dActor_c::on_ground_pounded(dActor_c &pounder)
{
}

void dActor_c::on_attacked1(dActor_c &attacker) {}

void dActor_c::on_attacked2(dActor_c &attacker) {}

void dActor_c::on_kicked(dActor_c &kicker)
{
}

void dActor_c::on_pushed(dActor_c &pusher) {}

void dActor_c::on_hit_by_cannon_blasted_char(dActor_c &attacker) {}

void dActor_c::on_hit_by_mega_char(daPly_c &player) {}

void dActor_c::on_hit_from_underneath(dActor_c &attacker) {}

int dActor_c::on_aimed_at_with_egg()
{
    return EGG_AIM_DISTANCE;
}

FxVec3 dActor_c::on_aimed_at_with_egg_return_vec()
{
    FxVec3 result;
    result.x = m_pos.x;
    result.y = m_pos.y;
    result.z = m_pos.z;
    result.y += on_aimed_at_with_egg();
    return result;
}

/* Spawns actor 0x14a, daObjNumber_c, the number that pops up over an actor. */
dActor_c *dActor_c::spawn_number(const FxVec3 &pos, u32 value, bool pack_low_nibble, u16 delay,
                                dActor_c *owner) {
    daObjNumber_c *number;

    /* sm64ds-coop: a silver number past 5 is shown as 5. Its file has six pictures, 0 to 5, and btp_apply_frame stops
       the game past them; two consoles can each keep the same star, so a set can count to 6 (BoB 3 2J, BOT-NAV, l77) */
    if (pack_low_nibble)
        value = (value > 5 ? 5 : value) | OBJ_NUMBER_SHOWN_PARAM;
    number = static_cast<daObjNumber_c *>(spawn(ACTOR_ID_OBJ_NUMBER, value, pos, 0, m_area_id, -1));

    if (number == 0)
        return number;

    number->m_delay = delay;
    return number->set_owner(owner);
}

extern u8 g_current_star_id;
/* the star index this mission was entered for */
extern s8 g_current_sublevel;
/* the current sublevel id */
extern dActor_c *g_star_markers[12];
void set_star_marker(s32 slot, dActor_c *actor, s32 marker_type);
int is_star_collected_in_cur_level(s32 star_idx);

s32 dActor_c::track_star(u32 star_idx, u32 marker_type)
{
    s32 type = marker_type;

    if (marker_type == 2) {
        if (star_idx != g_current_star_id) {
            if (sublevel_to_level(g_current_sublevel) <= COURSE_RAINBOW_CRUISE)
                return -1;
        }
        if (is_star_collected_in_cur_level(star_idx))
            type = 3;
    }

    s8 slot;
    for (slot = 0; slot < 12; slot++) {
        if (g_star_markers[slot] == 0) {
            set_star_marker(slot, this, type);
            return slot;
        }
    }
    return -1;
}

void dActor_c::untrack_star(s8 &star_id)
{
    s8 slot = star_id;
    if (slot < 0)
        return;

    set_star_marker(slot, 0, 2);
    star_id = -1;
}

dActor_c *dActor_c::untrack_and_spawn_star(s8 &track_star_id, u32 star_id,
                                  const FxVec3 &spawn_pos, u8 how_to_spawn_star)
{
    untrack_star(track_star_id);

    /* 0xb2 is the star actor. */
    return spawn(ACTOR_ID_STAR, star_id | (how_to_spawn_star << 4), spawn_pos, 0,
                 m_area_id, -1);
}

extern unsigned char g_level_entry_band;
/* WDW's water level, 0..2 */
/* WDW's water heights by level, in 20.12; get_water_height_wdw indexes it by
   the level. */
extern const int s_wdw_water_heights[3] = {
    FX32_CONST(45),
    FX32_CONST(1000),
    FX32_CONST(2750),
};
/* the water height for each level */

/* In area 0 of sublevel 0x15 (WDW), the current water height; anywhere else,
   the actor's own height. */
s32 dActor_c::get_water_height_wdw()
{
    s32 height = m_pos.y;
    if (g_current_sublevel == SUBLEVEL_WATER_CITY && m_area_id == 0) {
        unsigned int level = g_level_entry_band;
        if (level >= 3)
            level = 2;
        height = s_wdw_water_heights[level];
    }
    return height;
}

/* the blue coin's two model files */
extern ModelFileRef g_coin_blue_poly4_model_file;
extern ModelFileRef g_coin_blue_poly32_model_file;

void dActor_c::load_blue_coin_model() {
    dExtSimpleModel_c::load_file(g_coin_blue_poly4_model_file);
    dExtSimpleModel_c::load_file(g_coin_blue_poly32_model_file);
}

void dActor_c::unload_blue_coin_model() {
    g_coin_blue_poly4_model_file.release();
    g_coin_blue_poly32_model_file.release();
}

void dActor_c::poof_dust()
{
    FxVec3 pos;
    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    poof_dust_at(pos);
}
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
#define coop_particle_simple ParticleFx::EffectSystem::new_simple
#else
void *coop_particle_simple(u32, fx32, fx32, fx32); /* sm64ds-coop: our player's dust goes to the others */
#endif

void dActor_c::poof_dust_at(const FxVec3 &pos)
{
    coop_particle_simple(PTCL_POOF_DUST_A, pos.x, pos.y, pos.z);
    coop_particle_simple(PTCL_POOF_DUST_B, pos.x, pos.y, pos.z);
}

void dActor_c::triple_poof_dust()
{
    FxVec3 pos;
    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    triple_poof_dust_at(pos);
}

void dActor_c::triple_poof_dust_at(const FxVec3 &pos)
{
    coop_particle_simple(PTCL_TRIPLE_POOF_A, pos.x, pos.y, pos.z);
    coop_particle_simple(PTCL_TRIPLE_POOF_B, pos.x, pos.y, pos.z);
    coop_particle_simple(PTCL_TRIPLE_POOF_C, pos.x, pos.y, pos.z);
}

void dActor_c::small_poof_dust()
{
    FxVec3 pos;
    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    disappear_poof_dust_at(pos);
}

void dActor_c::disappear_poof_dust_at(const FxVec3 &pos)
{
    coop_particle_simple(PTCL_DISAPPEAR_POOF_A, pos.x, pos.y, pos.z);
    coop_particle_simple(PTCL_DISAPPEAR_POOF_B, pos.x, pos.y, pos.z);
}

/* spawn_ground_puff at this actor's position. */
int dActor_c::spawn_ground_puff_here(int do_raycast) {
    FxVec3 pos;
    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    return spawn_ground_puff(&pos, do_raycast);
}

/* Particle 0xb3 25.0 above pos, optionally first dropping pos onto the
   ground below it; pos is moved. The actor is only the member receiver. */
int dActor_c::spawn_ground_puff(FxVec3 *pos, int do_raycast) {
    if (do_raycast) {
        dBgCh_Gnd rc;
        pos->y += FX32_CONST(50);
        rc.set_obj_and_pos(*pos, 0);
        if (rc.detect_clsn())
            pos->y = rc.clsn_y;
    }
    pos->y += FX32_CONST(25);
    return (int)coop_particle_simple(PTCL_GROUND_PUFF, pos->x, pos->y, pos->z);
}

/* landing_dust and huge_landing_dust call each other's `...At` worker; the names
   are imported and the ROM really is crossed (see dActor_c.h).
   sm64ds-coop: their bodies are coop_dust (mods/extra/coop_world.cpp: a walker's
   its decider's only, the others' at its word), r2 1 for the huge one. */
extern "C" void coop_dust(dActor_c *a, bool do_raycast, int huge);
asm void dActor_c::landing_dust(bool do_raycast)
{
    mov r2, #0
    b coop_dust
}

/* Particle 0xb2 40.0 above pos, optionally first dropping pos onto the
   ground below it; pos is moved. */
void dActor_c::huge_landing_dust_at(FxVec3 &pos, bool do_raycast) {
    if (do_raycast) {
        dBgCh_Gnd rc;
        pos.y += FX32_CONST(50);
        rc.set_obj_and_pos(pos, 0);
        if (rc.detect_clsn())
            pos.y = rc.clsn_y;
    }
    pos.y += FX32_CONST(40);
    coop_particle_simple(PTCL_LANDING_DUST, pos.x, pos.y, pos.z);
}

asm void dActor_c::huge_landing_dust(bool do_raycast)
{
    mov r2, #1
    b coop_dust
}

/* As huge_landing_dust_at, with particle 0xb1 raised 90.0. */
void dActor_c::landing_dust_at(FxVec3 &pos, bool do_raycast) {
    if (do_raycast) {
        dBgCh_Gnd rc;
        pos.y += FX32_CONST(50);
        rc.set_obj_and_pos(pos, 0);
        if (rc.detect_clsn())
            pos.y = rc.clsn_y;
    }
    pos.y += FX32_CONST(90);
    coop_particle_simple(PTCL_HUGE_LANDING_DUST, pos.x, pos.y, pos.z);
}

/* spawn_boss_landing_dust at this actor's position; its void * result is ignored here. */
void dActor_c::spawn_boss_landing_dust_here(int do_raycast) {
    FxVec3 pos;
    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    spawn_boss_landing_dust(&pos, do_raycast);
}

/* As spawn_ground_puff, with particle 0x1b raised 120.0 instead of 25.0. */
void *dActor_c::spawn_boss_landing_dust(FxVec3 *pos, int do_raycast) {
    if (do_raycast) {
        dBgCh_Gnd rc;
        pos->y += FX32_CONST(50);
        rc.set_obj_and_pos(*pos, 0);
        if (rc.detect_clsn())
            pos->y = rc.clsn_y;
    }
    pos->y += FX32_CONST(120);
    return coop_particle_simple(PTCL_BOSS_LANDING_DUST, pos->x, pos->y, pos->z);
}

unsigned int death_table_get_bit(int id);

int dActor_c::get_bit_in_death_table()
{
    return death_table_get_bit(m_death_table_id);
}

void death_table_set_bit(int id);

extern "C" void coop_track_death(int id);
void dActor_c::track_in_death_table()
{
#if COOP_NATIVE
    death_table_set_bit(m_death_table_id);
#else
    coop_track_death(m_death_table_id); /* sm64ds-coop: death_table_set_bit + mirror the kill */
#endif
}

extern "C" void death_table_clear_bit(int id);

void dActor_c::untrack_in_death_table()
{
    death_table_clear_bit(m_death_table_id);
}

void dActor_c::kill_and_track_in_death_table()
{
    track_in_death_table();
    mark_for_destruction();
}

dActor_c *dActor_c::spawn_sound_obj(u32 sound_obj_param) {
    return spawn(ACTOR_ID_SOUND_OBJ, sound_obj_param, m_pos, 0, m_area_id, -1);
}

/* play_sub's distance for the is-it-finished poll. */
static const int POOL_DIST = 34679;
namespace Audio {

int play_secret_sound(dActor_c *actor, u16 *counter) {
    if (*counter < 75) {
        Audio::play_sub(NCS_BGM_NAZO, SOUND_VOLUME_DUCKED, SOUND_VOLUME_MAX, FX32_CONST(107), 0);
        *counter += 1;
    } else if (Audio::play_sub(NCS_BGM_NAZO, SOUND_VOLUME_MAX, 0, POOL_DIST, 0)) {
        return 1;
    }
    return 0;
}
}

namespace Audio {

int play_small_secret_sound(dActor_c *actor, u16 *counter) {
    if (*counter < 25) {
        Audio::play_sub(NCS_BGM_HAPPY, SOUND_VOLUME_DUCKED, SOUND_VOLUME_MAX, FX32_CONST(107), 0);
        *counter += 1;
    } else if (Audio::play_sub(NCS_BGM_HAPPY, SOUND_VOLUME_MAX, 0, POOL_DIST, 0)) {
        return 1;
    }
    return 0;
}
}

int play_star_sound(dActor_c *actor, u16 *counter) {
    if (*counter < 105) {
        Audio::play_sub(NCS_BGM_STAR, SOUND_VOLUME_DUCKED, SOUND_VOLUME_MAX, FX32_CONST(107), 0);
        *counter += 1;
    } else if (Audio::play_sub(NCS_BGM_STAR, SOUND_VOLUME_MAX, 0, POOL_DIST, 0)) {
        return 1;
    }
    return 0;
}

void dActor_c::make_vanish_luigi_work(dCc_c &clsn)
{
    daPly_c *player;

    clsn.flags &= ~2;

    player = closest_player();
    if (player == 0)
        return;

    if (player->m_is_vanish)
        clsn.flags |= 2;
}

/* make_vanish_luigi_work again, taking the cylinder by pointer; the ROM keeps
   both copies. */
void dActor_c::make_vanish_luigi_work_by_ptr(dCc_c *clsn) {
    daPly_c *player;

    clsn->flags &= ~2;
    player = closest_player();
    if (player == 0)
        return;
    if (player->m_is_vanish)
        clsn->flags |= 2;
}

/* True only while the actor is off screen (m_flags 0x08), nothing forces it to
   think, and the closest player is at least threshold away. */
int dActor_c::is_too_far_away_from_player(fx32 threshold) {
    if (g_session_state == 0) {
        int off_screen = (m_flags & 8) != 0;
        if (off_screen != 0) {
            if (dist_to_c_player() >= threshold)
                return 1;
        }
    }
    return 0;
}

/* surface_info_get_normal returns the hit surface's normal. The definition takes the
   surface address as an int. */
int surface_info_get_normal(int surface);

bool dActor_c::detect_raycast_clsn(FxVec3 &start, FxVec3 &end, bool store_hit_pos)
{
    dBgCh_Lin ray;
    ray.set_obj_and_line(start, end, 0);
    if (ray.detect_clsn()) {
        if (store_hit_pos) {
            FxVec3 *hit_pos = &ray.line_end;
            FxVec3 *normal = (FxVec3 *)surface_info_get_normal((int)&ray.surface);
            int x = hit_pos->x + normal->x;
            int z = hit_pos->z + normal->z;
            int y = hit_pos->y + normal->y;
            end.x = x;
            end.y = y;
            end.z = z;
        }
        return true;
    }
    return false;
}

/* re-hosted arm9 data */
/* The entry-scene, title-screen, download and actor globals between
   CutsceneScript's state and the actor list: the title cursor and list, the
   minigame menu row and page, the view matrix and its inverse, the actor
   update masks. Interior labels keep their symbols.txt addresses. */
u8 g_vs_course_index[388];

