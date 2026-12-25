//cpp
/* sm64ds-coop: the retail unit, a few calls to mods/extra and its state change branched there (WP-B4, 1.4 no lockstep) */
enum DaKingDonketuCAssetId {
    ASSET_KING_ICE_DONKETU_DAMAGE_BCA = 0x0354,
    ASSET_KING_ICE_DONKETU_DEAD_BCA = 0x0355,
    ASSET_KING_ICE_DONKETU_HIT_BCA = 0x0356,
    ASSET_KING_ICE_DONKETU_JUMP_ED_BCA = 0x0357,
    ASSET_KING_ICE_DONKETU_JUMP_ST_BCA = 0x0358,
    ASSET_KING_ICE_DONKETU_MODEL_BMD = 0x0359,
    ASSET_KING_ICE_DONKETU_WAIT_BCA = 0x035a,
    ASSET_KING_ICE_DONKETU_WALK_BCA = 0x035b
};

#pragma defer_codegen off

#include "game/game_common.h"
#include "game/actors/boss/chief_chilly.h"
#include "game/game_decls.h"
#include "engine/math/calc.h"
#include "base_types.h"
#include "engine/file/shared_file_ref.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "engine/save/save_file.h"
#include "menu/message/message_screen.h"
#include "game/player/player_actor.h"
#include "game/camera/camera.h"
#include "engine/collision/terrain_query_ray.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "audio/sound_player.h"
#include "msl/msl_core.h"
#include "engine/math/approach.h"
#include "engine/math/course_random.h"
#include "audio/sound_ids.h"
#include "game/player/player_dialog_ids.h"
#include "coop.h"

#if COOP_NOLS /* sm64ds-coop (1.4, WP-B4, mods/extra/coop_world/w_b4_ex.inc): calls of the retail code go there,
                 the same size (no function of this unit grows): the talks (intro, defeat) are with our own
                 player on each console; his hits on our player and ours on him sent, the others' played;
                 the frame's end keeps him for the level authority's snapshot */
extern "C" daPly_c* coop_b4_chilly_talker_a(daKing_Donketu_c* k);
extern "C" void coop_b4_chilly_hit_a(daKing_Donketu_c* k);
extern "C" void coop_b4_chilly_post_a(daKing_Donketu_c* k);
#define COOP_B4_TALKER() coop_b4_chilly_talker_a(this)
#define COOP_B4_CHILLY_HIT() coop_b4_chilly_hit_a(this)
#define COOP_B4_CHILLY_POST() coop_b4_chilly_post_a(this)
#else
#define COOP_B4_TALKER() closest_player()
#define COOP_B4_CHILLY_HIT() handle_hit()
#define COOP_B4_CHILLY_POST() update_model_and_shadow()
#endif

#define KING_DONKETU_COINS_FOR_MUSHROOM 30
#define KING_DONKETU_MAX_LEAP_HOPS 7
#define KING_DONKETU_TURN_WAIT_FRAMES 30
#define KING_DONKETU_TALK_CAMERA_HOLD_SCRIPT 2
#define KING_DONKETU_FOOT_JOINT 2
#define KING_DONKETU_DROP_RAND_MASK 7
#define KING_DONKETU_DROP_COUNT_MASK 3
#define KING_DONKETU_COIN_ANGLE_RAND_MASK 0xf
#define KING_DONKETU_KEY_SPAWN_PARAM 4
#define KING_DONKETU_EDGE_WOBBLE_FRAMES 130
#define KING_DONKETU_SLIDE_SPEED 10
#define KING_DONKETU_CHASE_PAUSE_RAND_MASK 7
#define KING_DONKETU_CHASE_PAUSE_FRAMES 15
#define KING_DONKETU_CHASE_TURN_STEP 0x1d0
#define KING_DONKETU_STEP_FRAME_A 0
#define KING_DONKETU_STEP_FRAME_B 0xe
#define KING_DONKETU_INTRO_STOMP_FRAME 7
#define KING_DONKETU_PTCL_STEP_A 0x77
#define KING_DONKETU_PTCL_STEP_B 0x78

#define KING_DONKETU_HITS_PHASE_B 2

#define KING_DONKETU_LANDED_WAYPOINT 0xff

#define KING_DONKETU_MSG_UPDATE_DEFEAT_CUTSCENE2_BASE 0xe7
#define KING_DONKETU_MSG_UPDATE_INTRO_TALK_BASE 0xe3

#define KING_DONKETU_NUM_FOOT_POS 2
#define KING_DONKETU_NUM_WAYPOINTS 8

#define KING_DONKETU_HANDLE_HIT_HIT_COOLDOWN_FRAMES 16
#define KING_DONKETU_HANDLE_HIT_STATE_TIMER_FRAMES 30
#define KING_DONKETU_ENTER_DEFEAT_CUTSCENE1_STATE_TIMER_FRAMES 50
#define KING_DONKETU_ENTER_LEAP_TO_SPAWN_STATE_TIMER_FRAMES 10
#define KING_DONKETU_ENTER_WAYPOINT_HOP_STATE_TIMER_FRAMES 2
#define KING_DONKETU_ENTER_FIRST_WAYPOINT_HOP_STATE_TIMER_FRAMES 10
#define KING_DONKETU_ENTER_EDGE_WOBBLE_STATE_TIMER_FRAMES 90
#define KING_DONKETU_UPDATE_TURN_TO_SPAWN_STATE_TIMER_FRAMES 30

#define KING_DONKETU_BLEND_FRAMES 4

#define KING_DONKETU_POS_SHIFT 3

#define KING_DONKETU_HIT_MASK (DCC_GROUND_POUND | DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK | DCC_DIVE | 0x10000)
#define KING_DONKETU_HIT_MASK_2 (DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK | DCC_FIRE | 0x10000)
#define KING_DONKETU_VULN_FLAGS (DCC_MEGA_CHARACTER | DCC_GROUND_POUND | DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK | DCC_DIVE | DCC_EGG | DCC_EXPLOSION | DCC_FIRE | 0x10000)

#define KING_DONKETU_SHADOW_ALPHA 15
#define KING_DONKETU_EMIT_RADIUS 0x14
#define KING_DONKETU_NUM_KEY_MODELS 4
#define KING_DONKETU_HITS_PHASE_A 3

#define CHASE_PHASE_WALK 0
#define CHASE_PHASE_BRAKE 1
#define CHASE_PHASE_BRAKE_AFTER_HIT 2
#define CHASE_PHASE_PAUSE 3

enum KingDonketuActorID {
    ACTOR_PLAYER = 191,
    ACTOR_SCALEUP_KINOKO = 277,
    ACTOR_OBJ_KEY = 282,
    ACTOR_COIN = 288,
    ACTOR_OBJ_BLUE_FIRE = 317
};

enum KingDonketuSound {
    SND_ANIM_FRAME_STOMP = 0x167,
    SND_CHASE_STEP = 0x168,
    SND_CHASE_BRAKE = 0x169,
    SND_REVERSE_AFTER_HURT = 0x16a,
    SND_HIT_REGISTERED = 0x16b,
    SND_BIG_LANDING = 0x16c,
    SND_HOP_LANDING = 0x16d,
    SND_HOP_LAUNCH = 0x16f,
    SND_TALK_DONE = 0x12a,
    SND_POOF = 0xbb
};

struct ChiefChillyStateView;
typedef int (ChiefChillyStateView::*PMF)();
struct ChiefChillyStateView {
    char pad[0x37c];
    PMF* current_state;
};

enum Bool {
    FALSE,
    TRUE
};

extern AnimationFileRef g_king_ice_donketu_dead_animation_file;
extern AnimationFileRef g_king_ice_donketu_walk_animation_file;
extern AnimationFileRef g_king_ice_donketu_jump_ed_animation_file;
extern ModelFileRef g_king_ice_donketu_model_model_file;
extern AnimationFileRef g_king_ice_donketu_hit_animation_file;
extern AnimationFileRef g_king_ice_donketu_damage_animation_file;
extern AnimationFileRef g_king_ice_donketu_jump_st_animation_file;
extern AnimationFileRef g_king_ice_donketu_wait_animation_file;

struct CylinderOffset {
    fx32 x, y, z;
};
extern CylinderOffset s_king_donketu_cylinder_offset;

extern daKing_Donketu_c::MachineState s_waypoint_hop_state;
extern daKing_Donketu_c::MachineState s_king_donketu_intro_talk_state;
extern daKing_Donketu_c::MachineState s_leap_to_spawn_state;
extern daKing_Donketu_c::MachineState s_intro_talk_end_state;
extern daKing_Donketu_c::MachineState s_king_donketu_chase_state;
extern daKing_Donketu_c::MachineState s_defeat_state;
extern daKing_Donketu_c::MachineState s_jump_end_state;
extern daKing_Donketu_c::MachineState s_turn_to_spawn_state;
extern daKing_Donketu_c::MachineState s_hit_reaction_state;
extern daKing_Donketu_c::MachineState s_defeat_cutscene1_state;
extern daKing_Donketu_c::MachineState s_knocked_off_edge_state;
extern daKing_Donketu_c::MachineState s_edge_wobble_state;
extern daKing_Donketu_c::MachineState s_defeat_cutscene2_state;
extern daKing_Donketu_c::MachineState s_defeat_fall_state;
extern daKing_Donketu_c::MachineState s_first_waypoint_hop_state;
extern daKing_Donketu_c::MachineState s_defeat_cutscene3_state;

extern "C" {
struct BCAFile;
extern ModelFileRef g_scale_up_kinoko_model_file;
extern short vec3_horz_angle(const FxVec3* a, const FxVec3* b);
extern void matrix4_x3_from_rotation_y(Mat4x3* m, int angle);
extern void MTX_MultVec43(const VecFx32* input, const Mat4x3* m, VecFx32* output);
extern void MTX_Concat43(void* dst, void* a, void* b);
extern dCamera_c* g_camera;
extern union Mat4x3 g_scratch_mtx;
extern void vec3_sub(FxVec3* output, const FxVec3* a, const FxVec3* b);
extern fx32 vec3_horz_len(const FxVec3* v);
extern int vec3_approach_horz(FxVec3*, FxVec3*, int);
}
int chief_chilly_change_state(ChiefChillyStateView* c, PMF* p);
extern void play_bank3_sound_at_position(unsigned int a, const FxVec3* b);
extern "C" {
extern void matrix4_x3_apply_in_place_to_rotation_x(union Mat4x3* m_f, short ang_x);

extern void vec3_asr(FxVec3* d, FxVec3* s, int sh);
extern void matrix4_x3_from_translation(union Mat4x3* m, int x, int y, int z);
extern void matrix4_x3_apply_in_place_to_rotation_xyz_ext(void* m, int x, int y, int z);
}
extern s16 vec3_vert_angle(const FxVec3* a, const FxVec3* b);
extern void unload_key_models(int kind);

daKing_Donketu_c::~daKing_Donketu_c()
{ }

void daKing_Donketu_c::renew_looped_particles()
{
    FxVec3 pos, input, output;
    int y;
    pos.x = m_pos.x;
    y = m_pos.y;
    pos.y = y;
    pos.z = m_pos.z;
    pos.y = y + FX_MUL(m_scale.x, FX32_CONST(30));

    vec3_horz_angle(&m_pos, &m_spawn_pos);
    input.z = 0;
    input.z = FX32_CONST(200);
    input.x = 0;
    input.y = 0;
    output.x = 0;
    output.y = 0;
    output.z = 0;
    matrix4_x3_from_rotation_y(&g_scratch_mtx, m_prev_angle.y);
    MTX_MultVec43(&input, &g_scratch_mtx, &output);
    pos.x = pos.x + output.x;
    pos.z = pos.z + output.z;
    mParticleId0 = ParticleFx::EffectSystem::New(mParticleId0, KING_DONKETU_PTCL_STEP_A, pos.x, pos.y, pos.z, 0, 0);
    mParticleId1 = ParticleFx::EffectSystem::New(mParticleId1, KING_DONKETU_PTCL_STEP_B, pos.x, pos.y, pos.z, 0, 0);
    if (mParticleId0 != 0) {
        ParticleFx::EffectSystem* sys = ParticleFx::EffectSystem::from_unique_id(mParticleId0);
        if (sys != 0)
            sys->emit_radius = m_scale.x * KING_DONKETU_EMIT_RADIUS;
    }
    if (mParticleId1 == 0)
        return;
    {
        ParticleFx::EffectSystem* sys = ParticleFx::EffectSystem::from_unique_id(mParticleId1);
        if (sys != 0)
            sys->emit_radius = m_scale.x * KING_DONKETU_EMIT_RADIUS;
    }
}

void daKing_Donketu_c::spawn_landing_effects(int strength)
{
    FxVec3 bone_pos;
    FxVec3 pos;
    FxVec3 offset;
    FxVec3 turned;
    FxVec3 shifted;
    FxVec3 dust_pos;
    g_camera->shake_from_point(&m_pos, strength);
    g_scratch_mtx = m_blend_anm_model.mat4x3;
    MTX_Concat43(&m_blend_anm_model.data.transforms[m_step_bone_idx], &g_scratch_mtx, &g_scratch_mtx);
    m_step_bone_idx ^= 1;
    bone_pos.x = g_scratch_mtx.t.x;
    bone_pos.y = g_scratch_mtx.t.y;
    bone_pos.z = g_scratch_mtx.t.z;
    vec3_lsl(&shifted, &bone_pos, KING_DONKETU_POS_SHIFT);
    bone_pos = shifted;
    if (m_state == &s_king_donketu_chase_state) {
        dust_pos = bone_pos;
        huge_landing_dust_at(dust_pos, 1);
        return;
    }
    pos = m_pos;
    if (m_state == &s_knocked_off_edge_state || m_state == &s_defeat_fall_state) {
        offset.x = 0;
        offset.y = 0;
        offset.z = 0;
        offset.z = -FX32_CONST(230);
        turned.x = 0;
        turned.y = 0;
        turned.z = 0;
        matrix4_x3_from_rotation_y(&g_scratch_mtx, m_angle.y);
        MTX_MultVec43(&offset, &g_scratch_mtx, &turned);
        pos.x += turned.x;
        pos.z += turned.z;
    }
    ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_STEP_A, pos.x, pos.y, pos.z);
    ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_STEP_B, pos.x, pos.y, pos.z);
}

void daKing_Donketu_c::spawn_hit_particles(dActor_c* b)
{
    FxVec3 dir, pos, aim, diff;
    s16 yaw, pitch;
    fx32 radius, horz;

    const FxVec3& target = b->m_pos;
    pos = m_pos;
    aim = target;
    radius = md_cc_ac_pos_c.radius;
    pos.y += md_cc_ac_pos_c.height;
    aim.y += FX32_CONST(70);
    vec3_sub(&diff, &aim, &pos);
    dir = diff;
    yaw = CoreLib::atan2(dir.x, dir.z);
    pitch = CoreLib::atan2(dir.y, vec3_horz_len(&dir));
    horz = FX_MUL(radius, FX_CosIdx((u16)pitch >> 4));
    pos.x += FX_MUL(horz, FX_SinIdx((u16)yaw >> 4));
    pos.y += FX_MUL(radius, FX_SinIdx((u16)pitch >> 4));
    pos.z += FX_MUL(horz, FX_CosIdx((u16)yaw >> 4));
    ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_HIT_A, pos.x, pos.y, pos.z);
    ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_HIT_B, pos.x, pos.y, pos.z);
}

s32 daKing_Donketu_c::handle_hit()
{
    dActor_c* target;
    s32 hit;
    u32 id;

    if (dec_if_above0_short(&m_hit_cooldown) != 0)
        return 0;
    id = md_cc_ac_pos_c.other_owner;
    if (id == 0)
        return 0;
    target = dActor_c::find_with_id(id);
    if (!target)
        return 0;

    hit = 0;
    if (md_cc_ac_pos_c.hit_flags & (DCC_EGG | DCC_EXPLOSION)) {
        spawn_hit_particles(this);
        m_horz_speed = FX32_CONST(32);
        hit = 1;
    }

    {
        int is_bf = (target->actor_id_value == ACTOR_PLAYER);
        if (is_bf == 1) {
            daPly_c* player = (daPly_c*)target;
            if (player->m_is_mega != 0) {
                s32 flags = md_cc_ac_pos_c.hit_flags & KING_DONKETU_HIT_MASK;
                if (flags) {
                    m_horz_speed = FX32_CONST(65);
                    hit = 1;
                }
            }
            if (hit == 0) {
                s32 flags = md_cc_ac_pos_c.hit_flags & KING_DONKETU_HIT_MASK_2;
                if (flags) {
                    spawn_hit_particles(this);
                    m_horz_speed = FX32_CONST(45);
                    hit = 1;
                }
            }
            if (hit == 0) {
                if ((md_cc_ac_pos_c.hit_flags & (DCC_MEGA_CHARACTER | DCC_GROUND_POUND | DCC_PUNCH))
                    || (player->m_is_metal != 0) || (jumped_on_by_player(md_cc_ac_pos_c, *player) != 0)) {
                    spawn_hit_particles(this);
                    m_horz_speed = FX32_CONST(32);
                    hit = 1;
                }
            }
        }
    }

    if (hit == 0) {
        if (md_cc_ac_pos_c.hit_flags & DCC_DIVE) {
            spawn_hit_particles(this);
            m_horz_speed = FX32_CONST(61);
            hit = 1;
        }
    }

    if (hit != 0) {
        s32 count;
        s32 i;
        s32 short_y;
        FxVec3 v;
        s32 rnd;

        m_hit_cooldown = KING_DONKETU_HANDLE_HIT_HIT_COOLDOWN_FRAMES;
        play_bank3_sound_at_position(SND_HIT_REGISTERED, &m_cam_space_pos);
        rnd = random_int_internal(&g_actor_rng.value);
        if (((rnd >> 8) & KING_DONKETU_DROP_RAND_MASK) == 0) {
            v.x = m_pos.x;
            v.y = m_pos.y;
            v.z = m_pos.z;
            count = (rnd >> 0xc) & KING_DONKETU_DROP_COUNT_MASK;
            v.y = v.y + FX32_CONST(100);
            if (count == 0)
                count = 1;
            i = 0;
            if (count > 0) {
                do {
                    dActor_c* actor = dActor_c::spawn(ACTOR_COIN, 0, v, 0, m_area_id, -1);
                    if (actor != 0) {
                        rnd = random_int_internal(&g_actor_rng.value);
                        short_y = ((s32)((((u32)rnd >> 8) & KING_DONKETU_COIN_ANGLE_RAND_MASK) << 0x1c))
                                >> 0x10;
                        actor->m_prev_angle.x = 0;
                        actor->m_prev_angle.y = (s16)short_y;
                        actor->m_prev_angle.z = 0;
                        actor->m_horz_speed = FX32_CONST(10);
                        if (SaveImage::is_character_unlocked(PLAYER_CHAR_WARIO) != 0) {
                            m_coins_spawned += 1;
                            if (m_coins_spawned > KING_DONKETU_COINS_FOR_MUSHROOM) {
                                dActor_c* actor2
                                        = dActor_c::spawn(ACTOR_SCALEUP_KINOKO, 0, v, 0, m_area_id, -1);
                                if (actor2 != 0) {
                                    actor2->m_prev_angle.x = 0;
                                    actor2->m_prev_angle.y = (s16)short_y;
                                    actor2->m_prev_angle.z = 0;
                                    actor2->m_horz_speed = FX32_CONST(10);
                                }
                                m_coins_spawned = 0;
                            }
                        }
                    }
                    i = i + 1;
                } while (i < count);
            }
        }
        {
            void* anim = m_state;
            if (anim != &s_edge_wobble_state && anim != &s_hit_reaction_state) {
                chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_hit_reaction_state);
            }
        }
        return 1;
    }

    FxVec3 v2;
    v2.x = m_pos.x;
    v2.y = m_pos.y;
    v2.z = m_pos.z;
    if (((daPly_c*)target)->hurt(v2, 0, FX32_CONST(20), 1, 0, 1) != 0) {
        s32* pv = &target->m_pos.x;
        ParticleFx::EffectSystem::new_simple(PTCL_CHIEF_CHILLY_HIT_PLAYER, pv[0], pv[1], pv[2]);
        if (m_state == &s_edge_wobble_state) {
            play_bank3_sound_at_position(SND_HIT_REGISTERED, &m_cam_space_pos);
            return 1;
        }
        m_prev_angle.y += DEG(180);
        play_bank3_sound_at_position(SND_REVERSE_AFTER_HURT, &m_cam_space_pos);
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_king_donketu_chase_state);
        m_blend_anm_model.set_anim(
                *(BCAFile*)g_king_ice_donketu_hit_animation_file.file_ptr,
                KING_DONKETU_BLEND_FRAMES,
                ANIM_PLAY_ONCE,
                FX32_ONE,
                0
        );
        m_blend_anm_model.speed = FX32_ONE;
        m_phase = CHASE_PHASE_BRAKE_AFTER_HIT;
        m_state_param = FX32_CONST(2);
        m_state_timer = KING_DONKETU_HANDLE_HIT_STATE_TIMER_FRAMES;
    }
    return 0;
}

int daKing_Donketu_c::update_defeat()
{
    dCamera_c* cam;
    dActor_c* spawned;
    dActor_c* found;

    volatile struct Vector316 rot;
    struct FxVec3 pos;
    cam = g_camera;
    cam->hold_for_script();
    approach_linear(m_scale.x, 0, FX32_CONST(0.03125));
    m_scale.z = m_scale.x;
    m_scale.y = m_scale.z;
    renew_looped_particles();
    if (m_scale.x < FX32_CONST(0.0625)) {
        pos.x = m_spawn_pos.x;
        pos.y = m_spawn_pos.y;
        pos.z = m_spawn_pos.z;
        DialogMessage::end_talk();
        Audio::stop_loaded_music_layer3();
        sound_set_range0();
        Audio::change_music_volume(SOUND_VOLUME_MAX, FX32_CONST(21.4));
        pos.y = pos.y + FX32_CONST(400);
        spawn_boss_landing_dust_here(1);

        {
            unsigned short a = *(unsigned short*)&m_angle.x;
            unsigned short b = *(unsigned short*)&m_angle.y;
            rot.x = b ? a : a;
            rot.y = b;
            rot.z = *(unsigned short*)&m_angle.z;
            rot.y = horz_angle_to_c_player();
        }

        spawned = dActor_c::spawn(ACTOR_OBJ_KEY, KING_DONKETU_KEY_SPAWN_PARAM, pos, 0, m_area_id, -1);
        found = dActor_c::find_with_actor_id(ACTOR_OBJ_BLUE_FIRE, 0);
        play_bank3_sound_at_position(SND_POOF, &m_cam_space_pos);
        if (found != 0) {
            struct FxVec3 fp;
            const s32* pv = &found->m_pos.x;
            fp.x = pv[0];
            fp.y = pv[1];
            fp.z = pv[2];
            poof_dust_at(fp);
            found->mark_for_destruction();
        }
        if (spawned != 0) {
            cam->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
            mark_for_destruction();
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_defeat()
{
    return 1;
}

int daKing_Donketu_c::update_defeat_cutscene3()
{
    daPly_c* pl = m_talk_player;
    m_sound_handle
            = Audio::play_long(m_sound_handle, NCS_SEQARC_SCENE, NCS_SE_SCT_KID_DOWN_LV, m_cam_space_pos, 0);
    g_camera->hold_for_script();
    renew_looped_particles();
    if (pl->get_talk_state() == PLAYER_TALK_NONE) {
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_defeat_state);
    }
    return 1;
}

int daKing_Donketu_c::enter_defeat_cutscene3()
{
    return 1;
}

int daKing_Donketu_c::update_defeat_cutscene2()
{
    struct FxVec3 msgpos[2];
    struct FxVec3 la, ps, input, output;
    daPly_c* player;
    dCamera_c* cam;

    player = COOP_B4_TALKER();
    m_sound_handle
            = Audio::play_long(m_sound_handle, NCS_SEQARC_SCENE, NCS_SE_SCT_KID_DOWN_LV, m_cam_space_pos, 0);
    if (player == 0)
        return 1;

    renew_looped_particles();

    {
        const s32* pv = &player->m_pos.x;
        msgpos[0].x = pv[0];
        msgpos[0].y = pv[1];
        msgpos[0].z = pv[2];
    }
    cam = g_camera;
    msgpos[1].x = m_pos.x;
    msgpos[1].y = m_pos.y;
    msgpos[1].z = m_pos.z;

    cam->hold_for_script();

    input.x = 0;
    input.y = 0;
    input.z = 0;
    output.x = 0;
    output.y = 0;
    output.z = 0;

    la.x = m_spawn_pos.x;
    la.y = m_spawn_pos.y;
    la.z = m_spawn_pos.z;
    ps.x = m_pos.x;
    ps.y = m_pos.y;
    ps.z = m_pos.z;

    la.y -= FX32_CONST(768);
    input.z = -FX32_CONST(1374);

    matrix4_x3_from_rotation_y(&g_scratch_mtx, m_angle.y);
    MTX_MultVec43(&input, &g_scratch_mtx, &output);

    ps.x = ps.x + output.x;
    ps.y = ps.y + FX32_CONST(512);
    ps.z = ps.z + output.z;

    cam->set_look_at(la);
    cam->set_pos(ps);

    if (player != 0) {
        int msg;
        m_talk_player = player;
        msg = (short)(m_talk_player->create_param + KING_DONKETU_MSG_UPDATE_DEFEAT_CUTSCENE2_BASE);
        Audio::change_music_volume(SOUND_VOLUME_DUCKED, FX32_CONST(21.4));
        DialogMessage::prepare_talk();
        if (m_talk_player->start_talk(*this, 1)) {
            cam->hold_for_script();
            if (m_talk_player->show_message(
                        *this, msg, &msgpos[1], 0, KING_DONKETU_TALK_CAMERA_HOLD_SCRIPT
                )) {
                play_bank3_sound_at_position(SND_TALK_DONE, &m_cam_space_pos);
                chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)(&s_defeat_cutscene3_state));
            }
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_defeat_cutscene2()
{
    return 1;
}

int daKing_Donketu_c::update_defeat_cutscene1()
{
    struct FxVec3 look, pos, input, output;
    daPly_c* player;
    dCamera_c* cam;

    m_sound_handle
            = Audio::play_long(m_sound_handle, NCS_SEQARC_SCENE, NCS_SE_SCT_KID_DOWN_LV, m_cam_space_pos, 0);

    player = COOP_B4_TALKER();
    if (player != 0 && player->m_is_airborne == 0) {
        int angle;
        player->start_talk(*this, 1);
        angle = horz_angle_to_c_player();
        player->m_angle.x = 0;
        player->m_angle.y = angle + DEG(180);
        player->m_angle.z = 0;
    }

    renew_looped_particles();

    cam = g_camera;
    cam->hold_for_script();

    input.x = 0;
    input.y = 0;
    input.z = 0;
    output.x = 0;
    output.y = 0;
    output.z = 0;

    look.x = m_pos.x;
    look.y = m_pos.y;
    look.z = m_pos.z;
    pos.x = m_spawn_pos.x;
    pos.y = m_spawn_pos.y;
    pos.z = m_spawn_pos.z;

    look.y += FX32_CONST(256);
    input.z = -FX32_CONST(1436);

    matrix4_x3_from_rotation_y(&g_scratch_mtx, m_angle.y);
    MTX_MultVec43(&input, &g_scratch_mtx, &output);

    pos.y -= FX32_CONST(256);
    pos.x = pos.x + output.x;
    pos.z = pos.z + output.z;

    cam->set_look_at(look);
    cam->set_pos(pos);

    if (m_state_timer == 0) {
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_defeat_cutscene2_state);
    }
    return 1;
}

short daKing_Donketu_c::enter_defeat_cutscene1()
{
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_dead_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    m_state_timer = KING_DONKETU_ENTER_DEFEAT_CUTSCENE1_STATE_TIMER_FRAMES;
    return 1;
}

int daKing_Donketu_c::update_jump_end()
{
    if (m_blend_anm_model.finished()) {
        m_landed_waypoint = KING_DONKETU_LANDED_WAYPOINT;
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_king_donketu_chase_state);
    }
    return 1;
}

struct BCAFile;
int daKing_Donketu_c::enter_jump_end()
{
    m_edge_recovered = 0;
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_jump_ed_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_PLAY_ONCE,
            FX32_ONE,
            0
    );
    return 1;
}

int daKing_Donketu_c::update_leap_to_spawn()
{
    u16 state = m_state_timer;
    if (state != 0) {
        if (state == 1) {
            m_blend_anm_model.set_anim(
                    *(BCAFile*)g_king_ice_donketu_jump_st_animation_file.file_ptr,
                    KING_DONKETU_BLEND_FRAMES,
                    ANIM_PLAY_ONCE,
                    FX32_ONE,
                    0
            );
            m_blend_anm_model.speed = FX32_ONE;
            m_speed.y = FX32_CONST(70);
            m_landed_waypoint = KING_DONKETU_LANDED_WAYPOINT;
            m_vert_accel = -FX32_CONST(3);
            if (m_edge_recovered != 0) {
                play_bank3_sound_at_position(SND_HOP_LAUNCH, &m_cam_space_pos);
            }
        }
        return 1;
    }
    if (m_state_scratch == 0) {
        FxVec3 offset;
        FxVec3 turned;
        s16 horz;
        approach_linear(m_angle.x, 0, DEG(45));
        horz = vec3_horz_angle(&m_pos, &m_spawn_pos);
        vec3_vert_angle(&m_pos, &m_spawn_pos);
        approach_linear(m_prev_angle.y, horz, DEG(11.25));
        offset.x = 0;
        offset.y = 0;
        offset.z = 0;
        turned.x = 0;
        turned.y = 0;
        turned.z = 0;
        if (m_hits_remaining == KING_DONKETU_HITS_PHASE_B) {
            offset.z = FX32_CONST(50);
        } else {
            offset.z = FX32_CONST(30);
        }
        matrix4_x3_from_rotation_y(&g_scratch_mtx, horz);
        MTX_MultVec43(&offset, &g_scratch_mtx, &turned);
        m_speed.x = turned.x;
        m_speed.z = turned.z;
        if (m_speed.y < 0) {
            int id = md_cc_ac_pos_c.other_owner;
            if (id != 0) {
                dActor_c* actor = dActor_c::find_with_id(id);
                if (actor != 0) {
                    enum Bool eq = (enum Bool)(actor->actor_id_value == ACTOR_PLAYER);
                    if (eq != FALSE) {
                        VecFx32 pos = *(VecFx32*)&actor->m_pos;
                        if (m_pos.y > pos.y) {
                            ((daPly_c*)actor)->crush_from_above(1);
                        }
                    }
                }
            }
        }
    }
    if (m_with_mesh_clsn.is_on_ground() != 0) {
        if (m_state_scratch == 0) {
            m_horz_speed = 0;
            m_speed.x = 0;
            m_speed.y = 0;
            m_speed.z = 0;
            spawn_landing_effects(FX32_CONST(5000));
            play_bank3_sound_at_position(SND_HOP_LANDING, &m_cam_space_pos);
        }
        if (m_hits_remaining == 1 && m_edge_recovered == 0) {
            m_landed_waypoint = 0;
            if (m_state_scratch == 0) {
                m_blend_anm_model.set_anim(
                        *(BCAFile*)g_king_ice_donketu_jump_ed_animation_file.file_ptr,
                        KING_DONKETU_BLEND_FRAMES,
                        ANIM_PLAY_ONCE,
                        FX32_ONE,
                        0
                );
            }
            m_state_scratch += 1;
            if (m_state_scratch < KING_DONKETU_EDGE_WOBBLE_FRAMES) {
                return 1;
            }
        }
        chief_chilly_change_state((ChiefChillyStateView*)this, (PMF*)&s_jump_end_state);
    }
    m_angle.y = m_prev_angle.y;
    return 1;
}

int daKing_Donketu_c::enter_leap_to_spawn()
{
    m_state_scratch = 0;
    m_state_timer = KING_DONKETU_ENTER_LEAP_TO_SPAWN_STATE_TIMER_FRAMES;
    return 1;
}

int daKing_Donketu_c::update_waypoint_hop()
{
    FxVec3 v;

    if (m_state_timer != 0) {
        if (m_state_timer == 1) {
            m_speed.y = FX32_CONST(90);
            m_vert_accel = -FX32_CONST(5);
            m_waypoint_cursor++;
            m_waypoint_cursor &= KING_DONKETU_NUM_WAYPOINTS - 1;

            m_blend_anm_model.set_anim(
                    *(BCAFile*)g_king_ice_donketu_damage_animation_file.file_ptr,
                    KING_DONKETU_BLEND_FRAMES,
                    ANIM_LOOP,
                    FX32_ONE,
                    0
            );
            m_blend_anm_model.speed = FX32_CONST(2);
        }
        return 1;
    }

    if (m_hits_remaining == KING_DONKETU_HITS_PHASE_B) {
        v = m_waypoints_b[m_waypoint_cursor];
    } else {
        v = m_waypoints_a[m_waypoint_cursor];
    }
    {
        short hz = vec3_horz_angle(&m_pos, &v);
        short vt = vec3_vert_angle(&m_pos, &v);
        FxVec3 input;
        FxVec3 output;
        approach_linear(m_prev_angle.y, hz, DEG(11.25));
        input.x = 0;
        input.y = 0;
        input.z = 0;
        output.x = 0;
        output.y = 0;
        output.z = 0;
        input.z = FX32_CONST(80);
        matrix4_x3_from_rotation_y(&g_scratch_mtx, hz);
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, vt);
        MTX_MultVec43(&input, &g_scratch_mtx, &output);
        m_speed.x = output.x;
        m_speed.z = output.z;
    }
    if (m_with_mesh_clsn.is_on_ground() != 0) {
        m_landed_waypoint = m_waypoint_cursor;
        m_horz_speed = 0;
        m_speed.x = 0;
        m_speed.y = 0;
        m_speed.z = 0;
        spawn_landing_effects(FX32_CONST(2000));
        play_bank3_sound_at_position(SND_HOP_LANDING, &m_cam_space_pos);
        m_jump_count++;
        if (m_jump_count > KING_DONKETU_MAX_LEAP_HOPS) {
            chief_chilly_change_state((ChiefChillyStateView*)this, (PMF*)&s_leap_to_spawn_state);
        } else {
            chief_chilly_change_state((ChiefChillyStateView*)this, (PMF*)&s_waypoint_hop_state);
        }
    }
    m_angle.y = m_prev_angle.y;
    return 1;
}

int daKing_Donketu_c::enter_waypoint_hop()
{
    m_blend_anm_model.speed = 0;
    m_state_scratch = 0;
    m_state_timer = KING_DONKETU_ENTER_WAYPOINT_HOP_STATE_TIMER_FRAMES;
    return 1;
}

int daKing_Donketu_c::update_first_waypoint_hop()
{
    FxVec3 v;

    if (m_state_timer != 0) {
        if (m_state_timer == 1) {
            m_speed.y = FX32_CONST(90);
            m_blend_anm_model.set_anim(
                    *(BCAFile*)g_king_ice_donketu_damage_animation_file.file_ptr,
                    KING_DONKETU_BLEND_FRAMES,
                    ANIM_LOOP,
                    FX32_ONE,
                    0
            );
            m_blend_anm_model.speed = FX32_CONST(2);
        }
        return 1;
    }

    approach_linear(m_angle.x, 0, DEG(45));
    if (m_hits_remaining == KING_DONKETU_HITS_PHASE_B) {
        v = m_waypoints_b[m_waypoint_cursor];
    } else {
        v = m_waypoints_a[m_waypoint_cursor];
    }
    {
        short hz = vec3_horz_angle(&m_pos, &v);
        short vt = vec3_vert_angle(&m_pos, &v);
        FxVec3 input;
        FxVec3 output;
        input.z = 0;
        input.x = 0;
        input.y = 0;
        output.x = 0;
        output.y = 0;
        output.z = 0;
        input.z = FX32_CONST(40);
        matrix4_x3_from_rotation_y(&g_scratch_mtx, hz);
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, vt);
        MTX_MultVec43(&input, &g_scratch_mtx, &output);
        m_speed.x = output.x;
        if (m_state_scratch != 0 || m_speed.y < 0) {
            m_speed.y = output.y;
            m_state_scratch = 1;
        }
        m_speed.z = output.z;
    }
    if (m_with_mesh_clsn.is_on_ground() != 0) {
        m_landed_waypoint = m_waypoint_cursor;
        m_horz_speed = 0;
        m_speed.x = 0;
        m_speed.y = 0;
        m_speed.z = 0;
        spawn_landing_effects(FX32_CONST(2000));
        play_bank3_sound_at_position(SND_HOP_LANDING, &m_cam_space_pos);
        m_jump_count = 1;
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_waypoint_hop_state);
    }
    m_angle.y = m_prev_angle.y;
    return 1;
}

int daKing_Donketu_c::enter_first_waypoint_hop()
{
    m_state_timer = KING_DONKETU_ENTER_FIRST_WAYPOINT_HOP_STATE_TIMER_FRAMES;
    m_state_scratch = 0;
    m_jump_count = 0;
    m_landed_waypoint = KING_DONKETU_LANDED_WAYPOINT;
    return 1;
}

int daKing_Donketu_c::update_defeat_fall()
{
    approach_linear(m_angle.x, -DEG(90), DEG(5.625));
    m_sound_handle
            = Audio::play_long(m_sound_handle, NCS_SEQARC_SCENE, NCS_SE_SCT_KID_DOWN_LV, m_cam_space_pos, 0);
    if (m_spawn_pos.y > m_pos.y && m_with_mesh_clsn.is_on_ground()) {
        spawn_landing_effects(FX32_CONST(2000));
        play_bank3_sound_at_position(SND_BIG_LANDING, &m_cam_space_pos);
        m_horz_speed = 0;
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_defeat_cutscene1_state);
    }
    return 1;
}

int daKing_Donketu_c::enter_defeat_fall()
{
    m_horz_speed = FX32_CONST(20);
    m_speed.y = FX32_CONST(30);
    m_vert_accel = -FX32_CONST(3);
    m_sound_handle = 0;
    return 1;
}

int daKing_Donketu_c::update_edge_wobble()
{
    FxVec3 input;
    FxVec3 output;

    m_vert_accel = 0;
    m_horz_speed = 0;
    m_speed.x = 0;
    m_speed.y = 0;
    m_speed.z = 0;

    if (m_state_timer == 0) {
        m_hits_remaining = 1;
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_leap_to_spawn_state);
        m_edge_recovered = 1;
        m_prev_angle.y = m_angle.y;
        return 1;
    }

    m_sound_handle = Audio::play_long(
            m_sound_handle, NCS_SEQARC_SCENE, NCS_SE_SCT_KID_HOLDOUT_LV, m_cam_space_pos, 0
    );

    input.z = 0;
    input.z = FX32_CONST(120);
    input.x = 0;
    input.y = 0;
    output.x = 0;
    output.y = 0;
    output.z = 0;
    matrix4_x3_from_rotation_y(&g_scratch_mtx, (s16)(m_angle.y + DEG(180)));
    MTX_MultVec43(&input, &g_scratch_mtx, &output);
    input.x = m_edge_pos.x + output.x;
    input.y = m_edge_pos.y;
    input.z = m_edge_pos.z + output.z;
    vec3_approach_horz(&m_pos, &input, FX32_CONST(20));
    m_angle.y = vec3_horz_angle(&m_pos, &m_spawn_pos);
    m_prev_angle.y = m_angle.y + DEG(180);
    m_state_scratch += DEG(7.03125);
    approach_linear(m_angle.x, FX_MUL(m_state_param, FX_SinIdx((u16)(s16)m_state_scratch >> 4)), DEG(5.625));
    if (handle_hit()) {
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_defeat_fall_state);
    }
    return 1;
}

int daKing_Donketu_c::enter_edge_wobble()
{
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_walk_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    m_blend_anm_model.speed = FX32_CONST(4);
    m_angle.x = 0;
    m_state_scratch = 0;
    m_vert_accel = 0;
    m_horz_speed = 0;
    m_speed.x = 0;
    m_speed.y = 0;
    m_speed.z = 0;
    m_state_param = -FX32_CONST(1);
    m_edge_pos.x = m_ground_miss_pos.x;
    m_edge_pos.y = m_ground_miss_pos.y;
    m_edge_pos.z = m_ground_miss_pos.z;
    m_sound_handle = 0;
    m_state_timer = KING_DONKETU_ENTER_EDGE_WOBBLE_STATE_TIMER_FRAMES;
    return 1;
}

int daKing_Donketu_c::update_knocked_off_edge()
{
    approach_linear(m_angle.x, -DEG(90), DEG(5.625));
    if (m_spawn_pos.y > m_pos.y) {
        if (m_with_mesh_clsn.is_on_ground()) {
            spawn_landing_effects(FX32_CONST(4000));
            m_horz_speed = 0;
            m_prev_angle.y = vec3_horz_angle(&m_pos, &m_spawn_pos);
            m_angle.y = m_prev_angle.y;
            play_bank3_sound_at_position(SND_BIG_LANDING, &m_cam_space_pos);
            chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_first_waypoint_hop_state);
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_knocked_off_edge()
{
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_walk_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    m_blend_anm_model.speed = FX32_CONST(4);
    m_horz_speed = FX32_CONST(20);
    m_speed.y = FX32_CONST(30);
    m_angle.x = 0;
    m_vert_accel = -FX32_CONST(3);
    m_state_scratch = 0;
    return 1;
}

int daKing_Donketu_c::update_hit_reaction()
{
    int a = m_horz_speed;
    if (a < 0)
        a = -a;
    if (a > KING_DONKETU_SLIDE_SPEED) {
        int i = 0;
        do {
            ParticleFx::running_sliding_dust_at(m_foot_pos[i].x, m_foot_pos[i].y, m_foot_pos[i].z);
            i++;
        } while (i < KING_DONKETU_NUM_FOOT_POS);
    }
    if (m_no_ground_ahead == 1) {
        m_hits_remaining -= 1;
        if (m_hits_remaining != 0)
            chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_knocked_off_edge_state);
        else
            chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_edge_wobble_state);
        return 1;
    }
    approach_linear(m_horz_speed, 0, FX32_ONE);
    if (m_blend_anm_model.finished()) {
        int b = m_horz_speed;
        if (b < 0)
            b = -b;
        if (b < KING_DONKETU_SLIDE_SPEED) {
            m_horz_speed = 0;
            m_prev_angle.y = m_angle.y;
            chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_king_donketu_chase_state);
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_hit_reaction()
{
    int fix;
    unsigned short t;
    short ang;

    fix = FX32_ONE;
    t = 0;
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_damage_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_PLAY_ONCE,
            fix,
            t
    );
    m_blend_anm_model.speed = fix;
    ang = horz_angle_to_c_player();
    m_prev_angle.y = ang;
    m_prev_angle.y += DEG(180);
    return 1;
}

int daKing_Donketu_c::update_turn_to_spawn()
{
    approach_linear(m_prev_angle.y, m_target_angle, DEG(7.03125));
    if (angle_delta(m_target_angle, m_angle.y) < DEG(1.40625)) {
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_king_donketu_chase_state);
        m_state_timer = KING_DONKETU_UPDATE_TURN_TO_SPAWN_STATE_TIMER_FRAMES;
    }
    m_angle.x = m_prev_angle.x;
    m_angle.y = m_prev_angle.y;
    m_angle.z = m_prev_angle.z;
    return 1;
}

int daKing_Donketu_c::enter_turn_to_spawn()
{
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_walk_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    m_blend_anm_model.speed = FX32_CONST(2);
    m_target_angle = vec3_horz_angle(&m_pos, &m_spawn_pos);
    m_state_scratch = 0;
    m_prev_angle.y = m_angle.y;
    return 1;
}

static inline int is_no_control(daPly_c* player)
{
    return player->m_is_no_control != 0;
}

int daKing_Donketu_c::update_chase()
{
    if (m_no_ground_ahead == 1) {
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_turn_to_spawn_state);
        return 1;
    }

    switch (m_phase) {
        case CHASE_PHASE_WALK:
            if (m_state_timer == 0) {
                m_target_angle = horz_angle_to_c_player();
                m_state_scratch = 0;
                if (angle_delta(m_prev_angle.y, m_target_angle) <= DEG(45)) {
                    m_state_timer = KING_DONKETU_TURN_WAIT_FRAMES;
                    break;
                } else {
                    m_state_timer = 0;
                    m_state_param = FX32_CONST(1);
                    (m_phase)++;
                    play_bank3_sound_at_position(SND_CHASE_BRAKE, &m_cam_space_pos);
                    break;
                }
            } else {
                approach_linear(m_horz_speed, FX32_CONST(30), FX32_CONST(3));
                if (m_state_scratch == 0) {
                    if (dist_to_c_player() < FX32_CONST(500)) {
                        m_state_scratch = 1;
                        if ((((unsigned int)random_int_internal(&g_actor_rng.value) >> 0x18)
                             & KING_DONKETU_CHASE_PAUSE_RAND_MASK)
                            == 0) {
                            m_phase = CHASE_PHASE_PAUSE;
                            m_horz_speed = 0;
                            m_state_timer = KING_DONKETU_CHASE_PAUSE_FRAMES;
                        }
                    }
                }
                approach_linear(m_prev_angle.y, m_target_angle, KING_DONKETU_CHASE_TURN_STEP);
                m_angle.x = m_prev_angle.x;
                m_angle.y = m_prev_angle.y;
                m_angle.z = m_prev_angle.z;
                break;
            }

        case CHASE_PHASE_PAUSE:
            if (m_state_timer == 0) {
                m_state_param = FX32_CONST(1);
                m_phase = CHASE_PHASE_BRAKE;
            }
            break;

        case CHASE_PHASE_BRAKE:
        case CHASE_PHASE_BRAKE_AFTER_HIT: {
            int d;
            int i;
            m_state_scratch = 0;
            d = m_horz_speed;
            if (d < 0)
                d = -d;
            if (d > KING_DONKETU_SLIDE_SPEED) {
                i = 0;
                do {
                    ParticleFx::running_sliding_dust_at(m_foot_pos[i].x, m_foot_pos[i].y, m_foot_pos[i].z);
                    i++;
                } while (i < KING_DONKETU_NUM_FOOT_POS);
            }
            approach_linear(m_horz_speed, 0, m_state_param);
            if (m_phase == CHASE_PHASE_BRAKE) {
                m_target_angle = horz_angle_to_c_player();
                approach_linear(m_angle.y, m_target_angle, DEG(7.03125));
            }
            d = m_horz_speed;
            if (d < 0)
                d = -d;
            if (d >= KING_DONKETU_SLIDE_SPEED)
                break;
            if (m_state_timer != 0)
                break;
            if (m_phase == CHASE_PHASE_BRAKE_AFTER_HIT) {
                daPly_c* p = closest_player();
                if (p != 0) {
                    if (p->get_hurt_state() == HURT_KIND_AIR
                        || p->get_hurt_state() == HURT_KIND_AIR_FROM_BEHIND || is_no_control(p) == 1)
                        m_target_angle = vec3_horz_angle(&m_pos, &m_spawn_pos);
                    else
                        m_target_angle = horz_angle_to_c_player();
                }
            }
            m_horz_speed = 0;
            m_prev_angle.y = m_angle.y;
            m_state_timer = KING_DONKETU_TURN_WAIT_FRAMES;
            m_blend_anm_model.set_anim(
                    *(BCAFile*)g_king_ice_donketu_walk_animation_file.file_ptr,
                    KING_DONKETU_BLEND_FRAMES,
                    ANIM_LOOP,
                    FX32_ONE,
                    0
            );
            m_blend_anm_model.speed = FX32_CONST(2);
            m_state_scratch = 0;
            m_phase = CHASE_PHASE_WALK;
            break;
        }
    }

    if (m_phase == CHASE_PHASE_WALK) {
        if (m_blend_anm_model.will_hit_frame(KING_DONKETU_STEP_FRAME_A) != 0
            || m_blend_anm_model.will_hit_frame(KING_DONKETU_STEP_FRAME_B) != 0) {
            spawn_landing_effects(FX32_CONST(1000));
            play_bank3_sound_at_position(SND_CHASE_STEP, &m_cam_space_pos);
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_chase()
{
    m_state_timer = 0;
    m_phase = CHASE_PHASE_WALK;
    m_state_param = FX32_CONST(2);
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_walk_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    m_blend_anm_model.speed = FX32_CONST(2);
    return 1;
}

int daKing_Donketu_c::update_intro_talk_end()
{
    struct FxVec3 la;
    struct FxVec3 ps;
    dCamera_c* cam;
    daPly_c* player;

    cam = g_camera;
    player = m_talk_player;
    cam->hold_for_script();

    la.x = m_pos.x;
    la.y = m_pos.y;
    la.z = m_pos.z;
    ps.x = m_pos.x;
    ps.y = m_pos.y;
    ps.z = m_pos.z;
    la.y = la.y + FX32_CONST(112);
    la.z = la.z - FX32_CONST(672);
    ps.x = ps.x - FX32_CONST(768);
    ps.y = ps.y + FX32_CONST(32);
    ps.z = ps.z - FX32_CONST(1484);

    cam->set_look_at(la);
    cam->set_pos(ps);

    if (player->get_talk_state() == PLAYER_TALK_NONE) {
        cam->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
        Audio::load_and_set_music_layer3(NCS_BGM_BOSS);
        sound_set_range7();
        chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_king_donketu_chase_state);
    }
    return 1;
}

int daKing_Donketu_c::enter_intro_talk_end()
{
    m_phase = 0;
    return 1;
}

int daKing_Donketu_c::update_intro_talk()
{
    struct FxVec3 vplayer;
    struct FxVec3 vmsg;
    struct FxVec3 la;
    struct FxVec3 ps;
    daPly_c* player;
    dCamera_c* cam;
    int msg;
    daPly_c* p;

    player = COOP_B4_TALKER();
    if (player == 0)
        return 1;

    {
        const s32* pv = &player->m_pos.x;
        vplayer.x = pv[0];
        vplayer.y = pv[1];
        vplayer.z = pv[2];
    }
    cam = g_camera;
    vmsg.x = m_pos.x;
    vmsg.y = m_pos.y;
    vmsg.z = m_pos.z;

    cam->hold_for_script();

    la.x = m_pos.x;
    la.y = m_pos.y;
    la.z = m_pos.z;
    ps.x = m_pos.x;
    ps.y = m_pos.y;
    ps.z = m_pos.z;
    la.y = la.y + FX32_CONST(112);
    la.z = la.z - FX32_CONST(672);
    ps.x = ps.x - FX32_CONST(768);
    ps.y = ps.y + FX32_CONST(32);
    ps.z = ps.z - FX32_CONST(1484);

    cam->set_look_at(la);
    cam->set_pos(ps);

    vmsg.y = vmsg.y + FX32_CONST(100);
    approach_linear(m_prev_angle.y, vec3_horz_angle(&m_pos, &vplayer), DEG(11.25));

    m_talk_player = player;
    p = m_talk_player;
    msg = (short)(p->create_param + KING_DONKETU_MSG_UPDATE_INTRO_TALK_BASE);
    if (p->start_talk(*this, 1)) {
        if (m_phase == 0) {
            Audio::load_and_set_music_layer3(NCS_BGM_BOSSINTRO);
            m_phase = 0;
        }

        if (m_talk_player->show_message(*this, msg, &vmsg, 0, KING_DONKETU_TALK_CAMERA_HOLD_SCRIPT)) {
            play_bank3_sound_at_position(SND_TALK_DONE, &m_cam_space_pos);
            chief_chilly_change_state((ChiefChillyStateView*)(this), (PMF*)&s_intro_talk_end_state);
        }
    }
    return 1;
}

int daKing_Donketu_c::enter_intro_talk()
{
    m_phase = 0;
    m_blend_anm_model.set_anim(
            *(BCAFile*)g_king_ice_donketu_wait_animation_file.file_ptr,
            KING_DONKETU_BLEND_FRAMES,
            ANIM_LOOP,
            FX32_ONE,
            0
    );
    return 1;
}

#if COOP_NOLS /* sm64ds-coop (1.4, WP-B4): coop_b4_chilly_change (mods/extra/coop_world/w_b4_ex.inc): a state
                 change; on a console that does not decide for him, the ones the level authority
                 decides (off the edge, the edge, the fall) wait for its event. The retail 80 bytes
                 kept (the b, then nops): the unit keeps its retail size */
extern "C" int coop_b4_chilly_change(ChiefChillyStateView* c, PMF* p);
asm int chief_chilly_change_state(ChiefChillyStateView* c, PMF* p)
{
    b coop_b4_chilly_change
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
}
#else
int chief_chilly_change_state(ChiefChillyStateView* c, PMF* p)
{
    c->current_state = p;
    PMF* q = c->current_state;
    if (*q == 0)
        return 1;
    return (c->**q)();
}
#endif

void daKing_Donketu_c::update_model_and_shadow()
{
    int sh;
    FxVec3 v;
    FxVec3 output;
    void* m;
    Mat4x3* saved;
    int i;
    FxVec3* p;

    vec3_asr(&v, &m_pos, KING_DONKETU_POS_SHIFT);
    matrix4_x3_from_translation(&g_scratch_mtx, v.x, v.y, v.z);
    matrix4_x3_apply_in_place_to_rotation_xyz_ext(&g_scratch_mtx, m_angle.x, m_angle.y, m_angle.z);

    p = m_foot_pos;
    m_blend_anm_model.mat4x3 = g_scratch_mtx;
    saved = &m_blend_anm_model.mat4x3;
    sh = KING_DONKETU_POS_SHIFT;
    i = 0;
    for (; i < KING_DONKETU_NUM_FOOT_POS; i++) {
        g_scratch_mtx = *saved;
        MTX_Concat43(
                &m_blend_anm_model.data.transforms[i + KING_DONKETU_FOOT_JOINT],
                &g_scratch_mtx,
                &g_scratch_mtx
        );
        p->x = g_scratch_mtx.t.x;
        p->y = g_scratch_mtx.t.y;
        p->z = g_scratch_mtx.t.z;
        vec3_lsl(&output, p, sh);
        m_foot_pos[i].x = output.x;
        m_foot_pos[i].y = output.y;
        m_foot_pos[i].z = output.z;
        p++;
    }

    m = m_state;
    if (m == &s_defeat_cutscene1_state)
        return;
    if (m == &s_defeat_cutscene2_state)
        return;
    if (m == &s_defeat_cutscene3_state)
        return;
    if (m == &s_defeat_fall_state)
        return;
    if (m == &s_defeat_state)
        return;

    matrix4_x3_from_translation(&g_scratch_mtx, m_pos.x >> 3, (m_pos.y - FX32_CONST(10)) >> 3, m_pos.z >> 3);
    m_shadow_mtx = g_scratch_mtx;
    drop_shadow_rad_height(
            m_shadow_model, m_shadow_mtx, FX32_CONST(300), FX32_CONST(1000), KING_DONKETU_SHADOW_ALPHA
    );
}

int daKing_Donketu_c::cleanup_resources()
{
    unload_key_models(KING_DONKETU_NUM_KEY_MODELS);
    g_king_ice_donketu_dead_animation_file.release();
    g_king_ice_donketu_hit_animation_file.release();
    g_king_ice_donketu_walk_animation_file.release();
    g_king_ice_donketu_damage_animation_file.release();
    g_king_ice_donketu_jump_ed_animation_file.release();
    g_king_ice_donketu_jump_st_animation_file.release();
    g_king_ice_donketu_wait_animation_file.release();
    g_scale_up_kinoko_model_file.release();
    g_king_ice_donketu_model_model_file.release();
    return 1;
}

void daKing_Donketu_c::on_pending_destroy()
{ }

int daKing_Donketu_c::render()
{
    m_blend_anm_model.render(&m_scale);
    return 1;
}

#pragma push
#pragma opt_propagation off

int daKing_Donketu_c::behavior()
{
    FxVec3 bone_pos;
    FxVec3 start;
    FxVec3 end;
    FxVec3 dir;
    FxVec3 ray_dir;
    FxVec3 shifted;
    FxVec3 dust_pos;
    FxVec3 offset;
    short pitch;

    g_camera->m_framed_actor = this;
    dec_if_above0_short(&m_state_timer);

    MachineState* state = (MachineState*)m_state;
    if (state->update != 0)
        (this->*state->update)();

    if (m_state != &s_first_waypoint_hop_state && m_state != &s_waypoint_hop_state
        && m_state != &s_leap_to_spawn_state) {
        update_pos(&md_cc_ac_pos_c);
    } else {
        int vert_speed = m_speed.y + m_vert_accel;
        int clamped = m_terminal_velocity;
        int keep = m_speed.z;
        if (vert_speed >= clamped)
            clamped = vert_speed;
        m_speed.y = clamped;
        m_speed.z = keep;
        update_pos_with_only_speed(&md_cc_ac_pos_c);
    }

    if ((m_state == &s_king_donketu_intro_talk_state || m_state == &s_intro_talk_end_state)
        && m_blend_anm_model.will_hit_frame(KING_DONKETU_INTRO_STOMP_FRAME) != 0) {
        g_scratch_mtx = m_blend_anm_model.mat4x3;
        MTX_Concat43(&m_blend_anm_model.data.transforms[2], &g_scratch_mtx, &g_scratch_mtx);
        bone_pos.x = g_scratch_mtx.t.x;
        bone_pos.y = g_scratch_mtx.t.y;
        bone_pos.z = g_scratch_mtx.t.z;
        vec3_lsl(&shifted, &bone_pos, KING_DONKETU_POS_SHIFT);
        bone_pos = shifted;
        play_bank3_sound_at_position(SND_ANIM_FRAME_STOMP, &m_cam_space_pos);
        dust_pos = bone_pos;
        huge_landing_dust_at(dust_pos, 1);
    }

    if (m_state != &s_knocked_off_edge_state && m_state != &s_edge_wobble_state
        && m_state != &s_defeat_fall_state && m_state != &s_first_waypoint_hop_state
        && m_state != &s_waypoint_hop_state && m_state != &s_leap_to_spawn_state
        && m_state != &s_jump_end_state) {
        dBgCh_Lin line;
        start.x = 0;
        start.y = 0;
        start.z = 0;
        end.x = 0;
        end.y = 0;
        end.z = 0;
        dir.x = 0;
        dir.y = 0;
        dir.z = 0;
        ray_dir.x = 0;
        ray_dir.y = 0;
        ray_dir.z = 0;
        start = m_pos;
        pitch = DEG(45);
        start.y += FX32_CONST(120);
        if (m_hits_remaining > 1)
            dir.z = FX32_CONST(600);
        else
            dir.z = FX32_CONST(300);
        matrix4_x3_from_rotation_y(&g_scratch_mtx, m_prev_angle.y);
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, pitch);
        MTX_MultVec43(&dir, &g_scratch_mtx, &ray_dir);
        end = start;
        end.x += ray_dir.x;
        end.y += ray_dir.y;
        end.z += ray_dir.z;
        line.set_obj_and_line(start, end, this);
        if (!line.detect_clsn()) {
            if (m_horz_speed > FX32_CONST(10))
                m_no_ground_ahead = 1;
            m_ground_miss_pos.x = m_pos.x;
            m_ground_miss_pos.y = m_pos.y;
            m_ground_miss_pos.z = m_pos.z;
            if (m_state != &s_hit_reaction_state) {
                m_pos.x = m_prev_pos.x;
                m_pos.y = m_prev_pos.y;
                m_pos.z = m_prev_pos.z;
                m_horz_speed = 0;
            }
        } else {
            m_no_ground_ahead = 0;
        }
    }

    update_wm_clsn(m_with_mesh_clsn, 0);

    offset.x = s_king_donketu_cylinder_offset.x;
    offset.y = s_king_donketu_cylinder_offset.y;
    offset.z = s_king_donketu_cylinder_offset.z;
    md_cc_ac_pos_c.set_pos_relative_to_actor(offset);

    if (m_state == &s_king_donketu_chase_state || m_state == &s_turn_to_spawn_state)
        COOP_B4_CHILLY_HIT();
    md_cc_ac_pos_c.clear();
    md_cc_ac_pos_c.refresh_frame();
    COOP_B4_CHILLY_POST();
    m_blend_anm_model.advance();
    return 1;
}

extern void load_key_models(int idx);

#pragma pop

int daKing_Donketu_c::init_resources()
{
    struct BMDFile* f;
    FxVec3 v;
    int i;
    load_key_models(KING_DONKETU_NUM_KEY_MODELS);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_dead_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_hit_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_walk_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_damage_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_jump_ed_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_jump_st_animation_file);
    dExtFrameCtrl_c::load_file(g_king_ice_donketu_wait_animation_file);
    dExtSimpleModel_c::load_file(g_scale_up_kinoko_model_file);
    f = dExtSimpleModel_c::load_file(g_king_ice_donketu_model_model_file);
    m_blend_anm_model.set_file(f, 1, -1);
    m_shadow_model.init_cylinder();
    m_vert_accel = -FX32_CONST(3);
    m_terminal_velocity = -FX32_CONST(60);
    v.x = s_king_donketu_cylinder_offset.x;
    v.y = s_king_donketu_cylinder_offset.y;
    v.z = s_king_donketu_cylinder_offset.z;
    md_cc_ac_pos_c.init(this, v, FX32_CONST(164), FX32_CONST(484), DCC_ENEMY, KING_DONKETU_VULN_FLAGS);
    m_blend_anm_model.speed = FX32_CONST(2);
    m_with_mesh_clsn.init(this, FX32_CONST(150), FX32_CONST(148), 0, 0);
    m_spawn_pos.x = m_pos.x;
    m_spawn_pos.y = m_pos.y;
    m_spawn_pos.z = m_pos.z;
    for (i = 0; i < KING_DONKETU_NUM_WAYPOINTS; i++) {
        m_waypoints_a[i].x = m_pos.x;
        m_waypoints_a[i].y = m_pos.y;
        m_waypoints_a[i].z = m_pos.z;
        m_waypoints_b[i].x = m_pos.x;
        m_waypoints_b[i].y = m_pos.y;
        m_waypoints_b[i].z = m_pos.z;
    }
    m_landed_waypoint = KING_DONKETU_LANDED_WAYPOINT;
    m_prev_angle.y = horz_angle_to_c_player();
    m_angle.y = m_prev_angle.y;
    m_target_angle = m_angle.y;
    m_step_bone_idx = KING_DONKETU_FOOT_JOINT;
    m_hits_remaining = KING_DONKETU_HITS_PHASE_A;
    m_scale.x = FX32_ONE;
    m_scale.y = FX32_ONE;
    m_scale.z = FX32_ONE;
    chief_chilly_change_state((ChiefChillyStateView*)this, (PMF*)&s_king_donketu_intro_talk_state);
    return 1;
}

s32 daKing_Donketu_c::on_aimed_at_with_egg()
{
    return FX32_CONST(100);
}

daKing_Donketu_c* da_king_donketu_c_class_init()
{
    return new daKing_Donketu_c;
}

ModelFileRef g_king_ice_donketu_model_model_file(ASSET_KING_ICE_DONKETU_MODEL_BMD);
AnimationFileRef g_king_ice_donketu_dead_animation_file(ASSET_KING_ICE_DONKETU_DEAD_BCA);
AnimationFileRef g_king_ice_donketu_hit_animation_file(ASSET_KING_ICE_DONKETU_HIT_BCA);
AnimationFileRef g_king_ice_donketu_walk_animation_file(ASSET_KING_ICE_DONKETU_WALK_BCA);
AnimationFileRef g_king_ice_donketu_damage_animation_file(ASSET_KING_ICE_DONKETU_DAMAGE_BCA);
AnimationFileRef g_king_ice_donketu_jump_ed_animation_file(ASSET_KING_ICE_DONKETU_JUMP_ED_BCA);
AnimationFileRef g_king_ice_donketu_jump_st_animation_file(ASSET_KING_ICE_DONKETU_JUMP_ST_BCA);
AnimationFileRef g_king_ice_donketu_wait_animation_file(ASSET_KING_ICE_DONKETU_WAIT_BCA);

CylinderOffset s_king_donketu_cylinder_offset = { 0, -0x60000, 0 };

daKing_Donketu_c::MachineState s_king_donketu_intro_talk_state
        = { &daKing_Donketu_c::enter_intro_talk, &daKing_Donketu_c::update_intro_talk };
daKing_Donketu_c::MachineState s_intro_talk_end_state
        = { &daKing_Donketu_c::enter_intro_talk_end, &daKing_Donketu_c::update_intro_talk_end };
daKing_Donketu_c::MachineState s_king_donketu_chase_state
        = { &daKing_Donketu_c::enter_chase, &daKing_Donketu_c::update_chase };
daKing_Donketu_c::MachineState s_turn_to_spawn_state
        = { &daKing_Donketu_c::enter_turn_to_spawn, &daKing_Donketu_c::update_turn_to_spawn };
daKing_Donketu_c::MachineState s_hit_reaction_state
        = { &daKing_Donketu_c::enter_hit_reaction, &daKing_Donketu_c::update_hit_reaction };
daKing_Donketu_c::MachineState s_knocked_off_edge_state
        = { &daKing_Donketu_c::enter_knocked_off_edge, &daKing_Donketu_c::update_knocked_off_edge };
daKing_Donketu_c::MachineState s_edge_wobble_state
        = { &daKing_Donketu_c::enter_edge_wobble, &daKing_Donketu_c::update_edge_wobble };
daKing_Donketu_c::MachineState s_defeat_fall_state
        = { &daKing_Donketu_c::enter_defeat_fall, &daKing_Donketu_c::update_defeat_fall };
daKing_Donketu_c::MachineState s_first_waypoint_hop_state
        = { &daKing_Donketu_c::enter_first_waypoint_hop, &daKing_Donketu_c::update_first_waypoint_hop };
daKing_Donketu_c::MachineState s_waypoint_hop_state
        = { &daKing_Donketu_c::enter_waypoint_hop, &daKing_Donketu_c::update_waypoint_hop };
daKing_Donketu_c::MachineState s_leap_to_spawn_state
        = { &daKing_Donketu_c::enter_leap_to_spawn, &daKing_Donketu_c::update_leap_to_spawn };
daKing_Donketu_c::MachineState s_jump_end_state
        = { &daKing_Donketu_c::enter_jump_end, &daKing_Donketu_c::update_jump_end };
daKing_Donketu_c::MachineState s_defeat_cutscene1_state
        = { (int(daKing_Donketu_c::*)()) & daKing_Donketu_c::enter_defeat_cutscene1,
            &daKing_Donketu_c::update_defeat_cutscene1 };
daKing_Donketu_c::MachineState s_defeat_cutscene2_state
        = { &daKing_Donketu_c::enter_defeat_cutscene2, &daKing_Donketu_c::update_defeat_cutscene2 };
daKing_Donketu_c::MachineState s_defeat_cutscene3_state
        = { &daKing_Donketu_c::enter_defeat_cutscene3, &daKing_Donketu_c::update_defeat_cutscene3 };
daKing_Donketu_c::MachineState s_defeat_state
        = { &daKing_Donketu_c::enter_defeat, &daKing_Donketu_c::update_defeat };
