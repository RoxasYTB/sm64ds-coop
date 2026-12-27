//cpp
/* daObjPowerUpItem_c -- the power flower (a '?' block's, and the castle's mirror room's: create_param 0xffff,
 * FLOWER_PARAM_PERSISTENT, Luigi's vanish flowers).
 * sm64ds-coop, no lockstep (1.4, WP-K, rule d9 pending the user): the mirror room's flowers are made on every
 * console (retail made them only where the nearest player was Luigi: each console its own player, as the
 * level loads with ours alone), shown and touchable while a Luigi plays in this level (coop_flower_hidden:
 * one arriving later too), and only Luigi takes one (check_pickup; Yoshi's tongue none: on_yoshi_try_eat).
 * The others' copy goes by w_cap.inc's GONE (coop_wcap_meet, coop_wcap_class_ev). This file keeps its retail
 * size: check_pickup and the new test are Thumb (their callers' BLs: the linker's).
 */
#pragma defer_codegen off

#include "game/game_common.h"
#include "game/actors/item/power_flower.h"
#include "game/actor/spawn_params.h"
#include "engine/file/shared_file_ref.h"
#include "engine/save/save_file.h"
#include "game/framework/process_root.h"
#include "engine/collision/hitbox.h"
#include "game/game_decls.h"
#include "engine/collision/terrain_query_ground.h"
#include "game/player/player_actor.h"
#include "game/camera/camera.h"
#include "nitro/fx/fx_types.h"
#include "engine/math/approach.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/fx/fx_trigonometry.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "audio/sound_ids.h"
#include "coop.h"

#define OBJ_POWER_UP_ITEM_BEGIN_OPENING_WOBBLE_TIMER_FRAMES 27
#define OBJ_POWER_UP_ITEM_CHECK_PICKUP_LIFE_TIMER_FRAMES 100
#define OBJ_POWER_UP_ITEM_INIT_RESOURCES_LIFE_TIMER_FRAMES 180

#define OBJ_POWER_UP_ITEM_SHADOW_ALPHA 15

#define MFLAG_YOSHI_MOUTH_A 0x20000
#define MFLAG_YOSHI_MOUTH_B 0x40000

typedef void (daObjPowerUpItem_c::*flower_pmf)();
struct FlowerEntry {
    flower_pmf pmf[2];
    const char* name;
};
extern FlowerEntry s_power_up_item_states[3];

enum {
    FLOWER_STATE_LAUNCHED = 0,
    FLOWER_STATE_OPENING = 1,
    FLOWER_STATE_RESTING = 2
};

#define FLOWER_PARAM_PERSISTENT 0xffff

#define FLOWER_SCALE 0xfa0
#define FLOWER_WOBBLE_AMPLITUDE 0x332
#define FLOWER_WOBBLE_CENTER 0xffa
#define FLOWER_WOBBLE_ANGLE_STEP 0x2000
#define FLOWER_SETTLE_STEP 0x199
#define FLOWER_SPIN_BASE 0x250
#define FLOWER_LAUNCH_DROP_LIMIT FX32_CONST(100)
#define FLOWER_GRAVITY -0x668
#define FLOWER_BLINK_FRAMES 45
enum {
    ACTOR_PLAYER = 0xbf,
    ACTOR_MONKEY_THIEF = 0x10b,
    ACTOR_MONKEY_STAR = 0x10c
};

enum {
    CHARACTER_MARIO = 0,
    CHARACTER_LUIGI = 1,
    CHARACTER_WARIO = 2,
    CHARACTER_YOSHI = 3
};

extern "C" {
extern dCamera_c* g_camera;
extern ModelFileRef g_p_flower_close_model_file;
extern ModelFileRef g_p_flower_open_model_file;
}
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3* v);

daObjPowerUpItem_c::~daObjPowerUpItem_c()
{ }

#if COOP_NOLS
extern "C" daPly_c* coop_world_player(int aid);
#pragma thumb on
/* a mirror room's flower with no Luigi among this level's players (ours, the session's: coop_world_player):
   not drawn, not touched, its sparkles and shadow off. A Luigi is a player whose create_param is, as
   check_pickup's test and retail's init (closest_player()->create_param): its form, the cap it wears (ours
   while it wears another's: a flower shown to it is one it takes, G7a 27/12) */
extern "C" int coop_flower_hidden(daObjPowerUpItem_c* f)
{
    int a;
    daPly_c* p;
    if (f->create_param != FLOWER_PARAM_PERSISTENT)
        return 0;
    for (a = 0; a < 4; a++)
        if ((p = coop_world_player(a)) != 0 && p->create_param == CHARACTER_LUIGI)
            return 0;
    return 1;
}
#pragma thumb off
#endif

static inline int is_being_eaten(dActor_c* actor)
{
    return (actor->m_flags & MFLAG_YOSHI_MOUTH_A) != 0;
}

static inline int is_in_yoshi_mouth(dActor_c* actor)
{
    return (actor->m_flags & MFLAG_YOSHI_MOUTH_B) != 0;
}

void daObjPowerUpItem_c::state_resting()
{
    VecFx32 pos;

    if (create_param != FLOWER_PARAM_PERSISTENT && dec_if_above0_byte(&m_life_timer) == 0
        && !is_in_yoshi_mouth(this) && !is_being_eaten(this))
        mark_for_destruction();

    {
        int z = m_pos.z;
        int x = m_pos.x;
        int y = m_pos.y + FX32_CONST(130);
        pos.x = x;
        pos.y = y;
        pos.z = z;
        m_effect_handle = ParticleFx::EffectSystem::New(
                m_effect_handle,
                PTCL_POWER_FLOWER_RESTING,
                ((int*)&pos)[0],
                ((int*)&pos)[1],
                ((int*)&pos)[2],
                0,
                0
        );
    }
}

void daObjPowerUpItem_c::begin_resting()
{
    m_effect_handle = 0;
}

void daObjPowerUpItem_c::state_opening()
{
    if (dec_if_above0_byte(&m_wobble_timer)) {
        int a = m_wobble_timer << 12;
        int fdiv_result = FX_Div(a, FX32_CONST(28));
        unsigned short hw = m_wobble_angle;
        signed short odd = FX_CosIdx(hw >> 4);
        int t1 = FX_MUL(odd, fdiv_result);
        int u1 = FX_MUL(t1, FLOWER_WOBBLE_AMPLITUDE);
        int v1 = u1 + FLOWER_WOBBLE_CENTER;
        int w1 = FX_MUL(v1, FLOWER_SCALE);
        m_scale.y = w1;
        signed short even = FX_SinIdx(hw >> 4);
        int t2 = FX_MUL(even, fdiv_result);
        int u2 = FX_MUL(t2, FLOWER_WOBBLE_AMPLITUDE);
        int v2 = u2 + FLOWER_WOBBLE_CENTER;
        int w2 = FX_MUL(v2, FLOWER_SCALE);
        m_scale.x = w2;
        short* p = (short*)(((int)this + 0x3c8));
        *p = *p + FLOWER_WOBBLE_ANGLE_STEP;
    } else {
        int ret = approach_linear(m_scale.y, FLOWER_SCALE, FLOWER_SETTLE_STEP);
        if (ret) {
            set_state(FLOWER_STATE_RESTING);
        }
    }
}

void daObjPowerUpItem_c::begin_opening()
{
    FxVec3 pos;
    int x = m_pos.x;
    int y = m_pos.y + FX32_CONST(130);
    int z = m_pos.z;
    pos.x = x;
    pos.y = y;
    pos.z = z;
    ParticleFx::EffectSystem::new_simple(PTCL_POWER_FLOWER_OPEN, pos.x, pos.y, pos.z);
    play_bank3_sound_at_position(NCS_SE_FLOWER_BLOOM, &m_cam_space_pos);
    m_effect_handle = 0;
    m_angle.y = g_camera->m_angle_y;
    m_wobble_timer = OBJ_POWER_UP_ITEM_BEGIN_OPENING_WOBBLE_TIMER_FRAMES;
}

void daObjPowerUpItem_c::state_launched()
{
    FxVec3 pos;
    int a;
    int mag;
    int y;
    s16 delta;
    s16 X;
    int gy;
    int diff;

    m_effect_handle = ParticleFx::EffectSystem::New(
            m_effect_handle, PTCL_POWER_FLOWER_LAUNCHED, m_pos.x, m_pos.y, m_pos.z, 0, 0
    );

    a = m_speed.y;
    mag = (a < 0) ? -a : a;
    y = FX_MUL(mag, FX32_CONST(288));
    X = (s16)(y / 0x1000);
    delta = FLOWER_SPIN_BASE;
    if (X > 0)
        delta += X;
    if (a > 0)
        m_angle.y += delta;
    else
        m_angle.y -= delta;

    m_with_mesh_clsn.set_radius(FX32_CONST(60));
    m_with_mesh_clsn.set_height(FX32_CONST(60));
    update_pos(&md_cc_ac_c);
    d_bg_ch_actr_update_continuous_veneer(&m_with_mesh_clsn);

    if (m_with_mesh_clsn.touches_water()) {
        pos.x = m_pos.x;
        pos.y = m_pos.y;
        pos.z = m_pos.z;
        dBgCh_Gnd rg;
        rg.set_obj_and_pos(pos, 0);
        if (rg.detect_clsn()) {
            gy = rg.clsn_y;
            pos.y = gy;
            diff = m_pos.y - gy;
            if (diff < 0)
                diff = -diff;
            if (diff > FLOWER_LAUNCH_DROP_LIMIT) {
                small_poof_dust();
                mark_for_destruction();
                return;
            }
            m_with_mesh_clsn.stop_detecting_water();
        } else {
            small_poof_dust();
            mark_for_destruction();
            return;
        }
        return;
    }

    if (!m_with_mesh_clsn.is_on_ground())
        return;
    spawn_ground_puff_here(1);
    set_state(FLOWER_STATE_OPENING);
}

void daObjPowerUpItem_c::begin_launched()
{
    play_bank3_sound_at_position(NCS_SE_FLOWER_LAND, &m_cam_space_pos);
    m_effect_handle = 0;
    m_vert_accel = FLOWER_GRAVITY;
    m_terminal_velocity = -FX32_CONST(15);
    m_speed.y = FX32_CONST(13);
}

void daObjPowerUpItem_c::set_state(int i)
{
    m_state = i;
    int j = m_state;
    (this->*s_power_up_item_states[j].pmf[0])();
}

void daObjPowerUpItem_c::update_state()
{
    int j = m_state;
    (this->*s_power_up_item_states[j].pmf[1])();
}

static inline int is_actor_id(dActor_c* actor, int id)
{
    return actor->actor_id_value == id;
}

static inline int is_holding_object(daPly_c* player)
{
    return player->m_held_obj != 0;
}

static inline int is_player_actor(dActor_c* actor)
{
    return actor->actor_id_value == ACTOR_PLAYER;
}

#if COOP_NOLS
#pragma thumb on
#endif
void daObjPowerUpItem_c::check_pickup()
{
    daPly_c* player;
    u32 id = md_cc_ac_c.other_owner;
    if (id == 0)
        return;

    player = (daPly_c*)dActor_c::find_with_id(id);
    if (player == 0)
        return;

    if (!is_player_actor(player))
        return;
#if COOP_NOLS
    if (create_param == FLOWER_PARAM_PERSISTENT && player->create_param != CHARACTER_LUIGI)
        return; /* (the mirror room's: Luigi's alone) */
#endif

    if (player->is_collecting_cap() != 0)
        return;

    if (is_holding_object(player)) {
        if (is_actor_id(player->m_held_obj, ACTOR_MONKEY_THIEF))
            return;
    }

    if (is_being_eaten(this)) {
        m_life_timer = OBJ_POWER_UP_ITEM_CHECK_PICKUP_LIFE_TIMER_FRAMES;
        return;
    }

    switch (player->create_param) {
        case CHARACTER_MARIO:
            if (create_param == 1) {
                player->init_wing_feathers(1);
            } else {
                player->init_balloon_mario();
            }
            mark_for_destruction();
            return;
        case CHARACTER_WARIO:
            player->init_metal_wario();
            mark_for_destruction();
            return;
        case CHARACTER_LUIGI:
            player->init_vanish_luigi();
            mark_for_destruction();
            return;
        case CHARACTER_YOSHI:
            if (player->m_obj_in_mouth != 0) {
                dActor_c* in_mouth = player->m_obj_in_mouth;
                if (in_mouth->actor_id_value == ACTOR_MONKEY_STAR)
                    return;
            }
            player->init_fire_yoshi();
            mark_for_destruction();
            return;
    }
}
#if COOP_NOLS
#pragma thumb off
#endif

void daObjPowerUpItem_c::drop_shadow()
{
    int r3;
    if (is_in_yoshi_mouth(this))
        return;
    m_shadow_mat = m_open_model.mat4x3;
    m_shadow_mat.t.y = m_ground_y >> 3;
    r3 = FX32_CONST(120);
    if (m_state == FLOWER_STATE_LAUNCHED) {
        int d = m_pos.y - m_ground_y;
        if (d <= FX32_CONST(1))
            d = FX32_CONST(1);
        r3 = FX32_CONST(100) - FX_MUL(d, FX32_CONST(0.09375));
        if (r3 < FX32_CONST(60))
            r3 = FX32_CONST(60);
    }
    drop_shadow_rad_height(m_shadow_model, m_shadow_mat, r3, FX32_CONST(60), OBJ_POWER_UP_ITEM_SHADOW_ALPHA);
}

void daObjPowerUpItem_c::update_matrices()
{
    matrix4_x3_from_rotation_y(&m_open_model.mat4x3, m_angle.y);
    m_open_model.mat4x3.t.x = m_pos.x >> 3;
    m_open_model.mat4x3.t.y = m_pos.y >> 3;
    m_open_model.mat4x3.t.z = m_pos.z >> 3;
    m_close_model.mat4x3 = m_open_model.mat4x3;
}

s32 daObjPowerUpItem_c::cleanup_resources()
{
    g_p_flower_close_model_file.release();
    g_p_flower_open_model_file.release();
    return 1;
}

int daObjPowerUpItem_c::render()
{
    if (is_in_yoshi_mouth(this))
        return 1;
#if COOP_NOLS
    if (coop_flower_hidden(this))
        return 1;
#endif
    unsigned char st = m_life_timer;
    if (st < FLOWER_BLINK_FRAMES && (st & 1))
        return 1;
    switch (m_state) {
        case FLOWER_STATE_LAUNCHED:
            m_close_model.render(&m_scale);
            break;
        case FLOWER_STATE_OPENING:
            m_open_model.render(&m_scale);
            break;
        case FLOWER_STATE_RESTING:
            m_open_model.render(&m_scale);
            break;
    }
    return 1;
}

int daObjPowerUpItem_c::behavior()
{
    if (is_in_yoshi_mouth(this))
        return 1;
#if COOP_NOLS
    if (coop_flower_hidden(this))
        return 1; /* (its collider not refreshed: no touch) */
#endif
    m_scale.x = FLOWER_SCALE;
    m_scale.y = FLOWER_SCALE;
    m_scale.z = FLOWER_SCALE;
    update_state();
    check_pickup();
    update_matrices();
    drop_shadow();
    md_cc_ac_c.clear();
    md_cc_ac_c.refresh_frame();
    if (SaveImage::has_player_lost_cap()) {
        small_poof_dust();
        mark_for_destruction();
    }
    return 1;
}

int daObjPowerUpItem_c::init_resources()
{
    struct FxVec3 pos;

    dExtSimpleModel_c::load_file(g_p_flower_close_model_file);
    dExtSimpleModel_c::load_file(g_p_flower_open_model_file);
    if (m_open_model.set_file((BMDFile*)g_p_flower_open_model_file.file_ptr, 1, -1) == 0)
        return 0;
    if (m_close_model.set_file((BMDFile*)g_p_flower_close_model_file.file_ptr, 1, -1) == 0)
        return 0;
    if (m_shadow_model.init_cylinder() == 0)
        return 0;

    m_vert_accel = FLOWER_GRAVITY;
    m_terminal_velocity = -FX32_CONST(15);
    update_matrices();

    m_scale.x = FLOWER_SCALE;
    m_scale.y = FLOWER_SCALE;
    m_scale.z = FLOWER_SCALE;

    md_cc_ac_c.init(
            this, FX32_CONST(50), FX32_CONST(100), DCC_CHAR_MOVEMENT | DCC_PLAYER_INTERACT, DCC_YOSHI_TONGUE
    );
    m_with_mesh_clsn.init(this, FX32_CONST(60), FX32_CONST(60), 0, 0);
    m_with_mesh_clsn.start_detecting_water();

    pos.x = m_pos.x;
    pos.y = m_pos.y;
    pos.z = m_pos.z;
    pos.y += FX32_CONST(20);
    dBgCh_Gnd ground;
    ground.set_obj_and_pos(pos, 0);
    m_ground_y = pos.y;
    if (ground.detect_clsn())
        m_ground_y = ground.clsn_y;
    m_life_timer = OBJ_POWER_UP_ITEM_INIT_RESOURCES_LIFE_TIMER_FRAMES;

    if (create_param == FLOWER_PARAM_PERSISTENT) {
#if COOP_NOLS /* (made on every console: coop_flower_hidden, check_pickup) */
        if (SaveImage::has_player_lost_cap() == 0) {
#else
        if (closest_player()->create_param == CHARACTER_LUIGI && SaveImage::has_player_lost_cap() == 0) {
#endif
            set_state(FLOWER_STATE_RESTING);
        } else {
            return 0;
        }
    } else {
        set_state(FLOWER_STATE_LAUNCHED);
    }
    m_angle.y -= DEG(90);
    return 1;
}

s32 daObjPowerUpItem_c::on_yoshi_try_eat()
{
#if COOP_NOLS
    if (create_param == FLOWER_PARAM_PERSISTENT)
        return YOSHI_EAT_NONE; /* (the mirror room's: Luigi's alone) */
#endif
    return YOSHI_EAT_FIRE;
}

daObjPowerUpItem_c* da_obj_power_up_item_c_class_init()
{
    return new daObjPowerUpItem_c();
}

extern "C" SpawnInfo<daObjPowerUpItem_c> g_profile_power_up_item = {
    da_obj_power_up_item_c_class_init, 0x0132, 0x0125, 2, 0x00060000, 0x00200000, 0x01000000, 0x01000000,
};

static char s_close_name[8] = "CLOSE";
static char s_open_name[8] = "OPEN";
static char s_open_wait_name[12] = "OPEN_WAIT";

FlowerEntry s_power_up_item_states[3] = {
    { &daObjPowerUpItem_c::begin_launched, &daObjPowerUpItem_c::state_launched, s_close_name },
    { &daObjPowerUpItem_c::begin_opening, &daObjPowerUpItem_c::state_opening, s_open_name },
    { &daObjPowerUpItem_c::begin_resting, &daObjPowerUpItem_c::state_resting, s_open_wait_name },
};
