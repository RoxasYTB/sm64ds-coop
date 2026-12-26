//cpp
/* sm64ds-coop: the retail unit, two calls of on_stood_on to mods/extra (WP-B4, 1.4 no lockstep) */
enum DaObjEwbIceCAssetId {
    ASSET_EWB_ICE_A_BMD = 0x05e7,
    ASSET_EWB_ICE_A_KCL = 0x05e8,
    ASSET_EWB_ICE_B_BMD = 0x05e9,
    ASSET_EWB_ICE_B_KCL = 0x05ea,
    ASSET_EWB_ICE_C_BMD = 0x05eb,
    ASSET_EWB_ICE_C_KCL = 0x05ec
};

#pragma defer_codegen off

#include "game/actors/object/chilly_arena_ice.h"
#include "game/actors/boss/chief_chilly.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "nitro/fx/fx_types.h"
#include "engine/math/approach.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "engine/math/matrix_stack.h"
#include "nitro/fx/fx_trigonometry.h"
#include "engine/math/calc.h"
#include "audio/sound_ids.h"
#include "coop.h"

#if COOP_NOLS /* sm64ds-coop (1.4, WP-B4, mods/extra/coop_world/w_b4_ex.inc): Chief Chilly landed on this piece:
                 it sinks (the arena falls) where the level authority decides, the others on its event
                 (the calls of on_stood_on go there, the same size) */
extern "C" int coop_b4_ice_break_a(daObjEwbIce_c* ice, DaObjEwbIceState* state);
#define COOP_B4_ICE_BREAK(st) coop_b4_ice_break_a(this, st)
#else
#define COOP_B4_ICE_BREAK(st) set_state(st)
#endif

#define EWB_ICE_VARIANT_A 0
#define EWB_ICE_VARIANT_B 1
#define EWB_ICE_VARIANT_C 2
#define EWB_ICE_SLOT_STRIDE 0xc

struct CLPSBlock;

struct EwbIceFileSlot {
    SharedFileRef* file;
    u8 pad[8];
};
struct EwbIceClpsSlot {
    CLPSBlock* clps;
    u8 pad[8];
};
typedef char EwbIceFileSlotMustBe0xc[sizeof(EwbIceFileSlot) == 0xc ? 1 : -1];
typedef char EwbIceClpsSlotMustBe0xc[sizeof(EwbIceClpsSlot) == 0xc ? 1 : -1];

struct DaObjEwbIceState {
    int (daObjEwbIce_c::*enter)();
    int (daObjEwbIce_c::*update)();
};
typedef char DaObjEwbIceStateMustBe0x10[sizeof(DaObjEwbIceState) == 0x10 ? 1 : -1];

extern ModelFileRef g_ewb_ice_a_model_file;
extern ModelFileRef g_ewb_ice_b_model_file;
extern ModelFileRef g_ewb_ice_c_model_file;
extern CollisionFileRef g_ewb_ice_a_collision_file;
extern CollisionFileRef g_ewb_ice_b_collision_file;
extern CollisionFileRef g_ewb_ice_c_collision_file;

extern DaObjEwbIceState s_ewb_ice_report_state;
extern DaObjEwbIceState s_ewb_ice_sink_state;
extern DaObjEwbIceState s_ewb_ice_arena_state;

enum {
    ACTOR_EWB_ICE_A = 0xaa,
    ACTOR_EWB_ICE_B = 0xab,
    ACTOR_EWB_ICE_C = 0xac,
    ACTOR_KING_DONKETU = 0xda,

    REPORT_FRAMES = 3,
    ARENA_FRAMES = 100,
    SINK_FRAMES = 400,
    SINK_QUIET_BELOW = 397,
    SINK_SOUND_AT = 387,

    WOBBLE_AMP = 0x400,
    WOBBLE_STEP = 0x800,
    WOBBLE_APPROACH = 0x40000,
    spl_ash_drop = 0x12c000,
    KILL_RISE = 0x32000,
    SURFACE_ABOVE_VOID = 0x96000,
    DEATH_BELOW_VOID = 0xc8000,
    FALL_ACCEL = 0xa000,
    SINK_SPEED = 0x14000,
    TILT_TARGET = 0x2000,
    TILT_STEP = 0x80
};

extern "C" { }
void play_bank3_sound_at_position(unsigned int id, const FxVec3* pos);

extern int g_level_min_y;

u8 s_ewb_ice_c_spawn_count[4];
u8 s_ewb_ice_b_spawn_count[4];
extern char s_ewb_ice_model_column[];
extern char s_ewb_ice_collision_column[];
extern char s_ewb_ice_clps_column[];
extern DaObjEwbIceState s_ewb_ice_settled_state;

daObjEwbIce_c::~daObjEwbIce_c()
{ }

int daObjEwbIce_c::state_settled_update()
{
    return 1;
}

int daObjEwbIce_c::state_settled_enter()
{
    FxVec3 pos;
    int y;

    m_wobble_phase = 0;

    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    pos.x = m_pos.x;
    y = m_pos.y;
    pos.y = y;
    pos.z = m_pos.z;
    pos.y = y - spl_ash_drop;
    ParticleFx::EffectSystem::new_simple(PTCL_EWB_ICE_SETTLE_A, pos.x, pos.y, pos.z);
    ParticleFx::EffectSystem::new_simple(PTCL_EWB_ICE_SETTLE_B, pos.x, pos.y, pos.z);
    play_bank3_sound_at_position(NCS_SE_SCT_KID_STAGE_FALL, &m_cam_space_pos);
    return 1;
}

int daObjEwbIce_c::state_arena_update()
{
    m_wobble_amp = WOBBLE_AMP;
    if (dec_if_above0_short(&m_timer) != 0) {
        s16 angle;
        s32 amp;
        int sine;

        m_wobble_phase += WOBBLE_STEP;
        angle = m_wobble_phase;
        amp = m_wobble_amp;
        sine = FX_SinIdx(((int)((unsigned)(angle << 16) >> 16)) >> 4);
        m_angle.x = (s16)(amp + FX_MUL(amp, sine));
        approach_linear(m_wobble_amp, 0, WOBBLE_APPROACH);
        return 1;
    }
    m_angle.x = 0;
    m_vert_accel = -FALL_ACCEL;
    update_pos(0);
    if (m_variant == EWB_ICE_VARIANT_A) {
        int surface = g_level_min_y + SURFACE_ABOVE_VOID;
        if (surface > m_pos.y) {
            m_pos.y = surface;
            m_timer = 0;
            m_vert_accel = 0;
            m_speed.y = 0;
            set_state(&s_ewb_ice_settled_state);
        }
    }
    return 1;
}

int daObjEwbIce_c::state_arena_enter()
{
    m_timer = ARENA_FRAMES;
    m_terminal_velocity = -DEATH_BELOW_VOID;
    return 1;
}

int daObjEwbIce_c::state_sink_update()
{
    update_pos(0);
    if (m_timer < SINK_QUIET_BELOW) {
        m_vert_accel = 0;
        m_speed.y = 0;
        if (m_timer == SINK_SOUND_AT)
            play_bank3_sound_at_position(NCS_SE_SCT_KID_STAGE_CRUMBLE, &m_cam_space_pos);
        if (m_timer < SINK_SOUND_AT) {
            m_vert_accel = -FALL_ACCEL;
            approach_linear(m_angle.x, TILT_TARGET, TILT_STEP);
        }
    }
    if (dec_if_above0_short(&m_timer) == 0 || g_level_min_y - DEATH_BELOW_VOID > m_pos.y) {
        mark_for_destruction();
    }
    return 1;
}

int daObjEwbIce_c::state_sink_enter()
{
    int neg = -SINK_SPEED;
    m_timer = SINK_FRAMES;
    m_vert_accel = neg;
    m_terminal_velocity = neg;
    return 1;
}

int daObjEwbIce_c::state_report_update()
{
    if (dec_if_above0_short(&m_timer) == 1) {
        char* boss = (char*)dActor_c::find_with_actor_id(ACTOR_KING_DONKETU, 0);
        if (boss != 0) {
            switch (actor_id_value) {
                case ACTOR_EWB_ICE_A:
                    m_boss_id = ((dActor_c*)boss)->unique_id;
                    break;
                case ACTOR_EWB_ICE_B: {
                    char* slot = boss + m_spawn_index * EWB_ICE_SLOT_STRIDE;
                    ((daKing_Donketu_c*)slot)->m_waypoints_a[0].x = m_pos.x;
                    ((daKing_Donketu_c*)slot)->m_waypoints_a[0].y = m_pos.y;
                    ((daKing_Donketu_c*)slot)->m_waypoints_a[0].z = m_pos.z;
                    break;
                }
                case ACTOR_EWB_ICE_C: {
                    char* slot = boss + m_spawn_index * EWB_ICE_SLOT_STRIDE;
                    ((daKing_Donketu_c*)slot)->m_waypoints_b[0].x = m_pos.x;
                    ((daKing_Donketu_c*)slot)->m_waypoints_b[0].y = m_pos.y;
                    ((daKing_Donketu_c*)slot)->m_waypoints_b[0].z = m_pos.z;
                    break;
                }
            }
        }
    }
    return 1;
}

int daObjEwbIce_c::state_report_enter()
{
    return 1;
}

int daObjEwbIce_c::set_state(DaObjEwbIceState* state)
{
    m_state = state;
    if (m_state->enter == 0)
        return 1;
    return (this->*(m_state->enter))();
}

void daObjEwbIce_c::kill()
{
    FxVec3 pos;
    FxVec3 dust;

    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    pos.y += KILL_RISE;
    ParticleFx::EffectSystem::new_simple(PTCL_BG_ACTOR_BREAK, pos.x, pos.y, pos.z);
    dust = pos;
    poof_dust_at(dust);
    Audio::play_bank3(NCS_SE_SCT_BLOCK_BURST, m_cam_space_pos);
}

int daObjEwbIce_c::cleanup_resources()
{
    if (m_mesh_collider.is_enabled())
        m_mesh_collider.disable();
    ((EwbIceFileSlot*)s_ewb_ice_model_column)[m_variant].file->release();
    ((EwbIceFileSlot*)s_ewb_ice_collision_column)[m_variant].file->release();
    return 1;
}

int daObjEwbIce_c::render()
{
    m_model.render(0);
    return 1;
}

int daObjEwbIce_c::behavior()
{
    if (m_state->update != 0)
        (this->*(m_state->update))();
    matrix4_x3_from_rotation_xyz_ext(&m_model.mat4x3, m_angle.x, m_angle.y, m_angle.z);
    m_model.mat4x3.t.x = m_pos.x >> 3;
    m_model.mat4x3.t.y = m_pos.y >> 3;
    m_model.mat4x3.t.z = m_pos.z >> 3;
    update_clsn_pos_and_rot();
    return 1;
}

int daObjEwbIce_c::init_resources()
{
    BMDFile* bmd;
    KCLFile* kcl;

    switch (actor_id_value) {
        case ACTOR_EWB_ICE_A:
            m_timer = REPORT_FRAMES;
            m_variant = EWB_ICE_VARIANT_A;
            break;
        case ACTOR_EWB_ICE_B:
            m_timer = REPORT_FRAMES;
            m_spawn_index = s_ewb_ice_b_spawn_count[0];
            s_ewb_ice_b_spawn_count[0]++;
            m_variant = EWB_ICE_VARIANT_B;
            break;
        case ACTOR_EWB_ICE_C:
            m_timer = REPORT_FRAMES;
            m_spawn_index = s_ewb_ice_c_spawn_count[0];
            s_ewb_ice_c_spawn_count[0]++;
            m_variant = EWB_ICE_VARIANT_C;
            break;
    }

    bmd = dExtSimpleModel_c::load_file(*((EwbIceFileSlot*)s_ewb_ice_model_column)[m_variant].file);
    m_model.set_file(bmd, 1, -1);
    matrix4_x3_from_rotation_xyz_ext(&m_model.mat4x3, m_angle.x, m_angle.y, m_angle.z);
    m_model.mat4x3.t.x = m_pos.x >> 3;
    m_model.mat4x3.t.y = m_pos.y >> 3;
    m_model.mat4x3.t.z = m_pos.z >> 3;
    update_clsn_pos_and_rot();

    {
        u8 variant = m_variant;
        kcl = dBgW_Kc::load_file(*((EwbIceFileSlot*)s_ewb_ice_collision_column)[variant].file);
        m_mesh_collider.set_file(
                kcl,
                m_clsn_mat,
                FX32_CONST(1.0),
                m_angle.y,
                *(((EwbIceClpsSlot*)s_ewb_ice_clps_column)[variant].clps)
        );
    }
    m_mesh_collider.set_before_clsn_callback(&dBgW::update_pos_with_transform);
    m_mesh_collider.set_stood_on_callback((::on_stood_upon)&on_stood_upon);
    m_mesh_collider.enable_for(this);

    m_unused_word = 0;
    m_boss_id = 0;
    set_state(&s_ewb_ice_report_state);
    return 1;
}

void daObjEwbIce_c::on_stood_on(dActor_c* other)
{
    daKing_Donketu_c* boss = static_cast<daKing_Donketu_c*>(other);
    int is_boss = other->actor_id_value == ACTOR_KING_DONKETU;
    if (is_boss == 0)
        return;
    if (m_state != &s_ewb_ice_report_state)
        return;
    boss->m_waypoint_cursor = m_spawn_index;
    if (m_spawn_index != boss->m_landed_waypoint)
        return;
    if (m_variant != EWB_ICE_VARIANT_A)
        COOP_B4_ICE_BREAK(&s_ewb_ice_sink_state);
    else
        COOP_B4_ICE_BREAK(&s_ewb_ice_arena_state);
}

#pragma push
#pragma long_calls on
void daObjEwbIce_c::on_stood_upon(dBgW* collider, daObjEwbIce_c* ice, dActor_c* other)
{
    ice->on_stood_on(other);
}
#pragma pop

daObjEwbIce_c* da_obj_ewb_ice_c_class_init_ewb_ice_c(void)
{
    return new daObjEwbIce_c;
}

daObjEwbIce_c* da_obj_ewb_ice_c_class_init_ewb_ice_b(void)
{
    return new daObjEwbIce_c;
}

daObjEwbIce_c* da_obj_ewb_ice_c_class_init_ewb_ice_a(void)
{
    return new daObjEwbIce_c;
}

ModelFileRef g_ewb_ice_a_model_file(ASSET_EWB_ICE_A_BMD);
ModelFileRef g_ewb_ice_b_model_file(ASSET_EWB_ICE_B_BMD);
ModelFileRef g_ewb_ice_c_model_file(ASSET_EWB_ICE_C_BMD);
CollisionFileRef g_ewb_ice_a_collision_file(ASSET_EWB_ICE_A_KCL);
CollisionFileRef g_ewb_ice_b_collision_file(ASSET_EWB_ICE_B_KCL);
CollisionFileRef g_ewb_ice_c_collision_file(ASSET_EWB_ICE_C_KCL);

DaObjEwbIceState s_ewb_ice_report_state = {
    &daObjEwbIce_c::state_report_enter,
    &daObjEwbIce_c::state_report_update,
};
DaObjEwbIceState s_ewb_ice_sink_state = {
    &daObjEwbIce_c::state_sink_enter,
    &daObjEwbIce_c::state_sink_update,
};
DaObjEwbIceState s_ewb_ice_arena_state = {
    &daObjEwbIce_c::state_arena_enter,
    &daObjEwbIce_c::state_arena_update,
};
DaObjEwbIceState s_ewb_ice_settled_state = {
    &daObjEwbIce_c::state_settled_enter,
    &daObjEwbIce_c::state_settled_update,
};
