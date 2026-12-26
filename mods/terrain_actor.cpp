//cpp
/* dBgActor_c -- the base of the level-object family (ov002).
 *
 * Platforms, lifts, blocks: a model, a moving mesh collider, and the matrix
 * pinning the collider to the model. Kill (slot 31) is the one virtual this
 * class adds -- and the key function, so this TU owns the vtable with D1/D0
 * dragged in beside it. Mega Mario launches these actors flying via
 * kill_by_mega_char/update_kill_by_mega_char; is_clsn_in_range* toggle the collider by
 * camera distance. Size is asserted in include/dBgActor_c.h (0x320).
 * The TU ends with the collision events a mover sends to the object whose
 * collider it hit (first in this file).
 *
 * Written last-to-first: mwccarm emits one .text section per function in
 * reverse source order. Do not reorder.
 *
 * deslop leftovers:
 * - update_model_matrix_about_pivot keeps its ROM label: the mega-knockback model-matrix
 *   helper, called only from update_kill_by_mega_char. It is a member: the ROM
 *   places it between Kill and update_kill_by_mega_char.
 * - daPly_c is only forward-declared here, so the closest player's position
 *   is read through a dActor_c cast rather than pulling in daPly_c.h.
 * - g_scratch_mtx is the shared scratch matrix; no header owns it, TU-local.
 */
#include "game/actor/terrain_actor.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "engine/collision/terrain_world.h"
#include "engine/collision/terrain_query_ray.h"
#include "engine/collision/terrain_query_actor.h"
#include "game/player/player_actor.h"
#include "audio/sound_player.h"
#include "engine/math/matrix_stack.h"
#include "engine/math/calc.h"
#include "nitro/fx/fx_trigonometry.h"

#define BG_ACTOR_ID_PLAYER    191
#define BG_ACTOR_ID_KI_HASIRA 58
#define BG_ACTOR_ID_SLIDE_BOX 313
#define BG_PUNCH_REACH        100
#define BG_KICK_REACH         150
#define BG_WARIO_REACH        130

/* --- Collision events. ------------------------------
 *
 * The character side of a hit on a level object: given the mover's dBgCh_Actr
 * (its mesh collider checker) and the mover, find the actor that owns the
 * collider it touched -- a dBgActor_c -- and deliver one dActor_c event to it.
 * One function per event, written from the top slot down:
 *
 *   notify_floor_ground_pounded          floor    -> on_ground_pounded          (slot 21)
 *   notify_wall_attacked1               wall     -> on_attacked1              (slot 22)
 *   notify_front_attacked2              ray      -> on_attacked2              (slot 23)
 *   notify_front_kicked                 ray      -> on_kicked                 (slot 24)
 *   notify_wall_pushed                  wall     -> on_pushed                 (slot 25)
 *   notify_wall_hit_by_cannon_blasted_char  wall     -> on_hit_by_cannon_blasted_char (slot 26)
 *   notify_hit_by_mega_char               any      -> on_hit_by_mega_char          (slot 27)
 *   notify_ceiling_hit_from_underneath    ceiling  -> on_hit_from_underneath      (slot 28)
 *   check_hazard_surfaces               ceiling/wall hazards that hurt the player
 *
 * Callers are daPly_c, daBmb_c and daObjBlockS_c. They take the mover as the
 * event's `other'. The two ray functions cast a line from 60 units above the
 * mover along its facing -- 100 units for on_attacked2, 150 for on_kicked, 130
 * for either when the mover's create_param is 2 -- and copy the hit record out of
 * the line checker before asking it for the collider ID.
 *
 * Leftovers: C linkage and each caller's own scalar spelling of these names
 * are kept (decl_common.h declares three of them and daObjBlockS_c a fourth;
 * their parameter types stay agreeable with those). The ceiling and any-hit
 * queries on dBgCh_Actr have no member declaration yet and are called by ROM
 * label. The ray and ceiling hits are copied into a local dBgPi by its
 * implicit copy constructor, and its destructor runs on every exit. */

extern "C" {
/* dBgCh_Actr queries (src/engine/collision/d_bg_ch_actr.cpp), not yet
   declared in dBgCh_Actr.h. */
int d_bg_ch_actr_is_on_ceiling(dBgCh_Actr *clsn); /* m_sphere_clsn.flags & 0x10: the ceiling bit */
void *d_bg_ch_actr_get_under_result(void *clsn); /* m_sphere_clsn.get_under_result(): the ceiling hit */
/* d_a_ply_methods.cpp: sets 0x20 in daPly_c::m_state_flags. */
void mark_hit_level_object(daPly_c *player);
}

/* Is this actor of the given kind? An int-returning inline: the ROM
   materialises the 0/1 result before it branches on it. */
static inline int is_actor_id(const dActor_c *actor, int id) {
    return actor->actor_id_value == id;
}

#include "engine/collision/terrain_event.h"
#include "coop.h" /* sm64ds-coop: hits on level objects go through coop_object_event */
#if COOP_NOLS /* sm64ds-coop 1.4 (WP-D): no lockstep. Our player's hit plays here, then its
   result goes to the others: coop_wpd_hit (mods/extra/coop_world/w_wpd.inc), in
   coop_object_event's place (the lockstep's: it only passed the hit on) */
extern "C" void coop_wpd_hit(dActor_c *owner, dActor_c *other, int kind);
#undef COOP_OPT_NATIVE_DIRECT
#define COOP_OPT_NATIVE_DIRECT 0
#define coop_object_event coop_wpd_hit
#endif

int TerrainContactEvent::notify_floor_ground_pounded(dActor_c *other) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    if (clsn->is_on_ground()) {
        dBgPi *hit = clsn->get_floor_result();
        if (hit->get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_ground_pounded(*other);
#else
                coop_object_event(owner, other, COOP_OBJ_POUND);
#endif
                return 1;
            }
        }
    }
    return 0;
}

int TerrainContactEvent::notify_wall_attacked1(dActor_c *other) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    if (clsn->is_on_wall()) {
        dBgPi *hit = clsn->get_wall_result();
        if (hit->get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_attacked1(*other);
#else
                coop_object_event(owner, other, COOP_OBJ_ATK1);
#endif
                return 1;
            }
        }
    }
    return 0;
}

int TerrainContactEvent::notify_front_attacked2(dActor_c *mover) {
    FxVec3 start, end;

    dBgCh_Lin line;

    FxVec3 *pos = &mover->m_pos;
    int x = pos->x;
    start.x = x;
    int y = pos->y;
    start.y = y;
    int z = pos->z;
    end.x = x;
    end.z = z;
    start.z = z;
    start.y = y + FX32_CONST(60);
    end.y = y + FX32_CONST(60);

    int reach = BG_PUNCH_REACH;
    if (mover->create_param == 2)
        reach = BG_WARIO_REACH;
    end.x += reach * FX_SinIdx((u16)mover->m_angle.y >> 4);
    end.z += reach * FX_CosIdx((u16)mover->m_angle.y >> 4);

    line.set_obj_and_line(start, end, mover);
    if (line.detect_clsn()) {
        if (is_actor_id(mover, BG_ACTOR_ID_PLAYER))
            ((daPly_c *)mover)->mark_hit_level_object();
        dBgPi hit(line);
        if (hit.get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit.get_clsn_id());
            if (owner) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_attacked2(*mover);
#else
                coop_object_event(owner, mover, COOP_OBJ_ATK2);
#endif
                return 1;
            }
        }
    }
    return 0;
}

int TerrainContactEvent::notify_front_kicked(dActor_c *mover) {
    FxVec3 start, end;

    dBgCh_Lin line;

    FxVec3 *pos = &mover->m_pos;
    int x = pos->x;
    start.x = x;
    int y = pos->y;
    start.y = y;
    int z = pos->z;
    end.x = x;
    end.z = z;
    start.z = z;
    start.y = y + FX32_CONST(60);
    end.y = y + FX32_CONST(60);

    int reach = BG_KICK_REACH;
    if (mover->create_param == 2)
        reach = BG_WARIO_REACH;

    end.x += reach * FX_SinIdx((u16)mover->m_angle.y >> 4);
    end.z += reach * FX_CosIdx((u16)mover->m_angle.y >> 4);

    line.set_obj_and_line(start, end, mover);

    if (line.detect_clsn()) {
        if (is_actor_id(mover, BG_ACTOR_ID_PLAYER))
            ((daPly_c *)mover)->mark_hit_level_object();

        dBgPi hit(line);
        if (hit.get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit.get_clsn_id());
            if (owner) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_kicked(*mover);
#else
                coop_object_event(owner, mover, COOP_OBJ_KICK);
#endif
                return 1;
            }
        }
    }

    return 0;
}

#if COOP_NOLS /* sm64ds-coop: no lockstep: a push block our player pushes is ours, its last place
   out once the push is over (the grab token, mods/extra/coop_world/w_held.inc). In Thumb: retail's
   room holds it and its hook */
extern "C" void coop_world_held_pushed(dActor_c *a, const dActor_c *by);
#pragma thumb on
#endif
int TerrainContactEvent::notify_wall_pushed(dActor_c *other) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    if (clsn->is_on_wall()) {
        dBgPi *hit = clsn->get_wall_result();
        if (hit->get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
                owner->on_pushed(*other);
#if COOP_NOLS
                coop_world_held_pushed(owner, other);
#endif
                return 1;
            }
        }
    }
    return 0;
}
#if COOP_NOLS
#pragma thumb off
#endif

int TerrainContactEvent::notify_wall_hit_by_cannon_blasted_char(dActor_c *other) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    if (clsn->is_on_wall()) {
        dBgPi *hit = clsn->get_wall_result();
        if (hit->get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_hit_by_cannon_blasted_char(*other);
#else
                coop_object_event(owner, other, COOP_OBJ_CANNON);
#endif
                return 1;
            }
        }
    }
    return 0;
}

int TerrainContactEvent::notify_hit_by_mega_char(daPly_c *player) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    dBgPi *hit;
    dActor_c *owner;
    if (clsn->is_on_wall() || clsn->is_on_ground() || d_bg_ch_actr_is_on_ceiling(clsn)) {
        hit = clsn->get_sphere_result();
        if (hit->get_clsn_id() != -1) {
            owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_hit_by_mega_char(*player);
#else
                coop_object_event(owner, (dActor_c *)player, COOP_OBJ_MEGA);
#endif
                return 1;
            }
        }
    }
    return 0;
}

int TerrainContactEvent::notify_ceiling_hit_from_underneath(dActor_c *other) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    if (d_bg_ch_actr_is_on_ceiling(clsn)) {
        dBgPi *hit = clsn->get_sphere_result();
        if (hit->get_clsn_id() != -1) {
            dActor_c *owner = dActor_c::find_with_id(hit->get_clsn_id());
            if (owner != 0) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                owner->on_hit_from_underneath(*other);
#else
                coop_object_event(owner, other, COOP_OBJ_UNDER);
#endif
                return 1;
            }
        }
    }
    return 0;
}

/* Only for the player (actor ID 0xbf): a ceiling owned by actor ID 0x3a hurts
 * for 3, a wall owned by actor ID 0x139 hurts for 1 and plays sound 0xb5 at
 * that actor; both with knockback 0xc000. clsn is the mover's dBgCh_Actr
 * (daPly_c::m_mesh_clsn at +0x380). The ceiling hit is copied into a local
 * dBgPi first, so it takes the lowest stack slot; each hurt point is a
 * FxVec3 scoped to its own branch. The scalar Hurt ABI remains a measured
 * reconstruction boundary. */

int TerrainContactEvent::check_hazard_surfaces(dActor_c *player) {
    dBgCh_Actr *clsn = (dBgCh_Actr *)this;
    dActor_c *owner;

    if (!is_actor_id(player, BG_ACTOR_ID_PLAYER))
        return 0;

    if (d_bg_ch_actr_is_on_ceiling(clsn)) {
        dBgPi hit(*(const dBgPi *)d_bg_ch_actr_get_under_result(clsn));
        if (hit.get_clsn_id() != -1) {
            owner = dActor_c::find_with_id(hit.get_clsn_id());
            if (owner != 0 && is_actor_id(owner, BG_ACTOR_ID_KI_HASIRA)) {
                FxVec3 hurt_from;
                {
                    FxVec3 *from = &player->m_pos;
                    hurt_from.x = from->x;
                    hurt_from.y = from->y;
                    hurt_from.z = from->z;
                }
                ((daPly_c *)player)->hurt(hurt_from, 3, FX32_CONST(12), 1, 0, 1);
                return 1;
            }
        }
    }

    if (clsn->is_on_wall()) {
        dBgPi *wall_hit = clsn->get_wall_result();
        if (wall_hit->get_clsn_id() != -1) {
            owner = dActor_c::find_with_id(wall_hit->get_clsn_id());
            if (owner != 0 && is_actor_id(owner, BG_ACTOR_ID_SLIDE_BOX)) {
                FxVec3 hurt_from2;
                {
                    FxVec3 *from = &owner->m_pos;
                    hurt_from2.x = from->x;
                    hurt_from2.y = from->y;
                    hurt_from2.z = from->z;
                }
                if (((daPly_c *)player)->hurt(hurt_from2, 1, FX32_CONST(12), 1, 0, 1) != 0)
                    Audio::play_bank0(NCS_SE_PT_ENEMY_HIT, owner->m_cam_space_pos);
                return 1;
            }
        }
    }
    return 0;
}

/* Base step, vptr store, then m_model and m_mesh_collider in declaration order:
 * the compiler's own sequence, so the body is empty. */
dBgActor_c::dBgActor_c()
{
}

/* Same enable/disable-by-distance as is_clsn_in_range, except an off-screen actor
 * (m_flags & 8) always drops its collider, and radius 0 unconditionally enables
 * instead of falling back to the clip volume. */
int dBgActor_c::is_clsn_in_range_on_screen(fx32 radius, fx32 y_offset) {
    int off_screen = (m_flags & 8) != 0;
    if (off_screen) {
        if (m_mesh_collider.is_enabled())
            m_mesh_collider.disable();
        return 0;
    }
    if (radius == 0) {
        if (!m_mesh_collider.is_enabled())
            m_mesh_collider.enable_for(this);
    } else {
        FxVec3 center;
        center.x = m_pos.x;
        center.y = m_pos.y;
        center.z = m_pos.z;
        if (y_offset == 0)
            center.y += m_clip_offset_y;
        else
            center.y += y_offset;
        daPly_c *player = closest_player();
        int dist = vec3_dist(&center, &player->m_pos);
        if (dist > radius) {
            if (m_mesh_collider.is_enabled())
                m_mesh_collider.disable();
            return 0;
        }
        if (!m_mesh_collider.is_enabled())
            m_mesh_collider.enable_for(this);
    }
    return 1;
}

/* Keeps the mesh collider in the world only while the closest player is within
 * radius of (pos + y_offset). Zero radius falls back to the clip volume
 * (m_clip_radius, shifted into fx32); zero y_offset to m_clip_offset_y. */
int dBgActor_c::is_clsn_in_range(fx32 radius, fx32 y_offset) {
    FxVec3 center;
    center.x = m_pos.x;
    center.y = m_pos.y;
    center.z = m_pos.z;
    if (radius == 0)
        radius = m_clip_radius << 3;
    if (y_offset == 0)
        center.y += m_clip_offset_y;
    else
        center.y += y_offset;
    daPly_c *player = closest_player();
    int dist = vec3_dist(&center, &player->m_pos);
    if (dist > radius) {
        if (m_mesh_collider.is_enabled())
            m_mesh_collider.disable();
        return 0;
    }
    if (!m_mesh_collider.is_enabled())
        m_mesh_collider.enable_for(this);
    return 1;
}

/* Rebuilds the model matrix from the yaw and drops the position into its
 * translation row at 1/8 scale, the model-space unit. */
void dBgActor_c::update_model_pos_and_rot_y()
{
    matrix4_x3_from_rotation_y(&m_model.mat4x3, m_angle.y);
    m_model.mat4x3.t.x = m_pos.x >> 3;
    m_model.mat4x3.t.y = m_pos.y >> 3;
    m_model.mat4x3.t.z = m_pos.z >> 3;
}

/* The collider follows the model: copy its matrix, overwrite the translation
 * with the actor position, and hand it to the collider. */
void dBgActor_c::update_clsn_pos_and_rot()
{
    m_clsn_mat = m_model.mat4x3;
    m_clsn_mat.t.x = m_pos.x;
    m_clsn_mat.t.y = m_pos.y;
    m_clsn_mat.t.z = m_pos.z;
    m_mesh_collider.transform(m_clsn_mat, m_angle.y);
}

/* One frame of the mega-knockback flight kill_by_mega_char starts: probe 200
 * units ahead along the launch heading and reverse it into a wall, tumble by
 * the per-frame angle steps, integrate, and Kill() when the fuse runs out.
 * Callers (pushblock, signpost, ski lift, Bill Blaster) pass the X step and a
 * model-pivot height; nonzero return means "still flying". */
int dBgActor_c::update_kill_by_mega_char(s16 ang_step_x, s16 ang_step_y, s16 ang_step_z, fx32 pivot_y) {
    FxVec3 probe;
    FxVec3 ray_end;
    FxVec3 sum;

    if (m_mega_knockback == 0)
        return 0;

    probe.x = 0;
    probe.y = 0;
    probe.z = FX32_CONST(200);
    ray_end.x = 0;
    ray_end.y = 0;
    ray_end.z = 0;
    matrix4_x3_from_rotation_y(&g_scratch_mtx, m_prev_angle.y);
    MTX_MultVec43(&probe, &g_scratch_mtx, &ray_end);
    vec3_add(&sum, &m_pos, &ray_end);
    ray_end = sum;

    dBgCh_Lin ray;
    ray.set_obj_and_line(m_pos, ray_end, this);
    if (ray.detect_clsn())
        m_prev_angle.y += DEG(180);
    m_angle.x += ang_step_x;
    m_angle.y += ang_step_y;
    m_angle.z += ang_step_z;
    update_pos(0);
    if (dec_if_above0_byte(&m_mega_knockback_timer) == 0)
        kill();
    update_model_matrix_about_pivot(pivot_y);
    return 1;
}

/* The mega-knockback model matrix: actor position at 1/8 scale, rotated about
 * a pivot pivot_y above it (translate up, rotate, translate back). */
void dBgActor_c::update_model_matrix_about_pivot(int pivot_y) {
    FxVec3 model_pos;
    vec3_asr(&model_pos, &m_pos, 3);
    matrix4_x3_from_translation(&g_scratch_mtx, model_pos.x, model_pos.y, model_pos.z);
    matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, 0, pivot_y >> 3, 0);
    matrix4_x3_apply_in_place_to_rotation_zxy_ext(&g_scratch_mtx, m_angle.x, m_angle.y, m_angle.z);
    matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, 0, -pivot_y >> 3, 0);
    m_model.mat4x3 = g_scratch_mtx;
}

/* Slot 31, the one virtual this class adds (and the key function). Poof 100
 * units up, dust at the actor, sound, gone.
 *
 * MEMBERWISE, NOT `dust_pos = pos`. FxVec3 declares a destructor (see
 * types.h), so it is non-POD, and a whole-object assignment compiles to an
 * ldm/stm pair -- four instructions where the ROM has six. Three field
 * stores are what the cartridge does. */
void dBgActor_c::kill()
{
    FxVec3 pos;
    FxVec3 dust_pos;
    fx32 x = m_pos.x;
    fx32 y = m_pos.y + FX32_CONST(100);
    fx32 z = m_pos.z;
    pos.x = x;
    pos.y = y;
    pos.z = z;
    ParticleFx::EffectSystem::new_simple(PTCL_BG_ACTOR_BREAK, pos.x, pos.y, pos.z);
    dust_pos.x = pos.x;
    dust_pos.y = pos.y;
    dust_pos.z = pos.z;
    poof_dust_at(dust_pos);
    Audio::play_bank3(NCS_SE_SCT_BLOCK_BURST, m_cam_space_pos);
    mark_for_destruction();
}

/* Mega Mario's shockwave hits: shake the ground, arm the knockback flight
 * (20 u/frame away from the player, 30 up, gravity 2, 30-frame fuse), and
 * take the mesh collider out of the world. */
void dBgActor_c::kill_by_mega_char(daPly_c &player) {
    FxVec3 v;
    v.x = m_pos.x;
    v.y = m_pos.y;
    v.z = m_pos.z;
    earthquake(v, FX32_CONST(1500));
    m_mega_knockback = 1;
    m_vert_accel = -FX32_CONST(2);
    m_terminal_velocity = -FX32_CONST(60);
    m_horz_speed = FX32_CONST(20);
    m_speed.y = FX32_CONST(30);
    m_prev_angle.y = vec3_horz_angle(&player.m_pos, &m_pos);
    m_mega_knockback_timer = 30;
    if (m_mesh_collider.is_enabled())
        m_mesh_collider.disable();
}

/* Nothing forces D0/D1 here: this TU defines Kill (slot 31), the class's key
 * function, so the vtable is emitted here and drags both destructor variants
 * with it. */
