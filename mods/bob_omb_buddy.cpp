//cpp
/* sm64ds-coop: the retail unit, its cap hint's test to mods/extra in co-op (WP-C, 1.4) */
#include "game/actors/npc/bob_omb_buddy.h"
#include "game/game_common.h"
#include "engine/file/shared_file_ref.h"
#include "game/player/player_actor.h"
#include "game/camera/camera.h"
#include "engine/collision/terrain_query_ground.h"
#include "engine/save/save_file.h"
#include "game/actors/object/cannon_shutter.h"
#include "audio/sound_player.h"
#include "engine/math/approach.h"
#include "game/actor/spawn_params.h"
#include "nitro/fx/fx_coprocessor.h"
#include "engine/math/calc.h"
#include "engine/math/matrix_stack.h"
#include "audio/sound_ids.h"
#include "game/stage/area_ids.h"
#include "game/player/player_dialog_ids.h"

#include "coop.h"

#if COOP_NATIVE /* sm64ds-coop (1.4, WP-C, DESYNC.md §2): in co-op, a cap hint's Bob-omb is made on every console
                   (init_resources): its test of the nearest player's character and lost cap is not made
                   (mods/extra/coop_native/actor_fixes.inc, the same size); alone, the retail test */
extern "C" int coop_rb_hint(dActor_c* actor);
#define COOP_RB_HINT() coop_rb_hint(this)
#else
#define COOP_RB_HINT() is_character_specific()
#endif

#define RED_BOMBHEI_MSG_UPDATE_TALK 0x15b
#define RED_BOMBHEI_MSG_UPDATE_TALK_2 0x15c
#define RED_BOMBHEI_MSG_UPDATE_TALK_3 0x15d
#define RED_BOMBHEI_MSG_UPDATE_TALK_4 0x15e
#define RED_BOMBHEI_MSG_UPDATE_TALK_5 0x15f
#define RED_BOMBHEI_MSG_UPDATE_TALK_6 0x8f
#define RED_BOMBHEI_MSG_UPDATE_TALK_7 0x14a
#define RED_BOMBHEI_MSG_UPDATE_TALK_8 0x90
#define RED_BOMBHEI_MSG_UPDATE_TALK_9 0x14b

#define RED_BOMBHEI_SHADOW_ALPHA 15
#define RED_BOMBHEI_MSG_STATE_SCROLL 3
#define RED_BOMBHEI_MSG_STATE_CLOSED 9
#define RED_BOMBHEI_VARIANT_MASK 0xff
#define RED_BOMBHEI_MSG_CANNON_HINT 0x8a
#define RED_BOMBHEI_RED_COINS_FEW 3
#define RED_BOMBHEI_RED_COINS_MANY 6
#define RED_BOMBHEI_RED_COINS_ONE_LEFT 7
#define RED_BOMBHEI_NO_MSG_PARAM 0xffff
#define RED_BOMBHEI_SHUTTER_PARAM_MASK 0xff

#define STATE_IDLE 0

#define CANNON_STEP_SHOW_MESSAGE 0
#define CANNON_STEP_OPEN_SHUTTER 1
#define CANNON_STEP_WAIT_SHUTTER 2
#define CANNON_STEP_PAN_BACK 3
#define CANNON_STEP_FINISH 4

#define MFLAG_CLIP_BEHAVIOR 0x1

struct BCAFile;

enum {
    kPlayerActorID = 0xbf,
    CANNON_SHUTTER_ACTOR_ID = 0x0e,
};

enum {
    VARIANT_CANNON_PAN = 1,
    VARIANT_CANNON_CUT = 2,
    VARIANT_RED_COINS = 3,
};

enum {
    kStateIdle = 0,
    kStateTalk = 1,
    STATE_CANNON = 2,
};

enum {
    PARAM_MARIO = 0xb26,
    PARAM_LUIGI = 0xb27,
    PARAM_WARIO = 0xb28,
};

typedef void (daRedBombhei_c::*red_bombhei_state_pmf)();
struct RedBombheiState {
    red_bombhei_state_pmf enter;
    red_bombhei_state_pmf update;
};

enum DaRedBombheiCAssetId {
    ASSET_RED_BOMBHEI_BMD = 0x02b9,
    ASSET_RED_WAIT_BCA = 0x02ba
};

ModelFileRef g_red_bombhei_model_file(ASSET_RED_BOMBHEI_BMD);
AnimationFileRef g_red_bombhei_wait_anim_file(ASSET_RED_WAIT_BCA);

RedBombheiState s_red_bombhei_states[3] = {
    { &daRedBombhei_c::enter_idle, &daRedBombhei_c::update_idle },
    { &daRedBombhei_c::enter_talk, &daRedBombhei_c::update_talk },
    { &daRedBombhei_c::enter_cannon_opening, &daRedBombhei_c::update_cannon_opening },
};

extern "C" {
extern dCamera_c* g_camera;
extern s8 g_current_sublevel;
extern u8 g_current_star_id;
extern u8 g_show_touch_screen_arrows;
extern u8 g_show_red_coin_markers;
extern u8 g_msg_box_open;
extern u8 g_msg_state;
extern s16 g_current_msg_id;

int is_cannon_open_in_cur_level(void);
void open_cannon_in_cur_level(void);
int object_message_id_to_actual_message_id(s16);
int sublevel_to_level(int sublevel);

int approach_asymptotic_min_step(int* value, int target, int a, int b, int c);
}
int is_star_collected(int level, int star);
s8 num_red_coins(void);
void play_bank3_sound_at_position(unsigned int soundID, const FxVec3* cam_space_pos);

static inline int is_player_actor(dActor_c* actor)
{
    return actor->actor_id_value == kPlayerActorID;
}

daRedBombhei_c* da_red_bombhei_c_class_init()
{
    return new daRedBombhei_c();
}

SpawnInfo<daRedBombhei_c> g_profile_red_bombhei = {
    da_red_bombhei_c_class_init, 0x00b5, 0x002e, 0x00000003, 0x40000, 0x80000, 0x01000000, 0x01000000
};

s32 daRedBombhei_c::init_resources()
{
    FxVec3 pos;

    BMDFile* model_file = dExtSimpleModel_c::load_file(g_red_bombhei_model_file);
    m_anm_model.set_file(model_file, 1, -1);
    m_shadow_model.init_cylinder();
    dExtFrameCtrl_c::load_file(g_red_bombhei_wait_anim_file);
    md_cc_ac_c.init(this, FX32_CONST(140), FX32_CONST(140), DCC_TOUCH | DCC_ENEMY | DCC_CHAR_PROJECTILE, 0);
    change_state(STATE_IDLE);
    m_shutter_id = 0;

    {
        int z = m_pos.z;
        int y = m_pos.y + FX32_CONST(100);
        pos.x = m_pos.x;
        pos.y = y;
        pos.z = z;
    }

    dBgCh_Gnd ground;
    ground.set_obj_and_pos(pos, 0);
    if (ground.detect_clsn() != 0)
        m_pos.y = ground.clsn_y;

    if (COOP_RB_HINT() != 0) {
        u8 character = closest_player()->m_character;
        if ((character == 0 && create_param == PARAM_MARIO) || (character == 1 && create_param == PARAM_LUIGI)
            || (character == PLAYER_CHAR_WARIO && create_param == PARAM_WARIO)
            || SaveImage::has_player_lost_cap())
            return 0;
    }

    if (is_cannon_role() != 0 && g_current_sublevel == SUBLEVEL_KAIZOKU_IRIE
        && (g_current_star_id == 1 || is_star_collected(sublevel_to_level(SUBLEVEL_KAIZOKU_IRIE), 1) == 0))
        return 0;
    return 1;
}

s32 daRedBombhei_c::behavior()
{
    FxVec3 player_pos;
    daPly_c* player;
    update_state();
    player = closest_player();
    if (player != 0) {
        FxVec3* src = &player->m_pos;
        player_pos = *src;
        if (vec3_horz_dist(&m_pos, &player_pos) < FX32_CONST(300)) {
            short angle = vec3_horz_angle(&m_pos, &player_pos);
            approach_linear(m_angle.y, angle, DEG(1.40625));
        }
    }
    m_anm_model.advance();
    if ((unsigned short)(m_anm_model.curr_frame >> 12) == 0)
        play_bank3_sound_at_position(NCS_SE_SCT_RBM_WALK, &m_cam_space_pos);
    update_model_transform();
    md_cc_ac_c.clear();
    md_cc_ac_c.refresh_frame();
    return 1;
}

s32 daRedBombhei_c::render()
{
    m_anm_model.render(0);
    return 1;
}

s32 daRedBombhei_c::cleanup_resources()
{
    g_red_bombhei_model_file.release();
    g_red_bombhei_wait_anim_file.release();
    return 1;
}

void daRedBombhei_c::update_model_transform()
{
    matrix4_x3_from_rotation_y(&this->m_anm_model.mat4x3, this->m_angle.y);
    this->m_anm_model.mat4x3.t.x = this->m_pos.x >> 3;
    this->m_anm_model.mat4x3.t.y = (this->m_pos.y + FX32_CONST(4)) >> 3;
    this->m_anm_model.mat4x3.t.z = this->m_pos.z >> 3;
    this->m_shadow_mat = g_identity_matrix4x3;
    this->m_shadow_mat.t.x = this->m_pos.x >> 3;
    this->m_shadow_mat.t.y = (this->m_pos.y - FX32_CONST(8)) >> 3;
    this->m_shadow_mat.t.z = this->m_pos.z >> 3;
    drop_shadow_rad_height(
            this->m_shadow_model,
            this->m_shadow_mat,
            FX32_CONST(100),
            FX32_CONST(50),
            RED_BOMBHEI_SHADOW_ALPHA
    );
}

int daRedBombhei_c::step_camera_point(FxVec3* cur, FxVec3* target)
{
    FxVec3 delta;
    int len;
    int remaining;
    int new_len;
    vec3_sub(&delta, cur, target);
    len = VEC_Mag(&delta);
    if (len == 0)
        return 1;
    new_len = len;
    remaining = approach_asymptotic_min_step(&new_len, 0, FX32_CONST(0.25), FX32_CONST(256), FX32_CONST(1));
    vec3_mul_scalar_in_place(&delta, FX_Div(new_len, len));
    {
        FxVec3 next;
        vec3_add(&next, target, &delta);
        cur->x = next.x;
        cur->y = next.y;
        cur->z = next.z;
    }
    return remaining == 0;
}

int daRedBombhei_c::pan_camera_back()
{
    dCamera_c* cam = g_camera;
    int pos_done;
    FxVec3 lookAt;
    FxVec3 pos;
    {
        const FxVec3& l = cam->lookAt;
        lookAt = l;
    }
    {
        const FxVec3& p = cam->pos;
        pos = p;
    }
    int look_at_done = step_camera_point(&lookAt, &this->m_saved_cam_look_at);
    pos_done = step_camera_point(&pos, &this->m_saved_cam_pos);
    if ((this->m_angle.x & RED_BOMBHEI_VARIANT_MASK) == VARIANT_CANNON_CUT) {
        look_at_done = 1;
        pos_done = 1;
        cam->set_look_at(this->m_saved_cam_look_at);
        cam->set_pos(this->m_saved_cam_pos);
    } else {
        cam->set_look_at(lookAt);
        cam->set_pos(pos);
    }
    if (look_at_done != 0 && pos_done != 0)
        return 1;
    return 0;
}

int daRedBombhei_c::pan_camera_to_shutter()
{
    int pos_done, look_at_done;
    dCamera_c* cam;
    dActor_c* shutter;
    FxVec3 lookAt, pos, target_look_at, target_pos, offset, sum, sum2;
    unsigned id = this->m_shutter_id;
    cam = g_camera;
    if (id != 0) {
        shutter = dActor_c::find_with_id(id);
        if (shutter != 0) {
            target_look_at.x = 0;
            target_look_at.y = FX32_CONST(128);
            target_look_at.z = -FX32_CONST(10);
            target_pos.x = 0;
            target_pos.y = FX32_CONST(512);
            target_pos.z = FX32_CONST(200);
            offset.x = 0;
            offset.y = 0;
            offset.z = 0;
            matrix4_x3_from_rotation_y(&g_scratch_mtx, shutter->m_angle.y);
            MTX_MultVec43(&target_look_at, &g_scratch_mtx, &offset);
            vec3_add(&sum, &shutter->m_pos, &offset);
            target_look_at = sum;
            offset.x = 0;
            offset.y = 0;
            offset.z = 0;
            MTX_MultVec43(&target_pos, &g_scratch_mtx, &offset);
            vec3_add(&sum2, &shutter->m_pos, &offset);
            target_pos = sum2;
            {
                const FxVec3& l = cam->lookAt;
                lookAt = l;
            }
            {
                const FxVec3& p = cam->pos;
                pos = p;
            }
            look_at_done = step_camera_point(&lookAt, &target_look_at);
            pos_done = step_camera_point(&pos, &target_pos);
            if ((this->m_angle.x & RED_BOMBHEI_VARIANT_MASK) == VARIANT_CANNON_CUT) {
                look_at_done = 1;
                pos_done = 1;
                cam->set_look_at(target_look_at);
                cam->set_pos(target_pos);
            } else {
                cam->set_look_at(lookAt);
                cam->set_pos(pos);
            }
        }
    }
    return look_at_done != 0 && pos_done != 0;
}

int daRedBombhei_c::is_cannon_role()
{
    int variant = this->m_angle.x;
    int result = 1;
    variant = variant & RED_BOMBHEI_VARIANT_MASK;
    if (variant == VARIANT_CANNON_PAN)
        return result;
    if (variant != VARIANT_CANNON_CUT)
        result = 0;
    return result;
}

int daRedBombhei_c::is_red_coin_role()
{
    return (this->m_angle.x & RED_BOMBHEI_VARIANT_MASK) == VARIANT_RED_COINS;
}

int daRedBombhei_c::is_character_specific()
{
    int result = 1;
    int is_mario_or_luigi = result;
    int param = this->create_param;
    if (param != PARAM_MARIO) {
        if (param != PARAM_LUIGI)
            is_mario_or_luigi = 0;
    }
    if (!is_mario_or_luigi) {
        if (param != PARAM_WARIO)
            result = 0;
    }
    return result;
}

void daRedBombhei_c::show_talk_message(int msgID, u8 msg_flag)
{
    daPly_c* player = this->m_talk_player;
    FxVec3 pos;
    int x = this->m_pos.x;
    int z = this->m_pos.z;
    int y = this->m_pos.y + FX32_CONST(50);
    pos.x = x;
    pos.y = y;
    pos.z = z;
    play_bank3_sound_at_position(NCS_SE_SCT_RBM_MESSAGE, &this->m_cam_space_pos);
    player->show_message(*this, (s16)msgID, &pos, msg_flag, 0);
}

void daRedBombhei_c::update_state()
{
    int j = this->m_state;
    (this->*s_red_bombhei_states[j].update)();
}

void daRedBombhei_c::change_state(int state)
{
    this->m_state = state;
    int j = this->m_state;
    (this->*s_red_bombhei_states[j].enter)();
}

void daRedBombhei_c::enter_idle()
{
    m_anm_model.set_anim((BCAFile*)g_red_bombhei_wait_anim_file.file_ptr, ANIM_LOOP, FX32_ONE, 0);
}

void daRedBombhei_c::update_idle()
{
    dActor_c* other;
    if ((this->md_cc_ac_c.hit_flags & DCC_TOUCHED) == 0)
        return;
    other = dActor_c::find_with_id(this->md_cc_ac_c.other_owner);
    if (other == 0)
        return;
    if (!is_player_actor(other))
        return;
    this->m_talk_player = (daPly_c*)other;
    if (this->m_talk_player->start_talk(*this, false) == 0)
        return;
    change_state(kStateTalk);
}

void daRedBombhei_c::enter_talk()
{
    this->m_msg_page = 0;
    this->m_prev_msg_page_state = 0;
}

void daRedBombhei_c::update_talk()
{
    daPly_c* player = this->m_talk_player;
    int msgID = 0;
    int param = this->create_param;
    s16 angle;
    FxVec3 player_pos;
    int msg;
    u16 shown_msg;
    if (param != RED_BOMBHEI_NO_MSG_PARAM)
        msgID = (u16)param;
    {
        FxVec3* p = &player->m_pos;
        int a = p->x;
        player_pos.x = a;
        int b = p->y;
        player_pos.y = b;
        int c = p->z;
        player_pos.z = c;
    }
    angle = vec3_horz_angle(&this->m_pos, &player_pos);

    if (is_cannon_role() != 0) {
        if (is_cannon_open_in_cur_level() == 0) {
            change_state(STATE_CANNON);
            return;
        }
    }

    switch (player->get_talk_state()) {
        case PLAYER_TALK_STARTING:
            if (approach_linear(this->m_angle.y, angle, DEG(11.25)) != 0) {
                if (is_red_coin_role() != 0) {
                    if ((g_save_block.file.event_flags & FILE_EVENT_RED_COIN_BOMB_TALK_DONE) == 0) {
                        g_save_block.file.event_flags |= FILE_EVENT_RED_COIN_BOMB_TALK_DONE;
                        msg = RED_BOMBHEI_MSG_UPDATE_TALK;
                    } else if (num_red_coins() <= RED_BOMBHEI_RED_COINS_FEW) {
                        msg = RED_BOMBHEI_MSG_UPDATE_TALK_2;
                    } else if (num_red_coins() <= RED_BOMBHEI_RED_COINS_MANY) {
                        msg = RED_BOMBHEI_MSG_UPDATE_TALK_3;
                    } else if (num_red_coins() == RED_BOMBHEI_RED_COINS_ONE_LEFT) {
                        msg = RED_BOMBHEI_MSG_UPDATE_TALK_4;
                    } else {
                        msg = RED_BOMBHEI_MSG_UPDATE_TALK_5;
                    }
                    show_talk_message(msg, 0);
                    g_show_red_coin_markers = 1;
                } else if (is_cannon_role() != 0 && is_cannon_open_in_cur_level() != 0) {
                    if (this->m_cannon_opened == 0) {
                        if (g_current_sublevel == SUBLEVEL_BOMBHEI_MAP)
                            msg = RED_BOMBHEI_MSG_UPDATE_TALK_6;
                        else
                            msg = RED_BOMBHEI_MSG_UPDATE_TALK_7;
                    } else {
                        if (g_current_sublevel == SUBLEVEL_BOMBHEI_MAP)
                            msg = RED_BOMBHEI_MSG_UPDATE_TALK_8;
                        else
                            msg = RED_BOMBHEI_MSG_UPDATE_TALK_9;
                    }
                    this->m_cannon_opened = 1;
                    show_talk_message(msg, 0);
                } else {
                    msg = object_message_id_to_actual_message_id(msgID);
                    msg = msg + player->create_param;
                    show_talk_message((u16)msg, 0);
                }
            }
            break;
        case PLAYER_TALK_ACTIVE:
            break;
        default:
            change_state(kStateIdle);
            break;
    }

    if (g_msg_box_open == 0)
        return;

    if (g_msg_state == RED_BOMBHEI_MSG_STATE_CLOSED) {
        if (is_red_coin_role() != 0)
            g_show_red_coin_markers = 0;
    }

    {
        u8 page_state = g_msg_state;
        if (this->m_prev_msg_page_state != page_state) {
            if (page_state == RED_BOMBHEI_MSG_STATE_SCROLL || page_state == RED_BOMBHEI_MSG_STATE_CLOSED) {
                this->m_msg_page++;
            }
        }
    }

    shown_msg = g_current_msg_id;
    if (shown_msg == RED_BOMBHEI_MSG_UPDATE_TALK_2 || shown_msg == RED_BOMBHEI_MSG_UPDATE_TALK_4
        || is_character_specific() != 0) {
        if (this->m_msg_page == 0)
            g_show_touch_screen_arrows = 1;
        else
            g_show_touch_screen_arrows = 0;
    }

    if (shown_msg == RED_BOMBHEI_MSG_UPDATE_TALK || shown_msg == RED_BOMBHEI_MSG_UPDATE_TALK_3) {
        if (this->m_msg_page == 1)
            g_show_touch_screen_arrows = 1;
        else
            g_show_touch_screen_arrows = 0;
    }

    if (shown_msg == RED_BOMBHEI_MSG_CANNON_HINT) {
        if (this->m_msg_page == 1)
            g_show_touch_screen_arrows = 1;
        if (g_msg_state == RED_BOMBHEI_MSG_STATE_CLOSED)
            g_show_touch_screen_arrows = 0;
    }

    if (this->m_msg_hint != g_show_touch_screen_arrows && g_show_touch_screen_arrows != 0)
        sound_play_bank2_2_d(NCS_SE_SYS_WATCH_LOWER);

    this->m_msg_hint = g_show_touch_screen_arrows;
    this->m_prev_msg_page_state = g_msg_state;
}

void daRedBombhei_c::enter_cannon_opening()
{
    dActor_c* actor;
    actor = dActor_c::find_with_actor_id(CANNON_SHUTTER_ACTOR_ID, 0);
    while (actor) {
        if ((actor->create_param & RED_BOMBHEI_SHUTTER_PARAM_MASK) == 1) {
            if (((daObjCannonShutter_c*)actor)->m_cannon_open == 0) {
                this->m_shutter_id = actor->unique_id;
            }
        }
        actor = dActor_c::find_with_actor_id(CANNON_SHUTTER_ACTOR_ID, actor);
    }
    this->m_cutscene_step = CANNON_STEP_SHOW_MESSAGE;
}

void daRedBombhei_c::update_cannon_opening()
{
    daPly_c* player = this->m_talk_player;
    dCamera_c* cam = g_camera;
    FxVec3 player_pos;
    s16 angle;
    int* src = &player->m_pos.x;

    player_pos.x = src[0];
    player_pos.y = src[1];
    player_pos.z = src[2];
    angle = vec3_horz_angle(&this->m_pos, &player_pos);

    switch (this->m_cutscene_step) {
        case CANNON_STEP_SHOW_MESSAGE:
            switch (player->get_talk_state()) {
                case PLAYER_TALK_STARTING: {
                    int msg;
                    if (approach_linear(this->m_angle.y, angle, DEG(11.25)) == 0)
                        return;
                    msg = g_current_sublevel == SUBLEVEL_BOMBHEI_MAP ? RED_BOMBHEI_MSG_UPDATE_TALK_6
                                                                     : RED_BOMBHEI_MSG_UPDATE_TALK_7;
                    if (this->m_shutter_id != 0)
                        show_talk_message(msg, 1);
                    else
                        show_talk_message(msg, 0);
                    return;
                }
                case PLAYER_TALK_HELD: {
                    FxVec3* lookAt = &cam->lookAt;
                    FxVec3* pos = &cam->pos;
                    this->m_saved_cam_look_at.x = lookAt->x;
                    this->m_saved_cam_look_at.y = lookAt->y;
                    this->m_saved_cam_look_at.z = lookAt->z;
                    this->m_saved_cam_pos.x = pos->x;
                    this->m_saved_cam_pos.y = pos->y;
                    this->m_saved_cam_pos.z = pos->z;
                    cam->hold_for_script();
                    this->m_flags &= ~MFLAG_CLIP_BEHAVIOR;
                    this->m_cutscene_step += 1;
                    return;
                }
                case PLAYER_TALK_NONE:
                    open_cannon_in_cur_level();
                    this->m_cannon_opened = 1;
                    change_state(kStateIdle);
                    return;
            }
            return;
        case CANNON_STEP_OPEN_SHUTTER: {
            dActor_c* shutter;
            if (this->m_shutter_id == 0)
                return;
            if (pan_camera_to_shutter() == 0)
                return;
            shutter = dActor_c::find_with_id(this->m_shutter_id);
            if (shutter == 0)
                return;
            ((daObjCannonShutter_c*)shutter)->start_opening();
            this->m_cutscene_step += 1;
            return;
        }
        case CANNON_STEP_WAIT_SHUTTER: {
            unsigned int id = this->m_shutter_id;
            if (id == 0)
                return;
            if (((daObjCannonShutter_c*)dActor_c::find_with_id(id))->m_cannon_open == 1)
                this->m_cutscene_step += 1;
            return;
        }
        case CANNON_STEP_PAN_BACK:
            if (pan_camera_back() != 0)
                this->m_cutscene_step += 1;
            return;
        case CANNON_STEP_FINISH: {
            int talk_state = player->get_talk_state();
            if (talk_state == PLAYER_TALK_ACTIVE)
                return;
            if (talk_state == PLAYER_TALK_HELD) {
                int msg = g_current_sublevel == SUBLEVEL_BOMBHEI_MAP ? RED_BOMBHEI_MSG_UPDATE_TALK_8
                                                                     : RED_BOMBHEI_MSG_UPDATE_TALK_9;
                show_talk_message(msg, 0);
                return;
            }
            this->m_flags |= MFLAG_CLIP_BEHAVIOR;
            open_cannon_in_cur_level();
            this->m_cannon_opened = 1;
            cam->m_flags &= ~CAMERA_FLAG_SCRIPT_HOLD;
            change_state(kStateIdle);
            return;
        }
    }
}
