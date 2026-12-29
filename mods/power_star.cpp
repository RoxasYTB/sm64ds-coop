//cpp
/* daStar_c -- the power star and the silver star (ACTOR_SILVER_STAR).
 * sm64ds-coop, no lockstep: a silver star's take goes through the shared take
 * (mods/extra/coop_world/w_take.inc, coop_star_collect: coop_world_take, one taker
 * as retail). Its one change here is check_pickup's collect call, the same size
 * (this file keeps its retail size: the code is in mods/extra).
 */
#include "engine/particle/particle_engine.h"
#include "game/game_mode.h"
#include "engine/particle/particle_effect_ids.h"

#define STAR_GROUND_Y_NONE 0x7fffffff

#define STAR_TRANSPARENT_STAR_POLYGON_ID 0x18
#define STAR_BASE_POLYGON_ID 0x18
#define STAR_BOX_POLYGON_ID 0x19

#define STAR_INIT_RESOURCES_STATE_TIMER_FRAMES 15
#define STAR_INIT_RESOURCES_SPARKLE_TIMER_FRAMES 50
#define STAR_BEHAVIOR_APPEAR_TIMER_FRAMES 42
#define STAR_STATE_IDLE_APPEAR_TIMER_FRAMES 61
#define STAR_STATE_IDLE_STATE_TIMER_FRAMES_LIMIT 15
#define STAR_STATE_COLLECT_TALK_MUSIC_TIMER_FRAMES_LIMIT 120
#define STAR_STATE_COLLECT_TALK_SEQ_TIMER_FRAMES 10
#define STAR_STATE_SAVE_MESSAGE_MUSIC_TIMER_FRAMES_LIMIT 120
#define STAR_STATE_WAIT_MARKER_STATE_TIMER_FRAMES 15
#define STAR_STATE_SPIN_AND_END_SEQ_TIMER_FRAMES_LIMIT 100
#define STAR_RETURN_TO_HOME_STATE_TIMER_FRAMES 15

#define STAR_RAW_PARAM_SHIFT 4
#define STAR_RAW_PARAM_MASK 0xf

#define STAR_POS_SHIFT 3

enum DaStarCAssetId {
    ASSET_STAR_BASE_BMD = 0x04a0,
    ASSET_OBJ_STAR_BMD = 0x8015,
    ASSET_OBJ_STAR_GET_BCA = 0x8016,
    ASSET_OBJ_STAR_KARA_BMD = 0x8017,
    ASSET_OBJ_STAR_OPEN_BCA = 0x8018,
    ASSET_OBJ_STAR_SILVER_BMD = 0x8019,
    ASSET_OBJ_STAR_SWIM_GET_BCA = 0x801a,
    ASSET_OBJ_STAR_WAIT_BCA = 0x801b,
    ASSET_STAR_BOX_BMD = 0x801c
};

#include "game/actors/item/power_star.h"
#include "game/actors/item/star_marker.h"
#include "game/actors/object/ice_block.h"
#include "base_types.h"
#include "nitro/fx/fx_types.h"
#include "game/game_common.h"
#include "engine/collision/terrain_query_ray.h"
#include "engine/collision/terrain_query_ground.h"
#include "game/actor/actor_decls.h"
#include "game/player/player_actor.h"
#include "menu/message/message_screen.h"
#include "engine/save/save_file.h"
#include "engine/file/shared_file_ref.h"
#include "engine/animation/frame_control.h"
#include "game/camera/camera.h"
#include "game/framework/process_root.h"
#include "game/actors/trigger/sound_object.h"
#include "engine/model/model_simple.h"
#include "audio/sound_player.h"
#include "msl/msl_core.h"
#include "game/stage/stage_events.h"
#include "engine/math/approach.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "engine/math/course_random.h"
#include "nitro/fx/fx_trigonometry.h"
#include "game/cutscene/cutscene_script.h"
#include "audio/sound_ids.h"
#include "game/stage/area_ids.h"
#include "game/player/player_dialog_ids.h"
#include "coop.h"
#if COOP_NOLS /* (a silver star touched by our player: the shared take first, coop_star_collect) */
extern "C" int coop_star_collect(daStar_c *s, daPly_c *p);
#define COOP_STAR_COLLECT(p) coop_star_collect(this, p)
#else
#define COOP_STAR_COLLECT(p) collect(p)
#endif

#define STAR_SOUND_OBJ6_SPAWNED 0x78
#define STAR_SPIN_VS_STAR_FRAME 30
#define STAR_LAST_COIN_RECORD_LEVEL 0xe
#define STAR_SILVER_SOUND_BASE 0x19
#define STAR_COLLECT_SOUND_VS 0x4f
#define STAR_COLLECT_SOUND 0x22

#define STAR_EVENT_BIT_COLLECTING 0x1e
#define STAR_NUM_RED_COINS 8
#define STAR_NUM_VS_STARS 5
#define STAR_NUM_MARKER_SLOTS 12
#define STAR_NUM_FREE_MARKERS 5
#define STAR_AIM_FRAMES 50

#define STAR_SHADOW_ALPHA 15

#define STAR_PARAM_LOW_BITS_MASK 0x7f
#define STAR_PARAM_OPEN_ANIM 0x7f
#define STAR_PARAM_GET_ANIM 0x6f
#define STAR_FLAG_CHOICE_MASK 0xc00
#define STAR_FLAG_CHOICE_SHIFT 10
#define STAR_VS_APPEAR_FRAMES 20
#define STAR_VS_APPEAR_SCALE_STEP FX32_CONST(0.0625)
#define STAR_SWITCH_APPEAR_FRAMES 5
#define STAR_SWITCH_APPEAR_SCALE_STEP FX32_CONST(0.125)
#define STAR_APPEAR_START_OFFSET 11
#define STAR_APPEAR_END_OFFSET 10
#define STAR_DISAPPEAR_SCALE_STEP FX32_CONST(0.0625)
#define STAR_SLOPE_LIMIT_ANGLE_IDX 341
#define STAR_CLSN_RADIUS_STAR 160
#define STAR_CLSN_RADIUS_OTHER 100
#define STAR_CAM_PUSH_DISTANCE 1000
#define STAR_CAM_MAX_TRIES 0x14
#define STAR_CAM_TRY_DROP_FAR 0x10
#define STAR_CAM_TRY_DROP_NEAR 0xc
#define STAR_CAM_TRY_RISE_FAR 8
#define STAR_CAM_TRY_RISE_NEAR 4
#define STAR_CAM_TRY_YAW(r) (((r) & 3) << 14)
#define STAR_HIGH_MT_STAR_ENTRANCE 4
#define STAR_CAM_TRIES_PER_RING 4
#define STAR_CAM_TRY_MASK 0xff
#define STAR_NUM_COURSE_STARS 8
#define STAR_ID_UNRECORDED 8
#define STAR_ID_SNOW_SLIDER_SHORT_ARC 3
#define STAR_ID_GET_ANIM 6
#define STAR_TALK_COLLECT_LEVEL 1
#define STAR_TALK_VS_OR_MARKER 2
#define STAR_TALK_UNRECORDED 3
#define STAR_COLLECT_VOLUME 0x14
#define STAR_SOUND_OBJ_COLLECT 4
#define STAR_SOUND_OBJ_AMBIENT 6
#define STAR_SOUND_MODE_STOP_COUNTER 1
#define STAR_SOUND_MODE_DESTROY 2
#define STAR_BASE_PARAM_PLAIN 0x40
#define STAR_BASE_PARAM_VS_OR_SILVER 0x50
#define STAR_BASE_PARAM_STAY_HIDDEN 0x20
#define STAR_PARAM_COIN_STAR 0x20
#define STAR_PARAM_NO_MARKER 0x40
#define STAR_MFLAGS_YOSHI_MOUTH 0xe0000
#define STAR_HEAL_AMOUNT 0x880
#define STAR_KIND_BIT_HOLD 2
#define STAR_ANSWER_YES 1
#define STAR_ANSWER_NO 2
#define STAR_CHOICE_MASK 3
#define STAR_PROMPT_KIND9_TALK_STATE 0x11
#define STAR_VS_FOURTH_STAR_FRAME 1
#define STAR_VS_NORMAL_STAR_FRAME 5
#define STAR_POSE_FIRST_FRAME 2
#define STAR_COLLECT_MSG_FIRST_STAR 0x186
#define STAR_COLLECT_MSG_LEVEL 0x187
#define STAR_NUM_COIN_RECORD_MASK 0xff
#define STAR_CENTER_LIFT_SCALE 13
#define STAR_CENTER_OFFSET_SHIFT 3
#define STAR_FLOOR_CLASS_SLIDE 5
#define STAR_NUMBER_DELAY_FRAMES 0x15

#define SAVE_STEP_WAIT_ANSWER 2
#define SAVE_STEP_WAIT_SAVED 3
#define SAVE_STEP_STAR_COUNT 4
#define SAVE_STEP_WAIT_COUNT_CLOSED 5
#define SAVE_STEP_FINISH 6

#define STAR_CAM_SEQ_FLY_START 0
#define STAR_CAM_SEQ_FLY 1
#define STAR_CAM_SEQ_APPEAR_START 0x64
#define STAR_CAM_SEQ_APPEAR 0x65
#define STAR_CAM_SEQ_APPEAR_WAIT 0x1b6
#define STAR_CAM_SEQ_LAND_WAIT 0x1d6
#define STAR_CAM_SEQ_RESTORE 0x1f4
#define STAR_CAM_SEQ_END 0x1f5
#define STAR_CAM_SEQ_NONE 0xffff

#define STAR_MARKER_AUTO 0
#define STAR_MARKER_SILVER 1
#define STAR_MARKER_POWER 2
#define STAR_MARKER_COLLECTED 3

#define STAR_PARAM_ID_MASK 0xf

#define SOUND_OBJ6_IDLE 0xff

#define MFLAG_YOSHI_MOUTH_B 0x40000

typedef void (daStar_c::*state_handler)();

extern AnimationFileRef g_power_star_get_animation_file;

enum {
    ACTOR_ICE_BLOCK_LL = 0x12,
    ACTOR_CAMERA_MARKER = 0xb1,
    ACTOR_STAR = 0xb2,
    ACTOR_SILVER_STAR = 0xb3,
    ACTOR_STAR_MARKER = 0xb4
};

enum {
    CUTSCENE_FLAG = ACTOR_UPDATE_MASK_STAR_CUTSCENE
};

extern "C" { }

extern "C" void death_table_clear_bit(int);
extern "C" void show_vs_new_star_banner(void);

extern void unload_silver_star_and_number(void);
extern "C" {
extern AnimationFileRef g_power_star_open_animation_file;
extern unsigned int g_next_actor_update_mask;
extern ModelFileRef g_silver_number_model_file;
extern signed char g_num_stage_stars[];
}

extern signed char num_red_coins(void);
extern "C" {
extern unsigned char g_game_mode;
}

static inline int IsVsMode(void)
{
    return g_game_mode == GAME_MODE_VS;
}

static inline int is_silver_star(dActor_c* actor)
{
    return actor->actor_id_value == ACTOR_SILVER_STAR;
}

extern void d_bg_ch_actr_set_actor_pos(dBgCh_Actr* self, const FxVec3* src);
extern "C" {
extern dCamera_c* g_camera;
}

extern unsigned char is_area_showing(int idx);
extern void play_bank3_sound_at_position(unsigned int a, const FxVec3* p);

extern int clps_is_water(int* p);
extern "C" {
extern int g_water_height;
extern signed char g_current_sublevel;
}

extern void set_star_marker(int i, dActor_c* actor, int marker_type);
extern int is_star_collected_in_cur_level(int star_id);
extern "C" {
extern dActor_c* g_star_markers[12];
extern u8 g_num_vs_stars_collected;
extern unsigned char g_current_entrance_id;
}

void give_vs_stars(int idx, int delta);
void collect_star_in_cur_level(int star_id);
extern "C" int sublevel_to_level(int i);
s16 num_coins(void);
extern "C" {
extern u8 g_collected_star_id;
extern u8 g_new_star_collected;
extern s16 g_num_coins[];
extern u8 g_msg_choice_result;
}

extern "C" s16 get_angle_to_camera(int index);
extern "C" {
extern u8* g_vs_star_spawn_order;
}

extern "C" {
extern u8 g_msg_box_open;
extern s8 g_num_stage_stars[];
extern signed char g_num_stage_stars[];
}

extern "C" int num_vs_stars_obtained(void);
extern "C" int coop_hud_stars(void); /* sm64ds-coop: num_vs_stars_obtained() with the silver stars parked between two
                                        sessions, the HUD's (coop_native/title.inc): what it shows brings the star out */
extern "C" {
extern ModelFileRef g_star_box_model_file;
extern ModelFileRef g_star_base_model_file;
extern AnimationFileRef g_power_star_swim_get_animation_file;
extern AnimationFileRef g_power_star_wait_animation_file;
extern ModelFileRef g_number_model_file;
extern int g_star_clsn_offset[3];
extern state_handler s_power_star_states[];
extern u8 g_current_star_id;
extern s32 g_stage_resources_ready;
extern s32 g_level_min_y;
extern ModelFileRef g_power_star_model_file;
extern ModelFileRef g_silver_star_model_file;
extern ModelFileRef g_transparent_star_model_file;
}

extern void load_silver_star_and_number(void);

extern s32 is_star_collected(s32 level, s32 idx);

#pragma defer_codegen off

daStar_c::~daStar_c()
{ }

#pragma defer_codegen on

daStar_c* da_star_c_class_init_star()
{
    return new daStar_c();
}

daStar_c* da_star_c_class_init_silver_star()
{
    return new daStar_c();
}

daStarBase_c* da_star_base_c_class_init()
{
    return new daStarBase_c();
}

void* star_camera_spawn(void)
{
    return new dActor_c;
}

s32 daStar_c::init_resources()
{
    s32 ret;
    s32 b;
    u32 p;
    u32 k;
    s32 kind;
    char* sp;
    FxVec3* q;
    FxVec3 v;
    FxVec3 v2;

    ret = 1;
    m_star_flags = 0;
    m_sound_obj_mode = 0;
    m_cam_seq = STAR_CAM_SEQ_NONE;
    m_saved_area_id = m_area_id;
    m_marker_slot = -1;
    m_scale.x = FX32_ONE;
    m_scale.y = FX32_ONE;
    m_scale.z = FX32_ONE;
    m_marker_id = 0;
    m_sound_obj_id = 0;
    m_particle[3] = 0;
    m_particle[2] = m_particle[3];
    m_particle[1] = m_particle[2];
    m_particle[0] = m_particle[1];
    m_appear_timer = 0;
    m_seq_timer = 0;
    m_sound_obj6_state = SOUND_OBJ6_IDLE;
    m_init_pos = m_pos;
    m_music_timer = 0;
    dExtFrameCtrl_c::load_file(g_power_star_get_animation_file);
    dExtFrameCtrl_c::load_file(g_power_star_swim_get_animation_file);
    dExtFrameCtrl_c::load_file(g_power_star_wait_animation_file);
    dExtFrameCtrl_c::load_file(g_power_star_open_animation_file);

    b = (actor_id_value == ACTOR_STAR);
    if (b != 0) {
        if (m_anm_model1.set_file((BMDFile*)g_power_star_model_file.file_ptr, 1, 1) == 0
            || m_anm_model2.set_file(
                       (BMDFile*)g_transparent_star_model_file.file_ptr, 1, STAR_TRANSPARENT_STAR_POLYGON_ID
               ) == 0)
            ret = 0;
    } else {
        load_silver_star_and_number();
        if (m_anm_model1.set_file((BMDFile*)g_silver_star_model_file.file_ptr, 1, 1) == 0
            || m_anm_model2.set_file((BMDFile*)g_silver_star_model_file.file_ptr, 1, 1) == 0)
            ret = 0;
    }

    p = create_param;
    k = p & STAR_PARAM_LOW_BITS_MASK;
    if (k == STAR_PARAM_OPEN_ANIM) {
        init_open_anim();
        return ret;
    }
    if (k == STAR_PARAM_GET_ANIM) {
        init_get_anim();
        return ret;
    }
    m_kind = (p >> STAR_RAW_PARAM_SHIFT) & STAR_RAW_PARAM_MASK;

    b = (actor_id_value == ACTOR_STAR);
    if (b != 0) {
        if (g_current_star_id == (create_param & STAR_PARAM_ID_MASK)
            || sublevel_to_level(g_current_sublevel) > COURSE_RAINBOW_CRUISE)
            m_marker_type = STAR_MARKER_POWER;
        else
            m_marker_type = STAR_MARKER_AUTO;
        if (m_kind == KIND_SILVER_STARS) {
            load_silver_star_and_number();
            m_flags |= CUTSCENE_FLAG;
        }
    } else {
        m_marker_type = STAR_MARKER_SILVER;
    }

    m_anm_model1.set_anim((BCAFile*)g_power_star_wait_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    m_anm_model2.set_anim((BCAFile*)g_power_star_wait_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    if (m_shadow_model.init_cylinder() == 0)
        return 0;

    v2.x = g_star_clsn_offset[0];
    v2.y = g_star_clsn_offset[1];
    v2.z = g_star_clsn_offset[2];
    md_cc_c.init(
            this, v2, FX32_CONST(100), FX32_CONST(150), DCC_CHAR_MOVEMENT | DCC_COLLECTABLE, DCC_YOSHI_TONGUE
    );
    m_with_mesh_clsn.init(this, FX32_CONST(80), 0, 0, 0);
    m_with_mesh_clsn.set_lim_mov_flag();
    mStarID = (u8)(create_param & STAR_PARAM_ID_MASK);
    if (m_kind != KIND_HIDDEN && m_kind != KIND_WAIT_MARKER)
        m_star_flags |= FLAG_VISIBLE;

    kind = m_kind;
    if (kind == KIND_PLACED || (u32)(kind - KIND_HELD) <= KIND_HIDDEN - KIND_HELD) {
        m_state = STATE_IDLE;
        if (m_kind != KIND_SILVER_STARS) {
            b = (actor_id_value == ACTOR_SILVER_STAR);
            if (b != 0) {
                m_vert_accel = -FX32_CONST(2);
                m_terminal_velocity = -FX32_CONST(40);
            }
        } else {
            v.x = m_pos.x;
            v.y = m_pos.y;
            v.z = m_pos.z;
            v.y = v.y + FX32_CONST(10);
            sp = (char*)dActor_c::spawn(ACTOR_STAR_MARKER, STAR_BASE_PARAM_PLAIN, v, 0, m_saved_area_id, -1);
            if (sp != 0) {
                m_marker_id = ((dActor_c*)sp)->unique_id;
            } else {
                return 0;
            }
            if (coop_hud_stars() == STAR_NUM_VS_STARS) {
                m_scale.x = FX32_ONE;
                m_scale.y = FX32_ONE;
                m_scale.z = FX32_ONE;
            } else {
                m_scale.x = 0;
                m_scale.y = 0;
                m_scale.z = 0;
            }
        }
        if (m_kind != KIND_PLACED)
            md_cc_c.flags |= DCC_DISABLED;
    } else if (kind == KIND_BOUNCE) {
        m_state = STATE_BOUNCE;
        m_speed.y = FX32_CONST(32);
        set_default_gravity();
        m_state_timer = STAR_INIT_RESOURCES_STATE_TIMER_FRAMES;
        m_sparkle_timer = STAR_INIT_RESOURCES_SPARKLE_TIMER_FRAMES;
        m_with_mesh_clsn.start_detecting_water();
    } else if (kind == KIND_LAUNCH || kind == KIND_LAUNCH_TO_MARKER) {
        m_state = STATE_LAUNCH;
        md_cc_c.flags |= DCC_DISABLED;
    } else {
        m_state = STATE_WAIT_MARKER;
        m_star_flags |= FLAG_NO_PICKUP;
        md_cc_c.flags |= DCC_DISABLED;
        if (m_marker_type != STAR_MARKER_SILVER)
            m_marker_type = STAR_MARKER_POWER;
    }

    m_home_state = m_state;
    m_safe_pos = m_pos;
    q = &m_safe_pos;
    m_home_pos = *q;
    m_min_pos_y = g_level_min_y;
    if (!m_bits.visible)
        md_cc_c.flags |= DCC_DISABLED;

    if (mStarID < STAR_NUM_COURSE_STARS && m_kind != KIND_HELD && m_kind != KIND_WAIT_MARKER && !IsVsMode()
        && is_star_collected_in_cur_level(mStarID) != 0) {
        if (sublevel_to_level(g_current_sublevel) == COURSE_CASTLE) {
            mark_for_destruction();
            return 0;
        }
        m_star_flags |= FLAG_COLLECTED_MODEL;
    }

    if (m_kind == KIND_PLACED || m_kind == KIND_HELD || m_kind == KIND_HIDDEN || m_kind == KIND_BOUNCE)
        maybe_add_star_marker();
    probe_ground();
    if (g_stage_resources_ready == 0) {
        Event::clear_bit(STAR_EVENT_BIT_COLLECTING);
        Event::clear_bit(EVENT_COLLECTING_STAR);
        if (m_kind != KIND_WAIT_MARKER) {
            if (IsVsMode() || is_silver_star(this)) {
                sp = (char*)dActor_c::spawn(
                        ACTOR_STAR_MARKER, STAR_BASE_PARAM_VS_OR_SILVER, m_pos, 0, m_saved_area_id, -1
                );
                if (sp != 0) {
                    m_marker_id = ((dActor_c*)sp)->unique_id;
                } else {
                    return 0;
                }
            }
        }
    }

    sp = (char*)dActor_c::find_with_id(m_marker_id);
    if (sp != 0)
        ((daStarBase_c*)(sp))->link_silver_star_and_star_marker(this);
    if (g_current_sublevel == SUBLEVEL_KAIZOKU_IRIE && mStarID == 7) {
        if (is_star_collected(sublevel_to_level(SUBLEVEL_KAIZOKU_IRIE), 1) == 0 || g_current_star_id == 1) {
            mark_for_destruction();
            return ret;
        }
    }
    if (g_current_sublevel == SUBLEVEL_BATTAN_KING_MAP && mStarID == 2) {
        if (g_current_star_id == 1 || is_star_collected_in_cur_level(1) == 0) {
            mark_for_destruction();
            return 0;
        }
    }
    if (get_bit_in_death_table() != 0 && mStarID == 1 && g_current_sublevel == SUBLEVEL_EX_L_MAP) {
        kill_and_track_in_death_table();
        sp = (char*)dActor_c::find_with_id(m_marker_id);
        if (sp != 0)
            ((daStarBase_c*)(sp))->link_silver_star_and_star_marker(0);
    }
    return ret;
}

int daStarBase_c::init_resources()
{
    FxVec3 pos;
    FxVec3 v0;
    FxVec3 v4;
    FxVec3 v5;
    u32 raw;
    u8 kind;
    int r3;

    raw = (create_param >> STAR_RAW_PARAM_SHIFT) & STAR_RAW_PARAM_MASK;
    kind = (u8)raw;
    m_flags = 0;
    v0.x = 0;
    v0.y = -FX32_CONST(80);
    v0.z = 0;
    md_cc_ac_pos_c.init(
            this, v0, FX32_CONST(80), FX32_CONST(160), DCC_CHAR_MOVEMENT | DCC_COLLECTABLE, DCC_YOSHI_TONGUE
    );
    dBgCh_Gnd ground;
    ground.start_detecting_water();

    {
        s32 pyb = m_pos.y;
        s32 pz = m_pos.z;
        s32 px = m_pos.x;
        s32 pyy = pyb + FX32_CONST(30);
        pos.x = px;
        pos.y = pyy;
        pos.z = pz;
    }
    ground.set_obj_and_pos(pos, this);
    if (ground.detect_clsn() != 0)
        m_ground_y = ground.clsn_y;

    r3 = 0;
    mStarID = (u8)(create_param & STAR_PARAM_ID_MASK);
    m_state = 0;

    if (kind == daStar_c::KIND_SILVER_STARS) {
        void* sp;
        sp = dActor_c::spawn(
                ACTOR_STAR, mStarID | STAR_PARAM_COIN_STAR | STAR_PARAM_NO_MARKER, m_pos, 0, m_area_id, -1
        );
        if (sp != 0) {
            ((daStar_c*)sp)->m_bits.switch_star = 1;
        }
        m_model.set_file(dExtSimpleModel_c::load_file(g_star_base_model_file), 1, STAR_BASE_POLYGON_ID);
        return 0;
    }

    if (kind == daStar_c::KIND_LAUNCH_TO_MARKER) {
        m_state = daStar_c::STATE_FLY_TO_MARKER;
        m_bits.visible = 1;
        v4.x = 0;
        v4.y = -FX32_CONST(80);
        v4.z = 0;
        md_cc_ac_pos_c.init(
                this, v4, FX32_CONST(80), FX32_CONST(160), DCC_CHAR_PROJECTILE | DCC_COLLECTABLE, 0
        );
        m_appear_timer = 0;
    } else if (kind == daStar_c::KIND_HELD) {
        m_state = daStar_c::STATE_LAND;
        v5.x = 0;
        v5.y = -FX32_CONST(80);
        v5.z = 0;
        md_cc_ac_pos_c.init(this, v5, FX32_CONST(80), FX32_CONST(160), DCC_DISABLED, 0);
    } else if (kind & 1) {
        m_state = 1;
        if (kind & STAR_KIND_BIT_HOLD) {
            m_bits.hold = 1;
        }
        m_bits.refresh = 1;
    } else {
        m_bits.visible = ((kind >> 1) & 1) ^ 1;
    }

    if (m_state != 0) {
        dExtSimpleModel_c::load_file(g_number_model_file);
        if (m_model.set_file(dExtSimpleModel_c::load_file(g_star_box_model_file), 1, STAR_BOX_POLYGON_ID)
            == 0) {
            return 0;
        }
    } else {
        if (m_model.set_file(dExtSimpleModel_c::load_file(g_star_base_model_file), 1, STAR_BASE_POLYGON_ID)
            == 0) {
            return 0;
        }
    }

    if (m_shadow_model.init_cylinder() == 0) {
        return 0;
    }

    if (!m_bits.visible) {
        md_cc_ac_pos_c.flags |= DCC_DISABLED;
    }
    r3 = 0;
    m_spawn_pos.x = m_pos.x;
    m_spawn_pos.y = m_pos.y;
    m_spawn_pos.z = m_pos.z;
    m_linked_star_id = r3;
    m_linked_star_death_table_id = -1;
    m_hit_actor = 0;

    if (g_game_mode == GAME_MODE_VS)
        r3 = 1;
    if (r3 == 0 && sublevel_to_level(g_current_sublevel) == COURSE_CASTLE
        && is_star_collected_in_cur_level(mStarID) != 0) {
        mark_for_destruction();
        return 0;
    }
    if (get_bit_in_death_table() != 0) {
        mark_for_destruction();
        return 0;
    }
    return 1;
}

int daStar_c::behavior()
{
    check_ice_block();
    m_center.x = 0;
    m_center.y = 0;
    m_center.z = 0;

    if (update_yoshi_eat(m_with_mesh_clsn) != 0) {
        int state = m_state;
        if (state >= STATE_COLLECT_BEGIN && state <= STATE_COLLECT_TALK && m_eating_player != 0) {
            m_eating_player->clear_mouth_object();
            m_eating_player = 0;
            m_flags &= ~STAR_MFLAGS_YOSHI_MOUTH;
            update_model_matrix();
            md_cc_c.clear();
            return 1;
        }
        if ((g_next_actor_update_mask & CUTSCENE_FLAG) != 0) {
            if ((int)((m_flags & CUTSCENE_FLAG) != 0) != 0) {
                dActor_c* p = m_eating_player;
                if (p != 0)
                    p->m_flags |= CUTSCENE_FLAG;
            }
        }
        update_model_matrix();
        md_cc_c.clear();
        return 1;
    }

    m_eating_player = 0;
    step_camera_cutscene();
    (this->*s_power_star_states[m_state])();
    update_pos(0);
    update_model_matrix();
    md_cc_c.clear();
    {
        FxVec3 v;
        v.x = g_star_clsn_offset[0];
        v.y = g_star_clsn_offset[1];
        v.z = g_star_clsn_offset[2];
        md_cc_c.set_pos_relative_to_actor(v);
    }
    if (m_in_ice_block == 0)
        md_cc_c.refresh_frame();
    update_silver_trail_effect();
    return 1;
}

int daStarBase_c::behavior()
{
    if (m_bits.refresh) {
        if (mStarID == g_vs_star_spawn_order[g_num_vs_stars_collected]) {
            m_appear_timer = 0;
            if (!m_bits.hold) {
                m_bits.visible = 1;
                md_cc_ac_pos_c.flags &= ~DCC_DISABLED;
            }
        } else {
            m_appear_timer = STAR_BEHAVIOR_APPEAR_TIMER_FRAMES;
        }
        m_bits.refresh = 0;
    }
    if (m_state != 0) {
        if (m_appear_timer != 0) {
            if (!m_bits.visible) {
                if (mStarID == g_vs_star_spawn_order[g_num_vs_stars_collected]) {
                    m_appear_timer -= 1;
                    if (m_appear_timer == 0) {
                        if (!m_bits.hold) {
                            m_bits.visible = 1;
                            md_cc_ac_pos_c.flags &= ~DCC_DISABLED;
                        }
                    }
                }
            }
        }
        matrix4_x3_from_translation(&m_model.mat4x3, m_pos.x >> 3, m_pos.y >> 3, m_pos.z >> 3);
    } else {
        m_angle.y += DEG(5.625);
        matrix4_x3_from_rotation_y(&m_model.mat4x3, m_angle.y);
        m_model.mat4x3.t.x = m_pos.x >> 3;
        m_model.mat4x3.t.y = m_pos.y >> 3;
        m_model.mat4x3.t.z = m_pos.z >> 3;
    }
    if (m_bits.visible) {
        m_shadow_mtx = g_identity_matrix4x3;
        m_shadow_mtx.t.x = m_pos.x >> 3;
        m_shadow_mtx.t.y = m_pos.y >> 3;
        m_shadow_mtx.t.z = m_pos.z >> 3;
        {
            int d = m_pos.y - m_ground_y;
            int rad = FX32_CONST(160);
            if (m_state != 0)
                rad = FX32_CONST(200);
            this->drop_shadow_rad_height(
                    m_shadow_model, m_shadow_mtx, rad, d + FX32_CONST(40), STAR_SHADOW_ALPHA
            );
        }
    }
    if (m_state != 0) {
        if (m_bits.visible) {
            if (m_state != daStar_c::STATE_FLY_TO_MARKER && md_cc_ac_pos_c.other_owner != 0) {
                dActor_c* a = dActor_c::find_with_id(md_cc_ac_pos_c.other_owner);
                if (a != 0) {
                    if ((md_cc_ac_pos_c.hit_flags & (DCC_YOSHI_TONGUE | DCC_PLAYER)) != 0) {
                        m_hit_actor = a;
                        collect();
                        return 1;
                    }
                }
            }
            md_cc_ac_pos_c.clear();
            md_cc_ac_pos_c.refresh_frame();
        }
    }
    return 1;
}

int daStar_c::render()
{
    int locked;
    if (m_scale.x == 0 || (locked = (m_flags & MFLAG_YOSHI_MOUTH_B) != 0) || !m_bits.visible)
        return 1;
    else {
        if (!m_bits.collected_model)
            m_anm_model1.render(&m_scale);
        else
            m_anm_model2.render(&m_scale);
        return 1;
    }
}

int daStarBase_c::render()
{
    if (m_bits.visible)
        m_model.render(0);
    return 1;
}

static inline int is_actor_id(dActor_c* actor, int id)
{
    return actor->actor_id_value == id;
}

int daStar_c::cleanup_resources()
{
    if (is_actor_id(this, ACTOR_STAR)) {
        int v = m_kind;
        if (v != KIND_OPEN_ANIM) {
            if (v == KIND_SILVER_STARS)
                unload_silver_star_and_number();
            untrack_star(m_marker_slot);
        }
    } else {
        untrack_star(m_marker_slot);
        unload_silver_star_and_number();
    }
    g_power_star_get_animation_file.release();
    g_power_star_swim_get_animation_file.release();
    g_power_star_wait_animation_file.release();
    g_power_star_open_animation_file.release();
    return 1;
}

int daStarBase_c::cleanup_resources()
{
    if (m_state != 0) {
        g_star_box_model_file.release();
        g_number_model_file.release();
    } else {
        g_star_base_model_file.release();
    }
    return 1;
}

void daStarBase_c::on_pending_destroy()
{
    dActor_c* star = dActor_c::find_with_id(m_linked_star_id);
    if (star == 0)
        return;
    if (star->m_death_table_id >= 0)
        return;
    death_table_clear_bit(m_linked_star_death_table_id);
}

void daStar_c::state_launch()
{
    dActor_c* other;
    s32 area;
    struct FxVec3* op;
    struct FxVec3 v0;
    struct FxVec3 v1;
    struct FxVec3 v2;
    struct FxVec3 v3;

    if (mStarID != 0) {
        find_marker();
        if (m_marker_id == 0) {
            mark_for_destruction();
            return;
        }
    }
    m_flags |= CUTSCENE_FLAG;
    g_next_actor_update_mask |= CUTSCENE_FLAG;
    m_cam_seq = 0;
    play_bank3_sound_at_position(NCS_SE_SCT_STAR_FINISH, &m_cam_space_pos);
    m_speed.y = FX32_CONST(32);
    set_default_gravity();
    other = dActor_c::find_with_id(m_marker_id);
    if (m_kind == KIND_LAUNCH_TO_MARKER) {
        if (other == 0 || vec3_horz_dist(&m_pos, &other->m_pos) == 0) {
            m_speed.y = FX32_CONST(24);
            m_state = STATE_LAND;
        } else {
            m_state = STATE_FLY_TO_MARKER;
            op = &other->m_pos;
            v0.x = op->x;
            v0.y = op->y;
            v0.z = op->z;
            v0.y = v0.y + FX32_CONST(200);
            area = g_current_sublevel;
            if (area == SUBLEVEL_DESERT_PY) {
                v1.x = v0.x;
                v1.y = v0.y;
                v1.z = v0.z;
                aim_arc_to(&v1, FX32_CONST(100));
            } else if (area == SUBLEVEL_SNOW_SLIDER && mStarID == STAR_ID_SNOW_SLIDER_SHORT_ARC) {
                v2.x = v0.x;
                v2.y = v0.y;
                v2.z = v0.z;
                aim_arc_to(&v2, FX32_CONST(70));
            } else {
                v3.x = v0.x;
                v3.y = v0.y;
                v3.z = v0.z;
                aim_arc_to(&v3, FX32_CONST(400));
            }
        }
    } else {
        m_state = STATE_RISE;
    }
    maybe_add_star_marker();
    spawn_sound_obj6();
    probe_ground();
}

void daStar_c::state_rise()
{
    if (m_speed.y <= -FX32_CONST(32)) {
        dActor_c* other = dActor_c::find_with_id(m_marker_id);
        if (other == 0 || vec3_horz_dist(&m_pos, &other->m_pos) == 0) {
            m_speed.y = FX32_CONST(24);
            m_state = STATE_LAND;
        } else {
            FxVec3* pp = &other->m_pos;
            FxVec3 v;
            int yv;
            v.x = pp->x;
            yv = pp->y;
            v.y = yv;
            v.z = pp->z;
            v.y = yv + FX32_CONST(200);

            FxVec3 w = v;
            aim_arc_to(&w, FX32_CONST(400));
            m_state = STATE_FLY_TO_MARKER;
        }
    }
    update_trail_effect();
    spawn_sound_obj6();
    probe_ground();
}

void daStar_c::state_fly_to_marker()
{
    dActor_c* o = dActor_c::find_with_id(m_marker_id);
    if (o == 0) {
        mark_for_destruction();
        return;
    }
    if (vec3_horz_dist(&m_pos, &o->m_pos) < m_horz_speed) {
        int* src = &o->m_pos.x;
        m_pos.x = src[0];
        m_pos.y = src[1];
        m_pos.z = src[2];
        m_pos.y += FX32_CONST(200);
        m_horz_speed = 0;
        m_speed.y = FX32_CONST(24);
        if (g_current_sublevel == SUBLEVEL_SNOW_SLIDER && mStarID == STAR_ID_SNOW_SLIDER_SHORT_ARC)
            m_speed.y = FX32_CONST(16);
        else
            m_speed.y = FX32_CONST(24);
        set_default_gravity();
        m_state = STATE_LAND;
    }
    update_trail_effect();
    spawn_sound_obj6();
    probe_ground();
}

void daStar_c::state_land()
{
    if (m_speed.y <= -FX32_CONST(24)) {
        stop_motion();
        md_cc_c.flags &= ~DCC_DISABLED;
    } else {
        if (m_vert_accel == 0) {
            m_state = STATE_IDLE;
            m_cam_seq = STAR_CAM_SEQ_LAND_WAIT;
        } else {
            spawn_sound_obj6();
        }
    }
    update_trail_effect();
    probe_ground();
}

void daStar_c::run_idle()
{
    int spd;
    int scale;
    int en;
    int lim;
    int step;

    if (m_kind == KIND_SILVER_STARS) {
        en = 0;
        if (!m_bits.switch_star && coop_hud_stars() == STAR_NUM_VS_STARS) { /* sm64ds-coop: the HUD's count */
            lim = STAR_VS_APPEAR_FRAMES;
            step = STAR_VS_APPEAR_SCALE_STEP;
            en = 1;
        } else {
            if (m_bits.switch_star != 0 && m_bits.switch_on != 0) {
                lim = STAR_SWITCH_APPEAR_FRAMES;
                step = STAR_SWITCH_APPEAR_SCALE_STEP;
                en = 1;
            }
        }
        if (en != 0) {
            if (m_scale.x != FX32_ONE && (g_next_actor_update_mask & CUTSCENE_FLAG) == 0) {
                m_flags |= CUTSCENE_FLAG;
                g_next_actor_update_mask |= CUTSCENE_FLAG;
            } else if (m_scale.x == FX32_ONE) {
                m_appear_timer = lim + STAR_APPEAR_START_OFFSET;
                m_bits.appeared = 1;
                add_star_marker();
                md_cc_c.flags &= ~DCC_DISABLED;
            }
            if (m_appear_timer < (unsigned int)lim) {
                m_appear_timer += 1;
                if (m_appear_timer == lim) {
                    if (m_cam_seq == STAR_CAM_SEQ_NONE)
                        m_cam_seq = STAR_CAM_SEQ_APPEAR_START;
                }
            } else if (m_scale.x != FX32_ONE) {
                spd = m_scale.x;
                if (m_appear_timer >= lim + STAR_APPEAR_END_OFFSET) {
                    if (approach_linear(spd, FX32_ONE, step) != 0) {
                        add_star_marker();
                        md_cc_c.flags &= ~DCC_DISABLED;
                    }
                } else {
                    m_appear_timer += 1;
                }
                {
                    int v = spd;
                    m_scale.x = v;
                    m_scale.y = v;
                    m_scale.z = v;
                }
            } else {
                if (!m_bits.switch_star)
                    m_appear_timer = STAR_STATE_IDLE_APPEAR_TIMER_FRAMES;
                else
                    m_appear_timer = 0;
            }
            if (m_appear_timer >= lim + STAR_APPEAR_END_OFFSET && !m_bits.appeared) {
                m_bits.appeared = 1;
                sound_play_bank2_2_d(NCS_SE_SYS_STAR_APPEAR);
            }
            m_state_timer = 0;
        } else {
            md_cc_c.flags |= DCC_DISABLED;
            if (m_appear_timer != 0) {
                m_appear_timer -= 1;
            } else if (m_scale.x != 0) {
                int shrink_step;
                if (m_state_timer == 0)
                    sound_play_bank2_2_d(NCS_SE_SYS_STAR_DISAPPEAR);
                scale = m_scale.x;
                if (m_state_timer <= STAR_STATE_IDLE_STATE_TIMER_FRAMES_LIMIT) {
                    m_state_timer += 1;
                    shrink_step = 0;
                } else {
                    shrink_step = STAR_DISAPPEAR_SCALE_STEP;
                }
                if (approach_linear(scale, 0, shrink_step) != 0) {
                    m_bits.appeared = 0;
                    untrack_star(m_marker_slot);
                }
                {
                    int v2 = scale;
                    m_scale.x = v2;
                    m_scale.y = v2;
                    m_scale.z = v2;
                }
                if ((g_next_actor_update_mask & CUTSCENE_FLAG) == 0) {
                    m_flags |= CUTSCENE_FLAG;
                    g_next_actor_update_mask |= CUTSCENE_FLAG;
                    m_cam_seq = STAR_CAM_SEQ_APPEAR_START;
                }
            }
        }
    } else {
        int t = actor_id_value;
        t = t == ACTOR_SILVER_STAR;
        if (t != false) {
            if (m_pos.y <= m_home_pos.y) {
                m_pos.y = m_home_pos.y;
                m_speed.y = FX32_CONST(16);
            }
        } else {
            rearm_sound_obj6();
        }
    }
    check_pickup();
}

void daStar_c::state_touched()
{
    collect(m_player);
}

int daStar_c::pick_collect_sound_id()
{
    if (is_actor_id(this, ACTOR_SILVER_STAR)) {
        unsigned char idx = m_player->m_player_no;
        m_sound_obj_sound_id = g_num_stage_stars[idx] + STAR_SILVER_SOUND_BASE;
    } else {
        if (IsVsMode())
            m_sound_obj_sound_id = STAR_COLLECT_SOUND_VS;
        else
            m_sound_obj_sound_id = STAR_COLLECT_SOUND;
    }
    return m_sound_obj_sound_id;
}

void daStar_c::state_collect_begin()
{
    daPly_c* common;
    u8 state;

    common = m_player;
    state = pick_talk_state();

    if (common->is_in_no_control_kind(state)) {
        if ((int)state == STAR_TALK_COLLECT_LEVEL || (int)state == STAR_TALK_VS_OR_MARKER) {
            spawn_collect_sound_obj(STAR_COLLECT_VOLUME);
            m_sound_obj_mode = STAR_SOUND_MODE_STOP_COUNTER;
        } else if (state != STAR_TALK_UNRECORDED) {
            spawn_collect_sound_obj(0);
            m_sound_obj_mode = STAR_SOUND_MODE_DESTROY;
        }

        m_state = STATE_COLLECT_HOLD;
        m_bits.collected_model = 0;
        m_bits.visible = 1;
        m_seq_timer = 0;

        {
            FxVec3* src = &m_player->m_pos;

            FxVec3* cache = &m_home_pos;
            m_home_pos.x = src->x;
            m_home_pos.y = src->y;
            m_home_pos.z = src->z;
            m_pos.x = cache->x;
            m_pos.y = cache->y;
            m_pos.z = cache->z;
            m_pos.y += FX32_CONST(30);
        }

        m_prev_angle.y = m_player->m_angle.y;
        m_angle.x = 0;

        if (common->m_is_mega != 0) {
            m_scale.x = FX32_CONST(3);
            m_scale.y = FX32_CONST(3);
            m_scale.z = FX32_CONST(3);
        } else {
            m_scale.x = FX32_ONE;
            m_scale.y = FX32_ONE;
            m_scale.z = FX32_ONE;
        }

        stop_motion();

        if (common->m_is_underwater != 0) {
            m_anm_model1.set_anim(
                    (BCAFile*)g_power_star_swim_get_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0
            );
        } else {
            m_anm_model1.set_anim(
                    (BCAFile*)g_power_star_get_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0
            );
        }

        {
            m_bits.no_spin = 1;
            m_shadow_model.~dExtShadowModel_c();
        }

        if (m_kind == KIND_GET_ANIM) {
            Audio::change_music_volume(0, FX32_CONST(127));
        }
    } else {
        if ((common)->is_state_no_control() != 0) {
            int* s = &m_player->m_pos.x;
            m_pos.x = s[0];
            m_pos.y = s[1];
            m_pos.z = s[2];
            m_pos.y += FX32_CONST(200);
        } else {
            if (IsVsMode()) {
                unsigned char idx = common->m_player_no;
                if (g_num_stage_stars[idx] != 0) {
                    give_vs_stars(idx, -1);
                }
            }
            m_state = STATE_BOUNCE;
            m_speed.y = FX32_CONST(32);
            m_horz_speed = FX32_CONST(12);
            set_default_gravity();
            md_cc_c.flags &= ~DCC_DISABLED;
        }
    }

    m_particle[1] = 0;
    m_particle[0] = m_particle[1];
}

void daStar_c::state_collect_hold()
{
    int* s = &m_player->m_pos.x;
    m_pos.x = s[0];
    m_pos.y = s[1];
    m_pos.z = s[2];
    m_prev_angle.y = m_player->m_angle.y;
    m_state = STATE_COLLECT_TALK;
    m_seq_timer = 0;
    m_talk_step = 0;
    m_anm_model1.advance();
    spawn_collect_effects();
    if (m_kind == KIND_GET_ANIM) {
        Audio::change_music_volume(0, FX32_CONST(127));
    }
    ++m_music_timer;
}

void daStar_c::state_collect_talk()
{
    u32 r2v;
    u32 b2;
    bool st;
    int* src;
    u8 st2;

    src = &m_player->m_pos.x;
    m_pos.x = src[0];
    m_pos.y = src[1];
    m_pos.z = src[2];
    m_prev_angle.y = m_player->m_angle.y;
    if (m_kind == KIND_GET_ANIM) {
        if (m_music_timer < STAR_STATE_COLLECT_TALK_MUSIC_TIMER_FRAMES_LIMIT) {
            Audio::change_music_volume(0, FX32_CONST(127));
            m_music_timer++;
        } else {
            Audio::change_music_volume(SOUND_VOLUME_HALF, FX32_CONST(12.7));
        }
    }
    if (m_anm_model1.finished() != 0) {
        m_seq_timer++;
    } else {
        empty_collect_talk_step();
    }
    r2v = g_game_mode == GAME_MODE_VS;
    if (r2v != false || (b2 = (actor_id_value == ACTOR_SILVER_STAR)) != 0) {
        u32 is_silver;
        u16 mode;
        is_silver = actor_id_value;
        is_silver = is_silver == ACTOR_SILVER_STAR;
        if (is_silver != false)
            st = 1;
        else
            st = 0;
        mode = m_seq_timer;
        if (mode == STAR_VS_FOURTH_STAR_FRAME && r2v == 0) {
            int idx = m_player->m_player_no;
            if (g_num_stage_stars[idx] == STAR_NUM_VS_STARS - 1) {
                give_vs_stars(idx, 1);
                FxVec3 t1 = this->compute_star_center();
                spawn_number(t1, STAR_NUM_VS_STARS, st, 0, m_player);
                finish_collection();
            }
        } else if (mode == STAR_VS_NORMAL_STAR_FRAME) {
            int idx2 = m_player->m_player_no;
            if (!(g_num_stage_stars[idx2] == STAR_NUM_VS_STARS && r2v == false)) {
                if (r2v == false)
                    give_vs_stars(idx2, 1);
                FxVec3 t2 = this->compute_star_center();
                spawn_number(t2, g_num_stage_stars[m_player->m_player_no], st, 0, m_player);
                finish_collection();
            }
        }
    } else {
        if (m_kind == KIND_GET_ANIM) {
            st2 = STAR_PROMPT_KIND9_TALK_STATE;
        LA:
            if (m_bits.answer == 0) {
                u16* star_flags = &m_star_flags;
                *star_flags = (*star_flags & ~STAR_FLAG_CHOICE_MASK)
                        | ((g_msg_choice_result & STAR_CHOICE_MASK) << STAR_FLAG_CHOICE_SHIFT);
                {
                    u32 b3 = m_bits.answer;
                    if (b3 == STAR_ANSWER_YES) {
                        sound_play_bank2_2_d(NCS_SE_SYS_CLEAR_SAVE);
                    } else if (b3 != STAR_ANSWER_NO) {
                        m_bits.answer = 0;
                    } else {
                        sound_play_bank2_2_d(NCS_SE_SYS_KEY_BACK);
                    }
                }
            }
            m_seq_timer = STAR_STATE_COLLECT_TALK_SEQ_TIMER_FRAMES;
            if (m_player->is_in_no_control_kind(st2) == 0) {
                m_talk_step = SAVE_STEP_WAIT_ANSWER;
                m_state = STATE_SAVE_MESSAGE;
                m_seq_timer = 0;
                m_player->m_flags &= ~CUTSCENE_FLAG;
                CutsceneScript::wrap_up();
            }
            m_anm_model1.advance();
            spawn_collect_effects();
            return;
        }
        if (mStarID == 0 || is_collect_talk_level() != 0) {
            st2 = 1;
            goto LA;
        }
        if (m_home_state == STATE_WAIT_MARKER || mStarID == STAR_ID_UNRECORDED)
            finish_collection();
    }
    m_anm_model1.advance();
    spawn_collect_effects();
}

void daStar_c::state_save_message()
{
    if (m_kind == KIND_GET_ANIM) {
        if (m_music_timer < STAR_STATE_SAVE_MESSAGE_MUSIC_TIMER_FRAMES_LIMIT) {
            Audio::change_music_volume(0, FX32_CONST(127));
            m_music_timer++;
        } else {
            Audio::change_music_volume(SOUND_VOLUME_HALF, FX32_CONST(12.7));
        }
    }
    m_prev_angle.y = m_player->m_angle.y;
    switch (m_talk_step) {
        case SAVE_STEP_WAIT_ANSWER:
            if (m_player->get_talk_state() == PLAYER_TALK_NONE) {
                u32 t = m_bits.answer;
                if (t == STAR_ANSWER_YES) {
                    DialogMessage::display_saving(MSG_SAVING);
                    m_talk_step++;
                    m_player->m_state_flags |= PLAYER_SF_HELD_BY_MESSAGE;
                } else if (t == STAR_ANSWER_NO) {
                    m_talk_step += SAVE_STEP_STAR_COUNT - SAVE_STEP_WAIT_ANSWER;
                    DialogMessage::end_talk();
                }
            }
            break;
        case SAVE_STEP_WAIT_SAVED:
            if (g_msg_box_open == 0) {
                m_talk_step++;
            }
            break;
        case SAVE_STEP_STAR_COUNT:
            if (m_player->show_star_count_message() != 0) {
                m_talk_step++;
            } else {
                m_talk_step += SAVE_STEP_FINISH - SAVE_STEP_STAR_COUNT;
            }
            break;
        case SAVE_STEP_WAIT_COUNT_CLOSED:
            if (g_msg_box_open == 0) {
                DialogMessage::end_talk();
                m_talk_step++;
            }
            break;
        case SAVE_STEP_FINISH:
            m_player->m_state_flags &= ~PLAYER_SF_HELD_BY_MESSAGE;
            m_bits.visible = 0;
            finish_collection();
            break;
    }
}

void daStar_c::state_bounce()
{
    check_bounds();
    m_prev_pos.y = m_pos.y;
    update_wm_clsn(m_with_mesh_clsn, 2);
    if (m_with_mesh_clsn.is_on_wall()) {
        m_prev_angle.y = reflect_angle(m_wall_normal.x, m_wall_normal.z, m_prev_angle.y);
    }
    update_water();
    if (m_with_mesh_clsn.just_hit_ground()) {
        on_bounce_land();
    } else if (m_with_mesh_clsn.is_on_ground()) {
        m_prev_angle.y = reflect_angle(m_wall_normal.x, m_wall_normal.z, m_prev_angle.y);
        if (m_bits.water == WATER_IN)
            m_speed.y = FX32_CONST(14);
        else
            m_speed.y = FX32_CONST(23);
    }
    if (m_state_timer == 0) {
        if (!m_bits.no_pickup)
            check_pickup();
    } else {
        m_state_timer--;
    }
    probe_ground();
    update_sparkle_effect();
}

void daStar_c::state_wait_marker()
{
    daStarBase_c* actor;

    actor = (daStarBase_c*)dActor_c::find_with_id(m_marker_id);
    if (actor == 0) {
        find_marker();
        return;
    }
    if (actor == 0)
        return;

    if (!m_bits.visible) {
        if (mStarID != g_vs_star_spawn_order[g_num_vs_stars_collected])
            return;
        if (actor->m_appear_timer != 0)
            return;

        m_bits.visible = 1;
        maybe_add_star_marker();
        play_bank3_sound_at_position(NCS_SE_SCT_STAR_APPEAR, &m_cam_space_pos);
        return;
    }

    if (!actor->m_bits.hold)
        return;

    m_bits.no_pickup = 0;
    m_state_timer = STAR_STATE_WAIT_MARKER_STATE_TIMER_FRAMES;
    m_state = STATE_BOUNCE;
    m_speed.y = FX32_CONST(32);
    set_default_gravity();

    md_cc_c.flags &= ~DCC_DISABLED;

    {
        daPly_c* player = static_cast<daPly_c*>(actor->m_hit_actor);
        if (!IsVsMode() || player == 0)
            return;

        m_bits.no_pickup = 1;
        m_horz_speed = FX32_CONST(12);
        m_prev_angle.y = get_angle_to_camera(player->m_player_no) + DEG(180);
    }
}

void daStar_c::state_play_and_end()
{
    m_anm_model1.advance();
    spawn_pose_effects();
    if (!m_anm_model1.finished())
        return;
    mark_for_destruction();
}

void daStar_c::state_spin_and_end()
{
    char* p;
    int* src;
    unsigned short t;

    m_seq_timer += 1;
    m_angle.y += DEG(11.25);
    t = m_seq_timer;
    if (t >= STAR_SPIN_VS_STAR_FRAME) {
        if (t == STAR_SPIN_VS_STAR_FRAME) {
            give_vs_stars(m_player->m_player_no, 1);
            FxVec3 center = this->compute_star_center();
            p = (char*)m_player;
            spawn_number(center, g_num_stage_stars[m_player->m_player_no], 1, 0, (dActor_c*)p);
            untrack_star(m_marker_slot);
        }
        m_bits.visible = 0;
        if (m_seq_timer < STAR_STATE_SPIN_AND_END_SEQ_TIMER_FRAMES_LIMIT)
            return;
        stop_collect_sound_obj();
        if (IsVsMode()) {
            mark_for_destruction();
        } else {
            kill_and_track_in_death_table();
        }
    } else {
        src = &m_player->m_pos.x;
        m_pos.x = src[0];
        m_pos.y = src[1];
        m_pos.z = src[2];
        m_pos.y += FX32_CONST(260);
        spawn_collect_effects();
    }
}

int daStar_c::is_collect_talk_level()
{
    int lv = sublevel_to_level(g_current_sublevel);
    if (lv == COURSE_KOOPA1 || lv == COURSE_KOOPA2 || lv == COURSE_KOOPA3 || lv == COURSE_EX_MARIO
        || lv == COURSE_EX_LUIGI || lv == COURSE_EX_WARIO || lv == COURSE_CASTLE)
        return STAR_TALK_COLLECT_LEVEL;
    return 0;
}

void daStar_c::find_marker()
{
    daStarBase_c* found;
    if (dActor_c::find_with_id(m_marker_id))
        return;
    found = 0;
    for (;;) {
        found = (daStarBase_c*)dActor_c::find_with_actor_id(ACTOR_STAR_MARKER, found);
        if (!found)
            return;
        if (mStarID == found->mStarID) {
            int home_state = m_home_state;
            if (home_state == STATE_WAIT_MARKER && found->m_state)
                break;
            if (home_state == STATE_WAIT_MARKER)
                continue;
            if (!found->m_state)
                break;
        }
    }
    m_marker_id = found->unique_id;
    found->link_silver_star_and_star_marker(this);
}

void daStar_c::aim_arc_to(FxVec3* p, int n)
{
    int dy = p->y - m_pos.y;
    if (dy < 0)
        dy = -dy;
    {
        int s0 = CoreLib::sqrt(n);
        int s1 = CoreLib::sqrt(n + dy);
        int s2 = CoreLib::sqrt(n);
        dy = (s0 * STAR_AIM_FRAMES) / (s1 + s2);
    }
    {
        int left = -(n << 1);
        int den = dy * dy;
        n = STAR_AIM_FRAMES - dy;
        m_vert_accel = left / den;
    }
    if (p->y >= m_pos.y) {
        int v = m_vert_accel;
        if (v < 0)
            v = -v;
        m_speed.y = n * v;
    } else {
        int v = m_vert_accel;
        if (v < 0)
            v = -v;
        m_speed.y = (dy + 1) * v;
    }
    m_terminal_velocity = -FX32_CONST(50);
    m_horz_speed = vec3_horz_dist(&m_pos, p) / STAR_AIM_FRAMES;
    m_prev_angle.y = vec3_horz_angle(&m_pos, p);
}

void daStar_c::stop_motion()
{
    m_speed.y = 0;
    m_vert_accel = 0;
    m_terminal_velocity = 0;
    m_horz_speed = 0;
}

void daStar_c::set_default_gravity()
{
    m_vert_accel = -FX32_CONST(1.375);
    m_terminal_velocity = -FX32_CONST(32);
}

void daStar_c::check_pickup()
{
    void* o;
    daPly_c* b;
    int flags;
    unsigned int id;

    id = md_cc_c.other_owner;
    if (id == 0)
        return;
    o = dActor_c::find_with_id(id);
    if (o == 0)
        return;
    b = (daPly_c*)o;

    flags = md_cc_c.hit_flags;
    if (flags & DCC_PLAYER) {
        if (b->m_is_no_control != 0)
            return;
        if (Event::get_bit(STAR_EVENT_BIT_COLLECTING) != 0)
            return;
        if (COOP_STAR_COLLECT(b) == 0)
            return;
        if (m_kind != KIND_SILVER_STARS)
            return;
        o = dActor_c::find_with_id(m_marker_id);
        if (o == 0)
            return;
        ((daStarBase_c*)o)->collect();
    } else {
        if (flags & DCC_YOSHI_TONGUE) {
            if (b->m_is_no_control != 0)
                return;
            if (Event::get_bit(STAR_EVENT_BIT_COLLECTING) != 0)
                return;
            if (m_kind != KIND_SILVER_STARS)
                return;
            o = dActor_c::find_with_id(m_marker_id);
            if (o == 0)
                return;
            ((daStarBase_c*)o)->collect();
        }
    }
}

int daStar_c::collect(daPly_c* player)
{
    void* found;
    int showed_message;
    u8 talk_state;
    int sb;

    m_state = STATE_TOUCHED;
    found = dActor_c::find_with_id(m_marker_id);
    if (found) {
        ((daStarBase_c*)((char*)found))->link_silver_star_and_star_marker(0);
    }
    m_player = player;

    if (player->is_on_shell() != 0) {
        if (is_actor_id(this, ACTOR_SILVER_STAR)) {
            m_state = STATE_SPIN_AND_END;
            m_bits.collected_model = 0;
            m_seq_timer = 0;
            m_particle[1] = 0;
            m_particle[0] = m_particle[1];
            sound_play_bank2_2_d(NCS_SE_SYS_GET_STAR);
            md_cc_c.flags |= DCC_DISABLED;
            md_cc_c.clear();
            spawn_collect_sound_obj(STAR_COLLECT_VOLUME);
            m_sound_obj_mode = STAR_SOUND_MODE_STOP_COUNTER;
            return 1;
        }
    }

    showed_message = 0;
    talk_state = pick_talk_state();
    {
        int t1;
        int t2;
        if (talk_state != 0 && !(t1 = (g_game_mode == GAME_MODE_VS))
            && !(t2 = (actor_id_value == ACTOR_SILVER_STAR)) && m_home_state != STATE_WAIT_MARKER) {
            if (mStarID == 0) {
                sb = player->set_no_control_state(talk_state, STAR_COLLECT_MSG_FIRST_STAR, 0);
                DialogMessage::prepare_talk();
                showed_message = 1;
            } else if (is_collect_talk_level() != 0) {
                sb = player->set_no_control_state(talk_state, STAR_COLLECT_MSG_LEVEL, 0);
                DialogMessage::prepare_talk();
                showed_message = 1;
            } else {
                sb = player->set_no_control_state(talk_state, -1, 0);
            }
        } else {
            sb = player->set_no_control_state(talk_state, -1, 0);
        }
    }

    if (sb != 0) {
        {
            if (!IsVsMode()) {
                Event::set_bit(STAR_EVENT_BIT_COLLECTING);
            } else {
                give_vs_stars(player->m_player_no, 1);
            }
        }
        if (talk_state == 0) {
            Event::set_bit(EVENT_COLLECTING_STAR);
        }

        {
            int b3;
            if (!IsVsMode() && !(b3 = (actor_id_value == ACTOR_SILVER_STAR)) && mStarID < STAR_NUM_COURSE_STARS
                && m_home_state != STATE_WAIT_MARKER) {
                g_collected_star_id = mStarID;
                if (is_star_collected_in_cur_level(mStarID) != 0) {
                    g_new_star_collected = 0;
                } else {
                    g_new_star_collected = 1;
                }
                collect_star_in_cur_level(mStarID);
                if (showed_message != 0) {
                    int lvl;
                    if (m_bits.coin_reward != 0 && found != 0) {
                        ((dActor_c*)found)->track_in_death_table();
                    }
                    lvl = sublevel_to_level(g_current_sublevel);
                    if (lvl <= STAR_LAST_COIN_RECORD_LEVEL) {
                        int rec = SaveImage::get_coin_record(lvl);
                        if (rec < num_coins()) {
                            SaveImage::set_coin_record_if_higher(
                                    lvl, (u8)(g_num_coins[player->m_player_no] & STAR_NUM_COIN_RECORD_MASK)
                            );
                        }
                    }
                }
            }
        }

        if (m_home_state == STATE_WAIT_MARKER) {
            g_num_vs_stars_collected++;
        }
        sound_play_bank2_2_d(NCS_SE_SYS_GET_STAR);
        m_state = STATE_COLLECT_BEGIN;
        m_player = player;
        {
            if (!IsVsMode()) {
                m_player->m_flags |= CUTSCENE_FLAG;
                m_flags |= CUTSCENE_FLAG;
                g_next_actor_update_mask |= CUTSCENE_FLAG;
            }
        }
        md_cc_c.flags |= DCC_DISABLED;
        md_cc_c.clear();
        {
            if (is_actor_id(this, ACTOR_STAR) && talk_state != 0) {
                player->heal(STAR_HEAL_AMOUNT);
            }
        }
        stop_motion();
        g_msg_choice_result = 0;
        return 1;
    }
    return 0;
}

s32 daStar_c::on_yoshi_try_eat()
{
    return YOSHI_EAT_SWALLOW;
}

void daStar_c::on_turn_into_egg(daPly_c& player)
{
    return collect_by_egg(&player);
}

void daStar_c::collect_by_egg(daPly_c* player)
{
    daStarBase_c* marker = (daStarBase_c*)dActor_c::find_with_id(m_marker_id);
    if (marker != 0)
        marker->link_silver_star_and_star_marker(0);

    m_player = player;
    stop_motion();
    m_flags &= ~MFLAG_YOSHI_MOUTH_B;
    collect(player);
}

void daStar_c::maybe_add_star_marker()
{
    signed char g1 = g_current_sublevel;
    int t;
    if (g1 == SUBLEVEL_CASTLE_2F) {
        if (mStarID == 5) {
            return;
        }
    }
    if (g1 == SUBLEVEL_HIGH_MT) {
        if (mStarID == 4) {
            if (g_current_entrance_id != STAR_HIGH_MT_STAR_ENTRANCE) {
                return;
            }
            add_star_marker();
            return;
        }
    }
    if (m_marker_type == STAR_MARKER_AUTO) {
        t = m_kind;
        if ((t != KIND_LAUNCH) && (t != KIND_LAUNCH_TO_MARKER)) {
            return;
        }
    }
    add_star_marker();
}

void daStar_c::add_star_marker()
{
    s8 i;
    if (m_marker_slot >= 0)
        return;
    for (i = 0; i < STAR_NUM_MARKER_SLOTS; i++) {
        if (g_star_markers[i] != 0)
            continue;

        if (m_marker_type == STAR_MARKER_AUTO) {
            if (m_bits.collected_model) {
                set_star_marker(i, this, STAR_MARKER_COLLECTED);
            } else {
                set_star_marker(i, this, STAR_MARKER_POWER);
            }
        } else {
            if (m_marker_type == STAR_MARKER_POWER) {
                int kind;
                if (m_bits.collected_model
                    || (((kind = m_kind) == KIND_HELD || kind == KIND_HIDDEN)
                        && is_star_collected_in_cur_level(mStarID) != 0))
                    m_marker_type = STAR_MARKER_COLLECTED;
            }
            set_star_marker(i, this, m_marker_type);
        }

        m_marker_slot = i;
        if (m_state == STATE_WAIT_MARKER) {
            if (g_num_vs_stars_collected == 0)
                return;
        }
        show_vs_new_star_banner();
        return;
    }
}

void daStar_c::check_bounds()
{
    int v;
    int y;
    v = m_pos.x;
    y = 0;
    if (y > v) {
        v = -v;
    }
    if (v <= FX32_CONST(80000)) {
        v = m_pos.z;
        if (v < y) {
            v = -v;
        }
        if (v <= FX32_CONST(80000)) {
            y = m_pos.y;
            if ((y >= m_min_pos_y) && (y <= FX32_CONST(80000))) {
                return;
            }
        }
    }
    return_to_home();
}

void daStar_c::return_to_home()
{
    daStarBase_c* a;

    a = (daStarBase_c*)dActor_c::find_with_id(m_marker_id);
    if (a == 0) {
        mark_for_destruction();
        return;
    }

    if (m_home_state == STATE_WAIT_MARKER) {
        m_pos = m_home_pos;
        d_bg_ch_actr_set_actor_pos((dBgCh_Actr*)(void*)&m_with_mesh_clsn, &m_pos);
        m_state = m_home_state;
        stop_motion();
        md_cc_c.flags |= DCC_DISABLED;
        m_bits.visible = 0;
        m_bits.no_pickup = 1;
        m_bits.water = WATER_NONE;
        if (a->create_param & STAR_BASE_PARAM_STAY_HIDDEN) {
            return;
        }
        {
            a->m_bits.hold = 0;
            a->m_bits.visible = 1;
        }
        a->m_hit_actor = 0;
        return;
    }

    {
        if (m_bits.relink) {
            relink_marker();
            return;
        }
    }

    m_pos = m_home_pos;
    d_bg_ch_actr_set_actor_pos((dBgCh_Actr*)(void*)&m_with_mesh_clsn, &m_pos);
    m_state = m_home_state;
    m_speed.y = FX32_CONST(32);
    set_default_gravity();
    m_state_timer = STAR_RETURN_TO_HOME_STATE_TIMER_FRAMES;
}

void daStar_c::on_bounce_land()
{
    struct FxVec3 v;
    struct FxVec3 w;
    dActor_c* p;
    int r;

    if (m_bits.no_pickup) {
        m_bits.no_pickup = 0;
        m_state_timer = 0;
    }
    play_bank3_sound_at_position(NCS_SE_SCT_STAR_BOUND, &m_cam_space_pos);
    if (m_bits.water == WATER_IN) {
        m_horz_speed = FX32_CONST(12);
        m_speed.y = FX32_CONST(14);
    } else {
        m_horz_speed = FX32_CONST(12);
        m_speed.y = FX32_CONST(23);
    }
    r = m_with_mesh_clsn.get_floor_result()->surface.clps.get_surface_type();
    if (r == SURFACE_TYPE_LAVA || r == SURFACE_TYPE_QUICKSAND_SINK) {
        w = m_safe_pos;
        aim_arc_to(&w, FX32_CONST(200));
        return;
    }
    if (r == SURFACE_TYPE_DEATH_PIT || r == SURFACE_TYPE_SAFE_PIT) {
        return_to_home();
        return;
    }
    set_default_gravity();
    m_safe_pos = m_pos;
    p = (dActor_c*)closest_player();
    if (p == 0)
        return;
    {
        int* s = &p->m_pos.x;
        v.x = s[0];
        v.y = s[1];
        v.z = s[2];
    }
    if (vec3_dist(&m_pos, &v) < FX32_CONST(1200)) {
        m_prev_angle.y = vec3_horz_angle(&v, &m_pos);
        if (m_floor_normal.y >= FX_SinCosTable_[STAR_SLOPE_LIMIT_ANGLE_IDX * 2 + 1]) {
            if (g_current_sublevel != SUBLEVEL_PEACH_SLIDER)
                return;
            if (m_with_mesh_clsn.get_floor_result()->surface.clps.get_floor_class() != STAR_FLOOR_CLASS_SLIDE)
                return;
        }
        m_prev_angle.y += DEG(180);
    } else {
        dActor_c* q = farthest_player();
        if (q != 0) {
            m_prev_angle.y = vec3_horz_angle(&m_pos, &q->m_pos);
        }
    }
}

void daStar_c::update_water()
{
    struct FxVec3 v;
    int tx, ty, tz, ta;

    if (m_bits.water < WATER_IN) {
        if (m_bits.water != WATER_TOUCH) {
            if (m_with_mesh_clsn.touches_water() == 0)
                return;
        }
        if (m_bits.water == WATER_NONE) {
            m_bits.water = WATER_TOUCH;
            m_pos.y = m_prev_pos.y;
            m_with_mesh_clsn.clear_ground_flag();
            m_with_mesh_clsn.clear_just_hit_ground_flag();
            m_with_mesh_clsn.stop_detecting_water();
        }
        dBgCh_Gnd rc;
        rc.start_detecting_water();
        ty = m_pos.y;
        tz = m_pos.z;
        tx = m_pos.x;
        ta = ty + FX32_CONST(160);
        v.x = tx;
        v.y = ta;
        v.z = tz;
        rc.set_obj_and_pos(v, this);
        if (rc.detect_clsn() != 0) {
            if (clps_is_water((int*)&rc.surface) != 0) {
                m_water_height = rc.clsn_y;
                g_water_height = m_water_height;
                if (m_water_height >= m_pos.y + FX32_CONST(60)) {
                    m_bits.water = WATER_IN;
                    m_vert_accel = -FX32_CONST(0.4375);
                    m_terminal_velocity = -FX32_CONST(16);
                    m_horz_speed = FX32_CONST(12);
                    m_speed.y = 0;
                }
            }
        }
    } else {
        if (g_water_height < m_pos.y + FX32_CONST(60)) {
            m_bits.water = WATER_NONE;
            set_default_gravity();
            m_with_mesh_clsn.start_detecting_water();
        }
    }
}

void daStar_c::finish_collection()
{
    if (m_anm_model1.finished() == 0)
        return;
    stop_collect_sound_obj();
    m_bits.visible = 0;
    untrack_star(m_marker_slot);
    if (IsVsMode()) {
        mark_for_destruction();
    } else {
        kill_and_track_in_death_table();
    }
    m_player->m_flags &= ~CUTSCENE_FLAG;
    m_flags &= ~CUTSCENE_FLAG;
    g_next_actor_update_mask &= ~CUTSCENE_FLAG;
    Event::clear_bit(STAR_EVENT_BIT_COLLECTING);
    Event::clear_bit(EVENT_COLLECTING_STAR);
}

void daStar_c::update_model_matrix()
{
    struct FxVec3 v;
    s16* ang;
    int t;

    if (m_kind == KIND_OPEN_ANIM) {
        vec3_asr(&v, &m_pos, STAR_POS_SHIFT);
        matrix4_x3_from_translation(&m_anm_model1.mat4x3, v.x, v.y, v.z);
    } else if (m_carry_matrix != 0) {
        m_anm_model1.mat4x3 = *m_carry_matrix;
    } else if (!m_bits.no_spin) {
        ang = &m_angle.y;
        t = *ang + DEG(16.875);
        *ang = t;
        matrix4_x3_from_rotation_y(&m_anm_model1.mat4x3, m_angle.y);
        m_anm_model1.mat4x3.t.x = m_pos.x >> 3;
        m_anm_model1.mat4x3.t.y = m_pos.y >> 3;
        m_anm_model1.mat4x3.t.z = m_pos.z >> 3;
    } else {
        matrix4_x3_from_rotation_y(&m_anm_model1.mat4x3, m_prev_angle.y);
        m_anm_model1.mat4x3.t.x = m_pos.x >> 3;
        m_anm_model1.mat4x3.t.y = (m_pos.y + FX32_CONST(50)) >> 3;
        m_anm_model1.mat4x3.t.z = m_pos.z >> 3;
    }

    m_anm_model2.mat4x3 = m_anm_model1.mat4x3;
    draw_shadow();
}

void daStar_c::draw_shadow()
{
    int scale, rad, delta, shadow_radius, t;
    int cond;

    if (!m_bits.visible)
        return;
    cond = m_flags & MFLAG_YOSHI_MOUTH_B;
    cond = cond != 0;
    if (cond != false)
        return;
    if (m_bits.no_spin)
        return;

    scale = m_scale.x;
    rad = scale * STAR_CLSN_RADIUS_OTHER;
    cond = actor_id_value;
    cond = cond == ACTOR_STAR;
    if (cond != false)
        rad = scale * STAR_CLSN_RADIUS_STAR;

    delta = m_pos.y - m_ground_y;
    if (delta <= FX32_CONST(1))
        delta = FX32_CONST(1);

    shadow_radius = rad - FX_MUL(delta, FX32_CONST(0.09375));
    if (shadow_radius < FX32_CONST(10))
        shadow_radius = FX32_CONST(10);

    t = delta + FX32_CONST(40);

    m_shadow_mtx = g_identity_matrix4x3;

    m_shadow_mtx.t.x = m_pos.x >> 3;
    m_shadow_mtx.t.y = m_pos.y >> 3;
    m_shadow_mtx.t.z = m_pos.z >> 3;

    drop_shadow_rad_height(m_shadow_model, m_shadow_mtx, shadow_radius, t, STAR_SHADOW_ALPHA);
}

FxVec3 daStar_c::compute_star_center()
{
    FxVec3 result;
    FxVec3* out = &result;
    daStar_c* b = this;
    Mat4x3 local;
    FxVec3 zero;
    zero.x = 0;
    zero.y = 0;
    zero.z = 0;
    if (vec3_not_equal(&b->m_center, &zero) != 0) {
        out->x = b->m_center.x;
        out->y = b->m_center.y;
        out->z = b->m_center.z;
        return result;
    }
    matrix4_x3_from_translation(&g_scratch_mtx, b->m_pos.x, b->m_pos.y, b->m_pos.z);
    matrix4_x3_apply_in_place_to_rotation_y(&g_scratch_mtx, b->m_prev_angle.y);
    local = *b->m_anm_model1.data.transforms;
    MTX_Concat43(&local, &g_scratch_mtx, &g_scratch_mtx);
    b->m_center.x = g_scratch_mtx.t.x;
    b->m_center.y = g_scratch_mtx.t.y;
    b->m_center.z = g_scratch_mtx.t.z;
    VEC_Subtract(&b->m_center, &b->m_pos, &b->m_center);
    vec3_lsl_in_place(&b->m_center, STAR_CENTER_OFFSET_SHIFT);
    VEC_Add(&b->m_center, &b->m_pos, &b->m_center);
    {
        int* p = &b->m_center.y;
        *p = b->m_anm_model1.data.bones->scale_x * STAR_CENTER_LIFT_SCALE + *p;
    }
    out->x = b->m_center.x;
    out->y = b->m_center.y;
    out->z = b->m_center.z;
    return result;
}

void daStar_c::update_trail_effect()
{
    FxVec3 v;
    v.x = m_pos.x;
    v.y = m_pos.y;
    v.z = m_pos.z;
    v.y += FX32_CONST(13);
    m_particle[0] = ParticleFx::EffectSystem::New(m_particle[0], PTCL_STAR_TRAIL, v.x, v.y, v.z, 0, 0);
}

void daStar_c::spawn_collect_effects()
{
    FxVec3 vc;
    if (m_anm_model1.finished())
        return;
    FxVec3 v = this->compute_star_center();
    vc.x = v.x;
    vc.y = v.y;
    vc.z = v.z;
    if (m_state != STATE_SPIN_AND_END)
        vc.y = v.y + FX32_CONST(50);
    VEC_Subtract(&vc, &m_pos, &vc);
    vc.x = FX_MUL(vc.x, m_scale.x);
    vc.y = FX_MUL(vc.y, m_scale.y);
    vc.z = FX_MUL(vc.z, m_scale.z);
    VEC_Add(&vc, &m_pos, &vc);
    m_particle[0] = ParticleFx::EffectSystem::New(m_particle[0], PTCL_STAR_COLLECT_A, vc.x, vc.y, vc.z, 0, 0);
    m_particle[1] = ParticleFx::EffectSystem::New(m_particle[1], PTCL_STAR_COLLECT_B, vc.x, vc.y, vc.z, 0, 0);
}

void daStar_c::spawn_pose_effects()
{
    ModelJoint* root;

    root = m_anm_model1.data.bones;

    if (!m_anm_model1.finished() && (((u32)m_anm_model1.curr_frame << 4) >> 0x10) >= STAR_POSE_FIRST_FRAME
        && root->scale_x != 0) {
        struct FxVec3 v1 = this->compute_star_center();
        m_particle[0] = ParticleFx::EffectSystem::New(m_particle[0], PTCL_STAR_POSE, v1.x, v1.y, v1.z, 0, 0);
        return;
    }

    if (!m_anm_model1.will_hit_frame(0x75))
        return;
    struct FxVec3 v2 = this->compute_star_center();
    ParticleFx::EffectSystem::new_simple(PTCL_STAR_POSE_END, v2.x, v2.y, v2.z);
}

void daStar_c::update_sparkle_effect()
{
    if (m_sparkle_timer == 0)
        return;
    m_sparkle_timer--;
    if (m_sparkle_timer == 0)
        m_particle[2] = 0;
    FxVec3 pos = m_pos;
    pos.y += FX32_CONST(13);
    m_particle[2] = ParticleFx::EffectSystem::New(m_particle[2], PTCL_STAR_SPARKLE, pos.x, pos.y, pos.z, 0, 0);
}

void daStar_c::update_silver_trail_effect()
{
    if (!is_actor_id(this, ACTOR_SILVER_STAR))
        return;
    FxVec3 v = this->compute_star_center();
    m_particle[3] = ParticleFx::EffectSystem::New(m_particle[3], PTCL_SILVER_STAR_TRAIL, v.x, v.y, v.z, 0, 0);
}

void daStar_c::empty_collect_talk_step()
{ }

void daStar_c::stop_collect_sound_obj()
{
    unsigned int id;
    daSoundObj_c* a;
    if (m_sound_obj_mode == 0)
        return;
    id = m_sound_obj_id;
    if (id == 0)
        return;
    a = (daSoundObj_c*)dActor_c::find_with_id(id);
    if (a != 0) {
        if (m_sound_obj_mode == 1)
            a->m_counter_limit = 0;
        else
            a->mark_for_destruction();
    }
    m_sound_obj_id = 0;
}

void daStar_c::spawn_sound_obj6()
{
    if (m_sound_obj6_state != SOUND_OBJ6_IDLE)
        return;
    if (spawn_sound_obj(STAR_SOUND_OBJ_AMBIENT))
        m_sound_obj6_state = STAR_SOUND_OBJ6_SPAWNED;
}

int daStar_c::rearm_sound_obj6()
{
    m_sound_obj6_state = SOUND_OBJ6_IDLE;
    return 1;
}

void daStarBase_c::collect()
{
    play_bank3_sound_at_position(NCS_SE_SCT_GLASS_BROKEN, &m_cam_space_pos);
    {
        m_bits.hold = 1;
        m_bits.visible = 0;
    }
    md_cc_ac_pos_c.clear();
    ParticleFx::EffectSystem::new_simple(PTCL_STAR_MARKER_COLLECT_A, m_pos.x, m_pos.y, m_pos.z);
    ParticleFx::EffectSystem::new_simple(PTCL_STAR_MARKER_COLLECT_B, m_pos.x, m_pos.y, m_pos.z);
    ParticleFx::EffectSystem::new_simple(PTCL_STAR_MARKER_COLLECT_C, m_pos.x, m_pos.y, m_pos.z);
}

void daStar_c::probe_ground()
{
    dBgCh_Gnd rc;
    FxVec3 v;
    v.x = m_pos.x;
    v.y = m_pos.y;
    v.z = m_pos.z;
    v.y += FX32_CONST(50);
    rc.set_obj_and_pos(v, 0);
    rc.m_probe_height = FX32_CONST(1000);
    if (rc.detect_clsn())
        m_ground_y = rc.clsn_y;
    else
        m_ground_y = STAR_GROUND_Y_NONE;
}

int daStar_c::place_camera_at_star_camera(dCamera_c* cam)
{
    dActor_c* a = 0;
    for (;;) {
        a = dActor_c::find_with_actor_id(ACTOR_CAMERA_MARKER, a);
        if (a == 0)
            break;
        if (mStarID == (a->create_param & STAR_PARAM_ID_MASK)) {
            cam->set_look_at(m_pos);
            cam->set_pos(a->m_pos);
            return 1;
        }
    }
    return 0;
}

void daStar_c::place_camera_on_ring(dCamera_c* cam)
{
    FxVec3 vec[2];
    int flag;
    int dist;
    unsigned int try_index = 0;

    vec[0].x = m_pos.x;
    vec[0].y = m_pos.y;
    vec[0].z = m_pos.z;
    cam->set_look_at(vec[0]);

    vec[0].y += FX32_CONST(200);
    vec[1] = vec[0];
    dist = vec3_dist(&vec[0], &m_cam_pos);

    unsigned short mode = m_cam_seq;
    flag = ((mode == STAR_CAM_SEQ_APPEAR_START && (dist > FX32_CONST(1000) || dist < FX32_CONST(500)))
            || (mode != STAR_CAM_SEQ_APPEAR_START && dist > FX32_CONST(1000)))
            && is_area_showing(m_saved_area_id);

    while (1) {
        if (try_index >= STAR_CAM_TRY_DROP_FAR)
            vec[0].y -= FX32_CONST(600);
        else if (try_index >= STAR_CAM_TRY_DROP_NEAR)
            vec[0].y -= FX32_CONST(300);
        else if (try_index >= STAR_CAM_TRY_RISE_FAR)
            vec[0].y += FX32_CONST(600);
        else if (try_index >= STAR_CAM_TRY_RISE_NEAR)
            vec[0].y += FX32_CONST(300);

        if (flag) {
            short ang = vec3_horz_angle(&vec[0], &m_cam_pos);
            vec[0].x = FX_SinIdx((u16)(s16)(ang + STAR_CAM_TRY_YAW(try_index)) >> 4) * STAR_CAM_PUSH_DISTANCE
                    + vec[0].x;
            vec[0].z = FX_CosIdx((u16)(s16)(ang + STAR_CAM_TRY_YAW(try_index)) >> 4) * STAR_CAM_PUSH_DISTANCE
                    + vec[0].z;
            cam->set_pos(vec[0]);
        } else {
            if (!is_area_showing(m_area_id))
                return;
            short ang = vec3_horz_angle(&vec[0], &m_cam_pos);
            vec[0].x += FX_MUL(dist, FX_SinIdx((u16)(s16)(ang + STAR_CAM_TRY_YAW(try_index)) >> 4));
            vec[0].z += FX_MUL(dist, FX_CosIdx((u16)(s16)(ang + STAR_CAM_TRY_YAW(try_index)) >> 4));
            cam->set_pos(vec[0]);
        }

        if (!is_area_showing(m_area_id))
            return;

        {
            dBgCh_Lin rl;
            FxVec3 a;
            FxVec3 b;
            a.x = m_pos.x;
            a.y = m_pos.y;
            a.z = m_pos.z;
            b.x = vec[0].x;
            b.y = vec[0].y;
            b.z = vec[0].z;
            rl.set_obj_and_line(a, b, this);
            if (rl.detect_clsn()) {
                try_index = (try_index + 1) & STAR_CAM_TRY_MASK;
                vec[0] = vec[1];
                if (try_index >= STAR_CAM_MAX_TRIES) {
                    cam->set_pos(m_cam_pos);
                    return;
                }
                continue;
            }
            return;
        }
    }
}

void daStar_c::step_camera_cutscene()
{
    FxVec3 v;
    dCamera_c* cam;

    if ((g_next_actor_update_mask & CUTSCENE_FLAG) == 0)
        return;

    if (m_cam_seq == STAR_CAM_SEQ_NONE)
        return;

    v.x = m_pos.x;
    cam = g_camera;
    v.y = m_pos.y;
    v.z = m_pos.z;

    switch (m_cam_seq) {
        case STAR_CAM_SEQ_FLY_START: {
            FxVec3* s1 = &cam->lookAt;
            FxVec3* s2 = &cam->pos;
            m_cam_look_at.x = s1->x;
            m_cam_look_at.y = s1->y;
            m_cam_look_at.z = s1->z;
            m_cam_pos.x = s2->x;
            m_cam_pos.y = s2->y;
            m_cam_pos.z = s2->z;
        }
            place_camera_at_star_camera(cam);
            cam->hold_for_script();
            if (place_camera_at_star_camera(cam) == 0)
                place_camera_on_ring(cam);
            m_cam_seq += 1;
            break;
        case STAR_CAM_SEQ_FLY:
            if (m_state != STATE_FLY_TO_MARKER)
                return;
            cam->set_look_at(v);
            break;
        case STAR_CAM_SEQ_APPEAR_START: {
            FxVec3* s1 = &cam->lookAt;
            FxVec3* s2 = &cam->pos;
            m_cam_look_at.x = s1->x;
            m_cam_look_at.y = s1->y;
            m_cam_look_at.z = s1->z;
            m_cam_pos.x = s2->x;
            m_cam_pos.y = s2->y;
            m_cam_pos.z = s2->z;
        }
            cam->hold_for_script();
            if (place_camera_at_star_camera(cam) == 0)
                place_camera_on_ring(cam);
            m_cam_seq += 1;
            break;
        case STAR_CAM_SEQ_APPEAR:
            cam->set_look_at(v);
            if (m_scale.x == FX32_ONE || m_scale.x == 0)
                m_cam_seq = STAR_CAM_SEQ_APPEAR_WAIT;
            break;
        case STAR_CAM_SEQ_RESTORE:
            cam->set_look_at(m_cam_look_at);
            cam->set_pos(m_cam_pos);
            m_cam_seq += 1;
            break;
        case STAR_CAM_SEQ_END:
            cam->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
            m_flags &= ~CUTSCENE_FLAG;
            g_next_actor_update_mask &= ~CUTSCENE_FLAG;
            m_cam_seq = STAR_CAM_SEQ_NONE;
            m_area_id = m_saved_area_id;
            break;
        default:
            m_cam_seq += 1;
            break;
    }
}

void daStar_c::link_random_free_marker()
{
    daStarBase_c* found;
    daStarBase_c* arr[STAR_NUM_FREE_MARKERS] = { 0 };
    int cnt;
    unsigned int idx;

    found = 0;
    cnt = 0;
    do {
        found = (daStarBase_c*)dActor_c::find_with_actor_id(ACTOR_STAR_MARKER, found);
        if (found == 0)
            break;
        if ((found->m_state == STATE_LAND && dActor_c::find_with_id(found->m_linked_star_id) == 0)
            || (found->m_state != STATE_LAUNCH && found->m_bits.hold
                && dActor_c::find_with_id(found->m_linked_star_id) == 0)) {
            arr[cnt] = found;
            cnt++;
        }
    } while (cnt < STAR_NUM_FREE_MARKERS);

    idx = ((unsigned int)random_int_internal(&g_actor_rng.value) >> 16) % (unsigned int)cnt;
    found = arr[idx];
    if (found == 0)
        return;
    m_marker_id = found->unique_id;
    found->link_silver_star_and_star_marker(this);
}

void daStar_c::relink_marker()
{
    daStarBase_c* a = (daStarBase_c*)dActor_c::find_with_id(m_marker_id);
    int* s;
    m_bits.water = WATER_NONE;
    s = &a->m_pos.x;
    m_pos.x = s[0];
    m_pos.y = s[1];
    m_pos.z = s[2];
    d_bg_ch_actr_set_actor_pos((dBgCh_Actr*)(void*)&m_with_mesh_clsn, &m_pos);
    if (a->m_state == STATE_LAND) {
        m_home_state = a->m_linked_star_state;
        m_state = m_home_state;
        if (m_state != STATE_IDLE)
            return;
        stop_motion();
    } else {
        a->m_bits.hold = 0;
        a->m_bits.visible = 1;
        m_state = STATE_WAIT_MARKER;
        md_cc_c.flags |= DCC_DISABLED;
        m_bits.visible = 0;
        m_bits.no_pickup = 1;
    }
}

u8 daStar_c::pick_talk_state()
{
    int c, a, b;
    unsigned char star_id = mStarID;
    if (star_id == STAR_ID_UNRECORDED)
        return STAR_TALK_UNRECORDED;

    a = g_game_mode == GAME_MODE_VS;
    if (a != false || (b = (actor_id_value == ACTOR_SILVER_STAR)) != false
        || (c = m_home_state) == STATE_WAIT_MARKER)
        return STAR_TALK_VS_OR_MARKER;

    if (star_id == 0 || is_collect_talk_level() != 0)
        return STAR_TALK_COLLECT_LEVEL;
    return 0;
}

void daStarBase_c::spawn_red_coin_star_if_necessary()
{
    FxVec3 v;
    daStar_c* star;
    int y;
    if (m_bits.spawned)
        return;
    if (num_red_coins() != STAR_NUM_RED_COINS)
        return;
    v.x = m_pos.x;
    y = m_pos.y;
    v.y = y;
    v.z = m_pos.z;
    v.y = y + FX32_CONST(120);
    star = (daStar_c*)dActor_c::spawn(ACTOR_STAR, mStarID, v, 0, m_area_id, -1);
    if (star == 0)
        return;
    star->add_star_marker();
    star->m_bits.coin_reward = 1;
    star->m_marker_id = unique_id;
    m_bits.spawned = 1;
}

void daStar_c::seek_new_marker(daPly_c* player, int gate)
{
    if (gate == 0) {
        struct FxVec3 pos[2];
        bool b;
        int* v;
        v = &player->m_pos.x;
        pos[0].x = v[0];
        pos[0].y = v[1];
        pos[0].z = v[2];
        b = (actor_id_value != ACTOR_STAR);
        b = (b != 0);
        pos[0].y = pos[0].y + FX32_CONST(200);
        pos[1].x = pos[0].x;
        pos[1].z = pos[0].z;
        pos[1].y = pos[0].y;
        spawn_number(pos[1], g_num_stage_stars[player->m_player_no], b, STAR_NUMBER_DELAY_FRAMES, player);
    }
    m_bits.relink = 1;
    link_random_free_marker();
}

void daStarBase_c::link_silver_star_and_star_marker(daStar_c* star)
{
    if (star != 0) {
        m_linked_star_id = star->unique_id;
        m_linked_star_state = star->m_state;
        short s = star->m_death_table_id;
        if (s >= 0)
            m_linked_star_death_table_id = s;
    } else {
        m_linked_star_death_table_id = -1;
        m_linked_star_id = 0;
    }
}

void load_silver_star_and_number(void)
{
    dExtSimpleModel_c::load_file(g_silver_number_model_file);
    dExtSimpleModel_c::load_file(g_silver_star_model_file);
}

void unload_silver_star_and_number(void)
{
    g_silver_number_model_file.release();
    g_silver_star_model_file.release();
}

void daStar_c::set_switch_state(int r1)
{
    if (r1 == 0) {
        m_bits.switch_on = 0;
        if (g_next_actor_update_mask & CUTSCENE_FLAG)
            return;
        m_flags |= CUTSCENE_FLAG;
        g_next_actor_update_mask |= CUTSCENE_FLAG;
        m_cam_seq = STAR_CAM_SEQ_APPEAR_START;
        return;
    }
    m_bits.switch_on = 1;
}

void daStar_c::collect_no_pose(daPly_c* arg)
{
    m_player = arg;
    m_player->m_flags |= CUTSCENE_FLAG;
    m_flags |= CUTSCENE_FLAG;
    g_next_actor_update_mask |= CUTSCENE_FLAG;
    spawn_collect_sound_obj(0);
    m_sound_obj_mode = 1;
    stop_motion();
    collect_star_in_cur_level(mStarID);
    sound_play_bank2_2_d(NCS_SE_SYS_GET_STAR);
}

void daStar_c::check_ice_block()
{
    dActor_c* o;
    if (m_ice_checked)
        return;
    o = dActor_c::find_with_actor_id(ACTOR_ICE_BLOCK_LL, 0);
    while (o) {
        if (vec3_dist(&m_pos, &o->m_pos) < FX32_CONST(200)) {
            m_in_ice_block = 1;
            ((daObjIceBlock_c*)o)->m_contained_actor = this;
            break;
        }
        o = dActor_c::find_with_actor_id(ACTOR_ICE_BLOCK_LL, o);
    }
    m_ice_checked = 1;
}

void daStar_c::spawn_collect_sound_obj(int arg)
{
    if (m_sound_obj_id != 0)
        return;
    daSoundObj_c* s = (daSoundObj_c*)spawn_sound_obj(STAR_SOUND_OBJ_COLLECT);
    if (s == 0)
        return;
    m_sound_obj_id = s->unique_id;
    s->m_sound_id = pick_collect_sound_id();
    s->m_volume = arg;
}

void daStar_c::init_open_anim()
{
    struct FxVec3 v;
    m_kind = KIND_OPEN_ANIM;
    m_anm_model1.set_anim(
            (struct BCAFile*)g_power_star_open_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0
    );
    m_anm_model2.set_anim(
            (struct BCAFile*)g_power_star_open_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0
    );
    v.x = g_star_clsn_offset[0];
    v.y = g_star_clsn_offset[1];
    v.z = g_star_clsn_offset[2];
    md_cc_c.init(this, v, FX32_CONST(100), FX32_CONST(150), DCC_DISABLED, 0);
    m_state = STATE_PLAY_AND_END;
    m_bits.no_spin = 1;
    m_bits.visible = 1;
}

void daStar_c::init_get_anim()
{
    m_kind = KIND_GET_ANIM;
    m_anm_model1.set_anim((BCAFile*)g_power_star_get_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    m_anm_model2.set_anim((BCAFile*)g_power_star_get_animation_file.file_ptr, ANIM_PLAY_ONCE, FX32_ONE, 0);
    {
        FxVec3 v;
        v.x = g_star_clsn_offset[0];
        v.y = g_star_clsn_offset[1];
        v.z = g_star_clsn_offset[2];
        md_cc_c.init(this, v, FX32_CONST(100), FX32_CONST(150), DCC_DISABLED, 0);
    }
    m_bits.no_spin = 1;
    m_bits.visible = 1;
    mStarID = STAR_ID_GET_ANIM;
    m_state = STATE_COLLECT_HOLD;
}

void daStar_c::reset_appearance()
{
    m_scale.x = 0;
    m_scale.y = 0;
    m_scale.z = 0;
    m_bits.switch_on = 0;
    untrack_star(m_marker_slot);
    m_bits.appeared = 0;
    m_appear_timer = 0;
    m_state_timer = 0;
}

/* (the decomp's force_da_star_base_c_dtor_order, a matching aid that its stock build drops, left out: 44 bytes
   kept here otherwise) */

ModelFileRef g_power_star_model_file(ASSET_OBJ_STAR_BMD);
ModelFileRef g_transparent_star_model_file(ASSET_OBJ_STAR_KARA_BMD);
ModelFileRef g_silver_star_model_file(ASSET_OBJ_STAR_SILVER_BMD);
ModelFileRef g_star_base_model_file(ASSET_STAR_BASE_BMD);
ModelFileRef g_star_box_model_file(ASSET_STAR_BOX_BMD);
AnimationFileRef g_power_star_get_animation_file(ASSET_OBJ_STAR_GET_BCA);
AnimationFileRef g_power_star_swim_get_animation_file(ASSET_OBJ_STAR_SWIM_GET_BCA);
AnimationFileRef g_power_star_wait_animation_file(ASSET_OBJ_STAR_WAIT_BCA);
AnimationFileRef g_power_star_open_animation_file(ASSET_OBJ_STAR_OPEN_BCA);

state_handler s_power_star_states[14] = {
    &daStar_c::state_launch,       &daStar_c::state_rise,         &daStar_c::state_fly_to_marker,
    &daStar_c::state_land,         &daStar_c::run_idle,          &daStar_c::state_collect_begin,
    &daStar_c::state_collect_hold, &daStar_c::state_collect_talk, &daStar_c::state_bounce,
    &daStar_c::state_wait_marker,  &daStar_c::state_touched,      &daStar_c::state_save_message,
    &daStar_c::state_play_and_end, &daStar_c::state_spin_and_end,
};
