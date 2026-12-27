//cpp
/* da1up_c -- the 1-up mushroom (and the Mega mushroom, ACTOR_SCALEUP_KINOKO).
 * sm64ds-coop, no lockstep: a 1-up's take (collect_on_touch; its end, mods/coin.cpp's
 * coop_take_in): the life to its one taker, the mushroom gone for all
 * (mods/extra/coop_world/w_take.inc).
 */
#pragma defer_codegen off

#include "base_types.h"
#include "game/game_mode.h"
#include "msl/msl_core.h"
#include "game/game_common.h"
#include "game/actors/item/extra_life_mushroom.h"
#include "engine/collision/terrain_query_actor.h"
#include "engine/collision/terrain_query_ground.h"
#include "game/player/player_actor.h"
#include "audio/sound_player.h"
#include "engine/file/shared_file_ref.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "engine/math/approach.h"
#include "engine/particle/particle_engine.h"
#include "nitro/fx/fx_coprocessor.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "game/stage/area_ids.h"
#include "coop.h"
#if COOP_NOLS
#include "coop_world.h"
extern daPly_c *g_players[];
extern "C" int coop_world_take(dActor_c *a);
#endif

#define STATE_START 0
#define STATE_MOVE 1
#define STATE_STOPPED 2
#define STATE_POP_OUT 3

#define MFLAG_YOSHI_MOUTH_B 0x40000

#define ONEUP_PARAM_MASK 0xf
#define ONEUP_UNLOCK_SHIFT 4
#define ONEUP_POS_SHIFT 3
#define ONEUP_SLIDE_FACTOR 0xa
#define ONEUP_BOUNCE_DIV 10
#define ONEUP_FLIGHT_SPEED 0x1e
#define ONEUP_BLINK_FRAMES 0x28
#define ONEUP_LOGO_PARAM 8
#define ONEUP_SPAWNER_PARAM 0x25
#define ONEUP_LAUNCH_HOP_FRAMES 5
#define ONEUP_SHADOW_SHRINK 0x180
#define ONEUP_SHADOW_ALPHA 0xf
#define ONEUP_HEAL_AMOUNT 0x100
#define ONEUP_SHOW_RANGE 3000
#define ONEUP_WAKE_RANGE 1000
#define ONEUP_STOP_RANGE 5000
#define ONEUP_TIMER_WRAP 0xffff
#define ONEUP_TRAIL_START_FRAME 17
#define ONEUP_LAUNCH_FRAMES 37
#define ONEUP_EXPIRY_DELAY 0x1e
#define ONEUP_MOVE_FRAMES 300

enum {
    ACTOR_ONEUPKINOKO = 276,
    ACTOR_SCALEUP_KINOKO = 277,
    ACTOR_OBJ_1UPLOGO = 331
};

enum {
    SND3_COIN = 0x11,
    SND3_COIN_UNDERWATER = 0x12,
    SND3_LAUNCH = 0x68,
    SND3_UNK_69 = 0x69,
    SND3_GIVE_LIFE = 0x6e
};

enum {
    CC_FLAGS_DISABLED = 0x1,
    CC_VULN_YOSHI_TONGUE = 0x8000,
    CC_HIT_PLAYER = 0x400000,
    ACTOR_FLAG_CLIP_TEST = 0x1,
    ACTOR_FLAG_OFF_SCREEN = 0x8
};

enum {
    PTCL_SCALEUP_KINOKO_TRAIL = 0x108,
    PTCL_TYPE_11_12_CLEANUP = 0xd2
};

void give_coins(int, int);

da1up_c::~da1up_c()
{ }

extern unsigned char g_game_mode;

static inline int IsVsMode(void)
{
    return g_game_mode == GAME_MODE_VS;
}

static inline int is_actor_id(dActor_c* actor, int id)
{
    return actor->actor_id_value == id;
}

static inline int is_off_screen(dActor_c* actor)
{
    return (actor->m_flags & ACTOR_FLAG_OFF_SCREEN) != 0;
}

void da1up_c::update_trail_effect()
{
    unsigned int effect_id = 0;
    if (is_actor_id(this, ACTOR_SCALEUP_KINOKO))
        effect_id = PTCL_SCALEUP_KINOKO_TRAIL;

    if (is_off_screen(this)) {
        if (!IsVsMode())
            return;
    }

    FxVec3 pos = m_pos;
    pos.y += FX32_CONST(30);
    mParticleID = ParticleFx::EffectSystem::New(mParticleID, effect_id, pos.x, pos.y, pos.z, 0, 0);
}

void da1up_c::open_to_yoshi_tongue()
{
    md_cc_ac_c.vuln_flags |= CC_VULN_YOSHI_TONGUE;
}

void da1up_c::update_physics()
{
    update_pos_with_horz_speed_and_ang();
    if (m_with_mesh_clsn.is_on_ground()) {
        m_speed.x += m_floor_normal.x * ONEUP_SLIDE_FACTOR;
        m_speed.z += m_floor_normal.z * ONEUP_SLIDE_FACTOR;
        if (m_with_mesh_clsn.just_hit_ground()) {
            m_speed.y = -(m_speed.y << 2) / ONEUP_BOUNCE_DIV;
        } else {
            m_speed.y = 0;
        }
        if (vec3_horz_len(&m_speed) > m_horz_speed) {
            m_horz_speed = vec3_horz_len(&m_speed);
            if (m_horz_speed >= FX32_CONST(15))
                m_horz_speed = FX32_CONST(15);
        }
    }
    update_pos_with_only_speed(&md_cc_ac_c);
    update_wm_clsn(m_with_mesh_clsn, 0);
    if (!m_with_mesh_clsn.is_on_wall())
        return;
    m_prev_angle.y = reflect_angle(m_wall_normal.x, m_wall_normal.z, m_prev_angle.y);
}

void da1up_c::steer_toward_player()
{
    daPly_c* p = closest_player();
    if (p != 0) {
        FxVec3 diff;
        FxVec3 ppos;
        const FxVec3* s = &p->m_pos;
        ppos.x = s->x;
        ppos.y = s->y;
        ppos.z = s->z;
        diff.x = ppos.x - m_pos.x;
        if (p->is_hanging_from_ledge() != 0)
            diff.y = ppos.y - m_pos.y - FX32_CONST(80);
        else
            diff.y = ppos.y - m_pos.y + FX32_CONST(120);
        diff.z = ppos.z - m_pos.z;
        int len = vec3_horz_len(&diff);
        short pitch = CoreLib::atan2(len, diff.y);
        short yaw = vec3_horz_angle(&m_pos, &ppos);
        approach_linear(m_prev_angle.y, yaw, DEG(22.5));
        approach_linear(m_prev_angle.x, pitch, DEG(22.5));
        m_speed.y = FX_CosIdx((u16)m_prev_angle.x >> 4) * ONEUP_FLIGHT_SPEED;
        m_horz_speed = FX_SinIdx((u16)m_prev_angle.x >> 4) * ONEUP_FLIGHT_SPEED;
    }
    collect_on_touch();
}

daPly_c* da1up_c::get_touching_player()
{
    daPly_c* r = 0;
    unsigned int id = md_cc_ac_c.other_owner;
    if (id && (r = (daPly_c*)dActor_c::find_with_id(id)) && (md_cc_ac_c.hit_flags & CC_HIT_PLAYER))
        return r;
    return 0;
}

void da1up_c::update_shown(int range)
{
    m_shown = is_player_in_range(range);
    if (m_shown == 0)
        return;
    open_to_yoshi_tongue();
}

int da1up_c::update_expiry_countdown(int n)
{
    int v = m_state_frames;
    if (v < n)
        return 0;
    if (v < n + ONEUP_BLINK_FRAMES) {
        m_blink_on = (v & 1) != 0;
    } else {
        kill_and_track_in_death_table();
        return 1;
    }
    return 0;
}

extern "C" {
void give_lives(int count);
}

void da1up_c::on_turn_into_egg(daPly_c& player)
{
    if (m_mushroom_type == MUSHROOM_SPIN_TRIGGER_FOR_5) {
        return unlock_target_and_remove(MUSHROOM_HIDDEN_FLEE, &player);
    }
    if (m_mushroom_type == MUSHROOM_SPIN_TRIGGER_FOR_7) {
        return unlock_target_and_remove(MUSHROOM_HIDDEN_CHASE, &player);
    }
    unsigned is_match = (actor_id_value == ACTOR_ONEUPKINOKO);
    if (is_match) {
        FxVec3 vec;
        Audio::play_bank3(SND3_GIVE_LIFE, m_cam_space_pos);
        give_lives(1);
        vec.x = m_pos.x;
        vec.y = m_pos.y;
        vec.z = m_pos.z;
        vec.y += FX32_CONST(180);
        spawn(ACTOR_OBJ_1UPLOGO, ONEUP_LOGO_PARAM, vec, 0, m_area_id, -1);
        kill_and_track_in_death_table();
    } else {
        player.init_mega();
        kill_and_track_in_death_table();
    }
}

s32 da1up_c::on_yoshi_try_eat()
{
    return YOSHI_EAT_SWALLOW;
}

void da1up_c::collect_on_touch()
{
    daPly_c* r = get_touching_player();
    if (r == 0)
        return;
#if COOP_NOLS
    /* sm64ds-coop, no lockstep: a 1-up is our player's touch only, and its take first
     * (w_take.inc's coop_world_take: with another player near, the first one there has
     * it; its verdict for us takes it through on_turn_into_egg). A puppet's touch (its
     * player's HIT played here) gives our console no life: that player's take ends our
     * copy, or one not shared (born in play: coop_world_wid none) here at once. The
     * payout is on_turn_into_egg's, the same as the one below (a Mega mushroom's too:
     * as retail, for any player). */
    if (actor_id_value == ACTOR_ONEUPKINOKO) {
        if (r != g_players[0]) {
            if (coop_world_wid(this) == COOP_WID_NONE)
                kill_and_track_in_death_table();
            return;
        }
        if (!coop_world_take(this) || should_be_killed)
            return;
    }
    da1up_c::on_turn_into_egg(*r);
#else

    unsigned short h = actor_id_value;
    unsigned is_mega_mushroom = (h == ACTOR_SCALEUP_KINOKO);
    if (is_mega_mushroom) {
        r->init_mega();
    } else {
        unsigned is_one_up = (h == ACTOR_ONEUPKINOKO);
        if (is_one_up) {
            struct FxVec3 vec;
            Audio::play_bank3(SND3_GIVE_LIFE, m_cam_space_pos);
            give_lives(1);
            vec.x = m_pos.x;
            vec.y = m_pos.y;
            vec.z = m_pos.z;
            vec.y += FX32_CONST(180);
            dActor_c::spawn(ACTOR_OBJ_1UPLOGO, ONEUP_LOGO_PARAM, vec, 0, m_area_id, -1);
        }
    }
    kill_and_track_in_death_table();
#endif
}

void da1up_c::update_launch_arc()
{
    if (m_state_timer < ONEUP_LAUNCH_HOP_FRAMES) {
        m_speed.y = FX32_CONST(40);
        return;
    }

    m_prev_angle.x -= DEG(22.5);

    m_speed.y = FX_CosIdx((u16)m_prev_angle.x >> 4) * ONEUP_FLIGHT_SPEED + FX32_CONST(2);
    m_horz_speed = FX_SinIdx((u16)m_prev_angle.x >> 4) * -ONEUP_FLIGHT_SPEED;
}

void da1up_c::update_model_and_shadow()
{
    int depth;
    int radius;
    struct FxVec3 v2;
    struct FxVec3 v1;

    if ((unsigned)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
        matrix4_x3_from_rotation_y(&m_model.mat4x3, m_angle.y);
        m_model.mat4x3.t.x = m_pos.x >> 3;
        m_model.mat4x3.t.y = m_pos.y >> 3;
        m_model.mat4x3.t.z = m_pos.z >> 3;
    } else {
        vec3_asr(&v1, &m_pos, ONEUP_POS_SHIFT);
        matrix4_x3_from_translation(&m_model.mat4x3, v1.x, v1.y, v1.z);
    }

    if (m_shown == 0)
        return;

    if ((unsigned)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
        radius = FX32_CONST(80);
        depth = FX32_CONST(80);
    } else if (!m_with_mesh_clsn.is_on_ground()) {
        int y = m_pos.y;
        int z = m_pos.z;
        int adjusted_y;
        int x = m_pos.x;
        adjusted_y = y + FX32_CONST(40);
        v2.x = x;
        v2.y = adjusted_y;
        v2.z = z;
        dBgCh_Gnd rg;
        rg.set_obj_and_pos(v2, 0);
        depth = v2.y;
        if (rg.detect_clsn()) {
            depth = rg.clsn_y;
        }
        depth = m_pos.y - depth;
        if (depth <= FX32_ONE)
            depth = FX32_ONE;
        radius = (md_cc_ac_c.radius - FX32_CONST(10)) * 2 - FX_MUL(depth, ONEUP_SHADOW_SHRINK);
        if (radius < FX32_CONST(10))
            radius = FX32_CONST(10);
        depth += FX32_CONST(60);
    } else {
        depth = FX32_CONST(60);
        radius = (md_cc_ac_c.radius - FX32_CONST(10)) * 2;
    }

    drop_shadow_rad_height(m_shadow_model, m_model.mat4x3, radius, depth, ONEUP_SHADOW_ALPHA);
}

void da1up_c::unlock_target_and_remove(int target, daPly_c* player)
{
    daPly_c* p = player;
    dActor_c* found = 0;
    for (;;) {
        found = dActor_c::find_with_actor_id(actor_id_value, found);
        if (found == 0)
            break;
        if (target == ((da1up_c*)found)->m_mushroom_type) {
            ((da1up_c*)found)->m_unlock_count--;
            break;
        }
    }
    if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
        give_coins(p->m_player_no, 1);
        p->heal(ONEUP_HEAL_AMOUNT);
        if (p->m_is_underwater)
            Audio::play_bank3(SND3_COIN_UNDERWATER, m_cam_space_pos);
        else
            Audio::play_bank3(SND3_COIN, m_cam_space_pos);
    }
    kill_and_track_in_death_table();
}

void da1up_c::update_fall_then_wait()
{
    update_physics();
    switch (m_state) {
        case STATE_START:
            Audio::play_bank3(SND3_UNK_69, m_cam_space_pos);
            m_state += 1;
            break;
        case STATE_MOVE:
            if (m_with_mesh_clsn.is_on_ground() != 0) {
                md_cc_ac_c.flags &= ~CC_FLAGS_DISABLED;
                m_state += 1;
            }
            break;
        case STATE_STOPPED:
            collect_on_touch();
            break;
    }
    update_shown(ONEUP_SHOW_RANGE);
    update_trail_effect();
}

void da1up_c::update_rise_then_pop_out()
{
    m_shown = 1;
    if (m_pos.y >= m_spawn_pos.y + FX32_CONST(100))
        return;
    m_pos.y += FX32_CONST(5);
    if (m_pos.y < m_spawn_pos.y + FX32_CONST(100))
        return;
    m_pos.y = m_spawn_pos.y + FX32_CONST(100);
    m_mushroom_type = MUSHROOM_POP_OUT_DRIFT;
    m_state = STATE_START;
    m_state_timer = ONEUP_TIMER_WRAP;
    m_state_frames = ONEUP_TIMER_WRAP;
}

void da1up_c::update_spawner()
{
    struct FxVec3 vec;

    vec.x = m_spawn_pos.x;
    vec.y = m_spawn_pos.y;
    vec.z = m_spawn_pos.z;
    vec.y = m_spawn_pos.y + FX32_CONST(50);
    dActor_c::spawn(actor_id_value, ONEUP_SPAWNER_PARAM, vec, 0, m_area_id, -1);

    vec.y = m_spawn_pos.y;
    vec.x = m_spawn_pos.x - FX32_CONST(500);
    dActor_c::spawn(actor_id_value, MUSHROOM_SPIN_TRIGGER_FOR_5, vec, 0, m_area_id, -1);

    vec.x = m_spawn_pos.x + FX32_CONST(500);
    dActor_c::spawn(actor_id_value, MUSHROOM_SPIN_TRIGGER_FOR_5, vec, 0, m_area_id, -1);

    kill_and_track_in_death_table();
}

void da1up_c::update_spin_trigger_for7()
{
    m_angle.y += DEG(16.875);
    update_trigger_for7();
}

void da1up_c::update_trigger_for7()
{
    daPly_c* r = get_touching_player();
    if (!r)
        return;
    unlock_target_and_remove(MUSHROOM_HIDDEN_CHASE, r);
}

void da1up_c::update_hidden_chase()
{
    switch (m_state) {
        case STATE_START:
            m_shown = 0;
            if (m_unlock_count != 0)
                return;

            m_speed.y = FX32_CONST(40);
            m_state = STATE_POP_OUT;
            m_shown = 1;
            open_to_yoshi_tongue();
            Audio::play_bank3(SND3_LAUNCH, m_cam_space_pos);
            m_flags &= ~ACTOR_FLAG_CLIP_TEST;
            return;

        case STATE_MOVE:
            steer_toward_player();
            update_physics();
            return;

        case STATE_POP_OUT:
            update_physics();
            if (m_state_timer > ONEUP_TRAIL_START_FRAME)
                update_trail_effect();
            update_launch_arc();
            if (m_state_timer != ONEUP_LAUNCH_FRAMES)
                return;

            md_cc_ac_c.flags &= ~CC_FLAGS_DISABLED;
            m_state = STATE_MOVE;
            m_vert_accel = 0;
            m_horz_speed = FX32_CONST(10);
            return;
    }
}

void da1up_c::update_spin_trigger_for5()
{
    m_angle.y += DEG(16.875);
    update_trigger_for5();
}

void da1up_c::update_trigger_for5()
{
    daPly_c* r = get_touching_player();
    if (!r)
        return;
    unlock_target_and_remove(MUSHROOM_HIDDEN_FLEE, r);
}

void da1up_c::update_hidden_flee()
{
    switch (m_state) {
        case STATE_START:
            m_shown = 0;
            if (m_unlock_count != 0)
                return;
            m_speed.y = FX32_CONST(40);
            m_state = STATE_POP_OUT;
            m_shown = 1;
            open_to_yoshi_tongue();
            Audio::play_bank3(SND3_LAUNCH, m_cam_space_pos);
            m_flags &= ~ACTOR_FLAG_CLIP_TEST;
            return;
        case STATE_MOVE:
            update_physics();
            walk_away_from_player();
            update_trail_effect();
            return;
        case STATE_STOPPED:
            update_physics();
            collect_on_touch();
            update_expiry_countdown(ONEUP_EXPIRY_DELAY);
            return;
        case STATE_POP_OUT:
            update_physics();
            if (m_state_timer > ONEUP_TRAIL_START_FRAME) {
                update_trail_effect();
            }
            update_launch_arc();
            if (m_state_timer != ONEUP_LAUNCH_FRAMES)
                return;
            md_cc_ac_c.flags &= ~CC_FLAGS_DISABLED;
            m_state = STATE_MOVE;
            m_horz_speed = FX32_CONST(8);
            return;
    }
}

void da1up_c::update_wait_then_face_away()
{
    switch (m_state) {
        case STATE_START:
            if (is_player_in_range(ONEUP_WAKE_RANGE)) {
                m_speed.y = FX32_CONST(40);
                m_state = STATE_MOVE;
            }
            break;
        case STATE_MOVE:
            update_physics();
            walk_away_from_player();
            update_trail_effect();
            break;
        case STATE_STOPPED:
            update_physics();
            collect_on_touch();
            update_expiry_countdown(ONEUP_EXPIRY_DELAY);
            break;
    }
    update_shown(ONEUP_SHOW_RANGE);
}

void da1up_c::update_stationary()
{
    collect_on_touch();
    update_shown(ONEUP_SHOW_RANGE);
}

void da1up_c::accelerate_on_ground()
{
    if (m_with_mesh_clsn.is_on_ground() != 0) {
        m_horz_speed += FX32_CONST(25);
        m_speed.y = 0;
    } else {
        int t = FX_MUL(m_horz_speed, FX32_CONST(0.98));
        m_horz_speed = FX_Div(t, FX32_ONE);
    }
    if (m_horz_speed > FX32_CONST(40)) {
        m_horz_speed = FX32_CONST(40);
    }
    if (is_player_in_range(ONEUP_STOP_RANGE) == 0) {
        m_state = STATE_STOPPED;
    }
}

void da1up_c::update_wait_then_accelerate()
{
    if (m_state != STATE_START) {
        FxVec3 speed;
        speed.x = m_speed.x;
        speed.y = m_speed.y;
        speed.z = m_speed.z;
        update_physics();
        m_speed.x = speed.x;
        m_speed.z = speed.z;
    }

    switch (m_state) {
        case STATE_START:
            update_shown(ONEUP_SHOW_RANGE);
            if (is_player_in_range(ONEUP_WAKE_RANGE)) {
                m_vert_accel = -FX32_CONST(4);
                m_state = STATE_MOVE;
            }
            break;
        case STATE_MOVE:
            accelerate_on_ground();
            break;
        case STATE_STOPPED:
            update_expiry_countdown(ONEUP_EXPIRY_DELAY);
            break;
    }

    collect_on_touch();
    update_trail_effect();
}

void da1up_c::walk_away_from_player()
{
    daPly_c* p = closest_player();
    if (p) {
        m_prev_angle.y = vec3_horz_angle(&m_pos, &p->m_pos) + DEG(180);
    }
    collect_on_touch();
    if (m_with_mesh_clsn.is_on_wall())
        m_state = STATE_STOPPED;
    if (is_player_in_range(ONEUP_SHOW_RANGE) == 0)
        m_state = STATE_STOPPED;
}

void da1up_c::update_pop_out_flee()
{
    update_physics();
    switch (m_state) {
        case STATE_START:
            if (m_state_timer == 0) {
                Audio::play_bank3(SND3_LAUNCH, m_cam_space_pos);
            }
            update_launch_arc();
            if (m_state_timer == ONEUP_LAUNCH_FRAMES) {
                md_cc_ac_c.flags &= ~CC_FLAGS_DISABLED;
                m_state = STATE_MOVE;
                m_horz_speed = FX32_CONST(8);
            }
            break;
        case STATE_MOVE:
            walk_away_from_player();
            break;
        case STATE_STOPPED:
            update_expiry_countdown(ONEUP_EXPIRY_DELAY);
            collect_on_touch();
            break;
    }
    update_shown(ONEUP_SHOW_RANGE);
    update_trail_effect();
}

void da1up_c::update_pop_out_drift()
{
    update_physics();
    switch (m_state) {
        case STATE_START:
            if (m_state_timer == 0)
                Audio::play_bank3(SND3_LAUNCH, m_cam_space_pos);
            update_launch_arc();
            if (m_state_timer != ONEUP_LAUNCH_FRAMES)
                break;
            md_cc_ac_c.flags &= ~CC_FLAGS_DISABLED;
            m_state = STATE_MOVE;
            m_horz_speed = FX32_CONST(2);
            break;
        case STATE_MOVE:
            if (m_state_timer > ONEUP_MOVE_FRAMES)
                m_state = STATE_STOPPED;
            collect_on_touch();
            break;
        case STATE_STOPPED:
            update_expiry_countdown(ONEUP_EXPIRY_DELAY);
            collect_on_touch();
            break;
    }
    update_shown(ONEUP_SHOW_RANGE);
    update_trail_effect();
}

int is_star_collected_in_cur_level(int star_id);

typedef void (da1up_c::*PMF)();

extern PMF s1_up_states[14];

int da1up_c::cleanup_resources()
{
    extern ModelFileRef g_one_up_mushroom_model_file;
    extern ModelFileRef g_scale_up_kinoko_model_file;

    int s = m_mushroom_type;
    if (s != MUSHROOM_SPIN_TRIGGER_FOR_5 && s != MUSHROOM_SPIN_TRIGGER_FOR_7) {
        if (is_actor_id(this, ACTOR_ONEUPKINOKO))
            g_one_up_mushroom_model_file.release();
        else
            g_scale_up_kinoko_model_file.release();
    }
    if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1)
        ParticleFx::EffectSystem::new_simple(PTCL_TYPE_11_12_CLEANUP, m_pos.x, m_pos.y + FX32_CONST(40), m_pos.z);
    return 1;
}

void da1up_c::on_pending_destroy()
{ }

static inline int is_in_yoshi_mouth(dActor_c* actor)
{
    return (actor->m_flags & MFLAG_YOSHI_MOUTH_B) != 0;
}

int da1up_c::render()
{
    if (m_shown == 0 || m_blink_on == 0)
        return 1;
    if (is_in_yoshi_mouth(this))
        return 1;
    m_model.render(0);
    return 1;
}

int da1up_c::behavior()
{
    if (update_yoshi_eat(m_with_mesh_clsn) != 0) {
        update_model_and_shadow();
        md_cc_ac_c.clear();
        return 1;
    }
    m_eating_player = 0;
    {
        int old = m_state;
        (this->*s1_up_states[m_mushroom_type])();

        ++m_state_timer;
        ++m_state_frames;
        if (old != m_state) {
            m_state_timer = 0;
            m_state_frames = 0;
        }
    }
    md_cc_ac_c.clear();
    md_cc_ac_c.refresh_frame();
    update_model_and_shadow();
    return 1;
}

extern const unsigned char s_collision_enabled_by_type[16]
        = { 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 0 };
extern const unsigned char s_clip_test_by_type[16] = { 0, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0 };

int da1up_c::init_resources()
{
    extern ModelFileRef g_coin_yellow_poly32_model_file;
    extern ModelFileRef g_one_up_mushroom_model_file;
    extern ModelFileRef g_scale_up_kinoko_model_file;
    extern signed char g_current_sublevel;
    extern unsigned char g_current_star_id;

    BMDFile* f;
    int is_one_up, is_mega;

    m_mushroom_type = create_param & ONEUP_PARAM_MASK;

    is_one_up = (actor_id_value == ACTOR_ONEUPKINOKO);
    if (is_one_up) {
        if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
            if (m_model.set_file((BMDFile*)g_coin_yellow_poly32_model_file.file_ptr, 1, 1) == 0)
                return 0;
        } else {
            f = dExtSimpleModel_c::load_file(g_one_up_mushroom_model_file);
            if (m_model.set_file(f, 1, 1) == 0)
                return 0;
        }
    } else {
        if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
            if (m_model.set_file((BMDFile*)g_coin_yellow_poly32_model_file.file_ptr, 1, 1) == 0)
                return 0;
        } else {
            f = dExtSimpleModel_c::load_file(g_scale_up_kinoko_model_file);
            if (m_model.set_file(f, 1, 1) == 0)
                return 0;
        }
    }

    if (m_shadow_model.init_cylinder() == 0)
        return 0;

    if (m_mushroom_type == MUSHROOM_TRIGGER_FOR_5 || m_mushroom_type == MUSHROOM_TRIGGER_FOR_7
        || (unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
        md_cc_ac_c.init(this, FX32_CONST(100), FX32_CONST(64), DCC_CHAR_MOVEMENT | DCC_COLLECTABLE, 0);
        if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
            md_cc_ac_c.vuln_flags |= CC_VULN_YOSHI_TONGUE;
        }
    } else {
        is_mega = (actor_id_value == ACTOR_SCALEUP_KINOKO);
        if (is_mega) {
            md_cc_ac_c.init(this, FX32_CONST(65), FX32_CONST(65), DCC_CHAR_MOVEMENT | DCC_COLLECTABLE, 0);
        } else {
            md_cc_ac_c.init(this, FX32_CONST(50), FX32_CONST(50), DCC_CHAR_MOVEMENT | DCC_COLLECTABLE, 0);
        }
    }

    m_state = STATE_START;
    if (s_collision_enabled_by_type[m_mushroom_type] == 0) {
        md_cc_ac_c.flags |= CC_FLAGS_DISABLED;
    }
    if (s_clip_test_by_type[m_mushroom_type] == 0) {
        m_flags &= ~ACTOR_FLAG_CLIP_TEST;
    }
    if ((unsigned int)(m_mushroom_type - MUSHROOM_SPIN_TRIGGER_FOR_5) <= 1) {
        m_shown = 1;
    } else {
        m_shown = 0;
    }
    m_blink_on = 1;
    m_unlock_count = (create_param >> ONEUP_UNLOCK_SHIFT) & ONEUP_PARAM_MASK;
    m_spawn_pos.x = m_pos.x;
    m_spawn_pos.y = m_pos.y;
    m_spawn_pos.z = m_pos.z;
    m_vert_accel = -FX32_CONST(2);
    m_terminal_velocity = -FX32_CONST(50);
    m_with_mesh_clsn.init(this, FX32_CONST(50), FX32_CONST(50), 0, 0);
    m_with_mesh_clsn.set_lim_mov_flag();
    mParticleID = 0;

    if (g_current_sublevel == SUBLEVEL_BATTAN_KING_MAP && m_pos.y == FX32_CONST(3500) && m_pos.z == 0
        && (g_current_star_id == 1 || is_star_collected_in_cur_level(1) == 0)) {
        mark_for_destruction();
        return 0;
    }

    return 1;
}

da1up_c* da1_up_c_class_init_scaleup_kinoko()
{
    return new da1up_c();
}

da1up_c* da1_up_c_class_init_oneupkinoko()
{
    return new da1up_c();
}

PMF s1_up_states[14] = {
    &da1up_c::update_pop_out_drift,        &da1up_c::update_pop_out_flee,
    &da1up_c::update_wait_then_accelerate, &da1up_c::update_stationary,
    &da1up_c::update_wait_then_face_away,  &da1up_c::update_hidden_flee,
    &da1up_c::update_trigger_for5,         &da1up_c::update_hidden_chase,
    &da1up_c::update_trigger_for7,         &da1up_c::update_spawner,
    &da1up_c::update_rise_then_pop_out,    &da1up_c::update_spin_trigger_for5,
    &da1up_c::update_spin_trigger_for7,    &da1up_c::update_fall_then_wait,
};
