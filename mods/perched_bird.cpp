//cpp
/* sm64ds-coop: the retail unit, each bird drawing from a stream of its own (WP-C, 1.4, DESYNC.md §2) */
#pragma defer_codegen off
#include "game/actors/object/perched_bird.h"
#include "game/game_common.h"
#include "game/player/player_actor.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "engine/math/approach.h"
#include "engine/math/matrix_stack.h"
#include "engine/math/calc.h"
#include "msl/msl_core.h"
#include "engine/math/course_random.h"
#include "audio/sound_ids.h"

#define S_BIRD_N_PARAM_MASK 0xf

#define S_BIRD_POS_SHIFT 3

#define S_BIRD_SHADOW_ALPHA 15
#define S_BIRD_TARGET_Z -FX32_CONST(3990)
#define S_BIRD_TARGET_PITCH_Y -FX32_CONST(10000)
#define S_BIRD_FOLLOW_DIST_DIVISOR 25
#define S_BIRD_PITCH_STEP 0x8c
#define S_BIRD_YAW_STEP 0x320
#define S_BIRD_BANK_STEP 0x258
#define S_BIRD_MAX_BANK DEG(67.5)
#define S_BIRD_FOLLOWER_PARAM 0x10
#define S_BIRD_PITCH_BASE 5000
#define S_BIRD_PITCH_RANGE 4000
#define S_BIRD_SCATTER_RANGE 400
#define S_BIRD_SCATTER_OFFSET 160

#define MFLAG_THINK_WHILE_INVISIBLE 0x10000

#define ACTOR_SBIRD 343

#define SBIRD_STATE_SPAWN_FLOCK 0
#define SBIRD_STATE_WAIT_FOR_PLAYER 1
#define SBIRD_STATE_LAUNCH_FLOCK 2
#define SBIRD_STATE_FLY 3

typedef void (daSBird_c::*bird_state)();

struct SBirdStateTable {
    bird_state slots[4];

    SBirdStateTable()
    {
        slots[0] = &daSBird_c::state_spawn_flock;
        slots[1] = &daSBird_c::state_wait_for_player;
        slots[2] = &daSBird_c::state_launch_flock;
        slots[3] = &daSBird_c::state_fly;
    }
};

extern SBirdStateTable s_s_bird_states;

/* (sm64ds-coop) every draw of a bird from its own stream, m_target_pos.y (retail wrote it at init and never read
   it), not the actors' shared one: seeded at its init by its place (a flock's leader its own, a follower the
   place its leader drew for it), it moves on only at its draws (its state's changes). So a flock comes out the
   same on every console (its followers' places, their slope at their flight); its flight starting as a player
   comes near (2000) stays each console's own. */
#define Random() ((u32)random_int_internal(&m_target_pos.y))

daSBird_c::~daSBird_c()
{ }

void daSBird_c::attach_to_leader(int ownerID)
{
    m_is_leader = 0;
    m_owner_id = ownerID;
}

void daSBird_c::state_fly()
{
    update_pos(0);
    dActor_c* owner = dActor_c::find_with_id(m_owner_id);
    if (owner == 0 || owner->m_pos.y > FX32_CONST(3000)) {
        mark_for_destruction();
        return;
    }

    FxVec3 diff;
    if (m_is_leader) {
        FxVec3 d1;
        vec3_sub(&d1, &m_target_pos, &m_pos);
        diff = d1;
        s32 hl = vec3_horz_len(&diff);
        m_target_pitch = CoreLib::atan2(hl, m_pos.y + S_BIRD_TARGET_PITCH_Y);
        m_target_yaw = CoreLib::atan2(diff.z, diff.x);
    } else {
        FxVec3 d2;
        vec3_sub(&d2, &owner->m_pos, &m_pos);
        diff = d2;
        s32 hl = vec3_horz_len(&diff);
        m_target_pitch = CoreLib::atan2(hl, -diff.y);
        m_target_yaw = CoreLib::atan2(diff.z, diff.x);
        m_fly_speed = VEC_Mag(&diff) / S_BIRD_FOLLOW_DIST_DIVISOR + FX32_CONST(20);
    }

    approach_linear(m_prev_angle.x, m_target_pitch, S_BIRD_PITCH_STEP);
    approach_linear(m_prev_angle.y, m_target_yaw, S_BIRD_YAW_STEP);

    s32 dd = (s16)(m_prev_angle.y - m_target_yaw);
    if (dd < -S_BIRD_MAX_BANK)
        dd = -S_BIRD_MAX_BANK;
    else if (dd > S_BIRD_MAX_BANK)
        dd = S_BIRD_MAX_BANK;
    m_bank = (s16)dd;
    approach_linear(m_angle.z, m_bank, S_BIRD_BANK_STEP);

    m_horz_speed = FX_MUL(m_fly_speed, FX_CosIdx((u16)m_prev_angle.x >> 4));
    m_speed.y = FX_MUL(m_fly_speed, FX_SinIdx((u16)m_prev_angle.x >> 4));
}

void daSBird_c::state_launch_flock()
{
    if (m_is_leader) {
        daPly_c* player = closest_player();
        if (player != 0) {
            FxVec3 copy;
            FxVec3 diff;
            vec3_sub(&diff, &m_pos, &player->m_pos);
            copy.x = diff.x;
            copy.y = diff.y;
            copy.z = diff.z;
            if (vec3_horz_len(&copy) > FX32_CONST(2000))
                return;
            int n = create_param & S_BIRD_N_PARAM_MASK;
            if (n > 1) {
                for (int i = 0; i < n - 1; i++) {
                    daSBird_c* follower = (daSBird_c*)dActor_c::spawn(
                            ACTOR_SBIRD, S_BIRD_FOLLOWER_PARAM, m_pos, 0, m_area_id, -1
                    );
                    if (follower)
                        follower->attach_to_leader(unique_id);
                }
            }
            m_target_pos.x = -FX32_CONST(20);
            m_target_pos.z = S_BIRD_TARGET_Z;
        } else {
            return;
        }
        play_bank3_sound_at(NCS_SE_SCT_BIRD_FLY, &m_cam_space_pos);
    }
    m_prev_angle.x = S_BIRD_PITCH_BASE - Random() % S_BIRD_PITCH_RANGE;
    m_prev_angle.y = Random() >> 16;
    m_fly_speed = FX32_CONST(40);
    m_state = SBIRD_STATE_FLY;
    m_flags &= ~MFLAG_THINK_WHILE_INVISIBLE;
}

void daSBird_c::state_wait_for_player()
{
    if (m_is_leader) {
        daPly_c* player = closest_player();
        if (player != 0) {
            FxVec3 copy;
            FxVec3 diff;
            int len;
            vec3_sub(&diff, &m_pos, &player->m_pos);
            copy.x = diff.x;
            copy.y = diff.y;
            copy.z = diff.z;
            len = vec3_horz_len(&copy);
            if (len > FX32_CONST(2000))
                return;
        }
        play_bank3_sound_at(NCS_SE_SCT_BIRD_FLY, &m_cam_space_pos);
    } else {
        daSBird_c* leader = (daSBird_c*)dActor_c::find_with_id(m_owner_id);
        if (leader == 0) {
            mark_for_destruction();
            return;
        }
        if (leader->m_state != SBIRD_STATE_FLY)
            return;
    }
    m_prev_angle.x = S_BIRD_PITCH_BASE - Random() % S_BIRD_PITCH_RANGE;
    m_fly_speed = FX32_CONST(40);
    m_state = SBIRD_STATE_FLY;
    m_flags &= ~MFLAG_THINK_WHILE_INVISIBLE;
}

void daSBird_c::state_spawn_flock()
{
    if (m_is_leader) {
        int n = create_param & S_BIRD_N_PARAM_MASK;
        if (n > 1) {
            Vector316 rot = m_prev_angle;
            for (int i = 0; i < n - 1; i++) {
                FxVec3 pos;
                pos.x = m_pos.x
                        + (int)((Random() % S_BIRD_SCATTER_RANGE) - S_BIRD_SCATTER_OFFSET) * FX32_CONST(1);
                pos.y = m_pos.y;
                pos.z = m_pos.z
                        + (int)((Random() % S_BIRD_SCATTER_RANGE) - S_BIRD_SCATTER_OFFSET) * FX32_CONST(1);
                rot.y = (short)(rot.y + (short)(Random() >> 16));
                daSBird_c* follower = (daSBird_c*)dActor_c::spawn(ACTOR_SBIRD, 0, pos, &rot, m_area_id, -1);
                if (follower)
                    follower->attach_to_leader(unique_id);
            }
        }
        m_target_pos.x = -FX32_CONST(20);
        m_target_pos.z = S_BIRD_TARGET_Z;
    }
    m_state = SBIRD_STATE_WAIT_FOR_PLAYER;
}

s32 daSBird_c::cleanup_resources()
{
    g_bird_fly_animation_file.release();
    g_bird_model_file.release();
    return 1;
}

void daSBird_c::on_pending_destroy()
{ }

s32 daSBird_c::render()
{
    m_anm_model.render(0);
    return 1;
}

s32 daSBird_c::behavior()
{
    (this->*s_s_bird_states.slots[m_state])();
    FxVec3 scaled_pos;
    vec3_asr(&scaled_pos, &m_pos, S_BIRD_POS_SHIFT);
    MatrixStack::trans_s(scaled_pos.x, scaled_pos.y, scaled_pos.z);
    m_angle.y = m_prev_angle.y;
    matrix4_x3_apply_in_place_to_rotation_z(&MatrixStack::get(), m_angle.z);
    MatrixStack::yrot_m(m_angle.y);
    m_anm_model.mat4x3 = MatrixStack::get();
    drop_shadow_rad_height(
            m_shadow_model, m_anm_model.mat4x3, FX32_CONST(30), FX32_CONST(2000), S_BIRD_SHADOW_ALPHA
    );
    m_anm_model.advance();
    return 1;
}

s32 daSBird_c::init_resources()
{
    BMDFile* model_file = dExtSimpleModel_c::load_file(g_bird_model_file);
    m_anm_model.set_file(model_file, 1, 1);
    BCAFile* anim_file = dExtFrameCtrl_c::load_file(g_bird_fly_animation_file);
    m_anm_model.set_anim((BCAFile*)anim_file, ANIM_LOOP, FX32_ONE, 0);
    m_shadow_model.init_cylinder();
    m_pos.y += FX32_CONST(10);
    m_vert_accel = 0;
    m_terminal_velocity = -FX32_CONST(50);
    m_is_leader = 1;
    m_owner_id = unique_id;
    m_target_pos.x = m_pos.x;
    m_target_pos.y = m_pos.x ^ m_pos.z; /* (sm64ds-coop) its stream's seed: its place */
    m_target_pos.z = m_pos.z;
    m_state = SBIRD_STATE_SPAWN_FLOCK;
    return 1;
}

daSBird_c* da_s_bird_c_class_init()
{
    return new daSBird_c();
}

ModelFileRef g_bird_model_file(1080);
AnimationFileRef g_bird_fly_animation_file(1081);

SBirdStateTable s_s_bird_states;
