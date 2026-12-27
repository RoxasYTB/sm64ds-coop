//cpp
/* sm64ds-coop: the retail unit, each fish drawing from a stream of its own (WP-C, 1.4, DESYNC.md §2) */
enum DAFishAssetId {
    ASSET_FISH_BMD = 0x0447,
    ASSET_FISH_A_BMD = 0x0448,
    ASSET_FISH_AB_SWIM_BCA = 0x0449,
    ASSET_FISH_B_BMD = 0x044a,
    ASSET_FISH_SWIM_BCA = 0x044b,
    ASSET_FISH_WAIT_BCA = 0x044c
};

#include "game/actors/object/fish.h"
#include "game/game_common.h"
#include "game/player/player_actor.h"
#include "engine/file/shared_file_ref.h"
#include "audio/sound_player.h"
#include "engine/math/approach.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "engine/math/course_random.h"
#include "engine/save/save_section.h"

#define STATE_WAIT_FOR_PLAYER 0
#define STATE_WAIT_PLAYER_AWAY 1
#define STATE_WAIT_SCHOOL_GONE 2
#define STATE_IDLE 3
#define STATE_FLEE 4
#define STATE_WANDER 5
#define STATE_TURN_ABOUT 6

#define FISH_MODEL_MASK 7
#define FISH_VARIANT_BIAS 2
#define FISH_NUM_MODEL_VALUES 6
#define FISH_VARIANT_SECOND 2
#define FISH_VARIANT_THIRD 3
#define FISH_POS_SHIFT 3
#define FISH_SCHOOL_SIZE_MASK 0xf
#define FISH_SPREAD_SMALL 320
#define FISH_SPREAD_LARGE 700
#define FISH_DEPTH_STEP 200
#define FISH_SPEED_RESET_FRAME 0xa
#define FISH_FLEE_SPEED_FRAME 20
#define FISH_WANDER_MIN_FRAMES 60

struct DaFishState {
    void (daFish_c::*irq_handler)();
};

extern AnimationFileRef g_fish_wait_animation_file;
extern ModelFileRef g_fish_model_file;
extern ModelFileRef g_fish_a_model_file;
extern ModelFileRef g_fish_b_model_file;
extern AnimationFileRef g_fish_swim_animation_file;
extern AnimationFileRef g_fish_ab_swim_animation_file;
extern SharedFileRef* const s_fish_model_files[3] = {
    &g_fish_model_file,
    &g_fish_a_model_file,
    &g_fish_b_model_file,
};
extern SharedFileRef* const s_fish_swim_animation_files[3] = {
    &g_fish_swim_animation_file,
    &g_fish_ab_swim_animation_file,
    &g_fish_ab_swim_animation_file,
};
extern DaFishState s_fish_states[];
extern int g_water_height;

extern "C" {
void random_state_seed(s32* value, s32 initial);
}

enum {
    FISH_ACTOR_ID = 0x158,
    FLEE_SOUND = 0xc2,
};

static inline BCAFile* loaded_bca(SharedFileRef* ptr)
{
    return (BCAFile*)ptr->file_ptr;
}

/* (sm64ds-coop) every draw of a fish from its own stream, m_seed (retail seeded it here and never read it), not
   the actors' shared one: seeded by what every console gives it alike, a school's place at each of its births,
   a fish's place at its birth; it moves on only at its draws (its state's changes), never at each update. A fish
   that follows the players (no wanderer) draws its wait's and its flight's values from its birth's stream, the
   same each time: they follow no path (a flight one console saw alone moves nothing after it). So a school comes
   out the same on every console, each fish with the same speeds and the same delays; what follows the nearest
   player (its chase, when its flight starts) and the school's birth near 5000 stay each console's own. */
inline daFish_c::daFish_c()
{ }

daFish_c* da_fish_c_class_init()
{
    return new daFish_c();
}

s32 daFish_c::init_resources()
{
    u8 model_index;
    dExtFrameCtrl_c::load_file(g_fish_wait_animation_file);
    m_model_index = (create_param >> 4) & FISH_MODEL_MASK;
    model_index = m_model_index;
    if (model_index > FISH_VARIANT_BIAS) {
        if (model_index < FISH_NUM_MODEL_VALUES)
            m_variant = model_index - FISH_VARIANT_BIAS;
        m_model_index = 0;
    }
    m_anm_model.set_file(dExtSimpleModel_c::load_file(*s_fish_model_files[m_model_index]), 1, -1);
    m_anm_model.set_anim(
            dExtFrameCtrl_c::load_file(*s_fish_swim_animation_files[m_model_index]), ANIM_LOOP, FX32_ONE, 0
    );
    m_is_spawner = 1;
    m_spawner_id = unique_id;
    m_state = STATE_WAIT_FOR_PLAYER;
    m_surface_y = m_pos.y + FX32_CONST(200);
    m_state_timer = 0;
    return 1;
}

s32 daFish_c::behavior()
{
    FxVec3 shifted_pos;
    daFish_c* spawner;
    if (m_is_spawner != 0) {
        (this->*s_fish_states[m_state].irq_handler)();
    } else {
        spawner = (daFish_c*)dActor_c::find_with_id(m_spawner_id);
        if (spawner == 0 || spawner->is_spawner_idle() != 0) {
            mark_for_destruction();
        } else {
            (this->*s_fish_states[m_state].irq_handler)();
            update_pos(0);
            m_state_timer++;
        }
        vec3_asr(&shifted_pos, &m_pos, FISH_POS_SHIFT);
        matrix4_x3_from_translation(&g_scratch_mtx, shifted_pos.x, shifted_pos.y, shifted_pos.z);
        m_angle.y = m_prev_angle.y;
        matrix4_x3_apply_in_place_to_rotation_y(&g_scratch_mtx, m_angle.y);
        m_anm_model.mat4x3 = g_scratch_mtx;
        m_anm_model.advance();
    }
    return 1;
}

s32 daFish_c::render()
{
    if (m_is_spawner == 0)
        m_anm_model.render(0);
    return 1;
}

void daFish_c::on_pending_destroy()
{ }

s32 daFish_c::cleanup_resources()
{
    daFish_c* spawner;
    g_fish_wait_animation_file.release();
    s_fish_model_files[m_model_index]->release();
    s_fish_swim_animation_files[m_model_index]->release();
    if (m_is_spawner == 0 && (spawner = (daFish_c*)dActor_c::find_with_id(m_spawner_id)) != 0)
        spawner->on_fish_gone();
    return 1;
}

void daFish_c::state_wait_for_player()
{
    FxVec3 diff;
    FxVec3 pos;
    int n;
    int i;
    unsigned int kind;
    daPly_c* player;

    player = this->closest_player();
    if (player == 0)
        return;

    vec3_sub(&diff, &this->m_pos, &player->m_pos);
    if (vec3_horz_len(&diff) >= FX32_CONST(5000))
        return;

    if (g_save_block.file.event_flags & FILE_EVENT_BASEMENT_WATER_DRAINED) {
        int lim = g_water_height - FX32_CONST(100);
        if (this->m_surface_y > lim) {
            this->m_surface_y = lim;
        }
    }

    n = this->create_param & FISH_SCHOOL_SIZE_MASK;
    Vector316 rot = this->m_prev_angle;
    this->m_num_fish = 0;
    if (n < 1)
        n = 1;
    if (this->m_variant != 0) {
        kind = (this->m_variant + FISH_VARIANT_BIAS) << 4;
    } else {
        kind = this->m_model_index;
    }

    this->m_seed = this->m_pos.x ^ (this->m_pos.z >> 12); /* (sm64ds-coop) each birth of the school from its place */
    for (i = 0; i < n; i++) {
        u32 r;
        if (this->m_variant != 0) {
            r = random_int_internal(&this->m_seed);
            pos.x = this->m_pos.x + ((r % FISH_SPREAD_SMALL) - FISH_SPREAD_SMALL / 2) * FX32_ONE;
            r = random_int_internal(&this->m_seed);
            pos.z = this->m_pos.z + ((r % FISH_SPREAD_SMALL) - FISH_SPREAD_SMALL / 2) * FX32_ONE;
        } else {
            r = random_int_internal(&this->m_seed);
            pos.x = this->m_pos.x + ((r % FISH_SPREAD_LARGE) - FISH_SPREAD_LARGE / 2) * FX32_ONE;
            r = random_int_internal(&this->m_seed);
            pos.z = this->m_pos.z + ((r % FISH_SPREAD_LARGE) - FISH_SPREAD_LARGE / 2) * FX32_ONE;
        }

        r = random_int_internal(&this->m_seed);
        pos.y = (this->m_surface_y - FX32_CONST(100)) - ((r >> 11 & 0xfff) * FISH_DEPTH_STEP);

        r = random_int_internal(&this->m_seed);
        rot.y = rot.y + (s16)(r >> 16);

        {
            dActor_c* fish = dActor_c::spawn(FISH_ACTOR_ID, kind, pos, &rot, this->m_area_id, -1);
            if (fish != 0) {
                ((daFish_c*)fish)->init_from_spawner(this->unique_id);
                this->m_num_fish++;
            }
        }
    }

    this->m_state = STATE_WAIT_PLAYER_AWAY;
}

int daFish_c::state_wait_player_away()
{
    if (this->closest_player()) {
        int d = this->dist_to_c_player();
        if (d < FX32_CONST(6000))
            return d;
    }
    this->m_state = STATE_WAIT_SCHOOL_GONE;
    return 2;
}

void daFish_c::state_wait_school_gone()
{
    if (this->m_num_fish == 0)
        this->m_state = STATE_WAIT_FOR_PLAYER;
}

void daFish_c::run_idle()
{
    FxVec3 d;
    int st = this->m_state_timer;
    if (st == 0) {
        int s = this->m_seed; /* (sm64ds-coop) from its birth's stream, the same at each wait: a flight one console
                                 made alone does not move the draws that follow */
        unsigned r = random_int_internal(&s);
        this->m_horz_speed = ((r >> 15) & 0x1fff) + FX32_CONST(3);
        r = random_int_internal(&s);
        this->m_trigger_dist = ((r % 500) + 150) << 0xc;
        this->m_anm_model.speed = FX32_CONST(2);
    } else if (st == FISH_SPEED_RESET_FRAME) {
        this->m_anm_model.speed = FX32_ONE;
    }

    daPly_c* p = this->closest_player();
    if (p) {
        s16 ang = vec3_horz_angle(&this->m_pos, &p->m_pos);
        if (approach_linear(this->m_prev_angle.y, ang, DEG(5.625)) != 0) {
            if (this->m_model_index == 0) {
                this->m_anm_model.set_anim((loaded_bca(&g_fish_wait_animation_file)), ANIM_LOOP, FX32_ONE, 0);
            }
        }
        vec3_sub(&d, &this->m_pos, &p->m_pos);
        if (vec3_horz_len(&d) >= this->m_trigger_dist)
            return;
        this->m_state_timer = -1;
        this->m_state = STATE_FLEE;
        this->m_anm_model.set_anim(
                (loaded_bca(s_fish_swim_animation_files[this->m_model_index])), ANIM_LOOP, FX32_ONE, 0
        );
    } else {
        this->m_state_timer = -1;
        this->m_state = STATE_FLEE;
        this->m_anm_model.set_anim(
                (loaded_bca(s_fish_swim_animation_files[this->m_model_index])), ANIM_LOOP, FX32_ONE, 0
        );
    }
}

void daFish_c::state_flee()
{
    daPly_c* pl;
    FxVec3 v;
    if (this->m_state_timer == 0) {
        int s = this->m_seed; /* (sm64ds-coop) the same at each flight (as at each wait) */
        this->m_max_speed = (random_int_internal(&s) & 0x3fff) + FX32_CONST(13);
        this->m_trigger_dist = (((unsigned int)random_int_internal(&s) % 300) + 500) << 12;
        this->m_turn_speed = (random_int_internal(&s) & 0x3ff) + DEG(5.625);
        this->m_anm_model.speed = FX32_CONST(4);
    } else if (this->m_state_timer == FISH_FLEE_SPEED_FRAME) {
        this->m_anm_model.speed = FX32_ONE;
    }
    if (this->m_horz_speed < this->m_max_speed) {
        this->m_horz_speed += FX32_CONST(0.5);
    }
    pl = this->closest_player();
    if (pl == 0)
        return;
    approach_linear(this->m_prev_angle.y, vec3_horz_angle(&pl->m_pos, &this->m_pos), this->m_turn_speed);
    vec3_sub(&v, &this->m_pos, &pl->m_pos);
    if (vec3_horz_len(&v) <= this->m_trigger_dist)
        return;
    this->m_state_timer = -1;
    this->m_state = STATE_IDLE;
    play_bank3_sound_at(FLEE_SOUND, &this->m_cam_space_pos);
}

void daFish_c::state_wander()
{
    FxVec3 v;
    dActor_c* spawner = dActor_c::find_with_id(this->m_spawner_id);
    vec3_sub(&v, &this->m_pos, &spawner->m_pos);
    if (dec_if_above0_byte(&this->m_wander_timer) != 0) {
        if (vec3_horz_len(&v) < FX32_CONST(250))
            return;
    }
    this->m_turn_speed = DEG(11.25);
    this->m_target_angle = this->m_prev_angle.y + DEG(180);
    this->m_anm_model.speed = FX32_CONST(2);
    this->m_state = STATE_TURN_ABOUT;
}

void daFish_c::state_turn_about()
{
    FxVec3 v;
    if (!approach_linear(this->m_prev_angle.y, this->m_target_angle, this->m_turn_speed))
        return;
    {
        dActor_c* spawner = dActor_c::find_with_id(this->m_spawner_id);
        vec3_sub(&v, &this->m_pos, &spawner->m_pos);
    }
    if (vec3_horz_len(&v) >= FX32_CONST(250))
        return;
    this->m_horz_speed = (((unsigned)random_int_internal(&this->m_seed) >> 15) & 0x1fff) + FX32_CONST(2);
    this->m_anm_model.speed = FX32_ONE;
    this->m_wander_timer
            = ((((unsigned)random_int_internal(&this->m_seed) >> 15) & 0x7f) + FISH_WANDER_MIN_FRAMES);
    this->m_state = STATE_WANDER;
}

int daFish_c::is_spawner_idle()
{
    return this->m_state == STATE_WAIT_SCHOOL_GONE;
}

void daFish_c::init_from_spawner(u32 spawner_id)
{
    this->m_seed = this->m_pos.x ^ (this->m_pos.z >> 12); /* (sm64ds-coop) its place at its birth (z's units in the low
                                                              bits: a school's fish apart there too, G7a) */
    this->m_vert_accel = 0;
    this->m_terminal_velocity = -FX32_CONST(30);
    unsigned int r = random_int_internal(&this->m_seed);
    int fc = this->m_anm_model.get_frame_count();
    this->m_anm_model.curr_frame = (unsigned short)(r % fc) << 12;
    this->m_is_spawner = 0;
    this->m_spawner_id = spawner_id;
    if (this->m_variant != 0) {
        this->m_prev_angle.y &= 0x8000;
        unsigned char v = this->m_variant;
        if (v == FISH_VARIANT_THIRD) {
            this->m_prev_angle.y += DEG(45);
        } else if (v == FISH_VARIANT_SECOND) {
            this->m_prev_angle.y += DEG(135);
        } else {
            this->m_prev_angle.y |= DEG(90);
        }
        this->m_horz_speed
                = (((unsigned)random_int_internal(&this->m_seed) >> 15) & 0x1fff) + FX32_CONST(2);
        this->m_wander_timer
                = ((((unsigned)random_int_internal(&this->m_seed) >> 15) & 0x7f) + FISH_WANDER_MIN_FRAMES
                );
        this->m_state = STATE_WANDER;
    } else {
        this->m_state = STATE_IDLE;
    }
}

void daFish_c::on_fish_gone()
{
    if (this->m_num_fish != 0) {
        this->m_num_fish--;
    }
}

ModelFileRef g_fish_model_file(ASSET_FISH_BMD);
ModelFileRef g_fish_a_model_file(ASSET_FISH_A_BMD);
ModelFileRef g_fish_b_model_file(ASSET_FISH_B_BMD);
AnimationFileRef g_fish_swim_animation_file(ASSET_FISH_SWIM_BCA);
AnimationFileRef g_fish_wait_animation_file(ASSET_FISH_WAIT_BCA);
AnimationFileRef g_fish_ab_swim_animation_file(ASSET_FISH_AB_SWIM_BCA);
DaFishState s_fish_states[7] = {
    { &daFish_c::state_wait_for_player },
    { (void(daFish_c::*)()) & daFish_c::state_wait_player_away },
    { &daFish_c::state_wait_school_gone },
    { &daFish_c::run_idle },
    { &daFish_c::state_flee },
    { &daFish_c::state_wander },
    { &daFish_c::state_turn_about },
};
