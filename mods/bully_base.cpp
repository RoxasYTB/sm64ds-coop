//cpp
/* sm64ds-coop: the retail unit, two calls of its frame to mods/extra (WP-B4, 1.4 no lockstep) */
#include "game/actors/enemy/bully_base.h"
#include "game/game_common.h"
#include "engine/collision/terrain_query_ground.h"
#include "engine/file/shared_file_ref.h"
#include "game/player/player_actor.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "audio/sound_player.h"
#include "engine/particle/particle_engine.h"
#include "engine/math/calc.h"
#include "engine/math/approach.h"
#include "engine/math/matrix_stack.h"
#include "coop.h"

#if COOP_NOLS /* sm64ds-coop (1.4, WP-B4, mods/extra/coop_world/w_b4.inc): two calls of the retail frame go
                 there, the same size (no function of this unit grows): our player's contact with the two
                 boss Bullies (and the Big Bully's three) sent, the others' played; the fall in the lava
                 the level authority's alone */
extern "C" void coop_b4_ots_contact_a(daOts_c* o);
extern "C" void coop_b4_ots_floor_a(daOts_c* o);
#define COOP_B4_CONTACT() coop_b4_ots_contact_a(this)
#define COOP_B4_FLOOR() coop_b4_ots_floor_a(this)
#else
#define COOP_B4_CONTACT() check_mario_collision()
#define COOP_B4_FLOOR() check_floor_death()
#endif

#define OTS_ACT_BACK_UP_STATE_TIMER_FRAMES_LIMIT 15
#define OTS_UPDATE_DEATH_SINK_STATE_TIMER_FRAMES_LIMIT 30

#define OTS_SHADOW_ALPHA 15

#define MFLAG_CLIP_BEHAVIOR 0x1

namespace CoreLib {
s16 atan2(s32, s32);
}

enum {
    kPlayerActorId = 0xbf,
    BIG_BULLY_ACTOR_ID = 0xd8,
    CHILL_BULLY_ACTOR_ID = 0xd9
};

enum {
    SFX_STEP = 0xcc,
    SFX_HIT = 0xcd,
    SFX_DEATH = 0xce
};

enum {
    PARTICLE_HIT = 0xf6
};
#define OTS_HOME_TURN_STEP 0x140
#define OTS_CLIFF_MAX_SLOPE 0x2888
#define OTS_RECOVER_FRAMES_BIG 20
#define OTS_RECOVER_FRAMES 10
#define OTS_KNOCKBACK_HOPS 2
#define OTS_STEP_FRAME_A 4
#define OTS_STEP_FRAME_B 7
#define OTS_FLOOR_PROBE_HEIGHT FX32_CONST(150)
#define OTS_AIM_HEIGHT FX32_CONST(70)

enum {
    FILE_MODEL = 0,
    ANIM_DEATH = 1,
    ANIM_HIT = 2,
    ANIM_LEDGE_TURN = 3,
    kAnimWalk = 4
};

enum {
    kAnimSpeedNormal = 0x1000,
    ANIM_SPEED_DOUBLE = 0x2000
};

enum {
    HIT_ATTACK_MASK = 0x7c0,
    HIT_MEGA_CHAR = 0x10,
    kHitEgg = 0x2000,
    HIT_FIRE = 0x40000
};

enum {
    FAR_FROM_PLAYER = 0x5dc000,
    START_CHASE_RANGE = 0x320,
    KEEP_CHASE_RANGE = 0x3e8
};

enum {
    WALK_SPEED = 0x5000,
    HIT_SPEED_LIGHT = 0x28000,
    HIT_SPEED_HEAVY = 0x32000,
    HIT_SPEED_FIRE = 0x39800,
    HURT_RECOIL_SPEED = 0x14000,
    HURT_RECOIL_SPEED_BIG_BULLY = 0xa000,
    HOP_SPEED = 0xf000
};

static inline int is_actor_id(dActor_c* actor, int id)
{
    return actor->actor_id_value == id;
}

int daOts_c::init_resources_common()
{
    BMDFile* bmd;

    dExtFrameCtrl_c::load_file(*m_file_table->files[ANIM_DEATH]);
    dExtFrameCtrl_c::load_file(*m_file_table->files[ANIM_HIT]);
    dExtFrameCtrl_c::load_file(*m_file_table->files[ANIM_LEDGE_TURN]);
    dExtFrameCtrl_c::load_file(*m_file_table->files[kAnimWalk]);
    bmd = dExtSimpleModel_c::load_file(*m_file_table->files[FILE_MODEL]);
    if (m_anm_model.set_file(bmd, 1, 1) == 0)
        return 0;
    if (m_shadow_model.init_cylinder() == 0)
        return 0;
    m_anm_model.set_anim((BCAFile*)m_file_table->files[kAnimWalk]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0);
    md_cc_ac_c.init(
            this,
            m_file_table->cylinder_radius,
            m_file_table->cylinder_height,
            DCC_ENEMY,
            HIT_ATTACK_MASK | kHitEgg
    );
    {
        if (is_actor_id(this, CHILL_BULLY_ACTOR_ID)) {
            md_cc_ac_c.vuln_flags |= HIT_FIRE;
        }
    }
    tail().m_home_pos.x = m_pos.x;
    tail().m_home_pos.y = m_pos.y;
    tail().m_home_pos.z = m_pos.z;
    tail().m_pos_before_move.x = m_pos.x;
    tail().m_pos_before_move.y = m_pos.y;
    tail().m_pos_before_move.z = m_pos.z;
    m_vert_accel = -FX32_CONST(4);
    m_terminal_velocity = -FX32_CONST(50);
    tail().m_horz_decel = m_file_table->horz_decel;
    tail().m_model_y_offset = m_file_table->model_y_offset;
    m_state_timer = 0;
    m_with_mesh_clsn.init(this, m_file_table->egg_aim_height, m_file_table->egg_aim_height, 0, 0);
    tail().m_shadow_radius = m_file_table->shadow_radius;
    m_particle1 = 0;
    m_particle0 = m_particle1;
    return 1;
}

int daOts_c::behavior_common()
{
    if (m_with_mesh_clsn.is_on_ground() != 0) {
        if (is_too_far_away_from_player(FAR_FROM_PLAYER) != 0)
            return 1;
    }

    int four = tail().m_state;
    tail().m_pos_before_move.x = m_pos.x;
    tail().m_pos_before_move.y = m_pos.y;
    tail().m_pos_before_move.z = m_pos.z;
    make_vanish_luigi_work(md_cc_ac_c);
    COOP_B4_CONTACT();

    switch (tail().m_state) {
        case STATE_RETURN_HOME:
            m_horz_speed = WALK_SPEED;
            if (return_home_if_safe() != 0) {
                tail().m_state = STATE_CHASE;
                m_anm_model.set_anim(
                        (BCAFile*)m_file_table->files[kAnimWalk]->file_ptr, ANIM_LOOP, ANIM_SPEED_DOUBLE, 0
                );
            }
            StepProc();
            m_angle.y = m_prev_angle.y;
            break;
        case STATE_CHASE:
            act_chase_mario();
            StepProc();
            m_angle.y = m_prev_angle.y;
            m_anm_model.speed = ANIM_SPEED_DOUBLE;
            break;
        case STATE_KNOCKED_BACK:
            act_knockback();
            StepProc();
            break;
        case STATE_LEDGE_TURN:
            act_back_up();
            StepProc();
            break;
        case STATE_DYING:
            update_death_state();
            break;
        case STATE_REMOVE:
            mark_for_destruction();
            break;
        default:
            break;
    }

    m_anm_model.advance();
    m_state_timer++;
    if (four != tail().m_state)
        m_state_timer = 0;
    update_model_and_shadow();
    md_cc_ac_c.clear();
    md_cc_ac_c.refresh_frame();
    return 1;
}

int daOts_c::render()
{
    m_anm_model.render(0);
    return 1;
}

int daOts_c::cleanup_resources()
{
    m_file_table->files[FILE_MODEL]->release();
    m_file_table->files[ANIM_DEATH]->release();
    m_file_table->files[ANIM_HIT]->release();
    m_file_table->files[ANIM_LEDGE_TURN]->release();
    m_file_table->files[kAnimWalk]->release();
    return 1;
}

void daOts_c::update_model_and_shadow()
{
    matrix4_x3_from_rotation_y(&this->m_anm_model.mat4x3, this->m_angle.y);
    this->m_anm_model.mat4x3.t.x = this->m_pos.x >> 3;
    this->m_anm_model.mat4x3.t.y = (this->m_pos.y + tail().m_model_y_offset) >> 3;
    this->m_anm_model.mat4x3.t.z = this->m_pos.z >> 3;
    int d = this->m_pos.y - tail().m_floor_y;
    if (d <= FX32_CONST(1))
        d = FX32_CONST(1);
    int rad = FX_MUL(d, 0x180);
    int h = tail().m_shadow_radius - rad;
    if (h < FX32_CONST(10))
        h = 0xa000;
    matrix4_x3_from_rotation_y(&tail().m_shadow_mtx, this->m_angle.y);
    tail().m_shadow_mtx.t.x = this->m_pos.x >> 3;
    tail().m_shadow_mtx.t.y = this->m_pos.y >> 3;
    tail().m_shadow_mtx.t.z = this->m_pos.z >> 3;
    drop_shadow_rad_height(
            this->m_shadow_model, tail().m_shadow_mtx, h, d + FX32_CONST(40), OTS_SHADOW_ALPHA
    );
}

static inline int is_player_actor(dActor_c* actor)
{
    return actor->actor_id_value == kPlayerActorId;
}

void daOts_c::check_mario_collision()
{
    daPly_c* hitPlayer;
    s32 hit_flags;
    u32 id;

    if (tail().m_state == STATE_KNOCKED_BACK)
        return;
    id = this->md_cc_ac_c.other_owner;
    if (id == 0)
        return;

    hitPlayer = static_cast<daPly_c*>(dActor_c::find_with_id(id));
    if (!hitPlayer)
        return;

    {
        if (!is_player_actor(hitPlayer))
            return;
    }

    hit_flags = this->md_cc_ac_c.hit_flags;
    if ((hit_flags & HIT_ATTACK_MASK) || hitPlayer->m_is_metal != 0) {
        this->m_prev_angle.y = hitPlayer->m_angle.y;
        if (hitPlayer->create_param == PLAYER_CHAR_WARIO)
            this->m_horz_speed = HIT_SPEED_HEAVY;
        else
            this->m_horz_speed = HIT_SPEED_LIGHT;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[ANIM_HIT]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
        spawn_hit_particles((char*)hitPlayer);
        tail().m_state = STATE_KNOCKED_BACK;
        tail().m_hop_count = 0;
        this->play_hit_sound();
        return;
    }

    if (hit_flags & kHitEgg) {
        this->m_prev_angle.y = hitPlayer->m_prev_angle.y;
        this->m_horz_speed = HIT_SPEED_LIGHT;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[ANIM_HIT]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
        spawn_hit_particles((char*)hitPlayer);
        tail().m_state = STATE_KNOCKED_BACK;
        tail().m_hop_count = 0;
        this->play_hit_sound();
        return;
    }

    {
        if (!is_actor_id(this, BIG_BULLY_ACTOR_ID) && (hit_flags & HIT_MEGA_CHAR)) {
            Vector316 v;
            v.x = FX32_CONST(2);
            v.y = 0;
            v.z = 0;
            kill_by_invincible_char(v, *hitPlayer, m_file_table->egg_aim_height);
            this->play_hit_sound();
            return;
        }
    }

    if (hit_flags & HIT_FIRE) {
        this->m_prev_angle.y = hitPlayer->m_angle.y;
        this->m_horz_speed = HIT_SPEED_FIRE;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[ANIM_HIT]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
        spawn_hit_particles((char*)hitPlayer);
        tail().m_state = STATE_KNOCKED_BACK;
        tail().m_hop_count = 0;
        this->play_hit_sound();
        return;
    }

    if (this->jumped_on_by_player(this->md_cc_ac_c, *hitPlayer) != 0) {
        this->m_prev_angle.y = hitPlayer->m_angle.y;
        if (hitPlayer->create_param == PLAYER_CHAR_WARIO)
            this->m_horz_speed = HIT_SPEED_HEAVY;
        else
            this->m_horz_speed = HIT_SPEED_LIGHT;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[ANIM_HIT]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
        spawn_hit_particles((char*)hitPlayer);
        tail().m_state = STATE_KNOCKED_BACK;
        tail().m_hop_count = 0;
        this->play_hit_sound();
        return;
    }

    if (hitPlayer->is_on_shell() != 0) {
        hitPlayer->m_horz_speed = -this->m_horz_speed;
        this->m_prev_angle.y = (s16)(this->m_angle.y + DEG(180));
        this->m_horz_speed = HIT_SPEED_LIGHT;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[kAnimWalk]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
        this->play_shell_hit_sound();
        spawn_hit_particles((char*)hitPlayer);
        tail().m_state = STATE_KNOCKED_BACK;
        tail().m_hop_count = 0;
        this->play_hit_sound();
        return;
    }

    if (hitPlayer->m_is_vanish != 0)
        return;

    tail().m_state = STATE_KNOCKED_BACK;
    tail().m_hop_count = 0;
    this->play_hit_sound();

    {
        FxVec3 v;
        v.x = this->m_pos.x;
        v.y = this->m_pos.y;
        v.z = this->m_pos.z;
        if (hitPlayer->hurt(v, 0, FX32_CONST(20), 1, 0, 1) != 0) {
            spawn_hit_particles((char*)hitPlayer);
        }
    }

    this->m_prev_angle.y = (s16)(this->m_angle.y + DEG(180));
    {
        if (!is_actor_id(this, BIG_BULLY_ACTOR_ID))
            this->m_horz_speed = HURT_RECOIL_SPEED;
        else
            this->m_horz_speed = HURT_RECOIL_SPEED_BIG_BULLY;
    }
    this->m_anm_model.set_anim(
            (BCAFile*)m_file_table->files[kAnimWalk]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
    );
    this->play_shell_hit_sound();
}

int daOts_c::return_home_if_safe()
{
    FxVec3 v;
    tail().m_home_angle = vec3_horz_angle(&this->m_pos, &tail().m_home_pos);
    approach_linear(this->m_prev_angle.y, tail().m_home_angle, OTS_HOME_TURN_STEP);
    v.x = tail().m_home_pos.x;
    v.y = tail().m_home_pos.y;
    v.z = tail().m_home_pos.z;
    return this->is_player_in_range(v, START_CHASE_RANGE);
}

void daOts_c::StepProc()
{
    this->update_pos(0);

    if (this->is_going_off_cliff(
                this->m_with_mesh_clsn, m_file_table->cliff_down, OTS_CLIFF_MAX_SLOPE, 0, 1, FX32_CONST(50)
        ) != 0
        && tail().m_state != STATE_KNOCKED_BACK && tail().m_state != STATE_LEDGE_TURN) {
        this->m_pos.x = tail().m_pos_before_move.x;
        this->m_pos.z = tail().m_pos_before_move.z;
        tail().m_state = STATE_LEDGE_TURN;
        this->m_anm_model.set_anim(
                (BCAFile*)m_file_table->files[ANIM_LEDGE_TURN]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
        );
    }

    this->update_wm_clsn(this->m_with_mesh_clsn, 0);

    if (this->m_with_mesh_clsn.is_on_ground() != 0 && is_too_far_away_from_player(FAR_FROM_PLAYER) != 0) {
        this->m_flags |= MFLAG_CLIP_BEHAVIOR;
    } else {
        this->m_flags &= ~MFLAG_CLIP_BEHAVIOR;
    }

    this->play_step_sound();

    COOP_B4_FLOOR();
}

void daOts_c::update_run_state()
{ }

void daOts_c::act_chase_mario()
{
    this->update_run_state();
    if (is_player_in_range(tail().m_home_pos.x, this->m_pos.y, tail().m_home_pos.z, KEEP_CHASE_RANGE))
        return;
    tail().m_state = STATE_RETURN_HOME;
    m_anm_model.set_anim((BCAFile*)m_file_table->files[kAnimWalk]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0);
}

void daOts_c::act_knockback()
{
    if (approach_linear(this->m_horz_speed, 0, tail().m_horz_decel) != 0) {
        u32 lim = is_actor_id(this, BIG_BULLY_ACTOR_ID) ? OTS_RECOVER_FRAMES_BIG : OTS_RECOVER_FRAMES;
        if (tail().m_hop_count < OTS_KNOCKBACK_HOPS) {
            if (this->m_with_mesh_clsn.is_on_ground()) {
                unsigned char* p = &tail().m_hop_count;
                this->m_speed.y = HOP_SPEED;
                *p = *p + 1;
            }
            m_state_timer = 0;
            return;
        }
        if (m_state_timer < lim)
            return;
        tail().m_state = STATE_CHASE;
        this->m_prev_angle.y = this->m_angle.y;
        {
            BCAFile* anim = (BCAFile*)m_file_table->files[kAnimWalk]->file_ptr;
            this->m_anm_model.set_anim(anim, ANIM_LOOP, ANIM_SPEED_DOUBLE, 0);
        }
        return;
    }
    m_state_timer = 0;
}

void daOts_c::act_back_up()
{
    if (m_state_timer == 0) {
        if (m_with_mesh_clsn.is_on_ground()) {
            m_prev_angle.y += DEG(180);
        }
    }
    m_horz_speed = WALK_SPEED;
    approach_linear(m_angle.y, m_prev_angle.y, DEG(2.8125));
    if (m_state_timer < OTS_ACT_BACK_UP_STATE_TIMER_FRAMES_LIMIT)
        return;
    m_prev_angle.y = m_angle.y;
    tail().m_state = STATE_RETURN_HOME;
    BCAFile* f = (BCAFile*)m_file_table->files[kAnimWalk]->file_ptr;
    m_anm_model.set_anim(f, ANIM_LOOP, kAnimSpeedNormal, 0);
    return;
}

void daOts_c::update_death_state()
{ }

void daOts_c::play_step_sound()
{
    if (m_anm_model.will_hit_frame(OTS_STEP_FRAME_A) == 0) {
        if (m_anm_model.will_hit_frame(OTS_STEP_FRAME_B) == 0)
            return;
    }
    play_bank3_sound_at(SFX_STEP, &m_cam_space_pos);
}

void daOts_c::play_hit_sound()
{
    play_bank3_sound_at(SFX_HIT, &m_cam_space_pos);
}

void daOts_c::play_shell_hit_sound()
{ }

void daOts_c::play_death_sound()
{
    play_bank3_sound_at(SFX_DEATH, &m_cam_space_pos);
}

void daOts_c::check_floor_death()
{
    dBgCh_Gnd rg;
    FxVec3 v;
    int y = this->m_pos.y;
    int yoff = tail().m_model_y_offset;
    int z = this->m_pos.z;
    int x = this->m_pos.x;
    int sum = y + yoff;
    int yv = sum + OTS_FLOOR_PROBE_HEIGHT;
    v.x = x;
    v.y = yv;
    v.z = z;

    rg.set_obj_and_pos(v, this);
    if (rg.detect_clsn() != 0) {
        tail().m_floor_y = rg.clsn_y;
        if (this->m_pos.y <= rg.clsn_y + FX32_CONST(20)) {
            int r = rg.surface.clps.get_surface_type();
            if (r == SURFACE_TYPE_DEATH_PIT || r == SURFACE_TYPE_SAFE_PIT || r == SURFACE_TYPE_WIND) {
                tail().m_state = STATE_REMOVE;
            } else if (r == SURFACE_TYPE_LAVA) {
                tail().m_state = STATE_DYING;
                this->m_anm_model.set_anim(
                        (BCAFile*)m_file_table->files[ANIM_DEATH]->file_ptr, ANIM_LOOP, kAnimSpeedNormal, 0
                );
                this->m_flags &= ~MFLAG_CLIP_BEHAVIOR;
                this->play_death_sound();
                tail().m_home_pos.x = this->m_pos.x;
                tail().m_home_pos.y = this->m_pos.y;
                tail().m_home_pos.z = this->m_pos.z;
                tail().m_home_pos.y = rg.clsn_y + FX32_CONST(5);
            }
        }
    }
}

int daOts_c::update_death_sink()
{
    if (m_state_timer > OTS_UPDATE_DEATH_SINK_STATE_TIMER_FRAMES_LIMIT) {
        this->mark_for_destruction();
        return 1;
    }
    this->m_pos.y = this->m_pos.y - FX32_CONST(5);
    this->m_particle0 = ParticleFx::EffectSystem::New(
            this->m_particle0,
            m_file_table->particle_id,
            tail().m_home_pos.x,
            tail().m_home_pos.y,
            tail().m_home_pos.z,
            0,
            0
    );
    this->m_particle1 = ParticleFx::EffectSystem::New(
            this->m_particle1,
            m_file_table->particle_id + 1,
            tail().m_home_pos.x,
            tail().m_home_pos.y,
            tail().m_home_pos.z,
            0,
            0
    );
    return 0;
}

int daOts_c::turn_toward_player(short step)
{
    dActor_c* p = (dActor_c*)this->closest_player();
    if (p != 0) {
        short ang = vec3_horz_angle(&this->m_pos, &p->m_pos);
        if (approach_linear(this->m_prev_angle.y, ang, step))
            return 1;
    }
    return 0;
}

void daOts_c::spawn_hit_particles(char* attacker)
{
    FxVec3 scratch;
    FxVec3 pos0;
    FxVec3 pos1;
    FxVec3 diff;
    int scale;
    int ang_h;
    int ang_v;
    int idx_v, idx_h;
    s16 cos_v, sin_v, cos_h, sin_h;
    int lenfix, ycomp, t0, t1;
    int y0;
    int* p1;
    int tmpy;

    p1 = &((dActor_c*)attacker)->m_pos.x;
    pos0.x = this->m_pos.x;
    y0 = this->m_pos.y;
    pos0.y = y0;
    pos0.z = this->m_pos.z;
    pos1.x = *p1;
    tmpy = p1[1];
    pos1.y = tmpy;
    pos1.z = p1[2];
    tmpy = tmpy + OTS_AIM_HEIGHT;

    scale = m_file_table->cylinder_radius;
    pos0.y = y0 + tail().m_model_y_offset;
    pos1.y = tmpy;

    vec3_sub(&diff, &pos1, &pos0);

    scratch.x = diff.x;
    scratch.y = diff.y;
    scratch.z = diff.z;
    ang_h = CoreLib::atan2(scratch.x, scratch.z);
    {
        int hl = vec3_horz_len(&scratch);
        ang_v = CoreLib::atan2(scratch.y, hl);
    }

    idx_v = (u16)ang_v >> 4;
    idx_h = (u16)ang_h >> 4;

    cos_v = FX_CosIdx(idx_v);
    sin_v = FX_SinIdx(idx_v);
    cos_h = FX_CosIdx(idx_h);
    sin_h = FX_SinIdx(idx_h);

    lenfix = FX_MUL(scale, cos_v);
    ycomp = FX_MUL(scale, sin_v);
    t0 = FX_MUL(lenfix, sin_h);
    t1 = FX_MUL(lenfix, cos_h);

    pos0.x = pos0.x + t0;
    pos0.y = pos0.y + ycomp;
    pos0.z = pos0.z + t1;

    ParticleFx::EffectSystem::new_simple(PARTICLE_HIT, pos0.x, pos0.y, pos0.z);
}

int daOts_c::on_aimed_at_with_egg()
{
    BullyResourceSet* config = m_file_table;
    fx32 aim_height = FX32_CONST(20);
    if (config != 0)
        aim_height = config->egg_aim_height;

    return aim_height;
}
