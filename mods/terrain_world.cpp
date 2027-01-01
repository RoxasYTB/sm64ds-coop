//cpp
/* The mesh colliders' list and their movers' transforms: the decomp's unit, one function of it changed
   (clear_active_mesh_colliders). */
#include "engine/collision/terrain_world.h"
#include "engine/collision/terrain_mesh.h"
#include "engine/collision/terrain_query.h"
#include "engine/collision/surface_params.h"
#include "game/stage/stage_scene.h"
#include "game/actor/game_actor.h"
#include "game/game_decls.h"

extern "C" {
u8 g_default_clps[0x68];
}
extern int clps_is_water(int* clps_words);

void dBgW_Kc::set_depth_dir_min_dot(fx32 value)
{
    depth_dir_min_dot = value;
}

void dBgW_Kc::set_edge_tolerance_shift(int value)
{
    if (value < 0)
        value = 0;
    edge_tolerance_shift = value;
}

dBgW::dBgW()
{
    reset();
}

dBgW::~dBgW()
{ }

void dBgW::reset()
{
    owner = 0;
    owner_unique_id = -1;
    slot_idx = NUM_MESH_COLLIDERS;
    before_clsn_callback = 0;
    stood_on_callback = 0;
    clip_radius = -FX32_ONE;
    clip_offset_y = 0;
}

void dBgW::unused_hook()
{ }

void dBgW::set_actor(dActor_c* actor)
{
    if (actor == 0) {
        owner = 0;
        owner_unique_id = -1;
    } else {
        owner = actor;
        owner_unique_id = actor->unique_id;
    }
}

bool dBgCh::should_pass_through_impl(
        void* unused, const SurfaceParams& surface_properties, const dBgCh& query, bool check_type14
)
{
    int* clps_words = (int*)&surface_properties;
    bool rule_applies = false;

    if (clps_is_water(clps_words)) {
        rule_applies = true;
        if (query.is_detecting_water() == 0)
            return true;
    }
    if (clps_is_toxic(clps_words)) {
        rule_applies = true;
        if (query.is_detecting_toxic() == 0)
            return true;
    }
    if (surface_properties.is_camera_pass_through()) {
        rule_applies = true;
        if (query.is_camera_mode() != 0)
            return true;
    }
    if (surface_properties.is_camera_only()) {
        rule_applies = true;
        if (query.is_camera_mode() == 0)
            return true;
    }
    if (surface_properties.get_surface_type() == SURFACE_TYPE_VANISH_WALL) {
        rule_applies = true;
        if (query.is_ignoring_vanish_surfaces())
            return true;
    }
    if (check_type14 && surface_properties.get_surface_type() == 0x14) {
        rule_applies = true;
        if (query.is_ignoring_type14_walls())
            return true;
    }
    if (!rule_applies && query.is_detecting_ordinary() == 0)
        return true;
    return false;
}

int dBgW::detect_clsn(dBgCh_Gnd& ray)
{
    return 0;
}

int dBgW::detect_clsn(dBgCh_Lin& ray)
{
    return 0;
}

int dBgW::detect_clsn(dBgCh_SphCrr& sphere)
{
    return 0;
}

void dBgW::before_clsn(dBgPi& res, dActor_c* actor, FxVec3& pos, Vector316* motion_ang, Vector316* ang)
{
    before_clsn_callback(*this, actor, res, pos, motion_ang, ang);
}

int dBgW::transform_pos(const FxVec3& pos, FxVec3& res)
{
    return 0;
}

s16 dBgW::get_angular_vel_y()
{
    return 0;
}

void dBgW::get_velocity(FxVec3& res)
{
    res.z = 0;
    res.y = res.z;
    res.x = res.y;
}

int dBgW::get_slot_index() const
{
    return slot_idx;
}

void dBgW::set_slot_index(int slot)
{
    slot_idx = slot;
}

void dBgW::clear_slot_index()
{
    slot_idx = NUM_MESH_COLLIDERS;
}

int dBgW::is_enabled()
{
    return slot_idx != NUM_MESH_COLLIDERS;
}

void dBgW::set_before_clsn_callback(BeforeClsnCallback callback)
{
    before_clsn_callback = callback;
}

BeforeClsnCallback dBgW::get_before_clsn_callback() const
{
    return before_clsn_callback;
}

void dBgW::set_stood_on_callback(on_stood_upon callback)
{
    stood_on_callback = callback;
}

on_stood_upon dBgW::get_stood_on_callback() const
{
    return stood_on_callback;
}

dActor_c* dBgW::get_actor() const
{
    return owner;
}

s32 dBgW::get_actor_unique_id() const
{
    return owner_unique_id;
}

void dBgW::set_clip_radius(fx32 radius)
{
    clip_radius = radius;
}

fx32 dBgW::get_clip_radius() const
{
    return clip_radius;
}

void dBgW::set_clip_offset_y(fx32 offset_y)
{
    clip_offset_y = offset_y;
}

fx32 dBgW::get_clip_offset_y() const
{
    return clip_offset_y;
}

void dBgW::update_pos_with_transform(
        dBgW& clsn, dActor_c* clsn_actor, dBgPi& res, FxVec3& pos, Vector316* motion_ang, Vector316* ang
)
{
    FxVec3 prev_pos;
    prev_pos.x = pos.x;
    prev_pos.y = pos.y;
    prev_pos.z = pos.z;
    if (!clsn.transform_pos(prev_pos, pos))
        return;
}

void dBgW::update_angs_with_angular_vel_y(
        dBgW& clsn, dActor_c* clsn_actor, dBgPi& res, FxVec3& pos, Vector316* motion_ang, Vector316* ang
)
{
    int angular_velocity_y = clsn.get_angular_vel_y();
    if (ang)
        ang->y += angular_velocity_y;
    if (motion_ang)
        motion_ang->y += angular_velocity_y;
}

void dBgW::update_pos_and_angs(
        dBgW& clsn, dActor_c* clsn_actor, dBgPi& res, FxVec3& pos, Vector316* motion_ang, Vector316* ang
)
{
    update_pos_with_transform(clsn, clsn_actor, res, pos, motion_ang, ang);
    update_angs_with_angular_vel_y(clsn, clsn_actor, res, pos, motion_ang, ang);
}

void dBgW::update_pos_with_velocity(
        dBgW& clsn, dActor_c* clsn_actor, dBgPi& res, FxVec3& pos, Vector316* motion_ang, Vector316* ang
)
{
    FxVec3 velocity;
    clsn.get_velocity(velocity);
    pos.x += velocity.x;
    pos.y += velocity.y;
    pos.z += velocity.z;
}

/* sm64ds-coop (1.4.1, issue #65): as a level loads (dScStage_c::init_resources, its actors not made yet) no shadow of the
   level before may stay listed either: dExtShadowModel_c::init_model takes no care of one already in the list (a player's,
   queued twice in the last frame before the change: its own next then), whose destructor leaves it at the list's head,
   freed; clean_all, at the load's end, then followed what came in its memory (a data abort at the ending's castle; an
   emulator reads on). reset_mesh_colliders, below, has the loop (smaller than retail's) */
extern dExtShadowModel_c* s_shadow_model_list;
#pragma dont_inline on
void clear_active_mesh_colliders(void)
{
    s_shadow_model_list = 0;
    dScStage_c::reset_mesh_colliders();
}
#pragma dont_inline reset

void dScStage_c::reset_mesh_colliders()
{
    int slot;
    for (slot = 0; slot < NUM_MESH_COLLIDERS; slot++)
        g_active_mesh_colliders[slot] = 0;
}

void stage_render_hook_stub(void)
{ }

int dBgW::enable_for(dActor_c* actor)
{
    for (s32 slot = 0; slot < NUM_MESH_COLLIDERS; slot++) {
        if (g_active_mesh_colliders[slot] == 0) {
            set_actor(actor);
            set_slot_index(slot);
            g_active_mesh_colliders[slot] = this;
            return 1;
        }
    }
    return 0;
}

int dBgW::disable()
{
    int slot = get_slot_index();
    if (slot != NUM_MESH_COLLIDERS) {
        clear_slot_index();
        g_active_mesh_colliders[slot] = 0;
    }
    return 1;
}
