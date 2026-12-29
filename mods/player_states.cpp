//cpp
/* Mario, Luigi, Wario and Yoshi: the player actor in ov002, plus its static
 * initializer. ~daPly_c() is the key function, so this file
 * emits daPly_c's vtable, typeinfo and type name.
 * defer_codegen stays off, keeping .text in source order.
 * Local optimization pragmas and some copy/reload forms are load-bearing.
 * Evidence: config/tu_manifest.d/ov002/daPly_c.json, notes/data/class-facts/daPly_c.json; measured limits: notes/experiments/player-readability-1014.json.
 *
 * Leftover:
 * - Sound::play_bank0(NCS_SE_PT_GO_UP, c + 0x74) still passes the camera-space vector
 *   as a raw pointer. The following m_state_arg store is an int-cast of the
 *   address; the member spelling of that store is short.
 * - One change_state passes (int)st_fall.
 * - __register_global_object is the C++ runtime's
 *   destructor registration. Five function-local FxVec3 offsets are real statics;
 *   mwcc emits their guards, stores and ~FxVec3() registration.
 * - Helpers whose r0 is the player are daPly_c members, still named by
 *   address, including the five other classes also call (the stage, the
 *   signs, the camera, the 1-up and Yoshi egg, Lakitu and Luigi).
 *   player_start_collect, player_update_luigi_scuttle and player_update_jump_gravity stay
 *   free: each address is a static {ptr,0} slot, and the member form emits
 *   a dynamic initializer. player_render_mirror_reflection takes a model, not the player.
 *   player_rotate_toon_table rotates
 *   s_rainbow_toon_table, which has no recovered name.
 * - pad_6da is a byte init_resources writes and nothing reads; it has no
 *   honest name.
 * - The eight `MTX_MultVec43(&bone->t, ...)` calls read a bone matrix's
 *   translation row t, which is the SDK's POD VecFx32 (math/Matrix.h), and
 *   write a FxVec3 local. The file's own MTX_MultVec43 declaration takes
 *   the SDK's VecFx32 for both vectors, so the row passes as it is and the
 *   FxVec3 destination converts to its VecFx32 base.
 * - daPly_c:: methods with no body-local externs carry no extern "C"
 *   wrapper (288 definitions); the remaining 212 keep it: the block gives C
 *   linkage to body-local externs. Externs declared once at file scope below
 *   take their definition's own prototype where src/ defines them, else the
 *   spelling every body copy agreed on. The ones left in bodies reproduce
 *   under no single declaration, or a header this file does not include
 *   declares them (S42 spelling drift); settling each is matching work.
 *   The wrapper never reaches the method itself -- [dcl.link]/4 makes a C
 *   language linkage ignored for a class member's name and for the function
 *   type of a member function -- so on a method that declares nothing in its
 *   body it is inert, and mwccarm 2.0/b56 emits the identical object without
 *   it (measured: whole-object SHA-256 unchanged over all 44 removals).
 */

#pragma defer_codegen off

#define VECTOR3_DECLARE_STRUCTORS
#include "game/cutscene/cutscene_script.h"
#include "base_types.h"
#include "engine/math/vector3_s16.h"
#include "engine/particle/particle_effect_ids.h"
#include "game/game_common.h"
#include "game/player/player_actor.h"
#include "coop.h"
#include "game/stage/area_ids.h"
#include "nitro/pad/pad_key_masks.h"
#include "game/actor/profile_ids.h"

#define SLEEP_BUBBLE_GROW_LAST_FRAME 58

#define LEVEL_ENTER_PAINTING_LOST_LIFE 12
#define LEVEL_ENTER_RETURN_WITH_KEY 0x10
#define LEVEL_ENTER_PAINTING_WITH_KEY 0x12
#define PLAYER_RES_OTHER_CHAR_ANIMS 0x40
#define MARIO_CAP_KIND_ED_KISS_WAIT            21
#define MARIO_CAP_KIND_ED_KISS_TO_POSE         22
#define RACE_STAR_TIME_LIMIT_SECONDS           20
#define CURRENT_FLOW_PARTICLE_BACK_OFFSET      0x2bc
#define ANIM_ED_CAP_OFF_CAP_REMOVED_FRAME      12
#define ANIM_ED_KISS_CAP_BACK_FRAME            93
#define ANIM_RETURN_CLEAR_SCREEN_FRAME         117
#define ANIM_RETURN_DOWN_MAMMAMIA_FRAME        82
#define ANIM_RETURN_STAR_VOICE_FRAME           32
#define ANIM_RETURN_NOCAP_VOICE_FRAME          35
#define ANIM_RETURN_NOCAP_CLEAR_SCREEN_FRAME   142
#define ANIM_DOOR_UNLOCK_SOUND_FRAME           95
#define ANIM_DOOR_KEY_SET_SOUND_FRAME          0x3c
#define ANIM_STAR_DOOR_UNLOCK_SOUND_FRAME      64
#define ANIM_STAR_DOOR_TIMER_START_FRAME       32
#define ANIM_HANG_JUMP_UP_LAND_SOUND_FRAME     30
#define ANIM_MARIO_YAWN_VOICE_FRAME            90
#define ANIM_MARIO_TAPWAIST_FRAME_A            58
#define ANIM_MARIO_TAPWAIST_FRAME_B            68
#define ANIM_LUIGI_YAWN_VOICE_FRAME            110
#define ANIM_WARIO_SHOULDER_FRAME_A            71
#define ANIM_WARIO_SHOULDER_FRAME_B            96
#define YOSHI_EAT_OBJ_TO_BODY_FRAME            10
#define SLIDE_FLAT_NORMAL_Y_SLIPPERY 3844
#define SLIDE_FLAT_NORMAL_Y_VERY_SLIPPERY 3956
#define SLIDE_FLAT_NORMAL_Y_DEFAULT 3547
#define BALLOON_BOUNCE_SOUND_FRAMES 30
#define BOWSER_TAIL_FAST_SPIN_SPEED 3584
#define PLAYER_ANIM_CARRY_POSE_FILE (PLAYER_ANIM_CARRY_POSE * PLAYER_ANIM_FILES_PER_ANIM)
#define PLAYER_ANIM_N_CARRY_POSE_FILE (PLAYER_ANIM_N_CARRY_POSE * PLAYER_ANIM_FILES_PER_ANIM)
#define SLEEP_BUBBLE_SHRINK_LAST_FRAME 28
#define SLEEP_BUBBLE_GROW_FIRST_FRAME 36
#define DEBUG_SETTING_RESET_STATE_WORK 0x24c
#define RETURN_ENTRANCE_EX_WARIO_2F 11
#define DOOR_REWARD_STAR_SPAWN_PARAM 111
#define STAR_DOOR_UNLOCK_MESSAGE_ALT 41
#define LINE_CLSN_ACTOR_FLAG_SQUISHES 0x1000000
#define LINE_CLSN_ACTOR_FLAG_SQUISHING_NOW 0x2000000

#define STICK_LOW_DUAL                         1365
#define STICK_HIGH_DUAL                        2730
#define STICK_SCALE_DUAL                       48
#define STICK_LOSPD_DUAL                       16
#define STICK_HISPD_DUAL                       32
#define STICK_FULL_DUAL                        3584
#define JUMBO_STAR_DUST_FRAME_B                141
#define PLAYER_ANIM_VS_END                     114
#define HABATAKE_RETURN_ENTRANCE 14

#define MFLAG_FAR_AWAY 0x10
#define MFLAG_YOSHI_MOUTH_A 0x20000
#define MFLAG_YOSHI_MOUTH_B 0x40000
#define LEVEL_ENTER_FLY_ROLL 10
#define LEVEL_ENTER_PAINTING 11
#define LEVEL_ENTER_FALL_WITH_STAR 15
#define LEVEL_ENTER_JUMP_OUT_SHORT 17
#define PLAYER_RES_KEY_MODELS       0x10
#define PLAYER_RES_POWERUP_MODELS   0x20
#define CAP_FLAG_OTHER_CHAR 0x8000
#define ANIM_SCRIPT_ED_FLY 15
#define QUICKSAND_RUN_LATCHED 0x80
#define TELEPORT_FADE_FRAMES 16
#define PLY_NO_FLOOR_Y 0x80000000
#define ENDLESS_STAIRS_STAR_COUNT              80
#define GROUND_SOUND_SUBMUSIC_A                10
#define GROUND_SOUND_SUBMUSIC_B                11
#define DASH_ANIM_SPEED_STEP                   273
#define MARIO_CAP_KIND_ED_CAP_OFF              0x14
#define MARIO_CAP_KIND_CHANGE                  10
#define MARIO_CAP_KIND_DOOR_REWARD             15
#define PLAYER_HEALTH_FULL                     2176
#define PLAYER_TEXSEQ_VS_FIRST                 17
#define PLAYER_TEXSEQ_END                      25
#define RGB555_R_MASK                          0x1f
#define RGB555_G_MASK                          0x3e0
#define RGB555_B_MASK                          0x7c00
#define CONTROLLER_INPUT_STRIDE                0x18
#define STICK_LOW_SINGLE                       1137
#define STICK_HIGH_SINGLE                      2389
#define STICK_SCALE_SINGLE                     36
#define STICK_LOSPD_SINGLE                     10
#define STICK_HISPD_SINGLE                     21
#define STICK_FULL_SINGLE                      3527
#define PLAYER_OPACITY_MAX                     31
#define EGG_PARAM_COUNT_MASK                   0xf
#define RACE_TIMER_CLOCK_HZ                    33514000
#define PLAYER_HEALTH_UNIT                     256
#define JUMBO_STAR_DUST_FRAME_A                109
#define JUMBO_STAR_VOICE_FRAME_A               119
#define JUMBO_STAR_VOICE_FRAME_B               151
#define FIRST_CAP_SOUND_ID                     42
#define KUPPA_MSG_BGM_FRAMES                   30
#define ANIM_ED_NOD_PARTICLE_FRAME             30
#define PLAYER_ANIM_FILES_PER_ANIM             4
#define PLAYER_ANIM_VS_FIRST                   17
#define ANIM_ED_KISS_THROW_FRAME               69
#define PLY_CRAWL_STEP_FRAME_A                 14
#define PLY_CRAWL_STEP_FRAME_B                 28
#define PLY_FOOTSTEP_FRAME_B                   19
#define ANIM_RETURN_VOICE_FRAME                88
#define ANIM_PUT_CAP_ON_FRAME                  28
#define ANIM_MEGA_GROW_END_FRAME               47
#define ANIM_LUIGI_HANDRUB_FRAME               50
#define ANIM_WARIO_NECK_FRAME                  32
#define ANIM_YOSHI_BOUND_FRAME                 173
#define YOSHI_EAT_TRY_FRAME                    12
#define SQUISH_SCAN_MAX 160
#define SQUISH_FLATTEN_START 32
#define SQUISH_HURT_UNITS 3
#define PLAYER_FALL_DAMAGE_BIG 4
#define PLAYER_FALL_DAMAGE_MEDIUM 2
#define PLY_SHADOW_ALPHA 15
#define FLY_LOOP_PITCH_MAX 256
#define DCC_STUN_HIT 0x10000
#define BALLOON_WOBBLE_LIMIT 256
#define BALLOON_WOBBLE_DAMP 32
#define BALLOON_WOBBLE_PULL 16
#define SWING_FAST_SPIN_SPEED 3993
#define SWING_SLOW_SPIN_SPEED 2048
#define BOWSER_TAIL_IDLE_FRAMES 120
#define THROW_PUT_DOWN_FRAME 13
#define SLIDE_BOUNCE_MIN_NORMAL_Y 4033
#define SLIDE_FALL_STEPS 30
#define FIND_EAT_TARGET_ANGLE DEG(50)
#define PLAYER_ATTACK_HIT_MASK 0x27fe0
#define STAR_DROP_SPAWN_PARAM 16
#define STAR_DROP_SILVER_SPAWN_PARAM 0x110 /* (sm64ds-coop, WP-S 28/12) bit 8 its own (power_star.cpp reads 0x7f, 0xf0 and
                                              0xf only): every console's copy of it (coop_world/dyn.inc) */
#define HURT_WORK_ANIM_MASK 0xf
#define HURT_WORK_VARIANT_MASK 0xf0
#define SLEEP_BUBBLE_POP_FRAME 59
#define SLEEP_BUBBLE_STEP 384
#define SLEEP_BUBBLE_FAST_STEP 768
#define SLEEP_BUBBLE_FAST_FROM 10240
#define SLEEP_BUBBLE_POP_STEP 16
#define TURN_DIVISOR_MAX 16
#define WALK_SOFT_STEP_FRAMES 23
#define WALK_SLOW_SOUND_FRAMES 30
#define BURN_WORK_END 160
#define LEDGE_REACH 64
#define LEDGE_REACH_MEGA 208
#define LEDGE_PROBE_HEIGHT 200
#define LEDGE_PROBE_HEIGHT_MEGA 500
#define LEDGE_TOP_MIN_HEIGHT 100
#define LEDGE_TOP_MIN_HEIGHT_MEGA 400
#define LEDGE_TOP_WINDOW 100
#define SLEEP_VOICE_FRAME 13
#define SWIM_TURN_ACCEL 64
#define DEBUG_SETTING_EGG_FLAG 0x238
#define DEBUG_SETTING_SLOPE_PUSH 0x244
#define DEBUG_SETTING_NO_DAMAGE 0x248
#define SWIM_THROW_RELEASE_FRAME 13
#define LIGHT_BEAM_MIN_STARS 14
#define RETURN_ENTRANCE_KOOPA1_1F 10
#define DOOR_REWARD_STAR_MESSAGE 391
#define STAR_DOOR_UNLOCK_MESSAGE 392
#define LEVEL_ENTRY_EVENT_MESSAGE 375
#define YOSHI_TRAIL_FLAG_AIRBORNE 0x80
#define YOSHI_TRAIL_FLAG_MOVING 0x40
#define SUBMUSIC_A_MUSIC_VOLUME 45
#define SUBMUSIC_A_SUB_VOLUME 40
struct daPly_c;
void coop_player_apply_fx(daPly_c *p);
void coop_native_order(daPly_c *local);
void coop_native_spawn_pos(daPly_c *local, FxVec3 *remote);
void coop_player_publish_fx(daPly_c *p);
int coop_puppet_behavior(daPly_c *p);
int coop_talk_local(daPly_c *p);
void coop_talk_opened(daPly_c *p);
int coop_talk_waiting(daPly_c *p);
int coop_camera_wait(void);
void coop_owl_message(daPly_c *p);
void coop_owl_carry(daPly_c *p);
int coop_input_slot(daPly_c *p, int active);
int coop_player_bounce(daPly_c *other);
void coop_player_note_dust(daPly_c *p);
void coop_player_fwd(daPly_c *target, int ev);
extern "C" int coop_eat_refused(daPly_c *o); /* sm64ds-coop: coop_native.cpp (issue #19) */
void coop_star_exit_level(void); /* exit_level, unless the other's star dance in a session */
void coop_kill_player(void);     /* kill_player, unless the other player's death in a session */
void coop_hit_death_plane(int);   /* hit_death_plane, same */
#ifndef COOP_DEBUG
#define COOP_DEBUG 0
#endif

#include "game/player/ending_flight_path.h"
#include "game/actor/spawn_params.h"
#include "engine/model/model_dual_anim.h"
#include "game/player/player_controls.h"
#include "engine/input/controller_state.h"
#include "engine/display/fader_color.h"
#include "engine/file/shared_file_ref.h"
#include "engine/math/course_random.h"
#include "engine/path/path_cursor.h"
#include "engine/particle/particle_engine.h"
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
#define coop_particle_simple ParticleFx::EffectSystem::new_simple
#define coop_particle_new ParticleFx::EffectSystem::New
#define coop_dust_at coop_dust_mine /* sm64ds-coop (1.4): coop_native's (actor_fixes.inc), ours marked for our copies */
extern "C" void coop_dust_mine(fx32, fx32, fx32);
extern "C" void coop_puff_mine(daPly_c *, int);
#define coop_mega_dive_sound coop_mega_dive_mine /* sm64ds-coop (1.4): coop_native's, ours marked for our copies */
extern "C" void coop_mega_dive_mine(u32, const FxVec3 &);
#define coop_new_bubble coop_bubble_mine /* sm64ds-coop (1.4): coop_native's (actor_fixes.inc), ours marked for our copies */
#define coop_mega_dust_at ParticleFx::mega_running_sliding_dust_at
#define coop_new_fit_water ParticleFx::EffectSystem::new_fit_water
#define coop_new_check_water_ripple ParticleFx::EffectSystem::new_check_water_ripple
#define coop_new_fit_water_raised ParticleFx::EffectSystem::new_fit_water_raised
#define coop_new_check_water ParticleFx::EffectSystem::new_check_water
/* sm64ds-coop (1.4): wbt_interface.cpp's, ours marked for our copies (COOP_FXEV_*): hurt()'s stars, check_water_entry's
   splash, spawn_water_splash's big one, try_enter_wind_carry's flow */
#define coop_hurt_simple coop_hurt_mine
#define coop_new_splash coop_splash_mine
#define coop_new_big_splash coop_dive_mine
#define coop_wind_flow(v) coop_flow_mine(this, v)
void coop_hurt_mine(u32, fx32, fx32, fx32);
void coop_splash_mine(fx32, fx32, fx32);
void coop_dive_mine(fx32, fx32, fx32);
extern "C" void coop_flow_mine(daPly_c *, Vector316f);
#else
#define coop_hurt_simple coop_particle_simple
#define coop_wind_flow(v) spawn_current_flow_particle(v)
#define coop_mega_dive_sound Audio::play_bank0
void *coop_particle_simple(u32, fx32, fx32, fx32); /* sm64ds-coop */
void coop_dust_at(fx32, fx32, fx32);
u32 coop_new_check_water_ripple(u32, u32, fx32, fx32, fx32, const Vector316f *);
u32 coop_new_fit_water_raised(u32, u32, fx32, fx32, fx32, const Vector316f *);
u32 coop_new_fit_water(u32, u32, fx32, fx32, fx32, const Vector316f *);
u32 coop_new_check_water(u32, u32, fx32, fx32, fx32, const Vector316f *);
u32 coop_new_splash(fx32, fx32, fx32);
void coop_new_big_splash(fx32, fx32, fx32);
void coop_mega_dust_at(fx32, fx32, fx32);
int coop_particle_new(u32, u32, fx32, fx32, fx32, const Vector316f *, dPa_c::level_c::callback_c *);
#endif
#include "engine/collision/surface_attributes.h"
#include "engine/collision/terrain_query_ground.h"
#include "engine/collision/terrain_query_ray.h"
#include "engine/collision/terrain_query_actor.h"
#include "audio/sound_player.h"
#include "engine/math/calc.h"
#include "game/camera/camera.h"
void coop_pound_shake(dCamera_c *cam, const FxVec3 *point, int strength); /* sm64ds-coop */
/* sm64ds-coop (mods/extra/coop_two.cpp): the other player's limbs when this
   console does not draw it, and its teleport's screen effects */
void coop_player_anim_bones(dExtAnmModel_c *m);
void coop_player_bone_matrix(ModelParts *mc);
void coop_warp_snap(daPly_c *p);
void coop_warp_bright(daPly_c *p);
void coop_warp_end(daPly_c *p);
void coop_warp_arrows_off(daPly_c *p);
extern "C" void coop_zoom_look(daPly_c *p); /* mods/extra/coop_head.cpp: try_enter_ending_from_zoom, the other player's look pitch */
/* sm64ds-coop (mods/extra/coop_cannon.cpp): the cannon with two players */
extern "C" short coop_cannon_yaw(int no);                          /* get_angle_to_camera; the other's shot pitch */
extern "C" void coop_cannon_fly(dCamera_c *cam, unsigned char no);  /* set_fly_state; our pitch back */
extern "C" void coop_cannon_inside(dCamera_c *cam, unsigned char no); /* set_inside_cannon_state; an aim starts */
extern "C" int coop_cannon_busy(daPly_c *p);                       /* is_flying, or the other inside a cannon here */
extern "C" int coop_cannon_peer_gate(int slot, u8 levelId, s8 areaId); /* coop_is_peer_in_stage; the other's cannon drawn */
#include "engine/save/save_file.h"
#include "game/stage/course_timer.h"
#include "game/actors/item/one_up_logo.h"
#include "game/actors/npc/hoot.h"
#include "game/actors/item/koopa_shell.h"
#include "game/actors/trigger/sound_object.h"
#include "game/actors/enemy/tornado.h"
#include "game/actors/item/yoshi_egg.h"
#include "game/actors/item/key.h"
#include "game/actors/item/power_star.h"
#include "game/scene/scene_base.h"
#include "nitro/fx/fx_types.h"
#include "nitro/gx/gx_2d.h"
#include "nitro/gx/gx_3d_engine.h"
#include "engine/heap/memory_api.h"
#include "msl/msl_core.h"
#include "engine/math/approach.h"
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/fx/fx_trigonometry.h"

/* mwccarm rejects a block-scope extern "C" (declarator expected). These six
 * stay at file scope so the calls emit the plain ROM names. The macro is
 * what the compiler sees as extern "C"; writing that keyword here would
 * raise MatrixStack.h's src/ redeclaration count. Including the header fights
 * this TU's local g_scratch_mtx views. */
#define MTX_C_DECL extern "C"
MTX_C_DECL void MTX_Concat43(const Mat4x3 *, const Mat4x3 *, Mat4x3 *);
MTX_C_DECL void MTX_MultVec43(VecFx32 *, Mat4x3 *, VecFx32 *);
MTX_C_DECL void matrix4_x3_from_translation(Mat4x3 *, int, int, int);
MTX_C_DECL void matrix4_x3_apply_in_place_to_rotation_x(Mat4x3 *, short);
MTX_C_DECL void matrix4_x3_apply_in_place_to_rotation_y(Mat4x3 *, short);
MTX_C_DECL void matrix4_x3_apply_in_place_to_rotation_z(Mat4x3 *, short);
#undef MTX_C_DECL

extern "C" {
int _ffix(int, int);
void update_mega_water_surface_effect(daPly_c *);
int try_grabbed_by_wario(daPly_c *, daPly_c *, int);
void play_land_voice(daPly_c *);
void player_render_mirror_reflection(dExtSimpleModel_c *, FxVec3 *, unsigned int);
void play_yoshi_wake_up_effect(daPly_c *);
}

/* Engine and overlay symbols used here that no header declares yet. Each
 * used to be repeated inside every body that needed it; C linkage keeps
 * the names unmangled, as those body-local copies had it. */
extern "C" {
extern PadInputState g_controller_inputs[];
extern PadSample g_pad_data[];
extern dFdColor_c g_scene_color_fader;
extern int g_sub_sound_id;
extern signed char g_next_sublevel;
extern signed char g_current_area_id;
extern signed char g_last_course_sublevel;
extern u8 g_player_characters[];
extern int g_level_max_y;
extern short g_player_health[];
extern int g_sub_volume;
extern CourseTimer g_race_timer;
extern unsigned char g_msg_box_open;
extern u8 g_return_entrance_id;
extern u8 g_level_clear_screen_active;
extern unsigned char g_game_mode;
extern unsigned char g_num_players;
extern u8 g_local_player_id;
extern u8 g_carried_yoshi_egg_params;
extern u8 g_current_entrance_id;
extern unsigned char g_camera_zoom_unused_flag;
extern unsigned char g_new_star_collected;
extern PadInputState g_controller_inputs[];
extern u8 g_controller_inputs_cnt[];
extern u8 g_session_slot_present[];
extern s32 g_session_state;
extern const u8 s_stuck_in_ground_pop_out_frames[4] = {40, 30, 36, 0};
extern const unsigned char s_character_sound_groups[4] = {48, 49, 50, 51};
extern const unsigned char s_character_voice_groups[4] = {52, 53, 54, 55};
extern const u8 s_eat_success_start_frames[8] = {11, 10, 9, 8, 7, 0, 0, 0};
extern const int s_dive_voices[2] = {NCS_SE_VO_JUMP_SL0, NCS_SE_VO_JUMP_SL1};
extern const s16 s_first_change_messages[4] = {383, 384, 385, 383};
extern const u16 s_first_change_message_frames[4] = {40, 44, 55, 40};
extern const unsigned int s_enter_door_anims[2] = {PLAYER_ANIM_DOOR_PUSH, PLAYER_ANIM_DOOR_PULL};
extern const int s_hurt_voices[2] = {NCS_SE_VO_DAMAGE_S, NCS_SE_VO_DAMAGE_H};
extern const u16 s_character_damage_percents[4] = {150, 150, 80, 200};
extern const int s_slide_kick_voices[2] = {NCS_SE_VO_JUMP_SL0, NCS_SE_VO_JUMP_SL1};
extern const u16 s_first_change_cap_off_frames[2] = {17, 11};
extern const u16 s_first_change_cap_on_frames[2] = {70, 34};
extern const unsigned short s_character_vert_speed_factors[6] = {FX32_CONST(1), FX32_CONST(1), FX32_TRUNC(0.82), FX32_CONST(0.9), FX32_CONST(1), 0};
extern const u8 s_character_change_times[12] = {20, 10, 30, 15, 15, 31, 21, 21, 21, 10, 0, 0};
extern const unsigned short s_character_swim_speed_factors[6] = {FX32_CONST(1), FX32_CONST(1.5), FX32_CONST(0.65), FX32_CONST(0.9), FX32_CONST(1), 0};
extern const int s_on_wall_anims[3] = {PLAYER_ANIM_WALL_WALK_L, PLAYER_ANIM_WALL_WALK_R, PLAYER_ANIM_PUSH};
extern const unsigned short s_character_speed_factors[6] = {FX32_CONST(0.9), FX32_TRUNC(0.8), FX32_CONST(0.75), FX32_TRUNC(0.8), FX32_CONST(0.9), FX32_CONST(1.2)};
extern const int s_crazed_crate_bounce_vert_speeds[3] = {FX32_CONST(45), FX32_CONST(60), FX32_CONST(110)};
extern const int s_crazed_crate_bounce_horz_speeds[3] = {FX32_CONST(36), FX32_CONST(54), FX32_CONST(68)};
extern const int s_punch_kick_voices[3] = {NCS_SE_VO_PUNCH, NCS_SE_VO_PUNCH2, NCS_SE_VO_KICK};
extern const short s_star_count_messages[8] = {376, 377, 378, 379, 380, 381, 382, 0};
extern const int s_dash_voices[4] = {NCS_SE_VO_DASH0, NCS_SE_VO_DASH1, NCS_SE_VO_DASH2, NCS_SE_VO_DASH1};
extern const int s_character_hold_light_speeds[4] = {FX32_CONST(17), FX32_CONST(12), FX32_CONST(30), FX32_CONST(17)};
extern const int s_character_hold_heavy_speeds[4] = {FX32_CONST(4), FX32_CONST(2), FX32_CONST(24), FX32_CONST(4)};
extern const int s_character_water_sink_speeds[4] = {FX32_CONST(1), FX32_TRUNC(0.8), FX32_CONST(1.5), FX32_CONST(0.7)};
extern const int s_character_swim_turn_speeds[4] = {FX32_CONST(1), FX32_CONST(1.2), FX32_CONST(0.7), FX32_CONST(1.2)};
extern const s32 s_floor_push_speeds[4] = {4, 8, 12, 28};
extern const s32 s_current_flow_scales[4] = {FX32_CONST(0.25), FX32_CONST(0.5), FX32_CONST(0.75), FX32_CONST(1.25)};
extern const int s_scale_anim_rates[4] = {256, 512, 384, 768};
extern const unsigned char s_level_enter_kind_by_entrance[20] = {0,  1,  2,  3,  4, 4, 4, 4,  8, 8,
                                                      10, 11, 11, 13, 0, 4, 8, 17, 0, 0};
extern const int s_hold_heavy_anims[6] = {
    PLAYER_ANIM_H_CARRY_START,
    PLAYER_ANIM_CARRY_START,
    PLAYER_ANIM_H_CARRY_WAIT,
    PLAYER_ANIM_CARRY_WAIT,
    PLAYER_ANIM_H_CARRY_WALK,
    PLAYER_ANIM_WALK,
};
extern const short s_event_messages[12] = {397, 398, 399, 400, 401, 403,
                                              352, 353, 355, 360, 369, 371};
extern const unsigned int s_jump_voices[6] = {NCS_SE_VO_JUMP_S0, NCS_SE_VO_JUMP_S1, NCS_SE_VO_JUMP_M0, NCS_SE_VO_JUMP_M1, NCS_SE_VO_JUMP_B0, NCS_SE_VO_JUMP_B1};
extern const unsigned short s_player_vs_player_knockback[18] = {
    0,    FX32_CONST(1.5), FX32_TRUNC(0.8),  FX32_CONST(2), FX32_CONST(1.5), 0,   FX32_TRUNC(0.8), FX32_CONST(2), FX32_CONST(4),
    FX32_CONST(4), 0,    FX32_CONST(4), FX32_TRUNC(0.8),  FX32_TRUNC(0.8),  FX32_TRUNC(0.8), 0,   FX32_CONST(4), FX32_CONST(0.65)};
extern const int s_scale_anim_targets[12] = {2048, 3328, 2176, 3840, 2304, 4096,
                                            1024, 3072, 1536, 3584, 2048, 4096};
extern TexPatternFileRef g_tx_ed_kiss_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_wait_tex_seq_file;
extern TexPatternFileRef g_tx_ed_kiss_to_pose_tex_seq_file;
extern TexPatternFileRef g_l_tx_ed_amazed_tex_seq_file;
extern TexPatternFileRef g_w_tx_ed_amazed_tex_seq_file;
extern TexPatternFileRef g_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_l_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_w_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_y_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_l_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_w_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_y_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_w_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_y_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_l_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_w_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_y_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_l_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_w_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_y_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_l_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_y_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_l_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_y_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_l_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_w_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_y_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_tx_wait_tex_seq_file;
extern AnimationFileRef g_carry_pose_animation_file;
extern AnimationFileRef g_w_carry_pose_animation_file;
extern AnimationFileRef g_carry_walk_animation_file;
extern AnimationFileRef g_carry_wait_animation_file;
extern AnimationFileRef g_w_carry_wait_animation_file;
extern AnimationFileRef g_ride_animation_file;
extern AnimationFileRef g_ride_start_animation_file;
extern AnimationFileRef g_brake_animation_file;
extern AnimationFileRef g_brend_animation_file;
extern AnimationFileRef g_attack1_animation_file;
extern AnimationFileRef g_attack2_animation_file;
extern AnimationFileRef g_attack3_animation_file;
extern AnimationFileRef g_hipsr_animation_file;
extern AnimationFileRef g_hipat_animation_file;
extern AnimationFileRef g_hiped_animation_file;
extern AnimationFileRef g_lost_animation_file;
extern AnimationFileRef g_run_animation_file;
extern AnimationFileRef g_l_run_animation_file;
extern AnimationFileRef g_w_run_animation_file;
extern AnimationFileRef g_y_run_animation_file;
extern AnimationFileRef g_sldct_animation_file;
extern AnimationFileRef g_slip_animation_file;
extern AnimationFileRef g_sliped_animation_file;
extern AnimationFileRef g_slpbk_animation_file;
extern AnimationFileRef g_slpla_animation_file;
extern AnimationFileRef g_trned_animation_file;
extern AnimationFileRef g_turn_animation_file;
extern AnimationFileRef g_wait_animation_file;
extern AnimationFileRef g_l_wait_animation_file;
extern AnimationFileRef g_w_wait_animation_file;
extern AnimationFileRef g_y_wait_animation_file;
extern AnimationFileRef g_walk_animation_file;
extern AnimationFileRef g_l_walk_animation_file;
extern AnimationFileRef g_w_walk_animation_file;
extern AnimationFileRef g_y_walk_animation_file;
extern AnimationFileRef g_fly_pose_animation_file;
extern AnimationFileRef g_jump_to_fly_animation_file;
extern AnimationFileRef g_roll_jump_animation_file;
extern AnimationFileRef g_roll_jump_end_animation_file;
extern AnimationFileRef g_tjmp1_animation_file;
extern AnimationFileRef g_tjmp2_animation_file;
extern AnimationFileRef g2_jmp1_animation_file;
extern AnimationFileRef g2_jmp2_animation_file;
extern AnimationFileRef g2_jmped_animation_file;
extern AnimationFileRef g_jmped_animation_file;
extern AnimationFileRef g_jump_animation_file;
extern AnimationFileRef g_land_animation_file;
extern AnimationFileRef g_laend_animation_file;
extern AnimationFileRef g_roll_animation_file;
extern AnimationFileRef g_monkey_wait_l_animation_file;
extern AnimationFileRef g_monkey_wait_r_animation_file;
extern AnimationFileRef g_monkey_l_to_r_animation_file;
extern AnimationFileRef g_monkey_r_to_l_animation_file;
extern AnimationFileRef g_monkey_start_animation_file;
extern AnimationFileRef g_wall_walk_l_animation_file;
extern AnimationFileRef g_wall_walk_r_animation_file;
extern AnimationFileRef g_wall_wait_animation_file;
extern AnimationFileRef g_spin_jump_animation_file;
extern AnimationFileRef g_spin_jump_end_animation_file;
extern AnimationFileRef g_soft_step_animation_file;
extern AnimationFileRef g_crawl_end_animation_file;
extern AnimationFileRef g_crawl_animation_file;
extern AnimationFileRef g_crawl_start_animation_file;
extern AnimationFileRef g_push_animation_file;
extern AnimationFileRef g_sliding_kick_end_animation_file;
extern AnimationFileRef g_sliding_kick_animation_file;
extern AnimationFileRef g_roll_kick_animation_file;
extern AnimationFileRef g_sfbdn_animation_file;
extern AnimationFileRef g_sffdn_animation_file;
extern AnimationFileRef g_puton_cap_animation_file;
extern AnimationFileRef g_y_eat_animation_file;
extern AnimationFileRef g_w_gswing_start_animation_file;
extern AnimationFileRef g_y_eat_out_animation_file;
extern AnimationFileRef g_w_gswing_pose_animation_file;
extern AnimationFileRef g_y_eat_fail_animation_file;
extern AnimationFileRef g_w_gswing_throw_animation_file;
extern AnimationFileRef g_y_eat_success_animation_file;
extern AnimationFileRef g_w_gswing_end_animation_file;
extern AnimationFileRef g_y_lay_egg_animation_file;
extern AnimationFileRef g_struggle_animation_file;
extern AnimationFileRef g_shoot_to_fly_animation_file;
extern AnimationFileRef g_shoot_animation_file;
extern AnimationFileRef g_sdrop_leg_animation_file;
extern AnimationFileRef g_sdrop_leg_wait_animation_file;
extern AnimationFileRef g_sdrop_leg_end_animation_file;
extern AnimationFileRef g_sdrop_hip_end_animation_file;
extern AnimationFileRef g_sdrop_hip_animation_file;
extern AnimationFileRef g_sdrop_hip_wait_animation_file;
extern AnimationFileRef g_sdrop_head_end_animation_file;
extern AnimationFileRef g_sdrop_head_wait_animation_file;
extern AnimationFileRef g_sdrop_head_animation_file;
extern AnimationFileRef g_sdrop_wait_animation_file;
extern AnimationFileRef g_sdrop_walk_animation_file;
extern AnimationFileRef g_p_koopa_throw_animation_file;
extern AnimationFileRef g_p_koopa_h_wait_animation_file;
extern AnimationFileRef g_p_koopa_hold_animation_file;
extern AnimationFileRef g_fall_sand_animation_file;
extern AnimationFileRef g_swim_die_animation_file;
extern AnimationFileRef g_drown_die_animation_file;
extern AnimationFileRef g_return_star_animation_file;
extern AnimationFileRef g_n_carry_start_animation_file;
extern AnimationFileRef g_n_carry_wait_animation_file;
extern AnimationFileRef g_n_carry_walk_animation_file;
extern AnimationFileRef g_n_carry_pose_animation_file;
extern AnimationFileRef g_n_carry_put_animation_file;
extern AnimationFileRef g_n_carry_lost_animation_file;
extern AnimationFileRef g_door_push_animation_file;
extern AnimationFileRef g_door_pull_animation_file;
extern AnimationFileRef g_h_carry_start_animation_file;
extern AnimationFileRef g_h_carry_walk_animation_file;
extern AnimationFileRef g_h_carry_wait_animation_file;
extern AnimationFileRef g_h_carry_throw_animation_file;
extern AnimationFileRef g_star_open_animation_file;
extern AnimationFileRef g_key_open_animation_file;
extern AnimationFileRef g_key_get_animation_file;
extern AnimationFileRef g_w_key_get_animation_file;
extern AnimationFileRef g_cold_wait_start_animation_file;
extern AnimationFileRef g_cold_wait_animation_file;
extern AnimationFileRef g_cold_wait_end_animation_file;
extern AnimationFileRef g_puton_t_cap_animation_file;
extern AnimationFileRef g_first_change_animation_file;
extern AnimationFileRef g_l_first_change_animation_file;
extern AnimationFileRef g_w_first_change_animation_file;
extern AnimationFileRef g_scale_up_animation_file;
extern AnimationFileRef g_su_jump_end_animation_file;
extern AnimationFileRef g_su_jump_animation_file;
extern AnimationFileRef g_su_walk_end_animation_file;
extern AnimationFileRef g_su_walk_animation_file;
extern AnimationFileRef g_su_walk_start_animation_file;
extern AnimationFileRef g_su_wait_animation_file;
extern AnimationFileRef g_su_hiped_animation_file;
extern AnimationFileRef g_su_hipat_animation_file;
extern AnimationFileRef g_su_hipsr_animation_file;
extern AnimationFileRef g_su_run_animation_file;
extern AnimationFileRef g_return_nocap_animation_file;
extern AnimationFileRef g_swim_animation_file;
extern AnimationFileRef g_swim_in_animation_file;
extern AnimationFileRef g_swim_wait_animation_file;
extern AnimationFileRef g_paddle1_animation_file;
extern AnimationFileRef g_paddle2_animation_file;
extern AnimationFileRef g_paddle_end_animation_file;
extern AnimationFileRef g_swim_star_get_animation_file;
extern AnimationFileRef g_swim_damage_animation_file;
extern AnimationFileRef g_swim_attack_animation_file;
extern AnimationFileRef g_swim_carry_animation_file;
extern AnimationFileRef g_paddle_carry_animation_file;
extern AnimationFileRef g_swim_throw_animation_file;
extern AnimationFileRef g_op_go_animation_file;
extern AnimationFileRef g_l_op_nod_animation_file;
extern AnimationFileRef g_w_op_nod_animation_file;
extern AnimationFileRef g_y_op_lie_to_sit_animation_file;
extern AnimationFileRef g_op_wait_animation_file;
extern AnimationFileRef g_y_op_sit_to_stand_animation_file;
extern AnimationFileRef g_y_op_sit_wait_animation_file;
extern AnimationFileRef g_l_op_turn_animation_file;
extern AnimationFileRef g_w_op_turn_animation_file;
extern AnimationFileRef g_y_op_stand_wait_animation_file;
extern AnimationFileRef g_l_op_look_wario_animation_file;
extern AnimationFileRef g_w_op_look_luigi_animation_file;
extern AnimationFileRef g_w_op_point_animation_file;
extern AnimationFileRef g_ed_wait_animation_file;
extern AnimationFileRef g_l_ed_wait_animation_file;
extern AnimationFileRef g_w_ed_wait_animation_file;
extern AnimationFileRef g_y_ed_wait_animation_file;
extern AnimationFileRef g_ed_kiss_wait_animation_file;
extern AnimationFileRef g_ed_kiss_to_pose_animation_file;
extern AnimationFileRef g_l_ed_amazed_animation_file;
extern AnimationFileRef g_w_ed_amazed_wair_animation_file;
extern AnimationFileRef g_y_ed_shy_wait_animation_file;
extern AnimationFileRef g_e_down_animation_file;
extern AnimationFileRef g_shf_die_animation_file;
extern AnimationFileRef g_s_die_animation_file;
extern AnimationFileRef g_gas_wait_animation_file;
extern AnimationFileRef g_gas_die_animation_file;
extern AnimationFileRef g_fall_die_animation_file;
extern AnimationFileRef g_lie_end_animation_file;
extern AnimationFileRef g_l_lie_end_animation_file;
extern AnimationFileRef g_w_lie_end_animation_file;
extern AnimationFileRef g_y_lie_end_animation_file;
extern AnimationFileRef g_lie_wait_animation_file;
extern AnimationFileRef g_l_lie_wait_animation_file;
extern AnimationFileRef g_w_lie_wait_animation_file;
extern AnimationFileRef g_y_lie_wait_animation_file;
extern AnimationFileRef g_sleep_to_lie_animation_file;
extern AnimationFileRef g_l_sleep_to_lie_animation_file;
extern AnimationFileRef g_w_sleep_to_lie_animation_file;
extern AnimationFileRef g_y_sleep_to_lie_animation_file;
extern AnimationFileRef g_sleep_end_animation_file;
extern AnimationFileRef g_l_sleep_end_animation_file;
extern AnimationFileRef g_w_sleep_end_animation_file;
extern AnimationFileRef g_y_sleep_end_animation_file;
extern AnimationFileRef g_sleep_wait_animation_file;
extern AnimationFileRef g_l_sleep_wait_animation_file;
extern AnimationFileRef g_w_sleep_wait_animation_file;
extern AnimationFileRef g_y_sleep_wait_animation_file;
extern AnimationFileRef g_sleep_start_animation_file;
extern AnimationFileRef g_l_sleep_start_animation_file;
extern AnimationFileRef g_w_sleep_start_animation_file;
extern AnimationFileRef g_y_sleep_start_animation_file;
extern AnimationFileRef g_damage_start_animation_file;
extern AnimationFileRef g_damage_wait_animation_file;
extern AnimationFileRef g_return_down_animation_file;
extern AnimationFileRef g_e_shock_animation_file;
extern AnimationFileRef g_sdown_animation_file;
extern AnimationFileRef g_bkdwn_animation_file;
extern AnimationFileRef g_shfdn_animation_file;
extern AnimationFileRef g_jfdwn_animation_file;
extern AnimationFileRef g_firejmp_animation_file;
extern AnimationFileRef g_fjpend_animation_file;
extern AnimationFileRef g_carry_lost_animation_file;
extern AnimationFileRef g_w_carry_lost_animation_file;
extern AnimationFileRef g_star_get_animation_file;
extern AnimationFileRef g_broad_jump_animation_file;
extern AnimationFileRef g_broad_jump_end_animation_file;
extern AnimationFileRef g_handstand_jump_animation_file;
extern AnimationFileRef g_handstand_wait_animation_file;
extern AnimationFileRef g_handstand_start_animation_file;
extern AnimationFileRef g_handstand_end_animation_file;
extern AnimationFileRef g_hang_jump_up_animation_file;
extern AnimationFileRef g_hang_wait_animation_file;
extern AnimationFileRef g_hang_start_animation_file;
extern AnimationFileRef g_hang_up_animation_file;
extern AnimationFileRef g_tree_climb_animation_file;
extern AnimationFileRef g_tree_pose_animation_file;
extern AnimationFileRef g_tree_wait_animation_file;
extern AnimationFileRef g_tree_start_animation_file;
extern AnimationFileRef g_wjmp_animation_file;
extern AnimationFileRef g_wsld_animation_file;
extern AnimationFileRef g_back_jump_animation_file;
extern AnimationFileRef g_back_jump_end_animation_file;
extern AnimationFileRef g_squat_wait_animation_file;
extern AnimationFileRef g_squat_start_animation_file;
extern AnimationFileRef g_squat_end_animation_file;
extern AnimationFileRef g_carry_start_animation_file;
extern AnimationFileRef g_w_carry_start_animation_file;
extern AnimationFileRef g_carry_throw_animation_file;
extern AnimationFileRef g_w_carry_throw_animation_file;
extern SharedFileRef *const g_player_tex_seq_files[100] = {
    &g_tx_ed_kiss_wait_tex_seq_file, &g_l_tx_wait_tex_seq_file, &g_w_tx_wait_tex_seq_file, &g_y_tx_wait_tex_seq_file,
    &g_tx_ed_kiss_to_pose_tex_seq_file, &g_l_tx_ed_amazed_tex_seq_file, &g_w_tx_ed_amazed_tex_seq_file, &g_y_tx_wait_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_gas_wait_tex_seq_file, &g_l_tx_gas_wait_tex_seq_file, &g_w_tx_gas_wait_tex_seq_file, &g_y_tx_gas_wait_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_lie_end_tex_seq_file, &g_l_tx_lie_end_tex_seq_file, &g_w_tx_lie_end_tex_seq_file, &g_y_tx_lie_end_tex_seq_file,
    &g_tx_lie_wait_tex_seq_file, &g_l_tx_lie_wait_tex_seq_file, &g_w_tx_lie_wait_tex_seq_file, &g_y_tx_lie_wait_tex_seq_file,
    &g_tx_sleep_to_lie_tex_seq_file, &g_l_tx_sleep_to_lie_tex_seq_file, &g_w_tx_sleep_to_lie_tex_seq_file, &g_y_tx_sleep_to_lie_tex_seq_file,
    &g_tx_sleep_end_tex_seq_file, &g_l_tx_sleep_end_tex_seq_file, &g_w_tx_sleep_end_tex_seq_file, &g_y_tx_sleep_end_tex_seq_file,
    &g_tx_sleep_wait_tex_seq_file, &g_l_tx_sleep_wait_tex_seq_file, &g_w_tx_sleep_wait_tex_seq_file, &g_y_tx_sleep_wait_tex_seq_file,
    &g_tx_sleep_start_tex_seq_file, &g_l_tx_sleep_start_tex_seq_file, &g_w_tx_sleep_start_tex_seq_file, &g_y_tx_sleep_start_tex_seq_file,
    &g_tx_damage_start_tex_seq_file, &g_l_tx_damage_start_tex_seq_file, &g_w_tx_damage_start_tex_seq_file, &g_y_tx_damage_start_tex_seq_file,
    &g_tx_damage_wait_tex_seq_file, &g_l_tx_damage_wait_tex_seq_file, &g_w_tx_damage_wait_tex_seq_file, &g_y_tx_damage_wait_tex_seq_file,
    &g_tx_return_down_tex_seq_file, &g_l_tx_return_down_tex_seq_file, &g_w_tx_return_down_tex_seq_file, &g_y_tx_return_down_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_sdown_tex_seq_file, &g_l_tx_sdown_tex_seq_file, &g_w_tx_sdown_tex_seq_file, &g_y_tx_sdown_tex_seq_file,
    &g_tx_bkdwn_tex_seq_file, &g_l_tx_bkdwn_tex_seq_file, &g_w_tx_bkdwn_tex_seq_file, &g_y_tx_bkdwn_tex_seq_file,
    &g_tx_sdown_tex_seq_file, &g_l_tx_sdown_tex_seq_file, &g_w_tx_sdown_tex_seq_file, &g_y_tx_sdown_tex_seq_file,
    &g_tx_jfdwn_tex_seq_file, &g_l_tx_jfdwn_tex_seq_file, &g_w_tx_jfdwn_tex_seq_file, &g_y_tx_jfdwn_tex_seq_file,
    &g_tx_firejmp_tex_seq_file, &g_l_tx_firejmp_tex_seq_file, &g_w_tx_firejmp_tex_seq_file, &g_y_tx_firejmp_tex_seq_file,
    &g_tx_fjpend_tex_seq_file, &g_l_tx_fjpend_tex_seq_file, &g_w_tx_fjpend_tex_seq_file, &g_y_tx_fjpend_tex_seq_file,
    &g_tx_wait_tex_seq_file, &g_l_tx_wait_tex_seq_file, &g_w_tx_wait_tex_seq_file, &g_y_tx_wait_tex_seq_file};
extern AnimationFileRef *const g_player_char_anim_files[540] = {
    &g_carry_pose_animation_file,         &g_carry_pose_animation_file,         &g_w_carry_pose_animation_file,
    &g_carry_pose_animation_file,         &g_carry_walk_animation_file,         &g_carry_walk_animation_file,
    &g_carry_walk_animation_file,         &g_carry_walk_animation_file,         &g_carry_wait_animation_file,
    &g_carry_wait_animation_file,         &g_w_carry_wait_animation_file,         &g_carry_wait_animation_file,
    &g_ride_animation_file,         &g_ride_animation_file,         &g_ride_animation_file,
    &g_ride_animation_file,         &g_ride_start_animation_file,         &g_ride_start_animation_file,
    &g_ride_start_animation_file,         &g_ride_start_animation_file,         &g_brake_animation_file,
    &g_brake_animation_file,         &g_brake_animation_file,         &g_brake_animation_file,
    &g_brend_animation_file,         &g_brend_animation_file,         &g_brend_animation_file,
    &g_brend_animation_file,         &g_attack1_animation_file,         &g_attack1_animation_file,
    &g_attack1_animation_file,         &g_attack1_animation_file,         &g_attack2_animation_file,
    &g_attack2_animation_file,         &g_attack2_animation_file,         &g_attack2_animation_file,
    &g_attack3_animation_file,         &g_attack3_animation_file,         &g_attack3_animation_file,
    &g_attack3_animation_file,         &g_hipsr_animation_file,         &g_hipsr_animation_file,
    &g_hipsr_animation_file,         &g_hipsr_animation_file,         &g_hipat_animation_file,
    &g_hipat_animation_file,         &g_hipat_animation_file,         &g_hipat_animation_file,
    &g_hiped_animation_file,         &g_hiped_animation_file,         &g_hiped_animation_file,
    &g_hiped_animation_file,         &g_lost_animation_file,         &g_lost_animation_file,
    &g_lost_animation_file,         &g_lost_animation_file,         &g_run_animation_file,
    &g_l_run_animation_file,         &g_w_run_animation_file,         &g_y_run_animation_file,
    &g_sldct_animation_file,         &g_sldct_animation_file,         &g_sldct_animation_file,
    &g_sldct_animation_file,         &g_slip_animation_file,         &g_slip_animation_file,
    &g_slip_animation_file,         &g_slip_animation_file,         &g_sliped_animation_file,
    &g_sliped_animation_file,         &g_sliped_animation_file,         &g_sliped_animation_file,
    &g_slpbk_animation_file,         &g_slpbk_animation_file,         &g_slpbk_animation_file,
    &g_slpbk_animation_file,         &g_slpla_animation_file,         &g_slpla_animation_file,
    &g_slpla_animation_file,         &g_slpla_animation_file,         &g_trned_animation_file,
    &g_trned_animation_file,         &g_trned_animation_file,         &g_trned_animation_file,
    &g_turn_animation_file,         &g_turn_animation_file,         &g_turn_animation_file,
    &g_turn_animation_file,         &g_wait_animation_file,         &g_l_wait_animation_file,
    &g_w_wait_animation_file,         &g_y_wait_animation_file,         &g_walk_animation_file,
    &g_l_walk_animation_file,         &g_w_walk_animation_file,         &g_y_walk_animation_file,
    &g_fly_pose_animation_file,         &g_fly_pose_animation_file,         &g_fly_pose_animation_file,
    &g_fly_pose_animation_file,         &g_jump_to_fly_animation_file,         &g_jump_to_fly_animation_file,
    &g_jump_to_fly_animation_file,         &g_jump_to_fly_animation_file,         &g_roll_jump_animation_file,
    &g_roll_jump_animation_file,         &g_roll_jump_animation_file,         &g_roll_jump_animation_file,
    &g_roll_jump_end_animation_file,         &g_roll_jump_end_animation_file,         &g_roll_jump_end_animation_file,
    &g_roll_jump_end_animation_file,         &g_tjmp1_animation_file,         &g_tjmp1_animation_file,
    &g_tjmp1_animation_file,         &g_tjmp1_animation_file,         &g_tjmp2_animation_file,
    &g_tjmp2_animation_file,         &g_tjmp2_animation_file,         &g_tjmp2_animation_file,
    &g2_jmp1_animation_file,         &g2_jmp1_animation_file,         &g2_jmp1_animation_file,
    &g2_jmp1_animation_file,         &g2_jmp2_animation_file,         &g2_jmp2_animation_file,
    &g2_jmp2_animation_file,         &g2_jmp2_animation_file,         &g2_jmped_animation_file,
    &g2_jmped_animation_file,         &g2_jmped_animation_file,         &g2_jmped_animation_file,
    &g_jmped_animation_file,         &g_jmped_animation_file,         &g_jmped_animation_file,
    &g_jmped_animation_file,         &g_jump_animation_file,         &g_jump_animation_file,
    &g_jump_animation_file,         &g_jump_animation_file,         &g_land_animation_file,
    &g_land_animation_file,         &g_land_animation_file,         &g_land_animation_file,
    &g_laend_animation_file,         &g_laend_animation_file,         &g_laend_animation_file,
    &g_laend_animation_file,         &g_roll_animation_file,         &g_roll_animation_file,
    &g_roll_animation_file,         &g_roll_animation_file,         &g_monkey_wait_l_animation_file,
    &g_monkey_wait_l_animation_file,         &g_monkey_wait_l_animation_file,         &g_monkey_wait_l_animation_file,
    &g_monkey_wait_r_animation_file,         &g_monkey_wait_r_animation_file,         &g_monkey_wait_r_animation_file,
    &g_monkey_wait_r_animation_file,         &g_monkey_l_to_r_animation_file,         &g_monkey_l_to_r_animation_file,
    &g_monkey_l_to_r_animation_file,         &g_monkey_l_to_r_animation_file,         &g_monkey_r_to_l_animation_file,
    &g_monkey_r_to_l_animation_file,         &g_monkey_r_to_l_animation_file,         &g_monkey_r_to_l_animation_file,
    &g_monkey_start_animation_file,         &g_monkey_start_animation_file,         &g_monkey_start_animation_file,
    &g_monkey_start_animation_file,         &g_wall_walk_l_animation_file,         &g_wall_walk_l_animation_file,
    &g_wall_walk_l_animation_file,         &g_wall_walk_l_animation_file,         &g_wall_walk_r_animation_file,
    &g_wall_walk_r_animation_file,         &g_wall_walk_r_animation_file,         &g_wall_walk_r_animation_file,
    &g_wall_wait_animation_file,         &g_wall_wait_animation_file,         &g_wall_wait_animation_file,
    &g_wall_wait_animation_file,         &g_spin_jump_animation_file,         &g_spin_jump_animation_file,
    &g_spin_jump_animation_file,         &g_spin_jump_animation_file,         &g_spin_jump_end_animation_file,
    &g_spin_jump_end_animation_file,         &g_spin_jump_end_animation_file,         &g_spin_jump_end_animation_file,
    &g_soft_step_animation_file,         &g_soft_step_animation_file,         &g_soft_step_animation_file,
    &g_soft_step_animation_file,         &g_crawl_end_animation_file,         &g_crawl_end_animation_file,
    &g_crawl_end_animation_file,         &g_crawl_end_animation_file,         &g_crawl_animation_file,
    &g_crawl_animation_file,         &g_crawl_animation_file,         &g_crawl_animation_file,
    &g_crawl_start_animation_file,         &g_crawl_start_animation_file,         &g_crawl_start_animation_file,
    &g_crawl_start_animation_file,         &g_push_animation_file,         &g_push_animation_file,
    &g_push_animation_file,         &g_push_animation_file,         &g_sliding_kick_end_animation_file,
    &g_sliding_kick_end_animation_file,         &g_sliding_kick_end_animation_file,         &g_sliding_kick_end_animation_file,
    &g_sliding_kick_animation_file,         &g_sliding_kick_animation_file,         &g_sliding_kick_animation_file,
    &g_sliding_kick_animation_file,         &g_roll_kick_animation_file,         &g_roll_kick_animation_file,
    &g_roll_kick_animation_file,         &g_roll_kick_animation_file,         &g_sfbdn_animation_file,
    &g_sfbdn_animation_file,         &g_sfbdn_animation_file,         &g_sfbdn_animation_file,
    &g_sffdn_animation_file,         &g_sffdn_animation_file,         &g_sffdn_animation_file,
    &g_sffdn_animation_file,         &g_puton_cap_animation_file,         &g_puton_cap_animation_file,
    &g_puton_cap_animation_file,         &g_puton_cap_animation_file,         &g_y_eat_animation_file,
    &g_y_eat_animation_file,         &g_w_gswing_start_animation_file,         &g_y_eat_animation_file,
    &g_y_eat_out_animation_file,         &g_y_eat_out_animation_file,         &g_w_gswing_pose_animation_file,
    &g_y_eat_out_animation_file,         &g_y_eat_fail_animation_file,         &g_y_eat_fail_animation_file,
    &g_w_gswing_throw_animation_file,         &g_y_eat_fail_animation_file,         &g_y_eat_success_animation_file,
    &g_y_eat_success_animation_file,         &g_w_gswing_end_animation_file,         &g_y_eat_success_animation_file,
    &g_y_lay_egg_animation_file,         &g_y_lay_egg_animation_file,         &g_y_lay_egg_animation_file,
    &g_y_lay_egg_animation_file,         &g_struggle_animation_file,         &g_struggle_animation_file,
    &g_struggle_animation_file,         &g_struggle_animation_file,         &g_shoot_to_fly_animation_file,
    &g_shoot_to_fly_animation_file,    &g_shoot_to_fly_animation_file,    &g_shoot_to_fly_animation_file,
    &g_shoot_animation_file,         &g_shoot_animation_file,         &g_shoot_animation_file,
    &g_shoot_animation_file,         &g_sdrop_leg_animation_file,      &g_sdrop_leg_animation_file,
    &g_sdrop_leg_animation_file,      &g_sdrop_leg_animation_file,      &g_sdrop_leg_wait_animation_file,
    &g_sdrop_leg_wait_animation_file,  &g_sdrop_leg_wait_animation_file,  &g_sdrop_leg_wait_animation_file,
    &g_sdrop_leg_end_animation_file,   &g_sdrop_leg_end_animation_file,   &g_sdrop_leg_end_animation_file,
    &g_sdrop_leg_end_animation_file,   &g_sdrop_hip_end_animation_file,   &g_sdrop_hip_end_animation_file,
    &g_sdrop_hip_end_animation_file,   &g_sdrop_hip_end_animation_file,   &g_sdrop_hip_animation_file,
    &g_sdrop_hip_animation_file,      &g_sdrop_hip_animation_file,      &g_sdrop_hip_animation_file,
    &g_sdrop_hip_wait_animation_file,  &g_sdrop_hip_wait_animation_file,  &g_sdrop_hip_wait_animation_file,
    &g_sdrop_hip_wait_animation_file,  &g_sdrop_head_end_animation_file,  &g_sdrop_head_end_animation_file,
    &g_sdrop_head_end_animation_file,  &g_sdrop_head_end_animation_file,  &g_sdrop_head_wait_animation_file,
    &g_sdrop_head_wait_animation_file, &g_sdrop_head_wait_animation_file, &g_sdrop_head_wait_animation_file,
    &g_sdrop_head_animation_file,     &g_sdrop_head_animation_file,     &g_sdrop_head_animation_file,
    &g_sdrop_head_animation_file,     &g_sdrop_wait_animation_file,     &g_sdrop_wait_animation_file,
    &g_sdrop_wait_animation_file,     &g_sdrop_wait_animation_file,     &g_sdrop_walk_animation_file,
    &g_sdrop_walk_animation_file,     &g_sdrop_walk_animation_file,     &g_sdrop_walk_animation_file,
    &g_p_koopa_throw_animation_file,   &g_p_koopa_throw_animation_file,   &g_p_koopa_throw_animation_file,
    &g_p_koopa_throw_animation_file,   &g_p_koopa_h_wait_animation_file,   &g_p_koopa_h_wait_animation_file,
    &g_p_koopa_h_wait_animation_file,   &g_p_koopa_h_wait_animation_file,   &g_p_koopa_hold_animation_file,
    &g_p_koopa_hold_animation_file,    &g_p_koopa_hold_animation_file,    &g_p_koopa_hold_animation_file,
    &g_fall_sand_animation_file,      &g_fall_sand_animation_file,      &g_fall_sand_animation_file,
    &g_fall_sand_animation_file,      &g_swim_die_animation_file,       &g_swim_die_animation_file,
    &g_swim_die_animation_file,       &g_swim_die_animation_file,       &g_drown_die_animation_file,
    &g_drown_die_animation_file,      &g_drown_die_animation_file,      &g_drown_die_animation_file,
    &g_return_star_animation_file,    &g_return_star_animation_file,    &g_return_star_animation_file,
    &g_return_star_animation_file,    &g_n_carry_start_animation_file,   &g_n_carry_start_animation_file,
    &g_n_carry_start_animation_file,   &g_n_carry_start_animation_file,   &g_n_carry_wait_animation_file,
    &g_n_carry_wait_animation_file,    &g_n_carry_wait_animation_file,    &g_n_carry_wait_animation_file,
    &g_n_carry_walk_animation_file,    &g_n_carry_walk_animation_file,    &g_n_carry_walk_animation_file,
    &g_n_carry_walk_animation_file,    &g_n_carry_pose_animation_file,    &g_n_carry_pose_animation_file,
    &g_n_carry_pose_animation_file,    &g_n_carry_pose_animation_file,    &g_n_carry_put_animation_file,
    &g_n_carry_put_animation_file,     &g_n_carry_put_animation_file,     &g_n_carry_put_animation_file,
    &g_n_carry_lost_animation_file,    &g_n_carry_lost_animation_file,    &g_n_carry_lost_animation_file,
    &g_n_carry_lost_animation_file,    &g_door_push_animation_file,      &g_door_push_animation_file,
    &g_door_push_animation_file,      &g_door_push_animation_file,      &g_door_pull_animation_file,
    &g_door_pull_animation_file,      &g_door_pull_animation_file,      &g_door_pull_animation_file,
    &g_h_carry_start_animation_file,   &g_h_carry_start_animation_file,   &g_h_carry_start_animation_file,
    &g_h_carry_start_animation_file,   &g_h_carry_walk_animation_file,    &g_h_carry_walk_animation_file,
    &g_h_carry_walk_animation_file,    &g_h_carry_walk_animation_file,    &g_h_carry_wait_animation_file,
    &g_h_carry_wait_animation_file,    &g_h_carry_wait_animation_file,    &g_h_carry_wait_animation_file,
    &g_h_carry_throw_animation_file,   &g_h_carry_throw_animation_file,   &g_h_carry_throw_animation_file,
    &g_h_carry_throw_animation_file,   &g_star_open_animation_file,      &g_star_open_animation_file,
    &g_star_open_animation_file,      &g_star_open_animation_file,      &g_key_open_animation_file,
    &g_key_open_animation_file,       &g_key_open_animation_file,       &g_key_open_animation_file,
    &g_key_get_animation_file,        &g_key_get_animation_file,        &g_key_get_animation_file,
    &g_w_key_get_animation_file,       &g_cold_wait_start_animation_file, &g_cold_wait_start_animation_file,
    &g_cold_wait_start_animation_file, &g_cold_wait_start_animation_file, &g_cold_wait_animation_file,
    &g_cold_wait_animation_file,      &g_cold_wait_animation_file,      &g_cold_wait_animation_file,
    &g_cold_wait_end_animation_file,   &g_cold_wait_end_animation_file,   &g_cold_wait_end_animation_file,
    &g_cold_wait_end_animation_file,   &g_puton_t_cap_animation_file,     &g_puton_t_cap_animation_file,
    &g_puton_t_cap_animation_file,     &g_puton_t_cap_animation_file,     &g_first_change_animation_file,
    &g_l_first_change_animation_file,  &g_w_first_change_animation_file,  &g_first_change_animation_file,
    &g_scale_up_animation_file,       &g_scale_up_animation_file,       &g_scale_up_animation_file,
    &g_scale_up_animation_file,       &g_su_jump_end_animation_file,     &g_su_jump_end_animation_file,
    &g_su_jump_end_animation_file,     &g_su_jump_end_animation_file,     &g_su_jump_animation_file,
    &g_su_jump_animation_file,        &g_su_jump_animation_file,        &g_su_jump_animation_file,
    &g_su_walk_end_animation_file,     &g_su_walk_end_animation_file,     &g_su_walk_end_animation_file,
    &g_su_walk_end_animation_file,     &g_su_walk_animation_file,        &g_su_walk_animation_file,
    &g_su_walk_animation_file,        &g_su_walk_animation_file,        &g_su_walk_start_animation_file,
    &g_su_walk_start_animation_file,   &g_su_walk_start_animation_file,   &g_su_walk_start_animation_file,
    &g_su_wait_animation_file,        &g_su_wait_animation_file,        &g_su_wait_animation_file,
    &g_su_wait_animation_file,        &g_su_hiped_animation_file,       &g_su_hiped_animation_file,
    &g_su_hiped_animation_file,       &g_su_hiped_animation_file,       &g_su_hipat_animation_file,
    &g_su_hipat_animation_file,       &g_su_hipat_animation_file,       &g_su_hipat_animation_file,
    &g_su_hipsr_animation_file,       &g_su_hipsr_animation_file,       &g_su_hipsr_animation_file,
    &g_su_hipsr_animation_file,       &g_su_run_animation_file,         &g_su_run_animation_file,
    &g_su_run_animation_file,         &g_su_run_animation_file,         &g_return_nocap_animation_file,
    &g_return_nocap_animation_file,   &g_return_nocap_animation_file,   &g_return_nocap_animation_file,
    &g_swim_animation_file,          &g_swim_animation_file,          &g_swim_animation_file,
    &g_swim_animation_file,          &g_swim_in_animation_file,        &g_swim_in_animation_file,
    &g_swim_in_animation_file,        &g_swim_in_animation_file,        &g_swim_wait_animation_file,
    &g_swim_wait_animation_file,      &g_swim_wait_animation_file,      &g_swim_wait_animation_file,
    &g_paddle1_animation_file,       &g_paddle1_animation_file,       &g_paddle1_animation_file,
    &g_paddle1_animation_file,       &g_paddle2_animation_file,       &g_paddle2_animation_file,
    &g_paddle2_animation_file,       &g_paddle2_animation_file,       &g_paddle_end_animation_file,
    &g_paddle_end_animation_file,     &g_paddle_end_animation_file,     &g_paddle_end_animation_file,
    &g_swim_star_get_animation_file,   &g_swim_star_get_animation_file,   &g_swim_star_get_animation_file,
    &g_swim_star_get_animation_file,   &g_swim_damage_animation_file,    &g_swim_damage_animation_file,
    &g_swim_damage_animation_file,    &g_swim_damage_animation_file,    &g_swim_attack_animation_file,
    &g_swim_attack_animation_file,    &g_swim_attack_animation_file,    &g_swim_attack_animation_file,
    &g_swim_carry_animation_file,     &g_swim_carry_animation_file,     &g_swim_carry_animation_file,
    &g_swim_carry_animation_file,     &g_paddle_carry_animation_file,   &g_paddle_carry_animation_file,
    &g_paddle_carry_animation_file,   &g_paddle_carry_animation_file,   &g_swim_throw_animation_file,
    &g_swim_throw_animation_file,     &g_swim_throw_animation_file,     &g_swim_throw_animation_file,
    &g_op_go_animation_file,          &g_l_op_nod_animation_file,        &g_w_op_nod_animation_file,
    &g_y_op_lie_to_sit_animation_file,   &g_op_wait_animation_file,        &g_op_wait_animation_file,
    &g_op_wait_animation_file,        &g_y_op_sit_to_stand_animation_file, &g_y_op_sit_wait_animation_file,
    &g_l_op_turn_animation_file,       &g_w_op_turn_animation_file,       &g_y_op_sit_wait_animation_file,
    &g_y_op_stand_wait_animation_file,  &g_l_op_look_wario_animation_file,  &g_w_op_look_luigi_animation_file,
    &g_y_op_stand_wait_animation_file,  &g_w_op_point_animation_file,      &g_w_op_point_animation_file,
    &g_w_op_point_animation_file,      &g_w_op_point_animation_file,      &g_ed_wait_animation_file,
    &g_l_ed_wait_animation_file,       &g_w_ed_wait_animation_file,       &g_y_ed_wait_animation_file};
/* Frame windows ahead of the handler PMF band. */
u8 s_dead_hit_fall_frames[] = {46, 20, 0, 0};
u16 s_punch_kick_cooldowns[] = {6, 9, 15, 0};
u8 s_hurt_land_frames[] = {24, 24, 9, 10, 46, 18, 0, 0};
u8 s_hurt_fall_start_frames[] = {9, 10, 0, 0, 0, 0, 0, 0};
extern int s_hurt_water_anims[];
extern u32 s_dead_hit_die_anims[];
int s_stuck_in_ground_start_anims[3] = {PLAYER_ANIM_SDROP_LEG, PLAYER_ANIM_SDROP_HEAD, PLAYER_ANIM_SDROP_HIP};
u32 s_stuck_in_ground_wait_anims[3] = {PLAYER_ANIM_SDROP_LEG_WAIT, PLAYER_ANIM_SDROP_HEAD_WAIT, PLAYER_ANIM_SDROP_HIP_WAIT};
u32 s_stuck_in_ground_end_anims[3] = {PLAYER_ANIM_SDROP_LEG_END, PLAYER_ANIM_SDROP_HEAD_END, PLAYER_ANIM_SDROP_HIP_END};
}

/* The SCENE and SYSTEM sounds this file plays: sound_data.h (through daPly_c.h). */

static inline int is_holding_object(daPly_c *player) {
    return player->m_held_obj != 0;
}

static inline int is_riding_shell(daPly_c *player) {
    return player->m_riding_shell != 0;
}

static inline int has_obj_in_mouth(daPly_c *player) {
    return player->m_obj_in_mouth != 0;
}

/* The actors the player tests for or spawns, by the actor id the profile
   table gives them; the names are the game's own debug names. */
enum PlayerActorId {
    da_ply_actor_yoshi_egg     = 9,
    da_ply_actor_hatena_block  = 20, /* the yellow "?" block */
    da_ply_actor_item_block    = 21,
    da_ply_actor_dosun         = 161, /* Thwomp */
    da_ply_actor_batan         = 164, /* Whomp */
    da_ply_actor_batanking     = 165, /* Whomp King */
    da_ply_actor_star          = 178,
    da_ply_actor_silver_star   = 179,
    da_ply_actor_bombking      = 189, /* King Bob-omb */
    da_ply_actor_holhei        = 190,
    da_ply_actor_player        = 191,
    da_ply_actor_batta_block   = 193,
    da_ply_actor_block_s       = 194,
    da_ply_actor_bombhei       = 206, /* Bob-omb */
    da_ply_actor_monkey_thief  = 267, /* Ukiki, the cap thief */
    da_ply_actor_monkey_star   = 268, /* Ukiki, the one with a star */
    da_ply_actor_obj_mario_cap = 269, /* a cap lying on the ground */
    da_ply_actor_koopatail     = 278, /* Bowser's tail */
    da_ply_actor_obj_key       = 0x11a,
    da_ply_actor_dokan         = 298, /* a warp pipe */
    da_ply_actor_power_up_item = 306,
    da_ply_actor_obj_1_uplogo   = 331
};

static inline int is_player_actor(dActor_c *actor) {
    return actor->actor_id_value == da_ply_actor_player;
}

static inline int IsVsMode(void) {
    return g_game_mode == 1;
}

static inline int is_castle_fall_cutscene_running(void) {
    return g_game_mode == 2;
}

static inline int is_flag_set(dActor_c *actor, u32 bit) {
    return (actor->m_flags & bit) != 0;
}

static inline int is_actor_id(dActor_c *actor, int id) {
    return actor->actor_id_value == id;
}

static inline int is_being_eaten(dActor_c *actor) {
    return (actor->m_flags & MFLAG_YOSHI_MOUTH_A) != 0;
}

/* 20.12 offset added before the camera update: (0, -205.0, 410.0). The SDK's
 * POD VecFx32 keeps the literal in .data; FxVec3's constructors would make
 * it dynamic. Kept (#821 r77): so loop_endless_stairs's VEC_Add, whose
 * CalcLib.h overload takes the game's FxVec3, casts it at the call. */
VecFx32 s_endless_stairs_offset = {0, -FX32_CONST(205), FX32_CONST(410)};
extern "C" {
extern ModelFileRef g_luigi_cap_model_file;
extern ModelFileRef g_number_model_file;
extern ModelFileRef g_wario_cap_model_file;
extern ModelFileRef g_abuku_model_file;
extern ModelFileRef g_mario_cap_model_file;
extern int s_body_clsn_offset[];
extern int g_mirror_luigi_fade_dither;
extern int g_mirror_luigi_fade;
}

extern void enter_big_boos_haunt(void);
extern void exit_level(void);
extern "C" void release_transition_fader_if_idle(void);
extern "C" void open_circle_wipe(void);
extern void close_circle_wipe(void);
extern "C" {
extern int _fls(int a, int b);
extern int _fgr(int a, int b);
extern int _fflt(int value);
}

#include "menu/message/message_screen.h"
#include "engine/collision/terrain_event.h"
#include "engine/link/wireless_settings.h"

extern "C" int d_bg_ch_actr_is_on_ceiling(dBgCh_Actr *);
extern "C" void *d_bg_ch_actr_get_under_result(void *);
extern void d_bg_ch_actr_set_max_normal_y(dBgCh_Actr *, int);
extern "C" int clps_is_toxic(int *);
extern "C" void link_set_player_input_yaw(int idx, unsigned short val);
extern int slope_is_steep(unsigned int sel, int r1);
#include "game/actors/object/door.h"
extern "C" int give_health(int, int);
extern "C" void give_lives(int);
extern "C" {
extern u16 g_kuppa_script_frame;
extern s32 g_running_kuppa_script;
}

static inline int is_kuppa_script_running() {
    return g_running_kuppa_script != 0;
}

extern void hit_death_plane(int return_state);
extern "C" void kill_player(void);
extern void load_key_models(int idx);
extern void load_silver_star_and_number(void);

extern "C" int sublevel_to_level(int);
extern int clps_is_water(int *);
extern "C" {
extern signed char g_current_sublevel;
extern const unsigned int s_sign_anims[4] = {
    PLAYER_ANIM_WAIT,
    PLAYER_ANIM_WALK,
    PLAYER_ANIM_SQUAT_START,
    PLAYER_ANIM_CRAWL_START,
};
extern SharedFileRef *const g_player_anim_files[196] = {
    &g_ed_kiss_wait_animation_file,    &g_ed_kiss_wait_animation_file,   &g_ed_kiss_wait_animation_file,
    &g_ed_kiss_wait_animation_file,    &g_ed_kiss_to_pose_animation_file, &g_l_ed_amazed_animation_file,
    &g_w_ed_amazed_wair_animation_file, &g_y_ed_shy_wait_animation_file,   &g_e_down_animation_file,
    &g_e_down_animation_file,         &g_e_down_animation_file,        &g_e_down_animation_file,
    &g_shf_die_animation_file,        &g_shf_die_animation_file,       &g_shf_die_animation_file,
    &g_shf_die_animation_file,        &g_s_die_animation_file,         &g_s_die_animation_file,
    &g_s_die_animation_file,          &g_s_die_animation_file,         &g_gas_wait_animation_file,
    &g_gas_wait_animation_file,       &g_gas_wait_animation_file,      &g_gas_wait_animation_file,
    &g_gas_die_animation_file,        &g_gas_die_animation_file,       &g_gas_die_animation_file,
    &g_gas_die_animation_file,        &g_fall_die_animation_file,      &g_fall_die_animation_file,
    &g_fall_die_animation_file,       &g_fall_die_animation_file,      &g_lie_end_animation_file,
    &g_l_lie_end_animation_file,       &g_w_lie_end_animation_file,      &g_y_lie_end_animation_file,
    &g_lie_wait_animation_file,       &g_l_lie_wait_animation_file,     &g_w_lie_wait_animation_file,
    &g_y_lie_wait_animation_file,      &g_sleep_to_lie_animation_file,   &g_l_sleep_to_lie_animation_file,
    &g_w_sleep_to_lie_animation_file,   &g_y_sleep_to_lie_animation_file,  &g_sleep_end_animation_file,
    &g_l_sleep_end_animation_file,     &g_w_sleep_end_animation_file,    &g_y_sleep_end_animation_file,
    &g_sleep_wait_animation_file,     &g_l_sleep_wait_animation_file,   &g_w_sleep_wait_animation_file,
    &g_y_sleep_wait_animation_file,    &g_sleep_start_animation_file,   &g_l_sleep_start_animation_file,
    &g_w_sleep_start_animation_file,   &g_y_sleep_start_animation_file,  &g_damage_start_animation_file,
    &g_damage_start_animation_file,   &g_damage_start_animation_file,  &g_damage_start_animation_file,
    &g_damage_wait_animation_file,    &g_damage_wait_animation_file,   &g_damage_wait_animation_file,
    &g_damage_wait_animation_file,    &g_return_down_animation_file,   &g_return_down_animation_file,
    &g_return_down_animation_file,    &g_return_down_animation_file,   &g_e_shock_animation_file,
    &g_e_shock_animation_file,         &g_e_shock_animation_file,        &g_e_shock_animation_file,
    &g_sdown_animation_file,         &g_sdown_animation_file,        &g_sdown_animation_file,
    &g_sdown_animation_file,         &g_bkdwn_animation_file,        &g_bkdwn_animation_file,
    &g_bkdwn_animation_file,         &g_bkdwn_animation_file,        &g_shfdn_animation_file,
    &g_shfdn_animation_file,         &g_shfdn_animation_file,        &g_shfdn_animation_file,
    &g_jfdwn_animation_file,         &g_jfdwn_animation_file,        &g_jfdwn_animation_file,
    &g_jfdwn_animation_file,         &g_firejmp_animation_file,        &g_firejmp_animation_file,
    &g_firejmp_animation_file,         &g_firejmp_animation_file,        &g_fjpend_animation_file,
    &g_fjpend_animation_file,         &g_fjpend_animation_file,        &g_fjpend_animation_file,
    &g_carry_lost_animation_file,         &g_carry_lost_animation_file,        &g_w_carry_lost_animation_file,
    &g_carry_lost_animation_file,         &g_star_get_animation_file,        &g_star_get_animation_file,
    &g_star_get_animation_file,         &g_star_get_animation_file,        &g_broad_jump_animation_file,
    &g_broad_jump_animation_file,         &g_broad_jump_animation_file,        &g_broad_jump_animation_file,
    &g_broad_jump_end_animation_file,         &g_broad_jump_end_animation_file,        &g_broad_jump_end_animation_file,
    &g_broad_jump_end_animation_file,         &g_handstand_jump_animation_file,        &g_handstand_jump_animation_file,
    &g_handstand_jump_animation_file,         &g_handstand_jump_animation_file,        &g_handstand_wait_animation_file,
    &g_handstand_wait_animation_file,         &g_handstand_wait_animation_file,        &g_handstand_wait_animation_file,
    &g_handstand_start_animation_file,         &g_handstand_start_animation_file,        &g_handstand_start_animation_file,
    &g_handstand_start_animation_file,         &g_handstand_end_animation_file,        &g_handstand_end_animation_file,
    &g_handstand_end_animation_file,         &g_handstand_end_animation_file,        &g_hang_jump_up_animation_file,
    &g_hang_jump_up_animation_file,         &g_hang_jump_up_animation_file,        &g_hang_jump_up_animation_file,
    &g_hang_wait_animation_file,         &g_hang_wait_animation_file,        &g_hang_wait_animation_file,
    &g_hang_wait_animation_file,         &g_hang_start_animation_file,        &g_hang_start_animation_file,
    &g_hang_start_animation_file,         &g_hang_start_animation_file,        &g_hang_up_animation_file,
    &g_hang_up_animation_file,         &g_hang_up_animation_file,        &g_hang_up_animation_file,
    &g_tree_climb_animation_file,         &g_tree_climb_animation_file,        &g_tree_climb_animation_file,
    &g_tree_climb_animation_file,         &g_tree_pose_animation_file,        &g_tree_pose_animation_file,
    &g_tree_pose_animation_file,         &g_tree_pose_animation_file,        &g_tree_wait_animation_file,
    &g_tree_wait_animation_file,         &g_tree_wait_animation_file,        &g_tree_wait_animation_file,
    &g_tree_start_animation_file,         &g_tree_start_animation_file,        &g_tree_start_animation_file,
    &g_tree_start_animation_file,         &g_wjmp_animation_file,        &g_wjmp_animation_file,
    &g_wjmp_animation_file,         &g_wjmp_animation_file,        &g_wsld_animation_file,
    &g_wsld_animation_file,         &g_wsld_animation_file,        &g_wsld_animation_file,
    &g_back_jump_animation_file,         &g_back_jump_animation_file,        &g_back_jump_animation_file,
    &g_back_jump_animation_file,         &g_back_jump_end_animation_file,        &g_back_jump_end_animation_file,
    &g_back_jump_end_animation_file,         &g_back_jump_end_animation_file,        &g_squat_wait_animation_file,
    &g_squat_wait_animation_file,         &g_squat_wait_animation_file,        &g_squat_wait_animation_file,
    &g_squat_start_animation_file,         &g_squat_start_animation_file,        &g_squat_start_animation_file,
    &g_squat_start_animation_file,         &g_squat_end_animation_file,        &g_squat_end_animation_file,
    &g_squat_end_animation_file,         &g_squat_end_animation_file,        &g_carry_start_animation_file,
    &g_carry_start_animation_file,         &g_w_carry_start_animation_file,        &g_carry_start_animation_file,
    &g_carry_throw_animation_file,         &g_carry_throw_animation_file,        &g_w_carry_throw_animation_file,
    &g_carry_throw_animation_file};
extern unsigned int s_script_commands_ready;
extern TexPatternFileRef g_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_tx_ed_kiss_to_pose_tex_seq_file;
extern TexPatternFileRef g_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_l_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_y_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_y_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_y_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_wait_tex_seq_file;
extern TexPatternFileRef g_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_tx_ed_kiss_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_tx_return_down_tex_seq_file;
extern AnimationFileRef g_wing_flutter_animation_file;
extern TexPatternFileRef g_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_tx_sleep_to_lie_tex_seq_file;
extern AnimationFileRef g_w_carry_pose_animation_file;
extern TexPatternFileRef g_tx_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_l_tx_damage_wait_tex_seq_file;
extern AnimationFileRef g_n_carry_pose_animation_file;
extern TexPatternFileRef g_l_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_w_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_w_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_w_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_end_tex_seq_file;
extern AnimationFileRef g_y_head_eat_fail_animation_file;
extern TexPatternFileRef g_y_tx_damage_start_tex_seq_file;
extern ModelFileRef g_b_mario_all_model_file;
extern TexPatternFileRef g_y_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_return_down_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_end_tex_seq_file;
extern TexPatternFileRef g_tx_bkdwn_tex_seq_file;
extern ModelFileRef g_wario_metal_model_file;
extern TexPatternFileRef g_tx_damage_start_tex_seq_file;
extern AnimationFileRef g_carry_pose_animation_file;
extern ModelFileRef g_wing_model_file;
extern TexPatternFileRef g_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_l_tx_firejmp_tex_seq_file;
extern TexPatternFileRef g_l_tx_bodytrans_tex_seq_file;
extern TexPatternFileRef g_l_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_ed_amazed_tex_seq_file;
extern TexPatternFileRef g_l_tx_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_fjpend_tex_seq_file;
extern TexPatternFileRef g_l_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_w_tx_damage_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_to_lie_tex_seq_file;
extern TexPatternFileRef g_l_tx_jfdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_bkdwn_tex_seq_file;
extern TexPatternFileRef g_w_tx_ed_amazed_tex_seq_file;
extern TexPatternFileRef g_w_tx_gas_wait_tex_seq_file;
extern TexPatternFileRef g_w_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_w_tx_sdown_tex_seq_file;
extern TexPatternFileRef g_w_tx_sleep_start_tex_seq_file;
extern AnimationFileRef g_y_head_eat_success_animation_file;
extern TexPatternFileRef g_w_tx_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_damage_wait_tex_seq_file;
extern TexPatternFileRef g_l_tx_headtrans_tex_seq_file;
extern TexPatternFileRef g_y_tx_lie_end_tex_seq_file;
extern TexPatternFileRef g_y_tx_lie_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_start_tex_seq_file;
extern TexPatternFileRef g_l_tx_sleep_wait_tex_seq_file;
extern TexPatternFileRef g_y_tx_fjpend_tex_seq_file;
}

extern int slope_get_slide_loss_factor(int sel);
extern "C" {
extern void player_turn_mouthful_into_egg(daPly_c &player);
extern void player_restore_tex_image_params(void *model, int *saved);
extern int *player_save_tex_image_params(void *model);
}

extern "C" short get_angle_to_camera(int i);
extern struct ObjTeleport *get_teleport_dest_obj(int i);
extern "C" {
extern u8 g_show_touch_screen_arrows;
}

extern void load_level(int level_id, u32 entrance_id, int star_id, u32 load_mode, s8 return_entrance_id);
extern u8 count_stars(void);

extern int slope_get_slide_accel(int sel);
extern "C" {
extern int angle_delta(int a, int b);
extern struct StickYView g_controller_inputs_ny[];
extern void set_fire_breath_attack_clsn(daPly_c *player);
extern void player_rotate_toon_table(void *unused);
extern void player_blend_toon_table(void *ramp, int blend);
extern void player_clear_tex_image_params(void *model);
extern signed char g_star_select_picked_character;
extern unsigned char g_vs_countdown_number;
extern int g_water_height;
}

extern void d_bg_ch_actr_set_actor_pos(dBgCh_Actr *, const FxVec3 *);
extern "C" {
extern u8 g_meter_shown_health;
extern unsigned char g_show_race_timer;
extern struct EatAnimPair s_tongue_end_head_anims;
extern struct EatAnimPair s_tongue_end_anims;
extern daPly_c *g_players[];
}

extern int play_char_voice_long(unsigned int reg_id, unsigned int character, unsigned int voice, const FxVec3 *pos,
                         short fade_frames);
extern "C" {
extern ModelFileRef g_big1_up_number_model_file;
/* local extern: MatrixStack's named parameters take an @NNN in every includer. */
extern void matrix4_x3_apply_in_place_to_translation(union Mat4x3 *m_f, fx32 x, fx32 y, fx32 z);
/* local extern: MatrixStack's named parameters take an @NNN in every includer. */
extern void matrix4_x3_apply_in_place_to_rotation_xyz_ext(Mat4x3 *m, int x, int y, int z);
extern s8 g_return_sublevel;
}

extern void sound_load_voice_group(void *self);
extern int sound_load_group_above_voices(void *x);
void coop_voice_group(void *g); /* sm64ds-coop: sound_load_voice_group, plus the other player's voice */
/* sm64ds-coop (mods/extra/coop_music.cpp): music, volume and 2D sounds for this console's player only */
extern "C" unsigned int coop_system_sound_effect(unsigned int id);
void coop_cap_change(daPly_c *p, bool quiet);
void coop_mega_start(daPly_c *p);
void coop_music_duck(daPly_c *p);
int coop_music_back(daPly_c *p);
void coop_talk_bgm(daPly_c *p);
bool coop_ground_sub(u32 a, u32 b, u32 c, fx32 d, int e);
int coop_alarm_long(u32 h, u32 a, u32 b, const FxVec3 &pos, s16 e);


class dFdColor_c;
extern dFdColor_c g_scene_color_fader;

/* ---------------------------------------------------------------------------
 * Shadow types and ABI stand-ins that cannot live inside a function body.
 *
 * Everything here is either hoisted for the C++ rule spelled out further down
 * or load-bearing for codegen.  It is NOT a parking lot for POD twins of real
 * types: FxVec3 is usable directly, including its (x, y, z) constructor, as
 * long as the locals keep the ROM's declaration order.  The exception is the
 * one include/types.h records at FxVec3's constructors: a whole-struct copy
 * can lower memberwise instead of as a block move, and there a twin can still
 * be load-bearing.
 * ------------------------------------------------------------------------- */
namespace Audio { void play_bank0(unsigned int, const FxVec3 &); }
/* sm64ds-coop: VS mode is removed, so dead-eliminate all VS-only branches in daPly_c */
#define IsVsMode() (0)
/* Only ever an opaque pointer: the camera's extern, and update_water_camera's
 * parameter, which is a daPly_c (it reads m_pos.y, m_player_no and m_state_work). */
struct CameraRaw;
/* The rest of this block is a hoist, and the tags are unique.  A body may not declare `extern` with a
 * function-local class type: a local class has no linkage, so the declaration
 * names an entity the type cannot describe.  mwccarm accepts it; the C++ rule
 * ([basic.link]) does not, and neither does the host front end.  Each shape
 * below is the body's own, moved out unchanged, and the body keeps its own
 * declaration of the object. */
struct StickMagnitudeView { s16 magnitude; /* 0x0 */ char _pad[22]; };
extern EndingFlightPoint g_jumbo_star_keyframes[];
struct ObjTeleport { s16 x, y, z; u16 param; };
struct State2I { int a; int b; };
struct StickYView { short f0; char pad[22]; };
struct PressedView { u16 f0; char pad[22]; };
struct StickWordsView { short magnitude; short b; int c[5]; };
/* The Kuppa-script command table at the head of the file holds pointers to
 * members of one signature. */
typedef int (daPly_c::*script_command)(unsigned char *, int, int);

/* The player states: init, main and cleanup handlers, declared once. */
extern "C" {
extern daPly_c::MachineState st_ledge_hang;
extern daPly_c::MachineState st_ledge_grab;
extern daPly_c::MachineState st_ceiling_grate;
extern daPly_c::MachineState st_yoshi_power;
extern daPly_c::MachineState st_swallow;
extern daPly_c::MachineState st_in_yoshi_mouth;
extern daPly_c::MachineState st_small_launch_up;
extern daPly_c::MachineState st_hurt;
extern daPly_c::MachineState st_hurt_water;
extern daPly_c::MachineState st_electrocute;
extern daPly_c::MachineState st_burn_fire;
extern daPly_c::MachineState st_burn_lava;
extern daPly_c::MachineState st_dead_hit;
extern daPly_c::MachineState st_dead_pit;
extern daPly_c::MachineState st_walk;
extern daPly_c::MachineState st_grabbed;
extern daPly_c::MachineState st_turn_around;
extern daPly_c::MachineState st_jump;
extern daPly_c::MachineState st_fall;
extern daPly_c::MachineState st_thrown;
extern daPly_c::MachineState st_side_flip;
extern daPly_c::MachineState st_slide_kick_recover;
extern daPly_c::MachineState st_fly;
extern daPly_c::MachineState st_no_control;
extern daPly_c::MachineState st_debug_fly;
extern daPly_c::MachineState st_wind_carry;
extern daPly_c::MachineState st_balloon;
extern daPly_c::MachineState st_teleport;
extern daPly_c::MachineState st_tornado_spin;
extern daPly_c::MachineState st_cannon;
extern daPly_c::MachineState st_squish;
extern daPly_c::MachineState st_shell;
extern daPly_c::MachineState st_stomach_slide;
extern daPly_c::MachineState st_butt_slide;
extern daPly_c::MachineState st_dizzy_stars;
extern daPly_c::MachineState st_hold_light;
extern daPly_c::MachineState st_bonk;
extern daPly_c::MachineState st_hold_heavy;
extern daPly_c::MachineState st_wall_slide;
extern daPly_c::MachineState st_bowser_earthquake;
extern daPly_c::MachineState st_wall_jump;
extern daPly_c::MachineState st_slope_jump;
extern daPly_c::MachineState st_stuck_in_ground;
extern daPly_c::MachineState st_land;
extern daPly_c::MachineState st_on_wall;
extern daPly_c::MachineState st_spin;
extern daPly_c::MachineState st_talk;
extern daPly_c::MachineState st_crazed_crate;
extern daPly_c::MachineState st_wait_quicksand;
extern daPly_c::MachineState st_level_enter;
extern daPly_c::MachineState st_jump_quicksand;
extern daPly_c::MachineState st_crouch;
extern daPly_c::MachineState st_respawn;
extern daPly_c::MachineState st_crawl;
extern daPly_c::MachineState st_back_flip;
extern daPly_c::MachineState st_opening_wake_up;
extern daPly_c::MachineState st_long_jump;
extern daPly_c::MachineState st_punch_kick;
extern daPly_c::MachineState st_ending_fly;
extern daPly_c::MachineState st_ground_pound;
extern daPly_c::MachineState st_dive;
extern daPly_c::MachineState st_throw;
extern daPly_c::MachineState st_grab_bowser_tail;
extern daPly_c::MachineState st_swing_player;
extern daPly_c::MachineState st_sweep_kick;
extern daPly_c::MachineState st_slide_kick;
extern daPly_c::MachineState st_camera_zoom;
extern daPly_c::MachineState st_null;
extern daPly_c::MachineState st_swim;
extern daPly_c::MachineState st_water_jump;
extern daPly_c::MachineState st_metal_water_ground;
extern daPly_c::MachineState st_metal_water_water;
extern daPly_c::MachineState st_climb;
extern daPly_c::MachineState st_headstand;
extern daPly_c::MachineState st_climb_jump;
extern daPly_c::MachineState st_headstand_jump;
extern script_command pmf_player_set_actor_flags_command;
extern script_command pmf_player_set_walk_speed;
extern script_command pmf_player_play_bank3_sound;
extern script_command pmf_player_play_bank0_sound;
extern script_command pmf_player_fall_asleep_command;
extern script_command pmf_player_walk_to_pos;
extern script_command pmf_player_set_pose_from_record;
extern script_command pmf_player_despawn;
extern script_command pmf_player_turn_to_angle;
extern script_command pmf_player_set_anim_script;
extern script_command pmf_player_press_buttons;
extern script_command pmf_player_knock_away;
extern script_command pmf_player_give_wings_command;
extern script_command pmf_player_play_voice;
extern script_command s_script_commands[14];
}

int daPly_c::despawn(unsigned char *params, int beginFrame, int end_frame) {
    this->mark_for_destruction();
    return 1;
}

/* Kuppa-script command 12 (run_command table): sets m_horz_speed to
 * scale_by_char_factor(0xa000), the per-frame step walk_to_pos (command 1) advances by. */
int daPly_c::set_walk_speed(unsigned char *params, int beginFrame, int end_frame) {
    m_horz_speed = scale_by_char_factor(FX32_CONST(10));
    return 1;
}

int daPly_c::turn_to_angle(unsigned char *params, int beginFrame, int end_frame) {
    s16 cur;

    if (beginFrame == g_kuppa_script_frame) {
        int dt = end_frame - beginFrame;
        this->m_angle_y_speed = (short)angle_delta(this->m_angle.y, read_unaligned_short(params)) / dt;
        this->m_state_work = (u8)dt;
        this->m_anim_script_id = 0;
        this->m_anim_script_step = 0;
        this->set_anim(PLAYER_ANIM_WALK, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }

    cur = this->m_angle_y_speed;
    approach_angle(&this->m_angle.y, read_unaligned_short(params), this->m_state_work, cur, cur);
    this->m_prev_angle.y = this->m_angle.y;
    return 1;
}

/* Free C-linkage script-animation update on a daPly_c. The array-backed
 * anim_script_step retains the retail two-word stack snapshot under 2004/b56 C++.
 * Scalar set_anim/particle ABI calls and the raw spawned-prop view remain. */

/* One step of a Player animation script: w[0] is the set_anim id (0 ends the
 * script), w[1] its PlayerAnimFlags. An array, not two named
 * fields: named fields move update_anim_script's stack copy of the step. */
extern "C" {
typedef struct {
    int w[2];
} anim_script_step;

/* The data records between the state-handler literals: animation steps,
 * two-id tables and the two-word EatAnimPair records. */
int s_hurt_water_anims[2] = {PLAYER_ANIM_SWIM_DAMAGE, PLAYER_ANIM_SWIM_DAMAGE};
anim_script_step s_anim_script_op_wait[1] = {{PLAYER_ANIM_OP_WAIT, PLAYER_ANIM_FLAG_LOOP}};
u32 s_dead_hit_die_anims[2] = {PLAYER_ANIM_S_DIE, PLAYER_ANIM_SHF_DIE};
}

struct EatAnimPair {
    void *by_result[2];
};
extern "C" {
extern AnimationFileRef g_y_head_eat_fail_animation_file;
extern AnimationFileRef g_y_head_eat_success_animation_file;
}

struct EatAnimPair s_tongue_end_head_anims = {{&g_y_head_eat_fail_animation_file, &g_y_head_eat_success_animation_file}};
extern "C" {
anim_script_step s_anim_script_ed_wait[1] = {{PLAYER_ANIM_ED_WAIT, PLAYER_ANIM_FLAG_LOOP}};
}

struct EatAnimPair s_tongue_end_anims = {{(void *)PLAYER_ANIM_Y_EAT_FAIL, (void *)PLAYER_ANIM_Y_EAT_SUCCESS}};

/* A 32-entry RGB555 ramp and the blended copy player_blend_toon_table builds
 * behind it. */
struct blend_color_ramp {
    unsigned short base[32];
    unsigned short blended[32]; /* 0x40 */

    blend_color_ramp();
};

/* Free handlers are stored as their actual function pointers; the union gives
 * them the PMF spelling the descriptor tables use. */
extern "C" void player_start_collect(daPly_c *);
extern "C" void player_update_jump_gravity(daPly_c *);
extern "C" void player_level_enter_find_water(daPly_c *);
union PlayerFreePmf {
    void (*free)(daPly_c *);
    void (daPly_c::*pmf)();
};
extern "C" {
PlayerFreePmf pmf_player_start_collect = {player_start_collect};
PlayerFreePmf pmf_player_update_jump_gravity = {player_update_jump_gravity};
PlayerFreePmf pmf_player_update_jump_gravity_2 = {player_update_jump_gravity};
PlayerFreePmf pmf_player_start_collect_4 = {player_start_collect};
PlayerFreePmf pmf_player_start_collect_3 = {player_start_collect};
PlayerFreePmf pmf_player_start_collect_2 = {player_start_collect};
PlayerFreePmf pmf_player_level_enter_find_water = {player_level_enter_find_water};
}

/* player_update_luigi_scuttle stays a free C-linkage body; the table slot is a PMF. */
extern "C" {
/* Non-PMF records in the descriptor band and the free cleanup handler's PMF
 * record. */
anim_script_step s_anim_script_ed_kiss_pose[] = {{PLAYER_ANIM_ED_KISS_TO_POSE, PLAYER_ANIM_FLAG_LOOP}};
int s_dead_hit_fall_anims[] = {PLAYER_ANIM_BKDWN, PLAYER_ANIM_JFDWN};
anim_script_step s_anim_script_ed_put_up_wait[] = {{PLAYER_ANIM_ED_PUTUP_WAIT, PLAYER_ANIM_FLAG_LOOP}};
void player_update_luigi_scuttle(daPly_c *);
PlayerFreePmf pmf_player_update_luigi_scuttle = {player_update_luigi_scuttle};
anim_script_step s_anim_script_ed_wave[] = {{PLAYER_ANIM_ED_WAVE, PLAYER_ANIM_FLAG_LOOP}};

/* Player animation scripts, frame windows, hurt tables, and body-model
 * pointer tables. All values and pointer targets are read by the state
 * handlers below; the three SharedFileRef* arrays feed load_models_and_anims. */
extern ModelFileRef g_mario_model_file;
extern ModelFileRef g_luigi_model_file;
extern ModelFileRef g_wario_model_file;
extern ModelFileRef g_yoshi_model_file;
extern ModelFileRef g_mario_head_cap_model_file;
extern ModelFileRef g_luigi_head_cap_model_file;
extern ModelFileRef g_wario_head_cap_model_file;
extern ModelFileRef g_yoshi_head_model_file;
extern ModelFileRef g_mario_head_nocap_model_file;
extern ModelFileRef g_luigi_head_nocap_model_file;
extern ModelFileRef g_wario_head_nocap_model_file;
extern ModelFileRef g_yoshi_head_fill_model_file;

int s_jump_combo_speeds[3] = {FX32_CONST(42), FX32_CONST(52), FX32_CONST(69)};
int s_jump_combo_anims[3] = {PLAYER_ANIM_JUMP, PLAYER_ANIM_2JMP1, PLAYER_ANIM_ROLL_JUMP};
int s_jump_combo_land_anims[3] = {PLAYER_ANIM_JMPED, PLAYER_ANIM_2JMPED, PLAYER_ANIM_ROLL_JUMP_END};
int s_punch_kick_anims[3] = {PLAYER_ANIM_ATTACK1, PLAYER_ANIM_ATTACK2, PLAYER_ANIM_ATTACK3};
u16 s_punch_kick_hit_frames[8] = {5, 7, 6, 8, 2, 6, 3, 13};
u16 s_punch_kick_guard_frames[8] = {5, 9, 6, 10, 2, 8, 0, 0};
anim_script_step s_anim_script_ed_fly_start[2] = {
    {PLAYER_ANIM_ED_FLY_START, PLAYER_ANIM_FLAG_ONCE},
    {0, 0},
};
anim_script_step s_anim_script_ed_fly[2] = {
    {PLAYER_ANIM_ED_FLY, PLAYER_ANIM_FLAG_ONCE},
    {0, 0},
};
u32 s_ceiling_grate_anims[4] = {PLAYER_ANIM_MONKEY_WAIT_R, PLAYER_ANIM_MONKEY_WAIT_L, PLAYER_ANIM_MONKEY_L_TO_R, PLAYER_ANIM_MONKEY_R_TO_L};
anim_script_step s_anim_script_op_go[2] = {
    {PLAYER_ANIM_OP_GO, PLAYER_ANIM_FLAG_ONCE},
    {0, 0},
};
anim_script_step s_anim_script_ed_look_left2[2] = {
    {PLAYER_ANIM_ED_LOOK_LEFT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_LOOK_LEFT_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
anim_script_step s_anim_script_op_point[2] = {
    {PLAYER_ANIM_W_OP_POINT, PLAYER_ANIM_FLAG_ONCE},
    {0, 0},
};
anim_script_step s_anim_script_ed_look_left[2] = {
    {PLAYER_ANIM_ED_LOOK_LEFT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_LOOK_LEFT_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
anim_script_step s_anim_script_ed_cap_off_wait[2] = {
    {PLAYER_ANIM_ED_CAP_OFF_WAIT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_PUTUP_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
anim_script_step s_anim_script_ed_cap_off[2] = {
    {PLAYER_ANIM_ED_CAP_OFF, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_CAP_OFF_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
anim_script_step s_anim_script_ed_kiss_to_pose[2] = {
    {PLAYER_ANIM_ED_KISS_TO_POSE, PLAYER_ANIM_FLAG_ONCE},
    {0, 0},
};
SharedFileRef *s_body_model_files[4] = {
    &g_mario_model_file,
    &g_luigi_model_file,
    &g_wario_model_file,
    &g_yoshi_model_file,
};
SharedFileRef *s_head_cap_model_files[4] = {
    &g_mario_head_cap_model_file,
    &g_luigi_head_cap_model_file,
    &g_wario_head_cap_model_file,
    &g_yoshi_head_model_file,
};
SharedFileRef *s_head_no_cap_model_files[4] = {
    &g_mario_head_nocap_model_file,
    &g_luigi_head_nocap_model_file,
    &g_wario_head_nocap_model_file,
    &g_yoshi_head_fill_model_file,
};
anim_script_step s_anim_script_ed_brake[3] = {
    {PLAYER_ANIM_BRAKE, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_BREND, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
u32 s_hurt_anims[6] = {PLAYER_ANIM_SFBDN, PLAYER_ANIM_SFFDN, PLAYER_ANIM_SDOWN, PLAYER_ANIM_SHFDN, PLAYER_ANIM_BKDWN, PLAYER_ANIM_JFDWN};
int s_hurt_fall_anims[6] = {PLAYER_ANIM_SDOWN, PLAYER_ANIM_SHFDN, 0, 0, 0, 0};

/* PLAYER's registry descriptor: the factory and the draw/update priorities
 * the actor framework reads from g_actor_info_table[PLAYER]. */
SpawnInfo<daPly_c> g_profile_player = {
    da_ply_c_class_init,
    191,        /* behavior priority */
    18,         /* render priority */
    2, /* actor_flags */
    FX32_CONST(250),
    FX32_CONST(250),
    FX32_CONST(12000),
    FX32_CONST(12000),
};

extern anim_script_step s_anim_script_ed_kiss_wait[];

anim_script_step s_anim_script_op_stand_up[4] = {
    {PLAYER_ANIM_Y_OP_STAND_WAIT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_Y_OP_SIT_WAIT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_OP_GO, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_OP_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
anim_script_step s_anim_script_ed_nod[4] = {
    {PLAYER_ANIM_ED_LOOK_LEFT_END, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_NOD, PLAYER_ANIM_FLAG_ONCE},
    {PLAYER_ANIM_ED_PUTUP_WAIT, PLAYER_ANIM_FLAG_LOOP},
};
/* The 32-colour RGB555 toon table: player_rotate_toon_table rotates it two
 * entries per call and player_blend_toon_table blends the player ramp toward it
 * before passing it to G3X_SetToonTable. */
u16 s_rainbow_toon_table[32] = {
    GX_RGB(31, 16, 15), GX_RGB(31, 16, 15), GX_RGB(31, 16, 15), GX_RGB(31, 16, 15), GX_RGB(31, 24, 15), GX_RGB(31, 24, 15), GX_RGB(31, 24, 15), GX_RGB(31, 24, 15), GX_RGB(31, 31, 16), GX_RGB(31, 31, 16), GX_RGB(31, 31, 16),
    GX_RGB(31, 31, 16), GX_RGB(15, 31, 18), GX_RGB(15, 31, 18), GX_RGB(15, 31, 18), GX_RGB(15, 31, 18), GX_RGB(15, 31, 31), GX_RGB(15, 31, 31), GX_RGB(15, 31, 31), GX_RGB(15, 31, 31), GX_RGB(16, 15, 31), GX_RGB(16, 15, 31),
    GX_RGB(16, 15, 31), GX_RGB(16, 15, 31), GX_RGB(24, 15, 31), GX_RGB(24, 15, 31), GX_RGB(24, 15, 31), GX_RGB(24, 15, 31), GX_RGB(31, 15, 26), GX_RGB(31, 15, 26), GX_RGB(31, 15, 26), GX_RGB(31, 15, 26),
};

anim_script_step *s_anim_scripts[] = {
    s_anim_script_op_wait, s_anim_script_op_go, s_anim_script_op_stand_up, s_anim_script_op_point,
    s_anim_script_ed_wait, s_anim_script_ed_look_left, s_anim_script_ed_nod, s_anim_script_ed_cap_off,
    s_anim_script_ed_kiss_wait, s_anim_script_ed_kiss_to_pose, s_anim_script_ed_wave, s_anim_script_ed_put_up_wait,
    s_anim_script_ed_kiss_pose, s_anim_script_ed_fly_start, s_anim_script_ed_fly, s_anim_script_ed_look_left2,
    s_anim_script_ed_brake, s_anim_script_ed_cap_off_wait,
};

/* Level-enter set_anim ids, indexed by m_state_step. st_level_enter_init
 * rewrites PLAYER_ANIM_RETURN_STAR to PLAYER_ANIM_RETURN_NOCAP when the cap is lost. The vtable storage begins
 * at the next word. */
u32 s_level_enter_anims[] = {
    PLAYER_ANIM_WAIT,
    PLAYER_ANIM_SWIM_WAIT,
    PLAYER_ANIM_JUMP_TO_FLY,
    PLAYER_ANIM_ROLL,
    PLAYER_ANIM_LAND,
    PLAYER_ANIM_RETURN_DOWN,
    PLAYER_ANIM_LAND,
    PLAYER_ANIM_LAND,
    PLAYER_ANIM_RETURN_STAR,
    PLAYER_ANIM_RETURN_DOWN,
    PLAYER_ANIM_ROLL,
    PLAYER_ANIM_RETURN_STAR,
    PLAYER_ANIM_RETURN_DOWN,
    PLAYER_ANIM_JUMP,
    PLAYER_ANIM_JUMP,
    PLAYER_ANIM_RETURN_STAR,
    PLAYER_ANIM_RETURN_STAR,
    PLAYER_ANIM_JUMP,
    PLAYER_ANIM_RETURN_STAR,
};
}
void daPly_c::update_anim_script() {
    anim_script_step *base;
    anim_script_step cur;
    int id;
    dExtFrameCtrl_c *anim;
    unsigned int frame;

    if (this->m_anim_script_id == 0)
        return;

    base = s_anim_scripts[this->m_anim_script_id - 1];
    cur = base[this->m_anim_script_step];

    this->set_anim(cur.w[0], cur.w[1], FX32_ONE, 0);

    if (cur.w[0] == PLAYER_ANIM_ED_CAP_OFF) {
        id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        anim = &static_cast<dExtFrameCtrl_c &>(*this->m_models.m_body_models[id]);
        if (anim->will_hit_frame(ANIM_ED_CAP_OFF_CAP_REMOVED_FRAME)) {
            this->m_has_no_cap = 1;
        }
    } else if (cur.w[0] == PLAYER_ANIM_ED_KISS_TO_POSE) {
        id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        anim = &static_cast<dExtFrameCtrl_c &>(*this->m_models.m_body_models[id]);
        if (anim->will_hit_frame(ANIM_ED_KISS_CAP_BACK_FRAME)) {
            this->m_has_no_cap = 0;
        } else {
            id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
            anim = &static_cast<dExtFrameCtrl_c &>(*this->m_models.m_body_models[id]);
            if (anim->will_hit_frame(ANIM_ED_KISS_THROW_FRAME)) {
                FxVec3 ptcl_pos(this->m_pos.x, this->m_pos.y + FX32_CONST(80), this->m_pos.z);
                coop_particle_simple(PTCL_ED_KISS_THROW, ptcl_pos.x, ptcl_pos.y, ptcl_pos.z);

                Audio::play_char_voice(this->m_character, NCS_SE_VO_KP_THROW_1, this->m_cam_space_pos);
            }
        }
    }

    if (this->create_param == PLAYER_CHAR_MARIO) {
        if (cur.w[0] == PLAYER_ANIM_ED_NOD) {
            anim = &static_cast<dExtFrameCtrl_c &>(
                *this->m_models.m_body_models[this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)]);
            frame = (unsigned int)(anim->curr_frame << 4) >> 16;
            // a spawn flag grows the function 0x27c -> 0x288. Kept (#821 r93): the
            // frame test folded into one `(0xbb && frame >= 0x1e) || 0xbc` is 0x278.
            if (frame >= ANIM_ED_NOD_PARTICLE_FRAME)
                goto particle;
        }
        if (cur.w[0] == PLAYER_ANIM_ED_PUTUP_WAIT) {
        particle:
            FxVec3 ptcl_pos(this->m_pos.x, this->m_pos.y + FX32_CONST(75), this->m_pos.z);
            this->m_particle1 = coop_particle_new(this->m_particle1, PTCL_ED_PUTUP_WAIT, ptcl_pos.x, ptcl_pos.y,
                                                     ptcl_pos.z, 0, 0);
        }
    }

    if (this->m_cap_actor != 0) {
        dActor_c *actor = this->m_cap_actor;
        actor->m_angle.x = this->m_angle.x;
        actor->m_angle.y = this->m_angle.y;
        actor->m_angle.z = this->m_angle.z;
        actor = this->m_cap_actor;
        actor->m_pos.x = this->m_pos.x;
        actor->m_pos.y = this->m_pos.y;
        actor->m_pos.z = this->m_pos.z;
    }

    if (!this->finished_anim())
        return;

    cur.w[0] = base[this->m_anim_script_step + 1].w[0];
    cur.w[1] = base[this->m_anim_script_step + 1].w[1];
    if (cur.w[0] != 0) {
        this->m_anim_script_step += 1;
    }
}

void daPly_c::change_anim_script(unsigned int script_id) {
    int flag;

    flag = 0;

    switch (this->m_anim_script_id) {
    case 8:
        if (this->create_param != PLAYER_CHAR_MARIO) {
            this->m_has_no_cap = 0;
        }
        /* fallthrough */
    case 9:
    case 10:
        if (this->m_cap_actor != 0) {
            this->m_cap_actor->mark_for_destruction();
            this->m_cap_actor = 0;
        }
        break;
    case 15:
        this->m_root_motion_mode = 0;
        break;
    default:
        break;
    }

    switch (script_id) {
    case 8:
        flag = MARIO_CAP_KIND_ED_CAP_OFF;
        break;
    case 9:
        flag = MARIO_CAP_KIND_ED_KISS_WAIT;
        break;
    case 10:
        flag = MARIO_CAP_KIND_ED_KISS_TO_POSE;
        break;
    case 5:
        if (!this->is_state(daPly_c::s_state_wait)) {
            this->change_state(daPly_c::s_state_wait);
        }
        break;
    case 14:
        this->m_root_motion_mode = 1;
        break;
    case 2:
        Audio::play_bank0(NCS_SE_PT_OP_LETSGO_M, m_cam_space_pos);
        break;
    case 4:
        Audio::play_bank0(NCS_SE_PT_OP_CASTLE_W, m_cam_space_pos);
        break;
    default:
        break;
    }

    if (flag == 0) return;
    if (this->m_cap_actor != 0)
        return;

    flag |= this->create_param << 8;
    this->m_cap_actor = spawn(da_ply_actor_obj_mario_cap, flag, m_pos, 0, this->m_area_id, -1);

    {
        dActor_c *cap = this->m_cap_actor;
        cap->m_angle.x = this->m_angle.x;
        cap->m_angle.y = this->m_angle.y;
        cap->m_angle.z = this->m_angle.z;
    }
}

int daPly_c::set_anim_script(unsigned char *params, int beginFrame, int end_frame) {
    if (m_anim_script_id != *params) {
        change_anim_script(*params);
        m_anim_script_id = *params;
        m_anim_script_step = 0;
    }
    return 1;
}

/* Kuppa-script command 9: faces the record's angle and Hurt()s the player from 0x50000 ahead,
 * kicking him up (m_speed.y 0x20000). Luigi also spawns PTCL_KNOCK_AWAY_A/B. */
int daPly_c::knock_away(unsigned char *params, int beginFrame, int end_frame) {
    FxVec3 cap_pos, cap_offset, knock_pos, knock_offset, v;
    this->m_angle.y = read_unaligned_short(params);
    cap_offset.x = 0;
    cap_offset.y = 0;
    cap_offset.z = FX32_CONST(80);
    vec3_rotate_y_and_translate(&cap_pos, &m_pos, this->m_angle.y, &cap_offset);
    this->m_is_airborne = 1;
    this->m_land_sound_played = 0;
    v.x = cap_pos.x;
    v.y = cap_pos.y;
    v.z = cap_pos.z;
    this->hurt(v, 0, FX32_CONST(12), 1, 0, 1);
    this->m_speed.y = FX32_CONST(32);
    this->m_horz_speed = FX32_CONST(12);
    if (create_param == PLAYER_CHAR_LUIGI) {
        knock_offset.x = 0;
        knock_offset.y = FX32_CONST(100);
        knock_offset.z = FX32_CONST(50);
        vec3_rotate_y_and_translate(&knock_pos, &m_pos, this->m_angle.y, &knock_offset);
        coop_particle_simple(PTCL_KNOCK_AWAY_A, knock_pos.x, knock_pos.y, knock_pos.z);
        coop_particle_simple(PTCL_KNOCK_AWAY_B, knock_pos.x, knock_pos.y, knock_pos.z);
    }
    return 1;
}

/* Kuppa script command 8: gives the player wings (with a 408-frame powerup timer when none
 * runs) and starts the fall at -2.0. */
int daPly_c::give_wings_command(unsigned char *params, int beginFrame, int end_frame) {

    if (beginFrame == g_kuppa_script_frame) {
        this->m_has_wings = 1;
        if (this->m_powerup_timer == 0)
            this->m_powerup_timer = 408;
    }
    this->m_speed.y = -FX32_CONST(32);
    this->m_peak_y = this->m_pos.y;
    return 1;
}

int daPly_c::press_buttons(unsigned char *params, int beginFrame, int end_frame) {
    extern PadInputState g_controller_inputs[];

    u16 val = read_unaligned_ushort(params);
    if (beginFrame == g_kuppa_script_frame) {
        g_controller_inputs[this->m_player_no].pressed = val | g_controller_inputs[g_active_player_slot].pressed;
    }
    val |= g_controller_inputs[g_active_player_slot].held;
    g_controller_inputs[this->m_player_no].held = val;
    return 1;
}

int daPly_c::play_bank3_sound(unsigned char *params, int beginFrame, int end_frame) {
    extern void play_bank3_sound_at_position(unsigned int, const FxVec3 *);
    unsigned int v = read_unaligned_int(params);
    play_bank3_sound_at_position(v, &m_cam_space_pos);
    return 1;
}

int daPly_c::play_bank0_sound(unsigned char *params, int beginFrame, int end_frame) {
    unsigned int v = read_unaligned_int(params);
    Audio::play_bank0(v, m_cam_space_pos);
    return 1;
}

int daPly_c::play_voice(unsigned char *params, int beginFrame, int end_frame) {
    unsigned int v = read_unaligned_int(params);
    Audio::play_char_voice(m_character, v, m_cam_space_pos);
    return 1;
}

/* Kuppa-script command 3: the whole body is fall_asleep(). */
int daPly_c::fall_asleep_command(unsigned char *params, int beginFrame, int end_frame) {
    fall_asleep();
    return 1;
}

/* Kuppa script command 2: sets two m_flags bits and nothing else. */
int daPly_c::set_actor_flags_command(unsigned char *params, int beginFrame, int end_frame) {
    m_flags |= (ACTOR_UPDATE_MASK_KUPPA_SCRIPT | ACTOR_UPDATE_MASK_STAR_CUTSCENE);
    return 1;
}

int daPly_c::walk_to_pos(unsigned char *data, int beginFrame, int end_frame) {
    extern char g_controller_inputs_ang[];
    extern char g_controller_inputs_mag[];
    extern char g_controller_inputs_touching[];
    extern char g_controller_inputs_held[];
    FxVec3 v;
    int y, z;
    int idx;

    link_set_player_input_yaw(0, 0);
    z = read_unaligned_short(data + 4) << 12;
    y = read_unaligned_short(data + 2) << 12;
    v.x = read_unaligned_short(data) << 12;
    v.y = y;
    v.z = z;

    if (vec3_horz_dist(&m_pos, &v) <= this->m_horz_speed) {
        this->m_pos.x = v.x;
        this->m_pos.z = v.z;
        this->m_horz_speed = 0;
        return 1;
    } else {
        s16 ang = vec3_horz_angle(&m_pos, &v);
        idx = this->m_player_no;
        g_controller_inputs[idx].ang = ang;
        s16 v6 = read_unaligned_short(data + 6);
        g_controller_inputs[this->m_player_no].mag = v6;
        g_controller_inputs[this->m_player_no].touching = 1;
        g_controller_inputs[this->m_player_no].held = g_controller_inputs[g_active_player_slot].held | PLAYER_INPUT_DASH;
        return 1;
    }
}

int daPly_c::set_pose_from_record(unsigned char *data, int beginFrame, int end_frame) {

    s32 x, y, z;
    z = read_unaligned_short(data + 4) << 12;
    y = read_unaligned_short(data + 2) << 12;
    x = read_unaligned_short(data) << 12;
    this->m_pos.x = x;
    this->m_pos.y = y;
    this->m_pos.z = z;
    this->m_angle.y = read_unaligned_short(data + 6);
    this->m_prev_angle.y = this->m_angle.y;
    return 1;
}

int daPly_c::run_command(unsigned char *cmd, int beginFrame, int end_frame) {
    if (!(s_script_commands_ready & 1)) {
        s_script_commands_ready |= 1;
        s_script_commands[0] = &daPly_c::set_pose_from_record;
        s_script_commands[1] = &daPly_c::walk_to_pos;
        s_script_commands[2] = &daPly_c::set_actor_flags_command;
        s_script_commands[3] = &daPly_c::fall_asleep_command;
        s_script_commands[4] = &daPly_c::play_voice;
        s_script_commands[5] = &daPly_c::play_bank0_sound;
        s_script_commands[6] = &daPly_c::play_bank3_sound;
        s_script_commands[7] = &daPly_c::press_buttons;
        s_script_commands[8] = &daPly_c::give_wings_command;
        s_script_commands[9] = &daPly_c::knock_away;
        s_script_commands[10] = &daPly_c::set_anim_script;
        s_script_commands[11] = &daPly_c::turn_to_angle;
        s_script_commands[12] = &daPly_c::set_walk_speed;
        s_script_commands[13] = &daPly_c::despawn;
    }
    return (this->*s_script_commands[cmd[6]])(cmd + 7, beginFrame, end_frame);
}

extern "C" {
extern daPly_c::MachineState st_swim;
extern daPly_c::MachineState st_metal_water_ground;
}

int daPly_c::can_pause() {

    if (m_is_underwater) {
        if (this->is_state(st_swim) || this->is_state(st_metal_water_ground))
            return 1;
    } else if (!m_is_airborne && !m_is_taking_damage && !m_is_no_control) {
        return 1;
    }
    return 0;
}

int daPly_c::has_control() {
    return m_is_no_control == 0;
}

void daPly_c::end_state_music(u32 music) {
    u32 other = m_powerup_music;
    if (other == 0) {
        Audio::end_music(m_player_no);
        m_playing_music = 0;
    } else if (m_playing_music == music && other != music) {
        Audio::end_music(m_player_no);
        Audio::set_music(m_player_no, m_powerup_music);
        m_playing_music = m_powerup_music;
    }
    m_state_music = 0;
}

void daPly_c::start_state_music(u32 music) {
    u32 other = m_powerup_music;
    if (other == music) {
        m_state_music = music;
        return;
    }
    if ((other | m_state_music) != 0) {
        Audio::end_music(m_player_no);
    }
    m_state_music = music;
    m_playing_music = music;
    Audio::set_music(m_player_no, music);
}

void daPly_c::end_powerup_music(u32 music) {
    u32 other = m_state_music;
    if (other == 0) {
        Audio::end_music(m_player_no);
        m_playing_music = 0;
    } else if (m_playing_music == music && other != music) {
        Audio::end_music(m_player_no);
        Audio::set_music(m_player_no, m_state_music);
        m_playing_music = m_state_music;
    }
    m_powerup_music = 0;
}

void daPly_c::start_powerup_music(u32 music) {
    u32 other = m_state_music;
    if (other == music) {
        m_powerup_music = music;
        return;
    }
    if ((m_powerup_music | other) != 0) {
        Audio::end_music(m_player_no);
    }
    m_powerup_music = music;
    m_playing_music = music;
    Audio::set_music(m_player_no, music);
}

void daPly_c::end_all_powerups() {
    m_powerup_timer = 0;
    end_wings();
    end_vanish();
    end_metal();
    end_fire();
    end_mega();
    leave_shell_ride();
    end_balloon();
}

int daPly_c::has_no_cap() {
    if (g_current_sublevel == SUBLEVEL_HABATAKE)
        return 0;
    if (!is_castle_fall_cutscene_running() && !this->is_state(st_ending_fly) && !IsVsMode() &&
        SaveImage::has_player_lost_cap())
        return 1;
    if (create_param == PLAYER_CHAR_YOSHI)
        return 0;
    return m_has_no_cap != 0;
}

extern "C" void coop_world_egg(dActor_c *a, daPly_c &p); /* (sm64ds-coop, mods/extra/coop_world.cpp: its on_turn_into_egg,
    and the death bit of an object it ends with none: our Yoshi's three sites below, the mouth emptied, the egg, the swallow) */

/* Empties both hands: drops the held object (clear_held_obj_queue, release_held_actor) and, with arg
 * 0, clears Yoshi's mouth: resets the mouth anim, spits a swallowed player out through
 * be_spit_out, or hands any other object on_turn_into_egg (code 0 from on_yoshi_try_eat leaves it in
 * place). Callers: set_new_hat_character, st_in_yoshi_mouth_init, update_character_change. */
void daPly_c::release_held_and_mouth_objs(int arg) {
    this->clear_held_obj_queue();
    release_held_actor();
    if (arg != 0) return;
    if (this->m_obj_in_mouth == 0) return;
    this->reset_yoshi_mouth_anim();
    {
        int r = m_obj_in_mouth->on_yoshi_try_eat();
        if (r == 0) return;
    }
    {
        dActor_c *obj = m_obj_in_mouth;
        if (is_player_actor(obj)) {
            coop_player_fwd((daPly_c *)obj, COOP_EV_SPIT);
            ((daPly_c *)obj)->be_spit_out();
            (this->m_state_flags) &= ~2;
        } else {
            coop_world_egg(obj, *this);
        }
    }
    this->m_obj_in_mouth = 0;
}

void daPly_c::clear_held_obj_queue() {
    int i;
    for (i = 0; i < 5; i++) {
        dActor_c **a = m_held_obj_queue;
        if (a[i] != 0) {
            ((daYegg_c *)a[i])->burst_and_pay_out();
            a = m_held_obj_queue;
            a[i] = 0;
        }
    }
}

void daPly_c::inc_mega_kill_count() {
    FxVec3 v;
    daObj1UpLogo_c *logo;
    int y;
    if ((m_is_mega) == 0) {
        return;
    }
    ++m_mega_kill_count;
    if (m_mega_kill_count >= 8) {
        m_mega_kill_count = 8;
        Audio::play_bank3(NCS_SE_SCT_1UP, m_cam_space_pos);
        give_lives(1);
    }
    v.x = m_pos.x;
    y = m_pos.y;
    v.y = y;
    v.z = m_pos.z;
    v.y = y + FX32_CONST(400);
    logo = (daObj1UpLogo_c *)spawn(da_ply_actor_obj_1_uplogo, m_mega_kill_count, v, 0, m_area_id, -1);
    if (logo == 0) {
        return;
    }
    logo->m_delay = 0;
    logo->set_follow_target(0);
}

void daPly_c::end_mega() {
    extern dCamera_c *g_camera;
    if (this->m_is_mega == 1) {
        start_scale_anim(3);
        {
            g_camera->m_flags &= ~CAMERA_FLAG_MEGA;
        }
        this->end_powerup_music(NCS_BGM_BIG);
        this->m_water_still_particle = 0;
        this->m_water_move_particle = this->m_water_still_particle;
        this->m_particle1 = 0;
        m_mega_kill_count = 0;
    }
    this->m_is_mega = 0;
}

void daPly_c::end_metal() {
    if (m_is_metal != 1)
        return;
    m_is_metal = 0;
    unsigned int v = this->create_param;
    int id = this->get_body_model_id(v & PLAYER_PARAM_CHAR_MASK, 0);
    SharedFileRef *t = g_player_anim_files[m_char_file_base + v];
    m_models.m_body_models[id]->copy_state_from(*m_models.m_body_models[4], (char *)t->file_ptr, 0);
    end_powerup_music(NCS_BGM_METAL);
}

void daPly_c::init_metal_wario() {
    u32 v;
    u32 id;

    end_all_powerups();
    if (is_changing_cap() != 0) {
        u32 b = m_hat_character;
        if (b != 2)
            return;
        this->turn_off_toon_shading(b);
        this->turn_off_toon_shading(m_prev_character);
        m_cap_flags = 0;
        create_param = m_hat_character;
        m_has_no_cap = 0;
    }

    m_is_metal = 1;

    v = create_param;
    id = this->get_body_model_id(v & PLAYER_PARAM_CHAR_MASK, 0);
    m_models.m_body_models[id]->copy_state_from(*m_models.m_body_models[v],
                                  (char *)g_player_anim_files[m_char_file_base + v]->file_ptr, 0);

    m_powerup_timer = 600;
    start_powerup_music(NCS_BGM_METAL);
    start_event(4);
}

void daPly_c::end_vanish() {
    if (m_is_vanish == 0)
        return;
    m_models.m_tex_seq_player[0].refresh_frame(m_models.m_body_models[1]->data);
    m_models.m_tex_seq_player[1].refresh_frame(m_models.m_head_models[1]->data);
    m_models.m_tex_seq_player[0].curr_frame = 0;
    m_models.m_tex_seq_player[1].curr_frame = 0;
    m_is_vanish = 0;
    end_powerup_music(NCS_BGM_MUTEKI);
}

/* Starts the vanish cap: sets the flag, arms m_powerup_timer to 0x258 (the same 600
 * frames m_balloon_timer uses), then the sound and effect calls.
 *
 * Note the original wrote m_powerup_timer as `c + 0x600 + 0xae` rather than 0x6ae --
 * the split is how the compiler addressed it, not a second field.
 */
void daPly_c::init_vanish_luigi() {
    end_all_powerups();
    m_is_vanish = 1;
    m_powerup_timer = 600;
    start_powerup_music(NCS_BGM_MUTEKI);
    start_event(3);
}

void daPly_c::init_mega() {
    extern dCamera_c *g_camera;
    end_all_powerups();
    m_scale_anim_step = 0;
    if (m_is_mega == 0)
        coop_mega_start(this); /* sm64ds-coop: set_no_control_state(0xd, -1, 0) and sound_play_bank2_2_d(0x2e), the sound ours only */
    m_is_mega = 1;
    m_mega_timer = 600;
    g_camera->m_flags |= CAMERA_FLAG_MEGA;
    start_powerup_music(NCS_BGM_BIG);
}

/* Applies the character picked on the star-select screen: g_star_select_picked_character is written when a cap is
 * chosen there and cleared in init_resources. Outside VS, after leaving st_level_enter with a
 * different character than create_param, it runs set_new_hat_character, set_no_control_state(8) and spawns
 * actor 0x10d for the cap, then clears the pick. Callers: check_water_entry, finish_level_enter. */
void daPly_c::apply_pending_hat_character() {
    if (IsVsMode())
        return;
    if (was_state(&st_level_enter) == 0)
        return;
    {
        int picked_character = g_star_select_picked_character;
        if (picked_character < 0)
            return;
        if (picked_character == create_param)
            return;
        set_new_hat_character(picked_character & PLAYER_PARAM_CHAR_MASK, 0, 0);
        set_no_control_state(PLAYER_NOCTRL_CHANGE_CAP, -1, 0);
        dActor_c::spawn(da_ply_actor_obj_mario_cap, (picked_character << 8) | MARIO_CAP_KIND_CHANGE, m_pos, 0, m_area_id, -1);
        g_star_select_picked_character = -1;
    }
}

void daPly_c::set_new_hat_character(unsigned int character, unsigned int keep_mouth_obj, bool silent) {

  unsigned int old = create_param;
  if (character == old) return;
  m_prev_character = (unsigned char)old;
  m_hat_character = (unsigned char)character;
  m_cap_flags = 1;
  if (character != m_character) {
    this->m_cap_flags |= CAP_FLAG_OTHER_CHAR;
  }
  release_held_and_mouth_objs(keep_mouth_obj);
  end_all_powerups();
  if (this->is_state(st_swing_player)) {
      throw_swung_obj();
      drop_held_object();
      this->change_state(st_walk);
  }
  create_param = m_hat_character;
  /* sm64ds-coop: unless silent, sound_play_bank2_2_d(character != m_character ? 0xb : 0xc), then
     load_character_voices() (the hat's power-up music group): ours only */
  coop_cap_change(this, silent);
  create_param = m_prev_character;
}

void daPly_c::set_real_character(unsigned int chr_) {
    u32 chr = chr_;

    u32 cur = create_param;
    u32 base = m_char_file_base;
    u32 new_body_model, old_body_model;

    ((g_player_anim_files[base + (cur & 3)]))->release();
    this->set_new_hat_character(chr, 0, 1);
    create_param = chr;
    m_character = (u8)chr;
    g_player_characters[m_player_no] = (u8)create_param;
    g_save_block.file.m_character = (u8)create_param;
    dExtFrameCtrl_c::load_file(*g_player_anim_files[m_char_file_base + (create_param & 3)]);
    play_character_sound();
    this->heal(PLAYER_HEALTH_FULL);
    m_cap_flags = 0;

    new_body_model = this->get_body_model_id(chr, 0);
    old_body_model = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m_models.m_body_models[new_body_model]->copy_state_from(*m_models.m_body_models[old_body_model],
                                  (char *)g_player_anim_files[m_char_file_base + chr]->file_ptr, 0);
    new_body_model = this->get_body_model_id(chr, 0);
    m_models.m_body_models[new_body_model]->set_other_anim((BCAFile *)g_player_anim_files[chr + (PLAYER_ANIM_CARRY_POSE * PLAYER_ANIM_FILES_PER_ANIM)]->file_ptr, 0,
                                           FX32_ONE, 0);
}

void daPly_c::turn_off_toon_shading(unsigned int j) {
    dExtSimpleModel_c *m;
    m = m_models.m_body_models[this->get_body_model_id(j, 0)];
    m->set_polygon_mode(0);
    player_restore_tex_image_params(m, m_models.m_body_tex_params[j]);
    m = m_models.m_head_models[j];
    m->set_polygon_mode(0);
    player_restore_tex_image_params(m, m_models.m_head_tex_params[j]);
    m = m_models.m_head_models[j + 4];
    m->set_polygon_mode(0);
    player_restore_tex_image_params(m, m_models.m_head_tex_params[j + 4]);
}

void daPly_c::update_character_change() {
    extern blend_color_ramp s_cap_toon_ramp;
    void *body_model;
    void *head_model;
    int flicker_period;
    int timer_row;
    u16 cap_flags;
    int phase;

    cap_flags = m_cap_flags;
    flicker_period = 3;
    timer_row = 0;
    if (cap_flags & CAP_FLAG_OTHER_CHAR) {
        flicker_period = 2;
        timer_row = 5;
    }
    phase = cap_flags & 7;

    switch (phase) {
    case 0:
        return;
    case 1: {
        dExtSimpleModel_c *model = m_models.m_body_models[this->get_body_model_id((u8)(this->create_param), 0)];
        model->set_polygon_mode(2);
        {
            dExtSimpleModel_c *m2 = m_models.m_head_models[get_head_model_id((u8)(this->create_param), 0)];
            m2->set_polygon_mode(2);
        }
        m_cap_palette_blend = 0;
        m_cap_timer = s_character_change_times[timer_row];
        m_cap_flags++;
        this->create_param = m_prev_character;
        break;
    }
    case 2:
        m_cap_palette_blend += FX32_TRUNC(0.1);
        if ((u32)m_cap_palette_blend >= FX32_CONST(1)) {
            m_cap_palette_blend = FX32_CONST(1);
        }
        if (m_cap_timer == 0) {
            m_cap_flags++;
            m_cap_timer = s_character_change_times[timer_row + 1];
        }
        this->create_param = m_prev_character;
        break;
    case 3: {
        if ((m_cap_timer % flicker_period) == 0) {
            body_model = m_models.m_body_models[this->get_body_model_id((u8)(this->create_param), 0)];
            head_model = m_models.m_head_models[get_head_model_id((u8)(this->create_param), 0)];
            if ((m_cap_timer % (flicker_period * 2)) == 0) {
                player_restore_tex_image_params(body_model, m_models.m_body_tex_params[this->create_param]);
                player_restore_tex_image_params(head_model,
                                    m_models.m_head_tex_params[get_head_model_id((u8)(this->create_param), 0)]);
            } else {
                player_clear_tex_image_params(body_model);
                player_clear_tex_image_params(head_model);
            }
        }
        if (m_cap_timer == 0) {
            dExtSimpleModel_c *t1;
            dExtSimpleModel_c *t2;
            player_clear_tex_image_params(body_model);
            player_clear_tex_image_params(head_model);
            m_cap_flags++;
            m_cap_timer = s_character_change_times[timer_row + 2];
            t1 = m_models.m_body_models[this->get_body_model_id(m_hat_character, 0)];
            t1->set_polygon_mode(2);
            player_clear_tex_image_params(t1);
            t2 = m_models.m_head_models[get_head_model_id(m_hat_character, 0)];
            t2->set_polygon_mode(2);
            player_clear_tex_image_params(t2);
            m_quicksand_run_flags = 0;
            m_water_run_latch = m_quicksand_run_flags;
            m_water_run_timer = m_water_run_latch;
            m_detect_water = 0;
            end_fire();
            m_fire_breaths = 0;
            m_use_alt_body_model = 0;
            dExtFrameCtrl_c::load_file(*g_player_anim_files[m_char_file_base + m_hat_character]);
            {
                u32 mm1 = this->get_body_model_id(m_hat_character, 0);
                m_models.m_body_models[mm1]->copy_state_from(
                    *m_models.m_body_models[this->get_body_model_id(m_prev_character, 0)],
                    (char *)g_player_anim_files[m_char_file_base + m_hat_character]->file_ptr, 0);
            }
            m_loaded_resource_flags |= PLAYER_RES_OTHER_CHAR_ANIMS;
        }
        this->create_param = m_prev_character;
        break;
    }
    case 4:
        if ((m_cap_timer % flicker_period) == 0) {
            if ((m_cap_timer % (flicker_period * 2)) == 0) {
                this->create_param = m_prev_character;
            } else {
                this->create_param = m_hat_character;
            }
        }
        if (m_cap_timer == 0) {
            u32 mm;
            m_cap_flags++;
            m_cap_timer = s_character_change_times[timer_row + 3];
            this->create_param = m_hat_character;
            g_player_characters[m_player_no] = (u8)(this->create_param);
            if (m_hat_character == m_character) {
                m_has_no_cap = 0;
            }
            {
                unsigned int hat_id = this->get_body_model_id(m_hat_character, 0);
                player_restore_tex_image_params(m_models.m_body_models[hat_id],
                                    m_models.m_body_tex_params[this->m_hat_character]);
            }
            {
                unsigned int prev_id = this->get_body_model_id(m_prev_character, 0);
                player_restore_tex_image_params(m_models.m_body_models[prev_id],
                                    m_models.m_body_tex_params[this->m_prev_character]);
            }
            {
                int h1 = get_head_model_id(m_hat_character, 0);
                player_restore_tex_image_params(m_models.m_head_models[h1], m_models.m_head_tex_params[h1]);
            }
            {
                int h2 = get_head_model_id(m_prev_character, 0);
                player_restore_tex_image_params(m_models.m_head_models[h2], m_models.m_head_tex_params[h2]);
            }
            mm = this->create_param;
            m_models.m_body_models[this->get_body_model_id((u8)mm, 0)]->set_other_anim(
                (BCAFile *)g_player_char_anim_files[mm]->file_ptr, 0, FX32_ONE, 0);
            g_player_anim_files[m_char_file_base + m_prev_character]->release();
            m_loaded_resource_flags &= ~PLAYER_RES_OTHER_CHAR_ANIMS;
            release_held_and_mouth_objs(0);
        } else {
            u8 a, b;
            u32 idx_a;
            b = m_prev_character;
            if (b == this->create_param) {
                a = m_hat_character;
            } else {
                a = b;
                b = m_hat_character;
            }
            idx_a = this->get_body_model_id(a, 0);
            m_models.m_body_models[idx_a]->copy_state_from(*m_models.m_body_models[this->get_body_model_id(b, 0)],
                                            (char *)g_player_anim_files[m_char_file_base + a]->file_ptr,
                                            0);
        }
        break;
    case 5:
        if (m_cap_timer == 0) {
            m_cap_flags++;
            m_cap_timer = s_character_change_times[timer_row + 4];
            if (m_hat_character != m_character && this->is_state(st_level_enter) == 0) {
                Audio::play_char_voice(m_character, NCS_SE_VO_AFTER_CHG, m_cam_space_pos);
            }
        }
        break;
    case 6: {
        int divv = s_character_change_times[timer_row + 4];
        m_cap_palette_blend -= FX32_CONST(1) / divv;
        if ((s16)m_cap_palette_blend < 0) {
            m_cap_palette_blend = 0;
        }
        if (m_cap_timer == 0) {
            m_cap_flags++;
        }
        break;
    }
    case 7:
        this->turn_off_toon_shading(m_hat_character);
        this->turn_off_toon_shading(m_prev_character);
        m_cap_flags = 0;
        break;
    }

    if (m_cap_timer != 0) {
        m_cap_timer--;
    }
    player_rotate_toon_table(&s_cap_toon_ramp);
    player_blend_toon_table(&s_cap_toon_ramp, m_cap_palette_blend);
}

int daPly_c::is_changing_cap() {
    return m_cap_flags != 0;
}

int daPly_c::is_collecting_cap() {
    unsigned short v = m_cap_flags;
    if (v != 0 && (v & 7) < 5)
        return 1;
    return 0;
}

/* Starts a cap change: sets m_cap_flags 5, m_cap_timer 47 and the palette blend, then puts the
 * body and head models into blink polygon mode (is_changing_cap is true while m_cap_flags is
 * nonzero). Called from init_resources when the cap changed. */
void daPly_c::start_cap_change() {
    m_cap_flags = 5;
    m_cap_timer = 47;
    m_cap_palette_blend = FX32_CONST(1);
    this->m_prev_character = this->m_character;
    this->m_hat_character = this->m_prev_character;
    unsigned int id = get_body_model_id(this->m_character, 0);
    m_models.m_body_models[id]->set_polygon_mode(2);
    unsigned int id2 = get_head_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m_models.m_head_models[id2]->set_polygon_mode(2);
}

int daPly_c::count_mash_inputs() {
    extern unsigned short g_controller_inputs_pressed;
    extern unsigned short g_pad_data_pressed;
  unsigned char idx = g_active_player_slot;
  unsigned char count = 0;
  unsigned short f = g_controller_inputs[idx].pressed;
  if (f & 1) count++;
  if (f & 2) count++;
  if (f & PLAYER_INPUT_CROUCH) count++;
  if (f & PLAYER_INPUT_DASH) count++;
  if (g_pad_data[idx].pressed & PAD_PLUS_KEY_MASK)
      count++;
  if (angle_delta(m_prev_desired_angle_y, m_desired_angle_y) >= DEG(90)) count += 8;
  return count;
}

void daPly_c::release_vs_anim_files() {}

void daPly_c::load_vs_anim_files() {}

/* is_anim on one of the four sign anims in s_sign_anims. Its only
 * caller is daObjTatefuda_c; set_sign_anim starts the same anims. */
int daPly_c::is_sign_anim(unsigned int i) {
    return this->is_anim(s_sign_anims[i]);
}

/* set_anim on one of the four sign anims in s_sign_anims; called by daObjKanban_c
 * and daObjTatefuda_c. */
void daPly_c::set_sign_anim(unsigned int a, int b, fx32 d, u16 e) {
    set_anim(s_sign_anims[a], b, d, e);
}

/* Metal cap overrides whichever body model the caller asked for. Which metal
 * flag is consulted depends on the second argument -- m_is_metal for the live
 * state, m_drawn_is_metal (prepare_draw's blinked copy) for drawing.
 *
 * const, and the K in the mangled name is what says so: declared without it
 * the compiler emits the non-const name, which names a symbol that does not
 * exist.
 */
unsigned int daPly_c::get_body_model_id(unsigned int a, bool b_) const {
    if (b_ == 0) {
        if (m_is_metal) a = 4;
    } else {
        if (m_drawn_is_metal)
            a = 4;
    }
    return a;
}

int daPly_c::get_head_model_id(int v, int use_drawn_state) {
    int cond;
    int r1;
    if (use_drawn_state == 0) {
        if (this->m_is_metal) v = 9;
        if (this->m_is_balloon) v = 8;
        cond = this->has_no_cap();
    } else {
        if (this->m_drawn_is_metal)
            v = 9;
        if (this->m_drawn_is_balloon)
            v = 8;
        cond = this->m_drawn_has_no_cap;
    }
    r1 = 0;
    if ((unsigned int)v >= 4) {
        if (cond) r1 = 1;
    } else if (v == 3) {
        if (this->m_use_alt_body_model) r1 = 4;
    } else {
        if (cond) r1 = 4;
    }
    return (r1 + v) & U8_MAX;
}

int daPly_c::finished_anim() {
    unsigned int model_id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    // get_body_model_id can return 4; the shared array currently declares four slots.
    dExtAnmModel_c *model = m_models.m_body_models[model_id];
    return model->finished() != 0;
}

void daPly_c::advance_anims() {
    unsigned int model_id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    dExtAnmModel_c *model = m_models.m_body_models[model_id];
    model->advance();

    if (is_anim(PLAYER_ANIM_SCALE_UP) || is_anim(PLAYER_ANIM_STAR_GET) || is_anim(PLAYER_ANIM_SWIM_STAR_GET) || is_anim(PLAYER_ANIM_PUTON_CAP) || is_anim(PLAYER_ANIM_RETURN_STAR) ||
        is_anim(PLAYER_ANIM_KEY_GET) || is_anim(PLAYER_ANIM_PUTON_T_CAP) || is_anim(PLAYER_ANIM_FIRST_CHANGE)) {
        m_models.m_tex_seq_body[create_param].curr_frame = 0;
    }
    m_models.m_tex_seq_body[create_param].advance();
}

int daPly_c::is_anim(unsigned int a) {
  int ip = create_param;
  SharedFileRef *p = g_player_anim_files[ip + a * 4];
  BCAFile *v = (BCAFile *)p->file_ptr;
  unsigned int id = this->get_body_model_id(ip&PLAYER_PARAM_CHAR_MASK, 0);
  dExtAnmModel_c *model = m_models.m_body_models[id];
  /* Kept (#821 r93): the ROM materializes the compare twice. `return model->file == v;`
     and if/return forms are 0x54 of 0x60; a file-local int predicate on the compare,
     returned `!= 0`, matches, but no name in the tree or the ROM backs one. */
  int matches = (model->file == v);
  return matches ? 1 : 0;
}

void daPly_c::set_anim(u32 animId, int flags, fx32 speed, u16 start_frame) {
    u32 cap_char;
    SharedFileRef *cap_file;
    s32 tex_idx;
    int character;
    u32 file_base;
    int tex_flags;
    dExtAnmModel_c *body;

    if (IsVsMode()) {
        if ((int)animId < PLAYER_ANIM_VS_FIRST || (int)animId >= PLAYER_ANIM_VS_END) {
            m_state_flags |= PLAYER_SF_ANIM_CHANGED;
            return;
        }
    }

    file_base = animId << 2;
    if (file_base != m_char_file_base) {
        g_player_anim_files[m_char_file_base + (create_param & 3)]->release();
        dExtFrameCtrl_c::load_file(*g_player_anim_files[file_base + (create_param & 3)]);

        body = m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        body->file = 0;

        if ((m_cap_flags & 7) == 4) {
            cap_char = m_hat_character;
            if (cap_char == create_param)
                cap_char = m_prev_character;

            g_player_anim_files[m_char_file_base + cap_char]->release();
            cap_file = g_player_anim_files[file_base + cap_char];
            dExtFrameCtrl_c::load_file(*cap_file);
            m_models.m_body_models[get_body_model_id(cap_char & PLAYER_PARAM_CHAR_MASK, 0)]->set_anim(
                (BCAFile *)cap_file->file_ptr, flags, speed, start_frame);
            m_cap_timer++;
        }
    }

    character = create_param;
    tex_idx = animId * 4;
    m_models.m_body_models[get_body_model_id(character & PLAYER_PARAM_CHAR_MASK, 0)]->set_anim(
        (BCAFile *)g_player_anim_files[(character & 3) + animId * 4]->file_ptr, flags, speed,
        start_frame);

    character = create_param;
    if (tex_idx >= 96)
        tex_idx = 96;
    tex_idx += character & 3;
    tex_flags = PLAYER_ANIM_FLAG_LOOP;
    if ((tex_idx >> 2) == 1)
        tex_flags = PLAYER_ANIM_FLAG_ONCE;
    m_models.m_tex_seq_body[character].set_file(*(BTPFile *)g_player_tex_seq_files[tex_idx]->file_ptr,
                                           tex_flags, FX32_ONE, 0);

    m_char_file_base = file_base;
}

/* matched pure C — was HAND-ASM regperm floor; y-early preload cracks r4/r5 */
void daPly_c::update_yoshi_trail() {
    /* v is a FxVec3: the ROM keeps all three components in registers, and
       the 0x10 frame it still reserves is v's stack home (FxVec3 declares a
       destructor, so the object keeps an address it never uses). */
    int vel; int* dst; short s, cs; int ang; int speed_scale, flags;
    FxVec3 v;
    if (create_param != PLAYER_CHAR_YOSHI)
        return;
    dst = (int *)m_trail_pos;
    if (dst == 0) return;
    vel = this->m_horz_speed;
    ang = this->m_angle.y;
    {
        int idx = (unsigned short)(short)(ang + DEG(180)) >> 4;
        s = FX_SinCosTable_[idx * 2];
        cs = FX_SinCosTable_[idx * 2 + 1];
    }
    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    v.x = s * 120 + v.x;
    v.z = cs * 120 + v.z;
    speed_scale = vel >> 5;
    if (speed_scale > FX32_CONST(1)) speed_scale = FX32_CONST(1);
    if (speed_scale < 0) speed_scale = 0;
    {
        unsigned char f6de = m_is_airborne;
        int ip = (speed_scale + FX32_CONST(1)) >> 8;
        flags = ip & U8_MAX;
        if (f6de != 0)
            flags = (flags | YOSHI_TRAIL_FLAG_AIRBORNE) & U8_MAX;
        if (vel != 0)
            flags = (flags | YOSHI_TRAIL_FLAG_MOVING) & U8_MAX;
        dst[0] = v.x;
        dst[1] = v.y + FX32_CONST(12);
        dst[2] = v.z;
        *m_trail_flags = (unsigned char)flags;
    }
}

/* Scale speed by how far the stick is pushed, never below min_speed.
 * g_controller_inputs_mag is the mag field (+8) of the active player's PadInputState
 * record at g_controller_inputs, read here through its own symbol.
 */
int daPly_c::scale_by_stick_mag(int speed, int min_speed) {
    extern struct StickMagnitudeView g_controller_inputs_mag[];
    speed = FX_MUL(speed, g_controller_inputs_mag[g_active_player_slot].magnitude);
    if (speed < min_speed)
        speed = min_speed;
    return speed;
}

/* Scales a gravity value per character: unchanged while Mega, Yoshi x0.9, Luigi
 * a quarter. Its callers store the result in m_vert_accel. */
int daPly_c::scale_gravity_by_char_factor(int value) {
    int character = create_param;
    int is_yoshi;
    if (m_is_mega != 0)
        return value;
    is_yoshi = (character == PLAYER_CHAR_YOSHI);
    if (is_yoshi != 0)
        return value * 90 / 100;
    if (character == PLAYER_CHAR_LUIGI)
        value >>= 2;
    return value;
}

void daPly_c::set_vert_speed_by_char_factor(fx32 speed) {
    void *c = this;
    fx32 factor = s_character_vert_speed_factors[create_param];
    this->m_speed.y = FX_MUL(speed, factor);
}

fx32 daPly_c::scale_by_char_factor(fx32 a) {
    int idx = create_param & PLAYER_PARAM_CHAR_MASK;
    fx32 t = s_character_speed_factors[idx];
    return FX_MUL(a, t);
}

/* Add delta to *p and clamp it to [-limit, limit]. Does not read the player. */
void daPly_c::add_clamped(int *p, int delta, int limit) {
    int neg = -limit;
    *p = *p + delta;
    if (*p < neg) {
        *p = neg;
        return;
    }
    if (*p > limit) {
        *p = limit;
    }
}

/* Per-frame position update: runs apply_current_flow (unless no-control) and
 * apply_floor_path_push (on the floor or underwater), then update_pos(clsn) with the horizontal
 * speed scaled by the floor normal's y while on the floor. Called from Behavior. */
void daPly_c::update_pos_with_surface_forces(dCc_c *clsn) {
    fx32 saved;
    unsigned char f = this->m_is_no_control;
    if (f == 0)
        this->apply_current_flow();
    if ((this->m_clsn_flags & 1) || this->m_is_underwater)
        this->apply_floor_path_push(1);
    if (m_climb_clsn != 0)
        return;
    saved = this->m_horz_speed;
    if (this->m_clsn_flags & 1)
        this->m_horz_speed = FX_MUL(saved, this->m_floor_normal.y);
    update_pos(clsn);
    this->m_horz_speed = saved;
    clamp_swim_height();
}

/* Surface type 18, tested from check_ground_events: with fewer than 80 stars shifts the player and
 * the camera (dCamera_c::warp, whose only caller this is) by the constant s_endless_stairs_offset,
 * then re-probes the ground below. sm64ds-coop 1.4 (the user's choice of 28/12, #63's ending for all):
 * every character with 80 stars climbs out to Bowser in the Sky, in co-op and alone (retail: Mario's
 * form only, create_param; the ending's hero stays Mario). */
int daPly_c::loop_endless_stairs() {
    extern dCamera_c *g_camera;
    FxVec3 pos;
    FxVec3 off;
    if (count_stars() < ENDLESS_STAIRS_STAR_COUNT) {
        VEC_Add(&m_pos, &s_endless_stairs_offset, &m_pos);
        off.x = s_endless_stairs_offset.x;
        off.y = s_endless_stairs_offset.y;
        off.z = s_endless_stairs_offset.z;
        g_camera->warp(&off);
        dBgCh_Gnd rg;
        {
            int py = this->m_pos.y;
            int pz = this->m_pos.z;
            pos.x = this->m_pos.x;
            pos.y = py + FX32_CONST(160);
            pos.z = pz;
        }
        rg.set_obj_and_pos(pos, this);
        if (rg.detect_clsn()) {
            m_ground_y = rg.clsn_y;
        }
        return 1;
    }
    return 0;
}

int daPly_c::heal(int amt) {

  int r = this->is_state(st_dead_hit);
  if(r) return r;
  r = this->is_state(st_dead_pit);
  if(r) return r;
  return give_health(m_player_no, amt);
}

int daPly_c::get_health() {
  unsigned char i = m_player_no;
  return (signed char)(g_player_health[i] >> 8);
}

int daPly_c::get_slope_decel(int decel_coef) {
    int factor;
    switch (get_floor_class()) {
    case 4:
    case 5:
        factor = FX32_TRUNC(0.1);
        break;
    case 3:
        factor = FX32_TRUNC(0.35);
        break;
    default:
    case 0:
        factor = FX32_CONST(1);
        break;
    case 1:
    case 2:
        factor = FX32_CONST(1);
        break;
    }
    return FX_MUL(decel_coef, factor);
}

/* While Mega on the walk anims 0x9e/0xa4, spawns the PTCL_HEAVY_STEP family at frames
 * 0xe/0x1c. Called from update_walk_anim and st_metal_water_ground_main. */
void daPly_c::spawn_mega_footstep() {
    int flag;
    int id;
    FxVec3 out;
    FxVec3 src;
    int target;
    int new_id;
    int state;

    if (m_is_mega == 0)
        return;

    flag = 0;
    if (this->is_anim(PLAYER_ANIM_SU_WALK) || this->is_anim(PLAYER_ANIM_SU_RUN)) {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(PLY_CRAWL_STEP_FRAME_A) ||
            m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(PLY_CRAWL_STEP_FRAME_B))
            flag = 1;
    }
    if (!flag)
        return;

    id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(PLY_CRAWL_STEP_FRAME_B)) {
        src.x = FX32_CONST(64);
    } else {
        src.x = -FX32_CONST(64);
    }
    src.y = FX32_CONST(27);
    src.z = FX32_CONST(64);

    vec3_rotate_y_and_translate(&out, &m_pos, this->m_angle.y, &src);

    if (m_is_in_shallow_water != 0 || m_is_underwater != 0) {
        coop_particle_simple(PTCL_HEAVY_STEP_WATER, out.x, out.y, out.z);
    } else {
        coop_particle_simple(PTCL_HEAVY_STEP, out.x, out.y, out.z);
    }

    Audio::play_bank0(NCS_SE_PT_BIG_WALK, m_cam_space_pos);

    if (m_is_in_shallow_water != 0 && m_is_underwater == 0) {
        new_id = coop_new_check_water_ripple(m_particle1, PTCL_HEAVY_STEP_RIPPLE,
                                                      this->m_pos.x, g_water_height, this->m_pos.z, 0);
        m_particle1 = new_id;
    }

    state = m_ground_sound_type;
    target = -1;
    if (state != 6) {
        if (state != 8) {
            if (state == 9)
                target = PTCL_MEGA_FOOTSTEP_FLOWER;
        } else {
            target = PTCL_MEGA_FOOTSTEP_SAND;
        }
    } else {
        target = PTCL_MEGA_FOOTSTEP_SNOW;
    }

    if (target == -1)
        return;

    src.y = 0;
    coop_particle_simple(target, out.x, out.y, out.z);
}

/* Starts PTCL_CURRENT_FLOW 0x2bc behind the player along the flow direction. Called from
 * apply_current_flow and try_enter_wind_carry. */
void daPly_c::spawn_current_flow_particle(Vector316f v) {
    FxVec3 pos(m_pos.x - v.x * CURRENT_FLOW_PARTICLE_BACK_OFFSET, m_pos.y - v.y * CURRENT_FLOW_PARTICLE_BACK_OFFSET, m_pos.z - v.z * CURRENT_FLOW_PARTICLE_BACK_OFFSET);
    m_particle1 = coop_particle_new(m_particle1, PTCL_CURRENT_FLOW, pos.x, pos.y, pos.z, &v, 0);
}

void daPly_c::spawn_ground_dust() {
    if (m_is_in_shallow_water) return;
    if (g_sub_sound_id == NCS_BGM_MUGEN)
        return;
    if (m_is_mega)
        coop_mega_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z);
    else
        { coop_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z); }
}

void daPly_c::play_slide_sound_and_dust() {
    if (this->m_horz_speed == 0) return;
    if (m_is_airborne != 0) return;
    if (m_is_in_shallow_water != 0) return;
    if (g_sub_sound_id == NCS_BGM_MUGEN)
        return;

    if (m_is_mega != 0)
        coop_mega_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z);
    else
        { coop_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z); }

    m_looping_sound_handle = sound_keep_looping_at_scaled(m_looping_sound_handle, 0, m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE,
                                        &m_cam_space_pos, this->m_horz_speed, 0);
}

/* Mega: spawns PTCL_MEGA_GROUND_PUFF, or its water variant, at the feet; otherwise calls
 * dActor_c::spawn_ground_puff_here(0). Called from st_land_init, st_hurt_main, st_thrown_main and
 * st_punch_kick_main. */
void daPly_c::spawn_mega_landing_puff() {
    FxVec3 v;
    if (g_sub_sound_id == NCS_BGM_MUGEN)
        return;
    if (m_is_mega == 0) {
#if COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
        coop_puff_mine(this, 0); /* sm64ds-coop (1.4): ours marked for our copies, a copy's echo's none (actor_fixes.inc) */
#else
        spawn_ground_puff_here(0);
#endif
        return;
    }
    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    if (m_is_in_shallow_water != 0) {
        v.y += FX32_CONST(25);
        coop_particle_simple(PTCL_MEGA_GROUND_PUFF_WATER, v.x, v.y, v.z);
    } else {
        v.y += FX32_CONST(35);
        coop_particle_simple(PTCL_MEGA_GROUND_PUFF, v.x, v.y, v.z);
    }
}

#define SIN(a) FX_SinCosTable_[((u16)(a) >> 4) * 2]
#define COS(a) FX_SinCosTable_[((u16)(a) >> 4) * 2 + 1]

/* daPly_c on a CLPS surface of type 0xb (a current/conveyor tile): the tile's
 * CLPS word names a two-node path whose direction is the push vector. Spawns the
 * flow particle (spawn_current_flow_particle), keeps the surface loop sound alive, and
 * unless the player is metal, uncontrolled or in a blocked state, pushes the
 * player along the path: grounded states get a position nudge scaled by
 * s_current_flow_scales[def->unk_004], airborne states get their horizontal
 * velocity bent toward the path direction. Returns 1 when the push applied.
 * Called from update_pos_with_surface_forces. */
int daPly_c::apply_current_flow() {
    s32 n;
    s32 i;
    u32 idx;
    s16 horz;
    s16 vert;
    s32 k;
    s32 scale;

    if (m_surface_type != SURFACE_TYPE_CURRENT) return 0;
    if (m_floor_path_id != CLPS_NO_PATH) {
        PathRef path;
        Vector316f dir;
        FxVec3 nodes[2];
        FxVec3 vel;
        path.from_id(m_floor_path_id);
        n = path.count_points();
        for (i = 0; i < n; i++) {
            path.get_node(nodes[i], i);
        }
        idx = (u8)path.get_param();
        if (idx >= 4) idx = 1;
        horz = vec3_horz_angle(&nodes[0], &nodes[1]);
        vert = vec3_vert_angle(&nodes[0], &nodes[1]);
        dir.y = SIN(vert);
        dir.x = FX_MUL(COS(vert), SIN(horz));
        dir.z = FX_MUL(COS(vert), COS(horz));
        coop_wind_flow(dir); /* sm64ds-coop (1.4): ours marked for our copies (coop_flow_mine; theirs: its level's fx, x65) */
        m_surface_sound_handle = Audio::play_long(m_surface_sound_handle, 3, NCS_SE_SCL_BLOWUP_WIND, m_cam_space_pos, 0);
        if (m_is_metal != 0 || m_is_no_control != 0 || is_flying() != 0)
            return 0;
        if (m_is_airborne == 0) {
            if (this->is_state(st_walk) || this->is_state(daPly_c::s_state_wait) ||
                this->is_state(st_punch_kick) || this->is_state(st_turn_around) ||
                this->is_state(st_crawl) || this->is_state(st_crouch) ||
                this->is_state(st_hold_light) || this->is_state(st_camera_zoom)) {
                if (m_horz_speed <= 0) {
                    k = FX32_CONST(8);
                } else {
                    scale = s_current_flow_scales[idx];
                    k = FX_MUL(scale, m_horz_speed);
                }
                m_pos.x += FX_MUL(k, dir.x);
                m_pos.z += FX_MUL(k, dir.z);
            }
        } else {
            if (this->is_state(st_fall) || this->is_state(st_cannon)) return 1;
            vel.x = FX_MUL(m_horz_speed, SIN(m_prev_angle.y));
            vel.x += FX_MUL(dir.x, FX32_CONST(2.5));
            vel.z = FX_MUL(m_horz_speed, COS(m_prev_angle.y));
            vel.z += FX_MUL(dir.z, FX32_CONST(2.5));
            m_prev_angle.y = CoreLib::atan2(vel.x, vel.z);
            m_horz_speed = vec3_horz_len(&vel);
        }
        return 1;
    }
    return 0;
}

#undef SIN
#undef COS

int daPly_c::update_quicksand() {
    int state = m_surface_type;
    int inc;

    if (state == 1) {
        if (m_is_metal != 0) state = 8;
    }

    if (state < 6 || state > 9) {
        if (!this->is_state(st_dead_pit)) {
            m_sink_depth = 0;
        }
        return 0;
    }

    if (m_is_airborne != 0 || this->is_in_air() || m_climb_clsn != 0 || m_is_mega != 0 ||
        m_is_no_control != 0) {
        return 0;
    }

    m_quicksand_run_flags |= 1;

    if (is_riding_shell(this) || m_quicksand_run_timer != 0) {
        m_sink_depth = 0;
        return 0;
    }

    inc = FX32_CONST(0.25);
    if (this->is_state(daPly_c::s_state_wait) || this->is_state(st_wait_quicksand)) {
        inc = FX32_CONST(0.5);
    }

    if (this->is_state(st_land)) {
        if (was_state(&st_jump_quicksand) == 0) {
            m_quicksand_jump_timer = 2;
        }
    }

    if (m_sink_depth < FX32_CONST(1.0625)) m_sink_depth = FX32_CONST(1.0625);

    switch (state) {
    case 6:
        m_sink_depth += inc;
        if (m_sink_depth >= FX32_CONST(10)) m_sink_depth = FX32_CONST(10);
        break;
    case 7:
        m_sink_depth += inc;
        if (m_sink_depth >= FX32_CONST(60)) m_sink_depth = FX32_CONST(60);
        break;
    case 8:
        m_sink_depth += inc;
        if (m_sink_depth < FX32_CONST(160))
            break;
        /* fallthrough */
    case 9:
        die(3);
        return 1;
    default:
        m_sink_depth = 0;
        break;
    }
    return 0;
}

/* Any other floor that carries a path id: the same direction-from-path push as
 * apply_current_flow (speed class table s_floor_push_speeds). Skipped for metal, for no-control
 * when p1 is set, for two states and on surface type 0xb. Called from
 * update_pos_with_surface_forces and st_dead_pit_main. */
int daPly_c::apply_floor_path_push(int p1) {
    typedef unsigned char u8;
    typedef unsigned short u16;
    typedef short s16;
    typedef unsigned int u32;
    typedef int s32;
    if (this->m_is_metal != 0 || (this->m_is_no_control != 0 && p1 != 0) || this->is_state(st_shell) || this->is_state(st_debug_fly))
        return 0;

    if (this->m_surface_type == SURFACE_TYPE_CURRENT)
        return 0;

    if (m_floor_path_id != CLPS_NO_PATH) {
        s32 s;
        s32 i_x, i_y;
        s32 w;
        u32 idx;
        int numNodes;
        int i;
        int a_h, a_v;
        FxVec3 nodes[3];
        PathRef path;

        path.from_id(m_floor_path_id);
        numNodes = path.count_points();

        for (i = 0; i < numNodes; i++) {
            path.get_node(nodes[i], i);
        }

        idx = path.get_param() & U8_MAX;
        if (idx >= 4)
            idx = 1;

        a_h = vec3_horz_angle(&nodes[0], &nodes[1]);
        a_v = vec3_vert_angle(&nodes[0], &nodes[1]);

        i_y = (u16)a_v >> 4;
        i_x = (u16)a_h >> 4;

        w = s_floor_push_speeds[idx] << 12;

        this->m_pos.y += FX_MUL(w, FX_SinCosTable_[i_y * 2]);
        s = FX_MUL(w, FX_SinCosTable_[i_y * 2 + 1]);
        this->m_pos.x += FX_MUL(s, FX_SinCosTable_[i_x * 2]);
        this->m_pos.z += FX_MUL(s, FX_SinCosTable_[i_x * 2 + 1]);

        return 1;
    }

    return 0;
}

#undef AT

extern "C" {
extern daPly_c::MachineState st_crawl;
}

int daPly_c::get_floor_class() {

    int floor_class = this->m_floor_class;
    if (this->is_state(st_crawl) && this->m_floor_normal.y > FX32_CONST(0.5)) {
        if (floor_class == 0)
            floor_class = 2;
    }
    return floor_class;
}

void daPly_c::begin_sliding(u32 arg) {
    int butt_slide;

    if (this->is_state(st_butt_slide)) return;
    if (this->is_state(st_stomach_slide)) return;

    butt_slide = 0;
    if (arg == 3) {
        if (angle_delta(this->m_floor_angle, this->m_angle.y) < DEG(90))
            butt_slide = 1;
    } else {
        if (arg & 1)
            butt_slide = 1;
    }

    if (butt_slide) {
        this->change_state(st_butt_slide);
    } else {
        this->change_state(st_stomach_slide);
        this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
}

int daPly_c::should_begin_sliding() {
    unsigned short above_slide = m_state_flags & 1;
    if (above_slide) {
        if (m_floor_class == 5)
            return 1;
        if (this->m_horz_speed < 0)
            return 1;
        if (is_facing_downhill())
            return 1;
    }
    return 0;
}

int daPly_c::is_facing_downhill() {
    return angle_delta(m_floor_angle, this->m_angle.y) <= DEG(90);
}

int daPly_c::apply_slope_accel() {
    int horz_len;
    int ang_diff;
    int sel;
    int slope_accel;
    int speed;
    int accel;
    int ret;

    horz_len = vec3_horz_len(&m_floor_normal);
    ang_diff = angle_delta(m_floor_angle, this->m_prev_angle.y);

    if (m_walk_timer != 0) {
        if (m_floor_class == 0)
            return m_floor_class;
    }

    sel = get_floor_class();
    ret = slope_is_steep(sel, m_floor_normal.y);
    if (ret == 0)
        return ret;

    sel = 0;
    if (!this->is_state(st_dead_hit))
        sel = get_floor_class();
    if (this->is_state(st_shell)) {
        if (sel == 4)
            sel = 0;
    }

    switch (sel) {
    case 4:
    case 5:
        slope_accel = FX32_TRUNC(5.3);
        break;
    case 3:
        slope_accel = FX32_CONST(2.7);
        break;
    case 0:
    default:
        slope_accel = FX32_CONST(1.7);
        break;
    case 1:
    case 2:
        slope_accel = 0;
        break;
    }

    speed = this->m_horz_speed - FX32_CONST(19);
    if (speed < FX32_CONST(1.0))
        speed = FX32_CONST(1.0);
    if (speed >= FX32_CONST(1.5))
        speed = FX32_CONST(1.5);

    accel = FX_MUL(slope_accel, speed);

    if (ang_diff < DEG(90)) {
        int *p = &this->m_horz_speed;
        int v = *p + FX_MUL(accel, horz_len);
        *p = v;
        return v;
    } else {
        int *p = &this->m_horz_speed;
        int v = *p - FX_MUL(accel, horz_len);
        *p = v;
        return v;
    }
}

/* Called each frame by the slide states (st_slide_kick, st_butt_slide, st_stomach_slide): when
 * the player is within 0xb4000 of the floor (0x28000 while sliding on the ground) snaps m_pos.y
 * to m_ground_y and reports success. */
int daPly_c::snap_to_slide_ground() {
    if (m_is_airborne == 0)
        return 1;
    if (m_slide_type != 0) {
        int d = this->m_pos.y - m_ground_y;
        if (d < FX32_CONST(180) && d >= 0) {
            this->m_pos.y = m_ground_y;
            return 1;
        }
    } else if (m_is_sliding_on_ground != 0) {
        int d = this->m_pos.y - m_ground_y;
        if (d < FX32_CONST(40)) {
            this->m_pos.y = m_ground_y;
            return 1;
        }
    }
    return 0;
}

/* Ground slide: the floor's slope push plus stick steering. Returns 0 once the player is below
 * the stop speed on a floor that is not slippery. */
int daPly_c::update_sliding(int arg) {
    extern PadInputState g_controller_inputs[];
    FxVec3 slide;
    FxVec3 ray_start;
    FxVec3 ray_end;
    FxVec3 vel;
    int a;
    int t;
    int b;
    int v;
    int spd;
    int r5v;
    int r4v;
    int ang;

    if (this->m_is_airborne != 0)
        return 0;
    if ((this->m_floor_normal.y | this->m_horz_speed) == 0)
        return 0;

    a = 0;
    b = a;
    if (g_controller_inputs[g_active_player_slot].mag >= FX32_CONST(0.125)) {
        s16 d = (s16)(this->m_desired_angle_y - this->m_prev_angle.y);
        int j = ((u16)d >> 4) * 2;
        a = FX_SinCosTable_[j + 1];
        b = FX_SinCosTable_[j];
    }

    t = slope_get_slide_loss_factor(this->get_floor_class());
    t = t + FX_MUL(g_controller_inputs[g_active_player_slot].mag, FX_MUL(a, 82));

    v = slope_get_slide_accel(this->get_floor_class());
    {
        int j = ((u16)m_prev_angle.y >> 4) * 2;
        spd = this->m_horz_speed;
        r5v = FX_MUL(spd, FX_SinCosTable_[j]);
        r4v = FX_MUL(spd, FX_SinCosTable_[j + 1]);
    }

    if (this->m_slide_type != 0) {
        if (g_controller_inputs[g_active_player_slot].touching != 0) {
            int m = (b < 0) ? -b : b;
            s16 s2;
            if (m < FX32_CONST(0.0625))
                b = 0;
            s2 = g_controller_inputs[g_active_player_slot].mag;
            if (s2 < FX32_CONST(0.25))
                m_angle_y_speed = FX_MUL(b, 100);
            else if (s2 < FX32_CONST(0.5))
                m_angle_y_speed = FX_MUL(b, 200);
            else if (s2 < FX32_CONST(0.75))
                m_angle_y_speed = FX_MUL(b, 400);
            else
                m_angle_y_speed = FX_MUL(b, FX32_CONST(0.1875));
        } else {
            m_angle_y_speed = FX_MUL(b, 544);
        }
    } else {
        m_angle_y_speed = (int)((((long long)b << 8) + FX32_CONST(0.5)) >> 12);
    }

    slide.x = FX_MUL(v, FX_SinCosTable_[((u16)m_floor_angle >> 4) * 2]);
    slide.z = FX_MUL(v, FX_SinCosTable_[((u16)m_floor_angle >> 4) * 2 + 1]);
    {
        int len = vec3_horz_len(&m_floor_normal);
        slide.x = FX_MUL(slide.x, len);
        slide.z = FX_MUL(slide.z, len);
    }

    if ((this->m_clsn_flags & 2) != 0 && (u16)(this->m_state_flags & 1) == 0 && this->m_horz_speed <= FX32_CONST(16)) {
        int slide_angle = CoreLib::atan2(slide.x, slide.z);
        dBgCh_Lin ray;
        {
            int tz, ty, tx;
            int pos_x = this->m_pos.x;
            int p64 = this->m_pos.z;
            int j = ((u16)slide_angle >> 4) * 2;
            int pos_y = this->m_pos.y;
            VecFx32 t;
            t.x = pos_x;
            t.y = pos_y + FX32_CONST(50);
            t.z = p64;
            ray_start.x = t.x;
            ray_start.y = t.y;
            ray_start.z = t.z;
            tx = FX_SinCosTable_[j] * 70 + this->m_pos.x;
            tz = FX_SinCosTable_[j + 1] * 70 + this->m_pos.z;
            ty = this->m_pos.y + FX32_CONST(50);
            ray_end.x = tx;
            ray_end.y = ty;
            ray_end.z = tz;
        }
        ray.set_obj_and_line(ray_start, ray_end, this);
        if (ray.detect_clsn() != 0) {
            slide.x = 0;
            slide.z = 0;
        }
    }

    {
        int s1 = r5v + slide.x;
        int s2 = r4v + slide.z;
        int fx = FX_MUL(s1, t);
        int fz = FX_MUL(s2, t);
        vel.x = fx;
        vel.z = fz;
        ang = CoreLib::atan2(fx, fz);
    }
    this->m_horz_speed = vec3_horz_len(&vel);
    if (this->m_horz_speed > FX32_CONST(100))
        this->m_horz_speed = FX32_CONST(100);
    this->m_prev_angle.y = (s16)(ang + this->m_angle_y_speed);
    {
        s16 cur = this->m_prev_angle.y;
        if (angle_delta(cur, this->m_angle.y) >= DEG(90))
            cur = (s16)(this->m_prev_angle.y + DEG(180));
        approach_angle(&this->m_angle.y, cur, 8, DEG(90), 16);
    }
    {
        int s = this->m_horz_speed;
        if (s < 0)
            s = -s;
        if (s < arg) {
            if (slope_is_steep(this->get_floor_class(), this->m_floor_normal.y) == 0) {
                this->m_horz_speed = 0;
                return 0;
            }
            if (this->m_slide_type != 0)
                this->m_horz_speed = arg;
        }
    }
    return 1;
}

int daPly_c::floor_is_slippery() {
    int t;
    int floorDist;
    if ((m_clsn_flags & 1) == 0)
        return 0;
    floorDist = m_ground_y - this->m_pos.y;
    if (floorDist < 0)
        floorDist = -floorDist;
    if (floorDist >= FX32_CONST(80))
        return 0;
    switch (get_floor_class()) {
    case 4: t = 4033; break;
    case 5: t = 4095; break;
    case 3: t = 3844; break;
    default:
    case 0: t = 3227; break;
    case 1:
    case 2: t = 0; break;
    }
    if (m_floor_normal.y <= t) {
        (this->m_state_flags) |= 1;
        return 1;
    }
  return 0;
}

/* Sets m_is_in_shallow_water from the water surface height y, splashes (or the Mega ripple) when
 * that changes while airborne, and once the player is 0x64000 below the surface enters
 * st_swim (st_metal_water_ground for metal or Mega). Called from check_ground_events. */
int daPly_c::check_water_entry(int y) {
    int flag = (this->m_is_in_shallow_water != 0);

    this->m_is_in_shallow_water = 0;
    if (y == (int)PLY_NO_FLOOR_Y) return 0;

    if (this->m_is_underwater != 0) flag = 1;
    if (y >= this->m_pos.y + FX32_CONST(10)) {
        this->m_is_in_shallow_water = 1;
    }

    if (flag != (this->m_is_in_shallow_water != 0)) {
        if (this->m_is_airborne != 0) {
            if (this->m_is_mega == 0) {
                coop_new_splash(this->m_pos.x, y, this->m_pos.z);
            } else {
                this->m_particle1 = coop_new_check_water_ripple(
                    this->m_particle1, PTCL_MEGA_SPLASH, this->m_pos.x, g_water_height, this->m_pos.z, 0);
            }
        }
    }

    if (((y - FX32_CONST(100)) >> 12) < (this->m_pos.y >> 12))
        return 0;
    if (this->m_speed.y > 0)
        return 0;

    if (this->m_is_balloon != 0 || (this->is_state(st_cannon) && this->m_state_step < 2) || this->m_is_underwater != 0 || this->is_state(st_metal_water_ground) || this->is_state(st_metal_water_water) || this->is_state(st_teleport)) {
        return 0;
    }

    if (this->try_no_control_splash()) return 1;

    this->m_walk_timer = 15;
    if (this->m_is_metal != 0 || this->m_is_mega != 0) {
        this->change_state(st_metal_water_ground);
    } else {
        this->change_state(st_swim);
        this->m_jump_combo_timer = 20;
    }

    spawn_water_splash();
    apply_pending_hat_character();
    return 1;
}

/* The per-frame floor check, called from update_ground_collision: death barrier, endless
 * stairs, race timer start and finish lines, lava burn, quicksand, check_water_entry, ledge
 * grab behind and slippery floor, each able to change the state. */
int daPly_c::check_ground_events() {
    int r;
    switch (this->m_surface_type) {
    case 4:

    case 5:
        if ((r = this->check_death_barrier()) != 0) {
            return r;
        }
        break;

    case 19:
        if ((r = try_enter_wind_carry()) != 0) {
            return r;
        }
        if ((r = this->check_death_barrier()) != 0) {
            return r;
        }
        break;

    case 18:
        if ((r = this->loop_endless_stairs()) != 0) {
            return r;
        }
        break;

    case 15:
        if (g_show_race_timer != 0) {
            break;
        }
        g_race_timer.reset_timer();
        g_show_race_timer = 1;
        g_race_timer.start_timer();
        break;

    case 16:
        if (g_race_timer.m_is_running == 0) {
            break;
        }
        g_race_timer.stop_timer();
        {
            unsigned long long t = g_race_timer.get_time();
            if (((t << 6) / RACE_TIMER_CLOCK_HZ) > RACE_STAR_TIME_LIMIT_SECONDS) {
                break;
            }
        }
        {
            FxVec3 pos(m_pos.x, m_pos.y + FX32_CONST(130), m_pos.z);
            spawn(da_ply_actor_star, 66, pos, 0, this->m_area_id, -1);
        }
        break;
    }

    if (g_current_sublevel == SUBLEVEL_KOOPA2_BOSS) {
        if ((this->m_pos.y) < (-FX32_CONST(1000))) {
            this->m_pos.y = -FX32_CONST(1000);
            if ((r = this->try_enter_burn_lava_state()) != 0) {
                return r;
            }
        }
    }
    if (this->m_mesh_clsn.is_on_ground()) {
        if (this->m_probed_surface_type == 1) {
            int d = (this->m_pos.y) - (this->m_probed_ground_y);
            if (d < 0) {
                d = -d;
            }
            if (d < FX32_CONST(2)) {
                if ((r = this->try_enter_burn_lava_state()) != 0) {
                    return r;
                }
            }
        }
        if ((r = this->update_quicksand()) != 0) {
            return r;
        }
    }
    if ((r = this->check_water_entry(this->m_water_surface_y)) != 0) {
        return r;
    }
    if ((r = try_grab_ledge_behind()) != 0) {
        return r;
    }
    return this->floor_is_slippery();
}

/* In sublevels 0xc and 0x2e switches the sub sound by m_ground_sound_type and sets
 * m_ground_sub_sound_active. Called from update_ground_collision. */
void daPly_c::update_ground_sub_sound() {
    unsigned int music_volume, sub_volume;
    int fx;
    if (g_current_sublevel != SUBLEVEL_TERESA_HOUSE && g_current_sublevel != SUBLEVEL_EX_L_MAP)
        return;
    switch (m_ground_sound_type) {
    case GROUND_SOUND_SUBMUSIC_A:
        music_volume = SUBMUSIC_A_MUSIC_VOLUME;
        sub_volume = SUBMUSIC_A_SUB_VOLUME;
        fx = (g_sub_volume >> 12 > SUBMUSIC_A_SUB_VOLUME) ? FX32_CONST(8.7) : FX32_CONST(0.8198);
        m_ground_sub_sound_active = 1;
        break;
    case GROUND_SOUND_SUBMUSIC_B:
        m_ground_sub_sound_active = 1;
        music_volume = 0;
        sub_volume = SOUND_VOLUME_MAX;
        fx = FX32_CONST(8.7);
        break;
    default:
        fx = FX32_CONST(1.2698);
        music_volume = SOUND_VOLUME_MAX;
        sub_volume = 0;
        break;
    }
    if (m_ground_sub_sound_active == 0)
        return;
    if (coop_ground_sub(NCS_BGM_MERRY, music_volume, sub_volume, fx, 0) == 0) /* sm64ds-coop: Sound::play_sub, ours only */
        return;
    if (m_ground_sound_type == GROUND_SOUND_SUBMUSIC_A) return;
    if (m_ground_sound_type != GROUND_SOUND_SUBMUSIC_B)
        m_ground_sub_sound_active = 0;
}

/* While more than 0x64000 below m_toxic_surface_y, hurts the player on a timer and plays the
 * low-health warning loop at health 2 or less. Called from probe_surfaces. */
void daPly_c::update_toxic_damage() {
    typedef unsigned char u8;
    if (m_is_metal != 0) return;
    {
        int lim = m_toxic_surface_y;
        if (lim != (int)PLY_NO_FLOOR_Y && this->m_pos.y < lim - FX32_CONST(100)) {
            if (!is_vulnerable())
                return;
            if (m_is_airborne != 0)
                return;
            if (this->get_health() <= 2)
                m_surface_sound_handle =
                    coop_alarm_long(m_surface_sound_handle, 2, NCS_SE_SYS_ALARM_LV, m_cam_space_pos, 0); /* sm64ds-coop: Sound::play_long, ours only */
            if (m_damage_tick_timer != 0) {
                m_damage_tick_timer--;
                return;
            }
            {
                FxVec3 v;
                v.x = this->m_pos.x;
                v.y = this->m_pos.y;
                v.z = this->m_pos.z;
                if (!this->hurt(v, 0, 0, 1, 0, 0))
                    return;
            }
            Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_S, m_cam_space_pos);
            if (take_damage(PLAYER_HEALTH_UNIT, 0) != 0 && this->get_health() == 0)
                die(5);
            m_damage_tick_timer = 64;
            return;
        }
    }
    m_damage_tick_timer = 0;
}

/* Resets m_probed_ground_y, m_ground_y and m_water_surface_y, casts the ground probe from 0xa0000
 * above the player and the water and toxic probe from 0x12c000 above, then runs
 * update_toxic_damage. Called from update_ground_collision and snap_to_ground. */
void daPly_c::probe_surfaces() {
    dBgCh_Gnd rg;
    FxVec3 pos;
    int saved_y;

    saved_y = PLY_NO_FLOOR_Y;
    if (is_in_no_control_kind(7) || is_in_no_control_kind(PLAYER_NOCTRL_ENTER_STAR_DOOR) || is_in_no_control_kind(PLAYER_NOCTRL_UNLOCK_KEY_DOOR) || is_in_no_control_kind(PLAYER_NOCTRL_UNLOCK_STAR_DOOR))
        saved_y = m_pos.y;
    m_probed_ground_y = PLY_NO_FLOOR_Y;
    m_ground_y = m_probed_ground_y;
    m_water_surface_y = PLY_NO_FLOOR_Y;
    {
        int t = m_pos.y + FX32_CONST(160);
        if (t >= m_toxic_surface_y)
            m_toxic_surface_y = PLY_NO_FLOOR_Y;
    }
    m_probed_surface_type = 0;
    m_surface_type = m_probed_surface_type;
    m_floor_class = 0;
    {
        int z = m_pos.z;
        int y = m_pos.y + FX32_CONST(160);
        int x = m_pos.x;
        pos.x = x;
        pos.y = y;
        pos.z = z;
    }
    rg.set_obj_and_pos(pos, this);
    if (rg.detect_clsn()) {
        {
            dBgPi floor(rg);
            set_floor_surface_info(floor);
        }
        m_probed_ground_y = rg.clsn_y;
        m_ground_y = m_probed_ground_y;
        m_probed_surface_type = m_surface_type;
    }

    pos.y = m_pos.y + FX32_CONST(300);
    rg.start_detecting_water();
    rg.start_detecting_toxic();
    rg.stop_detecting_ordinary();
    rg.set_obj_and_pos(pos, this);
    if (rg.detect_clsn()) {
        if (clps_is_water((int *)&rg.surface) != 0) {
            m_water_surface_y = rg.clsn_y;
            g_water_height = m_water_surface_y;
        }
        if (clps_is_toxic((int *)&rg.surface) != 0) {
            m_toxic_surface_y = rg.clsn_y;
        }
    }

    m_state_flags &= ~1;
    m_state_flags &= ~0x10;
    update_toxic_damage();

    if (saved_y != (int)PLY_NO_FLOOR_Y)
        m_ground_y = saved_y;
}

void daPly_c::set_floor_surface_info(const dBgPi &hit) {
    FxVec3 v;
    m_floor_path_id = hit.surface.clps.get_path_id();
    m_surface_type = hit.surface.clps.get_surface_type();
    m_floor_camera_behavior = hit.surface.clps.get_camera_behavior();
    m_floor_view_id = hit.surface.clps.get_view_id();
    m_ground_sound_type = hit.surface.clps.get_sound_type();
    if (m_floor_class == 1)
        return;
    m_floor_class = hit.surface.clps.get_floor_class();
    hit.surface.copy_normal_to(v);
    m_floor_normal.x = v.x;
    m_floor_normal.y = v.y;
    m_floor_normal.z = v.z;
    m_floor_angle = CoreLib::atan2(m_floor_normal.x, m_floor_normal.z);
}

/* Samples the ground 5 units ahead of and behind the player along m_prev_angle.y + angle and
 * returns the atan2 of the height difference over 0xa000. Called from tilt_to_floor. */
int daPly_c::get_slope_angle(int angle) {
    FxVec3 v1;
    FxVec3 v2;
    int idx = (unsigned short)(short)(m_prev_angle.y + angle);
    int y1 = m_pos.y;
    int y2 = y1;
    idx >>= 4;
    short dx = FX_SinCosTable_[idx * 2];
    short dy = FX_SinCosTable_[idx * 2 + 1];
    int ox = dx * 5;
    int oy = dy * 5;
    dBgCh_Gnd rg;
    {
        int z = m_pos.z + oy;
        int y = m_pos.y + FX32_CONST(100);
        int x = m_pos.x + ox;
        v1.x = x;
        v1.y = y;
        v1.z = z;
    }
    rg.set_obj_and_pos(v1, this);
    if (rg.detect_clsn()) y1 = rg.clsn_y;
    {
        int z = m_pos.z - oy;
        int x = m_pos.x - ox;
        int y = m_pos.y + FX32_CONST(100);
        v2.x = x;
        v2.y = y;
        v2.z = z;
    }
    rg.set_obj_and_pos(v2, this);
    if (rg.detect_clsn()) y2 = rg.clsn_y;
    {
        int r = CoreLib::atan2(y1 - y2, DEG(225));
        return r;
    }
}

/* On the ground, tilts m_angle.x/z to the floor normal through get_slope_angle, scaled by
 * speed when p1 is set. */
void daPly_c::tilt_to_floor(int p1) {
    if (m_is_airborne != 0)
        return;
    if (m_floor_normal.y == 0)
        return;
    {
        int a = get_slope_angle(0);
        int idx = (unsigned short)a >> 4;
        int sinv = FX_SinCosTable_[idx * 2 + 1];
        int nx = m_floor_normal.x;
        int nz = m_floor_normal.z;
        FxVec3 v;
        v.x = nx;
        v.y = sinv;
        v.z = nz;
        m_angle.x = get_pitch_along_heading(&v, m_angle.y);
        m_angle.z = get_pitch_along_heading(&v, (short)(m_angle.y - DEG(90)));
    }
    if (p1 == 0) return;
    {
        int r0v = scale_by_char_factor(FX32_CONST(40));
        int divr = (m_horz_speed << 12) / r0v;
        m_angle.x = (short)FX_MUL(m_angle.x, divr);
        m_angle.z = (short)FX_MUL(m_angle.z, divr);
    }
}

/* Casts a line dist ahead at the given height and returns 1 only for a vertical wall (normal
 * y 0). Called from try_enter_on_wall, try_enter_wall_slide, st_jump_init and st_throw_main. */
int daPly_c::is_wall_ahead(int dist, int height) {
    int angle = (unsigned short)m_angle.y;
    dBgCh_Lin line;
    int k = angle >> 4;
    int cs = FX_SinCosTable_[k * 2];
    int sn = FX_SinCosTable_[k * 2 + 1];
    FxVec3 v1(this->m_pos.x, this->m_pos.y + (height << 12), this->m_pos.z);
    FxVec3 v2(dist * cs + this->m_pos.x, this->m_pos.y + (height << 12), dist * sn + this->m_pos.z);
    FxVec3 nrm;
    line.set_obj_and_line(v1, v2, this);
    if (!line.detect_clsn()) {
        return 0;
    }
    line.surface.copy_normal_to(nrm);
    if (nrm.y != 0) {
        return 0;
    }
    return 1;
}

/* On the ground, facing a wall within angle_delta 0x4000, from st_walk or st_on_wall: sets the
 * step from the angle and enters st_on_wall. Called from check_wall_hit. */
int daPly_c::try_enter_on_wall(int ang) {
    extern PadInputState g_controller_inputs[];
    int d;
    int a = ang;

    if (this->m_is_airborne != 0) return 0;
    if (this->should_begin_sliding() != 0) {
        this->begin_sliding(3);
        return 0;
    }
    if (!this->is_state(st_walk)) {
        if (!this->is_state(st_on_wall)) return 0;
    }
    if (this->is_wall_ahead(80, 50) == 0)
        return 0;

    a = (int)(a + DEG(180));
    d = angle_delta(this->m_desired_angle_y, (s16)a);
    if (d < DEG(90)) {
        if (d < DEG(30)) {
            if (this->is_state(st_on_wall)) {
                if (this->m_state_step == 2) return 0;
            }
            if (g_controller_inputs[g_active_player_slot].mag == 0)
                return 0;
            this->m_state_step = 2;
        } else {
            if (this->is_state(st_on_wall)) {
                if (this->m_state_step != 2) return 0;
            }
            this->m_state_step = 0;
            if ((s16)a == (s16)(this->m_angle.y + d)) {
                this->m_state_step = 1;
            }
        }
        m_angle.y = a;
        this->change_state(st_on_wall);
        return 1;
    }
    return 0;
}

/* Airborne and moving horizontally at 0x3000 or more without rising: Mario enters
 * st_wall_slide when a wall is ahead, other characters bounce back into st_fall. Called from
 * check_wall_hit. */
int daPly_c::try_enter_wall_slide(int arg) {
    int a;
    int p;

    if ((u16)(this->m_state_flags & PLAYER_SF_NO_WALL_SLIDE) || !this->m_is_airborne || (this)->is_hanging_from_ceiling() ||
        this->m_is_mega || is_flying() || this->m_eating_player || this->m_is_underwater)
        return 0;

    if (angle_delta(arg, this->m_prev_angle.y) < DEG(135))
        return 0;

    if (this->is_state(st_water_jump) || m_is_taking_damage || this->m_is_no_control)
        return 0;

    if (this->m_horz_speed < FX32_CONST(3))
        return 0;

    if (this->m_speed.y > 0)
        return 0;

    a = arg + DEG(180);
    p = this->m_prev_angle.y;
    this->m_angle_y_speed = (s16)(p - (s16)(p - a) * 2);
    this->m_angle.y = (s16)a;
    this->m_prev_angle.y = this->m_angle.y;

    if (create_param == PLAYER_CHAR_MARIO) {
        if (this->is_wall_ahead(60, 120))
            this->change_state(st_wall_slide);
    } else {
        if (this->is_wall_ahead(100, 150)) {
            this->m_horz_speed = -FX32_CONST(18);
            this->change_state(st_fall);
        } else {
            this->m_horz_speed = 0;
        }
    }
    return 1;
}

extern "C" {
/* Bounces the move angle off the wall (mirrored about the wall angle) and keeps 7/8 of the
 * speed, at least 4.0. */
int player_reflect_off_wall(daPly_c *p, int x) {
    p->m_prev_angle.y = (short)((x << 1) - p->m_prev_angle.y + DEG(180));
    p->m_horz_speed = FX_MUL(p->m_horz_speed, FX32_CONST(0.875));
    if (p->m_horz_speed < FX32_CONST(4))
        p->m_horz_speed = FX32_CONST(4);
    return 1;
}
}

/* Flips the heading away from the wall, enters st_hurt with no damage and spawns
 * PTCL_WALL_BONK. Called from try_wall_bonk, st_shell_main and st_cannon_main. */
void daPly_c::start_wall_bonk(int dmg) {
    typedef int Fx12;
    FxVec3 out;
    FxVec3 offset;
    Vector316 vec;

    Audio::play_bank0(NCS_SE_PT_WALL_HIT, m_cam_space_pos);
    m_angle.y = m_prev_angle.y;
    m_angle.z = 0;
    m_angle.x = m_angle.z;
    m_state_step = 0;
    if (m_is_airborne) {
        m_state_step += 2;
    }
    m_angle.y = (short)(dmg * 2 - m_angle.y);
    m_prev_angle.y = (short)(m_angle.y + DEG(180));
    m_horz_speed = FX32_CONST(10);
    m_state_step |= 0x20;
    m_hurt_damage = 0;
    this->change_state(st_hurt);

    offset.x = 0;
    offset.y = FX32_CONST(50);
    offset.z = FX32_CONST(40);
    vec3_rotate_y_and_translate(&out, &m_pos, (short)(dmg + DEG(180)), &offset);

    {
        int idx = ((unsigned short)dmg >> 4);
        vec.x = FX_SinCosTable_[idx * 2];
        vec.z = FX_SinCosTable_[idx * 2 + 1];
        vec.y = 0;
        coop_particle_new(0, PTCL_WALL_BONK, out.x, out.y, out.z, (const Vector316f *)(&vec),
                              0);
    }
    take_damage(0, 1);
}

/* Dive, stomach slide, butt slide, long jump, fly and cannon-launch states hitting a wall
 * above speed 0x10000 call start_wall_bonk; on a slide-type 1 floor it reflects the heading
 * instead (player_reflect_off_wall). Called from check_wall_hit. */
int daPly_c::try_wall_bonk(int arg) {
    if (this->m_slide_type == 1)
        return player_reflect_off_wall(this, arg);

    if (this->m_is_no_control)
        return 0;

    if (this->is_state(st_dive) || this->is_state(st_stomach_slide) ||
        this->is_state(st_butt_slide) || this->is_state(st_long_jump) ||
        this->is_being_shot_out_of_cannon() || this->is_state(st_fly)) {
        if (this->m_horz_speed <= FX32_CONST(16))
            return 0;

        if (this->is_being_shot_out_of_cannon())
            ((TerrainContactEvent *)&m_mesh_clsn)->notify_wall_hit_by_cannon_blasted_char(this);
    } else {
        return 0;
    }

    this->start_wall_bonk(arg);
    return 1;
}

/* The wall-contact dispatcher: try_wall_bonk, then try_enter_wall_slide, then try_enter_on_wall.
 * Called from update_mesh_collision. */
int daPly_c::check_wall_hit() {
    int ang;
    if (this->m_is_underwater || this->m_is_balloon)
        return 0;
    if (this->m_wall_normal.y)
        return 0;
    if (m_climb_clsn || m_is_taking_damage)
        return 0;
    ang = CoreLib::atan2(this->m_wall_normal.x, this->m_wall_normal.z);
    if (angle_delta(ang, this->m_prev_angle.y) < DEG(135))
        return 0;
    if (this->try_wall_bonk(ang))
        return 1;
    if (is_holding_object(this) || is_riding_shell(this))
        return 0;
    if (this->try_enter_wall_slide(ang))
        return 1;
    return this->try_enter_on_wall(ang);
}

/* Casts a line between the two points and, when it hits a floor of class 1, moves the player
 * to the hit and sets m_snap_to_floor. Called from snap_to_ground. */
int daPly_c::snap_to_floor_along_line(FxVec3 *start, FxVec3 *end) {
    dBgCh_Lin line;
    line.set_obj_and_line(*start, *end, this);
    if (line.detect_clsn()) {
        if (line.surface.clps.get_floor_class() == 1) {
            ::FxVec3 clsn_pos = line.get_clsn_pos();
            m_pos.x = clsn_pos.x;
            m_pos.y = clsn_pos.y;
            m_pos.z = clsn_pos.z;
            m_snap_to_floor = 1;
            return 1;
        }
    }
    return 0;
}

/* Keeps the player glued to a class-1 floor as he walks over its edge: snaps within 0xc8000,
 * otherwise probes behind him with snap_to_floor_along_line. Called from update_ground_collision. */
int daPly_c::snap_to_ground() {
    FxVec3 half_step;
    FxVec3 pos;
    u8 f70f;
    s32 pos_y;
    s32 d;
    s32 ground_y;
    s32 xx;
    s32 zz;
    int idx;

    f70f = m_snap_to_floor;

    if (m_ground_y == (s32)PLY_NO_FLOOR_Y) {
        if (f70f == 0)
            return 0;

        VEC_Subtract(&m_pos, &m_pre_clsn_pos, &half_step);
        half_step.x >>= 1;
        half_step.y >>= 1;
        half_step.z >>= 1;
        VEC_Add(&m_pre_clsn_pos, &half_step, &m_pos);
        probe_surfaces();

        if (m_ground_y == (s32)PLY_NO_FLOOR_Y)
            return 0;
    }

    if (m_water_surface_y != (s32)PLY_NO_FLOOR_Y)
        return 0;

    if (this->is_state(st_walk) || this->is_state(st_turn_around) || this->is_state(st_shell) || (this->is_state(st_hold_light) && (this->is_anim(PLAYER_ANIM_CARRY_WAIT) | this->is_anim(PLAYER_ANIM_N_CARRY_WAIT)) == 0) || this->is_state(st_crouch) || this->is_state(st_crawl) || this->is_state(st_burn_fire))
    {
        if (m_floor_class == 1 && m_floor_normal.y < 4095) {
            ground_y = m_ground_y;
            pos_y = this->m_pos.y;
            d = pos_y - ground_y;
            if (d < 0) d = -d;
            if (d < FX32_CONST(200)) {
                this->m_pos.y = ground_y;
                m_snap_to_floor = 1;
                return 1;
            }

            if (f70f == 0) {
                idx = (u16)(s16)(this->m_prev_angle.y + DEG(180)) >> 4;
                zz = FX_SinCosTable_[idx * 2 + 1] * 80 + this->m_pos.z;
                xx = FX_SinCosTable_[idx * 2] * 80 + this->m_pos.x;
                pos.x = xx;
                pos.y = pos_y;
                pos.z = zz;
                if (snap_to_floor_along_line(&m_pos, &pos))
                    return 1;
            }
        }

        if (f70f == 1) {
            d = this->m_pos.y - m_ground_y;
            if (d < 0) d = -d;
            if (d < FX32_CONST(200))
                this->m_pos.y = m_ground_y;
        }
    }

    m_snap_to_floor = 0;
    return 0;
}

/* Runs the player's m_mesh_clsn (water detection, vanish-surface handling, floor results),
 * then try_grab_ledge and check_wall_hit. Called from update_ground_collision. */
void daPly_c::update_mesh_collision(int force_grounded) {
    int ret;
    FxVec3 v;
    FxVec3 wn;
    dBgPi *fr;

    d_bg_ch_actr_latch_ground_normal(&m_mesh_clsn);
    m_mesh_clsn.stop_detecting_water();

    if (is_riding_shell(this) || m_detect_water || m_is_balloon)
        m_mesh_clsn.start_detecting_water();

    m_mesh_clsn.stop_ignoring_vanish_surfaces();

    if (m_is_vanish)
        m_mesh_clsn.start_ignoring_vanish_surfaces();

    m_mesh_clsn.stop_skipping_edge_filter();

    if (m_is_mega)
        m_mesh_clsn.start_skipping_edge_filter();

    m_mesh_clsn.stop_ignoring_type14_walls();

    if (is_state(st_crawl))
        m_mesh_clsn.start_ignoring_type14_walls();

    m_mesh_clsn.stop_snapping_to_surface();

    if (is_riding_shell(this))
        m_mesh_clsn.start_snapping_to_surface();

    m_mesh_clsn.clear_lim_mov_flag();

    if (is_state(st_burn_lava) && m_speed.y > 0)
        m_mesh_clsn.set_lim_mov_flag();

    m_mesh_clsn.stop_ignoring_platform_motion();

    if (is_state(st_squish))
        m_mesh_clsn.start_ignoring_platform_motion();

    d_bg_ch_actr_update_extra_continous_veneer(&m_mesh_clsn);

    if (m_is_mega)
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_hit_by_mega_char(this);

    if (m_speed.y > FX32_CONST(30))
        m_mesh_clsn.clear_ground_flag();

    if (m_mesh_clsn.is_on_ground())
        m_clsn_flags |= 1;

    if (m_mesh_clsn.is_on_wall())
        m_clsn_flags |= 2;

    if (d_bg_ch_actr_is_on_ceiling(&m_mesh_clsn))
        m_clsn_flags |= 4;

    if (m_is_underwater == 0)
        m_mesh_clsn.snap_to_ground_on_landing();

    if (m_clsn_flags & 1) {
        fr = m_mesh_clsn.get_floor_result();
        {
            dBgPi floor(*fr);
            set_floor_surface_info(floor);
        }

        m_ground_y = m_pos.y;
        ret = fr->surface.clps.get_floor_class();

        if (m_is_underwater == 0 && ret != 1) {
            fr->surface.copy_normal_to(v);
            if (v.y != 0) {
                int t = FX_Div(FX_MUL(v.x, m_speed.x) + FX_MUL(v.z, m_speed.z), v.y);
                t = -(t + DEG(180));
                if (t < 0)
                    m_speed.y = t;
            }
        }
        m_is_airborne = 0;
        m_is_in_air_state = 0;
    } else {
        if (m_mesh_clsn.test_left_ground_flag())
            m_peak_y = m_pos.y;
        m_is_airborne = 1;
        m_land_sound_played = 0;
        if (d_bg_ch_actr_is_on_ceiling(&m_mesh_clsn) && m_speed.y > 0)
            m_speed.y = -FX32_ONE;
        check_ceiling_hit();
    }

    if (force_grounded != 0) {
        m_clsn_flags |= 1;
        m_is_airborne = 0;
        m_is_in_air_state = 0;
    }

    if ((m_clsn_flags & 2) == 0)
        return;

    m_mesh_clsn.get_wall_result()->surface.copy_normal_to(wn);
    m_wall_normal.x = wn.x;
    m_wall_normal.y = wn.y;
    m_wall_normal.z = wn.z;

    if (m_is_underwater == 0) {
        m_pos.x -= m_wall_normal.x * 2;
        m_pos.z -= m_wall_normal.z * 2;
    }

    if (try_grab_ledge() != 0)
        return;
    if (check_wall_hit() != 0)
        return;
}

/* Luigi, not Mega: at run speed in st_walk, or in st_fall within 0x64000 of the
 * peak, arms m_quicksand_run_timer 30, which makes update_quicksand skip sinking. */
void daPly_c::arm_quicksand_run_timer() {
    if (create_param != PLAYER_CHAR_LUIGI)
        return;
    if (this->m_is_mega != 0) return;
    unsigned char flags = m_quicksand_run_flags;
    if ((flags & 1) && !(flags & QUICKSAND_RUN_LATCHED)) {
        if (this->m_horz_speed >= scale_by_char_factor(FX32_CONST(40))) {
            if (this->is_state(st_walk)) {
                m_quicksand_run_timer = 30;
            } else if (this->is_state(st_fall) && this->m_speed.y < 0 &&
                       (this->m_peak_y - this->m_pos.y) < FX32_CONST(100)) {
                m_quicksand_run_timer = 30;
            }
        }
        m_quicksand_run_flags = QUICKSAND_RUN_LATCHED;
    } else if (flags & QUICKSAND_RUN_LATCHED) {
        if (m_mesh_clsn.is_on_ground()) {
            int r = m_mesh_clsn.get_floor_result()->surface.clps.get_surface_type();
            if (r >= 6 && r <= 9) return;
            m_quicksand_run_flags = 0;
            m_quicksand_run_timer = 0;
        } else {
            m_quicksand_run_flags = 0;
            m_quicksand_run_timer = 0;
        }
    }
}

/* Luigi, not Mega: arms m_water_run_timer (0x3c or 0x1e) while he runs on a water
 * floor and latches m_water_run_latch. */
void daPly_c::arm_water_run_timer() {
    FxVec3 v;

    if (create_param != PLAYER_CHAR_LUIGI)
        return;
    if (m_is_mega != 0)
        return;

    if (m_water_run_latch == 0) {
        int limit;

        if (!m_mesh_clsn.is_on_ground())
            return;
        if (!clps_is_water((int *)&m_mesh_clsn.get_floor_result()->surface.clps))
            return;

        limit = scale_by_char_factor(FX32_CONST(32));
        if (m_horz_speed >= limit)
            m_water_run_timer = 60;
        else
            m_water_run_timer = 30;
        m_water_run_latch = 1;
        return;
    }

    if (m_water_run_timer != 0) {
        // kept as separate ifs: combining the ground tests with || does not match
        if (!m_mesh_clsn.is_on_ground())
            goto clear_timer;
        if (!clps_is_water((int *)&m_mesh_clsn.get_floor_result()->surface.clps))
            goto clear_timer;

        m_is_in_shallow_water = 1;

        if (m_water_run_timer == 0 || m_horz_speed < FX32_CONST(1.0)) {
            m_water_run_timer = 0;
            m_pos.y += m_model_offset_y;
            if (m_pos.y < m_ground_y)
                m_pos.y = m_ground_y;
            return;
        }

        int limit2 = scale_by_char_factor(FX32_CONST(40));

        if (m_horz_speed < limit2) {
            if (m_water_run_timer >= 30)
                m_water_run_timer = 30;
        }

        m_floor_normal.z = 0;
        {
            int t = m_floor_normal.z;
            m_floor_normal.x = t;
            m_floor_normal.y = FX32_ONE;
        }

        {
            int yy = m_pos.y;
            int zz = m_pos.z;
            int xx = m_pos.x;
            int yy2 = yy + FX32_CONST(100);
            v.x = xx;
            v.y = yy2;
            v.z = zz;
        }

        {
            dBgCh_Gnd rg;
            rg.set_obj_and_pos(v, this);

            if (rg.detect_clsn() != 0) {
                m_ground_y = rg.clsn_y;
                if (m_pos.y + m_model_offset_y < rg.clsn_y)
                    m_water_run_timer = 0;
            }
        }
        return;

    clear_timer:
        m_water_run_timer = 0;
        return;
    }

    m_detect_water = 0;
    if (!m_mesh_clsn.is_on_ground())
        return;
    if (clps_is_water((int *)&m_mesh_clsn.get_floor_result()->surface.clps) != 0)
        return;
    if (m_is_in_shallow_water != 0)
        return;

    if (is_state(st_walk)) {
        m_water_run_latch = 0;
        m_detect_water = 1;
    }
    return;
}

/* The whole ground step: probe_surfaces, slide type, snap_to_ground, update_mesh_collision,
 * update_ground_sub_sound, check_ground_events, check_fell_out_of_world, try_enter_squish_state,
 * check_hazard_surfaces and the two run timers. */
void daPly_c::update_ground_collision() {
    probe_surfaces();
    m_clsn_flags = 0;
    if (m_skip_ground_update != 0)
        return;
    m_slide_type = 0;
    if (m_floor_class == 5)
        m_slide_type = 1;
    if (snap_to_ground() == 0) {
        d_bg_ch_actr_set_max_normal_y(&m_mesh_clsn, FX32_CONST(1));
        update_mesh_collision(0);
    } else {
        d_bg_ch_actr_set_max_normal_y(&m_mesh_clsn, 0);
        update_mesh_collision(1);
    }
    update_ground_sub_sound();
    check_ground_events();
    check_fell_out_of_world();
    try_enter_squish_state();
    ((TerrainContactEvent *)&m_mesh_clsn)->check_hazard_surfaces(this);
    arm_water_run_timer();
    arm_quicksand_run_timer();
}

void daPly_c::check_warp_request() {
    unsigned char w = is_player_warping(m_player_no);
    if (w == 0)
        return;
    if (!this->is_state(daPly_c::s_state_wait)) {
        clear_player_warp(m_player_no);
        return;
    }
  m_teleport_id = w;
  unsigned short *p = &this->m_state_flags;
  *p |= 8;
}

/* Warping is allowed from exactly two states. One of them is now spelt as the
 * static member it is -- daPly_c::s_state_wait, which the compiler mangles for us --
 * instead of a hand-written extern. The other is
 * still reached by its ov002 address; it has no recovered name yet.
 *
 * The file's own `struct State;` stand-in is gone with it: is_state really
 * takes a daPly_c::MachineState&, which is what its mangling says, and the local
 * forward declaration only ever existed to give the extern something to point
 * at.
 */
extern "C" {
extern daPly_c::MachineState st_teleport;
}

int daPly_c::can_warp() {

    if (this->is_state(s_state_wait) || this->is_state(st_teleport))
        return 1;
    return 0;
}

int daPly_c::is_in_air() {
    if (m_is_airborne)
        return m_is_in_air_state != 0;
    return 0;
}

void daPly_c::play_landing_sound_once() {
    if (this->m_land_sound_played)
        return;
    this->m_land_sound_played = 1;
    if (this->m_is_metal) {
        Audio::play_bank0(NCS_SE_PT_METAL_LAND, m_cam_space_pos);
        return;
    }
    if (this->m_is_mega) {
        Audio::play_bank0(NCS_SE_PT_BIG_LAND, m_cam_space_pos);
        return;
    }
    Audio::play_bank0(this->m_ground_sound_type + NCS_SE_PT_LAND_NOCODE, m_cam_space_pos);
}

/* The states of Super Mario 64's spline animation. The ends of a path
   take clamped variants of the B-spline basis. */
#define CURVE_BEGIN_1 1
#define CURVE_BEGIN_2 2
#define CURVE_MIDDLE 3
#define CURVE_END_1 4
#define CURVE_END_2 5

/* SM64's anim_spline_poll: blend the current four keyframes into out,
   advance, and return 1 once the path has run out. */
int daPly_c::anim_spline_poll(int *out) {
    fx32 weights[4];
    int i;
    int ret;
    EndingFlightPoint *row;

    ret = 0;
    out[0] = 0;
    out[1] = 0;
    out[2] = 0;
    spline_get_weights(weights);

    row = &g_jumbo_star_keyframes[m_spline_keyframe];
    for (i = 0; i < 4; i++) {
        out[0] += weights[i] * row[i].x;
        out[1] += weights[i] * row[i].y;
        out[2] += weights[i] * row[i].z;
    }

    m_spline_keyframe_fraction += (row[0].speed << 12) / 1000;
    if (m_spline_keyframe_fraction >= FX32_CONST(1)) {
        m_spline_keyframe++;
        m_spline_keyframe_fraction -= FX32_CONST(1);
        switch (m_spline_state) {
        case CURVE_END_2:
            ret = 1;
            break;
        case CURVE_MIDDLE:
            if (g_jumbo_star_keyframes[m_spline_keyframe + 2].speed == 0) {
                m_spline_state = CURVE_END_1;
            }
            break;
        default:
            m_spline_state++;
            break;
        }
    }
    return ret;
}

/* SM64's anim_spline_init. The keyframes are always g_jumbo_star_keyframes. */
void daPly_c::anim_spline_init() {
    m_spline_keyframe = 0;
    m_spline_keyframe_fraction = 0;
    m_spline_state = CURVE_BEGIN_1;
}

extern "C" {
static inline int FX(int a, int b) {
    return FX_MUL((a), (b));
}
}

/* SM64's spline_get_weights: the uniform cubic B-spline basis at
   m_spline_keyframe_fraction, four weights for the four keyframes
   anim_spline_poll blends; m_spline_state picks the clamped-end variant. The
   caller passes a fx32[4]. */
void daPly_c::spline_get_weights(fx32 *out) {
    int t = m_spline_keyframe_fraction;
    int u = FX32_CONST(1) - t;
    int u2 = FX(u, u);
    int u3 = FX(u2, u);
    int t2 = FX(t, t);
    int t3 = FX(t2, t);

    switch (m_spline_state) {
    case 0: break;
    case CURVE_BEGIN_1: {
        int a = FX(t, FX32_CONST(3));
        int b = FX(t3, FX32_CONST(1.75));
        int c = FX(t2, FX32_CONST(4.5));
        out[0] = u3;
        out[1] = a + (b - c);
        out[2] = FX(t2, FX32_CONST(1.5)) - FX(t3, 3754);
        out[3] = FX(t3, 682);
        break;
    }
    case CURVE_BEGIN_2: {
        out[0] = FX(u3, FX32_CONST(0.25));
        out[1] = FX(t, FX32_CONST(0.25)) + (FX(t3, 2389) - FX(t2, FX32_CONST(1.25))) + 2389;
        out[2] = FX(t, FX32_CONST(0.5)) + (FX(t2, FX32_CONST(0.5)) - FX(t3, FX32_CONST(0.5))) + 682;
        out[3] = FX(t3, 682);
        break;
    }
    case CURVE_MIDDLE: {
        out[0] = FX(u3, 682);
        out[1] = FX(t3, FX32_CONST(0.5)) - t2 + 2730;
        out[2] = FX(t, FX32_CONST(0.5)) + (FX(t2, FX32_CONST(0.5)) - FX(t3, FX32_CONST(0.5))) + 682;
        out[3] = FX(t3, 682);
        break;
    }
    case CURVE_END_1: {
        out[0] = FX(u3, 682);
        out[1] = FX(u, FX32_CONST(0.5)) + (FX(u2, FX32_CONST(0.5)) - FX(u3, FX32_CONST(0.5))) + 682;
        out[2] = FX(u, FX32_CONST(0.25)) + (FX(u3, 2389) - FX(u2, FX32_CONST(1.25))) + 2389;
        out[3] = FX(t3, FX32_CONST(0.25));
        break;
    }
    case CURVE_END_2: {
        out[0] = FX(u3, 682);
        out[1] = FX(u2, FX32_CONST(1.5)) - FX(u3, 3754);
        out[2] = FX(u, FX32_CONST(3)) + (FX(u3, FX32_CONST(1.75)) - FX(u2, FX32_CONST(4.5)));
        out[3] = t3;
        break;
    }
    }
}

/* Transforms body bone 8 by the offset and starts PTCL_JUMBO_STAR_FLY_A/B there. Called from
 * jumbo_star_cutscene_flying and jumbo_star_cutscene_taking_off. */
void daPly_c::spawn_jumbo_star_fly_particles(const FxVec3 *offset) {
    unsigned int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    Mat4x3 *bone = &m_models.m_body_models[id]->data.transforms[8];
    unsigned int id2 = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    FxVec3 v;
    FxVec3 s;
    MTX_MultVec43(&bone->t, &m_models.m_body_models[id2]->mat4x3, &v);
    vec3_mul_scalar(&s, &v, FX32_CONST(8));
    v = s;
    vec3_rotate_y_and_translate(&v, &v, this->m_angle.y, offset);
    m_particle1 = coop_particle_new(m_particle1, PTCL_JUMBO_STAR_FLY_A, v.x, v.y, v.z, 0, 0);
    m_particle2 = coop_particle_new(m_particle2, PTCL_JUMBO_STAR_FLY_B, v.x, v.y, v.z, 0, 0);
}

void daPly_c::jumbo_star_cutscene_flying() {
    FxVec3 start_offset, spline_pos, delta, particle_offset;
    int hlen;
    int ang;
    unsigned char *p;

    start_offset.x = 0;
    start_offset.y = 0;
    start_offset.z = FX32_CONST(96);
    particle_offset.x = 0;
    particle_offset.y = 0;
    particle_offset.z = FX32_CONST(96);
    spawn_jumbo_star_fly_particles(&particle_offset);
    spline_pos.x = 0;
    spline_pos.y = 0;
    spline_pos.z = 0;
    switch (m_state_work) {
    case 0:
        this->set_anim(PLAYER_ANIM_ED_FLY, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_root_motion_mode = 0;
        anim_spline_init();
        m_model_offset_y = -FX32_CONST(32);
        p = &this->m_state_work;
        *p = *p + 1;
        /* fallthrough */
    case 1:
        if (anim_spline_poll((int *)&spline_pos) != 0) {
            p = &this->m_state_work;
            *p = *p + 1;
            return;
        }
        delta.x = spline_pos.x - this->m_pos.x;
        delta.y = spline_pos.y - this->m_pos.y;
        delta.z = spline_pos.z - this->m_pos.z;
        hlen = vec3_horz_len(&delta);
        ang = CoreLib::atan2(delta.x, delta.z);
        this->m_pos.x = spline_pos.x;
        this->m_pos.y = spline_pos.y;
        this->m_pos.z = spline_pos.z;
        if ((delta.x | delta.z) == 0) {
            this->m_angle.x = 0;
            this->m_angle.y = S16_MAX;
            return;
        }
        this->m_angle.x = -CoreLib::atan2(delta.y, hlen);
        approach_linear2(this->m_angle.z, DEG(45), 16);
        this->m_angle.y = ang;
        break;
    case 2:
        break;
    }
}

#undef LA

int daPly_c::jumbo_star_cutscene_taking_off() {
    unsigned int frame;
    int id;

    if (m_state_work == 0) {
        m_attach_offset_y = 0;
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(90)) {
            coop_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z);
            Audio::play_char_voice(m_character, 0, m_cam_space_pos);
            m_state_work += 1;
        }
    } else {
        FxVec3 start_offset, particle_offset;
        start_offset.x = 0;
        start_offset.y = 0;
        start_offset.z = 0;
        particle_offset.x = 0;
        particle_offset.y = 0;
        particle_offset.z = 0;
        spawn_jumbo_star_fly_particles(&particle_offset);
        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        frame = (unsigned int)(anim.curr_frame << 4) >> 16;
        if (frame == JUMBO_STAR_DUST_FRAME_A || frame == JUMBO_STAR_DUST_FRAME_B) {
            coop_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z);
        }
        switch (frame) {
        case JUMBO_STAR_VOICE_FRAME_A:
            Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_M0, m_cam_space_pos);
            break;
        case JUMBO_STAR_VOICE_FRAME_B:
            Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_B0, m_cam_space_pos);
            break;
        }
        m_attach_offset_y -= FX32_CONST(33);
        if (this->finished_anim()) {
            advance_cutscene_step();
            return 1;
        }
    }

    this->m_pos.x = 0;
    this->m_pos.z = m_attach_offset_y;
    advance_anims();
    return 0;
}

void daPly_c::jumbo_star_cutscene_falling() {
  if (m_state_work == 0){
    m_has_wings = 1;
    m_powerup_timer = 1800;
    this->m_prev_angle.y = -DEG(180);
    this->m_angle.y = this->m_prev_angle.y;
    this->m_pos.z = 0;
    this->m_pos.x = this->m_pos.z;
    this->m_horz_speed = 0;
    this->m_vert_accel = -FX32_CONST(2);
    if (m_is_airborne == 0){
        this->set_anim(PLAYER_ANIM_LAEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        this->m_state_work += 1;
    }
  } else {
    if (this->finished_anim()){
        CutsceneScript::start_ending_cutscene();
        advance_cutscene_step();
        this->set_anim(PLAYER_ANIM_ED_FLY_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_root_motion_mode = 3;
        m_skip_ground_update = 1;
        m_is_body_clsn_enabled = 0;
        this->m_speed.y = 0;
        this->m_vert_accel = 0;
        this->m_pos.y = FX32_CONST(350);
    }
  }
  advance_anims();
}

void daPly_c::advance_cutscene_step() {
    m_state_step = 0;
    m_state_work = m_state_step;
    (this->m_state_phase)++;
}

/* The per-tick handler for the ending flight,
 * dispatching on a phase counter to one of three workers.
 *
 * THE FALLTHROUGH IS DELIBERATE. Phase 1 runs its worker and, when that
 * returns non-zero, falls into phase 2's -- so the frame that finishes phase 1
 * also starts phase 2 rather than idling. Written as a `case 1:` with no
 * `break` on the non-zero path, which is what the ROM's branch structure does.
 *
 * st_ending_fly is Super Mario 64's ACT_JUMBO_STAR_CUTSCENE: the three
 * workers are the N64 decomp's jumbo_star_cutscene_falling, _taking_off and
 * _flying, and advance_cutscene_step is its advance_cutscene_step. Their
 * bodies match statement for statement, in fixed point.
 */
int daPly_c::st_ending_fly_main() {
    switch (m_state_phase) {
    case 0:
        jumbo_star_cutscene_falling();
        break;
    case 1:
        if (jumbo_star_cutscene_taking_off() == 0)
            break;
    case 2:
        jumbo_star_cutscene_flying();
        break;
    }
    return 1;
}

int daPly_c::st_ending_fly_init() {
    disable_interaction();
    m_is_control_disabled = 1;
    m_state_phase = 0;
    m_state_work = m_state_phase;
    this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    return 1;
}

void daPly_c::start_ending_fly() {
    this->change_state(st_ending_fly);
}

int daPly_c::st_opening_wake_up_main() {
    switch (m_state_step) {
    case 0:
        if (this->finished_anim()) {
            this->set_anim(PLAYER_ANIM_Y_OP_SIT_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step += 1;
        }
        break;
    case 1:
        break;
    case 2:
        if (this->finished_anim()) {
            this->set_anim(PLAYER_ANIM_Y_OP_STAND_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step += 1;
        }
        break;
    case 3:
        break;
    }
    advance_anims();
    return 1;
}

void daPly_c::start_walk() {
    this->change_state(st_walk);
}

/* The opening Lakitu (daC_Jugem_c) calls it at its frame 50: plays op_wait. */
int daPly_c::start_opening_wait() {
    this->set_anim(PLAYER_ANIM_OP_WAIT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 2;
    return 2;
}

int daPly_c::st_opening_wake_up_init() {
    m_sleep_stage = 0;
    this->set_anim(PLAYER_ANIM_OP_GO, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    return 1;
}

extern "C" {
/* The opening Lakitu calls it at its frame 90: wakes the player (Yoshi's wake-up effect). */
void player_wake_up_for_opening(daPly_c *player) {
    player->m_state_phase = 1;
    (player)->play_yoshi_wake_up_effect();
}
}

void daPly_c::start_opening_wake_up() {
    this->change_state(st_opening_wake_up);
}

int daPly_c::st_respawn_main() {
    switch (m_state_step) {
    case 0: {
        u16 t = m_state_timer;
        if (t != 0) {
            if (t == 1) {
                m_vert_accel = -FX32_CONST(4);
                if (m_player_no == g_local_player_id) {
                    open_circle_wipe();
                    m_state_wait_timer = 38;
                }
            }
        } else {
            if (m_is_airborne == 0) {
                this->set_anim(PLAYER_ANIM_LAEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step += 1;
            }
        }
        break;
    }
    case 1:
        if (this->finished_anim() != 0) {
            this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step += 1;
        }
        break;
    case 2:
        if (m_state_wait_timer == 0) {
            if (m_player_no == g_local_player_id) {
                release_transition_fader_if_idle();
            }
            this->change_state(daPly_c::s_state_wait);
        }
        break;
    }
    advance_anims();
    return 1;
}

/* Restores the spawn point saved by daPly_c::init_resources, lifts the player
 * 0x3e8000 above it, re-seats the mesh collider at the new position, then
 * resets speed/angle state and starts the respawn animation.
 */

int daPly_c::st_respawn_init() {
    extern dCamera_c *g_camera;
    disable_interaction();
    m_pos = m_spawn_pos;
    m_pos.y += FX32_CONST(1000);
    d_bg_ch_actr_set_actor_pos(&m_mesh_clsn, &m_pos);
    m_prev_pos.x = m_pos.x;
    m_prev_pos.y = m_pos.y;
    m_prev_pos.z = m_pos.z;
    m_prev_angle.y = m_spawn_angle_y;
    m_angle.y = m_prev_angle.y;
    m_is_body_clsn_enabled = 1;
    m_skip_ground_update = 0;
    if (m_player_no == g_local_player_id) {
        g_camera->reset_camera();
    }
    this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    m_peak_y = m_pos.y;
    m_horz_speed = 0;
    m_speed.y = m_horz_speed;
    m_vert_accel = 0;
    m_state_timer = 10;
    return 1;
}

int daPly_c::update_event() {
    extern dCamera_c *g_camera;
    extern int g_next_actor_update_mask;
    dCamera_c *p;

    if (mEventId == 0) {
        return 0;
    }

    p = g_camera;

    switch (m_event_step) {
    case 0:
        if (mEventId == 6) {
            m_event_step++;
        } else {
            if (mEventId < 7) {
                p->set_look_target_state(m_player_no, 0);
            } else {
                p->hold_for_script();
            }
            m_event_step++;
            if (mEventId >= 7) {
                break;
            }
            return 0;
        }
    case 1:
        m_flags |= ACTOR_UPDATE_MASK_TALK;
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
        m_event_wait = 10;
        m_event_step++;
        break;
    case 2:
        if (m_event_wait != 0) {
            m_event_wait--;
            break;
        }
        DialogMessage::open_message(s_event_messages[mEventId - 1]);
        if (mEventId == 6) {
            m_attached_actor = spawn_sound_obj(5);
        }
        m_event_step++;
        break;
    case 3:
        if (g_msg_box_open != 0) {
            break;
        }
        m_event_step++;
        m_flags &= ~ACTOR_UPDATE_MASK_TALK;
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
        if (mEventId >= 7) {
            p->m_flags &= ~8;
        }
        p->set_default_state(m_player_no);
        if (mEventId == 6) {
            daSoundObj_c *obj = (daSoundObj_c *)m_attached_actor;
            if (obj->m_sound_id == FIRST_CAP_SOUND_ID) {
                obj->m_counter_limit = 0;
            }
        }
        break;
    case 4:
        if (p->m_flags & CAMERA_FLAG_TALK_RESTORE) {
            break;
        }
        mEventId = 0;
        m_event_step = 0;
        m_flags &= ~ACTOR_UPDATE_MASK_TALK;
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
        break;
    }

    update_player_matrices();
    return 1;
}

void daPly_c::start_event(unsigned int idx) {
    if (IsVsMode())
        return;
    if (coop_native_running())
        return; /* sm64ds-coop: the hint's 'seen' flag is per save, so the consoles would disagree */
    switch (idx) {
    case 1:
        if (g_save_block.file.event_flags & FILE_EVENT_WING_CAP_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_WING_CAP_EVENT_DONE;
        break;
    case 2:
        if (g_save_block.file.event_flags & FILE_EVENT_BALLOON_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_BALLOON_EVENT_DONE;
        break;
    case 3:
        if (g_save_block.file.event_flags & FILE_EVENT_VANISH_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_VANISH_EVENT_DONE;
        break;
    case 4:
        if (g_save_block.file.event_flags & FILE_EVENT_METAL_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_METAL_EVENT_DONE;
        break;
    case 5:
        if (g_save_block.file.event_flags & FILE_EVENT_FIRE_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_FIRE_EVENT_DONE;
        break;
    case 6:
        if (g_save_block.file.event_flags & FILE_EVENT_FIRST_CAP_EVENT_DONE)
            return;
        g_save_block.file.event_flags |= FILE_EVENT_FIRST_CAP_EVENT_DONE;
        break;
    case 0:
        break;
    }
    mEventId = (unsigned char)idx;
    m_event_step = 0;
}

/* First-entry events of a level. Nothing outside VS before the intro is done, nothing once a
 * star of this level is collected; otherwise by sublevel it shows the one-time message 0x177
 * (with the Kuppa message BGM) or runs start_event(7..12). Returns 1 only when the message was
 * shown. Callers: finish_level_enter and the level-enter fly step. */
int daPly_c::try_start_level_entry_event() {
    extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
    FxVec3 pos;
    int state;
    int r4val;

    r4val = -1;
    if (!IsVsMode() &&
        ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 || is_castle_fall_cutscene_running()))
        return 0;

    if (SaveImage::count_stars_collected_in_level(sublevel_to_level(g_current_sublevel)) != 0) {
        return 0;
    }

    state = g_current_sublevel;

    switch (state) {
    case 2:
        if ((g_save_block.file.event_flags & FILE_EVENT_CASTLE_1F_INTRO_DONE) == 0) {
            g_save_block.file.event_flags |= FILE_EVENT_CASTLE_1F_INTRO_DONE;
            /* First entry constructs it: guard, three stores, ~FxVec3() registration. */
            static FxVec3 s_level_intro_off(0, FX32_CONST(150), FX32_CONST(100));
            vec3_rotate_y_and_translate(&pos, &m_pos, this->m_angle.y, &s_level_intro_off);
            this->show_message(*this, LEVEL_ENTRY_EVENT_MESSAGE, &pos, 2, 2);
            daDoor_c::start_kuppa_msg_bgm(KUPPA_MSG_BGM_FRAMES);
            daDoor_c::update_kuppa_msg_bgm();
            play_bank3_sound_at_position(NCS_SE_SCT_KPP_MESSAGE_MUTE, &m_cam_space_pos);
            m_play_music_after_talk = 1;
            return 1;
        }
        break;
    case 6:
        r4val = 7;
        break;
    case 7:
        r4val = 8;
        break;
    case 10:
        if (g_current_entrance_id == 0) {
            r4val = 9;
        }
        break;
    case 14:
        if (g_current_entrance_id == 0) {
            r4val = 10;
        }
        break;
    case 35:
        if (g_current_entrance_id == 0) {
            r4val = 11;
            coop_system_sound_effect(NCS_SE_SYS_KUPPA_LAUGH); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
        }
        break;
    case 31:
        if (g_save_block.file.file_flags & FILE_FLAG_QUESTION_SWITCH_PRESSED) {
            return 0;
        }
        r4val = 12;
        break;
    }

    if (r4val == -1) {
        return 0;
    }

    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    start_event(r4val & U8_MAX);
    return 0;
}

/* Leaving the talk state: clear the "in conversation" bit (0x800000) on the
 * actor being talked to, on the player, and on the global at g_next_actor_update_mask;
 * clear bit 3 on g_camera+0x154; and restore music layer 1 if this state
 * had overridden it.
 *
 * m_talk_actor is the actor being talked to; the bit lives in its dActor_c
 * m_flags. The field is typed fBase_c * (start_talk's argument type), so the
 * bit is cleared through a cast, the same way daPly_c::st_talk_main reaches it.
 */

int daPly_c::st_talk_cleanup() {
    extern u32 g_next_actor_update_mask;
    extern dCamera_c *g_camera;
    dActor_c *p = (dActor_c *)m_talk_actor;
    if (p) {
        p->m_flags &= ~ACTOR_UPDATE_MASK_TALK;
        m_talk_actor = 0;
    }
    m_flags &= ~ACTOR_UPDATE_MASK_TALK;
    g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
    g_camera->m_flags &= ~8;
    if (m_play_music_after_talk) {
        coop_talk_bgm(this); /* sm64ds-coop: Sound::load_and_set_music_layer1(0x39), ours only */
        m_play_music_after_talk = 0;
    }
    return 1;
}

/* st_talk_main's turn toward m_state_target: eases the head pitch (m_angle_y_speed into m_head_rot[0],
 * m_head_rot_mode 3) to the target's vertical angle and m_angle.y to its horizontal angle; returns 1
 * once both have arrived. */
int daPly_c::turn_toward_state_target() {
    FxVec3 vec;
    int r, a;
    fx32 y;
    vec.x = this->m_pos.x;
    y = this->m_pos.y;
    vec.y = y;
    vec.z = this->m_pos.z;
    vec.y = y + FX32_CONST(100);
    m_head_rot[0] = 0;
    m_head_rot[1] = 0;
    r = approach_linear2(m_angle_y_speed, (short)(-vec3_vert_angle(&m_state_target, &vec)), DEG(2.8125));
    m_head_rot[0] = m_angle_y_speed;
    a = approach_angle(&this->m_angle.y, (short)(vec3_horz_angle(&m_state_target, &vec) + DEG(180)), 4,
                      DEG(22.5), DEG(2.8125));
    m_head_rot_mode = 3;
    if (r != 0 && a == 0)
        return 1;
    return 0;
}

int daPly_c::st_talk_main() {
    extern int g_next_actor_update_mask;
    extern dCamera_c *g_camera;
    if (m_restore_music_volume != 0) {
        if (coop_music_back(this) != 0) /* sm64ds-coop: Sound::change_music_volume(0x7f, 0x7222), ours only */
            m_restore_music_volume = 0;
    }

    if (m_no_ctrl_kind == 0) {
        dActor_c *p = (dActor_c *)m_talk_actor;
        if (p != 0)
            p->m_flags |= ACTOR_UPDATE_MASK_TALK;
        m_flags |= ACTOR_UPDATE_MASK_TALK;
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
        m_no_ctrl_kind = 1;
    }

    switch (m_state_step) {
    case PLAYER_TALK_STEP_TURN:
        if (m_state_work != 0)
            turn_toward_state_target();
        break;
    case PLAYER_TALK_STEP_OPEN_MESSAGE:
        if (!this->is_anim(PLAYER_ANIM_CRAWL_START)) {
            if (!turn_toward_state_target())
                break;
        }
        m_state_step = 2;
        coop_talk_opened(this);
        if (!coop_talk_local(this))
            break; /* sm64ds-coop: the box and the camera are its owner's */
        if (m_state_work == 0)
            DialogMessage::open_object_message(m_attach_offset_y);
        else
            DialogMessage::open_message((short)m_attach_offset_y);
        {
            dCamera_c *cam = g_camera;
            switch ((m_state_arg >> 2) & 3) {
            case 0:
                cam->set_look_target_state(m_player_no, &m_state_target);
                break;
            case 1:
                cam->set_talk_state(m_player_no);
                break;
            }
        }
        break;
    case 2:
        if (coop_talk_waiting(this))
            break;
        switch (m_state_arg & 3) {
        case 0:
            m_state_step = PLAYER_TALK_STEP_END;
            break;
        case 1:
            m_state_step = PLAYER_TALK_STEP_HELD_BY_ACTOR;
            break;
        case 2:
            m_state_step = PLAYER_TALK_STEP_FADE_MUSIC;
            break;
        }
        break;
    case PLAYER_TALK_STEP_FADE_MUSIC:
        if (daDoor_c::fade_out_kuppa_msg_bgm() != 0)
            m_state_step = PLAYER_TALK_STEP_END;
        break;
    case PLAYER_TALK_STEP_END:
    case PLAYER_TALK_STEP_END_DELAYED:
        if (approach_linear2(m_head_rot[0], 0, DEG(2.8125)) != 0) {
            if (m_state_step != PLAYER_TALK_STEP_END_DELAYED)
                m_state_step = PLAYER_TALK_STEP_RELEASE;
            else
                m_state_step = PLAYER_TALK_STEP_RELEASE_DELAYED;
            m_state_work = 0;
            m_prev_angle.y = m_angle.y;
            if (coop_talk_local(this)) {
                dCamera_c *cam = g_camera;
                cam->set_default_state(m_player_no);
                cam->m_flags &= ~8;
            }
            m_head_rot_mode = 4;
        }
        break;
    case PLAYER_TALK_STEP_RELEASE_DELAYED:
        if (m_state_wait_timer != 0)
            break;
    case 6:
        if (coop_camera_wait())
            break; /* sm64ds-coop: in a session the local camera must not time the talker */
        if (m_is_opening_big_door != 0) {
            m_no_ctrl_kind = PLAYER_NOCTRL_WAIT_FOR_BIG_DOOR;
            this->change_state(st_no_control);
            m_state_step = PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR;
        } else if (this->is_anim(PLAYER_ANIM_CRAWL_START)) {
            this->change_state(st_crawl);
        } else {
            this->change_state(st_walk);
        }
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_talk_init() {
    m_is_control_disabled = 1;
    disable_interaction();
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_angle_y_speed = 0;
    m_horz_speed = 0;
    m_no_ctrl_kind = 0;
    m_speed.y = 0;
    m_vert_accel = m_speed.y;
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    m_pos = m_pre_clsn_pos;
    m_state_work = 0;
    m_is_opening_big_door = 0;
    return 1;
}

/* Starts a message. Already talking is success only at sub-step 0 or 3;
 * otherwise a short list of states may be interrupted, plus the no-control
 * state for all but a handful of m_no_ctrl_kind values. The last two parameters
 * are unsigned char -- the ROM reads all three of their uses with ldrb, and
 * the symbol was corrected from jj to hh two commits ago.
 */

int daPly_c::show_message2(fBase_c &actor_, unsigned int msg, const FxVec3 *pos, unsigned char d,
                          unsigned char e) {
    extern dCamera_c *g_camera;
    fBase_c *actor = &actor_;
    int can_show;

    if (is_state(st_talk)) {
        u8 sub = m_state_step;
        if (!(sub == PLAYER_TALK_STEP_TURN || sub == PLAYER_TALK_STEP_HELD_BY_ACTOR))
            return 0;
    } else {
        can_show = 0;
        if (is_state(st_walk) || is_state(st_hold_light) ||
            is_state(st_on_wall) || is_state(daPly_c::s_state_wait) ||
            is_state(st_land) || is_state(st_crouch) ||
            is_state(st_crawl)) {
            can_show = 1;
        }

        if (is_state(st_no_control)) {
            u8 v = m_no_ctrl_kind;
            if (!(v == PLAYER_NOCTRL_STAR_EXIT || v == PLAYER_NOCTRL_STAR_STAY ||
                  v == PLAYER_NOCTRL_KEY_EXIT || v == PLAYER_NOCTRL_COLLECT ||
                  v == PLAYER_NOCTRL_MEGA_GROW)) {
                if (v != PLAYER_NOCTRL_CHANGE_CAP)
                    can_show = 1;
            }
        }

        if (!can_show)
            return 0;

        this->change_state(*&st_talk);
        m_talk_actor = actor;
    }
    m_state_work = 0;
    m_state_arg = d & 3;
    *(&m_state_arg) |= (e & 3) << 2;

    /* First entry constructs it: guard, three stores, ~FxVec3() registration. */
    static FxVec3 s_talk_off(0, FX32_CONST(100), FX32_CONST(100));

    vec3_rotate_y_and_translate(&m_state_target, &m_pos, m_angle.y, &s_talk_off);

    if (pos) {
        m_state_target = *pos;
    }

    m_horz_speed = 0;
    m_state_step = 1;
    m_attach_offset_y = msg;

    if (e == 2) {
        g_camera->hold_for_script();
    }

    return 1;
}

/* Thin wrapper: forwards to show_message2 and, if that took, clears m_state_work
 * to 1.
 *
 * The last two parameters are unsigned char. That is what the ROM does -- both
 * are read with ldrb -- and now what the symbol says, since the preceding
 * commit corrected it from jj to hh. While it said jj this function could not
 * be a real method at all: the compiler mangles FROM the declared types.
 */
/* sm64ds-coop: the body is coop_show_message (coop_talk.cpp, no budget there):
   the box goes to the player frozen in the actor's talk (issue #23). */
extern "C" int coop_show_message(daPly_c *p, fBase_c *a, unsigned int b, const FxVec3 *v,
                                unsigned char d, unsigned char e);
asm int daPly_c::show_message(fBase_c &a_, unsigned int b, const FxVec3 *v, unsigned char d_,
                             unsigned char e_)
{
    b coop_show_message
}

extern "C" {
extern daPly_c::MachineState st_talk;
}

int daPly_c::has_finished_talking() {

    if (this->is_state(st_talk) && m_state_step == PLAYER_TALK_STEP_HELD_BY_ACTOR) {
        m_state_step = 4;
        return 1;
    }
    return 0;
}

extern "C" {
extern daPly_c::MachineState st_talk;
}

/* Before a race (daRNk_c, daPgRcer_c): a player held in st_talk waits `delay` frames, then
 * leaves. */
int daPly_c::release_from_talk(unsigned short x) {

    if (this->is_state(st_talk) && m_state_step == PLAYER_TALK_STEP_HELD_BY_ACTOR) {
        m_state_wait_timer = x;
        m_state_step = 5;
        return 1;
    }
    return 0;
}

/* Entering conversation. Already talking to this actor with m_state_step 0 is
 * success; talking to anything else is refusal. Otherwise only a short list of
 * states may start a conversation, and when b_ is false the player must also
 * be pressing a button and be walking slowly, crouching or waiting.
 *
 * The third parameter is bool -- the ROM name ends in `b`, and a real method
 * is mangled FROM the declared types.
 */

extern "C" u8 g_coop_boss_hold; /* sm64ds-coop (issue #12): a boss arena's intro waits (coop_native.cpp) */
int daPly_c::start_talk(fBase_c &actor_, bool b_) {
    extern u8 g_controller_inputs_pressed[];
    fBase_c *actor = &actor_;
    if (b_ && g_coop_boss_hold)
        return 0; /* (the boss asks again next frame) */
    if (is_state(st_talk)) {
        if (actor == m_talk_actor && m_state_step == PLAYER_TALK_STEP_TURN)
            return 1;
        return 0;
    }

    if (!(is_state(st_walk) || is_state(daPly_c::s_state_wait) ||
          is_state(st_crouch) || is_state(st_crawl) ||
          is_state(st_hold_light) || is_state(st_land) ||
          is_state(st_ground_pound) || is_state(st_on_wall)))
        return 0;

    if (b_ == 0) {
        if (((g_controller_inputs[coop_input_slot(this, g_active_player_slot)].pressed) & 3) &&
            ((is_state(st_walk) && m_horz_speed < FX32_CONST(8)) ||
             is_state(st_on_wall) || is_state(daPly_c::s_state_wait))) {
            m_state_step = PLAYER_TALK_STEP_TURN;
            change_state(st_talk);
            m_talk_actor = actor;
            return 1;
        }
    } else {
        if (is_state(st_land) || is_state(st_ground_pound)) {
            this->m_state_flags |= PLAYER_SF_TALK_PENDING;
            return 0;
        }

        m_state_step = PLAYER_TALK_STEP_TURN;
        change_state(st_talk);
        m_talk_actor = actor;
        return 1;
    }
    return 0;
}

/* While in st_talk at step 0, stores the look-at target *st in m_state_target and sets
 * m_state_work 1. Called from daTrs_c, which passes its own m_pos with x negated and y raised
 * by 0xc8000, and from daHanachan_c, which passes m_segment_pos[0] raised by 0x8c000. */
int daPly_c::set_talk_look_target(FxVec3 *st) {
    if (!this->is_state(st_talk))
        return 0;
    if (this->m_state_step != PLAYER_TALK_STEP_TURN)
        return 0;
    this->m_state_target = *st;
    this->m_state_work = 1;
    return 1;
}

/* The cancel check st_walk, s_state_wait, st_hold_light and st_on_wall call first; empty in retail. */
int daPly_c::try_unused_cancel() {
    return 0;
}

extern "C" {
extern daPly_c::MachineState st_talk;
}

int daPly_c::get_talk_state() {

    if (!this->is_state(st_talk))
        return -1;
    unsigned char v = m_state_step;
    if (v == PLAYER_TALK_STEP_TURN)
        return 0;
    if (v == PLAYER_TALK_STEP_HELD_BY_ACTOR)
        return 2;
    if (v == PLAYER_TALK_STEP_END_DELAYED || v == PLAYER_TALK_STEP_RELEASE_DELAYED)
        return 3;
    return 1;
}

int daPly_c::st_stuck_in_ground_main() {
    extern PadInputState g_controller_inputs[];
    switch (m_state_work) {
    case 0:
        if (this->finished_anim()) {
            this->set_anim(s_stuck_in_ground_wait_anims[m_state_step], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_work++;
            return 1;
        }
        break;
    case 1:
        if (this->finished_anim() == 0) {
            if ((g_controller_inputs[g_active_player_slot].pressed & 2) == 0)
                break;
        }
        this->set_anim(s_stuck_in_ground_end_anims[m_state_step], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_state_work++;
        break;
    case 2: {
        dExtAnmModel_c *anim = m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        if (anim->will_hit_frame(s_stuck_in_ground_pop_out_frames[m_state_step])) {
            spawn_stuck_in_ground_particles();
            Audio::play_bank0(NCS_SE_PT_OUT_OF_GROUND, m_cam_space_pos);
        }
    }
        if (this->finished_anim()) {
            m_angle.y = m_prev_angle.y;
            this->change_state(st_walk);
        }
        break;
    }

    advance_anims();
    return 1;
}

/* Dust burst of st_stuck_in_ground, 0x14000 above the feet: m_state_arg 0 and 1 pick the 0xdb/0xdc
 * and 0xd8/0xd9 effect pairs, anything else PTCL_STUCK_IN_GROUND. */
void daPly_c::spawn_stuck_in_ground_particles() {
    FxVec3 v;
    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    v.y = this->m_pos.y + FX32_CONST(20);
    unsigned char b = m_state_arg;
    if (b == 0) {
        coop_particle_simple(PTCL_STUCK_IN_GROUND_DUST_A, v.x, v.y, v.z);
        coop_particle_simple(PTCL_STUCK_IN_GROUND_DUST_B, v.x, v.y, v.z);
        return;
    }
    if (b == 1) {
        coop_particle_simple(PTCL_STUCK_IN_GROUND_DUST_C, v.x, v.y, v.z);
        coop_particle_simple(PTCL_STUCK_IN_GROUND_DUST_D, v.x, v.y, v.z);
        return;
    }
    coop_particle_simple(PTCL_STUCK_IN_GROUND, v.x, v.y, v.z);
}

int daPly_c::st_stuck_in_ground_init() {
    disable_interaction();
    release_held_actor();
    unsigned char idx = m_state_step;
    this->set_anim(s_stuck_in_ground_start_anims[idx], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_SINK_NOCODE, m_cam_space_pos);
    spawn_stuck_in_ground_particles();
    m_speed.y = 0;
    m_horz_speed = 0;
    m_state_work = 0;
    return 1;
}

int daPly_c::st_bowser_earthquake_main() {
    if (m_state_step == 0) {
        approach_linear(m_horz_speed, 0, FX32_CONST(1.5));
        if (this->finished_anim()) {
            this->change_state(st_walk);
        }
    } else {
        int t = m_state_timer;
        int m = t % 16;
        int idx = (unsigned short)(short)(m << 12) >> 4;

        m_horz_speed = 0;

        int radius = FX32_CONST(4) + ((FX32_CONST(6) - ((t << 12) / 8)) << 3);

        m_speed.y = 0;

        int sinVal = FX_SinCosTable_[idx * 2];

        if (sinVal >= 0) {
            m_pos.y = m_ground_y + FX_MUL(radius, sinVal);
        } else {
            m_pos.y = m_ground_y - FX_MUL(radius, sinVal);
        }

        if (m_state_timer == 0) {
            this->change_state(st_walk);
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_bowser_earthquake_init() {
    if (m_state_step == 0) {
        this->set_anim(PLAYER_ANIM_SDOWN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    } else {
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_state_timer = 48;
    }
    return 1;
}

/* Called from Bowser's landing (daKpa_c::bowser_land) with arg set when Bowser is 850 or more
 * units away. A vulnerable player at arg 0 takes 0x300 damage and, if take_damage returns
 * nonzero, enters st_dead_hit; every other case enters st_bowser_earthquake. */
int daPly_c::hit_by_bowser_landing(unsigned char arg) {
    if (this->is_vulnerable() == 0)
        return 0;
    this->m_state_step = arg;
    if (this->m_state_step == 0 && this->take_damage((3 * PLAYER_HEALTH_UNIT), 1) != 0) {
        this->change_state(st_dead_hit);
        return 1;
    }
    this->change_state(st_bowser_earthquake);
    return 1;
}

/* The death state, per frame; m_state_step is Die's kind. Most kinds play
 * their animation and call kill_player once when it ends: knocked down (2)
 * and toxic gas (5) stop on the ground first, drowning (7, 8) sinks
 * slowly, and quicksand (3) sinks with a looping sound until 0xb4 deep.
 * Shock (4) waits out its 100-frame timer; being eaten (6) rides 0x64 in
 * front of the eater, turns invisible for the last 30 frames, then dies the
 * same way. Kind 1 in battle mode respawns after the wait timer; elsewhere
 * Init's hit_death_plane has already handled it.
 */
int daPly_c::st_dead_pit_main() {
    switch (m_state_step) {
    case 0:
        break;
    case 1: {
        if (IsVsMode()) {
            if (m_state_wait_timer == 0) {
                this->change_state(st_respawn);
                return 1;
            }
        }
        return 1;
    }
    case 2:
    case 5:
        if (m_is_airborne == 0) {
            m_horz_speed = 0;
            m_speed.y = 0;
        }
        if (m_state_work == 0) {
            if (this->finished_anim() != 0) {
                m_state_work = 1;
                coop_kill_player();
            }
        }
        break;
    case 3: {
        apply_floor_path_push(0);
        u32 snd = Audio::play_long(m_looping_sound_handle, 0, NCS_SE_PL_SANDSINK, m_cam_space_pos, 0);
        int *p = &m_sink_depth;
        m_looping_sound_handle = snd;
        *p += FX32_CONST(5);
        if (m_state_work == 0) {
            if (m_sink_depth >= FX32_CONST(180)) {
                m_state_work = 1;
                coop_kill_player();
            } else {
                *p += FX32_CONST(2);
                if (m_state_arg == 0) {
                    if (m_sink_depth >= 100) {
                        Audio::play_char_voice(m_character, NCS_SE_VO_ARIJIGOKU, m_cam_space_pos);
                        m_state_arg = 1;
                    }
                }
            }
        }
        break;
    }
    case 6: {
        FxVec3 src;
        src.x = 0;
        src.y = -FX32_CONST(30);
        src.z = FX32_CONST(100);
        dActor_c *q = m_attached_actor;
        s16 angle = q->m_angle.y;
        vec3_rotate_y_and_translate(&m_pos, &q->m_pos, angle, &src);
        if (m_state_timer < 30) {
            m_opacity = 0;
        }
    }
    /* fallthrough */
    case 4:
        if (m_state_timer == 1) {
            coop_kill_player();
            m_opacity = 0;
        }
        break;
    case 7:
    case 8:
        float_to_water_surface();
        if (m_state_work == 0) {
            if (this->finished_anim() != 0) {
                m_state_work = 1;
                coop_kill_player();
                m_is_underwater = 1;
            }
        }
        break;
    case 9:
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_dead_pit_init() {
    release_held_actor();
    if (m_obj_in_mouth != 0) {
        if (is_player_actor(m_obj_in_mouth)) {
            coop_player_fwd((daPly_c *)m_obj_in_mouth, COOP_EV_SPIT);
            ((daPly_c *)m_obj_in_mouth)->be_spit_out();
            m_state_flags &= ~2;
            m_obj_in_mouth->m_eating_player = 0;
        }
        m_use_alt_body_model = 0;
        m_obj_in_mouth->m_flags |= ACTOR_FLAG_SPAT_OUT;
        m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_B;
        m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
        m_obj_in_mouth = 0;
    }
    disable_interaction();
    {
        int t = 0;
        m_is_body_clsn_enabled = t;
        m_state_work = t;
        switch (m_state_step) {
        case 0:
            break;
        case 1:
            if (g_game_mode == 1)
                t = 1;
            if (t == 0) {
                int a = 2;
                if (m_surface_type == 5) a = 0;
                coop_hit_death_plane(a);
            } else {
                if (m_player_no == g_local_player_id)
                    close_circle_wipe();
                m_state_wait_timer = 30;
            }
            m_skip_ground_update = 1;
            break;
        case 2:
            this->set_anim(PLAYER_ANIM_FALL_DIE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_speed.y = FX32_CONST(10);
            m_horz_speed >>= 1;
            m_is_airborne = 1;
            m_land_sound_played = 0;
            Audio::play_char_voice(m_character, NCS_SE_VO_DOWN, m_cam_space_pos);
            break;
        case 3:
            this->set_anim(PLAYER_ANIM_FALL_SAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_speed.y = 0;
            m_horz_speed = 0;
            m_state_arg = 0;
            break;
        case 4:
            this->set_anim(PLAYER_ANIM_E_DOWN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_state_timer = 100;
            m_speed.y = 0;
            m_horz_speed = 0;
            Audio::play_char_voice(m_character, NCS_SE_VO_DOWN, m_cam_space_pos);
            break;
        case 5:
            this->set_anim(PLAYER_ANIM_GAS_DIE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_speed.y = 0;
            m_horz_speed = 0;
            Audio::play_char_voice(m_character, NCS_SE_VO_DOWN, m_cam_space_pos);
            break;
        case 6:
            m_state_timer = 60;
            m_speed.y = t;
            m_horz_speed = t;
            m_vert_accel = t;
            break;
        case 7:
            this->set_anim(PLAYER_ANIM_DROWN_DIE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_vert_accel = 0;
            m_terminal_velocity = -FX32_CONST(1.5);
            m_speed.y = 0;
            m_horz_speed = 0;
            Audio::play_char_voice(m_character, NCS_SE_VO_DROWN, m_cam_space_pos);
            break;
        case 8:
            this->set_anim(PLAYER_ANIM_SWIM_DIE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, t);
            m_vert_accel = 0;
            m_terminal_velocity = -FX32_CONST(1.5);
            break;
        case 9:
            Audio::play_char_voice(m_character, NCS_SE_VO_UZUSHIO, m_cam_space_pos);
            break;
        }
    }
    return 1;
}

/* Caught in a whirlpool: death kind 9. */
void daPly_c::enter_whirlpool() {
    ((this))->die(9);
}

/* Swallowed by Bubba: death kind 6, with Bubba kept as the attached actor. */
int daPly_c::eaten_by_bubba(dActor_c *bubba) {
    if (die(6)) {
        m_attached_actor = bubba;
        return 1;
    }
    return 0;
}

int daPly_c::check_death_barrier() {
    u16 *p;
    if (this->m_pos.y - m_ground_y >= FX32_CONST(256))
        return 0;
    p = &this->m_state_flags;
    *p |= PLAYER_SF_RELEASE_NO_CONTROL;
    return die(1);
}

extern "C" {
extern daPly_c::MachineState st_dead_pit;
extern daPly_c::MachineState st_in_yoshi_mouth;
}

void daPly_c::check_fell_out_of_world() {
    void *c = this;

    if (this->is_state(st_dead_pit)) {
        if (this->m_state_step == 1)
            return;
    }
    if (this->m_pos.y >= -FX32_CONST(30000))
        return;
    if (this->is_state(st_in_yoshi_mouth))
        return;
    (this->m_state_flags) |= PLAYER_SF_RELEASE_NO_CONTROL;
    this->die(1);
}

extern "C" {
extern daPly_c::MachineState st_dead_pit;
}

/* Every death goes through here: the kind becomes the death state's
 * m_state_step, which st_dead_pit_init and st_dead_pit_main switch on.
 *   1  fell out of the level (a death plane, or below the world)
 *   2  knocked down by a burn or a fatal fall, landing on the back
 *   3  sank into quicksand
 *   4  electrocuted
 *   5  suffocated in toxic gas (m_toxic_surface_y)
 *   6  eaten by Bubba (eaten_by_bubba, from d_a_bakubaku.cpp)
 *   7  ran out of air
 *   8  out of health under water
 *   9  caught in a whirlpool
 * Only a fall out of the level overrides no-control; any other kind
 * returns 0 and leaves the player alive. */
int daPly_c::die(int kind) {

    if (kind != 1) {
        if (this->m_is_no_control != 0)
            return 0;
    }
    this->m_state_step = (unsigned char)kind;
    this->change_state(st_dead_pit);
    return 1;
}

int daPly_c::st_dead_hit_main() {
    u32 t;

    if (m_is_airborne == 0) {
        if (m_state_arg == 0) {
            if (m_prev_vert_speed < 0) {
                m_speed.y = -m_prev_vert_speed / 3;
                if (m_speed.y <= FX32_ONE)
                    m_speed.y = 0;
            }
            t = m_state_step & HURT_SOURCE_MASK;
            if (t == 0 || t == HURT_SOURCE_EFFECT)
                drop_star();
            Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_BOUND_NOCODE, m_cam_space_pos);
            Audio::play_char_voice(m_character, NCS_SE_VO_FALL_BUT, m_cam_space_pos);
            m_state_arg = 1;
        }
        approach_linear(m_horz_speed, 0, FX32_CONST(1.5));
    }

    switch (m_state_work) {
    case 0:
        if (m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(
                s_dead_hit_fall_frames[m_state_step & 1]) != 0)
            m_state_work = 1;
        break;
    case 1:
        if (m_is_airborne != 0) break;
        if (m_state_arg == 0) break;
        if (m_horz_speed != 0) break;
        this->set_anim(s_dead_hit_die_anims[m_state_step & 1], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        Audio::play_char_voice(m_character, NCS_SE_VO_DOWN, m_cam_space_pos);
        m_state_work = 2;
        break;
    case 2:
        if (this->finished_anim() != 0) {
            if (g_meter_shown_health == 0) {
                coop_kill_player();
                m_state_work = 3;
            }
        }
        break;
    }

    if (m_state_work != 1)
        advance_anims();
    m_prev_vert_speed = m_speed.y;
    return 1;
}

int daPly_c::st_dead_hit_init() {
    extern dCamera_c *g_camera;
    disable_interaction();
    m_is_body_clsn_enabled = 0;
    int idx = m_state_step & 1;
    this->set_anim(s_dead_hit_fall_anims[idx], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_arg = 0;
    m_state_work = 0;
    g_camera->start_roll_shake();
    return 1;
}

/* Casts a vertical line at (x, z) from fromY to toY. Gives the hit height and actor; returns 1
 * or 2 when that actor carries one of two collision flags. */
int daPly_c::cast_vertical_line(int from_y, int to_y, int *outptr) {
    m_line_clsn_actor = 0;
    *outptr = (int)PLY_NO_FLOOR_Y;

    dBgCh_Lin rc;

    FxVec3 a(this->m_pos.x, from_y, this->m_pos.z);
    FxVec3 b(this->m_pos.x, to_y, this->m_pos.z);
    rc.set_obj_and_line(a, b, this);
    if (rc.detect_clsn() != 0) {
        FxVec3 pos = rc.get_clsn_pos();
        *outptr = pos.y;
        if (rc.get_clsn_id() != -1) {
            dActor_c *found = dActor_c::find_with_id(rc.get_clsn_id());
            m_line_clsn_actor = found;
            if (found != 0) {
                if (is_flag_set(found, LINE_CLSN_ACTOR_FLAG_SQUISHES)) {
                    return 1;
                }
                if (is_flag_set(found, LINE_CLSN_ACTOR_FLAG_SQUISHING_NOW)) {
                    return 2;
                }
            }
        }
    }
    return 0;
}

int daPly_c::try_enter_squish_state() {
    int out_a;
    int out_b;
    FxVec3 v;
    dActor_c *saved;
    int a;
    int b;

    if ((m_clsn_flags & 5) == 0)
        return 0;
    if (this->is_state(st_squish) || this->is_state(st_climb) || this->is_state(st_headstand) || this->is_state(st_tornado_spin) || this->is_state(st_ledge_hang) || this->is_state(st_ceiling_grate) || m_is_underwater != 0)
        return 0;
    if ((m_clsn_flags & 5) == 5) {
        if (m_is_balloon != 0 || m_is_mega != 0) {
            int d;
            int yv, zv, xv;
            zv = this->m_pos.z;
            d = FX32_CONST(200);
            if (m_is_balloon != 0)
                d = FX32_CONST(150);
            yv = this->m_pos.y + d;
            xv = this->m_pos.x;
            v.x = xv;
            v.y = yv;
            v.z = zv;
            dBgCh_Gnd obj;
            obj.start_detecting_water();
            obj.set_obj_and_pos(v, this);
            if (obj.detect_clsn()) {
                m_ground_y = obj.clsn_y;
                this->m_pos.y = m_ground_y;
            }
            if (m_is_balloon != 0) {
                end_balloon();
                this->change_state(st_fall);
            } else {
                end_mega();
                this->change_state(st_fall);
                return 1;
            }
        }
    }
    a = cast_vertical_line(this->m_pos.y - FX32_CONST(32), this->m_pos.y + FX32_CONST(160), &out_a);
    saved = m_line_clsn_actor;
    if (out_a == PLY_NO_FLOOR_Y)
        return 0;
    b = cast_vertical_line(this->m_pos.y + FX32_CONST(30), this->m_pos.y - FX32_CONST(40), &out_b);
    if (out_b == PLY_NO_FLOOR_Y)
        return 0;
    if (saved == m_line_clsn_actor)
        return 0;
    if (out_a + FX32_CONST(32) < out_b)
        return 0;
    {
        int t = out_a - out_b;
        if (t < 0)
            t = -t;
        if (t >= FX32_CONST(160))
            return 0;
    }
    if ((a | b) == 0)
        return 0;
    this->m_pos.y = out_b;
    m_scale_anim_step = 0;
    this->change_state(st_squish);
    if (a != 0) {
        m_state_work = 1;
        m_state_phase = (unsigned char)a;
    } else if (b != 0) {
        m_state_work = 2;
        m_state_phase = (unsigned char)b;
    }
    return 1;
}

/* Height of the ceiling above the player in whole units (a line from 30 below to 170 above),
 * -64 when there is none. */
int daPly_c::get_ceiling_height(int y) {
    FxVec3 v1;
    FxVec3 v2;
    dBgCh_Lin line;
    int z1 = this->m_pos.z;
    int x1 = this->m_pos.x;
    v1.x = x1;
    v1.y = y - FX32_CONST(30);
    v1.z = z1;
    int x2 = this->m_pos.x;
    int z2 = this->m_pos.z;
    v2.x = x2;
    v2.z = z2;
    v2.y = y + FX32_CONST(170);
    int scan_result = -64;
    line.set_obj_and_line(v1, v2, this);
    if (line.detect_clsn()) {
        ::FxVec3 clsn_pos = line.get_clsn_pos();
        int d = (clsn_pos.y - this->m_pos.y) / FX32_ONE;
        if (d > SQUISH_SCAN_MAX) d = SQUISH_SCAN_MAX;
        if (d < 0) d = 0;
        scan_result = d;
    }
    return scan_result;
}

/* Probes down from 0x32000 above the feet; if the ground is within 0x64000 of the current height
 * it snaps m_pos.y (and m_attach_offset_y) onto it and returns 1, else returns 0. Callers:
 * st_squish_main and the squish ground re-check. */
int daPly_c::try_snap_to_ground() {
    dBgCh_Gnd rg;
    FxVec3 v;
    int y;
    v.x = this->m_pos.x;
    y = this->m_pos.y;
    v.y = y;
    v.z = this->m_pos.z;
    v.y = y + FX32_CONST(50);
    rg.set_obj_and_pos(v, this);
    if (rg.detect_clsn() == 0) {
        return 0;
    }
    {
        int hit = rg.clsn_y;
        int d = hit - this->m_pos.y;
        if (d < 0) d = -d;
        if (d >= FX32_CONST(100)) {
            return 0;
        }
        this->m_pos.y = hit;
        m_attach_offset_y = this->m_pos.y;
        return 1;
    }
}

int daPly_c::st_squish_cleanup() {
    int val = FX32_CONST(1);
    if (m_is_mega != 0)
        val = FX32_CONST(3);

    m_scale.x = val;
    m_scale.y = val;
    m_scale.z = val;

    md_cc_ac_pos_c.flags &= ~4;
    return 1;
}

int daPly_c::st_squish_main() {
    switch (m_state_step) {
    case 0:
        if (check_squish_ground() != 0)
            return 1;
        {
            int r = get_ceiling_height(m_attach_offset_y);
            if (r >= 0) {
                m_scale.y = (r << 12) / 160;
                if (r >= SQUISH_FLATTEN_START)
                    break;
                if (m_state_phase != 2)
                    break;
                Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_H, m_cam_space_pos);
                m_scale.y = FX32_CONST(0.0625);
                m_state_step = 2;
                m_state_arg = 1;
                if (m_is_metal == 0) {
                    if (take_damage((SQUISH_HURT_UNITS * PLAYER_HEALTH_UNIT), 1) != 0)
                        m_state_arg = 2;
                }
                {
                    dActor_c *a = m_attached_actor;
                    if (a != 0) {
                        if (is_actor_id(a, da_ply_actor_batan) || is_actor_id(a, da_ply_actor_batanking))
                            /* daBtn_c::unk_407: daBtn_c.h is not included here (it would
                               renumber this file's compiler-generated names). */
                            *((u8 *)a + 1031) = 1;
                    }
                }
            } else {
                m_state_timer = 10;
                m_state_step++;
            }
        }
        break;
    case 1:
        if (m_state_timer != 0) {
            m_scale.y += FX32_CONST(0.0625);
            if (m_scale.y > FX32_ONE)
                m_scale.y = FX32_ONE;
        } else {
            m_scale.y = FX32_ONE;
            this->change_state(st_walk);
        }
        break;
    case 2:
        if (check_squish_ground() != 0)
            return 1;
        if (get_ceiling_height(m_attach_offset_y) < 0) {
            if (m_state_arg == 1) {
                start_scale_anim(1);
                this->change_state(st_walk);
            } else {
                m_state_step++;
                m_state_arg = 0;
            }
        }
        break;
    case 3:
        if (m_state_work == 2 && try_snap_to_ground() == 0) {
            this->change_state(st_fall);
            return 1;
        }
        if (m_state_arg != 0)
            break;
        if (this->get_health() != 0) {
            start_scale_anim(1);
            this->change_state(st_walk);
        }
        if (g_meter_shown_health != 0)
            break;
        coop_kill_player();
        m_state_arg++;
        break;
    case 4:
        if (m_state_timer != 0)
            break;
        if (m_state_arg != 1) {
            m_state_step = 3;
            break;
        }
        start_scale_anim(1);
        this->change_state(st_walk);
        break;
    }
    return 1;
}

/* st_squish: snaps back to the ground, or falls when there is none. */
int daPly_c::check_squish_ground() {

    if (m_state_work == 1) {
        int old;
        this->m_pos.y = m_attach_offset_y;
        old = this->m_pos.y;
        if (try_snap_to_ground() == 0) {
            this->change_state(st_fall);
            return 1;
        }
        this->m_pos.y = old;
    } else if (m_state_work == 2) {
        if (try_snap_to_ground() == 0) {
            this->change_state(st_fall);
            return 1;
        }
    }
    return 0;
}

int daPly_c::st_squish_init() {
    release_held_actor();
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_work = 0;
    m_state_phase = 0;
    m_horz_speed = 0;
    m_speed.y = 0;
    m_vert_accel = 0;
    m_state_step = 0;
    m_skip_ground_update = 1;
    m_attach_offset_y = m_pos.y;
    md_cc_ac_pos_c.flags |= 4;
    return 1;
}

/* A boss lands on the player (King Bob-omb, King Whomp, Goomboss): damage, a voice and 30
 * frames squished. */
int daPly_c::crush_from_above(unsigned int arg_) {
    u32 arg = arg_;

    int flag;

    if (!(m_clsn_flags & 1)) return 0;
    if (this->is_state(st_squish)) return 0;
    if (!is_vulnerable())
        return 0;

    flag = 1;
    if (m_is_metal == 0) {
        if (take_damage(arg << 8, 1))
            flag = 0;
    }

    Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_H, m_cam_space_pos);
    this->change_state(st_squish);
    m_scale.y = FX32_CONST(0.0625);
    m_state_step = 4;
    m_state_timer = 30;
    m_state_arg = flag;
    m_scale_anim_step = 0;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_teleport;
}

int daPly_c::try_enter_teleport_state() {

    unsigned short v = (unsigned short)(m_state_flags & 8);
    if (v == 0)
        return 0;
    m_state_flags &= ~8;
    this->change_state(st_teleport);
    return 1;
}

/* Teleporting, per frame, in two phases.
 *   0  fade the player out, then the screen to white over 16 frames; move
 *      him to the destination teleporter (area and facing from its
 *      parameter) and re-seat the collider and camera there.
 *   1  bring the screen back and fade him in. At full opacity he swims if
 *      the water surface is at least 0x64 above him and a ground probe from
 *      there hits, otherwise he walks; the touch-screen arrows return and
 *      the next teleport waits 60 frames.
 * m_state_work is the white-out level, applied every frame.
 */
int daPly_c::st_teleport_main() {
    extern dCamera_c *g_camera;
    switch (m_state_step) {
    case 0:
        if (m_opacity > 1) {
            (this->m_opacity)--;
            break;
        }
        (this->m_state_work)++;
        if (m_state_work >= TELEPORT_FADE_FRAMES) {
            ObjTeleport* obj = get_teleport_dest_obj((u8)(m_teleport_id - 1));
            int tx = obj->x << 12;
            int tz = obj->z << 12;
            int ty = obj->y << 12;
            m_pos.x = tx;
            m_pos.y = ty;
            m_pos.z = tz;
            m_area_id = obj->param & 0xf;
            m_angle.y = ((obj->param >> 4) & 0xf) << 12;
            m_prev_angle.y = m_angle.y;
            m_ground_y = PLY_NO_FLOOR_Y;
            m_water_surface_y = PLY_NO_FLOOR_Y;
            d_bg_ch_actr_set_actor_pos(&m_mesh_clsn, &m_pos);
            m_opacity = 0;
            coop_warp_snap(this); /* sm64ds-coop: g_camera->snap_to_player(), for this console's player only */
            Audio::play_char_voice(m_character, NCS_SE_VO_PRESSED, m_cam_space_pos);
            Audio::play_bank0(NCS_SE_PT_WARP, m_cam_space_pos);
            m_state_step = 1;
        }
        break;
    case 1:
        if (m_state_work != 0) {
            if (m_state_work >= TELEPORT_FADE_FRAMES) {
                if (g_water_height > m_pos.y + FX32_CONST(100))
                    m_is_underwater = 1;
            }
            (this->m_state_work)--;
            break;
        }
        (this->m_opacity)++;
        clear_player_warp(m_player_no);
        if (m_opacity >= PLAYER_OPACITY_MAX) {
            int hit = 0;
            m_opacity = PLAYER_OPACITY_MAX;
            if (g_water_height >= m_pos.y + FX32_CONST(100)) {
                FxVec3 v;
                dBgCh_Gnd rc;
                {
                    int vz = m_pos.z;
                    int vy = g_water_height + FX32_CONST(100);
                    int vx = m_pos.x;
                    v.x = vx;
                    v.y = vy;
                    v.z = vz;
                }
                rc.set_obj_and_pos(v, this);
                if (rc.detect_clsn())
                    hit = 1;
            }
            if (hit)
                this->change_state(st_swim);
            else
                this->change_state(st_walk);
            m_teleport_timer = 60;
            coop_warp_end(this); /* sm64ds-coop: g_show_touch_screen_arrows = 1 and sound_play_bank2_2_d(0x24), the same */
        }
        break;
    }
    coop_warp_bright(this); /* sm64ds-coop: G2_SetBlendBrightness(0x3f, m_state_work), the same */
    advance_anims();
    return 1;
}

int daPly_c::st_teleport_init() {
    disable_interaction();
    m_state_work = 0;
    m_state_step = 0;
    m_horz_speed = 0;
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    Audio::play_bank0(NCS_SE_PT_WARP, m_cam_space_pos);
    return 1;
}

int daPly_c::show_star_count_message() {
    extern dCamera_c *g_camera;
    int idx;

    if (g_new_star_collected != 0) {
        idx = -1;
        switch (count_stars()) {
        case 1:
            idx = 0;
            break;
        case 3:
            idx = 1;
            break;
        case 8:
            idx = 2;
            break;
        case 12:
            idx = 3;
            break;
        case 30:
            idx = 4;
            break;
        case 50:
            idx = 5;
            break;
        case 80:
            idx = 6;
            break;
        }

        if (idx == -1)
            return 0;

        if (show_message(*this, s_star_count_messages[idx], 0, 0, 2)) {
            g_camera->hold_for_script();
            return 1;
        }
    }

    return 0;
}

/* Cleanup hook of the ST_LEVEL_ENTER player state-machine state; a no-op
 * that returns VS_FAIL (1). The implicit daPly_c* this is unused.
 */
s32 daPly_c::st_level_enter_cleanup() {
    return 1;
}

/* Level-entry cutscene, per frame. m_state_work indexes a table of
 * POINTERS TO MEMBER FUNCTION -- the same ARM/Itanium pmf representation
 * daPly_c::MachineState uses -- and the selected step runs against the player. Six of
 * the m_state_step values additionally make the player the camera's focus
 * actor (dCamera_c::m_focus_actor, through the camera pointer g_camera).
 */

int daPly_c::st_level_enter_main() {
    extern void (daPly_c::*s_level_enter_steps[])();
    extern dCamera_c *g_camera;
    switch (m_state_step) {
    case 8: case 9: case 11: case 12: case 16: case 18:
        g_camera->m_focus_actor = this;
        break;
    case 10: case 13: case 14: case 15: case 17:
    default:
        break;
    }
    (this->*s_level_enter_steps[m_state_work])();
    if (m_state_arg == 0)
        advance_anims();
    return 1;
}

/* Level-enter step 6, after key_get: the voice and the key flag at their frames, then the wait
 * anim. */
void daPly_c::update_level_enter_show_key() {
    int id;

    id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_VOICE_FRAME))
        Audio::play_char_voice(m_character, NCS_SE_VO_RETURN, m_cam_space_pos);

    id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_CLEAR_SCREEN_FRAME))
        g_level_clear_screen_active = 1;

    if (this->finished_anim()) {
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_state_work = 2;
    }
}

/* Level-enter step 5: once m_state_timer runs out, launches the player at the speed of his
 * entrance kind. */
void daPly_c::launch_level_enter() {
    if (m_state_timer != 0) {
        this->m_speed.y = 0;
        this->m_horz_speed = 0;
        return;
    }
    m_state_wait_timer = 0;
    m_state_work = 0;
    this->m_vert_accel = -FX32_CONST(4);
    switch (m_state_step) {
    case 12:
        this->m_angle.y = this->m_angle.y + DEG(180);
    case 11:
    case 18:
        this->m_horz_speed = FX32_CONST(32);
        m_state_wait_timer = 6;
        break;
    case 9:
        this->m_angle.y = this->m_angle.y + DEG(180);
    case 8:
    case 16:
        this->m_speed.y = FX32_CONST(64);
        this->m_horz_speed = FX32_CONST(24);
        break;
    case 13:
        this->m_speed.y = FX32_CONST(54);
        this->m_horz_speed = FX32_CONST(10);
        m_state_arg = 0;
        break;
    case 17:
        this->m_speed.y = FX32_CONST(60);
        this->m_horz_speed = FX32_CONST(10);
        m_state_arg = 0;
        break;
    }
}

extern "C" {
extern daPly_c::MachineState st_fly;
}

/* Level-enter step 3 (flying in): when the anim ends, the entry event or st_fly. */
void daPly_c::update_level_enter_fly_in() {

    if (this->finished_anim() == 0)
        return;
    m_state_step = 1;
    if (try_start_level_entry_event() != 0)
        return;
    this->change_state(st_fly);
}

/* Level-enter step 2, slot 2 of the 7-entry table st_level_enter_main dispatches: sets
 * m_level_entry_done and returns early while g_vs_countdown_number is set; when m_state_wait_timer is 0 it
 * goes to the swim state (entrance step 1) or the walk state, and for the walk state offers the
 * star-count message after a star return without a key (m_key_model_id < 0 and g_prev_return_state 1)
 * and then try_start_level_entry_event; ends with apply_pending_hat_character. */
void daPly_c::finish_level_enter() {
    extern unsigned char g_prev_return_state[];
    m_level_entry_done = 1;
    if (g_vs_countdown_number != 0)
        return;
    if (m_state_wait_timer == 0) {
        this->m_prev_angle.y = this->m_angle.y;
        if (m_state_step == 1) {
            this->change_state(st_swim);
        } else {
            this->change_state(st_walk);
            if (m_key_model_id < 0 && g_prev_return_state[0] == 1) {
                if (show_star_count_message() != 0)
                    return;
            }
            if (try_start_level_entry_event() != 0)
                return;
        }
    }
    apply_pending_hat_character();
}

extern "C" {
/* Level-enter step 4: finds the water surface above the player, then finishes the entry. */
void player_level_enter_find_water(daPly_c *player) {
    dBgCh_Gnd rg;
    FxVec3 v;
    int z = player->m_pos.z;
    int d = g_level_max_y;
    int x = player->m_pos.x;
    v.x = x;
    v.y = d;
    v.z = z;
    rg.m_probe_height = d << 1;
    rg.set_obj_and_pos(v, player);
    rg.start_detecting_water();
    if (rg.detect_clsn()) {
        if (clps_is_water((int *)&rg.surface) != 0) {
            player->m_water_surface_y = rg.clsn_y;
            g_water_height = player->m_water_surface_y;
        }
    }
    rg.m_probe_height = FX32_CONST(500);
    player->finish_level_enter();
}
}

/* Level-enter step 1 (m_state_work index 1 of the table st_level_enter_main dispatches): once
 * grounded it plays the landing voices at their anim frames (RETURN_DOWN at frame 0x52,
 * RETURN_STAR at 0x20, RETURN_NOCAP at 0x23) and, when the anim ends, either spawns the key actor 0x11a for entrance steps
 * 0x10/0x12 (work 6) or hands over to step 2, finish_level_enter. */
void daPly_c::update_level_enter_landing() {
    typedef unsigned char u8;
    typedef unsigned short u16;
    typedef unsigned int u32;
    typedef signed char s8;
    int id;

    if (m_is_airborne != 0)
        return;

    if (this->is_anim(PLAYER_ANIM_RETURN_DOWN)) {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_DOWN_MAMMAMIA_FRAME)) {
            Audio::play_char_voice(m_character, NCS_SE_VO_MAMMAMIA, m_cam_space_pos);
        }
    }

    if (this->is_anim(PLAYER_ANIM_RETURN_STAR)) {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_STAR_VOICE_FRAME)) {
            Audio::play_char_voice(m_character, NCS_SE_VO_RETURN, m_cam_space_pos);
        }
    }

    if (this->is_anim(PLAYER_ANIM_RETURN_NOCAP)) {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_NOCAP_VOICE_FRAME)) {
            Audio::play_char_voice(m_character, NCS_SE_VO_RET_NOCAP, m_cam_space_pos);
        }
    }

    id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(ANIM_RETURN_NOCAP_CLEAR_SCREEN_FRAME)) {
        if (this->is_anim(PLAYER_ANIM_RETURN_NOCAP)) {
            g_level_clear_screen_active = 1;
        }
    }

    if (!this->finished_anim())
        return;

    {
        u8 st = m_state_step;
        if (st == LEVEL_ENTER_RETURN_WITH_KEY || st == LEVEL_ENTER_PAINTING_WITH_KEY) {
            void *actor;
            this->set_anim(PLAYER_ANIM_KEY_GET, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            actor = spawn(da_ply_actor_obj_key, m_key_model_id, m_pos, &m_angle, this->m_area_id, -1);
            if (create_param == PLAYER_CHAR_WARIO) {
                ((daObjKey_c *)actor)->set_collect_anim(4);
            } else {
                ((daObjKey_c *)actor)->set_collect_anim(1);
            }
            m_state_work = 6;
            return;
        }
    }

    if (this->is_anim(PLAYER_ANIM_RETURN_STAR)) {
        g_level_clear_screen_active = 1;
    }

    if (IsVsMode() ||
        ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) && !is_castle_fall_cutscene_running()))
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);

    m_state_work = 2;
}

/* Level-enter step 0: plays sound 6 at frame 0 of anim 0x56 (airborne or not); while still
 * airborne it also plays sound 0x28 (play_bank3_sound_at_position, at m_cam_space_pos) when m_state_wait_timer hits 1
 * for entrance steps 0xb, 0xc and 0x12; on landing it plays the landing sound, heals 0x880 after
 * a course return (g_prev_return_state 1 or 2), picks the landing anim by entrance step and moves
 * to step 1. */
void daPly_c::update_level_enter_fall() {
    extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *);
    extern u8 g_prev_return_state;
    if (this->is_anim(PLAYER_ANIM_ROLL))
    {
        int model = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[model]->will_hit_frame(0)) {
            Audio::play_bank0(NCS_SE_PT_ROLL, m_cam_space_pos);
        }
    }

    if (m_is_airborne == 0)
    {
        play_landing_sound_once();
        m_state_arg = 0;
        m_state_work = 1;
        if (g_prev_return_state == 1 || g_prev_return_state == 2) {
            this->heal(PLAYER_HEALTH_FULL);
        }
        switch (m_state_step)
        {
        case 3:
        case 10:
            this->set_anim(PLAYER_ANIM_2JMPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            break;
        case 4:
            this->m_horz_speed = 0;
            this->set_anim(PLAYER_ANIM_LAEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            break;
        case 6:
        case 7:
            m_is_airborne = 1;
            m_land_sound_played = 0;
            this->m_horz_speed >>= 2;
            this->m_speed.y = -(this->m_speed.y >> 2);
            m_state_arg = 0;
            this->set_anim(PLAYER_ANIM_BKDWN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            break;
        case 5:
        case 8:
        case 9:
        case 11:
        case 12:
        case 15:
            this->m_horz_speed = 0;
            break;
        case 13:
        case 16:
        case 17:
        case 18:
            this->m_horz_speed = 0;
            this->set_anim(PLAYER_ANIM_JMPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            break;
        }
        if (g_prev_return_state == 2) {
            Audio::play_char_voice(m_character, NCS_SE_VO_OUT, m_cam_space_pos);
        }
    }
    else
    {
        u8 t = m_state_step;
        if (t == LEVEL_ENTER_PAINTING || t == LEVEL_ENTER_PAINTING_LOST_LIFE || t == LEVEL_ENTER_PAINTING_WITH_KEY)
        {
            if (m_state_wait_timer == 1)
            {
                play_bank3_sound_at_position(NCS_SE_SCT_OUTOFPICTURE, &m_cam_space_pos);
            }
        }
    }
}

int daPly_c::st_level_enter_init() {
    extern u8 g_prev_return_state;

    u32 anim = s_level_enter_anims[m_state_step];
    if (SaveImage::has_player_lost_cap() != 0) {
        if (anim == PLAYER_ANIM_RETURN_STAR) anim = PLAYER_ANIM_RETURN_NOCAP;
    }
    this->set_anim(anim, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);

    u8 st = m_state_step;
    if (st != 3 && st != LEVEL_ENTER_FLY_ROLL && st != 0) {
        m_models.m_body_models[this->get_body_model_id((u8)create_param, 0)]->set_flags(PLAYER_ANIM_FLAG_ONCE);
        if (m_state_step == 2) {
            dExtFrameCtrl_c *p =
                &(dExtFrameCtrl_c &)*m_models.m_body_models[this->get_body_model_id((u8)create_param, 0)];
            p->curr_frame = FX32_CONST(20);
        }
    }

    m_key_model_id = -1;
    disable_interaction();
    m_jump_combo_stage = 0;
    m_horz_speed = 0;
    m_state_arg = 0;
    m_prev_angle.y = m_angle.y;
    m_state_work = 0;
    dBgCh_Gnd rg;

    switch (m_state_step) {
    case 0: {
        FxVec3 pos;
        int hit;
        int y = m_pos.y;
        int z = m_pos.z;
        int x = m_pos.x;
        int w = y + FX32_CONST(200);
        pos.x = x;
        pos.y = w;
        pos.z = z;
        rg.set_obj_and_pos(pos, this);
        hit = PLY_NO_FLOOR_Y;
        if (rg.detect_clsn() != 0)
            hit = rg.clsn_y;
        m_pos.y = hit;
        m_state_work = 2;
        {
            if (!is_castle_fall_cutscene_running())
                m_state_wait_timer = 30;
            else m_state_wait_timer = 0;
        }
        break;
    }
    case 1:
        m_vert_accel = 0;
        m_state_work = 4;
        m_is_underwater = 1;
        break;
    case 5:
    case 15:
        m_state_arg = 1;
        break;
    case 11:
    case 12: {
        s32 idx;
        s16 cosv, sinv;
        if (try_load_returned_key_model() != 0)
            m_state_step = LEVEL_ENTER_PAINTING_WITH_KEY;
        m_pos.y += FX32_CONST(100);
        idx = ((u16)(s16)(m_angle.y + DEG(180)) >> 4) * 2;
        cosv = FX_SinCosTable_[idx];
        sinv = FX_SinCosTable_[idx + 1];
        m_pos.x += FX_MUL(FX32_CONST(160), cosv);
        m_pos.z += FX_MUL(FX32_CONST(160), sinv);
        m_state_timer = 32;
        m_state_arg = 1;
        m_vert_accel = 0;
        m_state_work = 5;
        break;
    }
    case 8:
    case 9:
        if (try_load_returned_key_model() != 0)
            m_state_step = LEVEL_ENTER_RETURN_WITH_KEY;
        m_state_timer = 2;
        m_state_arg = 1;
        m_vert_accel = 0;
        m_state_work = 5;
        break;
    case 13:
    case 17: {
        u8 st2 = m_state_step;
        if (st2 == LEVEL_ENTER_JUMP_OUT_SHORT) m_state_timer = 2;
        else
            m_state_timer = 32;
        m_state_arg = 1;
        m_vert_accel = 0;
        m_state_work = 5;
        if (g_current_sublevel == SUBLEVEL_TIBI_DEKA_D)
            coop_system_sound_effect(NCS_SE_SYS_DOKAN_IN); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
        else if (g_current_sublevel == SUBLEVEL_TIBI_DEKA_T)
            coop_system_sound_effect(NCS_SE_SYS_POWER_UP); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
        break;
    }
    case 2:
        if (create_param != PLAYER_CHAR_MARIO) {
            m_state_step = LEVEL_ENTER_FLY_ROLL;
            this->set_anim(s_level_enter_anims[m_state_step], PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        } else {
            this->init_wing_feathers(0);
            m_state_work = 3;
            m_speed.y = 0;
            m_vert_accel = 0;
        }
        break;
    default:
        break;
    }

    m_is_airborne = 1;
    m_land_sound_played = 0;
    {
        u8 c2 = g_current_entrance_id;
        if (g_current_sublevel == 2) {
            if (c2 == 0 || (c2 == 14 && g_prev_return_state != 1)) {
                coop_system_sound_effect(NCS_SE_SYS_RETURN_CASTLE); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
            }
        } else if (g_current_sublevel == 1 && (c2 == 6 || c2 == 7 || (u32)(c2 - 9) <= 1)) {
            coop_system_sound_effect(NCS_SE_SYS_RETURN_CASTLE); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
        }
    }

    return 1;
}

/* On returning from a key course (g_prev_return_state 1) maps g_last_course_sublevel
 * 0x24/0x26/0x2d/0x2f/0x31 to m_key_model_id 0..4, loads that key's models and starts anim 0x53;
 * returns 1 if a key was loaded. Called by st_level_enter_init. */
int daPly_c::try_load_returned_key_model() {
    extern u8 g_prev_return_state;
    if (g_prev_return_state == 1) {
        switch (g_last_course_sublevel) {
        case SUBLEVEL_KOOPA1_BOSS: m_key_model_id = 0; break;
        case SUBLEVEL_KOOPA2_BOSS: m_key_model_id = 1; break;
        case SUBLEVEL_EX_MARIO: m_key_model_id = 2; break;
        case SUBLEVEL_EX_LUIGI: m_key_model_id = 3; break;
        case SUBLEVEL_EX_WARIO: m_key_model_id = 4; break;
        }

        if (m_key_model_id >= 0) {
            load_key_models(m_key_model_id);
            m_loaded_resource_flags |= PLAYER_RES_KEY_MODELS;
            this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            return 1;
        }
    }
    return 0;
}

void daPly_c::start_level_entry(int i) {
    extern unsigned char g_prev_return_state;
    unsigned char g;
    m_state_step = s_level_enter_kind_by_entrance[i];
    g = g_prev_return_state;
    if (g == 2) {
        unsigned char s = m_state_step;
        switch (s) {
        case 4:
            m_state_step = 5;
            break;
        case 8:
            m_state_step = 9;
            break;
        case LEVEL_ENTER_PAINTING:
            m_state_step = LEVEL_ENTER_PAINTING_LOST_LIFE;
            break;
        }
        heal(-PLAYER_HEALTH_FULL);
        heal(PLAYER_HEALTH_UNIT);
    } else if (g == 1) {
        if (m_state_step == 4) {
            m_state_step = LEVEL_ENTER_FALL_WITH_STAR;
        }
    }
    change_state(st_level_enter);
}

int daPly_c::is_entering_level() {
    if (this->is_state_entering_level() == 0)
        return 0;
    unsigned char s = m_state_step;
    if (s == 8 || s == 9 || s == LEVEL_ENTER_RETURN_WITH_KEY)
        return 1;
    return 0;
}

int daPly_c::is_state_entering_level() {

    if (this->is_state(st_level_enter))
        return 1;
    return this->is_state(st_debug_fly);
}

/* A no-control player landing in water: the splash, the underwater flag and the no-control
 * camera. */
int daPly_c::try_no_control_splash() {
    unsigned char v;
    if (this->is_state(st_no_control) && m_state_step == PLAYER_NOCTRL_STEP_LAND) {
        v = m_no_ctrl_kind;
        /* (u8)(v - 2) <= 1: PLAYER_NOCTRL_COLLECT or PLAYER_NOCTRL_KEY_EXIT. */
        if (v == PLAYER_NOCTRL_STAR_EXIT || v == PLAYER_NOCTRL_STAR_STAY ||
            v == PLAYER_NOCTRL_WHITE_DOOR_STAR || (unsigned char)(v + 254) <= 1) {
            if (m_state_arg == 0) {
                spawn_water_splash();
                this->m_vert_accel = 0;
                m_is_underwater = 1;
                m_state_arg = 1;
                start_no_control_camera();
                return 1;
            }
        } else if (v == PLAYER_NOCTRL_CHANGE_CAP) {
            spawn_water_splash();
            this->m_vert_accel = 0;
            m_is_underwater = 1;
            this->set_anim(PLAYER_ANIM_PUTON_CAP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_NOCTRL_STEP_CHANGE_CAP;
        }
    }
    return 0;
}

/* Picks the camera for a no-control kind: start_dance_cutscene(-1) for the star dances and the
 * white-door star, start_dance_cutscene(5) for KEY_EXIT, otherwise dCamera_c::set_no_control_state. Also starts
 * anim 0x19 (0xac underwater), zeroes the vertical speed and skips the ground update.
 * Called from try_no_control_splash, update_door_reward and wait_for_no_control_landing. */
void daPly_c::start_no_control_camera() {
    extern dCamera_c *g_camera;
    u8 s = m_no_ctrl_kind;
    dCamera_c *g = g_camera;
    if (s == PLAYER_NOCTRL_STAR_EXIT || s == PLAYER_NOCTRL_STAR_STAY || s == PLAYER_NOCTRL_WHITE_DOOR_STAR) {
        g->start_dance_cutscene(m_player_no, -1);
    } else if (s == PLAYER_NOCTRL_KEY_EXIT) {
        g->start_dance_cutscene(m_player_no, 5);
    } else {
        g->set_no_control_state(m_player_no);
    }
    if (m_is_underwater != 0) {
        this->set_anim(PLAYER_ANIM_SWIM_STAR_GET, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        this->m_vert_accel = 0;
    } else {
        this->set_anim(PLAYER_ANIM_STAR_GET, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    {
        u8 t = m_no_ctrl_kind;
        if (t == PLAYER_NOCTRL_STAR_EXIT || t == PLAYER_NOCTRL_KEY_EXIT) {
            m_state_step = PLAYER_NOCTRL_STEP_STAR_EXIT;
        } else {
            m_state_step = PLAYER_NOCTRL_STEP_COLLECT_END;
        }
    }
    this->m_speed.y = 0;
    this->m_vert_accel = this->m_speed.y;
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_JOY, m_cam_space_pos);
    if (m_state_phase != 0) return;
    coop_system_sound_effect(NCS_SE_SYS_GET_STAR); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
}

int daPly_c::st_no_control_cleanup() {
    int v = FX32_CONST(1);
    if (m_is_mega)
        v = FX32_CONST(3);
    m_scale.x = v;
    m_scale.y = v;
    m_scale.z = v;
    if (m_no_ctrl_kind == PLAYER_NOCTRL_WHITE_DOOR_STAR)
        CutsceneScript::wrap_up();
    return 1;
}

int daPly_c::st_no_control_main() {
    u8 mode = m_no_ctrl_kind;
    if (mode == PLAYER_NOCTRL_STAR_EXIT || mode == PLAYER_NOCTRL_STAR_STAY || (mode == PLAYER_NOCTRL_WHITE_DOOR_STAR && m_state_step != PLAYER_NOCTRL_STEP_DOOR_REWARD)) {
        if (CutsceneScript::is_dance_rotate_cutscene_running() == 0) {
            m_angle.y = get_angle_to_camera(m_player_no);
            m_prev_angle.y = m_angle.y;
        }
    }

    switch (m_state_step) {
    case PLAYER_NOCTRL_STEP_LAND:
        wait_for_no_control_landing();
        break;
    case PLAYER_NOCTRL_STEP_STAR_EXIT:
        if (update_star_exit() != 0)
            return 1;
        break;
    case PLAYER_NOCTRL_STEP_COLLECT_END:
    case PLAYER_NOCTRL_STEP_CHANGE_CAP:
        update_collect_end();
        break;
    case PLAYER_NOCTRL_STEP_FIRST_CAP_EVENT:
        update_first_cap_event();
        break;
    case PLAYER_NOCTRL_STEP_OPEN_MESSAGE:
        open_no_control_message();
        return 1;
    case PLAYER_NOCTRL_STEP_WAIT_MESSAGE:
        if (wait_no_control_message() != 0)
            return 1;
        break;
    case PLAYER_NOCTRL_STEP_STAND_AFTER_LANDING:
    case PLAYER_NOCTRL_STEP_STAND:
        if (m_state_wait_timer == 0)
            m_horz_speed = 0;
        if (m_no_ctrl_kind == PLAYER_NOCTRL_WARP && m_is_underwater != 0) {
            m_vert_accel = 0;
            m_speed.y = 0;
        } else {
            float_to_water_surface();
        }
        if (m_no_ctrl_kind == PLAYER_NOCTRL_STAR_EXIT || m_no_ctrl_kind == PLAYER_NOCTRL_KEY_EXIT)
            return 1;
        break;
    case PLAYER_NOCTRL_STEP_HEAD_TURN:
    case PLAYER_NOCTRL_STEP_HEAD_TURN_END:
        if (update_no_control_head_turn() != 0)
            return 1;
        break;
    case PLAYER_NOCTRL_STEP_ENTER_DOOR_PUSH:
    case PLAYER_NOCTRL_STEP_ENTER_DOOR_PULL:
        update_enter_door();
        break;
    case PLAYER_NOCTRL_STEP_BOO_CAGE_RISE:
        update_boo_cage_rise();
        break;
    case PLAYER_NOCTRL_STEP_BOO_CAGE_SHRINK:
        update_boo_cage_shrink();
        break;
    case PLAYER_NOCTRL_STEP_BOO_CAGE_FALL:
        update_boo_cage_fall();
        break;
    case PLAYER_NOCTRL_STEP_WAIT_BEFORE_WALK:
        update_wait_before_walk();
        break;
    case PLAYER_NOCTRL_STEP_WALK_INTO_STAR_DOOR:
        update_walk_into_star_door();
        break;
    case PLAYER_NOCTRL_STEP_UNLOCK_KEY_DOOR:
        update_unlock_key_door();
        break;
    case PLAYER_NOCTRL_STEP_MEGA_GROW:
        update_mega_grow();
        break;
    case PLAYER_NOCTRL_STEP_UNLOCK_STAR_DOOR:
        update_unlock_star_door();
        break;
    case PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR:
        if (m_is_opening_big_door == 0)
            this->change_state(st_walk);
        break;
    case PLAYER_NOCTRL_STEP_PUT_CAP_ON_LAND:
        if (m_is_airborne == 0) {
            this->set_anim(PLAYER_ANIM_PUTON_T_CAP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_NOCTRL_STEP_PUT_CAP_ON;
        }
        break;
    case PLAYER_NOCTRL_STEP_PUT_CAP_ON: {
        int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_PUT_CAP_ON_FRAME))
            m_has_no_cap = 0;
        if (this->finished_anim())
            this->change_state(st_walk);
        break;
    }
    case PLAYER_NOCTRL_STEP_DOOR_REWARD:
        update_door_reward();
        break;
    case PLAYER_NOCTRL_STEP_FIRST_CHANGE:
        if (update_first_change() != 0)
            return 1;
        break;
    case PLAYER_NOCTRL_STEP_HEAD_TRACK:
        if (update_head_track_target() != 0)
            return 1;
        break;
    }

    advance_anims();
    return 1;
}

/* st_no_control step 26: eases m_angle_y_speed toward the vertical angle to m_state_target
 * (measured from 0x64000 above the player) and turns the head with it. */
unsigned char daPly_c::update_head_track_target() {
    FxVec3 v;
    short ang;
    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    v.y += FX32_CONST(100);
    ang = vec3_vert_angle(&m_state_target, &v);
    approach_linear2(this->m_angle_y_speed, -ang, DEG(5.625));
    m_head_rot[0] = 0;
    m_head_rot[1] = 0;
    m_head_rot[0] = this->m_angle_y_speed;
    m_head_rot_mode = 3;
    return 0;
}

/* PLAYER_NOCTRL_STEP_FIRST_CHANGE: the first_change anim takes the cap off and puts it back
 * on, then the character's message opens. */
int daPly_c::update_first_change() {
    extern int g_next_actor_update_mask;
    u32 s8;
    int id;

    s8 = this->create_param;
    if (s8 <= 1) {
        id = this->get_body_model_id(s8 & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(s_first_change_cap_off_frames[s8])) {
            m_has_no_cap = 1;
        }
        s8 = this->create_param;
        id = this->get_body_model_id(s8 & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(s_first_change_cap_on_frames[s8])) {
            m_has_no_cap = 0;
        }
    }
    if (m_state_arg == 0) {
        s8 = this->create_param;
        id = this->get_body_model_id(s8 & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(s_first_change_message_frames[s8])) {
            char* o;
            m_flags |= ACTOR_UPDATE_MASK_TALK;
            o = (char *)m_talk_actor;
            if (o != 0) {
                ((dActor_c *)o)->m_flags &= ~ACTOR_UPDATE_MASK_TALK;
            }
            g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
            DialogMessage::open_message(s_first_change_messages[this->create_param]);
            m_state_arg = 1;
            return 1;
        }
    } else {
        char* o;
        if (g_msg_box_open != 0) return 1;
        g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
        m_flags &= ~ACTOR_UPDATE_MASK_TALK;
        o = (char *)m_talk_actor;
        if (o != 0) {
            ((dActor_c *)o)->m_flags |= ACTOR_UPDATE_MASK_TALK;
            m_talk_actor = 0;
        }
        if (this->finished_anim()) {
            this->change_state(st_walk);
        }
    }
    return 0;
}

/* st_no_control step DOOR_REWARD: while active, ducks the music, damps the
 * forward speed (or launches on variant 1), and streams the sparkle trail;
 * when the anim finishes either spawns the cap-return actor with the level
 * fanfare (mode 0x10) or spawns the star and hands the player to it.
 */
int daPly_c::update_door_reward() {
    if (m_state_arg == 0) {
        coop_music_duck(this); /* sm64ds-coop: Sound::change_music_volume(0x14, 0x15666), ours only */
        if (m_state_timer == 0) {
            this->m_horz_speed = FX_MUL(this->m_horz_speed, FX32_CONST(0.9609));
            if (m_is_airborne == 0) {
                this->m_horz_speed = 0;
                this->m_speed.y = 0;
                this->set_anim(PLAYER_ANIM_2JMPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_arg = 1;
            }
        } else if (m_state_timer == 1) {
            this->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            this->m_horz_speed = FX32_CONST(26);
            this->m_speed.y = FX32_CONST(56);
            m_is_airborne = 1;
            m_land_sound_played = 0;
        }
        FxVec3 v = m_pos;
        v.y = m_pos.y + FX32_CONST(60);
        m_particle1 = coop_particle_new(m_particle1, PTCL_DOOR_REWARD_ROLL, v.x, v.y, v.z, 0, 0);
    } else if (this->finished_anim() != 0) {
        if (m_no_ctrl_kind == PLAYER_NOCTRL_CHARACTER_INTRO) {
            m_state_step = PLAYER_NOCTRL_STEP_FIRST_CHANGE;
            this->set_anim(PLAYER_ANIM_FIRST_CHANGE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_talk_actor = 0;
            if (this->create_param <= PLAYER_CHAR_LUIGI) {
                m_talk_actor = spawn(da_ply_actor_obj_mario_cap, (this->create_param << 8) | MARIO_CAP_KIND_DOOR_REWARD, m_pos, 0, this->m_area_id, -1);
            }
            switch (this->create_param) {
            case PLAYER_CHAR_MARIO:
                Audio::play_bank0(NCS_SE_PT_DEBUT_MARIO, m_cam_space_pos);
                break;
            case PLAYER_CHAR_LUIGI:
                Audio::play_bank0(NCS_SE_PT_DEBUT_LUIGI, m_cam_space_pos);
                break;
            case PLAYER_CHAR_WARIO:
                Audio::play_bank0(NCS_SE_PT_DEBUT_WARIO, m_cam_space_pos);
                break;
            }
        } else {
            daStar_c *st;
            this->m_speed.y = 0;
            m_attach_offset_y = DOOR_REWARD_STAR_MESSAGE;
            start_no_control_camera();
            st = (daStar_c *)spawn(da_ply_actor_star, DOOR_REWARD_STAR_SPAWN_PARAM, m_pos, &m_angle, this->m_area_id, -1);
            if (st != 0)
                st->collect_no_pose(this);
        }
        m_state_arg = 0;
    }
    return 0;
}

/* NoControl step 0x10 of kind 0xb (try_talk_to_key_door, started by start_unlock_key_door; daDoor_c's
 * St_UnlockingWithKey): plays sound 0x3b at frame 0x5f and 0x42 at 0x3c of the animation, and
 * when it ends runs finish_door_sequence and goes back to anim 0x47. */
int daPly_c::update_unlock_key_door() {
    extern void play_bank3_sound_at_position(unsigned int a, const FxVec3 *);
    int id;

    id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(ANIM_DOOR_UNLOCK_SOUND_FRAME)) {
        play_bank3_sound_at_position(NCS_SE_SCT_UNLOCK, &m_cam_space_pos);
    } else {
        id = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_DOOR_KEY_SET_SOUND_FRAME)) {
            play_bank3_sound_at_position(NCS_SE_SCT_KEY_SET, &m_cam_space_pos);
        } else if (this->finished_anim()) {
            finish_door_sequence();
            this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_root_motion_mode = 0;
        }
    }
    return 0;
}

/* NoControl step 0xf of kind 0xa (try_enter_star_door): walks toward m_state_target in anim 0x48; on
 * the first arrival it re-aims m_state_target 0x12c000 past m_state_anchor along the door angle in
 * m_angle_x_speed, on the second it runs finish_door_sequence. */
int daPly_c::update_walk_into_star_door() {
    int spd = this->m_horz_speed >> 3;
    if (spd < FX32_CONST(0.25)) spd = FX32_CONST(0.25);
    this->set_anim(PLAYER_ANIM_WALK, PLAYER_ANIM_FLAG_LOOP, spd, 0);
    this->m_prev_angle.y = vec3_horz_angle(&m_pos, &m_state_target);
    this->m_angle.y = this->m_prev_angle.y;
    if (VEC_Distance(&m_pos, &m_state_target) < FX32_CONST(10)) {
        if (m_state_arg == 0) {
            m_state_arg = 1;
            /* First entry constructs it: guard, three stores, ~FxVec3() registration. */
            static FxVec3 s_anchor_off(0, 0, FX32_CONST(300));
            vec3_rotate_y_and_translate(&m_state_target, &m_state_anchor, m_angle_x_speed, &s_anchor_off);
        } else {
            finish_door_sequence();
        }
    }
    return 0;
}

/* NoControl step 0xe: when the 20 frame m_state_timer set by start_wait_before_walk runs out, sets
 * the walking speed 0xa000 and moves to step 0xf. */
int daPly_c::update_wait_before_walk() {
    if (m_state_timer == 0) {
        this->m_horz_speed = FX32_CONST(10);
        m_state_step = PLAYER_NOCTRL_STEP_WALK_INTO_STAR_DOOR;
    }
    return 0;
}

/* NoControl step 0x12 of kind 0xe (try_talk_to_door, started by start_unlock_star_door; daDoor_c's
 * St_UnlockingWithStar): dims the music to volume 0x14, plays sound 0x3a at frame 0x40, and when
 * the anim ends shows the door message (0x188, or 0x29 when m_state_arg is set) in front of the
 * player. */
int daPly_c::update_unlock_star_door() {
    FxVec3 v;
    coop_music_duck(this); /* sm64ds-coop: Sound::change_music_volume(0x14, 0x15666), ours only */
    {
        int id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, false);
        dExtAnmModel_c *model = m_models.m_body_models[id];
        dExtFrameCtrl_c *a = &static_cast<dExtFrameCtrl_c &>(*model);
        if (a->will_hit_frame(ANIM_STAR_DOOR_UNLOCK_SOUND_FRAME))
            coop_system_sound_effect(NCS_SE_SYS_STARDOOR_UNLOCK); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
    }
    if (finished_anim() != 0) {
        /* First entry constructs it: guard, three stores, ~FxVec3() registration. */
        static FxVec3 s_door_msg_off(0, FX32_CONST(150), FX32_CONST(100));
        vec3_rotate_y_and_translate(&v, &m_pos, this->m_angle.y, &s_door_msg_off);
        m_restore_music_volume = 1;
        {
            u16 *fl = &this->m_state_flags;
            *fl |= PLAYER_SF_RELEASE_NO_CONTROL;
        }
        {
            u8 saved = m_is_opening_big_door;
            unsigned int msg = STAR_DOOR_UNLOCK_MESSAGE;
            if (m_state_arg)
                msg = STAR_DOOR_UNLOCK_MESSAGE_ALT;
            show_message(*this, msg, &v, 0, 2);
            m_is_opening_big_door = saved;
        }
    }
    return 0;
}

/* NoControl steps 7 and 8 of kind 7 (can_enter_door, started by start_enter_door): when the door
 * anim ends, marks m_is_opening_big_door if a level change is queued (g_next_sublevel >= 0), then
 * finish_door_sequence and back to anim 0x47. */
int daPly_c::update_enter_door() {
    if (this->finished_anim()) {
        if (g_next_sublevel >= 0)
            m_is_opening_big_door = 1;
        finish_door_sequence();
        m_root_motion_mode = 0;
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    return 0;
}

/* NoControl step 0x11 (started by start_mega_grow): grows m_scale by 0xf0 a frame up to 0x3000,
 * sparkles at anim frames 4 and 2 (PTCL_MEGA_GROW_A/B) and at frame 0x2f calls clear_no_control
 * (only m_is_no_control and collider flag 4) and starts the 600 frame Mega timer; from that frame a
 * player not underwater may leave through check_wait_cancels, and when the anim ends it returns to
 * the walk state, or to MetalWaterGround underwater. */
int daPly_c::update_mega_grow() {
    FxVec3 v;
    int val;
    int id;

    val = this->m_scale.y + FX32_CONST(0.0586);
    if (val >= FX32_CONST(3)) val = FX32_CONST(3);
    this->m_scale.x = val;
    this->m_scale.y = val;
    this->m_scale.z = val;

    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    v.y = this->m_pos.y + FX_MUL(this->m_scale.y, FX32_CONST(80));

    id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(4)) {
        coop_particle_simple(PTCL_MEGA_GROW_A, v.x, v.y, v.z);
    } else {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(2)) {
            coop_particle_simple(PTCL_MEGA_GROW_B, v.x, v.y, v.z);
        }
    }

    id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (m_models.m_body_models[id]->will_hit_frame(ANIM_MEGA_GROW_END_FRAME)) {
        clear_no_control();
        m_mega_timer = 600;
    }

    dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if ((unsigned int)(anim.curr_frame << 4) >> 16 >= ANIM_MEGA_GROW_END_FRAME) {
        if (m_is_underwater == 0) {
            if (check_wait_cancels(0))
                return 0;
        }
    }

    if (this->finished_anim()) {
        if (m_is_underwater != 0)
            this->change_state(st_metal_water_ground);
        else
            this->change_state(st_walk);
    }
    return 0;
}

/* NoControl step 0xd of kind 9 (jump_into_boo_cage): keeps shrinking m_scale by 0x80 a frame (floor
 * 0) while falling; on landing it calls enter_big_boos_haunt and moves to step 6. */
int daPly_c::update_boo_cage_fall() {
    int *p0 = &this->m_scale.x;
    int *p1 = &this->m_scale.y;
    int *scale_z = &this->m_scale.z;
    *p0 -= FX32_CONST(0.03125);
    *p1 -= FX32_CONST(0.03125);
    *scale_z -= FX32_CONST(0.03125);
    if (this->m_scale.x < 0) {
        this->m_scale.x = 0;
        this->m_scale.y = 0;
        this->m_scale.z = 0;
    }
    if (m_is_airborne == 0) {
        enter_big_boos_haunt();
        m_state_step = PLAYER_NOCTRL_STEP_STAND;
    }
    return 0;
}

/* NoControl step 0xc of kind 9: shrinks m_scale by 0x80 a frame; at anim frame 1 the first pass
 * only sets m_state_arg, the next starts anim 0x43 head down (m_angle.x 0x4000, falling gravity,
 * sound 0x1a) and moves to step 0xd, update_boo_cage_fall. */
int daPly_c::update_boo_cage_shrink() {

    this->m_scale.x -= FX32_CONST(0.03125);
    this->m_scale.y -= FX32_CONST(0.03125);
    this->m_scale.z -= FX32_CONST(0.03125);

    unsigned int id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, false);
    if (m_models.m_body_models[id]->will_hit_frame(1)) {
        if (this->m_state_arg == 0) {
            this->m_state_arg = 1;
        } else {
            this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            this->m_state_step = PLAYER_NOCTRL_STEP_BOO_CAGE_FALL;
            this->m_vert_accel = -FX32_CONST(4);
            m_angle.x = DEG(90);
            Audio::play_bank0(NCS_SE_PT_KAGO, m_cam_space_pos);
        }
    }
    return 0;
}

/* NoControl step 0xb of kind 9, after start_boo_cage_jump: slides x and z toward the cage in
 * m_state_target at 0x8000 a frame and lifts y toward 0x190000 above m_ground_y; when the lift
 * finishes it plays anim 0x56 and moves to step 0xc, update_boo_cage_shrink. */
int daPly_c::update_boo_cage_rise() {
    typedef unsigned int u32;
    typedef int s32;
    typedef unsigned char u8;
    int mid;
    approach_linear(this->m_pos.x, this->m_state_target.x, FX32_CONST(8));
    approach_linear(this->m_pos.z, this->m_state_target.z, FX32_CONST(8));
    if (approach_asymptotic_min_step(&m_pos.y, (this->m_ground_y) + FX32_CONST(400), FX32_CONST(0.125), FX32_CONST(100), FX32_CONST(16)) ==
        0) {
        this->m_state_step = PLAYER_NOCTRL_STEP_BOO_CAGE_SHRINK;
        this->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        this->m_state_arg = 0;
    }
    if (this->is_anim(PLAYER_ANIM_ROLL) != 0) {
        mid = this->get_body_model_id((create_param) & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[mid]->will_hit_frame(0) != 0) {
            Audio::play_bank0(NCS_SE_PT_ROLL, m_cam_space_pos);
        }
    }
    return 0;
}

/* PLAYER_NOCTRL_STEP_HEAD_TURN(_END): turns the head with m_angle_y_speed; HEAD_TURN_END ends in
 * st_walk. */
int daPly_c::update_no_control_head_turn() {

    if (m_state_step == PLAYER_NOCTRL_STEP_HEAD_TURN) {
        approach_linear2(m_angle_y_speed, DEG(22.5), DEG(5.625));
    } else {
        if (approach_linear2(m_angle_y_speed, DEG(90), DEG(1.40625))) {
            this->change_state(st_walk);
            return 1;
        }
    }
    m_head_rot[0] = 0;
    m_head_rot[1] = 0;
    m_head_rot[2] = m_angle_y_speed;
    m_head_rot_mode = 2;
    return 0;
}

/* NoControl step 0x15: holds while a message is up (g_msg_box_open), then clears the actor-update
 * flag 0x800000 and, when the anim ends, returns to the swim or walk state. */
int daPly_c::wait_no_control_message() {
    extern int g_next_actor_update_mask;
    if (g_msg_box_open != 0) return 1;
    m_flags &= ~ACTOR_UPDATE_MASK_TALK;
    g_next_actor_update_mask &= ~ACTOR_UPDATE_MASK_TALK;
    if (this->finished_anim()) {
        if (m_is_underwater != 0)
            this->change_state(st_swim);
        else
            this->change_state(st_walk);
    }
    return 0;
}

/* NoControl step 0x14: once m_state_timer runs out it opens the message whose id set_no_control_state
 * stored in m_attach_offset_y and moves to step 0x15, wait_no_control_message. */
int daPly_c::open_no_control_message() {
    if (m_state_timer == 0) {
        DialogMessage::open_message((short)m_attach_offset_y);
        m_state_step = PLAYER_NOCTRL_STEP_WAIT_MESSAGE;
    }
    return 0;
}

/* PLAYER_NOCTRL_STEP_FIRST_CAP_EVENT: starts event 6 once the cap change is over, then swims
 * or walks. */
int daPly_c::update_first_cap_event() {

    if (!is_changing_cap()) {
        if (m_state_phase == 0) {
            start_event(6);
            m_state_phase = 1;
        } else if (m_is_underwater != 0) {
            this->change_state(st_swim);
        } else {
            this->change_state(st_walk);
        }
    }
    return 0;
}

/* PLAYER_NOCTRL_STEP_COLLECT_END and CHANGE_CAP: opens the message at frame 0x20, or
 * swims/walks when the anim ends. */
int daPly_c::update_collect_end() {
    extern int g_next_actor_update_mask;
    extern dCamera_c *g_camera;
    int flag = 0;
    this->m_speed.y = 0;

    if (m_attach_offset_y != -1) {
        if (m_is_underwater == 0) {
            int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, flag);
            if (m_models.m_body_models[id]->will_hit_frame(32))
                flag = 1;
        } else {
            if (this->finished_anim()) flag = 1;
        }
    }

    if (flag != 0) {
        m_state_timer = 20;
        m_state_step = PLAYER_NOCTRL_STEP_OPEN_MESSAGE;
        this->m_speed.y = 0;
        m_flags |= ACTOR_UPDATE_MASK_TALK;
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_TALK;
        return 0;
    }

    if (this->finished_anim()) {
        if (m_state_step == PLAYER_NOCTRL_STEP_CHANGE_CAP) {
            if (!IsVsMode()) {
                if ((g_save_block.file.event_flags & FILE_EVENT_FIRST_CAP_EVENT_DONE) == 0 &&
                    SaveImage::is_character_unlocked(PLAYER_CHAR_MARIO) == 0 && m_hat_character == PLAYER_CHAR_MARIO &&
                    m_prev_character == PLAYER_CHAR_YOSHI) {
                    m_state_step = PLAYER_NOCTRL_STEP_FIRST_CAP_EVENT;
                    m_state_phase = 0;
                    g_camera->set_look_target_state(m_player_no, 0);
                    return 0;
                }
            }
        }
        if (m_is_underwater != 0)
            this->change_state(st_swim);
        else
            this->change_state(st_walk);
    }
    return 0;
}

/* PLAYER_NOCTRL_STEP_STAR_EXIT: 60 frames after the dance, leaves the level (STAR_EXIT) or
 * goes back to the castle (KEY_EXIT). */
int daPly_c::update_star_exit() {
    extern s8 g_return_sublevel;
    unsigned short st;

    this->m_speed.y = 0;

    st = m_state_timer;
    if (st != 0) {
        unsigned char sub;
        if (st == 1) {
            sub = m_no_ctrl_kind;
            if (sub == 0) {
                if (g_current_sublevel == SUBLEVEL_METAL_SWITCH) {
                    g_return_sublevel = 4;
                    g_return_entrance_id = 7;
                }
                coop_star_exit_level(); /* sm64ds-coop */
                m_state_step = 6;
            } else if (sub == 3) {
                switch (g_current_sublevel) {
                case SUBLEVEL_KOOPA1_BOSS:
                    g_return_sublevel = 2;
                    g_return_entrance_id = RETURN_ENTRANCE_KOOPA1_1F;
                    break;
                case SUBLEVEL_KOOPA2_BOSS:
                    g_return_sublevel = 4;
                    g_return_entrance_id = 9;
                    break;
                case SUBLEVEL_EX_MARIO:
                    g_return_sublevel = SUBLEVEL_PLAYROOM;
                    g_return_entrance_id = 3;
                    break;
                case SUBLEVEL_EX_LUIGI:
                    g_return_sublevel = 3;
                    g_return_entrance_id = 0;
                    break;
                case SUBLEVEL_EX_WARIO:
                    g_return_sublevel = 5;
                    g_return_entrance_id = RETURN_ENTRANCE_EX_WARIO_2F;
                    break;
                }
                coop_star_exit_level(); /* sm64ds-coop */
                m_state_step = 6;
            }
        }
        return 1;
    }

    {
        int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(ANIM_STAR_DOOR_TIMER_START_FRAME))
            m_state_timer = 60;
    }
    return 0;
}

/* NoControl step 0: waits until the player is on the ground or underwater, then starts the no-
 * control camera for kinds 0, 1, 2, 3 and 0x11, plays anim 0x6b at step 9 for kind 8, and for
 * every other kind stands still in anim 0x47 at step 3. */
int daPly_c::wait_for_no_control_landing() {
    u8 st;

    if (m_is_airborne == 0 || m_is_underwater != 0) {
        this->m_speed.y = 0;
        st = m_no_ctrl_kind;
        if (st == 0 || st == 1 || st == PLAYER_NOCTRL_WHITE_DOOR_STAR || (u8)(st + 254) <= 1) {
            start_no_control_camera();
        } else if (st == 8) {
            this->set_anim(PLAYER_ANIM_PUTON_CAP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_NOCTRL_STEP_CHANGE_CAP;
        } else {
            this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step = PLAYER_NOCTRL_STEP_STAND_AFTER_LANDING;
        }
    }
    return 0;
}

/* Underwater: the idle vertical speed, kept 80 below the water surface. */
void daPly_c::float_to_water_surface() {
    int min_y;
    if (m_is_underwater == 0)
        return;
    m_speed.y = get_water_idle_vert_speed();
    min_y = g_water_height - FX32_CONST(80);
    if (m_pos.y < min_y)
        return;
    if (m_speed.y >= 0)
        m_pos.y = min_y;
}

int daPly_c::st_no_control_init() {
    extern void (daPly_c::*s_no_control_starts[])();
    m_is_control_disabled = 1;
    m_state_phase = 0;
    disable_interaction();
    release_held_actor();
    m_riding_shell = 0;
    m_held_obj = 0;
    m_grabbed_by_actor = 0;
    m_is_opening_big_door = 0;
    (this->*s_no_control_starts[m_no_ctrl_kind])();
    return 1;
}

/* NoControl kind 0x13 init: step 0x13 with speed zero. can_enter_door and try_exit_white_door_with_star
 * accept that step while m_is_opening_big_door is set, and st_no_control_main returns to the walk
 * state once the flag clears. finish_door_sequence parks at the same step. */
void daPly_c::start_wait_for_big_door() {
    m_state_step = PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
}

/* The no-control kind 18 init (daC_Jugem_c asks for set_no_control_state(0x12)): sets step
 * 0x1a and stands the player still in anim 0x47 so update_head_track_target can follow
 * m_state_target. */
void daPly_c::start_head_track_target() {
    m_state_step = PLAYER_NOCTRL_STEP_HEAD_TRACK;
    m_angle_y_speed = 0;
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
}

/* Starts PLAYER_NOCTRL_WHITE_DOOR_STAR: wait anim, a voice, then
 * PLAYER_NOCTRL_STEP_DOOR_REWARD. */
void daPly_c::start_white_door_reward() {
    m_has_no_cap = 0;
    m_state_step = PLAYER_NOCTRL_STEP_DOOR_REWARD;
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_timer = 2;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
    m_state_arg = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_B0, m_cam_space_pos);
}

/* Starts PLAYER_NOCTRL_CHARACTER_INTRO (daDoor_c): wait anim, camera focus, then
 * PLAYER_NOCTRL_STEP_DOOR_REWARD. */
void daPly_c::start_character_intro() {
    extern dCamera_c *g_camera;
    m_has_no_cap = 0;
    m_state_step = PLAYER_NOCTRL_STEP_DOOR_REWARD;
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_timer = 2;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
    m_state_arg = 0;
    g_camera->set_focus_player_state(m_player_no);
}

/* NoControl kind 0xf init: daObjMarioCap_c::taken asks for it (set_no_control_state(0xf), then
 * set_new_hat_character). Sets m_has_no_cap; airborne goes to step 0x16 with anim 0x54, otherwise step
 * 0x17 with anim 0x98, which clears m_has_no_cap again at frame 0x1c, so the player puts the cap
 * on; plays voice 0x29. */
void daPly_c::start_put_on_cap() {
    this->m_has_no_cap = 1;
    if (this->m_is_airborne) {
        this->m_state_step = PLAYER_NOCTRL_STEP_PUT_CAP_ON_LAND;
        this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    } else {
        this->m_state_step = PLAYER_NOCTRL_STEP_PUT_CAP_ON;
        this->set_anim(PLAYER_ANIM_PUTON_T_CAP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
    Audio::play_char_voice(this->m_character, NCS_SE_VO_GET_CAP, this->m_cam_space_pos);
}

/* NoControl kind 0xe init (try_talk_to_door, daDoor_c's St_UnlockingWithStar): step 0x12, anim
 * 0x92, spawns actor 0xb2 (daStar_c) at the player and stands still; update_unlock_star_door runs
 * from there. */
void daPly_c::start_unlock_star_door() {
    this->m_state_step = PLAYER_NOCTRL_STEP_UNLOCK_STAR_DOOR;
    this->set_anim(PLAYER_ANIM_STAR_OPEN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    dActor_c::spawn(da_ply_actor_star, 65535, this->m_pos, &this->m_angle, this->m_area_id, -1);
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
}

/* NoControl kind 0xd init (the Mega Mushroom grab): step 0x11, anim 0x9a and the two start
 * sparkles PTCL_MEGA_GROW_START_A/B; update_mega_grow does the growing. */
void daPly_c::start_mega_grow() {
    FxVec3 v;

    m_state_step = PLAYER_NOCTRL_STEP_MEGA_GROW;
    this->set_anim(PLAYER_ANIM_SCALE_UP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);

    this->m_horz_speed = 0;
    this->m_speed.y = 0;

    v.x = this->m_pos.x;
    v.y = this->m_pos.y;
    v.z = this->m_pos.z;
    v.y = this->m_pos.y + FX32_CONST(40);
    coop_particle_simple(PTCL_MEGA_GROW_START_A, v.x, v.y, v.z);

    v.y = this->m_pos.y + FX_MUL(this->m_scale.y, FX32_CONST(80));
    coop_particle_simple(PTCL_MEGA_GROW_START_B, v.x, v.y, v.z);
}

/* NoControl kind 0xb init (try_talk_to_key_door, daDoor_c's St_UnlockingWithKey): root motion on,
 * ground update and body collision off, no gravity, step 0x10, anim 0x93. */
void daPly_c::start_unlock_key_door() {
    m_root_motion_mode = 1;
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    this->m_vert_accel = 0;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
    m_state_step = PLAYER_NOCTRL_STEP_UNLOCK_KEY_DOOR;
    this->set_anim(PLAYER_ANIM_KEY_OPEN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
}

/* NoControl kind 0xc init and the tail of start_enter_star_door: step 0xe, anim 0x47, m_state_timer
 * 20, standing still; update_wait_before_walk starts the walk when the timer runs out. */
void daPly_c::start_wait_before_walk() {
    m_state_step = PLAYER_NOCTRL_STEP_WAIT_BEFORE_WALK;
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_timer = 20;
    this->m_horz_speed=0;
    this->m_speed.y = 0;
}

/* NoControl kind 0xa init (try_enter_star_door): ground update and body collision off, no gravity,
 * then start_wait_before_walk. */
void daPly_c::start_enter_star_door() {
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    this->m_vert_accel = 0;
    start_wait_before_walk();
}

/* NoControl kind 9 init (jump_into_boo_cage): step 0xb with body collision off; airborne it plays
 * anim 0x56 and sound 6, otherwise anim 0x4f and play_jump_sound. */
void daPly_c::start_boo_cage_jump() {
    this->m_state_step = PLAYER_NOCTRL_STEP_BOO_CAGE_RISE;
    this->m_is_body_clsn_enabled = 0;
    if (this->m_is_airborne) {
        this->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        Audio::play_bank0(NCS_SE_PT_ROLL, this->m_cam_space_pos);
    } else {
        this->set_anim(PLAYER_ANIM_2JMP1, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        this->play_jump_sound(0);
    }
    this->m_vert_accel = 0;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
}

/* Starts PLAYER_NOCTRL_CHANGE_CAP (daObjMarioCap_c): lands first when airborne. */
void daPly_c::start_change_cap() {
    if(m_is_airborne!=0){
        this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    m_state_step = PLAYER_NOCTRL_STEP_LAND;
    this->m_horz_speed=0;
    this->m_speed.y = 0;
}

/* NoControl kind 7 init (can_enter_door leaves the door side 0 or 1 in m_state_step): starts the
 * door anim s_enter_door_anims[side] and moves to step 7 + side, update_enter_door, with root
 * motion on and ground update and body collision off. */
void daPly_c::start_enter_door() {
    this->set_anim(s_enter_door_anims[m_state_step], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    this->m_state_step += 7;
    m_root_motion_mode = 1;
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    this->m_vert_accel = 0;
    this->m_horz_speed = 0;
    this->m_speed.y = 0;
}

/* Starts PLAYER_NOCTRL_WARP (daChScene_c): no ground update, no body collision; hidden in two
 * sublevels. */
void daPly_c::start_warp() {
    m_state_wait_timer = 3;
    m_state_step = PLAYER_NOCTRL_STEP_STAND;
    m_skip_ground_update = 1;
    m_is_body_clsn_enabled = 0;
    if (this->m_speed.y >= FX32_CONST(20))
        this->m_speed.y = FX32_CONST(20);
    if (g_next_sublevel == SUBLEVEL_KOOPA2_BOSS || g_next_sublevel == SUBLEVEL_WATER_LAND)
        m_opacity = 0;
}

/* Starts PLAYER_NOCTRL_WATCH_EVENT (daDossy_c, daIwante_c): wait anim and a fast head turn
 * toward the event. */
void daPly_c::start_watch_event() {
    m_state_step = PLAYER_NOCTRL_STEP_HEAD_TURN;
    m_angle_y_speed=DEG(90);
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    this->m_horz_speed=0;
    this->m_speed.y = 0;
}

/* NoControl kind 4 init (daWanwan's stump asks for it; player_start_collect calls it too): turns
 * the player to face the camera (get_angle_to_camera), clears step and m_state_arg and stands still,
 * starting anim 0x54 first if airborne or riding a shell. */
void daPly_c::start_no_control_facing_camera() {
    if (m_is_airborne != 0 || is_riding_shell(this)) {
        this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    this->m_angle.y = get_angle_to_camera(m_player_no);
    this->m_prev_angle.y = this->m_angle.y;
    m_state_step = PLAYER_NOCTRL_STEP_LAND;
    m_state_arg = 0;
    this->m_horz_speed = 0;
}

// leftover: member form DIFFs
extern "C" {
/* Starts the collect kinds (stars and keys): ends metal, vanish, mega and fire, then faces the
 * camera. */
void player_start_collect(daPly_c *player) {
    player->end_metal();
    player->end_vanish();
    player->end_mega();
    player->end_fire();
    player->start_no_control_facing_camera();
}
}

void daPly_c::clear_no_control() {
    if (m_is_no_control != 1) return;
    m_is_no_control = 0;
    this->md_cc_ac_pos_c.flags &= ~4;
}

void daPly_c::disable_interaction() {

    m_is_no_control = 1;
    md_cc_ac_pos_c.flags |= 4u;
}

/* Whether the player is in st_no_control of kind `h` (a PlayerNoControlKind) and in one of that
 * kind's waiting steps. */
int daPly_c::is_in_no_control_kind(unsigned char h) {
    if (!is_state(st_no_control))
        return 0;
    if (m_no_ctrl_kind != h)
        return 0;
    switch (h) {
    case 0:
    case 3: {
        unsigned char s = m_state_step;
        if (s == 1)
            return 1;
    } break;
    case PLAYER_NOCTRL_WHITE_DOOR_STAR: {
        unsigned char s = m_state_step;
        if (s == PLAYER_NOCTRL_STEP_DOOR_REWARD)
            return 1;
    }
        /* fallthrough */
    case 1:
    case 2: {
        unsigned char s = m_state_step;
        if (s == 2 || (unsigned char)(s + 236) <= 1)
            return 1;
    } break;
    case 4: {
        unsigned char s = m_state_step;
        if (s == 3)
            return 1;
    } break;
    case 5: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 252) <= 1)
            return 1;
    } break;
    case 6: {
        unsigned char s = m_state_step;
        if (s == 6)
            return 1;
    } break;
    case 7: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 249) <= 1)
            return 1;
    } break;
    case 8: {
        unsigned char s = m_state_step;
        if (s == 9 || (unsigned char)(s + 236) <= 1)
            return 1;
    } break;
    case 9: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 245) <= 2)
            return 1;
    } break;
    case PLAYER_NOCTRL_ENTER_STAR_DOOR:
    case PLAYER_NOCTRL_WAIT_BEFORE_WALK: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 242) <= 1)
            return 1;
    } break;
    case PLAYER_NOCTRL_UNLOCK_KEY_DOOR: {
        unsigned char s = m_state_step;
        if (s == PLAYER_NOCTRL_STEP_UNLOCK_KEY_DOOR)
            return 1;
    } break;
    case PLAYER_NOCTRL_MEGA_GROW: {
        unsigned char s = m_state_step;
        if (s == PLAYER_NOCTRL_STEP_MEGA_GROW)
            return 1;
    } break;
    case PLAYER_NOCTRL_UNLOCK_STAR_DOOR: {
        unsigned char s = m_state_step;
        if (s == PLAYER_NOCTRL_STEP_UNLOCK_STAR_DOOR)
            return 1;
    } break;
    case PLAYER_NOCTRL_PUT_CAP_BACK_ON: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 234) <= 1)
            return 1;
    } break;
    case PLAYER_NOCTRL_CHARACTER_INTRO: {
        unsigned char s = m_state_step;
        if ((unsigned char)(s + 232) <= 1)
            return 1;
    } break;
    }
    return 0;
}

int daPly_c::is_state_no_control() {
    return this->is_state(st_no_control);
}

/* Common end of the door steps: with m_is_opening_big_door set it parks at step 0x13 (see
 * start_wait_for_big_door), otherwise it returns to the walk state. */
void daPly_c::finish_door_sequence() {

    if (m_is_opening_big_door) {
        m_state_step = PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR;
        return;
    }
    this->change_state(st_walk);
}

/* Flags the player as opening a big door. */
void daPly_c::open_big_door() {
    m_is_opening_big_door = 1;
}

/* daWanwan_c (FACE_CAMERA: back to st_walk) and daDossy_c (WATCH_EVENT:
 * PLAYER_NOCTRL_STEP_HEAD_TURN_END). */
int daPly_c::end_watch_event(unsigned char a) {
    if (is_state(st_no_control)) {
        if (a == 4) {
            this->change_state(st_walk);
            return 1;
        }
        if (a == 5)
            m_state_step = 5;
    }
    return 0;
}

int daPly_c::set_no_control_state(unsigned char a_, int b, unsigned char c_) {

    int a = a_;
    u8 c = c_;

    u8 flag;

    if (this->is_state(st_dead_hit) || this->is_state(st_dead_pit)) return 0;

    flag = 0;
    if (a <= 3) {
        if (m_is_no_control != 0) return 0;
        flag = c;
    } else {
        if (m_is_no_control != 0) {
            if (c == 0) return 0;
        }
    }

    m_no_ctrl_kind = a;
    m_attach_offset_y = b;
    this->change_state(st_no_control);
    m_state_phase = flag;
    return 1;
}

int daPly_c::is_falling_out_of_level() {
    if (is_state(st_dead_pit)) {
        if (m_state_step == 1)
            return 1;
    }
    return 0;
}

/* Refuses while airborne and still rising, then takes control, records the
 * cage position in m_state_target and turns the player to face away from it.
 */

int daPly_c::jump_into_boo_cage(FxVec3 &v_) {
    FxVec3 *v = &v_;
    if (m_is_airborne) {
        if (m_speed.y < 0)
            return 0;
    }
    if (!this->set_no_control_state(PLAYER_NOCTRL_BOO_CAGE, -1, 0))
        return 0;
    m_state_target = *v;
    m_angle.y = vec3_horz_angle(v, &m_pos) + DEG(180);
    return 1;
}

int daPly_c::try_talk_to_door(unsigned char a) {
    if (this->is_state(st_walk) || this->is_state(s_state_wait) ||
        this->is_state(st_on_wall)) {
        m_state_arg = a;
        this->set_no_control_state(PLAYER_NOCTRL_UNLOCK_STAR_DOOR, -1, 0);
        return 1;
    }
    return 0;
}

int daPly_c::is_opening_door_with_star() {
    return this->is_in_no_control_kind(PLAYER_NOCTRL_UNLOCK_STAR_DOOR) || this->get_talk_state() > 0;
}

int daPly_c::try_talk_to_key_door() {
    if (this->is_state(st_walk) || this->is_state(s_state_wait) ||
        this->is_state(st_on_wall)) {
        this->set_no_control_state(PLAYER_NOCTRL_UNLOCK_KEY_DOOR, -1, 0);
        return 1;
    }
    return 0;
}

/* Whether the player is in st_no_control unlocking a key door. */
int daPly_c::is_unlocking_key_door() {
    return this->is_in_no_control_kind(11);
}

/* Only from the walking, waiting or crouching states. Takes control, records
 * the door position in m_state_anchor and derives the approach point in
 * m_state_target from it, and turns the player to face the door.
 */

int daPly_c::try_enter_star_door(FxVec3 &pos_, short kind) {
    if (is_state(st_walk) || is_state(daPly_c::s_state_wait) || is_state(st_on_wall)) {
        if (this->set_no_control_state(PLAYER_NOCTRL_ENTER_STAR_DOOR, -1, 0)) {
            m_state_anchor = pos_;
            m_angle_x_speed = kind;
            m_state_arg = 0;
            /* First entry constructs it: guard, three stores, ~FxVec3() registration. */
            static FxVec3 s_star_door_off(0, 0, FX32_CONST(100));
            vec3_rotate_y_and_translate(&m_state_target, &m_state_anchor, m_angle_x_speed, &s_star_door_off);
            m_angle.y = vec3_horz_angle(&pos_, &m_pos) + DEG(180);
            return 1;
        }
    }
    return 0;
}

// daPly_c::can_enter_door(unsigned char door)
// The virtual call on the held actor is dActor_c::on_yoshi_try_eat (slot 18), and
// it must be spelled as a real C++ virtual call: the C function-pointer cast
// perturbs callee-saved homing rank to this=r4/door=r5, while virtual dispatch
// keeps the natural reverse-arg homing (door=r4, this=r5) the ROM has. See
// notes/mwccarm-codegen.md 6bc.
int daPly_c::can_enter_door(unsigned char door) {
    if (is_state(st_no_control)) {
        if (!(m_state_step == PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR && m_is_opening_big_door != 0))
            return 0;
    }
    if (is_state(st_walk) || is_state(daPly_c::s_state_wait) || is_state(st_no_control) ||
        is_state(st_on_wall)) {
        /* Yoshi with something in his mouth cannot take a door. If its
           on_yoshi_try_eat() code is 6 (enemies such as daKrb_c and daSpd_c,
           and the small crate daObjBlockS_c) or 1 (daBttBk_c, or another
           daPly_c), he spits it out first; any other code (4 for a coin, a
           cap, a key or a star; 5; ...) just refuses the door. */
        if (m_obj_in_mouth != 0) {
            if (m_obj_in_mouth->on_yoshi_try_eat() == 6 || m_obj_in_mouth->on_yoshi_try_eat() == 1) {
                this->change_state(st_swallow);
            }
            return 0;
        }
        m_state_step = door;
        if (this->set_no_control_state(PLAYER_NOCTRL_ENTER_DOOR, -1, 1) != 0)
            return 1;
    }
    return 0;
}

void daPly_c::play_mamma_mia_sound() {
    Audio::play_char_voice(m_character, NCS_SE_VO_MAMMAMIA, m_cam_space_pos);
}

int daPly_c::try_exit_white_door_with_star() {
    if (is_state(st_no_control)) {
        if (m_state_step != PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR || m_is_opening_big_door == 0)
            return 0;
    }
    return this->set_no_control_state(PLAYER_NOCTRL_WHITE_DOOR_STAR, -1, 1) != 0;
}

/* daDoor_c: set_no_control_state(PLAYER_NOCTRL_CHARACTER_INTRO) unless the player already waits
 * at the big door. */
int daPly_c::try_start_character_intro() {
    if (this->is_state(st_no_control)) {
        if (this->m_state_step != PLAYER_NOCTRL_STEP_WAIT_FOR_BIG_DOOR || this->m_is_opening_big_door == 0)
            return 0;
    }
    return this->set_no_control_state(PLAYER_NOCTRL_CHARACTER_INTRO, -1, 1) != 0;
}

int daPly_c::st_debug_fly_main() {
    extern PadInputState g_controller_inputs[];
    extern PadSample g_pad_data[];
    u32 idx;
    u16 flags;

    m_horz_speed = 0;
    m_speed.y = 0;
    m_clsn_flags = 0;

    if (g_controller_inputs[g_active_player_slot].mag != 0) {
        m_prev_angle.y = m_desired_angle_y;
        m_horz_speed = scale_by_stick_mag(FX32_CONST(80), 0);
    }

    idx = g_active_player_slot;
    flags = g_controller_inputs[idx].held;
    if (flags & 2) {
        m_pos.y += FX32_CONST(40);
    } else if (flags & 1) {
        m_pos.y -= FX32_CONST(40);
    }

    if (g_pad_data[idx].pressed & PAD_BUTTON_X) {
        this->change_state(st_walk);
    }

    advance_anims();
    return 1;
}

int daPly_c::st_debug_fly_init() {
    disable_interaction();
    m_horz_speed = 0;
    m_speed.y = 0;
    m_vert_accel = 0;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_camera_zoom;
extern daPly_c::MachineState st_null;
}

/* For dMap_c: 1 in st_camera_zoom, 2 in st_null, otherwise 0. */
int daPly_c::get_camera_zoom_state() {
    if (is_state(st_camera_zoom))
        return 1;
    if (is_state(st_null))
        return 2;
    return 0;
}

void daPly_c::update_camera_mode() {
    extern u8 g_controller_inputs_pressed[];
    extern dCamera_c *g_camera;
    u8 old;
    dCamera_c *h;

    if (m_is_no_control != 0)
        return;

    if (!IsVsMode() && !(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE))
        return;

    if (g_controller_inputs[g_active_player_slot].pressed & PLAYER_INPUT_CAMERA_VIEW) {
        old = m_use_far_camera;
        h = g_camera;
        (m_use_far_camera)++;

        if (m_use_far_camera > 2) {
            m_use_far_camera = 0;
        }

        switch (m_use_far_camera) {
        case 1:
            if (h->zoom_out(m_player_no) != 0)
                break;
            m_use_far_camera = 2;
        case 2:
            if (m_is_mega == 0) {
                if (!IsVsMode()) {
                    if (is_state(st_walk) || is_state(st_on_wall) ||
                        is_state(daPly_c::s_state_wait)) {
                        m_state_flags |= 4;
                        break;
                    }
                }
            }
            if (old == 0) {
                coop_system_sound_effect(NCS_SE_SYS_BUZZER); /* sm64ds-coop: sound_play_bank2_2_d, ours only */
                m_use_far_camera = old;
                break;
            }
            m_use_far_camera = 0;
        case 0:
            h->zoom_in(m_player_no);
            if ((u16)(m_state_flags & 4) || is_state(st_camera_zoom)) {
                m_use_far_camera = 2;
            }
            break;
        default:
            m_use_far_camera = 0;
            h->zoom_in(m_player_no);
            break;
        }
    }

    if (is_state(st_walk))
        return;
    if (is_state(daPly_c::s_state_wait))
        return;
    if (is_state(st_on_wall))
        return;
    if (is_state(st_camera_zoom))
        return;
    if (is_state(st_null))
        return;

    if ((u16)(m_state_flags & 4)) {
        m_state_flags &= ~4;
    }
}

void daPly_c::try_enter_camera_zoom_state() {

    unsigned short v = (unsigned short)(m_state_flags & 4);
    if (v == 0)
        return;
    change_state(st_camera_zoom);
}

/* Cleanup hook of the ST_NULL do-nothing player state; returns VS_FAIL (1).
 * The implicit daPly_c* this is unused.
 */
s32 daPly_c::st_null_cleanup() {
    return 1;
}

/* Main hook of the ST_NULL do-nothing player state; returns VS_FAIL (1).
 * (All ST_NULL state functions are "return 1;" per daPly_c.h.)
 */
s32 daPly_c::st_null_main() {
    return 1;
}

/* `mov r0, #1; bx lr` and nothing else.
 *
 * The whole body IS the evidence for the name. daPly_c::MachineState holds three
 * `int (daPly_c::*)()` members, change_state calls m_init last on the state
 * being entered, and a handler returns 1 for success. A state called Null
 * whose Init does nothing but succeed is exactly eight bytes. ov002 reaches
 * this function by a `kind:load` relocation from a word that sits in the eight-byte-stride pointer-to-member run that holds those
 * State objects.
 */
int daPly_c::st_null_init() {
    return 1;
}

int daPly_c::st_camera_zoom_cleanup() {
    m_state_flags &= ~4;
    m_use_far_camera = 0;
    return 1;
}

/* st_camera_zoom_main: looking at the camera on the ending surface with enough stars loads the
 * ending with a white fade. */
int daPly_c::try_enter_ending_from_zoom() {
    short ang;
    short angle;
    if (m_surface_type == SURFACE_TYPE_LIGHT_BEAM && count_stars() >= LIGHT_BEAM_MIN_STARS) {
        ang = m_head_rot[2];
        angle = get_angle_to_camera(m_player_no);
        if (ang <= DEG(39.375) && angle >= -DEG(22.5) && angle <= DEG(22.5)) {
            load_level(SUBLEVEL_HABATAKE, 0, 1, 0, HABATAKE_RETURN_ENTRANCE);
            dScene_c::set_and_stop_color_fader();
            g_scene_color_fader.color = GX_RGB(31, 31, 31);
            sound_play_bank2_2_d(NCS_SE_SYS_DECIDE);
            return 1;
        }
    }
    return 0;
}

/* The zoomed-in camera pose. Runs only while g_next_sublevel is negative. Losing
 * the 0x4 state flag ends it: back to walking, the body model's animation
 * rewinds to frame 0, and the facing angle is latched. Landing, or
 * any of the 0x8f03 input bits, clears that flag.
 */

int daPly_c::st_camera_zoom_main() {
    extern unsigned short g_controller_inputs_pressed;
    if (g_next_sublevel < 0) {
        if ((unsigned short)(m_state_flags & 4) == 0) {
            this->change_state(st_walk);
            dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim.curr_frame = 0;
            m_prev_angle.y = m_angle.y;
            return 1;
        }
        if (m_is_airborne) {
            m_state_flags &= ~4;
        }
        look_at_camera();
        if (g_controller_inputs[g_active_player_slot].pressed & (PLAYER_INPUT_CAMERA_VIEW | PLAYER_INPUT_DASH | PLAYER_INPUT_CROUCH | PLAYER_INPUT_CAM_LEFT
               | PLAYER_INPUT_CAM_RIGHT | PLAYER_INPUT_JUMP | PLAYER_INPUT_ATTACK)) {
            m_state_flags &= ~4;
        }
        coop_zoom_look(this); /* sm64ds-coop: try_enter_ending_from_zoom() */
    }
    advance_anims();
    return 1;
}

void daPly_c::look_at_camera() {
    extern dCamera_c *g_camera;
    s16 head_pitch = DEG(90);
    int ang;
    int clamped_angle;
    if (m_player_no == g_local_player_id) {
        head_pitch -= g_camera->m_angle_x;
    }
    ang = (short)((m_angle.y - get_angle_to_camera(m_player_no)) + DEG(180));
    clamped_angle = ang;
    if (clamped_angle < -10922)
        clamped_angle = -10922;
    if (clamped_angle > 10922)
        clamped_angle = 10922;
    m_head_rot[1] = (short)FX_MUL(clamped_angle, FX32_CONST(0.75));
    m_head_rot[2] = (short)FX_MUL(head_pitch, FX32_CONST(0.75));
    m_head_rot_mode = 2;
}

int daPly_c::st_camera_zoom_init() {
    extern dCamera_c *g_camera;
    m_horz_speed = 0;
    m_speed.y = 0;
    dCamera_c *cam = g_camera;
    int pid = m_player_no;
    cam->zoom_in(pid);
    cam->set_camera_zoom_state(m_player_no);
    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    g_camera_zoom_unused_flag = 0;
    return 1;
}

void daPly_c::clear_climb_collider() {
    m_climb_clsn = 0;
    md_cc_ac_pos_c.flags &= ~4u;
    md_cc_ac_pos_c.flags |= 8u;
    init_body_clsn();
}

/* dCc_c's player-hit callback (start_player_climb) offers the player the collider
 * it touched. Refuse while the climb cooldown runs or the player is riding a
 * shell, already climbing, holding something, taking damage, out of control,
 * underwater or mega, and refuse a collider carrying flag 0x400000. Otherwise
 * store it in m_climb_clsn and enter the climb state, first lifting a player
 * more than 100 units below the collider's base to 100 below it. The name is
 * coined. */

int daPly_c::start_climb(dCc_c *clsn) {
    if (is_state(st_walk) != 0 || m_climb_cooldown != 0 || is_riding_shell(this) ||
        m_climb_clsn != 0 || is_holding_object(this) || m_is_taking_damage != 0 || m_is_no_control != 0 ||
        m_is_underwater != 0 || m_is_mega != 0)
        return 0;

    if (is_in_air() != 0 || is_being_shot_out_of_cannon() != 0 || is_state(st_dive) != 0 ||
        is_state(st_stomach_slide) != 0 || is_flying() != 0) {
        if (is_state(st_fall) != 0) {
            if (was_state(&st_climb) != 0)
                return 0;
        }

        if (clsn->flags & DCC_PLAYER)
            return 0;

        {
            FxVec3 &pos = clsn->get_pos();
            if (m_pos.y - pos.y < -FX32_CONST(100))
                m_pos.y = pos.y - FX32_CONST(100);
        }

        m_climb_clsn = clsn;
        change_state(st_climb);
        return 1;
    }
    return 0;
}

int daPly_c::st_headstand_main() {
    extern PadInputState g_controller_inputs[];
    FxVec3 &r = m_climb_clsn->get_pos();
    m_pos.x = r.x;
    m_pos.z = r.z;
    m_pos.y = r.y + m_climb_clsn->height;

    u8 st = m_state_step;
    switch (st) {
    case 2:
        if (this->finished_anim()) {
            this->set_anim(PLAYER_ANIM_HANDSTAND_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step = 3;
        }
        break;
    case 3: {
        s16 val = g_controller_inputs[g_active_player_slot].ny;
        u16 mag = g_controller_inputs[g_active_player_slot].held;
        if (val > FX32_CONST(0.125)) {
            this->set_anim(PLAYER_ANIM_HANDSTAND_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = 4;
        }
        update_climb_turn(mag);
        m_angle.y += m_angle_y_speed;
        if (g_controller_inputs[g_active_player_slot].pressed & 2) {
            m_prev_angle.y = m_angle.y;
            this->change_state(st_headstand_jump);
            return 1;
        }
        break;
    }
    case 4:
        if (this->finished_anim()) {
            this->change_state(st_climb);
        }
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_headstand_init() {
    extern dCamera_c *g_camera;
    this->set_anim(PLAYER_ANIM_HANDSTAND_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 2;
    m_vert_accel = 0;
    m_horz_speed = 0;
    m_speed.y = 0;
    g_camera->set_headstand_state(m_player_no);
    m_hide_shadow = 1;
    return 1;
}

int daPly_c::play_climb_step_sound() {
    int a = is_anim(PLAYER_ANIM_TREE_CLIMB);
    if (a == 0) return a;
    dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if ((int)((unsigned int)(anim.curr_frame << 4) >> 16) < 8) {
        unsigned char f = m_state_arg;
        if (f != 0) return f;
        if (m_climb_clsn->flags & DCC_TREE) /* a tree */
            Audio::play_bank0(NCS_SE_PT_TREE_UP, m_cam_space_pos);
        else
            Audio::play_bank0(NCS_SE_PT_POLE_UP, m_cam_space_pos);
        m_state_arg = 1;
        return 1;
    }
    m_state_arg = 0;
    return 0;
}

int daPly_c::play_climb_slide_sound() {
    int v = m_angle_y_speed / 16;
    if (v >= 256)
        v = 256;
    int code = NCS_SE_PL_POLEDOWN;
    if (m_climb_clsn->flags & DCC_TREE) /* a tree */
        code = NCS_SE_PL_TREE_DOWN;
    int r = sound_keep_looping_at_with_pitch(m_looping_sound_handle, 0, code, 3, v, &m_cam_space_pos, 0);
    m_looping_sound_handle = r;
    return r;
}

void daPly_c::spawn_climb_slide_particle() {
    dCc_c *r1 = m_climb_clsn;
    if ((r1->flags & DCC_TREE) == 0)
        return;
    if ((r1->height >> 2) > m_attach_offset_y)
        return;
    FxVec3 v(m_pos.x, m_pos.y + FX32_CONST(50), m_pos.z);
    unsigned int id;
    switch (g_current_sublevel) {
    case SUBLEVEL_SNOW_LAND:
    case SUBLEVEL_SNOW_MT:
        id = PTCL_CLIMB_TREE_SNOW;
        break;
    case 6:
        id = PTCL_CLIMB_TREE_BOMBHEI;
        break;
    case SUBLEVEL_DESERT_LAND:
        return;
    default:
        id = PTCL_CLIMB_TREE;
        break;
    }
    m_particle1 = coop_particle_new(m_particle1, id, v.x, v.y, v.z, 0, 0);
}

int daPly_c::st_climb_cleanup() {
    if (m_requested_state != &st_climb && m_requested_state != &st_headstand) {
        clear_climb_collider();
        m_climb_cooldown = 8;
    }
  m_jump_combo_timer = 0;
  return 1;
}

/* st_climb_main.
 *
 * update_climb_turn takes the pad-held halfword as an argument it never
 * reads (the matched st_headstand_main passes it too). Dropping it recolors the whole
 * case-1/tail scratch web down one register (r2 -> r1, 9 words); passing it
 * keeps the g_controller_inputs_held load live in r1 through both call sites, which is
 * the ROM's coloring.
 *
 * The climbed object's position comes from m_climb_clsn->get_pos() (dCc_c's
 * slot 2). daPly_c fields and state changes use the shared class interface
 * where their types are established.
 */

int daPly_c::st_climb_main() {
    extern dCamera_c *g_camera;
    extern PadInputState g_controller_inputs[];
    FxVec3 pos;
    FxVec3 off;

    m_peak_y = m_pos.y;

    {
        FxVec3 &p = m_climb_clsn->get_pos();
        pos.x = p.x;
        pos.y = p.y;
        pos.z = p.z;
    }
    if (create_param == PLAYER_CHAR_WARIO) {
        off.y = 0;
        off.x = 0;
        off.z = -FX32_CONST(16);
        vec3_rotate_y_and_translate(&pos, &m_climb_clsn->get_pos(), m_angle.y, &off);
    }
    m_pos.x = pos.x;
    m_pos.z = pos.z;

    {
        dCamera_c *cam = g_camera;
        if (m_climb_clsn->flags & DCC_TREE) {
            cam->set_climb_state(m_player_no);
        } else {
            s32 v = FX_MUL(m_climb_clsn->height, FX32_CONST(0.7));
            if (v <= m_attach_offset_y) {
                cam->set_climb_state(m_player_no);
            } else {
                cam->set_climb_low_state(m_player_no);
            }
        }
    }

    switch (m_state_step) {
    case PLAYER_CLIMB_STEP_GRAB:
        approach_angle(&this->m_angle_y_speed, 0, 8, DEG(45), DEG(2.8125));
        if (finished_anim()) {
            this->set_anim(PLAYER_ANIM_TREE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step = PLAYER_CLIMB_STEP_HOLD;
        }
        break;

    case PLAYER_CLIMB_STEP_HOLD: {
        s16 v;
        u16 flags_e = g_controller_inputs[g_active_player_slot].pressed;
        u16 flags_c = g_controller_inputs[g_active_player_slot].held;
        if (flags_e & PLAYER_INPUT_CROUCH) {
            s16 ang = (s16)(m_angle.y + DEG(180));
            s32 t = (u16)ang;
            s32 ti = (t >> 4) * 2;
            s16 cosv = FX_SinCosTable_[ti];
            m_pos.x += FX_MUL(cosv, FX32_CONST(100));
            s16 sinv = FX_SinCosTable_[ti + 1];
            m_pos.z += FX_MUL(sinv, FX32_CONST(100));
            this->change_state(st_fall);
            return 1;
        }

        {
            v = g_controller_inputs[g_active_player_slot].ny;
            if (v < -FX32_CONST(0.25)) {
                play_climb_step_sound();
                m_angle_y_speed = 0;
                approach_linear(this->m_angle.y, get_angle_to_camera(m_player_no), DEG(2.8125));
                if (m_climb_clsn->height <= m_attach_offset_y) {
                    if ((m_climb_clsn->flags & DCC_HANDSTAND) && m_speed.y == 0 &&
                        g_controller_inputs[g_active_player_slot].ny < -FX32_CONST(0.75) && m_state_work == 1) {
                        this->change_state(st_headstand);
                    }
                    m_attach_offset_y = m_climb_clsn->height;
                    m_speed.y = 0;
                } else {
                    s32 mag;
                    if (g_controller_inputs[g_active_player_slot].touching == 0) {
                        mag = (g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH) ? FX32_CONST(12) : FX32_CONST(6.3984);
                    } else {
                        mag = FX32_CONST(12);
                    }
                    s16 av = g_controller_inputs[g_active_player_slot].ny;
                    if (av < 0)
                        av = -av;
                    s32 fx = FX_MUL(mag, av);
                    add_clamped(&this->m_speed.y, FX32_CONST(0.5), fx);
                    this->set_anim(PLAYER_ANIM_TREE_CLIMB, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                    s32 fx2 = FX_MUL(fx, FX32_CONST(0.3125));
                    if (fx2 >= FX32_CONST(4))
                        fx2 = FX32_CONST(4);
                    {
                        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id((u8)create_param, 0)];
                        anim.speed = fx2;
                    }
                    m_state_work = 0;
                }
            } else if (v > FX32_CONST(0.125)) {
                play_climb_slide_sound();
                m_state_timer = 30;
                {
                    s32 mag;
                    if (g_controller_inputs[g_active_player_slot].touching == 0) {
                        mag = (g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH) ? FX32_CONST(30) : FX32_CONST(15.996);
                    } else {
                        mag = FX32_CONST(30);
                    }
                    s16 val = g_controller_inputs[g_active_player_slot].ny;
                    s32 fx = FX_MUL(mag, val);
                    add_clamped(&this->m_speed.y, -FX32_CONST(0.5), fx);
                }
                m_angle_y_speed -= 64;
                {
                    s16 av = g_controller_inputs[g_active_player_slot].ny;
                    if (av < 0)
                        av = -av;
                    if (m_angle_y_speed <= av)
                        av = m_angle_y_speed;
                    m_angle_y_speed = av;
                }
                if (!is_anim(PLAYER_ANIM_TREE_POSE)) {
                    this->set_anim(PLAYER_ANIM_TREE_POSE, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                }
                if (m_attach_offset_y < -FX32_CONST(100)) {
                    this->change_state(st_fall);
                    return 1;
                }
            } else {
                m_state_timer = 30;
                m_speed.y = 0;
                update_climb_turn(flags_c);
                if (!is_anim(PLAYER_ANIM_TREE_WAIT)) {
                    this->set_anim(PLAYER_ANIM_TREE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                }
            }
        }
        if (m_is_airborne == 0) {
            this->change_state(st_walk);
            return 1;
        }
        if (g_controller_inputs[g_active_player_slot].pressed & 2) {
            m_prev_angle.y = m_angle.y;
            this->change_state(st_climb_jump);
            return 1;
        }
        break;
    }

    default:
        break;
    }

    {
        s32 y = m_climb_clsn->get_pos().y;
        if ((m_pos.y - y) < -FX32_CONST(100)) {
            m_pos.y = y - FX32_CONST(100);
        }
    }
    if (m_attach_offset_y < -FX32_CONST(100)) {
        m_attach_offset_y = -FX32_CONST(100);
    }
    {
        s32 t2 = m_climb_clsn->height;
        if (t2 <= m_attach_offset_y) {
            m_attach_offset_y = t2;
        }
    }
    if (m_jump_combo_timer != 0 || (m_speed.y != 0 && m_state_step == PLAYER_CLIMB_STEP_HOLD)) {
        spawn_climb_slide_particle();
    }
    {
        s16 *angle_y = &this->m_angle.y;
        *angle_y = (s16)(*angle_y + m_angle_y_speed);
    }
    {
        s32* attach_offset_y = &this->m_attach_offset_y;
        *attach_offset_y += m_speed.y;
    }
    if (push_apart_climbing_players()) {
        return 1;
    }
    {
        m_pos.y = m_attach_offset_y + m_climb_clsn->get_pos().y;
    }
    if (g_controller_inputs[g_active_player_slot].ny == 0) {
        m_state_work = 1;
    }
    advance_anims();
    return 1;
}

int daPly_c::st_climb_init() {
    release_held_actor();

    md_cc_ac_pos_c.flags |= 4;
    md_cc_ac_pos_c.flags &= ~8;

    if (m_horz_speed <= FX32_CONST(10)) {
        m_angle_y_speed = 0;
        this->set_anim(PLAYER_ANIM_TREE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_state_step = PLAYER_CLIMB_STEP_HOLD;
    } else {
        int val = m_horz_speed / 16;
        m_angle_y_speed = (short)val;
        if (m_angle_y_speed >= DEG(67.5))
            m_angle_y_speed = DEG(67.5);
        this->set_anim(PLAYER_ANIM_TREE_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_state_step = PLAYER_CLIMB_STEP_GRAB;
    }

    FxVec3 &res = m_climb_clsn->get_pos();

    m_pos.x = res.x;
    m_pos.z = res.z;
    m_attach_offset_y = m_pos.y - res.y;
    m_vert_accel = 0;
    m_horz_speed = 0;
    m_speed.y = 0;

    Audio::play_char_voice(m_character, NCS_SE_VO_HOLD_TREE, m_cam_space_pos);

    m_state_work = 0;
    m_walk_timer = 3;
    this->md_cc_ac_pos_c.height = FX32_CONST(90);
    m_hide_shadow = 1;

    {
        dCc_c *b = m_climb_clsn;
        if (b->flags & DCC_TREE) {
            if ((b->height >> 2) <= this->m_attach_offset_y) {
                if (was_state(&st_headstand) == 0) {
                    m_jump_combo_timer = 15;
                }
            }
        }
    }
    return 1;
}

#define LA(p) ((int)(p))

/* Two players on one climb collider push each other's m_attach_offset_y apart.
 * sm64ds-coop 1.4 (G7b, mods/extra/coop_world/w_g7b.inc): with a puppet, our own player's half only,
 * twice (its call there gave it too: its pushback is ours turned round), and its own half is its
 * console's. In Thumb: retail's room holds it (G7b's player side, here and below, is out of the arena). */
#if COOP_NOLS
#include "coop_world.h"
#pragma thumb on
int daPly_c::push_apart_climbing_players() {
    daPly_c *o;
    s32 amt;
    int pup;
    if (md_cc_ac_pos_c.other_owner == 0 || (md_cc_ac_pos_c.hit_flags & DCC_PLAYER) == 0)
        return 0;
    o = (daPly_c *)dActor_c::find_with_id(md_cc_ac_pos_c.other_owner);
    if (o == 0 || o == this || !is_player_actor(o))
        return 0;
    if (m_climb_clsn == 0 || o->m_climb_clsn == 0)
        return 0;
    pup = coop_world_on() && coop_world_is_puppet(o);
    if (try_fall_off_climb() != 0 || (!pup && o->try_fall_off_climb() != 0))
        return 1;
    amt = md_cc_ac_pos_c.pushback.y;
    if (m_speed.y == 0 || o->m_speed.y == 0)
        amt <<= 1;
    if (m_speed.y != 0) {
        m_attach_offset_y += amt << (pup ? 2 : 1);
        m_angle_y_speed = 0;
        m_speed.y = 0;
    }
    if (!pup && o->m_speed.y != 0) {
        o->m_attach_offset_y -= amt << 1;
        o->m_angle_y_speed = 0;
        o->m_speed.y = 0;
    }
    return 0;
}
#pragma thumb off
#else
int daPly_c::push_apart_climbing_players() {
    daPly_c *o;
    int amt;
    int ca8;
    int *p;
    int t;

    if (md_cc_ac_pos_c.other_owner == 0)
        return 0;
    if ((md_cc_ac_pos_c.hit_flags & DCC_PLAYER) == 0)
        return 0;
    o = (daPly_c *)dActor_c::find_with_id(md_cc_ac_pos_c.other_owner);
    if (o == 0 || o == this)
        return 0;
    if (!is_player_actor(o))
        return 0;
    if (m_climb_clsn == 0 || o->m_climb_clsn == 0)
        return 0;
    if (try_fall_off_climb() != 0 || o->try_fall_off_climb() != 0)
        return 1;
    ca8 = m_speed.y;
    amt = md_cc_ac_pos_c.pushback.y;
    if (ca8 == 0 || o->m_speed.y == 0)
        amt = amt * 2;
    if (ca8 != 0) {
        p = &m_attach_offset_y;
        *p += amt * 2;
        m_angle_y_speed = 0;
        m_speed.y = 0;
    }
    if (o->m_speed.y != 0) {
        p = (int *)LA(&o->m_attach_offset_y);
        *p -= amt * 2;
        o->m_angle_y_speed = 0;
        t = o->m_speed.z;
        o->m_speed.y = 0;
        o->m_speed.z = t;
    }
    return 0;
}
#endif

#undef LA

/* While m_walk_timer still runs: st_fall. */
int daPly_c::try_fall_off_climb() {
    if (m_walk_timer == 0)
        return 0;
    change_state(st_fall);
    return 1;
}

/* Both stick reads stay byte offsets from &g_controller_inputs[0].nx. The ROM
 * loads .nx twice, once on each side of the m_angle_y_speed store; mwcc reloads
 * only an indirect read. Measured (fdiff): g_controller_inputs[g_active_player_slot].nx
 * at both reads, with or without the (int) store and with or without idx, is
 * CSE'd to one load: 0xe0 against 0xe4. A PadInputState * or s16 * local
 * keeps both loads but adds the slot with mla and reads [p, #0xa]: 25/57 off. */
void daPly_c::update_climb_turn(unsigned short) {
    int idx = g_active_player_slot * CONTROLLER_INPUT_STRIDE;
    /* Through (int): plain player->m_angle_y_speed reschedules the 0x69c add and moves bytes. */
    s16 curval = *(s16 *)((int)&m_angle_y_speed);
    *(s16 *)((int)&m_angle_y_speed) =
        curval + (s16)FX_MUL(*(s16 *)((char *)&g_controller_inputs[0].nx + idx), FX32_CONST(0.03125));
    {
        s16 tv2 = *(s16 *)((char *)&g_controller_inputs[0].nx + idx);
        {
            s16 av = tv2;
            if (av < 0)
                av = (s16)(-av);
            {
                int mag32 = FX_MUL(av, FX32_CONST(0.28125));
                s16 mag = (s16)mag32;
                s16 nmag = (s16)(-mag);
                s16 cur2 = m_angle_y_speed;
                s16 result;
                if (cur2 < nmag)
                    result = nmag;
                else {
                    if (cur2 <= mag)
                        mag = cur2;
                    result = mag;
                }
                m_angle_y_speed = result;
            }
        }
    }
}

extern "C" {
extern daPly_c::MachineState st_shell;
}

int daPly_c::is_on_shell() {
    if (is_state(st_shell))
        return 1;
    m_riding_shell = 0;
    return 0;
}

int daPly_c::start_shell_ride(daShl_c *shell) {
    if (this->m_riding_shell != 0)
        return 0;
    if (this->m_is_metal != 0 || this->m_is_vanish != 0) {
        this->end_vanish();
        this->end_metal();
    }
    if (this->m_is_fire != 0)
        this->end_fire();
    this->m_riding_shell = shell;
    this->change_state(st_shell);
    return 1;
}

void daPly_c::leave_shell_ride() {
    if (m_riding_shell == 0)
        return;
    st_shell_cleanup();
    change_state(st_walk);
}

int daPly_c::st_shell_cleanup() {
    daShl_c *p = m_riding_shell;
    if (p != 0) {
        p->m_carrier = 0;
        m_riding_shell = 0;
        m_pos.y += FX32_CONST(70);
        m_is_airborne = 1;
        m_land_sound_played = 0;
        end_state_music(NCS_BGM_MUTEKI);
    }
    return 1;
}

int daPly_c::st_shell_main() {
    extern PadInputState g_controller_inputs[];
    int flag = 0;
    dBgPi *res;

    if (d_bg_ch_actr_is_on_ceiling(&m_mesh_clsn)) {
        flag = 1;
        res = (dBgPi *)d_bg_ch_actr_get_under_result(&m_mesh_clsn);
        if (res->get_clsn_id() != -1) {
            dActor_c *a = dActor_c::find_with_id(res->get_clsn_id());
            if (a) {
                if (is_actor_id(a, da_ply_actor_hatena_block) || is_actor_id(a, da_ply_actor_item_block)) {
                    ((TerrainContactEvent *)&m_mesh_clsn)->notify_ceiling_hit_from_underneath(this);
                    flag = 0;
                }
            }
        }
    }

    if (m_mesh_clsn.is_on_wall()) {
        int ang = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z);
        if (angle_delta(ang, m_prev_angle.y) > DEG(135)) {
            if (m_mesh_clsn.get_wall_result()->surface.clps.get_floor_class() != 1) {
                flag = 1;
            }
        }
    }

    if (flag) {
        start_wall_bonk((s16)(m_angle.y + DEG(180)));
        return 1;
    }

    if (m_state_step == 0) {
        s16 target;
        int accel;
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            target = m_desired_angle_y;
            accel = FX32_CONST(64);
        } else {
            target = m_angle.y;
            accel = FX32_CONST(24);
        }
        s16 angle_save = m_prev_angle.y;
        approach_angle(&m_prev_angle.y, target, 8, DEG(11.25), DEG(1.40625));
        m_angle.y = m_prev_angle.y;
        update_shell_lean(angle_save);
        {
            int spd = m_horz_speed;
            int step = FX32_CONST(1.0625);
            if (spd > 0) step = FX32_CONST(0.375);
            approach_linear(m_horz_speed, accel, step);
        }
        apply_slope_accel();
        if (m_is_airborne != 0) {
            m_state_step++;
            m_is_airborne = 1;
            m_land_sound_played = 0;
        }
        {
            if (g_controller_inputs[g_active_player_slot].pressed & 2) {
                m_state_step++;
                m_speed.y = (m_horz_speed >> 2) + FX32_CONST(42);
                m_is_airborne = 1;
                m_land_sound_played = 0;
                play_jump_sound(0);
                return 1;
            } else if (g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_CROUCH) {
                if (has_swallowable_mouth_obj()) {
                    this->change_state(st_swallow);
                } else {
                    m_state_step = 0;
                    this->change_state(st_crouch);
                }
                return 1;
            }
        }
    } else {
        if (m_is_airborne == 0) {
            m_state_step = 0;
            m_head_rot[2] = DEG(22.5);
            m_spine_rot[2] = m_head_rot[2];
        } else {
            m_head_rot[2] = 0;
            m_spine_rot[2] = m_head_rot[2];
            update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
            m_vert_accel = -FX32_CONST(4);
            m_terminal_velocity = -FX32_CONST(75);
            if (m_speed.y >= 0) {
                m_vert_accel = -FX32_CONST(8);
                if (g_controller_inputs[g_active_player_slot].held & 2) {
                    m_vert_accel = -FX32_CONST(3.25);
                }
            } else {
                if ((g_controller_inputs[g_active_player_slot].held & 2) && m_has_wings != 0) {
                    m_vert_accel = -FX32_CONST(2);
                    m_terminal_velocity = -FX32_CONST(37.5);
                }
            }
        }
    }

    if (this->finished_anim() && this->is_anim(PLAYER_ANIM_RIDE_START)) {
        this->set_anim(PLAYER_ANIM_RIDE, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    advance_anims();
    return 1;
}

/* st_shell_main: spine and head lean from the turn and the speed; the model rides 70 higher. */
void daPly_c::update_shell_lean(int angle) {
    s16 v, w;
    int delta;
    int third;
    delta = angle - m_prev_angle.y;
    third = m_horz_speed / 12;
    v = (s16)FX_MUL(delta, third);
    if (v < -DEG(33.75))
        v = -DEG(33.75);
    else if (v > DEG(33.75))
        v = DEG(33.75);
    approach_angle(&m_spine_rot[1], v, 8, DEG(2.8125), 32);
    m_head_rot[0] = -m_spine_rot[1];
    m_angle.z = m_spine_rot[1];
    w = (s16)FX_MUL(m_horz_speed, FX32_CONST(0.0415));
    if (w < 0)
        w = 0;
    else if (w > FX32_CONST(1))
        w = FX32_CONST(1);
    approach_angle(&m_spine_rot[2], w, 8, DEG(2.8125), 32);
    m_head_rot_mode = 1;
    m_model_offset_y = FX32_CONST(70);
}

int daPly_c::st_shell_init() {
    release_held_actor();
    this->set_anim(PLAYER_ANIM_RIDE_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    start_state_music(NCS_BGM_MUTEKI);
    return 1;
}

int daPly_c::st_hurt_water_main() {
    if (update_swim_health())
        return 1;
    approach_linear(m_horz_speed, 0, FX32_CONST(0.5));
    int t = get_water_idle_vert_speed();
    approach_linear(m_speed.y, t, FX32_CONST(0.5));
    if (this->finished_anim()) {
        if ((m_state_step & 1) == 0) {
            m_prev_angle.y = m_prev_angle.y + DEG(180);
            m_angle.y = m_prev_angle.y;
        }
        if (this->get_health()) {
            if (m_is_metal == 0)
                this->change_state(st_swim);
            else
                this->change_state(st_metal_water_ground);
            m_is_taking_damage = 0;
            if (m_hurt_damage)
                m_invincible_timer = 36;
        } else {
            die(8);
            return 1;
        }
    }
    int lim = g_water_height - FX32_CONST(80);
    if (m_pos.y >= lim && (m_clsn_flags & 1) == 0) {
        if (m_speed.y >= 0) {
            m_pos.y = lim;
            m_speed.y = 0;
        }
    }
    update_water_camera();
    advance_anims();
    return 1;
}

int daPly_c::st_hurt_water_init() {
    extern dCamera_c *g_camera;
    unsigned a = s_hurt_water_anims[m_state_step & 1];
    this->set_anim(a, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_work = 0;
    m_state_arg = 0;
    m_vert_accel = 0;
    m_terminal_velocity = -FX32_CONST(12);
    m_speed.y = FX32_CONST(16);
    m_is_taking_damage = 1;
    if (m_hurt_damage) {
        int b = m_state_step & HURT_SOURCE_MASK;
        if (b == 0 || b == HURT_SOURCE_EFFECT) {
            blow_off_cap();
            drop_star();
        }
    }
    g_camera->start_roll_shake();
    return 1;
}

/* Metal Mario walking along the bottom underwater. Losing both the metal and
 * mega caps drops back to the swim state. While m_state_work is 0 the player
 * walks and sinks -- gravity and terminal velocity depend on whether the water
 * surface (g_water_height) is more than 0x46000 above (0xd2000 when mega).
 * Landing plays a thud, spawns a splash particle, and either returns to the
 * ground state or starts the landing animation.
 */

int daPly_c::st_metal_water_water_main() {
    extern struct StickWordsView g_controller_inputs_mag[];
    u32 f;
    int v;
    int lim;
    int py;

    if (update_swim_health() != 0)
        return 1;
    f = m_is_metal;
    if (f == 0 && m_is_mega == 0) {
        this->change_state(st_swim);
        return 1;
    }
    if (f != 0)
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_ceiling_hit_from_underneath(this);

    if (m_state_work == 0) {
        v = 0;
        if (g_controller_inputs_mag[g_active_player_slot].magnitude != 0) {
            v = scale_by_stick_mag(FX32_CONST(20), FX32_CONST(1.0));
            approach_angle(&m_prev_angle.y, m_desired_angle_y, 32, DEG(22.5), 16);
        }
        m_angle.y = m_prev_angle.y;
        approach_linear(m_horz_speed, v, FX32_CONST(0.25));
        py = m_pos.y;
        lim = py + FX32_CONST(70);
        if (m_is_mega != 0)
            lim = py + FX32_CONST(210);
        if (g_water_height > lim) {
            m_vert_accel = -FX32_CONST(1.5);
            m_terminal_velocity = -FX32_CONST(20);
        } else {
            m_vert_accel = -FX32_CONST(4);
            m_terminal_velocity = -FX32_CONST(75);
        }
        if (m_is_airborne == 0) {
            Audio::play_bank0(NCS_SE_PT_METAL_LAND_W, m_cam_space_pos);
            FxVec3 pos = m_pos;
            if (m_is_mega != 0) {
                pos.y += FX32_CONST(25);
                coop_particle_simple(PTCL_MEGA_GROUND_PUFF_WATER, pos.x, pos.y, pos.z);
            } else {
                pos.y += FX32_CONST(50);
                coop_particle_simple(PTCL_METAL_LAND_PUFF, pos.x, pos.y, pos.z);
            }
            if (g_controller_inputs_mag[g_active_player_slot].magnitude != 0) {
                this->change_state(st_metal_water_ground);
            } else {
                m_horz_speed = 0;
                if (m_state_step != 0)
                    this->set_anim(PLAYER_ANIM_JMPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                else
                    this->set_anim(PLAYER_ANIM_LAEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_work = 1;
            }
        }
    } else {
        if (finished_anim() != 0) {
            this->change_state(st_metal_water_ground);
            return 1;
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_metal_water_water_init() {
    m_is_in_air_state = 1;
    m_is_underwater = 1;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    if (m_state_step == 0) {
        set_vert_speed_by_char_factor(FX32_CONST(32));
        this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    } else {
        this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    Audio::play_bank0(NCS_SE_PT_METAL_JUMP_W, m_cam_space_pos);
    m_state_work = 0;
    return 1;
}

int daPly_c::st_metal_water_ground_main() {
    extern PadInputState g_controller_inputs[];
    if (update_swim_health())
        return 1;
    int is_mega = m_is_mega;
    if ((g_water_height - FX32_CONST(80)) < (m_pos.y - FX32_CONST(10))) {
        m_is_underwater = 0;
        this->change_state(st_walk);
        return 1;
    }
    if (g_controller_inputs[g_active_player_slot].pressed & 2) {
        m_state_step = 0;
        this->change_state(st_metal_water_water);
        return 1;
    }
    if (m_is_airborne != 0 && (m_pos.y - m_ground_y) >= FX32_CONST(50)) {
        m_state_step = 1;
        this->change_state(st_metal_water_water);
        return 1;
    }
    if(m_is_metal == 0 && is_mega == 0){
        this->change_state(st_swim);
        return 1;
    }
    (this)->update_mega_water_surface_effect();
    int approach = 0;
    if (g_controller_inputs[g_active_player_slot].mag != 0) {
        approach_angle(&m_prev_angle.y, m_desired_angle_y, 8, DEG(22.5), DEG(0.703125));
        approach = scale_by_stick_mag(FX32_CONST(20), FX32_CONST(1.0));
    }
    approach_linear(m_horz_speed, approach, FX32_ONE);
    m_angle.y = m_prev_angle.y;
    if(m_is_mega != 0){
        if(m_horz_speed == 0){
            this->set_anim(PLAYER_ANIM_SU_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }else if(this->is_anim(PLAYER_ANIM_SU_WAIT) != 0){
            this->set_anim(PLAYER_ANIM_SU_WALK_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }else if(this->is_anim(PLAYER_ANIM_SU_WALK_START) != 0){
            if(this->finished_anim() != 0){
                this->set_anim(PLAYER_ANIM_SU_WALK, PLAYER_ANIM_FLAG_LOOP, g_controller_inputs[g_active_player_slot].mag * 2, 0);
            }
        }else if(this->is_anim(PLAYER_ANIM_SU_WALK_START) == 0){
            int v = g_controller_inputs[g_active_player_slot].mag;
            if(v != 0){
                this->set_anim(PLAYER_ANIM_SU_WALK, PLAYER_ANIM_FLAG_LOOP, v * 2, 0);
                spawn_mega_footstep();
            }else{
                this->set_anim(PLAYER_ANIM_SU_WALK_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            }
        }
    }else if(m_horz_speed == 0){
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }else{
        this->set_anim(PLAYER_ANIM_WALK, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        int anim_speed = (int)((((long long)m_horz_speed << 9) + FX32_CONST(0.5)) >> 12);
        if(anim_speed < FX32_CONST(0.25)) anim_speed = FX32_CONST(0.25);
        dExtFrameCtrl_c &anim =
            *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
        anim.speed = anim_speed;
        if (m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)]->will_hit_frame(4) !=
                0 ||
            m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)]->will_hit_frame(
                PLY_FOOTSTEP_FRAME_B) != 0) {
            sound_play_at_with_pitch(0, NCS_SE_PT_METAL_WALK_W, &m_cam_space_pos, m_horz_speed);
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_metal_water_ground_init() {
    dActor_c *p = m_held_obj;
    if (is_holding_object(this)) {
        if (is_actor_id(p, da_ply_actor_monkey_star) || is_actor_id(p, da_ply_actor_monkey_thief)) {
            p->m_flags &= ~ACTOR_FLAG_CARRIED;
            m_held_obj->m_flags &= ~ACTOR_FLAG_HELD;
            m_held_obj = 0;
        }
    }
    Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
    m_vert_accel = -FX32_CONST(1.5);
    m_terminal_velocity = -FX32_CONST(20);
    if (m_horz_speed >= FX32_CONST(20)) m_horz_speed = FX32_CONST(20);
    m_is_underwater = 1;
    return 1;
}

/* While Mega is less than 0x180000 below the water height, spawns the water surface effect
 * at the current speed. Called from st_metal_water_ground_main. */
void daPly_c::update_mega_water_surface_effect() {
    if (this->m_is_mega == 0)
        return;
    if (this->m_pos.y + FX32_CONST(384) <= g_water_height)
        return;
    this->spawn_water_surface_effect(this->m_horz_speed);
}

int daPly_c::st_swim_cleanup() {
    if (m_swim_music_pushed != 0) {
        m_swim_music_pushed = 0;
        end_state_music(NCS_BGM_MUTEKI);
    }
    return 1;
}

/* Splits a speed along the swim pitch m_prev_angle.x: *out1 = v * cos, *out2 = -(v * sin), through
 * FX_SinCosTable_. Called by st_swim_main. */
void daPly_c::split_speed_by_pitch(int v, int *out_horz, int *out_vert) {
    *out_horz = FX_MUL(v, FX_SinCosTable_[((unsigned short)m_prev_angle.x >> 4) * 2 + 1]);
    *out_vert = -FX_MUL(v, FX_SinCosTable_[((unsigned short)m_prev_angle.x >> 4) * 2]);
}

/* Starts holding an object underwater: the swim_carry anim. */
int daPly_c::start_swim_carry() {
    this->set_anim(PLAYER_ANIM_SWIM_CARRY, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    this->m_state_step = PLAYER_SWIM_STEP_GRAB;
    return 7;
}

/* Back to treading water: the paddle_end anim. */
void daPly_c::start_paddle_end() {
    set_anim(PLAYER_ANIM_PADDLE_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_SWIM_STEP_IDLE;
    m_state_timer = 0;
}

/* The swim_attack anim, for 16 frames. */
void daPly_c::start_swim_attack_anim() {
    set_anim(PLAYER_ANIM_SWIM_ATTACK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_SWIM_STEP_ATTACK;
    m_state_timer = 16;
    m_state_work &= 0xa;
}

/* st_swim_main: the punch collider, for 2 frames before the attack anim. */
void daPly_c::start_swim_attack() {
    set_punch_attack_clsn();
    m_attack_clsn.clear();
    m_attack_clsn.refresh_frame();
    m_state_timer = 2;
    m_state_step = PLAYER_SWIM_STEP_ATTACK_START;
}

/* The second paddle stroke. */
void daPly_c::start_paddle_stroke2() {
    set_anim(PLAYER_ANIM_PADDLE2, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_SWIM_STEP_STROKE2;
    m_state_timer = 7;
}

/* The first paddle stroke and its sound. */
void daPly_c::start_paddle_stroke1() {
    set_anim(PLAYER_ANIM_PADDLE1, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_SWIM_STEP_STROKE1;
    m_state_timer = 15;
    m_state_work &= 0xfe;
    Audio::play_bank0(NCS_SE_PT_SWIM_HAND, m_cam_space_pos);
}

/* Pitch against the floor or ceiling, roll from m_angle_x_speed. */
void daPly_c::update_swim_tilt() {
    extern PadInputState g_controller_inputs[];
    unsigned char fl;
    if (m_state_step >= 2) {
        fl = m_clsn_flags;
        if (fl & 1) {
            short before;
            m_angle.x = m_prev_angle.x;
            before = m_angle.x;
            tilt_to_floor(0);
            if (before >= m_angle.x)
                approach_linear2(m_prev_angle.x, m_angle.x, DEG(2.8125));
        } else if (fl & 2) {
            if (g_controller_inputs[g_active_player_slot].ny == 0) {
                if (m_prev_angle.x > 0) {
                    short *q = &m_prev_angle.x;
                    *q += DEG(2.8125);
                    if (m_prev_angle.x > DEG(88.59375))
                        m_prev_angle.x = DEG(88.59375);
                } else {
                    short *q = &m_prev_angle.x;
                    *q -= DEG(2.8125);
                    if (m_prev_angle.x < -DEG(88.59375))
                        m_prev_angle.x = -DEG(88.59375);
                }
            }
        }
    }
    approach_linear2(m_angle_x_speed, m_angle.z, DEG(2.8125));
    m_angle.z = m_angle_x_speed;
}

/* st_swim_main: eases the pitch m_prev_angle.x toward the stick-scaled target (steps of 0x100
 * while positive, 0x200 otherwise), settles it against floors and walls, then derives the body
 * tilt m_angle.x (6/10 diving, 10/8 rising) and the model offsets from it. */
void daPly_c::update_swim_pitch() {
    short lim, v, w, a;
    int step, idx;

    lim = (short)FX_MUL(g_controller_inputs_ny[g_active_player_slot].f0, -FX32_CONST(3.9375));
    lim &= 0xfff0;

    step = m_prev_angle.x > 0 ? DEG(1.40625) : DEG(2.8125);
    if (m_prev_angle.x < lim) {
        m_prev_angle.x += step;
        if (m_prev_angle.x > lim)
            m_prev_angle.x = lim;
    } else if (m_prev_angle.x > lim) {
        m_prev_angle.x -= step;
        if (m_prev_angle.x < lim)
            m_prev_angle.x = lim;
    }

    update_swim_tilt();

    v = m_prev_angle.x;
    if (v < 0)
        m_angle.x = v * 6 / 10;
    else
        m_angle.x = v * 10 / 8;

    m_model_offset_y = 0;
    w = m_angle.x;
    if (w >= 0)
        m_model_offset_y = FX_MUL(w, FX32_CONST(12));

    a = (short)(m_angle.x - DEG(45));
    if (a < -DEG(45)) a = -DEG(45);
    if (a > 0) a = 0;
    idx = (u16)(short)(a * 2) >> 4;
    m_model_offset_z = FX_SinCosTable_[idx * 2 + 1] * -48;
}

void daPly_c::update_swim_turn() {
    extern PadInputState g_controller_inputs[];
    typedef short s16;
    int ip = s_character_swim_turn_speeds[create_param];
    int a = FX_MUL(ip, 800);
    int c = (int)((((long long)ip << 7) + FX32_CONST(0.5)) >> 12);
    s16 step = (s16)((((long long)ip << 5) + FX32_CONST(0.5)) >> 12);
    int b = FX_MUL(ip, 576);
    int e = g_controller_inputs[g_active_player_slot].nx;
    s16 target = (s16)FX_MUL(-b, e);

    if (m_prev_vert_speed == 0) {
        step = (s16)((((long long)ip << 6) + FX32_CONST(0.5)) >> 12);
        target = (s16)FX_MUL(-a, e);
    }

    if (target > 0) {
        if (m_angle_y_speed < 0) {
            s16 *q = &m_angle_y_speed;
            *q = *q + SWIM_TURN_ACCEL;
            if (m_angle_y_speed > c)
                m_angle_y_speed = c;
        } else {
            approach_linear2(m_angle_y_speed, target, step);
        }
    } else if (target < 0) {
        if (m_angle_y_speed > 0) {
            s16 *q = &m_angle_y_speed;
            *q = *q - SWIM_TURN_ACCEL;
            if (m_angle_y_speed < -c)
                m_angle_y_speed = -c;
        } else {
            approach_linear2(m_angle_y_speed, target, step);
        }
    } else {
        approach_linear2(m_angle_y_speed, 0, SWIM_TURN_ACCEL);
    }

    {
        s16 *q = &m_angle.y;
        *q = *q + m_angle_y_speed;
    }
    m_angle.z = -(m_angle_y_speed << 3);
    m_prev_angle.y = m_angle.y;
}

/* Swimming, per frame. The metal cap sends the player to the metal
 * underwater state, zero health drowns him (Die(8)), and leaving the water
 * drops him into Fall. m_state_step is the stroke phase:
 *   0  just dived in: brake to a stop, then idle with a 30-frame grace
 *   1  idle paddle; the anim speeds up with pitch and turning. B starts a
 *      grab, A or the dash button (0x800) a stroke
 *   2  breaststroke toward full swim speed; let go early and it ends in a
 *      glide, hold on and it becomes a flutter kick
 *   3  flutter kick while the button stays down
 *   4  glide out of the stroke, then back to 1
 *   5  two frames, then the grab
 *   6  grab: the attack collider is live on frames 5-7; holding something
 *      when the anim ends goes to 8
 *   7  picked something up (start_swim_carry); 8 when the anim ends
 *   8  swimming with it: faster, music 0x33, at most 240 frames; B throws
 *   9  throw: let go on frame 13
 * The stroke speed then becomes the horizontal and vertical speeds.
 */
int daPly_c::st_swim_main() {
    extern int *surface_info_get_normal(int);
    extern PadInputState g_controller_inputs[];
    /* Raw on purpose: g_debug_settings (untyped arm9 .bss, 8 TUs) has no recovered layout. */
    extern char g_debug_settings[];
    int t4;
    FxVec3 pos;
    int* fr;
    int ang;
    FxVec3 out;
    FxVec3 vec;
    short yaw;
    int speed_step;
    unsigned short a4;
    int strokeStep;
    int target_speed;
    s32 t5;

    if (m_is_metal != 0) {
        this->change_state(st_metal_water_ground);
        return 1;
    }
    if (this->get_health() == 0) {
        die(8);
        return 1;
    }
    if (this->is_water_below_surface() == 0) {
        m_is_underwater = 0;
        this->change_state(st_fall);
        return 1;
    }
    m_peak_y = m_pos.y;
    if (update_swim_health() != 0)
        return 1;

    t4 = (g_controller_inputs[g_active_player_slot].held) & (PLAYER_INPUT_DASH | PLAYER_INPUT_JUMP);
    m_angle_x_speed = m_angle.z;
    update_swim_turn();
    update_swim_pitch();

    if (m_jump_combo_timer != 0) {
        pos = m_pos;
        pos.y += FX32_CONST(50);
        m_particle3 = coop_new_check_water(m_particle3, PTCL_SWIM_TRAIL, pos.x, pos.y, pos.z, 0);
    }

    if (m_prev_vert_speed == 0 && m_mesh_clsn.is_on_ground() != 0) {
        fr = surface_info_get_normal((int)&m_mesh_clsn.get_floor_result()->surface);
        ang = fr[1];
        if (ang < DEG(10.02) && ang > DEG(5.625) && m_pos.y >= m_water_surface_y - FX32_CONST(200)) {
            int at;
            m_pos.y = m_pre_clsn_pos.y - FX32_CONST(8);
            at = CoreLib::atan2(fr[0], fr[2]);
            vec.x = 0;
            vec.y = 0;
            at = at + DEG(180);
            yaw = (short)at;
            vec.z = (*(int *)((char *)g_debug_settings + DEBUG_SETTING_SLOPE_PUSH)) << 12;
            vec3_rotate_y_and_translate(&out, &m_pos, yaw, &vec);
            m_pos.x = out.x;
            m_pos.y = out.y;
            m_pos.z = out.z;
        }
    }

    switch (m_state_step) {
    case PLAYER_SWIM_STEP_ENTER:
        m_prev_angle.x = -DEG(90);
        m_prev_angle.z = 0;
        m_angle.x = 0;
        m_angle.z = 0;
        m_angle_y_speed = 0;
        approach_linear(m_prev_vert_speed, 0, FX32_CONST(5));
        if (this->is_anim(PLAYER_ANIM_SWIM_WAIT) == 0 && this->finished_anim() != 0) {
            this->set_anim(PLAYER_ANIM_SWIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
        if (m_prev_vert_speed == 0) {
            m_state_step = PLAYER_SWIM_STEP_IDLE;
            m_prev_angle.x = 0;
            m_state_timer = 30;
        }
        break;
    case PLAYER_SWIM_STEP_IDLE:
        speed_step = FX32_CONST(0.5);
        if (m_state_timer != 0)
            speed_step = FX32_CONST(0.125);
        approach_linear(m_prev_vert_speed, 0, speed_step);
        if (this->is_anim(PLAYER_ANIM_SWIM_WAIT) == 0) {
            if (this->finished_anim() != 0) {
                this->set_anim(PLAYER_ANIM_SWIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        } else if (m_angle.x >= DEG(22.5)) {
            dExtFrameCtrl_c &anim =
                *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
            if (anim.speed != FX32_CONST(3)) {
                dExtFrameCtrl_c &again =
                    *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
                again.speed = FX32_CONST(3);
            }
        } else if (m_angle_y_speed != 0) {
            dExtFrameCtrl_c &anim =
                *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
            if (anim.speed != FX32_CONST(2)) {
                dExtFrameCtrl_c &again =
                    *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
                again.speed = FX32_CONST(2);
            }
        } else {
            dExtFrameCtrl_c &anim =
                *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
            if (anim.speed != FX32_ONE) {
                dExtFrameCtrl_c &again =
                    *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
                again.speed = FX32_ONE;
            }
        }
        if (try_enter_water_jump_state() != 0)
            return 1;
        if ((g_controller_inputs[g_active_player_slot].pressed) & 1) {
            start_swim_attack();
        } else if (t4 != 0) {
            start_paddle_stroke1();
        }
        break;
    case PLAYER_SWIM_STEP_STROKE1:
        a4 = m_state_timer;
        if (a4 >= 10)
            strokeStep = FX32_CONST(0.5);
        else if (a4 <= 4)
            strokeStep = FX32_CONST(1.5);
        else
            strokeStep = 0;
        approach_linear(m_prev_vert_speed, scale_swim_speed(FX32_CONST(16)), strokeStep);
        if (m_state_timer < 10 && t4 == 0) {
            m_state_work |= 1;
        }
        if (m_state_timer == 0 && this->is_anim(PLAYER_ANIM_PADDLE1) != 0 && this->finished_anim() != 0) {
            if (!(m_state_work & 1)) {
                m_state_step = PLAYER_SWIM_STEP_KICK;
            } else {
                start_paddle_stroke2();
            }
        }
        break;
    case PLAYER_SWIM_STEP_KICK:
        approach_linear(m_prev_vert_speed, scale_swim_speed(FX32_CONST(12)), FX32_CONST(0.125));
        if (try_enter_water_jump_state() != 0)
            return 1;
        if (t4 != 0) {
            this->set_anim(PLAYER_ANIM_SWIM, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            if (m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)]->will_hit_frame(
                    0) != 0) {
                Audio::play_bank0(NCS_SE_PT_SWIM_FOOT, m_cam_space_pos);
            }
        } else {
            start_paddle_stroke2();
        }
        break;
    case PLAYER_SWIM_STEP_STROKE2:
        approach_linear(m_prev_vert_speed, 0, FX32_CONST(0.25));
        if (try_enter_water_jump_state() != 0)
            return 1;
        if (m_state_timer == 0 && t4 != 0) {
            start_paddle_stroke1();
        }
        if (this->finished_anim() != 0 && this->is_anim(PLAYER_ANIM_PADDLE2) != 0) {
            start_paddle_end();
        }
        break;
    case PLAYER_SWIM_STEP_ATTACK_START:
        if (m_state_timer == 0) {
            start_swim_attack_anim();
        }
        break;
    case PLAYER_SWIM_STEP_ATTACK:
        set_first_punch_attack_clsn();
        target_speed = scale_swim_speed(FX32_CONST(16));
        a4 = m_state_timer;
        if (a4 >= 5)
            speed_step = FX32_CONST(1.0);
        else if (a4 == 0) {
            speed_step = FX32_CONST(0.5);
            target_speed = 0;
        } else
            speed_step = 0;
        approach_linear(m_prev_vert_speed, target_speed, speed_step);
        if (this->finished_anim() != 0) {
            if (is_holding_object(this)) {
                m_state_step = PLAYER_SWIM_STEP_CARRY;
                m_state_timer = 240;
                m_held_obj->m_flags |= ACTOR_FLAG_CARRIED;
                this->set_anim(PLAYER_ANIM_PADDLE_CARRY, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            } else {
                start_paddle_end();
            }
        }
        m_attack_clsn.clear();
        {
            dExtFrameCtrl_c &anim =
                *m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)];
            t5 = ((unsigned int)anim.curr_frame << 4) >> 16;
        }
        if (t5 >= 5 && t5 <= 7) {
            m_attack_clsn.refresh_frame();
        }
        break;
    case PLAYER_SWIM_STEP_GRAB:
        if (this->finished_anim() != 0) {
            m_state_step = PLAYER_SWIM_STEP_CARRY;
            m_state_timer = 240;
            this->set_anim(PLAYER_ANIM_PADDLE_CARRY, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_held_obj->m_flags |= ACTOR_FLAG_CARRIED;
            start_state_music(NCS_BGM_MUTEKI);
            m_swim_music_pushed = 1;
        }
        break;
    case PLAYER_SWIM_STEP_CARRY:
        approach_linear(m_prev_vert_speed, scale_swim_speed(FX32_CONST(30)), FX32_CONST(0.25));
        if ((g_controller_inputs[g_active_player_slot].pressed) & 1) {
            this->set_anim(PLAYER_ANIM_SWIM_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_SWIM_STEP_THROW;
            end_state_music(NCS_BGM_MUTEKI);
        }
        if (m_state_timer == 0 || !is_holding_object(this)) {
            release_held_actor();
            start_paddle_end();
            end_state_music(NCS_BGM_MUTEKI);
            m_swim_music_pushed = 0;
        }
        if (m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)]->will_hit_frame(0) !=
            0) {
            Audio::play_bank0(NCS_SE_PT_SWIM_FOOT, m_cam_space_pos);
        }
        break;
    case PLAYER_SWIM_STEP_THROW:
        if (m_models.m_body_models[this->get_body_model_id((unsigned char)create_param, 0)]->will_hit_frame(
                SWIM_THROW_RELEASE_FRAME) != 0) {
            throw_held_obj();
        }
        if (this->finished_anim() != 0) {
            start_paddle_end();
        }
        break;
    }

    split_speed_by_pitch(m_prev_vert_speed, &m_horz_speed, &m_speed.y);
    {
        int *pa8 = (int *)((unsigned int)(&m_speed.y));
        *pa8 = *pa8 + get_water_idle_vert_speed();
    }
    if (update_swim_water_surface() != 0)
        return 1;
    advance_anims();
    return 1;
}

int daPly_c::try_enter_water_jump_state() {
    typedef unsigned char u8;
    typedef unsigned short u16;
    extern struct PressedView g_controller_inputs_pressed[];
    FxVec3 line_a_start, line_a_end, line_b_start, line_b_end, nrm;
    int ok;

    if (!(g_controller_inputs_pressed[g_active_player_slot].f0 & 2)) return 0;
    if (is_head_underwater())
        return 0;

    dBgCh_Lin rl1;
    line_a_start.x = m_pos.x;
    line_a_start.y = m_pos.y;
    line_a_start.z = m_pos.z;
    line_a_end.x = m_pos.x;
    line_a_end.y = m_pos.y;
    line_a_end.z = m_pos.z;
    line_a_start.y += FX32_CONST(80);
    line_a_end.y += FX32_CONST(150);
    rl1.set_obj_and_line(line_a_start, line_a_end, this);
    if (rl1.detect_clsn()) {
        return 0;
    }

    ok = 0;
    if (g_controller_inputs_ny[g_active_player_slot].f0 >= FX32_CONST(0.625)) {
        ok = 1;
    } else {
        int ax, bz, bx, az, by, ay;
        u16 ang = m_angle.y;

        dBgCh_Lin rl2;
        ax = m_pos.x;
        az = m_pos.z;
        ay = m_pos.y + FX32_CONST(50);
        line_b_start.x = ax;
        line_b_start.y = ay;
        line_b_start.z = az;
        bz = m_pos.z + FX_SinCosTable_[(ang >> 4) * 2 + 1] * 100;
        bx = m_pos.x + FX_SinCosTable_[(ang >> 4) * 2] * 100;
        by = m_pos.y + FX32_CONST(50);
        line_b_end.x = bx;
        line_b_end.y = by;
        line_b_end.z = bz;
        rl2.set_obj_and_line(line_b_start, line_b_end, this);
        if (rl2.detect_clsn()) {
            rl2.surface.copy_normal_to(nrm);
            if (nrm.y == 0) {
                if (angle_delta(CoreLib::atan2(nrm.x, nrm.z), m_angle.y) >= DEG(112.5))
                    ok = 1;
            }
        }
    }

    if (ok == 1) {
        m_is_underwater = 0;
        change_state(st_water_jump);
        return 1;
    }
    return 0;
}

int daPly_c::st_swim_init() {
    extern dCamera_c *g_camera;
    release_held_actor();
    Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
    this->set_anim(PLAYER_ANIM_SWIM_IN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_SWIM_STEP_ENTER;
    m_vert_accel = 0;
    m_terminal_velocity = -FX32_CONST(12);
    m_is_underwater = 1;
    g_camera->set_water_surface_state(m_player_no);
    m_prev_vert_speed = m_speed.y;
    m_horz_speed = 0;
    m_speed.y = 0;
    m_angle_y_speed = 0;
    m_state_work = 0;
    m_state_arg = 0;
    m_jump_combo_timer = 0;
    return 1;
}

/* recovered: shared common types */

u32 coop_new_bubble(const FxVec3 &v);
inline u32 ParticleFx::EffectSystem::new_bubble(const FxVec3 &pos) {
    return new_bubble(pos.x, pos.y, pos.z);
}

/* st_swim_main: holds the player at g_water_height - 0x50000 (clamps a rising player to it, and
 * leaves the water for the walk state when standing on the floor above it), plays sound 0x17 and
 * the surface effect while the head is out, and drips bubbles with sound 0xb while body
 * transform 15 is under water. */
int daPly_c::update_swim_water_surface() {
    int y, threshold;
    FxVec3 pos;

    threshold = g_water_height - FX32_CONST(80);
    y = m_pos.y;
    if (y >= threshold) {
        if ((m_clsn_flags & 1) == 0) {
            if (m_speed.y >= 0) {
                m_pos.y = threshold;
                m_speed.y = 0;
            }
        } else {
            if (threshold < y - FX32_CONST(10)) {
                m_is_underwater = 0;
                change_state(st_walk);
                return 1;
            }
        }
    }

    if (is_head_underwater() == 0) {
        if (m_state_arg == 0) {
            m_state_arg |= 1;
            Audio::play_bank0(NCS_SE_PT_FACE_UP, m_cam_space_pos);
            m_particle1 = 0;
        }
        spawn_water_surface_effect(m_prev_vert_speed);
    } else {
        m_state_arg = 0;
    }
    update_water_camera();

    {
        u32 idx = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        dExtAnmModel_c *body_model = m_models.m_body_models[idx];
        Mat4x3 *base;
        u32 idx2;
        dExtAnmModel_c *m2;
        base = &body_model->data.transforms[15];
        idx2 = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        m2 = m_models.m_body_models[idx2];
        MTX_MultVec43(&base->t, &m2->mat4x3, &pos);
    }
    vec3_lsl_in_place(&pos, 3);

    if (pos.y < g_water_height - FX32_CONST(30)) {
        coop_new_bubble(pos);
        if (m_state_wait_timer == 0) {
            Audio::play_bank3(NCS_SE_SCT_BIGBUBBLE, m_cam_space_pos);
            m_state_wait_timer = 10;
        }
    }
    return 0;
}

/* Swim state only: pins m_pos.y to at most g_water_height - 0x50000 unless standing on ground, and
 * pushes the player down 0x4000 a frame when the ceiling line above (0x50000 to 0x96000) leaves
 * less than 0x82000 of headroom. Caller: update_pos_with_surface_forces. */
void daPly_c::clamp_swim_height() {
    FxVec3 v1, v2;

    if (!is_state(st_swim))
        return;

    if (m_pos.y >= g_water_height - FX32_CONST(80)) {
        if (!m_mesh_clsn.is_on_ground())
            m_pos.y = g_water_height - FX32_CONST(80);
    }

    dBgCh_Lin rl;
    v1.x = m_pos.x;
    v1.y = m_pos.y;
    v1.z = m_pos.z;
    v2.x = m_pos.x;
    v2.y = m_pos.y;
    v2.z = m_pos.z;
    v1.y += FX32_CONST(80);
    v2.y += FX32_CONST(150);
    rl.set_obj_and_line(v1, v2, this);
    if (rl.detect_clsn()) {
        ::FxVec3 cp = rl.get_clsn_pos();
        if (m_pos.y >= cp.y - FX32_CONST(130)) {
            m_pos.y -= FX32_CONST(4);
            if (m_pos.y < cp.y - FX32_CONST(130))
                m_pos.y = cp.y - FX32_CONST(130);
        }
    }
}

void daPly_c::spawn_water_surface_effect(int moving) {
    FxVec3 pos(m_pos.x, g_water_height + FX32_CONST(3), m_pos.z);

    if (m_is_mega != 0) {
        if (moving != 0) {
            m_water_move_particle = coop_new_fit_water(
                m_water_move_particle, PTCL_MEGA_WATER_SURFACE_MOVE, pos.x, pos.y, pos.z, 0);
        } else {
            m_water_still_particle = coop_new_fit_water(
                m_water_still_particle, PTCL_MEGA_WATER_SURFACE_STILL, pos.x, pos.y, pos.z, 0);
        }
    } else {
        if (moving != 0) {
            m_water_move_particle = coop_new_fit_water(
                m_water_move_particle, PTCL_WATER_SURFACE_MOVE, pos.x, pos.y, pos.z, 0);
        } else {
            m_water_still_particle = coop_new_fit_water(
                m_water_still_particle, PTCL_WATER_SURFACE_STILL, pos.x, pos.y, pos.z, 0);
        }
    }
}

void daPly_c::spawn_water_splash() {
    FxVec3 v = m_pos;
    int effect_id;

    v.y = g_water_height + FX32_CONST(75);
    effect_id = PTCL_WATER_ENTRY_RAISED;
    if (m_is_mega)
        effect_id = PTCL_MEGA_WATER_ENTRY_RAISED;
    coop_new_fit_water_raised(0, effect_id, v.x, v.y, v.z, 0);

    v.y = g_water_height + FX32_CONST(3);
    effect_id = PTCL_WATER_ENTRY_SURFACE;
    if (m_is_mega)
        effect_id = PTCL_MEGA_WATER_ENTRY_SURFACE;
    coop_new_fit_water(0, effect_id, v.x, v.y, v.z, 0);

    if (m_is_mega)
        m_particle1 = coop_new_check_water_ripple(m_particle1, PTCL_MEGA_SPLASH, m_pos.x,
                                                           g_water_height, m_pos.z, 0);
    else
        coop_new_big_splash(m_pos.x, g_water_height, m_pos.z);

    if (m_is_mega)
        coop_mega_dive_sound(NCS_SE_PT_BIG_DIVE, m_cam_space_pos); /* sm64ds-coop (1.4): ours marked (coop_mega_dive_mine) */
    else
        Audio::play_bank0(NCS_SE_PT_DIVE_WATER, m_cam_space_pos);
}

/* Vertical speed while treading water: 0x1800 (up) when less than 0x1f4000 below the surface
 * level, otherwise a sink rate scaled from s_character_water_sink_speeds[create_param]. Used by st_swim_main,
 * st_hurt_water_main, st_swallow_main and the no-control underwater idle. */
int daPly_c::get_water_idle_vert_speed() {
    int v;
    if (g_water_height - FX32_CONST(80) - m_pos.y < FX32_CONST(500))
        return FX32_CONST(1.5);
    v = s_character_water_sink_speeds[create_param];
    return -(int)((((long long)v << 13) + FX32_CONST(0.5)) >> 12);
}

/* Deeper than 0x8c below the water surface: N64's update_mario_health
 * recovers health only above waterLevel - 140. */
int daPly_c::is_head_underwater() {
    return g_water_height - FX32_CONST(80) >= m_pos.y + FX32_CONST(60);
}

/* Hysteresis for the swim camera, toggling m_state_work bit 2: set_water_surface_state when
 * less than 0x64000 below g_water_height - 0x50000, set_underwater_state past 0x12c000. */
void daPly_c::update_water_camera() {
    extern dCamera_c *g_camera;
    dCamera_c *g = g_camera;

    if (m_state_work & 2) {
        if (g_water_height - FX32_CONST(80) - m_pos.y >= FX32_CONST(100))
            return;
        g->set_water_surface_state(m_player_no);
        m_state_work ^= 2;
    } else {
        if (g_water_height - FX32_CONST(80) - m_pos.y <= FX32_CONST(300))
            return;
        g->set_underwater_state(m_player_no);
        m_state_work |= 2;
    }
}

/* Health while swimming, as N64's update_mario_health does it: near the
 * surface it comes back (0x100 every 15 frames); deeper, or anywhere in
 * sublevels 0x13, 0x14 and 0x30, the air counter runs and every 240 frames
 * costs 0x100. Those three sublevels follow N64's snow-terrain rule: no
 * recovery and a drain three times as fast (80 frames). Running out of
 * health this way drowns the player, Die(7), and returns 1. Metal, Mega,
 * no-control and an ongoing hit are exempt. */
int daPly_c::update_swim_health() {
    int snow_water;
    int drain_period;

    if (m_is_no_control != 0 || m_is_metal != 0 || m_is_mega != 0 || m_is_taking_damage != 0)
        return 0;

    snow_water = 0;
    if (g_current_sublevel == SUBLEVEL_SNOW_LAND || g_current_sublevel == SUBLEVEL_SNOW_KAMA || g_current_sublevel == SUBLEVEL_EX_W_MAP)
        snow_water = 1;

    if (is_head_underwater() == 0 && snow_water == 0) {
        m_air_drain_counter = 0;
        if (m_walk_timer == 0) {
            heal(PLAYER_HEALTH_UNIT);
            m_walk_timer = 15;
        }
        return 0;
    }

    drain_period = 240;
    if (snow_water != 0)
        drain_period = 80;

    if (get_health() <= 2) {
        m_surface_sound_handle = coop_alarm_long(m_surface_sound_handle, 2, NCS_SE_SYS_ALARM_LV, m_cam_space_pos, 0); /* sm64ds-coop: Sound::play_long, ours only */
    }

    {
        u16 *p = &m_air_drain_counter;
        *p = *p + 1;
    }

    if (m_air_drain_counter >= drain_period) {
        m_air_drain_counter = 0;
        if (take_damage(PLAYER_HEALTH_UNIT, 0) != 0) {
            drop_held_obj();
            die(7);
            return 1;
        }
    }
    return 0;
}

/* FX_MUL(speed, s_character_swim_speed_factors[create_param]), the per-character swim speed factor. Every
 * caller is a st_swim_main speed target. */
fx32 daPly_c::scale_swim_speed(fx32 a) {
    fx32 t = s_character_swim_speed_factors[create_param];
    return FX_MUL(a, t);
}

/* st_swim_main: whether there is still water above the player; finds the surface again when it
 * is lost. */
int daPly_c::is_water_below_surface() {
    FxVec3 v;
    int y = m_pos.y;
    int g = g_water_height;
    if (g < y - FX32_CONST(100))
        return 0;
    {
        int d = g - y;
        if (d < 0)
            d = -d;
        if (d >= FX32_CONST(200))
            return 1;
    }
    dBgCh_Gnd rg;
    {
        int z = m_pos.z;
        int yy = g_water_height + FX32_CONST(200);
        int x = m_pos.x;
        v.x = x;
        v.y = yy;
        v.z = z;
    }
    rg.start_detecting_water();
    rg.stop_detecting_ordinary();
    rg.set_obj_and_pos(v, this);
    if (rg.detect_clsn() != 0 && clps_is_water((int *)&rg.surface) != 0) {
        return 1;
    }
    v.y = g_level_max_y;
    rg.start_detecting_water();
    rg.stop_detecting_ordinary();
    rg.set_obj_and_pos(v, this);
    if (rg.detect_clsn() != 0 && clps_is_water((int *)&rg.surface) != 0) {
        m_water_surface_y = rg.clsn_y;
        g_water_height = m_water_surface_y;
        return 1;
    }
    if (g_current_sublevel == SUBLEVEL_METAL_SWITCH) {
        m_water_surface_y = PLY_NO_FLOOR_Y;
        g_water_height = m_water_surface_y;
        return 0;
    }
    return 1;
}

/* While rising: grabs a ceiling grate (st_ceiling_grate) or bonks the actor above
 * (on_hit_from_underneath). */
#if COOP_NOLS
extern "C" void coop_wpd_hit(dActor_c *owner, dActor_c *other, int kind); /* (1.4, WP-D) */
#endif
int daPly_c::check_ceiling_hit() {
    FxVec3 v1, v2;
    int lim;

    dBgCh_Lin line;
    if (!is_in_air() || m_is_underwater != 0 || m_speed.y <= 0 || is_state(st_ceiling_grate) ||
        m_is_mega != 0 || m_is_taking_damage != 0 || m_is_no_control != 0) {
        return 0;
    }

    v1.x = m_pos.x;
    int y1 = m_pos.y;
    v1.y = y1;
    v1.z = m_pos.z;
    v2.x = m_pos.x;
    int y2 = m_pos.y;
    v2.y = y2;
    v2.z = m_pos.z;
    v1.y = y1 + FX32_CONST(100);
    v2.y = y2 + FX32_CONST(150);
    lim = FX32_CONST(140);
    if (is_holding_object(this)) {
        if (create_param == PLAYER_CHAR_WARIO) {
            v2.y += FX32_CONST(50);
            lim = FX32_CONST(180);
        }
    }
    line.stop_ignoring_vanish_surfaces();
    if (m_is_vanish != 0)
        line.start_ignoring_vanish_surfaces();
    line.set_obj_and_line(v1, v2, this);
    if (line.detect_clsn()) {
        ::FxVec3 cp = line.get_clsn_pos();
        if (line.surface.clps.get_surface_type() == 3) {
            if (!is_holding_object(this)) {
                change_state(st_ceiling_grate);
                m_pos.y = cp.y - FX32_CONST(120);
                return 1;
            }
        }
        {
            int d = cp.y - m_pos.y;
            if (d < 0) d = -d;
            if (d < lim) {
                m_speed.y = -FX32_ONE;
                m_clsn_flags |= 8;
                dBgPi hit(line);
                dActor_c *a = dActor_c::find_with_id(hit.get_clsn_id());
                if (a) /* sm64ds-coop: shared like the other hits */
#if COOP_NOLS
                    coop_wpd_hit(a, this, COOP_OBJ_UNDER); /* (1.4, WP-D: mods/extra/coop_world/w_wpd.inc) */
#elif COOP_NATIVE && COOP_OPT_NATIVE_DIRECT
                    a->on_hit_from_underneath(*this);
#else
                    coop_object_event(a, this, COOP_OBJ_UNDER);
#endif
            }
        }
    }
    return 0;
}

int daPly_c::get_ceiling_grate_y() {
    extern dCamera_c *g_camera;
    FxVec3 v1;
    FxVec3 v2;
    dBgCh_Lin line;
    v1.x = m_pos.x;
    int y1 = m_pos.y;
    v1.y = y1;
    v1.z = m_pos.z;
    v2.x = m_pos.x;
    int y2 = m_pos.y;
    v2.y = y2;
    v2.z = m_pos.z;
    v1.y = y1 + FX32_CONST(100);
    v2.y = y2 + FX32_CONST(180);
    line.set_obj_and_line(v1, v2, this);
    if (line.detect_clsn()) {
        if (line.surface.clps.get_surface_type() == 3) {
            ::FxVec3 clsn_pos = line.get_clsn_pos();
            dCamera_c *cam = g_camera;
            int t = line.surface.clps.get_camera_behavior();
            cam->set_rise_slope_flag(m_player_no, t);
            int ret = clsn_pos.y;
            return ret;
        }
    }
    return (int)PLY_NO_FLOOR_Y;
}

/* st_ceiling_grate_main: while the stick is held, accelerates m_horz_speed toward a stick-scaled
 * speed (up to 0x8000) and turns m_angle.y toward the stick direction. */
void daPly_c::update_ceiling_grate_move() {
    extern PadInputState g_controller_inputs[];
    if (g_controller_inputs[g_active_player_slot].mag == 0)
        return;
    approach_linear(m_horz_speed, scale_by_stick_mag(FX32_CONST(8), FX32_CONST(2)), FX32_ONE);
    approach_angle(&m_prev_angle.y, m_desired_angle_y, 16, DEG(22.5), DEG(2.8125));
    m_angle.y = m_prev_angle.y;
}

void daPly_c::stop_moving() {
    m_vert_accel = 0;
    m_speed.y = 0;
    m_horz_speed = 0;
}

int daPly_c::st_ceiling_grate_main() {
    extern PadInputState g_controller_inputs[];
    int ceiling_y;
    int spd;

    ceiling_y = get_ceiling_grate_y();
    if (ceiling_y == PLY_NO_FLOOR_Y) {
        m_pos = m_pre_clsn_pos;
        ceiling_y = m_pos.y + FX32_CONST(144);
    }

    {
        if ((g_controller_inputs[g_active_player_slot].held & 2) == 0) {
            this->change_state(st_walk);
            return 1;
        }
        if (g_controller_inputs[g_active_player_slot].pressed & PLAYER_INPUT_CROUCH) {
            if (has_swallowable_mouth_obj() != 0)
                this->change_state(st_swallow);
            else
                this->change_state(st_ground_pound);
            return 1;
        }
        if (g_controller_inputs[g_active_player_slot].cnt != 0)
            g_controller_inputs[g_active_player_slot].cnt = 5;
    }

    switch (m_state_step) {
    case 0:
        stop_moving();
        if (this->finished_anim() != 0) {
            m_state_step = 1;
            this->set_anim(s_ceiling_grate_anims[m_state_work & 1], PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
        {
            dExtFrameCtrl_c &anim = *m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            if ((u32)(anim.curr_frame << 4) >> 16 < 33)
                break;
        }
    case 1:
        stop_moving();
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            m_state_work ^= 1;
            m_state_step = 2;
            spd = m_horz_speed >> 3;
            if (spd < FX32_CONST(0.5))
                spd = FX32_CONST(0.5);
            this->set_anim(s_ceiling_grate_anims[(m_state_work & 1) + 2], PLAYER_ANIM_FLAG_ONCE, spd, 0);
        }
        break;
    case 2:
        update_ceiling_grate_move();
        spd = m_horz_speed >> 3;
        if (spd < FX32_CONST(0.5))
            spd = FX32_CONST(0.5);
        {
            dExtFrameCtrl_c &anim = *m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim.speed = spd;
        }
        if (this->finished_anim() != 0) {
            Audio::play_bank0(NCS_SE_PT_UNTEI, m_cam_space_pos);
            if (g_controller_inputs[g_active_player_slot].mag != 0) {
                m_state_work ^= 1;
                this->set_anim(s_ceiling_grate_anims[(m_state_work & 1) + 2], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            } else {
                m_state_step = 1;
                this->set_anim(s_ceiling_grate_anims[m_state_work & 1], PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        }
        break;
    }

    m_pos.y = ceiling_y - FX32_CONST(144);
    advance_anims();
    return 1;
}

int daPly_c::st_ceiling_grate_init() {
    stop_moving();
    m_state_step = 0;
    m_state_work = 0;
    this->set_anim(PLAYER_ANIM_MONKEY_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    return 1;
}

int daPly_c::is_hanging_from_ceiling() {
    return this->is_state(st_ceiling_grate);
}

int daPly_c::st_on_wall_main() {
    extern PadInputState g_controller_inputs[];
    u16 f = m_state_flags;
    u16 b0 = f & 1;
    if (b0 != 0) {
        begin_sliding(3);
        return 1;
    }
    u16 b1 = f & 4;
    if (b1 != 0) {
        try_enter_camera_zoom_state();
        return 1;
    }
    if (try_unused_cancel() != 0)
        return 1;
    if (check_ground_cancels(0) != 0) {
        m_prev_angle.y = m_angle.y;
        return 1;
    }
    if ((m_clsn_flags & 2) == 0) {
        this->change_state(st_walk);
        return 1;
    }
    if (m_state_step == 2) {
        if (g_controller_inputs[g_active_player_slot].mag == 0) {
            this->change_state(st_walk);
            return 1;
        }
        int a = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z) + DEG(180);
        int d = angle_delta((s16)a, m_desired_angle_y);
        if (d >= DEG(90)) {
            this->change_state(st_walk);
            return 1;
        }
        if (d >= DEG(30)) {
            m_state_step = 0;
            if ((s16)a == (s16)(m_desired_angle_y + d))
                m_state_step = 1;
            this->st_on_wall_init();
            return 1;
        }
        approach_linear(m_angle.y, (s16)a, DEG(11.25));
        m_prev_angle.y = a;
        m_horz_speed = scale_by_stick_mag(FX32_CONST(10), FX32_CONST(2));
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_wall_pushed(this);
    } else {
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            int ang = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z);
            int d = angle_delta((s16)(ang + DEG(180)), m_desired_angle_y);
            if (d >= DEG(90)) {
                this->change_state(st_walk);
                return 1;
            }
            if (d < DEG(30)) {
                m_state_step = 2;
                this->st_on_wall_init();
                return 1;
            }
            int a2 = ang + DEG(180);
            approach_linear(m_angle.y, (s16)a2, DEG(11.25));
            u32 anim;
            if ((s16)a2 == (s16)(m_desired_angle_y + d)) {
                m_prev_angle.y = ang + DEG(90);
                anim = PLAYER_ANIM_WALL_WALK_R;
            } else {
                m_prev_angle.y = ang - DEG(90);
                anim = PLAYER_ANIM_WALL_WALK_L;
            }
            fx32 spd = FX_MUL(m_horz_speed, FX32_CONST(0.375));
            if (spd < FX32_CONST(0.25))
                spd = FX32_CONST(0.25);
            this->set_anim(anim, PLAYER_ANIM_FLAG_LOOP, spd, 0);
            update_ground_speed(scale_by_stick_mag(FX32_CONST(6), FX32_CONST(1.0)), FX32_CONST(1));
        } else {
            m_horz_speed = 0;
            this->set_anim(PLAYER_ANIM_WALL_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_on_wall_init() {
  int r3=FX32_CONST(1);
  if(create_param==PLAYER_CHAR_WARIO){
    if(m_state_step==2) r3=FX32_CONST(2);
  }
  this->set_anim(s_on_wall_anims[m_state_step], PLAYER_ANIM_FLAG_LOOP, r3, 0);
  m_horz_speed=0;
  return 1;
}

/* st_ledge_hang_main: a vertical line 32 behind the player across his height. */
int daPly_c::has_ledge_wall() {
    dBgCh_Lin line;
    FxVec3 v1;
    FxVec3 v2;
    {
        int ang = m_angle.y;
        int j = 2 * (((unsigned short)(short)(ang + DEG(180))) >> 4);
        int s = FX_SinCosTable_[j] * 32;
        int t = FX_SinCosTable_[j + 1] * 32;
        int ax = m_pos.x + s;
        int az = m_pos.z + t;
        int ay = m_pos.y - FX32_CONST(32);
        v1.x = ax;
        v1.y = ay;
        v1.z = az;
        int bx = m_pos.x + s;
        int bz = m_pos.z + t;
        int by = m_pos.y + FX32_CONST(32);
        v2.x = bx;
        v2.y = by;
        v2.z = bz;
    }
    line.set_obj_and_line(v1, v2, this);
    if (line.detect_clsn()) {
        return 1;
    }
    return 0;
}

/* st_ledge_hang_main: drops off an actor's collider, or falls when the ledge ends. */
int daPly_c::check_ledge_hang_fall() {
    FxVec3 pts[3];
    int idx = (unsigned short)(short)(m_angle.y + DEG(180)) >> 4;
    int sin_value = FX_SinCosTable_[idx * 2];
    int cos_value = FX_SinCosTable_[idx * 2 + 1];

    if (m_state_wait_timer == 0) {
        if ((m_clsn_flags & 2) != 0) {
            if (m_mesh_clsn.is_on_ground() != 0) {
                dBgPi *fr = m_mesh_clsn.get_floor_result();
                if (fr->get_clsn_id() != -1) {
                    if (dActor_c::find_with_id(fr->get_clsn_id()) != 0) {
                        drop_from_ledge();
                        return 1;
                    }
                }
            }
        }
    }

    {
        int az = m_pos.z + (cos_value << 5);
        int ay = m_pos.y - FX32_CONST(10);
        int ax = m_pos.x + (sin_value << 5);
        pts[1].x = ax;
        pts[1].y = ay;
        pts[1].z = az;
    }
    {
        int bx = m_pos.x + sin_value * 96;
        int bz = m_pos.z + cos_value * 96;
        int by = m_pos.y - FX32_CONST(10);
        pts[2].x = bx;
        pts[2].y = by;
        pts[2].z = bz;
    }

    dBgCh_Lin line;
    line.set_obj_and_line(pts[1], pts[2], this);
    if (line.detect_clsn()) {
        m_pos.x += cos_value * 96;
        m_pos.y -= FX32_CONST(128);
        m_pos.z += cos_value * 96;
        change_state(st_fall);
        return 1;
    }
    return 0;
}

/* Whether the line a-b hits a collider owned by an actor (other than one actor id). */
int daPly_c::line_hits_actor_collider(FxVec3 *a, FxVec3 *b) {
    dBgCh_Lin line;
    dBgPi result;
    line.set_obj_and_line(*a, *b, this);
    if (line.detect_clsn()) {
        result.surface = line.surface;
        result.triangle_id = line.triangle_id;
        result.collider_idx = line.collider_idx;
        result.clsn_id = line.clsn_id;
        result.owner = line.owner;
        result.collider = line.collider;
        if (result.get_clsn_id() != -1) {
            void *act = dActor_c::find_with_id(result.get_clsn_id());
            if (act != 0) {
                if (!is_actor_id((dActor_c *)act, da_ply_actor_dokan)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* Ground/edge probe used while carrying or standing on another actor.
 *
 * With m_state_wait_timer at zero and bit 1 of m_clsn_flags set, the player first
 * asks its dBgCh_Actr (m_mesh_clsn) whether it stands on, or presses against, a
 * collider that belongs to another actor: standing on one that faces more
 * than 90 degrees away, or touching one as a wall, ends the probe with 1.
 * Otherwise a dBgCh_Gnd is built 32 units ahead of the player along its
 * facing angle (sin/cos from FX_SinCosTable_, 1.19.12 units shifted up by 5)
 * and 0x14000 above it; ground within 0x50000 below the player's own height
 * ends the probe with 1. The remaining two checks hand line_hits_actor_collider a
 * pair of points 0xa000 below that probe: the point itself, and the point
 * moved 60 units to the player's right (angle + 0x4000), then 60 units to
 * its left. pts[] holds the eight FxVec3 slots of the ROM's frame: pts[1]
 * is the ground probe, pts[2]/pts[3] the base pair, pts[4]/pts[5] and
 * pts[6]/pts[7] the copies handed to each call.
 *
 * Two spellings are load-bearing for the register colouring of the tail
 * (the 6bs/6ct receiver lever): the sideways offsets are kept in `dx`/`dz`,
 * the locals that already cross the first line_hits_actor_collider guard, as the
 * finished products tbl[t] * 60 (the ROM keeps exactly those products live
 * across the call); and the lowered y is computed before pts[1].x/.z are
 * reloaded, with the second lowered y computed after the two products. With
 * both in place 2004/b56 gives pts[1].x ip, pts[1].z r3, the lowered y lr,
 * the two sums r8/r7 and the second lowered y sb, which is the ROM's tail.
 */
int daPly_c::is_ledge_unstable() {

    FxVec3 pts[8];
    dBgPi *fr;
    void *other;
    int idx, dx, dz;
    if (m_state_wait_timer == 0 && (m_clsn_flags & 2) != 0) {
        if (m_mesh_clsn.is_on_ground() != 0) {
            fr = m_mesh_clsn.get_floor_result();
            if (fr->get_clsn_id() != -1) {
                other = dActor_c::find_with_id(fr->get_clsn_id());
                if (other != 0) {
                    if (angle_delta(m_angle.y, ((dActor_c *)other)->m_angle.y) >= DEG(90))
                        return 1;
                }
            }
        }
        if (m_mesh_clsn.is_on_wall() != 0) {
            fr = m_mesh_clsn.get_wall_result();
            if (fr->get_clsn_id() != -1) {
                other = dActor_c::find_with_id(fr->get_clsn_id());
                if (other != 0)
                    return 1;
            }
        }
    }
    dBgCh_Gnd rg;
    {
        int y;
        const short *tbl;
        int ang = m_angle.y;
        tbl = FX_SinCosTable_;
        y = m_pos.y;
        idx = (unsigned short)(short)(ang + DEG(180)) >> 4;
        dz = tbl[(idx << 1) + 1];
        dx = tbl[idx << 1];
        {
            int z = m_pos.z;
            int x = m_pos.x;
            int pz = z + (dz << 5);
            int px = x + (dx << 5);
            int py = y + FX32_CONST(20);
            pts[1].x = px;
            pts[1].y = py;
            pts[1].z = pz;
        }
    }
    rg.set_obj_and_pos(pts[1], this);
    if (rg.detect_clsn() != 0) {
        if (rg.clsn_y >= m_pos.y - FX32_CONST(80)) {
            return 1;
        }
    }
    {
        int y = m_pos.y;
        int yl = y - FX32_CONST(10);
        int px = pts[1].x;
        int pz = pts[1].z;
        pts[2].x = px;
        pts[2].y = yl;
        pts[2].z = pz;
        {
            const short *tbl;
            int y2;
            int ang = m_angle.y;
            y2 = m_pos.y;
            tbl = FX_SinCosTable_;
            idx = (unsigned short)(short)(ang + DEG(90)) >> 4;
            {
                int t = idx << 1;
                int yl2;
                dx = tbl[t] * 60;
                dz = tbl[t + 1] * 60;
                yl2 = y2 - FX32_CONST(10);
                pts[3].x = px + dx;
                pts[3].y = yl2;
                pts[3].z = pz + dz;
            }
        }
    }
    pts[4] = pts[2];
    pts[5] = pts[3];
    if (line_hits_actor_collider(&pts[4], &pts[5]) != 0) {
        return 1;
    }
    pts[3].x = pts[1].x - dx;
    pts[3].z = pts[1].z - dz;
    pts[6] = pts[2];
    pts[7] = pts[3];
    if (line_hits_actor_collider(&pts[6], &pts[7]) != 0) {
        return 1;
    }
    return 0;
}

int daPly_c::find_ledge(int y, int flag) {

    FxVec3 normal;
    FxVec3 pos1;
    FxVec3 line_start;
    dBgCh_Gnd rg;
    int ang;
    int gy;
    int res;

    if (flag != 0)
        ang = (s16)(m_angle.y + DEG(180));
    else
        ang = m_angle.y;
    {
        u8 b7 = m_is_mega;
        int d = LEDGE_REACH;
        int i;
        int s, csn;
        int xoff, zoff;
        int h;
        if (b7 != 0)
            d = LEDGE_REACH_MEGA;
        i = (((u16)ang) >> 4) * 2;
        d <<= 12;
        s = FX_SinCosTable_[i];
        csn = FX_SinCosTable_[i + 1];
        xoff = FX_MUL(d, s);
        zoff = FX_MUL(d, csn);
        h = LEDGE_PROBE_HEIGHT;
        if (b7 != 0)
            h = LEDGE_PROBE_HEIGHT_MEGA;
        {
            int tz = m_pos.z + zoff;
            int ty = m_pos.y + (h << 12);
            int tx = m_pos.x + xoff;
            pos1.x = tx;
            pos1.y = ty;
            pos1.z = tz;
        }
    }
    rg.set_obj_and_pos(pos1, this);
    if (!rg.detect_clsn()) {
        return 0;
    }
    gy = rg.clsn_y;
    if (flag != 0) {
        if (gy > m_pos.y + FX32_CONST(100) || gy < m_pos.y) {
            return 0;
        }
    } else {
        int lo = LEDGE_TOP_MIN_HEIGHT;
        if (m_is_mega != 0)
            lo = LEDGE_TOP_MIN_HEIGHT_MEGA;
        if (gy > m_pos.y + ((lo + LEDGE_TOP_WINDOW) << 12) || gy < m_pos.y + (lo << 12)) {
            return 0;
        }
    }
    rg.surface.copy_normal_to(normal);
    if (normal.y < FX32_CONST(0.9385)) {
        return 0;
    }
    dBgCh_Lin rl;
    pos1.y = gy;
    {
        int tz = m_pos.z;
        int tx = m_pos.x;
        line_start.x = tx;
        line_start.y = y;
        line_start.z = tz;
    }
    rl.set_obj_and_line(line_start, pos1, this);
    if (!rl.detect_clsn()) {
        return 0;
    }
    rl.surface.copy_normal_to(normal);
    if (normal.y >= FX32_CONST(0.1736)) {
        return 0;
    }
    res = CoreLib::atan2(normal.x, normal.z);
    {
        int diff = angle_delta(res, m_angle.y);
        if (flag != 0) {
            if (diff < 0)
                diff = -diff;
            if (diff > DEG(90)) {
                return 0;
            }
        } else {
            if (diff < 0)
                diff = -diff;
            if (diff < DEG(90)) {
                return 0;
            }
        }
    }
    ::FxVec3 clsn_pos = rl.get_clsn_pos();
    line_start.y += FX32_CONST(100);
    pos1.y += FX32_CONST(100);
    rl.set_obj_and_line(line_start, pos1, this);
    if (rl.detect_clsn()) {
        return 0;
    }
    line_start.y = m_pos.y;
    FxVec3 line2;
    line2.x = m_pos.x;
    line2.y = m_pos.y;
    line2.z = m_pos.z;
    line2.y = gy + FX32_CONST(10);
    rl.set_obj_and_line(line_start, line2, this);
    if (rl.detect_clsn()) {
        return 0;
    }
    m_pos.x = clsn_pos.x - normal.x;
    m_pos.z = clsn_pos.z - normal.z;
    m_pos.y = gy;
    m_angle.y = (u16)(res + DEG(180));
    return 1;
}

int daPly_c::try_grab_ledge() {
    if (get_health() == 0 || m_is_no_control != 0 || m_is_underwater != 0 || is_riding_shell(this) ||
        m_climb_clsn != 0 || is_holding_object(this) || m_is_taking_damage != 0 || m_is_balloon != 0 ||
        is_in_air() == 0 || is_hanging_from_ledge() != 0)
        return 0;

    if (is_state(st_ground_pound)) {
        if (m_state_step != 0)
            return 0;
    }
    if (m_is_airborne == 0 || m_speed.y > 0)
        return 0;
    if (find_ledge(m_pos.y, 0) == 0)
        return 0;
    m_state_step = 1;
    change_state(st_ledge_hang);
    return 1;
}

int daPly_c::try_grab_ledge_behind() {

    int thresh;

    if (!is_state(st_fall))
        return 0;

    if (get_health() == 0 || m_hold_heavy_timer != 0 || m_is_underwater != 0 || is_riding_shell(this) ||
        m_climb_clsn != 0 || is_holding_object(this) || m_is_taking_damage != 0 || m_is_balloon != 0 ||
        is_state(st_ceiling_grate) != 0 || m_is_airborne == 0)
        return 0;

    if (m_horz_speed > scale_by_char_factor(FX32_CONST(20)))
        return 0;

    thresh = 160;
    if (m_is_mega != 0)
        thresh = 450;

    if (m_ground_y > m_pos.y - thresh * FX32_ONE)
        return 0;

    if (find_ledge(m_pos.y, 1) == 0)
        return 0;

    m_state_step = 0;
    change_state(st_ledge_hang);
    return 1;
}

int daPly_c::st_ledge_grab_main() {
    if (this->finished_anim())
        this->change_state(st_walk);
    if (this->is_anim(PLAYER_ANIM_HANG_JUMP_UP)) {
        int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        dExtAnmModel_c *anim = m_models.m_body_models[id];
        if (anim->will_hit_frame(ANIM_HANG_JUMP_UP_LAND_SOUND_FRAME))
            Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_LAND_NOCODE, m_cam_space_pos);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_ledge_grab_init() {

    if (m_state_step) {
        this->set_anim(PLAYER_ANIM_HANG_JUMP_UP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        Audio::play_char_voice(m_character, NCS_SE_VO_CLIMB_S, m_cam_space_pos);
    } else {
        this->set_anim(PLAYER_ANIM_HANG_UP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        Audio::play_char_voice(m_character, NCS_SE_VO_CLIMB, m_cam_space_pos);
    }
    return 1;
}

int daPly_c::st_ledge_hang_cleanup() {

    init_body_clsn();
    return 1;
}

void daPly_c::drop_from_ledge() {
    int base = (short)(m_angle.y + DEG(180));
    if (m_is_mega != 0) {
        int idx = (unsigned short)base >> 4;
        int *pos_x = (&m_pos.x);
        int *pos_y = (&m_pos.y);
        int *pos_z = (&m_pos.z);
        *pos_x = FX_SinCosTable_[idx * 2] * 272 + *pos_x;
        *pos_y = *pos_y - FX32_CONST(300);
        *pos_z = FX_SinCosTable_[idx * 2 + 1] * 272 + *pos_z;
    } else {
        int idx = (unsigned short)base >> 4;
        int *pos_x = (&m_pos.x);
        int *pos_y = (&m_pos.y);
        int *pos_z = (&m_pos.z);
        *pos_x = *pos_x + (FX_SinCosTable_[idx * 2] << 6);
        *pos_y = *pos_y - FX32_CONST(100);
        *pos_z = *pos_z + (FX_SinCosTable_[idx * 2 + 1] << 6);
    }
    m_horz_speed = -FX32_CONST(8);
    change_state(st_fall);
}

int daPly_c::st_ledge_hang_main() {

    extern PadInputState g_controller_inputs[];

    int v = m_ground_y;
    if (v != (int)PLY_NO_FLOOR_Y) {
        int d = v - m_pos.y;
        if (d < 0) d = -d;
        if (d < FX32_CONST(40)) {
            m_pos.y = v;
            m_is_airborne = 0;
            if (m_floor_normal.y < FX32_CONST(0.866)) {
                drop_from_ledge();
                return 1;
            }
        }
    }

    if (m_is_airborne != 0) {
        drop_from_ledge();
        return 1;
    }

    if (m_state_step == 0) {
        if (this->finished_anim()) {
            this->set_anim(PLAYER_ANIM_HANG_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step++;
        }
    } else {
        if ((!has_ledge_wall() && (g_controller_inputs[g_active_player_slot].pressed & 2)) ||
            is_ledge_unstable()) {
            m_state_step = 1;
            this->change_state(st_ledge_grab);
        } else {
            if (check_ledge_hang_fall())
                return 1;
            if (g_controller_inputs[g_active_player_slot].pressed & PLAYER_INPUT_CROUCH) {
                drop_from_ledge();
                return 1;
            }
            {
                if (m_state_timer == 0 && g_controller_inputs[g_active_player_slot].mag != 0) {
                    if (angle_delta(m_desired_angle_y, m_angle.y) >= DEG(90)) {
                        drop_from_ledge();
                    } else if (!has_ledge_wall()) {
                        m_state_step = 0;
                        this->change_state(st_ledge_grab);
                    }
                }
            }
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_ledge_hang_init() {
    /* The POD VecFx32, not FxVec3, measured: `VecFx32 z3 = {0, 0, 0}` on a POD
       lowers to `add r1, sp, #4` plus three stores through that pointer and
       two reloads, which is what the ROM does. FxVec3 has a constructor, so every
       non-POD spelling constant-folds the zeros into the later stores and the
       function loses 12 bytes. Tested as FxVec3(0,0,0), default plus three
       stores, copy-assignment, member-wise construction, FxVec3(), and stores
       through a plain and a volatile pointer -- none reproduce it. */

    m_state_wait_timer = 0;
    if (m_state_step == 0) {
        this->set_anim(PLAYER_ANIM_HANG_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    } else {
        this->set_anim(PLAYER_ANIM_HANG_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    m_state_wait_timer = 2;
    m_prev_angle.y = m_angle.y;
    m_speed.y = 0;
    m_horz_speed = 0;
    m_is_airborne = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_HOLD_GRD, m_cam_space_pos);
    {
        VecFx32 z3 = {0, 0, 0};
        FxVec3 off;
        z3.y = -FX32_CONST(100);
        off.x = z3.x;
        off.y = z3.y;
        off.z = z3.z;
        md_cc_ac_pos_c.set_pos_relative_to_actor(off);
    }
    m_state_phase = 0;
    return 1;
}

int daPly_c::is_hanging_from_ledge() {
    if (is_state(st_ledge_hang) || is_state(st_ledge_grab))
        return 1;
    return 0;
}

int daPly_c::st_wall_slide_main() {
    extern unsigned char g_controller_inputs_pressed[];

    m_peak_y = m_pos.y;
    if ((m_is_airborne) == 0) {
        play_landing_sound_once();
        this->change_state(st_walk);
    } else {
        if ((m_is_mega) != 0) {
            coop_mega_dust_at(m_pos.x, m_pos.y, m_pos.z);
        } else {
            coop_dust_at(m_pos.x, m_pos.y, m_pos.z);
        }
        m_looping_sound_handle = sound_keep_looping_at_scaled(m_looping_sound_handle, 0, m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE,
                                            &m_cam_space_pos, m_horz_speed, 0);
        if ((g_controller_inputs[g_active_player_slot].pressed) & 2) {
            if (m_state_timer) {
                m_angle.y = m_angle_y_speed;
            }
            this->change_state(st_wall_jump);
        } else {
            if (((m_clsn_flags) & 2) == 0) {
                this->change_state(st_fall);
            }
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_wall_slide_init() {

    this->set_anim(PLAYER_ANIM_WSLD, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_horz_speed = 0;
    if (m_speed.y >= 0)
        m_speed.y = 0;
    m_state_timer = 7;
    return 1;
}

int daPly_c::st_crawl_main() {
    extern PadInputState g_controller_inputs[];

    int a = 0;
    int b = 0;

    switch (m_state_step) {
    case 3:
        if (this->finished_anim()) {
            m_state_step = 4;
            this->set_anim(PLAYER_ANIM_CRAWL, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
        break;
    case 4: {
        s16 stick_mag = g_controller_inputs[g_active_player_slot].mag;
        if (stick_mag >= FX32_CONST(0.125) &&
            ((g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_CROUCH) != 0 || has_low_ceiling() != 0)) {
            int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
            dExtAnmModel_c *anim = m_models.m_body_models[id];
            if (anim->will_hit_frame(PLY_CRAWL_STEP_FRAME_A) ||
                m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(PLY_CRAWL_STEP_FRAME_B)) {
                Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_CRAWL_NOCODE, m_cam_space_pos);
            }
            int shifted = m_horz_speed >> 2;
            dExtFrameCtrl_c &anim3 = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim3.speed = shifted;
            if (check_ground_cancels(1))
                return 1;
            int r4v = scale_by_char_factor(FX32_CONST(8));
            int r2v = scale_by_char_factor(FX32_ONE);
            a = scale_by_stick_mag(r4v, r2v);
            b = FX32_CONST(1);
            approach_angle(&m_prev_angle.y, m_desired_angle_y, 16, DEG(45), DEG(1.40625));
            m_angle.y = m_prev_angle.y;
            tilt_to_floor(0);
        } else {
            m_horz_speed = 0;
            m_state_step = 5;
            this->set_anim(PLAYER_ANIM_CRAWL_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }
        break;
    }
    case 5:
        if (this->finished_anim()) {
            m_state_step = 1;
            this->change_state(st_crouch);
        }
        break;
    }

    update_ground_speed(a, b);
    advance_anims();
    return 1;
}

int daPly_c::st_crawl_init() {

    m_state_step = 3;
    this->set_anim(PLAYER_ANIM_CRAWL_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    return 1;
}

int daPly_c::has_low_ceiling() {
    dBgCh_Lin ray;
    FxVec3 from;
    FxVec3 to;
    int y;
    from.x = m_pos.x;
    from.y = m_pos.y;
    from.z = m_pos.z;
    to.x = m_pos.x;
    y = m_pos.y;
    to.y = y;
    to.z = m_pos.z;
    to.y = y + FX32_CONST(150);
    ray.set_obj_and_line(from, to, this);
    if (ray.detect_clsn()) {
        return 1;
    }
    return 0;
}

int daPly_c::check_crouch_jump() {
    extern unsigned char g_controller_inputs_pressed[];

    if (g_controller_inputs[g_active_player_slot].pressed & 2) {
        int speed = m_horz_speed;
        if (speed == 0) {
            change_state(st_back_flip);
        } else if (m_state_timer != 0 && speed > FX32_CONST(10)) {
            change_state(st_long_jump);
            return 1;
        } else {
            change_state(st_jump);
        }
        return 1;
    }
    return 0;
}

int daPly_c::try_crouch_attack() {
    extern u8 g_controller_inputs_pressed[];

    if ((g_controller_inputs[g_active_player_slot].pressed & 1) != 0) {
        if (m_is_mega != 0) {
            m_punch_kick_step = 2;
            change_state(st_punch_kick);
        } else {
            if (m_horz_speed >= scale_by_char_factor(FX32_CONST(10))) {
                change_state(st_slide_kick);
            } else {
                change_state(st_sweep_kick);
            }
        }
        return 1;
    }
    return 0;
}

int daPly_c::st_crouch_main() {
    extern PadInputState g_controller_inputs[];
    play_slide_sound_and_dust();

    if (m_is_airborne != 0) {
        int d = m_pos.y - m_ground_y;
        if (d >= FX32_CONST(50)) {
            this->change_state(st_fall);
            return 1;
        }
    }

    switch (m_state_step) {
    case 0:
        if (this->is_anim(PLAYER_ANIM_SQUAT_START) && this->finished_anim()) {
            this->set_anim(PLAYER_ANIM_SQUAT_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_state_step = 1;
        }
        if (try_crouch_attack())
            return 1;
        check_crouch_jump();
        break;
    case 1:
        if ((g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_CROUCH) != 0 || m_horz_speed != 0 ||
            has_low_ceiling() != 0) {
            if (m_horz_speed != 0) {
                update_sliding(FX32_CONST(4));
                deflect_slide_off_wall();
            } else {
                if (m_is_mega == 0) {
                    if (g_controller_inputs[g_active_player_slot].mag >= FX32_CONST(0.125)) {
                        this->change_state(st_crawl);
                        return 1;
                    }
                }
            }
            u16 bit = m_state_flags & 1;
            if (bit != 0) {
                begin_sliding(1);
                return 1;
            }
        } else {
            this->set_anim(PLAYER_ANIM_SQUAT_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = 2;
        }
        if (try_crouch_attack())
            return 1;
        if (check_crouch_jump() != 0)
            return 1;
        break;
    case 2:
        if (this->is_anim(PLAYER_ANIM_SQUAT_END) && this->finished_anim()) {
            this->change_state(st_walk);
            m_crouch_timer = 10;
        } else {
            check_crouch_jump();
        }
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_crouch_init() {
    extern unsigned char g_controller_inputs_held[];

    if (m_dash_boost_timer) {
        Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
    }
    m_state_timer = 30;
    if (g_controller_inputs[g_active_player_slot].held & 2) {
        if (check_crouch_jump())
            return 1;
    }
    if (m_state_step == 0) {
        this->set_anim(PLAYER_ANIM_SQUAT_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_prev_angle.y = m_angle.y;
    } else if (m_state_step == 1) {
        this->set_anim(PLAYER_ANIM_SQUAT_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    return 1;
}

int daPly_c::st_hold_heavy_main() {
    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    extern u8 g_controller_inputs_touching[];
    extern u16 g_controller_inputs_held[];

    int target_speed = 0;

    if (m_held_obj == 0) {
        this->change_state(st_walk);
        return 1;
    }

    if (m_state_step == 0) {
        u32 anim = s_hold_heavy_anims[m_state_work];
        if (this->is_anim(anim)) {
            if (this->finished_anim()) {
                m_state_step = 1;
            } else {
                u32 arg = (u8)create_param;
                int model_idx = this->get_body_model_id(arg, 0);
                if (m_models.m_body_models[model_idx]->will_hit_frame(6)) {
                    dActor_c *heavy = m_held_obj;
                    if (heavy != 0) {
                        heavy->m_flags |= ACTOR_FLAG_CARRIED;
                    }
                }
            }
        }
        approach_linear(m_horz_speed, 0, FX32_ONE);
    } else {

        {
            u16 flags = g_controller_inputs[g_active_player_slot].pressed;
            if (flags & 1) {
                this->change_state(st_throw);
                return 1;
            }

            if (m_is_airborne != 0) {
                drop_held_obj();
                this->change_state(st_fall);
                m_hold_heavy_timer = 10;
                return 1;
            }

            {
                s16 t = g_controller_inputs[g_active_player_slot].mag;
                if (t != 0) {
                    approach_angle(&m_prev_angle.y, m_desired_angle_y, 8, DEG(22.5), DEG(5.625));
                    target_speed = s_character_hold_heavy_speeds[create_param];
                }
            }
        }

        {
            if (g_controller_inputs[g_active_player_slot].touching == 0) {
                if (!(g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH)) {
                    target_speed >>= 1;
                }
            } else {
                target_speed = scale_by_stick_mag(target_speed, 0);
            }
            update_ground_speed(target_speed, FX32_CONST(1));
        }

        if (m_horz_speed == 0) {
            m_angle.y = m_prev_angle.y;
        } else if (create_param == PLAYER_CHAR_LUIGI) {
            approach_angle(&m_angle.y, m_prev_angle.y, 16, DEG(22.5), DEG(1.40625));
        } else {
            approach_angle(&m_angle.y, m_prev_angle.y, 8, DEG(45), DEG(5.625));
        }

        if (m_horz_speed == 0) {
            if (this->finished_anim() ||
                !m_models.m_body_models[this->get_body_model_id((u8)create_param, 0)]->get_flags()) {
                this->set_anim(s_hold_heavy_anims[m_state_work + 2], PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        } else {
            update_carry_walk_anim(s_hold_heavy_anims[m_state_work + 4]);
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_hold_heavy_init() {

  m_state_work=0;
  this->set_anim(s_hold_heavy_anims[m_state_work], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
  Audio::play_char_voice(m_character, NCS_SE_VO_GRASP, m_cam_space_pos);
  return 1;
}

int daPly_c::st_hold_light_cleanup() {
    if (m_held_obj) {
        m_held_obj->m_flags |= ACTOR_FLAG_CARRIED;
    }
    return 1;
}

/* Carrying a light object, per frame. Losing it goes to Walk and a steep
 * floor starts a slide.
 *   0  picking it up: slow to a stop; frame 6 of the pick-up anim sets
 *      the object's 0x4000 flag, and step 1 starts when the anim ends.
 *   1  walking with it. Sinking 0x19 into quicksand drops it; speed comes
 *      from the per-character table, slowed to 0.625 without the dash
 *      button. B throws, A jumps, Z puts it down; leaving the ground falls.
 */
int daPly_c::st_hold_light_main() {
    extern s16 g_controller_inputs_mag[];
    extern u8 g_controller_inputs_touching[];
    extern u16 g_controller_inputs_held[];
    extern u16 g_controller_inputs_pressed[];

    if (m_held_obj == 0) {
        this->change_state(st_walk);
        return 1;
    }
    if (should_begin_sliding()) {
        begin_sliding(3);
        return 1;
    }

    if (m_state_step == 0) {
        approach_linear(m_horz_speed, 0, FX32_CONST(0.5));
        if (this->is_anim(PLAYER_ANIM_CARRY_START) || this->is_anim(PLAYER_ANIM_N_CARRY_START)) {
            if (this->finished_anim()) {
                if (try_enter_crazed_crate_state(m_held_obj)) {
                    return 1;
                }
                m_prev_angle.y = m_angle.y;
                m_horz_speed = 0;
                m_state_step = 1;
            } else {
                u32 arg = (u8)create_param;
                int model_idx = this->get_body_model_id(arg, 0);
                if (m_models.m_body_models[model_idx]->will_hit_frame(6)) {
                    dActor_c *light = m_held_obj;
                    if (light != 0) {
                        u32 *p = &light->m_flags;
                        *p |= ACTOR_FLAG_CARRIED;
                    }
                }
            }
        }
    } else {

        if (try_unused_cancel()) {
            return 1;
        }

        if (m_sink_depth > FX32_CONST(25)) {
            release_held_actor();
            this->change_state(st_walk);
            return 1;
        }

        int target_speed = 0;
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            s16 t = m_desired_angle_y;
            if (m_state_arg != 0) {
                m_prev_angle.y = t;
                m_state_arg = 0;
            }
            approach_angle(&m_prev_angle.y, t, 4, DEG(45), DEG(11.25));
            target_speed = s_character_hold_light_speeds[create_param];
        }

        if (g_controller_inputs[g_active_player_slot].touching == 0) {
            if (!(g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH)) {
                target_speed = FX_MUL(target_speed, FX32_CONST(0.625));
            }
        } else {
            target_speed = scale_by_stick_mag(target_speed, 0);
        }

        m_state_arg = 0;
        if (m_horz_speed == 0) {
            m_state_arg = 1;
            m_angle.y = m_prev_angle.y;
        } else {
            approach_angle(&m_angle.y, m_prev_angle.y, 8, DEG(45), DEG(11.25));
        }

        update_ground_speed(target_speed, FX32_CONST(1));

        {
            u16 flags = g_controller_inputs[g_active_player_slot].pressed;
            if (flags & 1) {
                this->change_state(st_throw);
                return 1;
            }
            if (flags & 2) {
                m_jump_combo_timer = 0;
                this->change_state(st_jump);
                return 1;
            }
            if (flags & PLAYER_INPUT_CROUCH) {
                if (release_held_actor()) {
                    this->change_state(st_walk);
                }
                return 1;
            }
        }

        if (m_is_airborne != 0) {
            this->change_state(st_fall);
            return 1;
        }
        if (try_start_swing_player()) {
            return 1;
        }

        if (m_horz_speed == 0) {
            if (this->finished_anim() ||
                !m_models.m_body_models[this->get_body_model_id((u8)create_param, 0)]->get_flags()) {
                dActor_c *light = m_held_obj;
                u32 animId = PLAYER_ANIM_CARRY_WAIT;
                if (light != 0) {
                    if (is_flag_set(light, ACTOR_FLAG_CARRY_HIGH)) {
                        animId = PLAYER_ANIM_N_CARRY_WAIT;
                        if (create_param == PLAYER_CHAR_WARIO) {
                            if (is_actor_id(light, da_ply_actor_bombhei)) {
                                animId = PLAYER_ANIM_CARRY_WAIT;
                            }
                        }
                    }
                }
                this->set_anim(animId, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        } else {
            update_carry_walk_anim(72);
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_hold_light_init() {

    if (m_horz_speed >= scale_by_char_factor(FX32_CONST(28))) {
        m_horz_speed = scale_by_char_factor(FX32_CONST(28));
    }
    if (m_state_step == 0) {
        dActor_c *held = m_held_obj;
        unsigned int anim = PLAYER_ANIM_CARRY_START;
        if (held != 0) {
            if (is_flag_set(held, ACTOR_FLAG_CARRY_HIGH)) {
                anim = PLAYER_ANIM_N_CARRY_START;
                if (create_param == PLAYER_CHAR_WARIO) {
                    if (is_actor_id(held, da_ply_actor_bombhei))
                        anim = PLAYER_ANIM_CARRY_START;
                }
            }
        }
        this->set_anim(anim, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        Audio::play_char_voice(m_character, NCS_SE_VO_GRASP, m_cam_space_pos);
    }
    m_state_work = 0;
    m_angle_y_speed = 0;
    m_state_arg = 0;
    return 1;
}

void daPly_c::update_carry_walk_anim(u32 param) {
    typedef struct { u8 pad[CONTROLLER_INPUT_STRIDE]; } InputSlotView;
    extern InputSlotView g_controller_inputs_touching[];
    extern InputSlotView g_controller_inputs_held[];
    extern InputSlotView g_controller_inputs_mag[];

    int idx;
    int flag;
    int id;
    u32 w;
    int state;
    int target;

    idx = g_active_player_slot;
    flag = 0;
    if (g_controller_inputs[idx].touching == 0) {
        if ((g_controller_inputs[idx].held & PLAYER_INPUT_DASH) == 0)
            flag = 1;
    } else {
        if (g_controller_inputs[idx].mag < FX32_CONST(0.7))
            flag = 1;
    }

    if (create_param == PLAYER_CHAR_WARIO && flag == 0) {
        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        w = anim.curr_frame;
        /* The whole frame of the 20.12 counter; the u16 parameter's narrowing
           folds with the shift into the ROM's lsl #4 / lsr #16. */
        set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_CONST(2.5), w >> 12);
    } else {
        int v = m_horz_speed;
        int shift = v >> 3;
        if (shift < FX32_CONST(0.25))
            shift = FX32_CONST(0.25);
        set_anim(param, PLAYER_ANIM_FLAG_LOOP, shift, 0);
    }

    id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (!m_models.m_body_models[id]->will_hit_frame(4)) {
        id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (!m_models.m_body_models[id]->will_hit_frame(PLY_FOOTSTEP_FRAME_B))
            return;
    }

    if (m_is_in_shallow_water != 0) {
        u32 new_id = coop_new_check_water_ripple(m_particle1, PTCL_SHALLOW_WATER_LAND, m_pos.x,
                                                          g_water_height, m_pos.z, 0);
        m_particle1 = new_id;
        return;
    }

    sound_play_at_with_pitch(0, m_ground_sound_type + NCS_SE_PT_WALK_NOCODE, &m_cam_space_pos, m_horz_speed);

    state = m_ground_sound_type;
    target = -1;
    if (state != 6) {
        if (state != 8) {
            if (state == 9)
                target = PTCL_MEGA_FOOTSTEP_FLOWER;
        } else
            target = PTCL_MEGA_FOOTSTEP_SAND;
    } else
        target = PTCL_MEGA_FOOTSTEP_SNOW;
    if (target == -1)
        return;

    coop_particle_simple(target, m_pos.x, m_pos.y, m_pos.z);
}

int daPly_c::st_wait_quicksand_main() {

    int v = m_sink_depth;
    if (v < FX32_CONST(30)) {
        this->change_state(s_state_wait);
        return 1;
    }
    if (v >= FX32_CONST(70)) {
        this->set_anim(PLAYER_ANIM_FALL_SAND, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    if (m_sink_depth >= FX32_CONST(180)) {
        if (die(3))
            return 1;
    }
    check_wait_cancels(0);
    advance_anims();
    return 1;
}

int daPly_c::st_wait_quicksand_init() {

    this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_work = 0;
    return 1;
}

/* True for Yoshi in sleep stage 2 with m_state_phase 0. Render draws the sleep
 * bubble on it and update_player_matrices positions the bubble model. */
int daPly_c::has_sleep_bubble() {

    if (create_param == PLAYER_CHAR_YOSHI && m_sleep_stage == 2 && m_state_phase == 0)
        return 1;
    return 0;
}

void daPly_c::fall_asleep() {

    change_state(daPly_c::s_state_wait);
    set_anim(PLAYER_ANIM_LIE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_step = 4;
    m_sleep_bubble_scale.x = 0;
    m_sleep_bubble_scale.y = 0;
    m_sleep_bubble_scale.z = 0;
    m_sleep_stage = 2;
    m_state_arg = 0;
}

int daPly_c::check_wait_cancels(int arg) {
    extern char g_controller_inputs_mag[];

    if (g_controller_inputs[g_active_player_slot].mag > arg) {
        change_state(st_walk);
        return 1;
    }
    if ((unsigned short)(m_state_flags & 4)) {
        try_enter_camera_zoom_state();
        return 1;
    }
    return check_ground_cancels(0);
}

int daPly_c::st_wait_cleanup() {
    extern dCamera_c *g_camera;

    dCamera_c *camera = g_camera;
    if (m_player_no == 0)
        camera->m_flags &= ~ACTOR_FLAG_DROPPED; /* sm64ds-coop: only the local player's sleep zoom */
    m_sleep_stage = 0;
    if (!IsVsMode() &&
        ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 || is_castle_fall_cutscene_running())) {
        if (m_anim_script_id == ANIM_SCRIPT_ED_FLY)
            m_root_motion_mode = 0;
        m_anim_script_id = 0;
        m_anim_script_step = 0;
    }
    return 1;
}

int daPly_c::st_wait_main() {

    extern dCamera_c *g_camera;
    extern unsigned char g_controller_inputs_held[];
    extern unsigned char g_controller_inputs_pressed[];
    if ((unsigned short)(m_state_flags & 1)) {
        begin_sliding(3);
        return 1;
    }
    if (try_unused_cancel()) {
        return 1;
    }
    if (try_enter_teleport_state()) {
        return 1;
    }
    if (m_sink_depth >= FX32_CONST(30)) {
        this->change_state(st_wait_quicksand);
        return 1;
    }

    {
        unsigned char st = m_state_step;
        dCamera_c *camera = g_camera;
        switch (st) {
        default:
            break;

        case PLAYER_WAIT_STEP_TIRED: {
            if (!(g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH) &&
                m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(0)) {
                Audio::play_char_voice(m_character, NCS_SE_VO_TIRED, m_cam_space_pos);
            }
        }
        case PLAYER_WAIT_STEP_STAND: {
            if (!IsVsMode() && (!(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) ||
                                is_castle_fall_cutscene_running()))
                (this)->update_anim_script();
            else if (update_wait_anim() != 0)
                break;
            {
                short lvl0 = g_controller_inputs[g_active_player_slot].mag;
                if (lvl0 != 0) {
                    int thr0 = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL;
                    if (lvl0 < thr0) {
                        m_prev_angle.y = m_desired_angle_y;
                        m_angle.y = m_prev_angle.y;
                    }
                }
                {
                    int stick_threshold = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL;
                    check_wait_cancels(stick_threshold);
                }
            }
            break;
        }

        case PLAYER_WAIT_STEP_IN_GAS: {
            if (m_is_metal != 0 || m_is_vanish != 0) {
                m_state_step = PLAYER_WAIT_STEP_STAND;
                this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                m_state_timer = 900;
            }
            {
                short lvl10 = g_controller_inputs[g_active_player_slot].mag;
                if (lvl10 != 0) {
                    int thr10 = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL;
                    if (lvl10 < thr10) {
                        m_prev_angle.y = m_desired_angle_y;
                        m_angle.y = m_prev_angle.y;
                    }
                }
                {
                    int stick_threshold = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL;
                    check_wait_cancels(stick_threshold);
                }
            }
            break;
        }

        case PLAYER_WAIT_STEP_FALL_ASLEEP: {
            if (this->finished_anim()) {
                this->set_anim(PLAYER_ANIM_SLEEP_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_ASLEEP;
            }
            {
                unsigned int x1 = create_param;
                switch (x1) {
                default:
                    break;
                case PLAYER_CHAR_MARIO: {
                    int id_a = this->get_body_model_id(x1 & PLAYER_PARAM_CHAR_MASK, 0);
                    dExtAnmModel_c *anim_a = m_models.m_body_models[id_a];
                    if (anim_a->will_hit_frame(ANIM_MARIO_YAWN_VOICE_FRAME)) {
                        Audio::play_char_voice(m_character, NCS_SE_VO_AKUBI, m_cam_space_pos);
                    } else if (m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                                   ->will_hit_frame(ANIM_MARIO_TAPWAIST_FRAME_A) ||
                               m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                                   ->will_hit_frame(ANIM_MARIO_TAPWAIST_FRAME_B)) {
                        Audio::play_bank0(NCS_SE_PT_MARIO_TAPWAIST, m_cam_space_pos);
                    }
                    break;
                }
                case PLAYER_CHAR_LUIGI: {
                    int id_d = this->get_body_model_id(x1 & PLAYER_PARAM_CHAR_MASK, 0);
                    dExtAnmModel_c *anim_d = m_models.m_body_models[id_d];
                    if (anim_d->will_hit_frame(ANIM_LUIGI_YAWN_VOICE_FRAME)) {
                        Audio::play_char_voice(m_character, NCS_SE_VO_AKUBI, m_cam_space_pos);
                    } else {
                        int id_e = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
                        dExtAnmModel_c *anim_e = m_models.m_body_models[id_e];
                        if (anim_e->will_hit_frame(ANIM_LUIGI_HANDRUB_FRAME)) {
                            Audio::play_bank0(NCS_SE_PT_HANDRUB, m_cam_space_pos);
                        }
                    }
                    break;
                }
                case PLAYER_CHAR_WARIO: {
                    int id_f = this->get_body_model_id(x1 & PLAYER_PARAM_CHAR_MASK, 0);
                    dExtAnmModel_c *anim_f = m_models.m_body_models[id_f];
                    if (anim_f->will_hit_frame(ANIM_WARIO_NECK_FRAME)) {
                        Audio::play_bank0(NCS_SE_PT_WARIO_NECK, m_cam_space_pos);
                    } else if (m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                                   ->will_hit_frame(ANIM_WARIO_SHOULDER_FRAME_A) ||
                               m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                                   ->will_hit_frame(ANIM_WARIO_SHOULDER_FRAME_B)) {
                        Audio::play_bank0(NCS_SE_PT_WARIO_SHOULDER, m_cam_space_pos);
                    }
                    break;
                }
                case PLAYER_CHAR_YOSHI: {
                    int id_i = this->get_body_model_id(x1 & PLAYER_PARAM_CHAR_MASK, 0);
                    dExtAnmModel_c *anim_i = m_models.m_body_models[id_i];
                    if (anim_i->will_hit_frame(ANIM_YOSHI_BOUND_FRAME)) {
                        Audio::play_bank0(NCS_SE_PT_BOUND_NOCODE, m_cam_space_pos);
                    }
                    break;
                }
                }
            }
            if (check_wait_cancels(0)) {
                if (m_player_no == 0)
                    camera->m_flags &= ~ACTOR_FLAG_DROPPED;
                Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
            }
            break;
        }

        case PLAYER_WAIT_STEP_ASLEEP: {
            if (m_mute_sleep_voice == 0 &&
                m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(1)) {
                Audio::play_char_voice(m_character, NCS_SE_VO_SLEEP0, m_cam_space_pos);
            }
            if (!IsVsMode() && ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 ||
                                is_castle_fall_cutscene_running()))
                break;
            if (m_state_timer == 0) {
                Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
                this->set_anim(PLAYER_ANIM_SLEEP_TO_LIE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_LIE_DOWN;
                m_sleep_stage = 1;
            }
            if (g_controller_inputs[g_active_player_slot].pressed & 2) {
                this->change_state(st_jump);
                if (m_player_no == 0)
                    camera->m_flags &= ~ACTOR_FLAG_DROPPED; /* sm64ds-coop: the sleep zoom is the local player's */
                Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
                return 1;
            }
            if (check_wake_up_input() == 1 || (unsigned short)(m_state_flags & 4) != 0) {
                this->set_anim(PLAYER_ANIM_SLEEP_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_END;
            }
            break;
        }

        case PLAYER_WAIT_STEP_LIE_DOWN: {
            if (this->finished_anim()) {
                this->set_anim(PLAYER_ANIM_LIE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_LYING;
                m_sleep_bubble_scale.x = 0;
                m_sleep_bubble_scale.y = 0;
                m_sleep_bubble_scale.z = 0;
                m_sleep_stage = 2;
                m_state_arg = 1;
            }
            if ((unsigned short)(m_state_flags & 4) != 0) {
                try_enter_camera_zoom_state();
                return 1;
            }
            break;
        }

        case PLAYER_WAIT_STEP_SHIVER_START: {
            if (this->finished_anim()) {
                m_state_step = PLAYER_WAIT_STEP_SHIVER;
                this->set_anim(PLAYER_ANIM_COLD_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
            check_wait_cancels(0);
            break;
        }

        case PLAYER_WAIT_STEP_LYING: {
            if (m_state_phase == 0) {
                update_sleep_bubble();
                if (m_mute_sleep_voice == 0 &&
                    m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(
                        SLEEP_VOICE_FRAME)) {
                    Audio::play_char_voice(m_character, NCS_SE_VO_SLEEP1, m_cam_space_pos);
                }
            }
            {
                if (!IsVsMode() && ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 ||
                                    is_castle_fall_cutscene_running()))
                    break;
                if (check_wake_up_input() == 1 || m_sleep_bubble_scale.x >= FX32_CONST(3) ||
                    m_is_in_shallow_water != 0 || (unsigned short)(m_state_flags & 4)) {
                    (this)->play_yoshi_wake_up_effect();
                    m_sleep_stage = 0;
                    this->set_anim(PLAYER_ANIM_LIE_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                    m_state_step = PLAYER_WAIT_STEP_END;
                }
            }
            break;
        }

        case PLAYER_WAIT_STEP_SHIVER: {
            if (check_wake_up_input() == 1) {
                this->set_anim(PLAYER_ANIM_COLD_WAIT_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_END;
            }
            break;
        }

        case PLAYER_WAIT_STEP_TIRED_START: {
            if (this->finished_anim()) {
                this->set_anim(PLAYER_ANIM_DAMAGE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_TIRED;
            }
            if ((unsigned short)(m_state_flags & PLAYER_SF_HELD_BY_MESSAGE) == 0) {
                check_wait_cancels(0);
            }
            break;
        }

        case PLAYER_WAIT_STEP_END: {
            if (this->finished_anim()) {
                this->change_state(st_walk);
            }
            break;
        }
        }
    }

    advance_anims();
    return 1;
}

/* Asleep in s_state_wait: returns 1 when the stick or a button wakes the player, 2 when he is
 * airborne (st_fall). */
int daPly_c::check_wake_up_input() {
    struct InputHalfView {
        short value;
        char pad[22];
    };
    extern struct InputHalfView g_controller_inputs_mag[];
    extern struct InputHalfView g_controller_inputs_pressed[];
    extern dCamera_c *g_camera;

    unsigned char idx = g_active_player_slot;
    dCamera_c *p = g_camera;
    int cond = (g_controller_inputs_mag[idx].value >= FX32_CONST(0.125));
    if (cond | (((unsigned short)g_controller_inputs_pressed[idx].value) & (PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_Y))) {
        if (m_player_no == 0)
            p->m_flags &= ~ACTOR_FLAG_DROPPED;
        Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
        return 1;
    }
    if (m_is_airborne == 0)
        return 0;
    if (m_player_no == 0)
        p->m_flags &= ~ACTOR_FLAG_DROPPED; /* sm64ds-coop: the sleep zoom is the local player's */
    change_state(st_fall);
    return 2;
}

void daPly_c::play_yoshi_wake_up_effect() {

    FxVec3 v;
    FxVec3 off;
    if (this->m_is_in_shallow_water != 0)
        return;
    if (this->create_param != PLAYER_CHAR_YOSHI)
        return;
    Audio::play_bank0(NCS_SE_PT_YOSSY_BUBBLE, this->m_cam_space_pos);
    Audio::play_char_voice(this->m_character, NCS_SE_VO_SLEEP_STOP, this->m_cam_space_pos);
    off.x = 0;
    off.y = FX32_CONST(30);
    off.z = FX32_CONST(100);
    vec3_rotate_y_and_translate(&v, &this->m_pos, this->m_angle.y, &off);
    coop_particle_simple(PTCL_PIRANHA_WAKE_A, v.x, v.y, v.z);
    coop_particle_simple(PTCL_PIRANHA_WAKE_B, v.x, v.y, v.z);
}

void daPly_c::update_sleep_bubble() {

    int v;
    int bubble_scale;
    u32 id;

    id = create_param;
    if (id != 3) return;

    bubble_scale = m_sleep_bubble_scale.x;
    {
        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(id & PLAYER_PARAM_CHAR_MASK, 0)];
        v = (u32)(anim.curr_frame << 4) >> 16;
    }

    if (v >= 6 && v <= SLEEP_BUBBLE_SHRINK_LAST_FRAME) {
        bubble_scale -= SLEEP_BUBBLE_STEP;
    } else if (v >= SLEEP_BUBBLE_GROW_FIRST_FRAME && v <= SLEEP_BUBBLE_GROW_LAST_FRAME) {
        if (bubble_scale < SLEEP_BUBBLE_FAST_FROM) bubble_scale += SLEEP_BUBBLE_STEP;
        else bubble_scale += SLEEP_BUBBLE_FAST_STEP;
    } else if (v == SLEEP_BUBBLE_POP_FRAME) {
        if (m_state_arg != 0)
            bubble_scale += SLEEP_BUBBLE_POP_STEP;
    }

    if (bubble_scale < DEG(5.625)) bubble_scale = DEG(5.625);
    if (bubble_scale > DEG(90)) bubble_scale = DEG(90);
    m_sleep_bubble_scale.x = bubble_scale;
    m_sleep_bubble_scale.y = bubble_scale;
    m_sleep_bubble_scale.z = bubble_scale;
}

/* s_state_wait: the Y-button dash charge, or the idle anims (cold, then asleep after 1800 frames). */
int daPly_c::update_wait_anim() {
    typedef struct { u16 flags; char pad[22]; } HeldInputView;
    extern HeldInputView g_controller_inputs_held[];
    extern dCamera_c *g_camera;

    int anim_speed;
    int id;

    m_dash_boost_timer = 0;
    if (m_is_mega != 0) {
        return 0;
    }

    if ((unsigned short)(m_state_flags & PLAYER_SF_HELD_BY_MESSAGE)) {
        return 1;
    }

    if (g_controller_inputs_held[g_active_player_slot].flags & PLAYER_INPUT_DASH) {
        if (m_state_work < 30) {
            m_state_work += 1;
            anim_speed = m_state_work * DASH_ANIM_SPEED_STEP + FX32_CONST(1);
        } else {
            m_dash_boost_timer = 30;
            anim_speed = FX32_CONST(3);
            if (m_is_in_shallow_water == 0) {
                coop_dust_at(m_pos.x, m_pos.y, m_pos.z);
            }
        }

        set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, anim_speed, 0);

        id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id]->will_hit_frame(4) ||
            (id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0), m_models.m_body_models[id]->will_hit_frame(PLY_FOOTSTEP_FRAME_B))) {
            play_landing_effects();
        }
        return 0;
    }

    m_state_work = 0;
    {
        int flag = 0;
        if (g_game_mode == 1)
            flag = 1;
        if (flag != 0) {
            set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            return 0;
        }
    }

    if (m_sink_depth > FX32_CONST(50)) {
        set_anim(PLAYER_ANIM_SDROP_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        return 0;
    }

    if (m_state_step == PLAYER_WAIT_STEP_STAND) {
        set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        if (m_state_timer == 0) {
            char v = g_current_sublevel;
            if (v == SUBLEVEL_SNOW_LAND || v == SUBLEVEL_SNOW_MT || (unsigned)(v - SUBLEVEL_EX_W_MAP) <= 1) {
                set_anim(PLAYER_ANIM_COLD_WAIT_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_SHIVER_START;
            } else {
                m_state_timer = 1800;
                set_anim(PLAYER_ANIM_SLEEP_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = PLAYER_WAIT_STEP_FALL_ASLEEP;
            }
            if (m_player_no == 0)
                g_camera->m_flags |= CAMERA_FLAG_FOV_BLEND; /* sm64ds-coop: the sleep zoom is the local player's */
        }
    } else {
        set_anim(PLAYER_ANIM_DAMAGE_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    return 0;
}

int daPly_c::st_wait_init() {
    m_state_phase = 0;
    if (!IsVsMode() &&
        ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 || is_castle_fall_cutscene_running())) {
        this->set_anim(PLAYER_ANIM_OP_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_state_step = PLAYER_WAIT_STEP_STAND;
        return 1;
    }

    if (m_is_mega != 0) {
        if (!IsVsMode() && !(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE))
            this->set_anim(PLAYER_ANIM_SU_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        m_state_timer = 900;
        return 1;
    }

    if (m_toxic_surface_y != PLY_NO_FLOOR_Y && m_pos.y < m_toxic_surface_y - FX32_CONST(100) && m_is_metal == 0 &&
        m_is_vanish == 0) {
        m_state_step = PLAYER_WAIT_STEP_IN_GAS;
        this->set_anim(PLAYER_ANIM_GAS_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        return 1;
    }

    m_state_step = PLAYER_WAIT_STEP_STAND;
    if (m_sink_depth > FX32_CONST(50)) {
        this->set_anim(PLAYER_ANIM_SDROP_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    } else if (this->get_health() <= 2) {
        m_state_step = PLAYER_WAIT_STEP_TIRED_START;
        this->set_anim(PLAYER_ANIM_DAMAGE_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    } else {
        this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    m_state_timer = 900;
    return 1;
}

void daPly_c::reverse_heading() {

    m_horz_speed = -m_horz_speed;
    m_angle.y = m_angle.y + DEG(180);
    m_prev_angle.y = m_angle.y;
}

int daPly_c::st_turn_around_main() {

    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    int r5v;
    s16 angle;
    int sel;
    int raw;
    int speed;

    raw = m_desired_angle_y;
    if (g_controller_inputs[g_active_player_slot].mag != 0) {
        angle = (s16)(raw + DEG(180));
        sel = (m_horz_speed < 0) ? FX32_CONST(1.5) : FX32_CONST(8);
        r5v = get_slope_decel(sel);
        approach_angle(&m_prev_angle.y, angle, 16, DEG(22.5), DEG(2.8125));
        speed = scale_by_char_factor(FX32_CONST(40));
        approach_linear(m_horz_speed, -speed, r5v);
    } else {
        this->change_state(st_walk);
        return 1;
    }

    approach_angle(&m_angle.y, m_prev_angle.y, 8, DEG(45), DEG(11.25));

    if ((g_controller_inputs[g_active_player_slot].pressed & 2) != 0) {
        this->change_state(st_side_flip);
    } else if (m_is_airborne != 0) {
        this->change_state(st_fall);
    } else if (m_horz_speed <= FX32_CONST(18)) {
        if (!this->is_anim(PLAYER_ANIM_TRNED))
            this->set_anim(PLAYER_ANIM_TRNED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        if (this->finished_anim()) {
            reverse_heading();
            this->change_state(st_walk);
        }
    } else {
        spawn_ground_dust();
        m_looping_sound_handle = sound_keep_looping_at_scaled(m_looping_sound_handle, 0, m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE,
                                            &m_cam_space_pos, m_horz_speed, 0);
    }

    advance_anims();
    return 1;
}

int daPly_c::st_turn_around_init() {

    this->set_anim(PLAYER_ANIM_TURN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    return 1;
}

int daPly_c::check_ground_cancels(int arg) {
    extern unsigned char g_controller_inputs_pressed[];
    extern unsigned char g_controller_inputs_held[];

    if ((unsigned short)(m_state_flags & PLAYER_SF_TALK_PENDING))
        return 0;

    if (should_begin_sliding() != 0) {
        begin_sliding(3);
        return 1;
    }
    if (try_enter_dizzy_stars_state() != 0)
        return 1;
    if (try_resume_mouthful() != 0)
        return 1;

    {
        unsigned short buttons = g_controller_inputs[g_active_player_slot].pressed;
        if (buttons & 1) {
            return begin_attack() != 0;
        }
        if ((g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_CROUCH) && (arg & 1) == 0) {
            if (has_swallowable_mouth_obj() != 0) {
                change_state(st_swallow);
            } else {
                m_state_step = 0;
                change_state(st_crouch);
            }
            return 1;
        }
        if (buttons & 2) {
            if (m_crouch_timer == 0) {
                change_state(st_jump);
                return 1;
            }
            if (check_crouch_jump() != 0)
                return 1;
        }
    }

    if (m_is_airborne != 0) {
        if (m_pos.y - m_ground_y >= FX32_CONST(40)) {
            change_state(st_fall);
            return 1;
        }
    }
    return 0;
}

int daPly_c::st_walk_main() {

    if ((u16)(m_state_flags & PLAYER_SF_HELD_BY_MESSAGE)) {
        this->change_state(daPly_c::s_state_wait);
        return 1;
    }
    if (try_unused_cancel()) return 1;
    if (check_ground_cancels(0))
        return 1;

    update_run_dust();
    short start_yaw = m_prev_angle.y;
    if (update_walking_speed())
        return 1;

    tilt_body_walking(start_yaw);

    if (m_horz_speed == 0) {
        m_angle.y = m_prev_angle.y;
    } else {
        approach_angle(&m_angle.y, m_prev_angle.y, 4, DEG(45), DEG(11.25));
    }

    if (m_is_braking != 0) {
        if (!this->is_anim(PLAYER_ANIM_BREND)) {
            int result = sound_keep_looping_at_scaled(m_looping_sound_handle, 0, m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE,
                                       &m_cam_space_pos, m_horz_speed, 0);
            m_looping_sound_handle = result;
        }
        if (this->finished_anim()) {
            if (this->is_anim(PLAYER_ANIM_BRAKE)) {
                if (m_horz_speed == 0) {
                    this->set_anim(PLAYER_ANIM_BREND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                }
            } else {
                if (this->is_anim(PLAYER_ANIM_BREND)) {
                    clear_braking();
                }
            }
        }
    } else if (m_horz_speed == 0 &&
               (g_controller_inputs[g_active_player_slot].mag <
                    ((g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL) -
                        (m_is_walk_pace << 7) ||
                (u16)(m_state_flags & (PLAYER_SF_CAMERA_ZOOM | PLAYER_SF_TELEPORT_REQUEST)) != 0)) {
        if (m_is_mega != 0) {
            if (this->finished_anim() && this->is_anim(PLAYER_ANIM_SU_WALK_END)) {
                this->change_state(daPly_c::s_state_wait);
                m_state_work = 1;
                try_enter_camera_zoom_state();
            }
        } else if (this->finished_anim() ||
                   !m_models.m_body_models[this->get_body_model_id((u8)create_param, 0)]->get_flags()) {
            this->change_state(daPly_c::s_state_wait);
            m_state_work = 1;
            try_enter_camera_zoom_state();
        }
    } else {
        update_walk_anim();
        m_state_work = 1;
    }
    advance_anims();
    return 1;
}

extern "C" {
static inline s16 get_stick(void)
{
    extern short g_controller_inputs_mag[];
    return *((s16 *) (((char *) g_controller_inputs_mag) + g_active_player_slot * CONTROLLER_INPUT_STRIDE));
}
static inline u8 get_mode(void)
{
    return g_controller_inputs[g_active_player_slot].mode;
}
static inline u8 get_touching(void)
{
    extern unsigned char g_controller_inputs_touching[];
    return g_controller_inputs[g_active_player_slot].touching;
}
static inline int stick_lo(void) { return (get_mode() != 2) ? STICK_LOW_SINGLE : STICK_LOW_DUAL; }
static inline int stick_hi(void) { return (get_mode() != 2) ? STICK_HIGH_SINGLE : STICK_HIGH_DUAL; }
static inline int stick_scale(void) { return (get_mode() != 2) ? STICK_SCALE_SINGLE : STICK_SCALE_DUAL; }
static inline int stick_lo_spd(void) { return (get_mode() != 2) ? STICK_LOSPD_SINGLE : STICK_LOSPD_DUAL; }
static inline int stick_hi_spd(void) { return (get_mode() != 2) ? STICK_HISPD_SINGLE : STICK_HISPD_DUAL; }
}

int daPly_c::update_walking_speed() {
    extern short g_controller_inputs_mag[];
    extern char g_controller_inputs_held[];
    extern unsigned char g_controller_inputs_touching[];
    int target_speed;
    int acc;
    s16 stick;
    s16 target_yaw;
    int yaw_diff;
    target_speed = 0;
    stick = *((s16 *)(((char *)g_controller_inputs_mag) + (g_active_player_slot * CONTROLLER_INPUT_STRIDE)));
    acc = target_speed;
    if ((stick != 0) && (((u16)(m_state_flags & (PLAYER_SF_CAMERA_ZOOM | PLAYER_SF_TELEPORT_REQUEST))) == 0)) {
        m_stick_grace_timer = 4;
        if ((*((u8 *)(g_controller_inputs_touching + (g_active_player_slot * CONTROLLER_INPUT_STRIDE)))) == 0) {
            target_speed = scale_by_char_factor(FX32_CONST(20));
            acc = FX32_CONST(1);
            if (((g_controller_inputs[g_active_player_slot].held) & PLAYER_INPUT_DASH) == 0) {
                if (m_state_timer != 0) {
                    target_speed = scale_by_char_factor(FX32_CONST(10));
                }
            } else {
                target_speed = scale_by_char_factor(FX32_CONST(40));
            }
        } else {
            if (get_stick() <= stick_lo()) {
                target_speed = 0;
            } else if (get_stick() <= stick_hi()) {
                int t = (get_stick() * stick_scale()) >> 12;
                target_speed = (t - stick_lo_spd()) << 15;
                target_speed = target_speed / (stick_hi_spd() - stick_lo_spd());
            } else {
                int a = scale_by_char_factor(FX32_CONST(40));
                int b = scale_by_char_factor(FX32_CONST(10));
                target_speed = scale_by_stick_mag(a, b);
            }
            acc = FX32_CONST(1);
            if ((*((s16 *)(((char *)g_controller_inputs_mag) + (g_active_player_slot * CONTROLLER_INPUT_STRIDE)))) >= FX32_CONST(0.9375)) {
                acc = FX32_CONST(1);
            }
        }
        if (m_dash_boost_timer != 0) {
            if (((g_controller_inputs[g_active_player_slot].held) & PLAYER_INPUT_DASH) != 0) {
                u8 *p = &m_dash_boost_timer;
                *p = (u8)((*p) - 1);
                target_speed = FX_MUL(target_speed, FX32_CONST(1.2));
                acc = FX32_CONST(30);
                spawn_ground_dust();
            } else {
                m_dash_boost_timer = 0;
            }
        }
        {
            int v = m_sink_depth;
            if (v > FX32_CONST(10)) {
                int q = FX32_CONST(6.25) / (v >> 12);
                target_speed = FX_MUL(target_speed, q);
            }
        }
        m_model_offset_y = 0;
        if ((create_param) == PLAYER_CHAR_LUIGI) {
            u16 h = m_water_run_timer;
            if (((h != 0) && (m_water_run_latch != 0)) && (h < 30)) {
                int a = scale_by_char_factor(FX32_CONST(40));
                int prod = h * a;
                {
                    int cap = prod / 30;
                    if (target_speed > cap) {
                        target_speed = cap;
                    }
                }
                {
                    int offset_y = -((30 - h) << 12);
                    offset_y = offset_y * 2;
                    m_model_offset_y = offset_y;
                }
            }
        }
        if (slope_is_steep(get_floor_class(), m_floor_normal.y) != 0) {
            acc = FX32_CONST(1);
        }
        target_yaw = m_desired_angle_y;
        yaw_diff = angle_delta(m_prev_angle.y, target_yaw);
        if (yaw_diff < 0) {
            yaw_diff = -yaw_diff;
        }
        if (yaw_diff > DEG(135)) {
            int cur = m_horz_speed;
            if ((cur >= scale_by_char_factor(FX32_CONST(28))) && (m_is_mega == 0)) {
                change_state(st_turn_around);
                advance_anims();
                return 1;
            }
            if (cur == 0) {
                m_prev_angle.y = target_yaw;
            } else {
                approach_angle(&m_prev_angle.y, target_yaw, 4, DEG(45), DEG(11.25));
            }
        } else {
            int turn_divisor;
            int max_turn_step;
            int slot;
            max_turn_step = DEG(11.25);
            slot = g_active_player_slot * CONTROLLER_INPUT_STRIDE;
            turn_divisor = 4;
            if ((*((g_controller_inputs_touching + slot))) == 0) {
                if ((*((s16 *)(((char *)g_controller_inputs_mag) + slot))) >= FX32_CONST(0.625)) {
                    if (angle_delta(m_prev_angle.y, target_yaw) >= DEG(22.5)) {
                        if (m_turn_ramp < 24) {
                            m_turn_ramp++;
                            turn_divisor = (s16)(TURN_DIVISOR_MAX - (m_turn_ramp >> 1));
                        }
                    } else {
                        turn_divisor = TURN_DIVISOR_MAX;
                        if (m_turn_ramp >= 2) {
                            m_turn_ramp -= 2;
                        }
                    }
                    max_turn_step = (s16)((TURN_DIVISOR_MAX - (turn_divisor - 4)) << 3);
                } else if (m_turn_ramp >= 2) {
                    m_turn_ramp -= 2;
                }
            }
            approach_angle(&m_prev_angle.y, target_yaw, turn_divisor, DEG(45), max_turn_step);
        }
        if (m_is_braking != 0) {
            clear_braking();
        }
    } else {
        m_dash_boost_timer = 0;
        if (m_is_braking != 0) {
            acc = get_slope_decel(FX32_CONST(2));
            spawn_ground_dust();
        } else if (m_stick_grace_timer == 0) {
            if (m_is_mega == 0)
                acc = FX32_CONST(1);
            else
                acc = FX32_CONST(4);
            if (m_horz_speed < (-FX32_CONST(10))) {
                m_horz_speed = -FX32_CONST(10);
            }
            if (m_is_mega == 0) {
                if (m_horz_speed > scale_by_char_factor(FX32_CONST(16))) {
                    start_braking();
                }
            }
        }
        if (m_horz_speed < scale_by_char_factor(FX32_CONST(10))) {
            m_state_timer = 60;
        }
    }
    update_ground_speed(target_speed, acc);
    tilt_to_floor(1);
    m_angle.z = 0;
    return 0;
}

void daPly_c::tilt_body_walking(int start_yaw) {
    int threshold;
    int speed;
    short pitch;
    if (m_is_mega)
        return;
    threshold = scale_by_char_factor(FX32_CONST(28));
    speed = m_horz_speed;
    if (speed < threshold) {
        m_spine_rot[1] = 0;
        m_spine_rot[2] = m_spine_rot[1];
        return;
    }
    pitch = (short)(FX_MUL(((speed - threshold) / 12), DEG_TRUNC(40)));
    {
        short t = pitch;
        if (t >= FX32_CONST(2)) t = FX32_CONST(2);
        approach_angle(&m_spine_rot[2], t, 4, DEG(45), DEG(1.40625));
    }
    {
        short t = (short)((start_yaw - m_prev_angle.y) * 6);
        if (t < -DEG(30)) t = -DEG(30);
        else if (t > DEG(30)) t = DEG(30);
        approach_angle(&m_spine_rot[1], t, 8, DEG(1.40625), 16);
    }
}

int daPly_c::st_walk_init() {
    extern short g_controller_inputs_mag;
    extern unsigned char g_controller_inputs_touching;
    extern CourseRandom s_player_rng;
    if (this->get_health() == 0) {
        m_state_step = 1;
        this->change_state(st_dead_hit);
        return 1;
    }

    if (m_horz_speed > scale_by_char_factor(FX32_CONST(40))) {
        m_horz_speed = scale_by_char_factor(FX32_CONST(40));
    }
    if (m_horz_speed < -FX32_CONST(14)) {
        m_horz_speed = -FX32_CONST(14);
    }

    if (g_controller_inputs[g_active_player_slot].mag == 0) {
        if (IsVsMode() ||
            ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) && !is_castle_fall_cutscene_running())) {
            if (m_is_mega != 0) {
                this->set_anim(PLAYER_ANIM_SU_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            } else {
                this->set_anim(PLAYER_ANIM_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        }
    } else {
        update_walk_anim();
    }
    m_state_timer = 0;
    if (g_controller_inputs[g_active_player_slot].touching == 0) {
        if (m_horz_speed == 0) {
            m_state_timer = 60;
        }
    }

    m_peak_y = m_pos.y;
    m_state_work = 0;
    m_state_arg = 0;
    if (m_horz_speed > scale_by_char_factor(FX32_CONST(36))) {
        m_state_arg = 1;
    }
    m_state_flags &= ~PLAYER_SF_JUMP_BUFFERED;
    m_is_underwater = 0;
    clear_braking();

    clear_climb_collider();

    m_riding_shell = 0;
    m_held_obj = 0;
    m_grabbed_by_actor = 0;
    m_state_step = 0;
    m_eating_player = 0;
    if (was_state(&daPly_c::s_state_wait) != 0) {
        m_walk_timer = 16;
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            m_prev_angle.y = m_desired_angle_y;
            m_angle.y = m_prev_angle.y;
        }
        if (m_dash_boost_timer != 0) {
            unsigned int rnd = random_int_internal(&s_player_rng.value);
            int idx = (rnd >> 6) & 3;
            int voice_id = s_dash_voices[idx];
            Audio::play_char_voice(m_character, voice_id, m_cam_space_pos);
        }
    }

    if (create_param == PLAYER_CHAR_LUIGI) {
        if (m_is_in_shallow_water == 0) {
            m_detect_water = 1;
        }
    }

    if (m_is_mega != 0 && m_scale.x != FX32_CONST(3)) {
        this->set_no_control_state(PLAYER_NOCTRL_MEGA_GROW, -1, 0);
    }
    return 1;
}

void daPly_c::clear_braking() {
    m_is_braking = 0;
}

void daPly_c::start_braking() {
    if (m_is_airborne != 0)
        return;
    if (m_horz_speed > scale_by_char_factor(FX32_CONST(16)))
        m_horz_speed = scale_by_char_factor(FX32_CONST(16));
    m_is_braking = 1;
    set_anim(PLAYER_ANIM_BRAKE, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
}

void daPly_c::update_run_dust() {
    extern s16 g_controller_inputs_mag[];
    extern u8 g_controller_inputs_touching[];
    extern u16 g_controller_inputs_held[];
    if (m_is_in_shallow_water != 0)
        return;
    if (g_sub_sound_id == NCS_BGM_MUGEN)
        return;

    if (m_horz_speed < scale_by_char_factor(FX32_CONST(36))) {
        if (g_controller_inputs[g_active_player_slot].mag >= FX32_CONST(0.875)) {
            if (g_controller_inputs[g_active_player_slot].touching != 0 ||
                (g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH)) {
                if (m_is_mega != 0)
                    coop_mega_dust_at(m_pos.x, m_pos.y, m_pos.z);
                else
                    { coop_dust_at(m_pos.x, m_pos.y, m_pos.z); }
            }
        }
    }

    if (g_controller_inputs[g_active_player_slot].touching == 0)
        return;

    if (m_state_arg != 0) {
        if (m_state_wait_timer != 0) {
            if (m_is_mega != 0)
                coop_mega_dust_at(m_pos.x, m_pos.y, m_pos.z);
            else
                { coop_dust_at(m_pos.x, m_pos.y, m_pos.z); }
        }
        if (m_horz_speed < scale_by_char_factor(FX32_CONST(28)))
            m_state_arg = 0;
    } else {
        if (m_horz_speed > scale_by_char_factor(FX32_CONST(38))) {
            m_state_wait_timer = 16;
            m_state_arg = 1;
        }
    }
}

/* The body model's frame controller: dExtAnm2Model_c's dExtFrameCtrl_c base. */
static inline dExtFrameCtrl_c &body_anim(daPly_c *player) {
    return *player->m_models.m_body_models[player->get_body_model_id((unsigned char)player->create_param, 0)];
}
static inline u16 body_anim_frame(daPly_c *player) {
    return body_anim(player).curr_frame >> 12;
}

void daPly_c::update_walk_anim() {
    int flag = 0;

    if (g_controller_inputs[g_active_player_slot].touching == 0) {
        if (!(g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_DASH))
            flag = 1;
    } else {
        int k = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_FULL_SINGLE : STICK_FULL_DUAL;
        if (g_controller_inputs[g_active_player_slot].mag < k + (this->m_is_walk_pace << 7))
            flag = 1;
    }
    this->m_is_walk_pace = flag;

    if (this->m_is_mega != 0) {
        short v;
        this->spawn_mega_footstep();
        if (this->is_anim(PLAYER_ANIM_SU_WALK_START) != 0)
            return;
        v = g_controller_inputs[g_active_player_slot].mag;
        if (v != 0) {
            if (flag != 0) {
                int spd;
                if (g_controller_inputs[g_active_player_slot].touching == 0) {
                    spd = (this->m_state_timer != 0) ? FX32_CONST(1) : FX32_CONST(2);
                } else {
                    spd = v * 3;
                }
                set_anim(PLAYER_ANIM_SU_WALK, PLAYER_ANIM_FLAG_LOOP, spd, 0);
                return;
            } else {
                set_anim(PLAYER_ANIM_SU_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_CONST(2), 0);
                return;
            }
        } else {
            set_anim(PLAYER_ANIM_SU_WALK_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            return;
        }
    } else {
        if (g_controller_inputs[g_active_player_slot].touching != 0) {
            int thr;
            m_state_step++;
            thr = (g_controller_inputs[g_active_player_slot].mode != 2) ? STICK_HIGH_SINGLE : STICK_HIGH_DUAL;
            if (g_controller_inputs[g_active_player_slot].mag > thr)
                this->m_state_step = 0;
            if (!IsVsMode() && (!(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) ||
                                is_castle_fall_cutscene_running()))
                this->m_state_step = 0;
        } else {
            this->m_state_step = 0;
        }

        if (this->m_sink_depth > FX32_CONST(50)) {
            set_anim(PLAYER_ANIM_SDROP_WALK, PLAYER_ANIM_FLAG_LOOP, g_controller_inputs[g_active_player_slot].mag, body_anim_frame(this));
        } else if (this->m_state_step >= WALK_SOFT_STEP_FRAMES) {
            this->m_state_step = WALK_SOFT_STEP_FRAMES;
            set_anim(PLAYER_ANIM_SOFT_STEP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, body_anim_frame(this));
        } else if (this->m_floor_class == 4 && g_controller_inputs[g_active_player_slot].mag == 0) {
            coop_dust_at(this->m_pos.x, this->m_pos.y, this->m_pos.z);
            set_anim(PLAYER_ANIM_WAIT, 0, FX32_ONE, 0);
        } else if (this->m_is_walk_pace != 0) {
            u16 s5 = body_anim_frame(this);
            int spd = this->m_horz_speed >> 3;
            if (spd < FX32_CONST(0.25))
                spd = FX32_CONST(0.25);
            set_anim(PLAYER_ANIM_WALK, PLAYER_ANIM_FLAG_LOOP, spd, s5);
        } else {
            int t = FX32_ONE - this->m_floor_normal.y;
            int f = (int)((((long long)t << 10) + FX32_CONST(0.5)) >> 12);
            int v;
            int diff = scale_by_char_factor(FX32_CONST(28)) - this->m_horz_speed;
            v = FX_MUL(diff, f);
            if (v < 0)
                v = 0;
            set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, v + FX32_CONST(2.5), body_anim_frame(this));
        }

        if (body_anim(this).will_hit_frame(4) != 0 || body_anim(this).will_hit_frame(PLY_FOOTSTEP_FRAME_B) != 0) {
            play_landing_effects();
        }
    }
}

void daPly_c::play_landing_effects() {
    int id;
    if (m_is_in_shallow_water) {
        m_particle1 = coop_new_check_water_ripple(m_particle1, PTCL_SHALLOW_WATER_LAND,
                                                           m_pos.x, g_water_height, m_pos.z, 0);
    }
    if (m_sink_depth > FX32_CONST(50)) {
        Audio::play_bank0(NCS_SE_PT_DEEPSANDWALK, m_cam_space_pos);
    } else if (m_state_step >= WALK_SLOW_SOUND_FRAMES) {
        if (m_is_metal == 0) {
            Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_SLOWWALK_NOCODE, m_cam_space_pos);
        } else {
            Audio::play_bank0(NCS_SE_PT_METAL_SLOWWALK, m_cam_space_pos);
        }
    } else {
        if (m_is_metal == 0) {
            sound_play_at_with_pitch(0, m_ground_sound_type + NCS_SE_PT_WALK_NOCODE, &m_cam_space_pos, m_horz_speed);
        } else {
            sound_play_at_with_pitch(0, NCS_SE_PT_METAL_WALK_W, &m_cam_space_pos, m_horz_speed);
        }
    }
    if (g_sub_sound_id == NCS_BGM_MUGEN)
        return;
    id = -1;
    if (m_ground_sound_type != 6) {
        if (m_ground_sound_type != 8) {
            if (m_ground_sound_type == 9)
                id = PTCL_MEGA_FOOTSTEP_FLOWER;
        } else
            id = PTCL_MEGA_FOOTSTEP_SAND;
    } else
        id = PTCL_MEGA_FOOTSTEP_SNOW;
    if (id == -1) return;
    coop_particle_simple(id, m_pos.x, m_pos.y, m_pos.z);
}

/* Step the ground speed toward target_speed, then let the slope pull on it
 * while target_speed is nonzero or floor_is_slippery has flagged the floor
 * (state flag bit 0). Returns 1 when the slope was applied. */
int daPly_c::update_ground_speed(int target_speed, int accel) {
    approach_linear(m_horz_speed, target_speed, accel);
    if (target_speed != 0 || (unsigned short)(m_state_flags & 1)) {
        apply_slope_accel();
        return 1;
    }
    return 0;
}

int daPly_c::st_bonk_main() {
    extern dCamera_c *g_camera;
    int rate;

    if (m_state_timer != 0) {
        m_horz_speed = FX32_CONST(64);
        m_speed.y = FX32_CONST(8);
    } else {
        rate = FX32_CONST(1);
        if (m_is_airborne == 0) {
            int v = m_prev_vert_speed;
            if (v < 0) {
                m_speed.y = (-v) / 3;
                if (m_speed.y <= FX32_ONE) {
                    m_speed.y = 0;
                }
            }

            if (m_state_arg == 0) {
                Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_BOUND_NOCODE, m_cam_space_pos);
                Audio::play_char_voice(m_character, NCS_SE_VO_FALL_BUT, m_cam_space_pos);
                m_state_arg = 1;
            }

            if (m_peak_y - m_pos.y > FX32_CONST(3000)) {
                g_camera->shake_from_point(&m_pos, FX32_CONST(2000));
            }

            rate = FX32_CONST(1.5);
        }

        approach_linear(m_horz_speed, 0, rate);

        if (m_horz_speed != 0 || m_is_airborne != 0) {
            u32 arg = (u8)create_param;
            int model_idx = this->get_body_model_id(arg, 0);
            if (m_models.m_body_models[model_idx]->will_hit_frame(46) != 0) {
                m_state_work = 1;
            }
        } else {
            m_state_work = 0;
            if (this->finished_anim() != 0) {
                m_prev_angle.y = m_prev_angle.y + DEG(180);
                m_angle.y = m_prev_angle.y;
                this->change_state(st_walk);
                return 1;
            }
        }
        if (m_state_work == 0) {
            advance_anims();
        }
        m_prev_vert_speed = m_speed.y;
    }
    return 1;
}

int daPly_c::st_bonk_init() {
    this->set_anim(PLAYER_ANIM_BKDWN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_timer = 16;
    m_horz_speed = FX32_CONST(0.015625);
    m_speed.y = FX32_CONST(10);
    m_state_work = 0;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_bonk;
}

void daPly_c::blow_away(short v) {

    if (m_is_metal)
        return;
    if (m_is_balloon)
        return;
    m_prev_angle.y = v;
    m_angle.y = (short)(v + DEG(180));
    this->change_state(st_bonk);
}

/* Burn-in-lava, per frame: kills the player once outside battle levels, spawns
 * smoke/steam particles with the burn SFX, then runs the three-hop bounce
 * (halving horizontal speed each hop, hop height 0x14000 then 0xa000) until
 * the burnt animation finishes, and leaves via state change or death.
 */
/* current level id */
/* sin/cos pair table, indexed by angle >> 4 */
/* the walk state */
int daPly_c::st_burn_lava_main() {
    if (g_meter_shown_health == 0 && m_state_arg == 0) {
        coop_kill_player();
        m_state_arg = 1;
        m_is_body_clsn_enabled = 0;
    }

    {
        s8 lv = g_current_sublevel;
        if (lv != SUBLEVEL_SNOW_LAND && lv != SUBLEVEL_EX_WARIO && m_speed.y >= 0) {
            Vector316f dir;
            FxVec3 pos(m_pos.x, m_pos.y, m_pos.z - FX32_CONST(30));
            /* The u16 cast is the semantics, not a missing type fix. m_angle.y
               really is signed -- angle_delta takes it signed and m_prev_angle.y is
               assigned from it directly -- but indexing this table wants the
               angle to WRAP, so the shift must be logical. Spelling it
               `m_angle.y >> 4` costs 2 words and changes the meaning for
               negative angles. */
            dir.x = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2];
            dir.y = 0;
            dir.z = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2 + 1];
            m_particle1 =
                coop_particle_new(m_particle1, PTCL_PLAYER_BURN_A, pos.x, pos.y, pos.z, &dir, 0);
            m_particle2 =
                coop_particle_new(m_particle2, PTCL_PLAYER_BURN_B, pos.x, pos.y, pos.z, &dir, 0);
            m_looping_sound_handle = Audio::play_long(m_looping_sound_handle, 0, NCS_SE_PL_SMOKE, m_cam_space_pos, 0);
        }
    }

    if (m_state_step == 0) {
        update_air_movement(FX32_CONST(1), FX32_CONST(1));
        if (m_is_airborne == 0) {
            m_state_work++;
            if (m_state_work >= 3) {
                this->set_anim(PLAYER_ANIM_FJPEND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_horz_speed = 0;
                m_state_step++;
            } else {
                m_horz_speed >>= 1;
                m_is_airborne = 1;
                m_land_sound_played = 0;
                if (m_state_work == 1)
                    m_speed.y = FX32_CONST(20);
                else
                    m_speed.y = FX32_CONST(10);
            }
        }
    } else {
        if (finished_anim() != 0) {
            m_prev_angle.y = m_angle.y;
            if (get_health() == 0)
                die(2);
            else
                this->change_state(st_walk);
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_burn_lava_init() {
    m_is_in_air_state = 1;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    m_is_taking_damage = 1;
    this->set_anim(PLAYER_ANIM_FIREJMP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_horz_speed = 0;
    m_speed.y = FX32_CONST(100);
    m_state_work = 0;
    m_state_step = 0;
    if (was_state(&st_burn_lava) == 0) {
        m_state_arg = 0;
    }
    take_damage((3 * PLAYER_HEALTH_UNIT), 1);
    Audio::play_char_voice(m_character, NCS_SE_VO_FIRE, m_cam_space_pos);
    return 1;
}

int daPly_c::try_enter_burn_lava_state() {

    if (this->is_state(st_shell) || this->is_state(st_crazed_crate) ||
        this->m_is_metal != 0 || this->m_is_no_control != 0)
        return 0;
    this->change_state(st_burn_lava);
    return 1;
}

/* daPly_c burn-in-fire state: early-exits via change_state on a couple of
 * flag checks, then (unless blocked by a hazard-level check) spawns two
 * fire/smoke particles plus a burn sound at the player's position offset
 * upward, then runs a small state machine (0/1) driving the burn anim and
 * a homing turn+speed approach before handing off to the common per-frame
 * tail function.
 */

int daPly_c::st_burn_fire_main() {

    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
    int speed = 0;

    if (m_state_work >= BURN_WORK_END || m_is_metal != 0) {
        this->change_state(st_walk);
        return 1;
    }

    if (m_is_in_shallow_water != 0) {
        play_bank3_sound_at_position(3, &m_cam_space_pos);
        this->change_state(st_walk);
        return 1;
    }

    {
        u16 lvl = m_state_timer;
        if (lvl == 80 || lvl == 50 || lvl == 20) {
            if (take_damage(PLAYER_HEALTH_UNIT, 1) != 0) {
                die(2);
                return 1;
            }
        }
    }

    *(&m_state_work) += 2;

    {
        Vector316f dir;
        FxVec3 pos(m_pos.x, m_pos.y + FX32_CONST(50), m_pos.z - FX32_CONST(30));

        dir.x = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2];
        dir.y = 0;
        dir.z = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2 + 1];

        m_particle1 =
            coop_particle_new(m_particle1, PTCL_PLAYER_BURN_A, pos.x, pos.y, pos.z, &dir, 0);
        m_particle2 =
            coop_particle_new(m_particle2, PTCL_PLAYER_BURN_B, pos.x, pos.y, pos.z, &dir, 0);
        m_looping_sound_handle = Audio::play_long(m_looping_sound_handle, 0, NCS_SE_PL_SMOKE, m_cam_space_pos, 0);
    }

    switch (m_state_step) {
    case 0:
        if (this->is_anim(PLAYER_ANIM_JUMP) != 0) {
            this->m_state_work += 1;
        }
        if (m_is_airborne == 0) {
            m_state_step = 1;
            this->set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            dExtFrameCtrl_c &anim = *m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim.speed = FX32_CONST(4);
        }
        break;
    case 1:
        {
        if ((g_controller_inputs[g_active_player_slot].pressed & 2) != 0) {
            m_state_step = 0;
            this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_is_airborne = 1;
            m_land_sound_played = 0;
            m_speed.y = FX32_CONST(30);
            break;
        }
        }
        if (m_is_airborne != 0) {
            m_state_step = 0;
            this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_is_airborne = 1;
            m_land_sound_played = 0;
            break;
        }
        this->set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        {
            dExtFrameCtrl_c &anim = *m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim.speed = FX32_CONST(4);
        }
        {
            speed = FX32_CONST(40);
            if (g_controller_inputs[g_active_player_slot].mag != 0) {
                approach_angle(&m_angle.y, m_desired_angle_y, 8, DEG(90), 16);
            }
            m_prev_angle.y = m_angle.y;
        }
        break;
    }

    approach_linear(m_horz_speed, speed, FX32_ONE);
    advance_anims();
    return 1;
}

int daPly_c::st_burn_fire_init() {
    m_is_taking_damage = 1;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_FIREJMP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_state_step = 0;
    m_state_timer = 81;
    /* m_floor_class == 1 is the class set_floor_surface_info latches on (see the
       CLPS block in daPly_c.h): on it the player is planted on the ground
       instead of being popped upward by the burn. */
    if (m_floor_class != 1) {
        m_speed.y = FX32_CONST(30);
    } else {
        m_pos.y = m_ground_y;
    }
    m_horz_speed = 0;
    m_state_work = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_FIRE, m_cam_space_pos);
    return 1;
}

int daPly_c::burn() {

    if (is_vulnerable() == 0)
        return 0;
    if (m_is_metal || m_is_underwater)
        return 0;
    this->change_state(st_burn_fire);
    return 1;
}

/* Electrocution, per frame: a looping shock sound and three stacked particle
 * systems at the player's position raised 0x32000, then when the state timer
 * expires the two low bits of m_state_work decide where to go -- bit 0 selects
 * the "took damage" path over a plain exit, bit 1 selects the swimming exit
 * over the walking one.
 *
 * The particle point is a FxVec3 declared up front and filled after the
 * sound call; constructing it at the declaration is 23 words off.
 */
/* the walk state */
/* the swim state */
int daPly_c::st_electrocute_main() {
    FxVec3 pos;

    m_looping_sound_handle = Audio::play_long(m_looping_sound_handle, 0, NCS_SE_PL_SPARK, m_cam_space_pos, 0);

    pos = m_pos;
    pos.y += FX32_CONST(50);
    m_particle1 = coop_particle_new(m_particle1, PTCL_ELECTROCUTE_A, pos.x, pos.y, pos.z, 0, 0);
    m_particle2 = coop_particle_new(m_particle2, PTCL_ELECTROCUTE_B, pos.x, pos.y, pos.z, 0, 0);
    m_particle3 = coop_particle_new(m_particle3, PTCL_ELECTROCUTE_C, pos.x, pos.y, pos.z, 0, 0);

    if (m_state_timer == 0) {
        u8 flags = m_state_work;
        if ((flags & 1) == 0) {
            m_invincible_timer = 36;
            flags = m_state_work;
            if ((flags & 2) == 0) {
                this->change_state(st_walk);
            } else {
                this->change_state(st_swim);
            }
        } else {
            if ((flags & 2) != 0) {
                die(8);
            } else {
                m_invincible_timer = 36;
                if (die(4) == 0) {
                    this->change_state(st_walk);
                }
            }
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_electrocute_init() {
    drop_held_obj();
    m_is_taking_damage = 1;
    m_state_timer = 30;
    m_invincible_timer = 30;
    m_horz_speed = 0;
    m_speed.y = 0;
    m_vert_accel = 0;
    this->set_anim(PLAYER_ANIM_E_SHOCK, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_H, m_cam_space_pos);
    return 1;
}

int daPly_c::shock(unsigned int j) {

    if (is_vulnerable() == 0)
        return 0;
    if (m_is_metal)
        j = 0;
    m_state_work = 0;
    if (take_damage(j << 8, 1))
        m_state_work = 1;
    if (m_is_underwater) {
        unsigned char *p = &this->m_state_work;
        *p |= 2;
    }
    this->change_state(st_electrocute);
    return 1;
}

/* Called on the player inside Yoshi's mouth when Yoshi swallows: copies Yoshi's angles, puts the
 * player 0x64000 behind him, spawns a daYegg_c (actor 9, param 2) that points back at the
 * player, hides the player (m_opacity 0), starts the 210 frame egg timer at step 3 and clears the
 * eater link. */
int daPly_c::turn_into_yoshi_egg() {
    typedef long long s64;
    FxVec3 pos;
    void *spawned;
    short *rp;
    int *pp;
    int a;

    if (this->is_state(st_in_yoshi_mouth) == 0) {
        return 0;
    }

    rp = &this->m_eating_player->m_angle.x;
    this->m_angle.x = rp[0];
    this->m_angle.y = rp[1];
    this->m_angle.z = rp[2];
    this->m_prev_angle.x = this->m_angle.x;
    this->m_prev_angle.y = this->m_angle.y;
    this->m_prev_angle.z = this->m_angle.z;

    pp = &this->m_eating_player->m_pos.x;
    pos.x = pp[0];
    pos.y = pp[1];
    pos.z = pp[2];

    a = (unsigned short)(short)(this->m_angle.y + DEG(180)) >> 4;
    pos.x = pos.x + FX_MUL(FX_SinCosTable_[a * 2], FX32_CONST(100));
    a = (unsigned short)(short)(this->m_angle.y + DEG(180)) >> 4;
    pos.z = pos.z + FX_MUL(FX_SinCosTable_[a * 2 + 1], FX32_CONST(100));

    this->m_pos.x = pos.x;
    this->m_pos.y = pos.y;
    this->m_pos.z = pos.z;

    spawned = dActor_c::spawn(da_ply_actor_yoshi_egg, 2, pos, 0, this->m_area_id, -1);
    ((daYegg_c *)spawned)->m_player = this;
    this->m_opacity = 0;
    this->m_state_timer = 210;
    this->md_cc_ac_pos_c.flags &= ~2;
    this->m_state_step = PLAYER_MOUTH_STEP_IN_EGG;
    this->m_prev_vert_speed = 0;
    this->m_eating_player = 0;
    return 1;
}

/* Back to st_yoshi_power while a hidden player is still in Yoshi's mouth. */
int daPly_c::try_resume_mouthful() {
    void* p;
    u16 f = m_state_flags & 2;
    if (f == 0)
        return 0;
    p = (void *)m_obj_in_mouth;
    if (p == 0 || ((daPly_c *)p)->is_hidden_in_yoshi_mouth() == 0) {
        *(u16 *)(void *)(int)(&m_state_flags) &= ~2;
        return 0;
    }
    change_state(st_yoshi_power);
    return 1;
}

/* Spits a player out of Yoshi's mouth (only from st_in_yoshi_mouth): copies Yoshi's angles,
 * launches at 0x18000 horizontally and vertically in anim 0x56, places the player 0x50000 ahead
 * of Yoshi (or at him if a wall is in the way), shows him again (m_opacity 0x1f) and goes to step
 * 2 with a 4 frame timer and m_is_taking_damage set. */
int daPly_c::be_spit_out() {
    daPly_c *player = (daPly_c *)this;
    FxVec3 v1;
    FxVec3 v2;
    daPly_c *d0;
    short* m;
    FxVec3 *p;
    int y1;
    int shifted;

    if (player->is_state(st_in_yoshi_mouth) == 0)
        return 0;
    player->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);

    d0 = player->m_eating_player;
    m = &d0->m_angle.x;
    player->m_prev_angle.x = m[0];
    player->m_prev_angle.y = m[1];
    player->m_prev_angle.z = m[2];
    player->m_angle.y = player->m_prev_angle.y;
    player->m_horz_speed = FX32_CONST(24);
    player->m_speed.y = FX32_CONST(24);

    p = &player->m_eating_player->m_pos;
    v1.x = p->x;
    y1 = p->y;
    v1.y = y1;
    v1.z = p->z;
    v1.y = y1 + FX32_CONST(50);

    shifted = (unsigned short)player->m_angle.y >> 4;
    v2.x = v1.x + FX_MUL(FX_SinCosTable_[shifted * 2], FX32_CONST(80));
    v2.y = v1.y;
    v2.z = v1.z + FX_MUL(FX_SinCosTable_[shifted * 2 + 1], FX32_CONST(80));

    dBgCh_Lin line;
    line.set_obj_and_line(v1, v2, player);
    if (line.detect_clsn()) {
        player->m_pos.x = v1.x;
        player->m_pos.y = v1.y;
        player->m_pos.z = v1.z;
        player->m_horz_speed = FX32_CONST(8);
    } else {
        player->m_pos.x = v2.x;
        player->m_pos.y = v2.y;
        player->m_pos.z = v2.z;
    }
    player->m_opacity = PLAYER_OPACITY_MAX;
    player->md_cc_ac_pos_c.flags &= ~2;
    player->m_state_step = PLAYER_MOUTH_STEP_SPAT_OUT;
    player->m_state_timer = 4;
    player->m_is_taking_damage = 1;
    player->m_eating_player = 0;
    return 1;
}

/* Called on a player Yoshi has just taken into his mouth: if he is not in st_in_yoshi_mouth the
 * eater link is dropped and he returns to the walk state; otherwise PLAYER_MOUTH_STEP_HIDDEN with a 90 frame timer
 * and m_opacity 0 (see is_hidden_in_yoshi_mouth). */
#if COOP_NOLS /* sm64ds-coop 1.4 (G7b): a puppet held hides as its eater decided (g_coop_g7b_mouth, w_g7b.inc). In
   Thumb: retail's room holds it */
#pragma thumb on
int daPly_c::hide_in_yoshi_mouth() {
    if (coop_world_on() && coop_world_is_puppet(this)) {
        int aid = coop_world_aid_of(this);
        if (aid < 0 || (m_eating_player == 0 && !is_state(st_in_yoshi_mouth)))
            return 0;
        g_coop_g7b_mouth[aid & 3].hide = COOP_G7B_MOUTH_TTL;
        m_opacity = 0;
        return 1;
    }
    if (!is_state(st_in_yoshi_mouth)) {
        m_eating_player = 0;
        change_state(st_walk);
        return 0;
    }
    m_state_step = PLAYER_MOUTH_STEP_HIDDEN;
    m_state_timer = 90;
    m_opacity = 0;
    return 1;
}
#pragma thumb off
#else
int daPly_c::hide_in_yoshi_mouth() {

    if (!this->is_state(st_in_yoshi_mouth)) {
        this->m_eating_player = 0;
        this->change_state(st_walk);
        return 0;
    }
    this->m_state_step = PLAYER_MOUTH_STEP_HIDDEN;
    this->m_state_timer = 90;
    this->m_opacity = 0;
    return 1;
}
#endif

/* Swallowed by a Yoshi player: unless one already holds this player, remember
 * the Yoshi and enter the in-Yoshi's-mouth state. */
int daPly_c::eaten_by_yoshi(daPly_c *yoshi) {
    if (m_eating_player != 0)
        return 0;
    m_eating_player = yoshi;
    set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_CONST(3), 0);
    m_state_step = PLAYER_MOUTH_STEP_EATEN;
    change_state(st_in_yoshi_mouth);
    return 1;
}

/* daYegg_c asks its player each frame: while the player is inside the egg (st_in_yoshi_mouth,
 * PLAYER_MOUTH_STEP_IN_EGG) and m_state_work is non-zero it returns 1 with a random 0..3 in *a (which tilt pair to use)
 * and m_state_work in *b (the tilt scale). */
int daPly_c::get_egg_wobble(unsigned char *a, unsigned char *b) {
    extern CourseRandom s_player_rng;

    if (this->is_state(st_in_yoshi_mouth) && this->m_state_step == PLAYER_MOUTH_STEP_IN_EGG && this->m_state_work != 0) {
        *a = ((unsigned)random_int_internal(&s_player_rng.value) >> 4) & 3;
        *b = this->m_state_work;
        return 1;
    }
    return 0;
}

/* 1 while the player is hidden in st_in_yoshi_mouth (PLAYER_MOUTH_STEP_HIDDEN), the stage hide_in_yoshi_mouth starts.
 * Asked by try_resume_mouthful. */
#if COOP_NOLS /* sm64ds-coop 1.4 (G7b): a puppet: hidden as its eater decided, till its truth shows it (w_g7b.inc).
   In Thumb: retail's room holds it */
#pragma thumb on
int daPly_c::is_hidden_in_yoshi_mouth() {
    int aid;
    if (is_state(st_in_yoshi_mouth) && m_state_step == PLAYER_MOUTH_STEP_HIDDEN)
        return 1;
    return coop_world_on() && coop_world_is_puppet(this) && (aid = coop_world_aid_of(this)) >= 0 &&
           g_coop_g7b_mouth[aid & 3].hide != 0;
}
#pragma thumb off
#else
int daPly_c::is_hidden_in_yoshi_mouth() {
    if (this->is_state(st_in_yoshi_mouth)) {
        if (this->m_state_step == PLAYER_MOUTH_STEP_HIDDEN)
            return 1;
    }
    return 0;
}
#endif

extern "C" {
extern daPly_c::MachineState st_in_yoshi_mouth;
}

int daPly_c::is_inside_egg() {

    if (this->is_state(st_in_yoshi_mouth)) {
        if (this->m_state_step == PLAYER_MOUTH_STEP_IN_EGG)
            return 1;
    }
    return 0;
}

/* Leaving the state Yoshi has you in: two body
 * collision bits are cleared and two markers set, then it returns 1.
 *
 * `return 1` is not decoration here. change_state calls m_cleanup FIRST, on the
 * state being left, and TESTS the result -- a 0 vetoes the transition. So this
 * handler's return value is what lets the player leave Yoshi's mouth at all.
 *
 * The flags cleared here are the body collider's own `flags` (dCc_c's),
 * reached through md_cc_ac_pos_c. Clearing 0x2000 and 0x2 in it is what a
 * cleanup of a carried state looks like; the collider is then re-enabled and
 * the player made fully opaque again.
 *
 * THE TWO CLEARS DO NOT MERGE. `*p &= ~0x2002` is one instruction shorter and
 * changes the size, so the ROM really does mask twice; measured, not assumed.
 * The `(long long)` round-trip the placeholder body carried was free, and is
 * gone.
 */
int daPly_c::st_in_yoshi_mouth_cleanup() {
    unsigned int *p = &md_cc_ac_pos_c.flags;
    *p &= ~0x2000;
    *p &= ~2;
    m_is_body_clsn_enabled = 1;
    m_opacity = PLAYER_OPACITY_MAX;
    return 1;
}

int daPly_c::st_in_yoshi_mouth_main() {
    switch (m_state_step) {
    case PLAYER_MOUTH_STEP_EATEN:
        break;
    case PLAYER_MOUTH_STEP_HIDDEN:
        {
        daPly_c *eating_player = m_eating_player;
        daPly_c *eater = eating_player;
        u32 t;
        int d;
        if (eating_player != 0 && eater->m_obj_in_mouth != this) {
            if ((this)->be_spit_out())
                return 1;
        }
            {
                int *p = &eater->m_pos.x;
                m_pos.x = p[0];
                m_pos.y = p[1];
                m_pos.z = p[2];
            }
            d = count_mash_inputs();
            t = eater->m_mouth_hold_timer;
            if (eater->m_is_no_control == 0 && eater->m_is_taking_damage == 0) {
                t = (u16)(t - d);
                m_state_phase += d;
                if ((s16)t < 0)
                    t = 0;
            }
            if (t <= 1 && m_state_phase >= 30) {
                FxVec3 res;
                FxVec3 addv;
                FxVec3 hv;
                addv.x = 0;
                addv.y = FX32_CONST(100);
                addv.z = FX32_CONST(100);
                vec3_rotate_y_and_translate(&res, &eater->m_pos, eater->m_angle.y, &addv);
                hv.x = res.x;
                hv.y = res.y;
                hv.z = res.z;
                eating_player->hurt(hv, 1, 0, 0, (eater->create_param + 1) & U8_MAX, 1);
                coop_player_fwd(eating_player, COOP_EV_ESCAPE);
                this->change_state(st_jump);
                eater->m_obj_in_mouth = 0;
                m_eating_player = 0;
                return 1;
            }
            eater->m_mouth_hold_timer = (s16)t;
            break;
        }
    case PLAYER_MOUTH_STEP_SPAT_OUT:
        if (m_state_timer == 0)
            md_cc_ac_pos_c.flags |= DCC_EGG;
        if (this->finished_anim()) {
            m_state_step = 3;
            m_hurt_damage = 1;
            this->change_state(st_hurt);
        }
        break;
    case PLAYER_MOUTH_STEP_IN_EGG: {
        int d = count_mash_inputs();
        m_state_timer -= (d << 2);
        m_state_work = d;
        if ((s16)m_state_timer <= 0) {
            m_state_timer = 0;
            m_opacity = PLAYER_OPACITY_MAX;
            this->change_state(st_small_launch_up);
        }
    } break;
    }
    advance_anims();
    return 1;
}

int daPly_c::st_in_yoshi_mouth_init() {
    unsigned int r3;

    release_held_and_mouth_objs(0);
    r3 = 0;
    m_state_work = (unsigned char)r3;
    m_state_phase = (unsigned char)r3;
    md_cc_ac_pos_c.flags |= 2u;
    m_is_body_clsn_enabled = (unsigned char)r3;
    return 1;
}

int daPly_c::add_to_held_obj_queue(dActor_c *val) {
    int i;
    dActor_c **arr;
    arr = m_held_obj_queue;
    for (i = 0; i < 5; i++) {
        if (arr[i] == 0) {
            arr[i] = val;
            return 1;
        }
    }
    return 0;
}

void daPly_c::spawn_egg() {
    Vector316 rot;
    FxVec3 pos;

    pos = m_pos;
    pos.x -= FX_MUL(FX_SinIdx((u16)m_angle.y >> 4), FX32_CONST(20));
    pos.y -= FX_MUL(FX_CosIdx((u16)m_angle.y >> 4), FX32_CONST(20));

    short rot_y = m_angle.y;
    rot.x = 0;
    rot.z = 0;
    rot.y = rot_y;

    daYegg_c *spawned = (daYegg_c *)dActor_c::spawn(da_ply_actor_yoshi_egg, m_egg_params << 4, pos, &rot, m_area_id, -1);
    spawned->m_player = this;
    add_to_held_obj_queue(spawned);
    m_egg_params = 0;
}

int daPly_c::st_swallow_main() {
    /* Raw on purpose: g_debug_settings (untyped arm9 .bss, 8 TUs) has no recovered layout. */
    extern int g_debug_settings[];
    dActor_c *mouth_obj;

    if (m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(3)) {
        reset_yoshi_mouth_anim();
    } else if (m_models.m_body_models[this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)]->will_hit_frame(7) != 0) {
        mouth_obj = m_obj_in_mouth;
        if (mouth_obj != 0) {
            if (is_player_actor(mouth_obj)) {
                mouth_obj->m_angle.x = m_angle.x;
                mouth_obj->m_angle.y = m_angle.y;
                mouth_obj->m_angle.z = m_angle.z;
                coop_player_fwd((daPly_c *)(void *)m_obj_in_mouth, COOP_EV_EGG);
                ((daPly_c *)(void *)m_obj_in_mouth)->turn_into_yoshi_egg();
                Audio::play_char_voice(0, NCS_SE_PT_YOSSY_EGG, m_cam_space_pos);
            } else {
                coop_world_egg(mouth_obj, *this);
                void *q = m_obj_in_mouth;
                if (((dActor_c *)q)->on_yoshi_try_eat() != 1 &&
                    (unsigned short)(m_state_flags & PLAYER_SF_FIRE_IN_MOUTH) == 0) {
                    unsigned char flag = 0;
                    if (is_actor_id(m_obj_in_mouth, da_ply_actor_block_s) ||
                        *(int *)((char *)g_debug_settings + DEBUG_SETTING_EGG_FLAG) != 0) {
                        flag |= 1;
                    }
                    m_egg_params |= (flag + 1);
                    spawn_egg();
                    Audio::play_char_voice(0, NCS_SE_PT_YOSSY_EGG, m_cam_space_pos);
                }
            }
        }
        m_obj_in_mouth = 0;
    }
    if (m_is_underwater != 0) {
        m_speed.y += get_water_idle_vert_speed();
    }
    if (this->finished_anim()) {
        if (m_is_underwater != 0) {
            this->change_state(st_swim);
        } else {
            this->change_state(st_walk);
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_swallow_init() {
    if (m_obj_in_mouth) {
        void *o = m_obj_in_mouth;
        if (((dActor_c *)o)->on_yoshi_try_eat() == 4) {
            disable_interaction();
        }
        if (is_player_actor(m_obj_in_mouth)) {
            this->change_state(st_yoshi_power);
            return 1;
        }
    }
    this->set_anim(PLAYER_ANIM_Y_LAY_EGG, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    return 1;
}

void daPly_c::register_egg_coin_count(unsigned int count, bool b2, bool b3) {
    m_egg_params = (count & EGG_PARAM_COUNT_MASK) << 2;
    if (b3)
        m_egg_params |= 0x40;
    if (b2)
        m_egg_params |= 0x80;
}

/* True when the object in Yoshi's mouth answers on_yoshi_try_eat() with 6, so the 0x400 button
 * swallows instead of the usual action. Used by check_air_cancels and the Fly and CeilingGrate
 * mains (pressed 0x400, otherwise st_ground_pound) and by st_shell_main and check_ground_cancels
 * (held 0x400, otherwise st_crouch). */
int daPly_c::has_swallowable_mouth_obj() {
    dActor_c *o = m_obj_in_mouth;
    if (o == 0)
        return 0;
    return o->on_yoshi_try_eat() == 6;
}

/* When m_mouth_hold_timer runs out: eats, lays an egg, breathes fire, swallows or spits, as the
 * mouthful allows. */
int daPly_c::release_mouthful() {
    if (m_mouth_hold_timer != 0)
        return 0;

    dActor_c *o = m_obj_in_mouth;
    if (o == 0) return 0;

    if (is_player_actor(o)) {
        if (m_is_no_control == 0 && m_is_taking_damage == 0) {
            change_state(st_yoshi_power);
            disable_interaction();
            return 1;
        }
        return 0;
    }

    if (!is_state(st_walk)) {
        if (!is_state(daPly_c::s_state_wait)) {
            if (!is_state(st_swim))
                return 0;
        }
    }

    o = m_obj_in_mouth;
    switch (o->on_yoshi_try_eat()) {
    case 2:
    case 4:
        player_turn_mouthful_into_egg(*this);
        break;
    case 5: {
        if (is_actor_id(m_obj_in_mouth, da_ply_actor_power_up_item)) {
            init_fire();
        }
        m_obj_in_mouth->on_turn_into_egg(*this);
        m_obj_in_mouth = 0;
        m_fire_breaths = 1;
        break;
    }
    case 3:
        change_state(st_yoshi_power);
        return 1;
    case 1:
    case 6:
        change_state(st_swallow);
        return 1;
    case 7:
        if (m_use_alt_body_model == 0) {
            m_obj_in_mouth->m_flags |= MFLAG_YOSHI_MOUTH_B;
            m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
            m_use_alt_body_model = 1;
        }
        return 1;
    }
    return 0;
}

/* st_yoshi_power_main: what the tongue hit (a wall, a player or an edible actor). */
int daPly_c::check_tongue_hit() {
    typedef int (*VFunc)(void*);
    s16 saved;
    dActor_c *other;
    u32 id;

    if (is_changing_cap()) {
        if (is_collecting_cap() != 0) return 0;
        if (this->m_hat_character != PLAYER_CHAR_YOSHI) return 0;
    }
    {
        u16 flag = (u16)(this->m_state_flags & PLAYER_SF_FIRE_IN_MOUTH);
        if (flag) return 0;
    }
    {
        s16 *p = &this->m_angle.y;
        s16 diff = *p - m_head_rot[1];
        saved = this->m_angle.y;
        *p = diff;
    }
    if (tongue_wall_probe() != 0) {
        end_tongue(2);
        this->m_angle.y = saved;
        return 1;
    }
    this->m_angle.y = saved;

    if (m_obj_in_mouth == 0) {
        id = this->m_attack_clsn.other_owner;
        if (id != 0) {
            other = dActor_c::find_with_id(id);
            if (other != 0 && other != this) {
                if (is_collecting_cap() == 0 && other->on_yoshi_try_eat() != 0) {
                    if (is_player_actor(other)) {
                        if (other->create_param == PLAYER_CHAR_YOSHI) {
                            if (try_swallow_player((daPly_c *)other) != 0)
                                return 1;
                        } else {
                            FxVec3 out;
                            Vector316 pos16;
                            FxVec3 rot_src;
                            s16 angle;
                            int idx;

                            angle = vec3_horz_angle(&other->m_pos, &m_pos);
                            idx = ((u16)angle >> 4) * 2;

                            pos16.x = FX_SinCosTable_[idx];
                            pos16.y = 0;
                            pos16.z = FX_SinCosTable_[idx + 1];

                            rot_src.x = 0;
                            rot_src.y = FX32_CONST(50);
                            rot_src.z = FX32_CONST(50);

                            vec3_rotate_y_and_translate(&out, &other->m_pos, angle, &rot_src);

                            coop_particle_new(0, PTCL_TONGUE_HIT_A, out.x, out.y, out.z,
                                                  (const Vector316f *)(&pos16), 0);
                            coop_particle_new(0, PTCL_TONGUE_HIT_B, out.x, out.y, out.z,
                                                  (const Vector316f *)(&pos16), 0);
                        }
                    } else {
                        int r;
                        if (take_into_mouth(other) != 0) {
                            r = other->on_yoshi_try_eat();
                            if (r == 4)
                                disable_interaction();
                            return 1;
                        }
                    }
                }
                if ((this->m_attack_clsn.hit_flags & 2) == 0) {
                    end_tongue(2);
                    Audio::play_char_voice(0, NCS_SE_PT_YOSSY_PACHIN, m_cam_space_pos);
                    return 1;
                }
            }
        }
    }
    set_tongue_attack_clsn();
    m_attack_clsn.clear();
    m_attack_clsn.refresh_frame();
    return 0;
}

/* Yoshi (this) tries to swallow another player that his attack hit (called from
 * check_tongue_hit for a player actor playing Yoshi): needs it vulnerable and nobody in
 * the mouth, then either swallows a spawned cap actor, OBJ_MARIO_CAP (when its m_character differs
 * from its create_param) or calls eaten_by_yoshi. */
#if COOP_NOLS /* sm64ds-coop 1.4 (G7b): the body is coop_g7b_swallow, below: a puppet, the base game's rule,
   its truth for its guard, its console eaten. In Thumb, in retail's room (G7b's share of ov002's slot) */
#pragma thumb on
int daPly_c::try_swallow_player(daPly_c *other) { return coop_g7b_swallow(this, other); }
/* the puppet's guard from its truth (coop_g7b_open), its half to its console (coop_g7b_fwd_t) */
extern "C" int coop_eat_refused(daPly_c *o); /* (coop_native/caps.inc: issue #19) */
extern "C" int coop_g7b_swallow(daPly_c *self, daPly_c *other) {
    int aid = coop_world_aid_of(other), pup = coop_world_on() && coop_world_is_puppet(other) && aid >= 0;
    struct CoopG7bMouth *m = &g_coop_g7b_mouth[aid & 3];
    if (pup ? !coop_g7b_open(other) || other->m_eating_player != 0 || (m->eat | m->hide) != 0
            : other->is_vulnerable() == 0)
        return 0;
    if (other->m_obj_in_mouth != 0 || coop_eat_refused(other))
        return 0;
    if (other->m_character != other->create_param) { /* its cap */
        FxVec3 v;
        dActor_c *sp;
        v.x = self->m_pos.x;
        v.y = self->m_pos.y + FX32_CONST(100);
        v.z = self->m_pos.z;
        sp = dActor_c::spawn(COOP_G7B_CAP_ACTOR, (other->create_param << 8) | 5, v, &self->m_angle, self->m_area_id, -1);
        if (sp == 0)
            return 0;
        self->take_into_mouth(sp);
        if (pup)
            coop_g7b_fwd_t(other, COOP_G7B_EV_CAP);
        else
            other->set_new_hat_character(self->m_character, 0, 0);
        self->disable_interaction();
        return 1;
    }
    if (pup)
        other->m_eating_player = self; /* (its state: its console's) */
    else if (other->eaten_by_yoshi(self) == 0)
        return 0;
    coop_g7b_fwd_t(other, COOP_EV_EATEN);
    self->m_obj_in_mouth = other;
    other->m_flags |= COOP_G7B_IN_MOUTH;
    self->end_tongue(1);
    self->disable_interaction();
    return 1;
}
#pragma thumb off
#else
int daPly_c::try_swallow_player(daPly_c *other) {
    FxVec3 v;
    int b;
    int y;
    dActor_c *sp;
    if (other->is_vulnerable() == 0 || has_obj_in_mouth(other) || coop_eat_refused(other)) /* sm64ds-coop: #19 */
        return 0;
    b = (other->m_character != other->create_param);
    if (b != 0) {
        v.x = m_pos.x;
        y = m_pos.y;
        v.y = y;
        v.z = m_pos.z;
        v.y = y + FX32_CONST(100);
        sp = dActor_c::spawn(da_ply_actor_obj_mario_cap, (other->create_param << 8) | 5, v, &m_angle, m_area_id, -1);
        if (sp != 0) {
            take_into_mouth(sp);
            other->set_new_hat_character(m_character, 0, 0);
            disable_interaction();
            return 1;
        }
    } else if (other->eaten_by_yoshi(this) != 0) {
        coop_player_fwd(other, COOP_EV_EATEN);
        m_obj_in_mouth = other;
        other->m_flags = other->m_flags | MFLAG_YOSHI_MOUTH_A;
        end_tongue(1);
        disable_interaction();
        return 1;
    }
    return 0;
}
#endif

/* The line hit is copied into a local dBgPi (its implicit copy
 * constructor) before the collider owner is looked up. */

int daPly_c::tongue_wall_probe() {
    Vector316f dir;
    FxVec3 ray_start;
    FxVec3 ray_end;
    dBgCh_Lin rl;
    dActor_c *actor;
    s16 ang;
    int idx;

    {
        u8 b = m_use_alt_body_model;
        int model;
        Mat4x3 *head_bones = m_models.m_head_models[(b << 2) + 3]->data.transforms;
        model = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        MTX_MultVec43(&head_bones->t, &m_models.m_body_models[model]->mat4x3, &ray_start);
        vec3_mul_scalar_in_place(&ray_start, FX32_CONST(8));
    }

    {
        u8 b2 = m_use_alt_body_model;
        Mat4x3 *m2i = &m_models.m_head_models[(b2 << 2) + 3]->data.transforms[3];
        int model2 = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        void *src_vec, *matrix, *dst_vec;
        matrix = m_models.m_body_models[model2];
        src_vec = &m2i->t;
        matrix = &((dExtAnmModel_c *)matrix)->mat4x3;
        dst_vec = &ray_end;
        MTX_MultVec43((FxVec3 *)src_vec, (Mat4x3 *)matrix, (FxVec3 *)dst_vec);
        vec3_mul_scalar_in_place(&ray_end, FX32_CONST(8));
    }

    rl.set_obj_and_line(ray_start, ray_end, this);

    if (rl.detect_clsn() == 0) {
        return 0;
    }

    dBgPi res(rl);
    actor = dActor_c::find_with_id(res.get_clsn_id());
    if (actor != 0 && is_actor_id(actor, da_ply_actor_block_s)) {
        return 0;
    }

    ::FxVec3 clsn_pos = rl.get_clsn_pos();
    m_tongue_hit_dist = VEC_Distance(&ray_start, &clsn_pos);
    FxVec3 normal;
    rl.surface.copy_normal_to(normal);
    ang = CoreLib::atan2(normal.x, normal.z);
    idx = (u16)ang >> 4;
    dir.x = FX_SinCosTable_[idx * 2];
    dir.y = 0;
    dir.z = FX_SinCosTable_[idx * 2 + 1];
    coop_particle_new(0, PTCL_TONGUE_HIT_A, clsn_pos.x, clsn_pos.y, clsn_pos.z, &dir, 0);
    coop_particle_new(0, PTCL_TONGUE_HIT_B, clsn_pos.x, clsn_pos.y, clsn_pos.z, &dir, 0);

    return 1;
}

/* Refuses actors with flags 0x60000; otherwise sets the Yoshi-mouth flag 0x20000 on the
 * actor, stores m_eating_player and m_obj_in_mouth and calls end_tongue(1). Called from
 * check_tongue_hit and try_swallow_player. */
int daPly_c::take_into_mouth(dActor_c *b) {
    if (is_flag_set(b, (MFLAG_YOSHI_MOUTH_A | MFLAG_YOSHI_MOUTH_B)))
        return 0;
    b->m_flags |= MFLAG_YOSHI_MOUTH_A;
    b->m_eating_player = this;
    m_obj_in_mouth = b;
    end_tongue(1);
    return 1;
}

dActor_c *daPly_c::find_eat_target() {
    dActor_c *a;
    dActor_c *best = 0;
    int best_ang = FIND_EAT_TARGET_ANGLE;
    a = next_after(best);
    if (a) {
        int thresh = best_ang;
        do {
            if (a != this) {
                if (a->on_yoshi_try_eat()) {
                    if (vec3_dist(&m_pos, &a->m_pos) < FX32_CONST(350)) {
                        int diff = (short)(this->m_angle.y - vec3_horz_angle(&m_pos, &a->m_pos));
                        int ad = diff < 0 ? -diff : diff;
                        if (ad <= thresh) {
                            int ad2 = diff < 0 ? (short)(-diff) : diff;
                            if (ad2 < best_ang) {
                                best_ang = diff;
                                best = a;
                            }
                        }
                    }
                }
            }
            a = next_after(a);
        } while (a);
    }
    if (best) {
        short v = vec3_vert_angle(&m_pos, &best->m_pos);
        this->m_head_rot[0] = 0;
        this->m_head_rot[1] = (short)best_ang;
        this->m_head_rot[2] = v;
        this->m_head_rot_mode = 1;
    }
    return best;
}

/* Zeroes m_obj_in_mouth and calls reset_yoshi_mouth_anim to reset head model 3's anim. Called from
 * daBmb_c::explode, daStar_c::behavior, st_yoshi_power_cleanup, st_yoshi_power_main,
 * st_crazed_crate_main and player_turn_mouthful_into_egg. */
void daPly_c::clear_mouth_object() {

    this->m_obj_in_mouth = 0;
    reset_yoshi_mouth_anim();
}

/* Puts Yoshi's mouth back to rest: clears m_use_alt_body_model and restarts head model 3's animation
 * from g_y_head_eat_animation_file at frame 0. Callers: clear_mouth_object, st_swallow_main,
 * st_yoshi_power_init and Cleanup, release_held_and_mouth_objs. */
void daPly_c::reset_yoshi_mouth_anim() {
    struct wfs_state {
        int w[2];
    };
    extern struct wfs_state g_y_head_eat_animation_file;
    this->m_use_alt_body_model = 0;
    ((dExtAnmModel_c *)m_models.m_head_models[3])
        ->set_anim((BCAFile *)((void *)g_y_head_eat_animation_file.w[1]), PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    ((dExtAnmModel_c *)m_models.m_head_models[3])->curr_frame = 0;
}

/* EatAnimPair's only member is an array. With named members, C++ copies each
 * table into arr[] member by member, and the arr base and the zero for
 * the stack argument take their registers in the other order (5 words
 * differ, measured); a copy of an array member is one block move, as C
 * made it. */

void daPly_c::end_tongue(int anim_idx) {
    extern struct EatAnimPair g_y_head_eat_animation_file;
    EatAnimPair slot[2];
    u32 shifted;
    u32 val;

    if (anim_idx != 2) {
        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        shifted = ((u32)anim.curr_frame << 4) >> 16;
        slot[0] = s_tongue_end_anims;
        slot[1] = s_tongue_end_head_anims;
        set_anim((int)slot[0].by_result[anim_idx], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);

        if (m_use_alt_body_model == 0) {
            SharedFileRef *file = (SharedFileRef *)slot[1].by_result[anim_idx];
            ((dExtAnmModel_c *)m_models.m_head_models[3])
                ->set_anim((BCAFile *)file->file_ptr, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }

        if (anim_idx == 1) {
            val = s_eat_success_start_frames[shifted];
            dExtFrameCtrl_c &body = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            val = (val << 16) >> 4;
            body.curr_frame = val;
            ((dExtAnmModel_c *)m_models.m_head_models[3])->curr_frame = val;
        }

        m_state_step = PLAYER_YOSHI_STEP_TONGUE_BACK;
        return;
    }

    set_anim(PLAYER_ANIM_Y_EAT, PLAYER_ANIM_FLAG_ONCE, -FX32_ONE, 0);
    ((dExtAnmModel_c *)m_models.m_head_models[3])
        ->set_anim((BCAFile *)g_y_head_eat_animation_file.by_result[1], PLAYER_ANIM_FLAG_ONCE, -FX32_ONE, 0);
    m_state_step = PLAYER_YOSHI_STEP_TONGUE_REWIND;
    m_state_timer = 10;
}

int daPly_c::st_yoshi_power_cleanup() {
    dActor_c *eaten = m_obj_in_mouth;
    if (eaten != 0) {
        if (is_being_eaten(eaten)) {
            eaten->m_flags &= ~(MFLAG_YOSHI_MOUTH_A | MFLAG_YOSHI_MOUTH_B | ACTOR_FLAG_SPAT_OUT);
            clear_mouth_object();
            return 1;
        }
        eaten->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
    }
    if (m_use_alt_body_model == 0) {
        if (m_obj_in_mouth != 0 && !is_player_actor(m_obj_in_mouth)) {
            release_mouthful();
        } else {
            clear_mouth_object();
        }
    } else {
        if (m_obj_in_mouth == 0 && m_fire_breaths == 0)
            reset_yoshi_mouth_anim();
    }
    return 1;
}

// State globals still have incompatible declarations across the legacy callers.
extern "C" {
/* Hurts Yoshi when the mouthful says so, otherwise turns it into an egg. */
void player_turn_mouthful_into_egg(daPly_c &player) {
    dActor_c *mouth_actor = player.m_obj_in_mouth;
    if (mouth_actor->on_yoshi_try_eat() == 2) {
        FxVec3 pos;
        pos.x = player.m_pos.x;
        pos.y = player.m_pos.y;
        pos.z = player.m_pos.z;
        player.hurt(pos, 1, FX32_CONST(12), 1, 0, 0);
        return;
    }
    player.clear_no_control();
    mouth_actor = player.m_obj_in_mouth;
    coop_world_egg(mouth_actor, player);
    if (player.is_state(st_yoshi_power)) {
        player.change_state(st_walk);
    }
    player.clear_mouth_object();
    Audio::play_char_voice(0, NCS_SE_PT_YOSSY_GOKUN, player.m_cam_space_pos);
}
}

/* Yoshi swallowing and spitting, per frame. m_state_step walks the sequence, and
 * most transitions are gated on the body model's dExtFrameCtrl_c reaching a specific
 * frame -- which is why get_body_model_id is re-fetched at each one rather than
 * hoisted; the original does that too.
 */
/* local extern: the call passes an untyped this, so it cannot use the header method. */
/* local extern: the call passes an untyped this, so it cannot use the header method. */

int daPly_c::st_yoshi_power_main() {
    extern int g_y_head_eat_out_animation_file[];
    Vector316f dir;
    FxVec3 joint_pos;
    FxVec3 pos;
    dActor_c *mouth_obj;
    dActor_c *dp;

    if (m_is_airborne == 0) {
        approach_linear(m_horz_speed, 0, FX32_ONE);
        this->play_landing_sound_once();
    }

    switch (m_state_step) {
    case PLAYER_YOSHI_STEP_TONGUE_OUT: {
        if (m_state_arg == 0) {
            u32 t4 = (((dExtAnmModel_c *)m_models.m_head_models[3])->curr_frame >> 12) << 16;
            dExtFrameCtrl_c &anim0 = *m_models.m_body_models[get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim0.curr_frame = t4 >> 4;
            m_state_arg = 1;
        }
        if (this->check_tongue_hit() != 0) {
            return 1;
        }
        if (this->finished_anim() != 0) {
            end_tongue(0);
        }
        break;
    }

    case PLAYER_YOSHI_STEP_TONGUE_BACK: {
        approach_linear2(m_head_rot[1], 0, DEG(2.8125));
        approach_linear2(m_head_rot[2], 0, DEG(2.8125));
        int flag = 1;
        m_head_rot_mode = flag;
        if (m_obj_in_mouth != 0) {
            int b = m_use_alt_body_model;
            Mat4x3 *t4 = &m_models.m_head_models[(b << 2) + 3]->data.transforms[3];
            if (m_obj_in_mouth != 0) {
                if (!(m_obj_in_mouth->m_flags & MFLAG_YOSHI_MOUTH_A))
                    flag = 0;
                if (flag != 0) {
                    int id1 = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
                    MTX_MultVec43(&t4->t, &m_models.m_body_models[id1]->mat4x3, &joint_pos);
                    vec3_mul_scalar_in_place(&joint_pos, FX32_CONST(8));
                    dp = m_obj_in_mouth;
                    dp->m_pos.x = joint_pos.x;
                    dp->m_pos.y = joint_pos.y;
                    dp->m_pos.z = joint_pos.z;
                }
            }
            int id2 = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
            if (m_models.m_body_models[id2]->will_hit_frame(YOSHI_EAT_OBJ_TO_BODY_FRAME) != 0) {
                FxVec3 *src = &m_pos;
                dp = m_obj_in_mouth;
                dp->m_pos.x = src->x;
                dp->m_pos.y = src->y;
                dp->m_pos.z = src->z;
                dActor_c *o = m_obj_in_mouth;
                if (is_player_actor(o)) {
                    o->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
                    coop_player_fwd((daPly_c *)m_obj_in_mouth, COOP_EV_HIDE);
                    if (((daPly_c *)m_obj_in_mouth)->hide_in_yoshi_mouth() == 0) {
                        clear_mouth_object();
                    }
                } else {
                    (o)->m_flags |= MFLAG_YOSHI_MOUTH_B;
                    m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
                    if (m_obj_in_mouth->on_yoshi_try_eat() == 4 || m_obj_in_mouth->on_yoshi_try_eat() == 2) {
                        m_state_step = PLAYER_YOSHI_STEP_SWALLOW;
                        int f2 = 1;
                        m_use_alt_body_model = f2;
                        m_state_timer = 8;
                        if (m_obj_in_mouth->actor_id_value != da_ply_actor_obj_mario_cap)
                            f2 = 0;
                        if (f2 != 0)
                            m_state_timer = 12;
                        m_unused_yoshi_power_flag = 1;
                        break;
                    }
                }
            } else {
                int id3 = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
                if (m_models.m_body_models[id3]->will_hit_frame(YOSHI_EAT_TRY_FRAME) != 0) {
                    m_use_alt_body_model = 1;
                    if (m_obj_in_mouth->on_yoshi_try_eat() == 5) {
                        if (is_actor_id(m_obj_in_mouth, da_ply_actor_power_up_item)) {
                            init_fire();
                        }
                        m_obj_in_mouth->on_turn_into_egg(*this);
                        m_obj_in_mouth = 0;
                        m_fire_breaths = 1;
                    }
                }
            }
        }
        if (this->finished_anim() != 0) {
            mouth_obj = m_obj_in_mouth;
            if (mouth_obj != 0) {
                if (mouth_obj->on_yoshi_try_eat() == 3) {
                    this->change_state(st_yoshi_power);
                    return 1;
                }
                if (try_enter_crazed_crate_state(m_obj_in_mouth) != 0) {
                    return 1;
                }
                m_mouth_hold_timer = 90;
            }
            if (m_is_airborne != 0) {
                this->change_state(st_fall);
            } else {
                this->change_state(st_walk);
            }
            return 1;
        }
        break;
    }

    case PLAYER_YOSHI_STEP_TONGUE_REWIND: {
        approach_linear2(m_head_rot[1], 0, DEG(2.8125));
        approach_linear2(m_head_rot[2], 0, DEG(2.8125));
        m_head_rot_mode = 1;
        if (m_state_timer != 0) {
            return 1;
        }
        dExtFrameCtrl_c &anim4 = *m_models.m_body_models[get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        if ((unsigned short)(anim4.curr_frame >> 12) == 0) {
            if (m_is_airborne != 0) {
                this->change_state(st_fall);
            } else {
                this->change_state(st_walk);
            }
            return 1;
        }
        break;
    }

    case PLAYER_YOSHI_STEP_SWALLOW:
        if (m_state_timer == 0) {
            if (m_obj_in_mouth == 0) {
            swim_or_walk: /* (the spit's end too: sm64ds-coop) */
                if (m_is_underwater != 0) {
                    this->change_state(st_swim);
                } else {
                    this->change_state(st_walk);
                }
            } else {
                player_turn_mouthful_into_egg(*this);
            }
            return 1;
        }
        break;

    case PLAYER_YOSHI_STEP_SPIT: {
        int id5 = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id5]->will_hit_frame(3) != 0) {
            int z = 0;
            m_use_alt_body_model = z;
            if (m_use_alt_body_model == 0) {
                dExtFrameCtrl_c &anim6 =
                    *m_models.m_body_models[get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, z)];
                /* The u16 start_frame takes the whole frame, curr_frame >> 12;
                   its narrowing folds into the ROM's lsl #4 / lsr #16. */
                ((dExtAnmModel_c *)m_models.m_head_models[3])
                    ->set_anim((BCAFile *)g_y_head_eat_out_animation_file[1], PLAYER_ANIM_FLAG_ONCE, FX32_ONE,
                              anim6.curr_frame >> 12);
            }
        }
        int id7 = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[id7]->will_hit_frame(4) != 0) {
            mouth_obj = m_obj_in_mouth;
            if (mouth_obj != 0) {
                if (is_player_actor(mouth_obj)) {
                    coop_player_fwd((daPly_c *)mouth_obj, COOP_EV_SPIT);
                    ((daPly_c *)mouth_obj)->be_spit_out();
                    m_state_flags &= ~2;
                } else {
                    (mouth_obj)->m_flags |= ACTOR_FLAG_SPAT_OUT;
                    m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_B;
                }
            }
            m_obj_in_mouth = 0;
            Audio::play_char_voice(0, NCS_SE_PT_YOSSY_HAKU, m_cam_space_pos);
        }
        /* sm64ds-coop (Discord, 27/12): retail's st_walk here, in the water too, stood a Yoshi that spat a player
           out on the moat's floor (st_walk_init clears m_is_underwater, and 300 under the surface the ground probe
           sees no water). The swallow's end instead: back to the swim under water. */
        if (this->finished_anim() != 0)
            goto swim_or_walk;
        break;
    }

    case PLAYER_YOSHI_STEP_BREATHE_FIRE: {
        if (m_state_timer != 0) {
            dExtFrameCtrl_c &anim8 = *m_models.m_body_models[get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            if (((unsigned int)(anim8.curr_frame << 4) >> 16) >= 4) {
                int i2 = ((u16)m_angle.y >> 4) * 2;
                const short *tbl = FX_SinCosTable_;
                int zv = m_pos.z + (int)(((((long long)tbl[i2 + 1]) << 18) + FX32_CONST(0.5)) >> 12);
                int yv = m_pos.y + FX32_CONST(55);
                pos.x = m_pos.x + (int)(((((long long)tbl[i2]) << 18) + FX32_CONST(0.5)) >> 12);
                pos.z = zv;
                pos.y = yv;
                dir.x = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2];
                dir.y = 0;
                dir.z = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2 + 1];
                m_particle1 = coop_particle_new(m_particle1, PTCL_YOSHI_FIRE_A, pos.x, pos.y, pos.z,
                                                   &dir, 0);
                m_particle2 = coop_particle_new(m_particle2, PTCL_YOSHI_FIRE_B, pos.x, pos.y, pos.z,
                                                   &dir, 0);
                (this)->set_fire_breath_attack_clsn();
                m_attack_clsn.clear();
                m_attack_clsn.refresh_frame();
                if (m_state_timer == 1 && m_fire_breaths == 0) {
                    m_use_alt_body_model = 0;
                    dExtFrameCtrl_c &anim9 =
                        *m_models.m_body_models[get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
                    ((dExtAnmModel_c *)m_models.m_head_models[3])
                        ->set_anim((BCAFile *)g_y_head_eat_out_animation_file[1], PLAYER_ANIM_FLAG_ONCE, FX32_ONE,
                                  anim9.curr_frame >> 12);
                }
                return 1;
            }
        }
        if (this->finished_anim() != 0) {
            this->change_state(st_walk);
            return 1;
        }
        break;
    }

    case PLAYER_YOSHI_STEP_THROW_EGG: {
        dActor_c *p = m_held_obj;
        if (p != 0) {
            approach_angle(&m_angle.y, p->m_angle.y, 4, DEG(45), 16);
        }
        m_prev_angle.y = m_angle.y;
        int body_model = this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0);
        if (m_models.m_body_models[body_model]->will_hit_frame(6) != 0) {
            this->throw_held_obj();
            Audio::play_char_voice(0, NCS_SE_PT_YOSSY_THROW_EGG, m_cam_space_pos);
            break;
        }
        if (this->finished_anim() != 0) {
            this->change_state(st_walk);
            return 1;
        }
        break;
    }

    default:
        break;
    }

    advance_anims();
    if (m_use_alt_body_model == 0 && m_state_step != PLAYER_YOSHI_STEP_THROW_EGG) {
        ((dExtAnmModel_c *)m_models.m_head_models[3])->advance();
    }
    return 1;
}

int daPly_c::st_yoshi_power_init() {
    m_state_flags |= PLAYER_SF_NO_WALL_SLIDE;
    m_unused_yoshi_power_flag = 0;
    m_egg_params = 0;
    if (m_fire_timer != 0) {
        m_fire_breaths = 2;
    }
    if (m_horz_speed >= FX32_CONST(28)) {
        m_horz_speed = FX32_CONST(28);
    }
    if (m_held_obj_queue[0] == 0) {
        if (m_fire_breaths != 0) {
            this->set_anim(PLAYER_ANIM_Y_EAT_OUT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_YOSHI_STEP_BREATHE_FIRE;
            m_state_timer = 30;
            m_fire_breaths -= 1;
            Audio::play_char_voice(0, NCS_SE_PT_YOSSY_FIRE, m_cam_space_pos);
        } else if (m_obj_in_mouth == 0) {
            this->set_anim(PLAYER_ANIM_Y_EAT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            if (m_use_alt_body_model != 0) {
                reset_yoshi_mouth_anim();
            }
            m_state_step = PLAYER_YOSHI_STEP_TONGUE_OUT;
            m_state_arg = 0;
            m_attack_clsn.clear();
            find_eat_target();
            Audio::play_char_voice(0, NCS_SE_PT_YOSSY_PERON, m_cam_space_pos);
        } else {
            this->set_anim(PLAYER_ANIM_Y_EAT_OUT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = PLAYER_YOSHI_STEP_SPIT;
        }
    } else {
        int i;
        this->set_anim(PLAYER_ANIM_CARRY_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_state_step = PLAYER_YOSHI_STEP_THROW_EGG;
        m_held_obj = m_held_obj_queue[0];
        m_held_obj->m_flags |= ACTOR_FLAG_HELD;
        ((daYegg_c *)m_held_obj)->change_yegg_state(1);
        m_held_obj_queue[0] = 0;
        for (i = 1; i < 5; i++) {
            dActor_c **p = m_held_obj_queue;
            dActor_c *v = p[i];
            if (v != 0) {
                (p + i)[-1] = v;
                m_held_obj_queue[i] = 0;
            }
        }
    }
    return 1;
}

void daPly_c::end_fire() {
    if (m_is_fire != 1)
        return;
    m_fire_timer = 0;
    m_is_fire = 0;
    m_fire_breaths = 0;
    m_use_alt_body_model = 0;
    end_powerup_music(NCS_BGM_FIRE);
}

void daPly_c::init_fire() {
    end_all_powerups();
    m_fire_timer = 600;
    start_powerup_music(NCS_BGM_FIRE);
    start_event(5);
    m_is_fire = 1;
}

/* Per-frame fire check of Behavior, only for character 3 (any other clears m_state_flags bit
 * 0x1000): when that bit is set outside st_yoshi_power, st_swallow and no-control it runs
 * init_fire, sets m_fire_breaths to 1, clears the held queue and switches to the alternate body
 * model. */
void daPly_c::try_become_fire_yoshi() {
    if (create_param != PLAYER_CHAR_YOSHI) {
        m_state_flags &= ~PLAYER_SF_FIRE_IN_MOUTH;
        return;
    }
    if (is_state(st_yoshi_power))
        return;
    if (is_state(st_swallow))
        return;
    if (m_is_no_control != 0)
        return;
    if ((u16)(m_state_flags & PLAYER_SF_FIRE_IN_MOUTH) == 0)
        return;
    init_fire();
    m_fire_breaths = 1;
    clear_held_obj_queue();
    m_state_flags &= ~PLAYER_SF_FIRE_IN_MOUTH;
    m_use_alt_body_model = 1;
}

extern "C" {
extern daPly_c::MachineState st_swallow;
}

void daPly_c::init_fire_yoshi() {

    u16 *p = &this->m_state_flags;
    *p |= PLAYER_SF_FIRE_IN_MOUTH;
    if (m_obj_in_mouth == 0)
        return;
    this->change_state(st_swallow);
}

int daPly_c::st_dizzy_stars_cleanup() {

    m_flags &= ~ACTOR_FLAG_GRABBABLE;
    return 1;
}

/* the walk state */
int daPly_c::st_dizzy_stars_main() {

    update_dizzy_stars();
    /* Read SIGNED on purpose. m_state_timer is u16 and every other user treats
       it that way, but this test is `> 0` against a signed short, which is a
       bgt rather than a bhi. Spelling it unsigned changes the instruction. */
    if ((s16)m_state_timer > 0)
        return 1;
    this->change_state(st_walk);
    return 1;
}

int daPly_c::st_dizzy_stars_init() {
    m_state_timer = 300;
    m_flags |= ACTOR_FLAG_GRABBABLE;
    return 1;
}

#if COOP_NOLS /* sm64ds-coop: no lockstep: a puppet never is (mods/extra/coop_world/cc.inc) */
extern "C" int coop_ply_vulnerable(daPly_c *p);
asm int daPly_c::is_vulnerable() {
    b coop_ply_vulnerable
}
#else
int daPly_c::is_vulnerable() {
    if (m_invincible_timer != 0)
        return 0;
    if (m_is_mega != 0)
        return 0;
    if (m_cap_flags != 0)
        return 0;
    if (m_is_vanish != 0)
        return 0;
    if (m_is_taking_damage != 0 || m_is_no_control != 0)
        return 0;
    return 1;
}
#endif

/* Hit by another player's attack: a clash, or hurt and knocked back by
 * s_player_vs_player_knockback. */
int daPly_c::take_player_attack(daPly_c *other, unsigned int flags) {

    {
        int r = is_vulnerable();
        if (!r) return r;
    }

    {
        unsigned char t = other->m_attack_clashed;
        if (t) return t;
    }

    if (is_open_to_attack_from(other) == 0) {
        unsigned int m = md_cc_ac_pos_c.hit_flags & (DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK);
        if (m == 0) return m;

        {
            int r = clash_attacks(other, this);
            if (r != 0) {
                r = 1;
                other->m_attack_clashed = r;
                m_attack_clashed = r;
            }
            return r;
        }
    }

    {
        int flag = flags & (DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK);
        if (flag != 0) {
            m_is_airborne = 1;
            m_land_sound_played = 0;
        }
        {
            FxVec3 out, tr, v, cp;
            int *p = &other->m_pos.x;
            v.x = p[0];
            v.y = p[1];
            v.z = p[2];
            {
                int hr = hurt(v, 1, 0, 0, (other->create_param + 1) & U8_MAX, 1);
                if (!hr) return hr;
            }
            tr.x = 0;
            tr.y = FX32_CONST(80);
            tr.z = FX32_CONST(100);
            vec3_rotate_y_and_translate(&out, &m_pos, m_angle.y, &tr);
            cp.x = out.x;
            cp.y = out.y;
            cp.z = out.z;
            spawn_attack_hit_effect(&cp);
        }
        play_landing_sound(flags);
        {
            unsigned char is_metal = m_is_metal;
            unsigned short idx = (unsigned short)(create_param + (other->create_param << 2));
            int knockback_speed;
            if (is_metal != 0) idx = 17;
            knockback_speed = s_player_vs_player_knockback[idx] << 3;
            m_horz_speed = knockback_speed;
            m_is_airborne = 1;
            m_land_sound_played = 0;
            if (flag != 0) {
                m_speed.y = knockback_speed + FX32_CONST(32);
                {
                    int *hp = (int *)(int)(&m_horz_speed);
                    int half = *hp >> 1;
                    *hp = half;
                    return half;
                }
            }
            m_speed.y = FX32_CONST(24);
            return FX32_CONST(24);
        }
    }
}

/* Returns 0 only while this player's punch or kick guards the side facing the attacker. */
int daPly_c::is_open_to_attack_from(dActor_c *o) {
    if (is_state(st_punch_kick)) {
        int j = (m_punch_kick_step << 1) & U8_MAX;
        dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        int v = anim.curr_frame;
        int k = (unsigned short)(v >> 12);
        if (k < s_punch_kick_guard_frames[j] || k > s_punch_kick_guard_frames[j + 1])
            return 1;
        if (angle_delta(vec3_horz_angle(&m_pos, &o->m_pos), m_angle.y) < DEG(90))
            return 0;
    }
    return 1;
}

/* A dizzy or hurt player touched by Wario's grab gets carried. */
int daPly_c::try_grabbed_by_wario(daPly_c *arg, int flags) {
    if ((flags & DCC_GRAB) && arg->create_param == PLAYER_CHAR_WARIO &&
        (this->is_state(st_dizzy_stars) ||
         (this->is_state(st_hurt) && this->m_state_timer != 0)) &&
        arg->try_grab(*this)) {
        (this)->grabbed_by(arg);
        return 1;
    }
    return 0;
}

/* Behavior: player against player (attacks, Wario's grab, head bounces).
 * sm64ds-coop 1.4 (G7b): the body is coop_g7b_contact, below: a puppet's attack is its console's (a
 * PHIT) and plays here with no damage (coop_g7b_take); a stomp is the stomper's console's
 * (coop_g7b_stomps, w_g7b.inc). In Thumb in retail's room (G7b's share of ov002's slot), with the base
 * game's body alone (no session, or another kind of player), and Wario's grab on our player. */
#if COOP_NOLS
#pragma thumb on
int daPly_c::update_player_contact() { return coop_g7b_contact(this); }
/* our player takes a puppet's attack (its PHIT, coop_g7b_contact): the attacker's puppet put where it
 * was there (its PPOSE), the base game's take_player_attack with no damage; a clash's half to its
 * console, a hit's sparks to the others */
static void coop_g7b_take(daPly_c *me, daPly_c *by, int aid, u32 flags) { /* (C++: its raw extern below as the others') */
    extern char g_debug_settings[]; /* (raw, as above: no layout of it here) */
    CoopG7bPose *ps = &g_coop_g7b_pose[aid & 3];
    s32 kx = by->m_pos.x, kz = by->m_pos.z, kh = by->m_horz_speed;
    s16 ka = by->m_angle.y;
    Vector316 kp = by->m_prev_angle;
    u8 kc = by->m_attack_clashed, was = me->m_attack_clashed;
    daPly_c::MachineState *st = me->m_state;
    int *nd = (int *)(g_debug_settings + COOP_G7B_NO_DAMAGE);
    int nd0 = *nd;
    by->m_attack_clashed = 0; /* (a puppet's own is never set back here) */
    if (ps->ttl != 0) {
        coop_g7b_at_put(by, me, &ps->at);
        by->m_attack_clashed = ps->clashed;
        ps->ttl = 0;
    }
    *nd = 1;
    me->take_player_attack(by, flags);
    *nd = nd0;
    if (me->m_attack_clashed != 0 && was == 0) { /* a clash: its half to its console */
        CoopWorldEv e;
        coop_g7b_ev(COOP_G7B_ACT_PCLASH, (u16)aid, &e);
        u16 an = (u16)vec3_horz_angle(&by->m_pos, &me->m_pos);
        e.arg[2] = (u8)an;
        e.arg[3] = (u8)(an >> 8);
        coop_world_send(&e);
        G7ST(10);
    } else if (me->m_state == st || (me->m_state != &st_hurt && me->m_state != &st_hurt_water)) {
        G7ST(18);
    } else {
        CoopWorldEv e;
        coop_g7b_ev(COOP_G7B_ACT_PFX, (u16)coop_world_me(), &e);
        e.arg[2] = (u8)me->m_angle.y;
        e.arg[3] = (u8)((u16)me->m_angle.y >> 8);
        e.arg[4] = (u8)flags;
        e.arg[5] = (u8)(flags >> 8);
        e.arg[6] = (u8)(flags >> 16);
        coop_world_send(&e);
        G7ST(7);
    }
    by->m_pos.x = kx;
    by->m_pos.z = kz;
    by->m_angle.y = ka;
    by->m_horz_speed = kh;
    by->m_prev_angle = kp;
    by->m_attack_clashed = kc;
}
/* update_player_contact's body: a puppet's marks on our player are its console's attacks (PHIT),
 * played here (coop_g7b_take); its body on ours decides nothing here (a stomp: the stomper's) */
extern "C" int coop_g7b_contact(daPly_c *self) {
    daPly_c *other;
    u32 flags;
    int aid;
    if (coop_world_on() && self == g_players[0])
        coop_g7b_mouths();
    if (self->m_eating_player != 0 || self->m_is_body_clsn_enabled == 0)
        return 0;
    if (self->md_cc_ac_pos_c.other_owner == 0)
        return 0;
    other = (daPly_c *)dActor_c::find_with_id(self->md_cc_ac_pos_c.other_owner);
    if (other == 0 || other == self || other->actor_id_value != PROFILE_PLAYER)
        return 0;
    if (!coop_world_on() || self != g_players[0] || !coop_world_is_puppet(other) || (aid = coop_world_aid_of(other)) < 0)
        return coop_g7b_contact_retail(self, other);
    G7ST(16);
    flags = self->md_cc_ac_pos_c.hit_flags & COOP_G7B_PATK;
    if ((flags & DCC_GRAB) && coop_g7b_grab(self, other, aid))
        return 0;
    flags &= ~DCC_GRAB;
    if (flags != 0) {
        G7ST(17);
        coop_g7b_take(self, other, aid, flags);
    }
    return 1;
}
extern "C" int coop_g7b_contact_retail(daPly_c *self, daPly_c *other) {
    u32 flags = self->md_cc_ac_pos_c.hit_flags & PLAYER_ATTACK_HIT_MASK;
    if (flags != 0) {
        if (self->try_grabbed_by_wario(other, flags) == 1)
            return 0;
        if (flags & ~DCC_GRAB)
            self->take_player_attack(other, flags & ~DCC_GRAB);
        return 1;
    }
    if (self->m_is_no_control != 0)
        return 0;
    if (coop_g7b_jumped_retail(self, &self->md_cc_ac_pos_c, other)) {
        if (other->is_in_air() == 0)
            return 0;
        if (coop_player_bounce(other) != 0)
            coop_g7b_pressed(self, 1);
    }
    return 1;
}
/* Wario's grab (its PHIT, w a puppet) on our player: the base game's try_grabbed_by_wario with our
 * state as it is here; the puppet holds us here, its console is told (COOP_G7B_ACT_GRAB) */
extern "C" int coop_g7b_grab(daPly_c *me, daPly_c *w, int aid) {
    CoopWorldEv e;
    if (w->create_param != PLAYER_CHAR_WARIO || w->m_held_obj != 0 || (me->m_flags & ACTOR_FLAG_GRABBABLE) == 0 ||
        !(me->is_state(st_dizzy_stars) || (me->is_state(st_hurt) && me->m_state_timer != 0)) || me->grabbed_by(w) == 0)
        return 0;
    w->m_held_obj = me;
    me->m_flags = (me->m_flags & ~(ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED)) | ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED;
    coop_g7b_ev(COOP_G7B_ACT_GRAB, (u16)aid, &e);
    coop_world_send(&e);
    G7ST(24);
    return 1;
}
#pragma thumb off
#else
int daPly_c::update_player_contact() {
    daPly_c *other;
    u32 flags;
    u32 f2;
    FxVec3 p;
    s32 x;
    s32 y;
    s32 z;

    if (m_eating_player != 0 || m_is_body_clsn_enabled == 0)
        return 0;
    if (md_cc_ac_pos_c.other_owner == 0)
        return 0;
    other = (daPly_c *)dActor_c::find_with_id(md_cc_ac_pos_c.other_owner);
    if (other == 0 || other == this)
        return 0;
    if (!is_player_actor(other))
        return 0;

    flags = md_cc_ac_pos_c.hit_flags & PLAYER_ATTACK_HIT_MASK;
    if (flags != 0) {
        if ((this)->try_grabbed_by_wario(other, flags) == 1)
            return 0;
        f2 = flags & ~DCC_GRAB;
        if (f2 != 0)
            take_player_attack(other, f2);
    } else {
        if (m_is_no_control != 0)
            return 0;
        if (jumped_on_by_player(md_cc_ac_pos_c, *other) != 0) {
            if (other->is_in_air() == 0)
                return 0;
            if (coop_player_bounce(other) != 0) {
                start_scale_anim(0);
                x = m_pos.x;
                y = m_pos.y + FX32_CONST(130);
                z = m_pos.z;
                p.x = x;
                p.y = y;
                p.z = z;
                coop_particle_simple(PTCL_LANDING_DUST, p.x, p.y, p.z);
                Audio::play_bank0(NCS_SE_PT_PRESSED_PLAYER, m_cam_space_pos);
                Audio::play_char_voice(m_character, NCS_SE_VO_PRESSED, m_cam_space_pos);
            }
        }
    }
    return 1;
}
#endif

// Set bit 0x20 in m_state_flags. d_bg_actor.cpp calls it when a ray from the player
// hits a level object.
void daPly_c::mark_hit_level_object() {
    this->m_state_flags |= PLAYER_SF_HIT_LEVEL_OBJECT;
}

/* update_punch_kick_attack: a clash with another player's attack, or the hit effect. */
void daPly_c::handle_attack_hit() {
    daPly_c *other = (daPly_c *)dActor_c::find_with_id(m_attack_clsn.other_owner);
    if (other == 0)
        return;
    {
        if (is_player_actor(other)) {
            if (other->m_player_no <= m_player_no)
                return;
            if ((m_attack_clsn.hit_flags & (DCC_PUNCH | DCC_KICK | DCC_BREAKDANCE | DCC_SLIDE_KICK)) == 0)
                return;
            if (clash_attacks(this, other) != 0) {
                other->m_attack_clashed = 1;
                m_attack_clashed = 1;
            }
            return;
        }
    }
    {
        FxVec3 out;
        FxVec3 tr;
        FxVec3 cp;
        tr.x = 0;
        tr.y = FX32_CONST(80);
        tr.z = FX32_CONST(100);
        vec3_rotate_y_and_translate(&out, &m_pos, m_angle.y, &tr);
        cp = out;
        spawn_attack_hit_effect(&cp);
    }
}

// FxVec3's declared destructor keeps the particle-spawn vector on the stack (no SROA)

int daPly_c::clash_attacks(daPly_c *enemy, daPly_c *v1) {
    FxVec3 p;
    FxVec3 sum;
    FxVec3 asr;
    if (is_player_actor(v1)) {
        s16 ang = vec3_horz_angle(&(enemy)->m_pos, &(v1)->m_pos);
        if (angle_delta(ang, (enemy)->m_angle.y) >= DEG(90))
            return 0;
        (enemy)->m_horz_speed = FX32_CONST(10);
        (v1)->m_horz_speed = FX32_CONST(10);
        (enemy)->m_prev_angle.x = 0;
        (enemy)->m_prev_angle.y = ang + DEG(180);
        (enemy)->m_prev_angle.z = 0;
        (v1)->m_prev_angle.x = 0;
        (v1)->m_prev_angle.y = ang;
        (v1)->m_prev_angle.z = 0;
        vec3_add(&sum, &(enemy)->m_pos, &(v1)->m_pos);
        vec3_asr(&asr, &sum, 1);
        p.x = asr.x;
        p.y = asr.y;
        p.z = asr.z;
        p.y += FX32_CONST(80);
        coop_particle_simple(PTCL_ATTACK_CLASH_A, p.x, p.y, p.z);
        coop_particle_simple(PTCL_ATTACK_CLASH_B, p.x, p.y, p.z);
        enemy->m_attack_clashed = 1;
        v1->m_attack_clashed = 1;
        return 1;
    }
    return 0;
}

void daPly_c::update_punch_kick_attack(int which) {
    int flag = 1;
    u32 i2 = (u8)(which << 1);
    dExtAnmModel_c *model;
    int frame;

    dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    frame = (u16)(anim.curr_frame >> 12);
    if (frame < s_punch_kick_hit_frames[i2] || frame > s_punch_kick_hit_frames[i2 + 1]) {
        flag = 0;
        m_attack_clsn.clear();
    }

    if (m_attack_clashed != 0)
        return;

    switch (which) {
    case 0:
        set_first_punch_attack_clsn();
        break;
    case 1:
        set_second_punch_attack_clsn();
        break;
    case 2:
        set_kick_attack_clsn();
        break;
    case 3:
        set_sweep_kick_attack_clsn();
        break;
    }

    if (m_attack_clsn.other_owner != 0) {
        m_horz_speed = FX32_CONST(10);
        m_prev_angle.y = m_angle.y + DEG(180);
        handle_attack_hit();
    }

    m_attack_clsn.clear();
    if (flag == 1)
        m_attack_clsn.refresh_frame();

    model = m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (!model->will_hit_frame(s_punch_kick_hit_frames[i2]))
        return;

    switch (which) {
    case 0:
    case 1:
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_front_attacked2(this);
        break;
    case 2:
    case 3:
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_front_kicked(this);
        break;
    }

    {
        u16 t = m_state_flags & PLAYER_SF_HIT_LEVEL_OBJECT;
        if (t == 0)
            return;
    }

    m_state_flags &= ~PLAYER_SF_HIT_LEVEL_OBJECT;
    Audio::play_bank0(NCS_SE_PT_ENEMY_HIT, m_cam_space_pos);

    {
        u16 ang = m_angle.y;
        dBgCh_Lin ray;
        FxVec3 v1;
        FxVec3 v2;
        FxVec3 normal;
        int idx;

        idx = ang >> 4;
        v1.x = m_pos.x;
        v1.y = m_pos.y;
        v1.z = m_pos.z;
        v1.y += FX32_CONST(50);
        v2.x = v1.x;
        v2.y = v1.y;
        v2.z = v1.z;
        v2.x += FX_SinCosTable_[idx * 2] * 100;
        v2.z += FX_SinCosTable_[idx * 2 + 1] * 100;
        ray.set_obj_and_line(v1, v2, this);
        if (ray.detect_clsn()) {
            ray.surface.copy_normal_to(normal);
            if (normal.y == 0) {
                m_horz_speed = FX32_CONST(10);
                m_prev_angle.y = m_angle.y + DEG(180);
                ::FxVec3 clsn_pos = ray.get_clsn_pos();
                spawn_attack_hit_effect(&clsn_pos);
            }
        }
    }
}

void daPly_c::spawn_attack_hit_effect(FxVec3 *pos) {
    struct Callback;
    Vector316 vec;

    vec.x = FX_SinCosTable_[((unsigned short)(short)(m_angle.y + DEG(180)) >> 4) * 2];
    vec.y = 0;
    vec.z = FX_SinCosTable_[(((unsigned short)(short)(m_angle.y + DEG(180)) >> 4) * 2) + 1];

    if (create_param != 2) {
        coop_particle_new(0, PTCL_ATTACK_HIT_A, pos->x, pos->y, pos->z,
                              (const Vector316f *)(&vec), 0);
        coop_particle_new(0, PTCL_ATTACK_HIT_B, pos->x, pos->y, pos->z, 0, 0);
    } else {
        coop_particle_new(0, PTCL_WARIO_ATTACK_HIT_A, pos->x, pos->y, pos->z,
                              (const Vector316f *)(&vec), 0);
        coop_particle_new(0, PTCL_WARIO_ATTACK_HIT_B, pos->x, pos->y, pos->z,
                              (const Vector316f *)(&vec), 0);
        coop_particle_new(0, PTCL_WARIO_ATTACK_HIT_C, pos->x, pos->y, pos->z, 0, 0);
    }
}

int daPly_c::hurt(const FxVec3 &a, u32 b, fx32 dmg, u8 scale_by_char, u8 effect_source, u8 spawnParticles) {
    s16 ang;
    dActor_c *eaten;
    int has_cap;

    if (is_vulnerable() == 0) {
        return 0;
    }

    if (effect_source != 0) {
        if ((int)b < 2) {
            b += 2;
        }
    }

    has_cap = this->has_no_cap();
    if (has_cap == 0 && this->m_character != this->create_param && this->m_is_metal == 0 && b != 0) {
        Audio::play_char_voice(this->m_character, NCS_SE_VO_DAMAGE_CHG, this->m_cam_space_pos);
    } else {
        int t = 0;
        if ((int)b > 1) t = 1;
        play_hurt_voice(t);
    }

    if (this->m_is_metal != 0) {
        b = 0;
    }
    eaten = this->m_obj_in_mouth;
    if (eaten != 0) {
        if (is_player_actor(eaten)) {
            coop_player_fwd((daPly_c *)eaten, COOP_EV_SPIT);
            ((daPly_c *)eaten)->be_spit_out();
            this->m_state_flags &= ~2;
        }
        this->m_use_alt_body_model = 0;
        {
            this->m_obj_in_mouth->m_flags |= ACTOR_FLAG_SPAT_OUT;
        }
        {
            this->m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_B;
        }
        {
            this->m_obj_in_mouth->m_flags &= ~MFLAG_YOSHI_MOUTH_A;
        }
        this->m_obj_in_mouth = 0;
    }

    this->m_state_step = 0;

    if (b != 0) {
        int neq = 0;
        if (this->m_character != this->create_param)
            neq = 1;
        if (neq)
            this->m_state_step = 2;
    }
    if ((int)b > 1) {
        this->m_state_step = 2;
    }
    if (this->m_is_airborne != 0) {
        this->m_state_step = 4;
    }

    ang = vec3_horz_angle(&this->m_pos, &a);
    if (angle_delta(this->m_angle.y, ang) > DEG(90)) {
        this->m_state_step += 1;
    }
    this->m_prev_angle.y = ang + DEG(180);
    if (this->m_state_step & 1) {
        this->m_angle.y = this->m_prev_angle.y;
    } else {
        this->m_angle.y = ang;
    }

    if (scale_by_char == 1) {
        u16 tv = s_character_damage_percents[this->create_param];
        dmg = (dmg * tv) / 100;
    }
    this->m_horz_speed = dmg;

    if (effect_source != 0) {
        u8 t = effect_source - 1;
        this->m_state_step |= HURT_SOURCE_EFFECT;
        this->m_state_work = t;
    }

    this->m_attack_clsn.unlink();
    this->m_hurt_damage = b;

    if (this->m_is_underwater == 0) {
        if (this->m_hurt_damage != 0) {
            if (spawnParticles != 0) {
                FxVec3 v(this->m_pos.x, this->m_pos.y + FX32_CONST(80), this->m_pos.z);
                if (this->m_hurt_damage == 1) {
                    coop_hurt_simple(PTCL_PLAYER_HURT_ONE_A, v.x, v.y, v.z); /* sm64ds-coop (1.4): ours marked */
                    coop_particle_simple(PTCL_PLAYER_HURT_ONE_B, v.x, v.y, v.z);
                } else {
                    coop_hurt_simple(PTCL_PLAYER_HURT_A, v.x, v.y, v.z);
                    coop_particle_simple(PTCL_PLAYER_HURT_B, v.x, v.y, v.z);
                }
            }
        }

        this->change_state(st_hurt);
        if (take_damage(b << 8, 1) != 0) {
            this->m_state_step &= 1;
            this->change_state(st_dead_hit);
        }
    } else {
        this->change_state(st_hurt_water);
        take_damage(b << 8, 1);
    }

    return 1;
}

void daPly_c::play_hurt_voice(int a) {
    Audio::play_char_voice(m_character, s_hurt_voices[a & 1], m_cam_space_pos);
}

int daPly_c::take_damage(int damage, int do_pre) {
    /* Raw on purpose: g_debug_settings (untyped arm9 .bss, 8 TUs) has no recovered layout. */
    extern char g_debug_settings[];
    if (do_pre != 0)
        drop_held_obj();

    if (SaveImage::has_player_lost_cap()) {
        if (m_has_wings == 0)
            damage = damage + (damage >> 1);
    }

    {
        if (IsVsMode())
            return 0;
    }

    if (*(int*)(g_debug_settings + DEBUG_SETTING_NO_DAMAGE) == 0) {
        heal(-damage);
    }
    if (get_health() != 0)
        return 0;

    heal(-PLAYER_HEALTH_UNIT);
    return 1;
}

int daPly_c::bounce_off_player() {
    if (this->is_state(st_ground_pound))
        return 0;
    Audio::play_char_voice(this->m_character, NCS_SE_VO_STEP, this->m_cam_space_pos);
    if (this->is_state(st_burn_lava)) {
        this->m_speed.y = FX32_CONST(64);
        return 1;
    }
    if (this->is_state(st_jump)) {
        this->m_jump_combo_timer = 10;
    }
    this->change_state(st_jump);
    return 1;
}

void daPly_c::bounce_off(fx32 f) {
    if (this->is_state(st_ground_pound))
        return;
    if (this->get_health() == 0)
        return;
    this->change_state(st_jump);
    this->m_speed.y = f;
    Audio::play_char_voice(this->m_character, NCS_SE_VO_STEP, this->m_cam_space_pos);
    Audio::play_bank0(NCS_SE_PT_STEP_HIT, this->m_cam_space_pos);
}

int daPly_c::blow_off_cap() {
    FxVec3 pos;
    dActor_c *spawned;
    u32 chr;
    int xv, yv, sum, zv;
    int ang, xx, zz;

    if (!this->has_no_cap()) {
        chr = this->create_param & PLAYER_PARAM_CHAR_MASK;
        if (this->m_character != chr && chr != PLAYER_CHAR_YOSHI) {
            this->set_new_hat_character(this->m_character, 0, false);
            this->m_has_no_cap = 1;

            yv = this->m_pos.y;
            zv = this->m_pos.z;
            xv = this->m_pos.x;
            sum = yv + FX32_CONST(130);
            pos.x = xv;
            pos.y = sum;
            pos.z = zv;
            spawned = spawn(da_ply_actor_obj_mario_cap, (chr << 8) | 5, pos, 0, this->m_area_id, -1);
            if (spawned != 0) {
                if (!IsVsMode()) {
                    ang = get_angle_to_camera(this->m_player_no);
                    zz = this->m_prev_angle.z;
                    xx = this->m_prev_angle.x;
                    ang += DEG(180);
                    spawned->m_prev_angle.x = xx;
                    spawned->m_prev_angle.y = ang;
                    spawned->m_prev_angle.z = zz;
                } else {
                    spawned->m_prev_angle.x = this->m_prev_angle.x;
                    spawned->m_prev_angle.y = this->m_prev_angle.y;
                    spawned->m_prev_angle.z = this->m_prev_angle.z;
                }
                spawned->m_horz_speed = FX32_CONST(11);
                return 1;
            }
        }
    }
    return 0;
}

int daPly_c::drop_star() {
    void give_vs_stars(int idx, int delta);
    extern s8 g_num_stage_stars;
    FxVec3 pos;
    dActor_c *sndobj;
    dActor_c *spawned;
    int ang, xx, zz;
    int xv, yv, sum, zv;

    if ((&g_num_stage_stars)[this->m_player_no] > 0) {
        sndobj = spawn_sound_obj(3);
        if (IsVsMode()) {
            if (sndobj != 0)
                ((daSoundObj_c *)sndobj)->m_sound_id = NCS_BGM_VSDROPSTAR;
        }

        give_vs_stars(this->m_player_no, -1);

        yv = this->m_pos.y;
        zv = this->m_pos.z;
        xv = this->m_pos.x;
        sum = yv + FX32_CONST(130);
        pos.x = xv;
        pos.y = sum;
        pos.z = zv;

        if (IsVsMode())
            spawned = spawn(da_ply_actor_star, STAR_DROP_SPAWN_PARAM, pos, 0, this->m_area_id, -1);
        else
            spawned = spawn(da_ply_actor_silver_star, STAR_DROP_SILVER_SPAWN_PARAM, pos, 0, this->m_area_id, -1);

        if (spawned != 0) {
            ((daStar_c *)spawned)->seek_new_marker(this, 0);

            if (!IsVsMode()) {
                ang = get_angle_to_camera(this->m_player_no);
                zz = this->m_prev_angle.z;
                xx = this->m_prev_angle.x;
                ang += DEG(180);
                spawned->m_prev_angle.x = xx;
                spawned->m_prev_angle.y = ang;
                spawned->m_prev_angle.z = zz;
            } else {
                spawned->m_prev_angle.x = this->m_prev_angle.x;
                spawned->m_prev_angle.y = this->m_prev_angle.y;
                spawned->m_prev_angle.z = this->m_prev_angle.z;
            }
            spawned->m_horz_speed = this->m_horz_speed;
            return 1;
        }
    }
    return 0;
}

/* Leaving the hurt state clears bit 0x80 of the actor flags. */
int daPly_c::st_hurt_cleanup() {
    m_flags &= ~ACTOR_FLAG_GRABBABLE;
    return 1;
}

/* Three-phase hurt state, sequenced by m_state_phase: 0 lands the hit (sound, voice,
 * knockback), 1 waits for horizontal speed to bleed off, 2 runs out the timer
 * and then hands back to the swimming or walking state depending on
 * m_is_underwater. m_state_work is used as two nibbles here -- the high one
 * selects the hurt variant, the low one gates animation advance.
 */
/* the swim state */
/* the walk state */
int daPly_c::st_hurt_main() {
    m_is_body_clsn_enabled = 1;
    if (m_jump_combo_timer != 0) {
        m_is_body_clsn_enabled = 0;
    }

    switch (m_state_phase) {
    case 0:
        check_hurt_land_frame();
        start_hurt_fall_anim();
        if (m_is_airborne != 0) break;
        update_hurt_knockback();
        m_state_timer = 0;
        if ((m_state_step & 7) >= 2) {
            Audio::play_bank0((u32)m_ground_sound_type + NCS_SE_PT_BOUND_NOCODE, m_cam_space_pos);
            Audio::play_char_voice(m_character, NCS_SE_VO_FALL_BUT, m_cam_space_pos);
        }
        if (m_hurt_damage != 0) {
            u32 masked = m_state_step & HURT_SOURCE_MASK;
            if (masked == 0 || masked == HURT_SOURCE_EFFECT) {
                drop_star();
            }
            m_hurt_damage = 0;
        }
        if (m_is_in_shallow_water == 0) {
            spawn_mega_landing_puff();
        }
        m_state_phase = 1;
        break;

    case 1:
        check_hurt_land_frame();
        start_hurt_fall_anim();
        if (m_is_airborne != 0) break;
        update_hurt_knockback();
        if (m_horz_speed != 0) break;
        m_state_phase = 2;
        if ((m_state_work >> 4) == 2) {
            m_state_timer = 90;
        }
        break;

    case 2:
        if (m_state_timer != 0) {
            update_dizzy_stars();
            return 1;
        }
        m_flags &= ~ACTOR_FLAG_GRABBABLE;
        m_state_work &= HURT_WORK_VARIANT_MASK;
        if (finished_anim()) {
            if ((m_state_step & 1) == 0) {
                m_prev_angle.y = m_prev_angle.y + DEG(180);
                m_angle.y = m_prev_angle.y;
            }
            m_is_taking_damage = 0;
            if (m_state_arg & 2) {
                m_invincible_timer = 36;
            }
            if (m_is_underwater != 0) {
                this->change_state(st_swim);
            } else {
                this->change_state(st_walk);
            }
        }
        break;

    default:
        break;
    }

    if ((m_state_work & HURT_WORK_ANIM_MASK) == 0) {
        advance_anims();
    }
    m_prev_vert_speed = m_speed.y;
    if (m_is_airborne == 0) {
        check_fall_damage();
    }
    return 1;
}

/* st_dizzy_stars_main and st_hurt_main: takes count_mash_inputs() off m_state_timer (floor 0) and
 * keeps a PTCL_DIZZY_STARS effect over the head joint. */
void daPly_c::update_dizzy_stars() {
    int t = this->count_mash_inputs();
    this->m_state_timer -= t;
    {
        if ((s16)m_state_timer < 0)
            m_state_timer = 0;
    }
    {
        unsigned int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        Mat4x3 *bone = &m_models.m_body_models[id]->data.transforms[15];
        unsigned int id2 = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        FxVec3 v;
        FxVec3 s;
        MTX_MultVec43(&bone->t, &m_models.m_body_models[id2]->mat4x3, &v);
        vec3_mul_scalar(&s, &v, FX32_CONST(8));
        s.y += FX32_CONST(80);
        m_particle1 = (s32)coop_particle_new(m_particle1, PTCL_DIZZY_STARS, s.x, s.y, s.z, 0, 0);
    }
    m_flags |= ACTOR_FLAG_GRABBABLE;
}

void daPly_c::start_hurt_fall_anim() {
    u8 idx;
    if (m_is_airborne == 0)
        return;
    idx = m_state_step;
    if (idx > 1) return;
    set_anim(s_hurt_fall_anims[idx & 7], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, (u16)(s_hurt_fall_start_frames[idx] + 1));
    m_state_step += 2;
    m_state_work |= 1;
}

/* st_hurt_main: marks m_state_work at the hurt anim's landing frame. */
void daPly_c::check_hurt_land_frame() {
    int idx = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    dExtAnmModel_c *anim = m_models.m_body_models[idx];
    if (anim->will_hit_frame(s_hurt_land_frames[m_state_step & 7]) != 0)
        m_state_work |= 1;
}

void daPly_c::update_hurt_knockback() {
    int v;

    if ((m_state_step & 7) >= 2) {
        if (m_prev_vert_speed < 0) {
            m_speed.y = -(m_prev_vert_speed >> 2);
            v = m_speed.y;
            if (v <= FX32_CONST(1)) {
                m_speed.y = 0;
            } else if (v >= FX32_CONST(10)) {
                m_speed.y = FX32_CONST(10);
            }
            if (m_horz_speed >= FX32_CONST(10))
                m_horz_speed = FX32_CONST(10);
        }
    } else {
        if (m_horz_speed >= FX32_CONST(18))
            m_horz_speed = FX32_CONST(18);
    }

    if ((m_state_step & 7) < 2) {
        approach_linear(m_horz_speed, 0, FX32_CONST(0.5));
    } else {
        approach_linear(m_horz_speed, 0, FX32_CONST(1.5));
    }
}

int daPly_c::st_hurt_init() {
    extern dCamera_c *g_camera;
    int mid;
    char *m;
    u8 old;
    this->set_anim(s_hurt_anims[m_state_step & 7], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    mid = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m = (char *)m_models.m_body_models[mid];
    /* r19: the ROM forms the dExtFrameCtrl_c base (+0x50) in a register and
     * stores curr_frame at +8 from it. Every typed form folds that to one
     * store at +0x58, 0xdc -> 0xd8: the st_camera_zoom_main reference,
     * a dExtAnmModel_c * local, a dExtFrameCtrl_c * from the reference
     * cast, m_body_models[mid]->curr_frame and a reference-then-address
     * split. An implicitly converted dExtFrameCtrl_c * adds the null test
     * (0xe0). The masked round trip is what keeps the add. */
    m = (char *)((unsigned int)&(dExtFrameCtrl_c &)*(dExtAnmModel_c *)m & U32_MAX);
    ((dExtFrameCtrl_c *)m)->curr_frame = 0;
    m_state_phase = 0;
    old = m_state_work;
    m_state_work = 0;
    if ((m_state_step & HURT_SOURCE_MASK) == HURT_SOURCE_EFFECT)
        m_state_work = old << 4;
    m_state_arg = 0;
    if (m_hurt_damage != 0) {
        m_state_arg = 2;
        blow_off_cap();
    }
    m_is_taking_damage = 1;
    m_prev_vert_speed = m_speed.y;
    g_camera->start_roll_shake();
    m_jump_combo_timer = 5;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_hurt;
}

int daPly_c::get_hurt_state() {
    if (this->is_state(st_hurt))
        return m_state_step & 7;
    return -1;
}

/* Releases the object swung in st_swing_player: horizontal speed scaled from |m_angle_y_speed|,
 * launch angle m_angle.y plus or minus |m_angle_y_speed| * 0x1c71 by spin direction, vertical speed
 * 0x20000. A player is thrown with be_thrown, anything else gets the angle and speeds written
 * directly. Callers: st_swing_player_main, set_new_hat_character. */
void daPly_c::throw_swung_obj() {
    short v = m_angle_y_speed;
    int absv;
    int A, braw;
    short bnarrow, bresult;
    dActor_c *p;

    absv = (v < 0) ? (short)(-v) : v;
    A = FX_MUL(absv, FX32_CONST(40));

    absv = (v < 0) ? (short)(-v) : v;
    braw = FX_MUL(absv, 7281);
    bnarrow = (short)braw;

    bresult = (v < 0) ? (short)(m_angle.y - bnarrow) : (short)(m_angle.y + bnarrow);

    p = m_held_obj;
    if (p == 0)
        return;

    if (is_player_actor(p)) {
        ((daPly_c *)p)->be_thrown(A, FX32_CONST(32), bresult);
        return;
    }

    p->m_prev_angle.x = 0;
    p->m_prev_angle.y = bresult;
    p->m_prev_angle.z = 0;
    {
        dActor_c *q = m_held_obj;
        Vector316 *prev = &q->m_prev_angle;
        q->m_angle.x = prev->x;
        q->m_angle.y = prev->y;
        q->m_angle.z = prev->z;
    }
    m_held_obj->m_horz_speed = A;
    {
        dActor_c *q = m_held_obj;
        q->m_speed.x = 0;
        q->m_speed.y = FX32_CONST(32);
        q->m_speed.z = 0;
    }
}

/* Swing pickup for character 2 holding another player: counts quarter turns of
 * m_angle.y around the stick (m_state_work, signed) and once |m_state_work| reaches 5
 * enters st_swing_player; the count resets when the stick stops, the player leaves
 * the ground or the direction reverses. The held-actor test goes through
 * is_player_actor, whose int result keeps the 0/1. In C++ the comparison is a bool:
 * tested directly, the 0/1 is folded into the branch (12 bytes short), and
 * widened to long long, as the C shard spelled it, the early return's 0 is loaded
 * ahead of the branch and reused below it (29 words differ). The int view keeps
 * the 0/1 and gives the return 0 its own path. */
int daPly_c::try_start_swing_player() {
    extern s16 g_controller_inputs_mag[];
    dActor_c *p;

    if (create_param != PLAYER_CHAR_WARIO)
        return 0;

    p = m_held_obj;
    if (p == 0 || !is_player_actor(p))
        return 0;

    if (g_controller_inputs[g_active_player_slot].mag == 0 || m_is_airborne != 0) {
        m_state_timer = 0;
        return 0;
    }

    if (m_state_timer == 0) {
        m_state_timer = 60;
        m_angle_y_speed = m_angle.y;
        m_state_work = 0;
        return 0;
    }

    if (m_state_work == 0) {
        if (m_angle.y < m_angle_y_speed)
            m_state_work = 255;
        else
            m_state_work = 1;
    }

    s16 diff = m_angle.y - m_pre_clsn_angle_y;
    if ((s8)m_state_work >= 0) {
        if (diff < 0) {
            m_state_timer = 0;
            return 0;
        }
        if (angle_delta(m_angle.y, m_angle_y_speed) >= DEG(90)) {
            m_state_work += 1;
            m_angle_y_speed += DEG(90);
        }
    } else {
        if (diff > 0) {
            m_state_timer = 0;
            return 0;
        }
        if (angle_delta(m_angle.y, m_angle_y_speed) >= DEG(90)) {
            m_state_work -= 1;
            m_angle_y_speed -= DEG(90);
        }
    }

    s8 v = m_state_work;
    if (v < 0)
        v = -v;
    if (v < 5)
        return 0;

    change_state(st_swing_player);
    return 1;
}

int daPly_c::st_swing_player_cleanup() {
    if (m_held_obj) {
        m_held_obj->m_flags &= ~ACTOR_FLAG_SWUNG;
    }
    m_prev_angle.y = m_angle.y;
    return 1;
}

// Provenance: first drafted from nearmiss/db.jsonl (divergence 8) and kept on main as a
// decompiled-not-matched draft; matched 2026-10-12 under mwccarm 2004/b56. The swing step
// is the s16 angle difference shifted IN PLACE (`diff >>= 6` / `diff >>= 7`), which keeps
// the difference and the step in one register across both if-converted arms, and the
// angular speed is declared before the difference, which gives it ip and the step r3.

int daPly_c::st_swing_player_main() {
    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    switch (this->m_state_step) {
    case 0:
        if (this->finished_anim()) {
            set_anim(PLAYER_ANIM_Y_EAT_OUT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            this->m_state_step = 1;
        }
        this->m_angle.y += this->m_angle_y_speed;
        break;
    case 1: {
        FxVec3 offset;
        FxVec3 v;
        if ((g_controller_inputs[g_active_player_slot].pressed & 1) != 0) {
            dActor_c *p = m_held_obj;
            if (p != 0) {
                if (!is_flag_set(p, ACTOR_FLAG_NOT_THROWABLE)) {
                    throw_swung_obj();
                    drop_held_object();
                    set_anim(PLAYER_ANIM_Y_EAT_FAIL, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                    this->m_state_step = 3;
                } else {
                    drop_held_obj();
                }
            }
            return 1;
        }
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            s16 av = this->m_angle_y_speed;
            s16 diff = this->m_desired_angle_y - this->m_prev_desired_angle_y;
            if (av < 0) av = -av;
            if (av < SWING_SLOW_SPIN_SPEED) diff >>= 6; else diff >>= 7;
            if (diff != 0) {
                this->m_angle_y_speed += diff;
                if (this->m_angle_y_speed >= DEG(33.75))
                    this->m_angle_y_speed = DEG(33.75);
                else if (this->m_angle_y_speed <= -DEG(33.75))
                    this->m_angle_y_speed = -DEG(33.75);
            } else {
                approach_linear2(this->m_angle_y_speed, 0, 32);
            }
        } else {
            approach_linear2(this->m_angle_y_speed, 0, 128);
        }
        {
            s16 a2 = this->m_angle_y_speed;
            if (a2 < 0) a2 = -a2;
            if (a2 >= SWING_FAST_SPIN_SPEED) {
                u32 id = PTCL_SWING_SPIN_NEG;
                v.x = this->m_pos.x;
                v.y = this->m_pos.y;
                v.z = this->m_pos.z;
                v.y = this->m_pos.y + FX32_CONST(60);
                if (this->m_angle_y_speed > 0)
                    id = PTCL_SWING_SPIN_POS;
                m_particle1 = coop_particle_new(m_particle1, id, *&v.x, *&v.y, *&v.z, 0, 0);
                m_looping_sound_handle =
                    Audio::play_long(m_looping_sound_handle, 0, NCS_SE_PT_WARIO_SWING_LV, m_cam_space_pos, 0);
            }
            if (this->m_angle_y_speed != 0)
                this->m_state_timer = 10;
        }
        if (this->m_state_timer == 0) {
            set_anim(PLAYER_ANIM_Y_EAT_SUCCESS, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            this->m_state_step = 2;
        }
        {
            s16 before = this->m_angle.y;
            this->m_angle.y += this->m_angle_y_speed;
            if ((this->m_angle_y_speed <= -DEG(1.40625) && before < this->m_angle.y) ||
                (this->m_angle_y_speed >= DEG(1.40625) && before > this->m_angle.y))
                Audio::play_bank0(NCS_SE_PT_WARIO_SWING, m_cam_space_pos);
        }
        offset.x = 0;
        offset.y = FX32_CONST(50);
        offset.z = FX32_CONST(100);
        set_attack_clsn(&offset, FX32_CONST(50), FX32_CONST(50), DCC_KICK, 0);
        m_attack_clsn.clear();
        m_attack_clsn.refresh_frame();
        break;
    }
    case 2:
        if (this->finished_anim())
            this->change_state(st_walk);
        break;
    case 3:
        if (this->finished_anim())
            this->change_state(st_walk);
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_swing_player_init() {
    m_horz_speed = 0;
    this->set_anim(PLAYER_ANIM_Y_EAT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    m_angle_y_speed = m_angle.y - m_pre_clsn_angle_y;
    {
        dActor_c *obj = m_held_obj;
        if (obj != 0)
            obj->m_flags |= ACTOR_FLAG_SWUNG;
    }
    return 1;
}

int daPly_c::st_grab_bowser_tail_cleanup() {
    throw_held_obj();
    return 1;
}

int daPly_c::st_grab_bowser_tail_main() {
    extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    /* Raw on purpose: g_debug_settings (untyped arm9 .bss, 8 TUs) has no recovered layout. */
    extern char g_debug_settings[];
    switch (m_state_step) {
    case PLAYER_KOOPA_STEP_GRAB:
        if (this->finished_anim()) {
            m_state_step = PLAYER_KOOPA_STEP_SWING;
            this->set_anim(PLAYER_ANIM_P_KOOPA_H_WAIT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
        break;
    case PLAYER_KOOPA_STEP_SWING:
        if ((g_controller_inputs[g_active_player_slot].pressed & 1) != 0) {
            s16 x = m_angle_y_speed;
            if (x < 0) x = -x;
            if (x > BOWSER_TAIL_FAST_SPIN_SPEED)
                Audio::play_char_voice(m_character, NCS_SE_VO_KP_THROW_0, m_cam_space_pos);
            else
                Audio::play_char_voice(m_character, NCS_SE_VO_KP_THROW_1, m_cam_space_pos);
            m_state_step = PLAYER_KOOPA_STEP_THROW;
            this->set_anim(PLAYER_ANIM_P_KOOPA_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            throw_held_obj();
            return 1;
        }
        if (*(int*)(g_debug_settings + DEBUG_SETTING_RESET_STATE_WORK) != 0)
            m_state_work = 0;
        if (g_controller_inputs[g_active_player_slot].mag == 0) {
            u8 v = m_state_work;
            (this->m_state_work)++;
            if (v > BOWSER_TAIL_IDLE_FRAMES) {
                m_state_step = PLAYER_KOOPA_STEP_THROW;
                this->set_anim(PLAYER_ANIM_P_KOOPA_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                throw_held_obj();
                return 1;
            }
        } else {
            m_state_work = 0;
        }
        if (g_controller_inputs[g_active_player_slot].mag > FX32_CONST(0.125)) {
            if (m_state_arg == 0) {
                m_state_arg = 1;
                m_prev_desired_angle_y = m_desired_angle_y;
            } else {
                s16 xv = m_angle_y_speed;
                if (xv < 0) xv = -xv;
                s32 r3;
                if (xv < SWING_SLOW_SPIN_SPEED)
                    r3 = ((m_desired_angle_y - m_prev_desired_angle_y) << 10) >> 16;
                else
                    r3 = ((m_desired_angle_y - m_prev_desired_angle_y) << 9) >> 16;
                if (r3 < -128) r3 = -128;
                if (r3 > 128) r3 = 128;
                m_angle_y_speed += r3;
                if (m_angle_y_speed > DEG(22.5)) m_angle_y_speed = DEG(22.5);
                if (m_angle_y_speed < -DEG(22.5)) m_angle_y_speed = -DEG(22.5);
            }
        } else {
            m_state_arg = 0;
            approach_linear2(this->m_angle_y_speed, 0, 64);
        }
        {
            s16 before = m_angle.y;
            m_angle.y += m_angle_y_speed;
            if ((m_angle_y_speed <= -DEG(1.40625) && before < m_angle.y) ||
                (m_angle_y_speed >= DEG(1.40625) && before > m_angle.y))
                play_bank3_sound_at_position(NCS_SE_SCT_KPP_BUUN, &m_cam_space_pos);
            s16 sp = m_angle_y_speed;
            if (sp >= 0)
                m_angle.x = -sp;
            else
                m_angle.x = sp;
        }
        break;
    case PLAYER_KOOPA_STEP_THROW:
        if (this->finished_anim())
            this->change_state(daPly_c::s_state_wait);
        break;
    }

    advance_anims();
    return 1;
}

int daPly_c::st_grab_bowser_tail_init() {
    extern dCamera_c *g_camera;
    this->set_anim(PLAYER_ANIM_P_KOOPA_HOLD, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = PLAYER_KOOPA_STEP_GRAB;
    m_angle_y_speed = 0;
    m_state_work = 0;
    m_state_arg = 0;
    g_camera->set_grab_bowser_tail_state(m_player_no);
    return 1;
}

#if COOP_NOLS /* sm64ds-coop: no lockstep: the grab token (mods/extra/coop_world/w_held.inc): ours
   as retail and sent, a puppet's only as its holder's console said, and a puppet's hands. In Thumb:
   retail's room holds them (the token's code outside the arena's budget) */
#include "coop_world.h"
#pragma thumb on
/* a puppet lets go as its holder's release (how: COOP_WH_HOW_*) set the flags: those only */
extern "C" void coop_world_held_let(daPly_c *p, int how) {
    u32 clear = ACTOR_FLAG_CARRIED | ACTOR_FLAG_HELD, set = 0;
    if (how == COOP_WH_HOW_THROW)
        set = ACTOR_FLAG_THROWN;
    else if (how == COOP_WH_HOW_DROP)
        set = ACTOR_FLAG_DROPPED;
    else if (how == COOP_WH_HOW_LETGO) {
        clear |= ACTOR_FLAG_SWUNG;
        set = ACTOR_FLAG_LET_GO;
    } else if (how == COOP_WH_HOW_ALL)
        clear |= ACTOR_FLAG_THROWN | ACTOR_FLAG_DROPPED | ACTOR_FLAG_SWUNG | ACTOR_FLAG_LET_GO;
    if (is_holding_object(p)) {
        p->m_held_obj->m_flags = (p->m_held_obj->m_flags & ~clear) | set;
        p->m_held_obj = 0;
    }
}
/* the player (ours or a puppet) that holds a here (0: none) */
extern "C" daPly_c *coop_world_held_hands(const dActor_c *a) {
    int k;
    for (k = 0; k < 4; k++)
        if (g_players[k] != 0 && g_players[k]->m_held_obj == a)
            return g_players[k];
    return 0;
}
/* a puppet's hands carry what they hold once its lift is past (retail sets ACTOR_FLAG_CARRIED at the
   lift's frame 6) */
extern "C" void coop_world_held_carry(daPly_c *p) {
    u32 an = p->m_char_file_base >> 2;
    dExtAnm2Model_c *m = p->m_models.m_body_models[p->get_body_model_id(p->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
    if (!is_holding_object(p))
        return;
    if ((an == PLAYER_ANIM_CARRY_START || an == PLAYER_ANIM_N_CARRY_START || an == PLAYER_ANIM_H_CARRY_START) &&
        m != 0 && (((u32)m->curr_frame << 4) >> 16) < 6)
        return;
    p->m_held_obj->m_flags |= ACTOR_FLAG_CARRIED;
}
/* a release: retail's (a held player thrown, in retail's order: be 1 before the flags, 2 after), then
   out; a puppet's: the flags only (its owner's console decides its state) */
static int coop_ply_let(daPly_c *p, int how, int be) {
    dActor_c *a = p->m_held_obj;
    int ours;
    if (!is_holding_object(p))
        return 0;
    ours = !coop_world_is_puppet(p);
    if (ours && be == 1 && is_player_actor(a))
        ((daPly_c *)a)->be_thrown(FX32_CONST(16), FX32_CONST(16), p->m_angle.y);
    coop_world_held_let(p, how);
    if (ours && be == 2 && is_player_actor(a))
        ((daPly_c *)a)->be_thrown(FX32_CONST(48), FX32_CONST(16), p->m_angle.y);
    if (ours)
        coop_world_held_out(p, a, how);
    return 1;
}
int daPly_c::drop_actor() {
    int ours = !coop_world_is_puppet(this);
    if (is_holding_object(this)) {
        if (!ours || !is_flag_set(m_held_obj, ACTOR_FLAG_NOT_THROWABLE)) {
            coop_ply_let(this, COOP_WH_HOW_ALL, 0);
            if (ours && (is_state(st_hold_light) || is_state(st_hold_heavy) || is_state(st_swing_player)))
                change_state(st_walk);
        } else {
            change_state(st_throw);
        }
        return 1;
    }
    if (!has_obj_in_mouth(this))
        return 0;
    if (ours) /* (a puppet's: its owner's console spits it) */
        change_state(st_yoshi_power);
    return 1;
}
int daPly_c::drop_held_object() { return coop_ply_let(this, COOP_WH_HOW_LETGO, 0); }
int daPly_c::drop_held_obj() { return coop_ply_let(this, COOP_WH_HOW_DROP, 1); }
int daPly_c::throw_held_obj() { return coop_ply_let(this, COOP_WH_HOW_THROW, 2); }
int daPly_c::release_held_actor() { return coop_ply_let(this, COOP_WH_HOW_REL, 1); }
/* ours as retail (refused while another player holds it), a puppet's only what its token gives it */
int daPly_c::try_grab(dActor_c &actor_) {
    dActor_c *actor = &actor_;
    if (coop_world_is_puppet(this)) {
        if (coop_world_held_by(coop_world_wid(actor)) != coop_world_aid_of(this) || (actor->m_flags & ACTOR_FLAG_GRABBABLE) == 0)
            return 0;
        if (m_held_obj == actor)
            return 1; /* (in its hands already: a lasting meeting played again, e169aa1's g7a-cchold) */
        if (is_holding_object(this))
            coop_world_held_let(this, COOP_WH_HOW_DROP); /* (something older there: its release lost) */
        coop_g7a_pass(1); /* (our own call into a puppet's code: G7a's guard lets it through) */
        start_holding(actor); /* (a puppet's: its hands only) */
        coop_g7a_pass(0);
        g_coop_held_st[4]++;
        return 1;
    }
    if (is_holding_object(this) || (actor->m_flags & ACTOR_FLAG_GRABBABLE) == 0 || !coop_world_held_may(actor))
        return 0;
    if ((is_state(st_punch_kick) && m_punch_kick_step != 2) || is_state(st_swim) ||
        (!is_actor_id(actor, da_ply_actor_bombking) && !is_actor_id(actor, da_ply_actor_holhei) && is_state(st_dive))) {
        start_holding(actor);
        coop_world_held_out(this, actor, -1);
        return 1;
    }
    return 0;
}
#pragma thumb off
#else
int daPly_c::drop_actor() {

    u32 *s = (u32 *)m_held_obj;
    if (is_holding_object(this)) {
        if (!is_flag_set((dActor_c *)s, ACTOR_FLAG_NOT_THROWABLE)) {
            u32 *carried_flags = &((dActor_c *)s)->m_flags;
            *carried_flags &= ~ACTOR_FLAG_CARRIED;

            u32 *held2 = (u32 *)m_held_obj;
            u32 *field_ptr2 = &((dActor_c *)held2)->m_flags;
            *field_ptr2 &= ~ACTOR_FLAG_HELD;

            u32 *held3 = (u32 *)m_held_obj;
            u32 *field_ptr3 = &((dActor_c *)held3)->m_flags;
            *field_ptr3 &= ~ACTOR_FLAG_THROWN;

            u32 *held4 = (u32 *)m_held_obj;
            u32 *field_ptr4 = &((dActor_c *)held4)->m_flags;
            *field_ptr4 &= ~ACTOR_FLAG_DROPPED;

            u32 *held5 = (u32 *)m_held_obj;
            u32 *field_ptr5 = &((dActor_c *)held5)->m_flags;
            *field_ptr5 &= ~ACTOR_FLAG_SWUNG;

            u32 *held6 = (u32 *)m_held_obj;
            u32 *field_ptr6 = &((dActor_c *)held6)->m_flags;
            *field_ptr6 &= ~ACTOR_FLAG_LET_GO;

            m_held_obj = 0;

            if (this->is_state(st_hold_light) ||
                this->is_state(st_hold_heavy) ||
                this->is_state(st_swing_player))
            {
                this->change_state(st_walk);
            }
        } else {
            this->change_state(st_throw);
        }
        return 1;
    }
    if (!has_obj_in_mouth(this)) {
        return 0;
    }
    this->change_state(st_yoshi_power);
    return 1;
}

int daPly_c::drop_held_object() {
    dActor_c *p = m_held_obj;
    if (!is_holding_object(this))
        return 0;
    p->m_flags &= ~ACTOR_FLAG_SWUNG;
    m_held_obj->m_flags &= ~ACTOR_FLAG_CARRIED;
    m_held_obj->m_flags |= ACTOR_FLAG_LET_GO;
    m_held_obj->m_flags &= ~ACTOR_FLAG_HELD;
    m_held_obj = 0;
    return 1;
}

int daPly_c::drop_held_obj() {
    dActor_c *s = m_held_obj;
    if (!is_holding_object(this))
        return 0;
    {
        if (is_player_actor(s))
            ((daPly_c *)s)->be_thrown(FX32_CONST(16), FX32_CONST(16), m_angle.y);
    }
    m_held_obj->m_flags &= ~ACTOR_FLAG_CARRIED;
    m_held_obj->m_flags |= ACTOR_FLAG_DROPPED;
    m_held_obj->m_flags &= ~ACTOR_FLAG_HELD;
    m_held_obj = 0;
    return 1;
}

int daPly_c::throw_held_obj() {
    dActor_c *s = m_held_obj;
    if (!is_holding_object(this))
        return 0;
    s->m_flags &= ~ACTOR_FLAG_CARRIED;
    m_held_obj->m_flags |= ACTOR_FLAG_THROWN;
    m_held_obj->m_flags &= ~ACTOR_FLAG_HELD;
    {
        dActor_c *s2 = m_held_obj;
        if (is_player_actor(s2)) {
            int c_val = this->m_angle.y;
            ((daPly_c *)s2)->be_thrown(FX32_CONST(48), FX32_CONST(16), c_val);
        }
    }
    m_held_obj = 0;
    return 1;
}

int daPly_c::release_held_actor() {
    dActor_c *p = m_held_obj;
    if (!is_holding_object(this))
        return 0;
    if (is_player_actor(p)) {
        ((daPly_c *)p)->be_thrown(FX32_CONST(16), FX32_CONST(16), m_angle.y);
    }
    m_held_obj->m_flags &= ~ACTOR_FLAG_CARRIED;
    m_held_obj->m_flags &= ~ACTOR_FLAG_HELD;
    m_held_obj = 0;
    return 1;
}

/* Refuses if already holding something or if the target does not carry the
 * grabbable flag (0x80). Grabbing is allowed from the punch state past step 2,
 * from swimming, or -- for actor IDs other than 0xbd/0xbe -- from the crouch
 * state.
 */
/* punch */
/* swim */
/* crouch */

int daPly_c::try_grab(dActor_c &actor_) {
    dActor_c *actor = &actor_;
    if (is_holding_object(this))
        return 0;
    if ((actor->m_flags & ACTOR_FLAG_GRABBABLE) == 0) return 0;
    if ((is_state(st_punch_kick) && m_punch_kick_step != 2) || is_state(st_swim)) {
        start_holding(actor);
        return 1;
    }
    {
        if (!is_actor_id(actor, da_ply_actor_bombking)) {
            if (!is_actor_id(actor, da_ply_actor_holhei)) {
                if (is_state(st_dive)) {
                    start_holding(actor);
                    return 1;
                }
            }
        }
    }
    return 0;
}

#endif

#if COOP_NOLS /* sm64ds-coop: no lockstep: a puppet's (G5, try_grab): the object in its hands and their carry
   pose only, its state and speed are its owner's; G7a's guard first (coop_g7a_start_holding). In Thumb: retail's
   room holds the guards */
#pragma thumb on
#endif
int daPly_c::start_holding(dActor_c *actor) {
#if COOP_NOLS
    if (coop_g7a_start_holding(this))
        return 0; /* (G7a's guard, its hook once: the world's call on a member's puppet does nothing here) */
#endif

    m_held_obj = actor;
    m_held_obj->m_flags &= ~ACTOR_FLAG_THROWN;
    m_held_obj->m_flags &= ~ACTOR_FLAG_DROPPED;
    m_held_obj->m_flags |= ACTOR_FLAG_HELD;
#if COOP_NOLS
    if (!coop_world_is_puppet(this)) {
#endif
    m_horz_speed = 0;

    if (m_is_underwater != 0) {
        (this)->start_swim_carry();
    } else {
        if (is_actor_id(m_held_obj, da_ply_actor_koopatail)) {
            m_state_step = 0;
            change_state(st_grab_bowser_tail);
            return 1;
        }
        if (!is_state(st_dive)) {
            m_state_step = 0;
            if (is_actor_id(m_held_obj, da_ply_actor_bombking) || is_actor_id(m_held_obj, da_ply_actor_holhei))
                change_state(st_hold_heavy);
            else
                change_state(st_hold_light);
        }
    }
#if COOP_NOLS
    }
#endif

    {
        dActor_c *a2 = m_held_obj;
        int offset = PLAYER_ANIM_CARRY_POSE_FILE;
        if (is_flag_set(a2, ACTOR_FLAG_CARRY_HIGH)) {
            offset = PLAYER_ANIM_N_CARRY_POSE_FILE;
            if (create_param == PLAYER_CHAR_WARIO) {
                if (is_actor_id(a2, da_ply_actor_bombhei))
                    offset = PLAYER_ANIM_CARRY_POSE_FILE;
            }
        }
        {
            int player_var = create_param;
            int model_idx_value = get_body_model_id(player_var & PLAYER_PARAM_CHAR_MASK, 0);
            dExtAnm2Model_c *model = m_models.m_body_models[model_idx_value];
            BCAFile *j = (BCAFile *)g_player_anim_files[offset + player_var]->file_ptr;
            model->set_other_anim(j, 0, FX32_ONE, 0);
        }
    }
    return 1;
}
#if COOP_NOLS
#pragma thumb off
#endif

int daPly_c::st_throw_main() {
    if (m_is_airborne == 0) {
        approach_linear(m_horz_speed, 0, FX32_ONE);
    }
    if (m_held_obj) {
        int release_frame = 5;
        int id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        dExtAnmModel_c *anim = m_models.m_body_models[id];
        if (anim->will_hit_frame(0)) {
            if (is_wall_ahead(64, 50))
                release_frame = 0;
        }
        dActor_c *q = m_held_obj;
        if (is_actor_id(q, da_ply_actor_bombking) || is_actor_id(q, da_ply_actor_holhei)) {
            release_frame = 7;
        } else if (is_flag_set(q, ACTOR_FLAG_NOT_THROWABLE)) {
            release_frame = THROW_PUT_DOWN_FRAME;
        }
        int id2 = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        dExtAnmModel_c *anim2 = m_models.m_body_models[id2];
        if (anim2->will_hit_frame(release_frame)) {
            if (!is_flag_set(m_held_obj, ACTOR_FLAG_NOT_THROWABLE))
                throw_held_obj();
            else
                drop_held_obj();
        }
    }
    if (this->finished_anim())
        this->change_state(st_walk);
    advance_anims();
    return 1;
}

/* m_held_obj is an actor pointer: this reads its m_flags and actor_id_value.
 * King Bob-omb (BOMBKING) and HOLHEI get the heavy throw animation.
 */
int daPly_c::st_throw_init() {
    dActor_c *held = m_held_obj;
    if (!is_flag_set(held, ACTOR_FLAG_NOT_THROWABLE)) {
        if (is_actor_id(held, da_ply_actor_bombking) || is_actor_id(held, da_ply_actor_holhei)) {
            this->set_anim(PLAYER_ANIM_H_CARRY_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        } else {
            this->set_anim(PLAYER_ANIM_CARRY_THROW, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }
        Audio::play_char_voice(m_character, NCS_SE_VO_THROW, m_cam_space_pos);
    } else {
        this->set_anim(PLAYER_ANIM_N_CARRY_PUT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    }
    return 1;
}

/* Leaving the thrown state clears bit 0x2000 of the body collider flags. */
int daPly_c::st_thrown_cleanup() {
    md_cc_ac_pos_c.flags &= ~DCC_EGG;
    return 1;
}

int daPly_c::st_thrown_main() {
    if (m_state_timer == 1) {
        md_cc_ac_pos_c.flags |= DCC_EGG;
    }
    play_slide_sound_and_dust();

    u8 state = m_state_step;
    switch (state) {
    case 0:
        if (m_is_airborne == 0) {
            m_angle.x = 0;
            md_cc_ac_pos_c.flags &= ~DCC_EGG;
            update_sliding(FX32_CONST(8));
            if (m_state_arg == 0) {
                m_state_arg = 1;
                Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_S, m_cam_space_pos);
            }
            int fall_check = check_fall_damage();
            if (fall_check != 2 && m_is_in_shallow_water == 0) {
                spawn_mega_landing_puff();
            }
            if (fall_check != 0) {
                return 1;
            }
            if (m_floor_normal.y == FX32_ONE) {
                if (m_horz_speed == 0) {
                    m_state_step = 1;
                    break;
                }
            } else {
                this->change_state(st_stomach_slide);
                return 1;
            }
        }
        m_angle.y = m_prev_angle.y;
        m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(0.98));
        if (m_is_airborne != 0) {
            int a = CoreLib::atan2(m_horz_speed, m_speed.y);
            s16 b = a - DEG(90);
            if (b > 12288) b = 12288;
            m_angle.x = b;
        } else {
            approach_linear2(m_angle.x, 0, DEG(5.625));
        }
        break;
    case 1:
        if (this->get_health() == 0) {
            m_state_step = 1;
            this->change_state(st_dead_hit);
            return 1;
        }
        if (this->finished_anim() != 0) {
            this->change_state(st_walk);
            m_prev_angle.y = m_angle.y;
        }
        advance_anims();
        break;
    }

    if (m_is_airborne == 0) {
        check_fall_damage();
    }
    return 1;
}

int daPly_c::st_thrown_init() {
    if (is_flag_set(this, ACTOR_FLAG_THROWN))
        m_state_timer = 4;
    Audio::play_char_voice(m_character, NCS_SE_VO_FALL, m_cam_space_pos);
    this->set_anim(PLAYER_ANIM_JFDWN, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 18);
    m_state_step = 0;
    m_state_work = 0;
    m_angle.y = m_prev_angle.y;
    m_state_arg = 0;
    return 1;
}

/* Clears bit 1 of the body-collision flags, then if something is holding the
 * player (m_grabbed_by_actor) is another player, tells it to drop and clears the
 * slot. Note the callee is daPly_c::drop_actor() --
 * invoked with THAT actor as its this, not the player's: whatever holds the
 * player here is itself a daPly_c. Kept as an extern "C" call rather than a method
 * call so the source does not assert a type this function cannot evidence.
 *
 * m_grabbed_by_actor is NOT m_held_obj -- those are different slots: the
 * object the player holds and the actor holding the player.
 *
 * sm64ds-coop 1.4 (G7b, mods/extra/coop_world/w_g7b.inc): our player out of a puppet's Wario's
 * hands by its own doing has that Wario's console let go (COOP_G7B_ACT_DROP): here, out some other
 * way than a throw (hurt, gone), from a safe place first; be_thrown's, mashed free. In Thumb:
 * retail's room holds them.
 */
#if COOP_NOLS
#pragma thumb on
/* our player p out of a puppet g's hands by its own doing: g's console lets go */
static void coop_g7b_out(daPly_c *p, dActor_c *g, int safe) {
    CoopWorldEv e;
    int aid;
    if (!coop_world_on() || p != g_players[0] || (aid = coop_world_aid_of(g)) < 0)
        return;
    if (safe)
        coop_g7b_safe(p, &p->m_pos);
    coop_g7b_ev(COOP_G7B_ACT_DROP, (u16)aid, &e);
    coop_world_send(&e);
    G7ST(26);
}
int daPly_c::st_grabbed_cleanup() {
    dActor_c *a = m_grabbed_by_actor;
    md_cc_ac_pos_c.flags &= ~2;
    if (a != 0 && is_player_actor(a)) {
        coop_g7b_out(this, a, 1);
        ((daPly_c *)a)->drop_actor();
        m_grabbed_by_actor = 0;
    }
    return 1;
}
#pragma thumb off
#else
int daPly_c::st_grabbed_cleanup() {
    daPly_c *a;
    *&md_cc_ac_pos_c.flags &= ~2;
    a = (daPly_c *)m_grabbed_by_actor;
    if (a) {
        if (is_player_actor(a)) {
            a->drop_actor();
            m_grabbed_by_actor = 0;
        }
    }
    return 1;
}
#endif

int daPly_c::st_grabbed_main() {
    dActor_c *grab;
    u8* p;
    unsigned int id;
    int ret;
    int *p_rate;
    char* model;

    m_peak_y = m_pos.y;
    grab = m_grabbed_by_actor;
    if (grab != 0) {
        if (is_player_actor(grab)) {
            ret = count_mash_inputs();
            if (ret != 0) {
                p = &m_state_step;
                *p = (u8)(*p + ret);
                m_state_timer = 6;
                if ((s16)(m_state_step - ret) < 0) {
                    ((daPly_c *)m_grabbed_by_actor)->drop_actor();
                    (this)->be_thrown(FX32_CONST(16), FX32_CONST(16), m_angle.y);
                    return 1;
                }
            }
        }
    }

    /* r19: the p_rate launder keeps the dExtFrameCtrl_c base (+0x50) and
     * the speed field as separate adds, as the ROM has them. Typed stores
     * (a dExtFrameCtrl_c reference, a dExtAnmModel_c * local, a
     * dExtFrameCtrl_c * from the reference cast, both locals) fold them
     * into one offset, 0x11c -> 0x114. */
    if (m_state_timer != 0) {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        model = (char *)m_models.m_body_models[id];
        p_rate = (int *)&(dExtFrameCtrl_c &)*(dExtAnmModel_c *)model;
        p_rate = (int *)&((dExtFrameCtrl_c *)p_rate)->speed;
        *p_rate = FX32_CONST(4);
    } else {
        id = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
        model = (char *)m_models.m_body_models[id];
        p_rate = (int *)&(dExtFrameCtrl_c &)*(dExtAnmModel_c *)model;
        p_rate = (int *)&((dExtFrameCtrl_c *)p_rate)->speed;
        *p_rate = FX32_CONST(1);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_grabbed_init() {
    drop_held_obj();
    md_cc_ac_pos_c.flags |= 2;
    m_is_body_clsn_enabled = 0;
    m_skip_ground_update = 1;
    Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_S, m_cam_space_pos);
    this->set_anim(PLAYER_ANIM_STRUGGLE, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_hide_shadow = 1;
    m_state_step = 0;
    return 1;
}

/* sm64ds-coop 1.4 (G7b, mods/extra/coop_world/w_g7b.inc): a puppet our Wario lets go of is thrown on its
 * own console (COOP_G7B_ACT_THROW), any other throw of a puppet is its own console's (G7a's guard,
 * coop_g7a_be_thrown: one owner a retail function), of a body parked here none; ours is let go on its last safe place's side of any
 * wall or floor (coop_g7b_safe), then as here. Its first word stays a b (G7a's runtime
 * guards leave a b as it is); its body, in Thumb, and Wario's hands are in retail's room (the safe
 * place, coop_g7b_safe: w_g7b.inc). */
#if COOP_NOLS
extern "C" void coop_g7b_be_thrown(daPly_c *p, int h, int v, int ang);
asm void daPly_c::be_thrown(int, int, short) {
    b coop_g7b_be_thrown
}
#pragma thumb on
/* h holds p no more (what shows here: never h's m_held_obj from a release of h's own, which writes to
 * it after be_thrown) */
extern "C" void coop_g7b_unhold(daPly_c *h, daPly_c *p) {
    if (h->m_held_obj == p)
        h->m_held_obj = 0;
    if (p->m_grabbed_by_actor == h)
        p->m_grabbed_by_actor = 0;
    p->m_flags &= ~(ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED);
}
static void coop_g7b_thrown(daPly_c *p, int h, int v, int ang) {
    dActor_c *g = p->m_grabbed_by_actor;
    if (coop_world_on() && p != g_players[0]) { /* (a puppet, or a body parked here) */
        int aid = coop_world_aid_of(p);
        if (g != 0 && g == g_players[0]) {
            CoopWorldEv e;
            coop_g7b_ev(COOP_G7B_ACT_THROW, (u16)aid, &e);
            e.arg[1] = (u8)(h >> 8);
            e.arg[2] = (u8)(h >> 16);
            e.arg[3] = (u8)(v >> 8);
            e.arg[4] = (u8)(v >> 16);
            e.arg[5] = (u8)ang;
            e.arg[6] = (u8)(ang >> 8);
            if (aid >= 0 && coop_world_send(&e))
                G7ST(25);
            p->m_grabbed_by_actor = 0;
            p->m_flags &= ~(ACTOR_FLAG_HELD | ACTOR_FLAG_CARRIED);
            return;
        }
        if (aid < 0 || coop_g7a_be_thrown(p))
            return;
    }
    p->m_prev_angle.y = (s16)ang;
    p->m_horz_speed = h;
    p->m_speed.y = v;
    if (g != 0 && is_player_actor(g)) {
        FxVec3 c = g->m_pos;
        c.y += FX32_CONST(100);
        coop_g7b_safe(p, &c);
        if (coop_world_on()) {
            if (((daPly_c *)g)->m_held_obj != p)
                coop_g7b_out(p, g, 0); /* (mashed free: its drop_actor here let go first) */
            coop_g7b_unhold((daPly_c *)g, p); /* (its puppet, or its body parked here: holds us no more) */
        }
        d_bg_ch_actr_set_actor_pos(&p->m_mesh_clsn, &c);
        p->m_prev_pos = c;
    }
    p->m_grabbed_by_actor = 0;
    p->change_state(st_thrown);
}
#pragma thumb off
#pragma dont_inline on
extern "C" void coop_g7b_be_thrown(daPly_c *p, int h, int v, int ang) { coop_g7b_thrown(p, h, v, ang); }
#pragma dont_inline reset
#else
void daPly_c::be_thrown(int a, int b, short c) {
    daPly_c *p = (daPly_c *)this;
    void *node;
    p->m_prev_angle.y = c;
    p->m_horz_speed = a;
    p->m_speed.y = b;
    node = p->m_grabbed_by_actor;
    if (node != 0) {
        if (is_player_actor((dActor_c *)node)) {
            FxVec3 *src = &((dActor_c *)node)->m_pos;
            FxVec3 v;
            int ty;
            v.x = src->x;
            ty = src->y;
            v.y = ty;
            v.z = src->z;
            v.y = ty + FX32_CONST(100);
            d_bg_ch_actr_set_actor_pos(&p->m_mesh_clsn, &v);
            p->m_prev_pos.x = v.x;
            p->m_prev_pos.y = v.y;
            p->m_prev_pos.z = v.z;
        }
    }
    p->m_grabbed_by_actor = 0;
    p->change_state(st_thrown);
}
#endif

int daPly_c::grabbed_by(dActor_c *arg) {
    daPly_c *player = this;
    if (!is_player_actor(arg)) {
        if (this->is_vulnerable() == 0)
            return 0;
    }
    if (player->m_grabbed_by_actor != 0)
        return 0;
    player->m_grabbed_by_actor = arg;
    (this)->change_state(st_grabbed);
    return 1;
}

int daPly_c::knock_back(int horz_speed, int vert_speed, int from_angle) {
    if (this->is_vulnerable() == 0)
        return 0;
    Audio::play_char_voice(this->m_character, NCS_SE_VO_FALL, this->m_cam_space_pos);
    this->m_prev_angle.y = from_angle;
    this->m_angle.y = from_angle + DEG(180);
    this->m_horz_speed = horz_speed;
    this->m_speed.y = vert_speed;
    this->m_hurt_damage = 0;
    this->m_state_step = 4;
    this->m_is_airborne = 1;
    this->m_land_sound_played = 0;
    this->change_state(st_hurt);
    return 1;
}

void daPly_c::refresh_scale_anim() {
    int s;
    u8 i;
    int j;

    s = m_scale_anim_step;
    if (s == 0)
        return;

    i = 0;
    j = 0;
    switch (m_scale_anim_kind) {
    case 1:
        i = 2;
        j = 6;
    case 0:
        if (m_scale_anim_timer == 0) {
            if (s == 1)
                i++;
            if (approach_linear(m_scale.y, s_scale_anim_targets[s - 1 + j], s_scale_anim_rates[i])) {
                if (m_scale_anim_step == 1 || m_scale_anim_step == 6) {
                    m_scale_anim_timer = 10;
                } else {
                    m_scale_anim_step++;
                }
            }
        } else if (m_scale_anim_timer == 1) {
            if (s == 1) {
                m_scale_anim_step++;
            } else {
                m_scale_anim_step = 0;
                m_scale_anim_timer = 0;
                if (m_is_mega) {
                    m_scale.x = FX32_CONST(3);
                    m_scale.y = FX32_CONST(3);
                    m_scale.z = FX32_CONST(3);
                    return;
                }
            }
        }
        m_scale.z = (FX32_ONE - m_scale.y) / 2 + FX32_CONST(1);
        m_scale.x = m_scale.z;
        return;
    case 2:
        if (approach_linear(m_scale.y, FX32_CONST(3), FX32_CONST(0.125))) {
            m_scale_anim_step = 0;
        }
        m_scale.z = m_scale.y;
        m_scale.x = m_scale.z;
        return;
    case 3:
        if (approach_linear(m_scale.y, FX32_ONE, FX32_CONST(0.125))) {
            m_scale_anim_step = 0;
        }
        m_scale.z = m_scale.y;
        m_scale.x = m_scale.z;
        return;
    }
}

void daPly_c::start_scale_anim(unsigned char kind) {
    m_scale_anim_step = 1;
    m_scale_anim_timer = 0;
    m_scale_anim_kind = kind;
}

void daPly_c::set_tongue_attack_clsn() {
    FxVec3 backup;
    FxVec3 joint_pos;
    FxVec3 dir;
    FxVec3 scaled;
    int model;
    Mat4x3 *m;
    int b;
    backup = m_pos;
    b = this->m_use_alt_body_model;
    m = &m_models.m_head_models[(b << 2) + 3]->data.transforms[3];
    model = this->get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    MTX_MultVec43(&m->t, &m_models.m_body_models[model]->mat4x3, &joint_pos);
    vec3_mul_scalar(&scaled, &joint_pos, FX32_CONST(8));
    m_pos = scaled;
    dir.x = 0;
    dir.z = 0;
    dir.y = -FX32_CONST(50);
    if (IsVsMode()) {
        set_attack_clsn(&dir, FX32_CONST(70), FX32_CONST(150), DCC_YOSHI_TONGUE, 0);
    } else {
        set_attack_clsn(&dir, FX32_CONST(50), FX32_CONST(100), DCC_YOSHI_TONGUE, 0);
    }
    m_pos = backup;
}

void daPly_c::set_stomach_slide_attack_clsn() {
    FxVec3 v;
    int reach, height;
    unsigned int hit_flags;
    if (IsVsMode()) {
        v.z = FX32_CONST(160);
        v.x = 0;
        reach = FX32_CONST(120);
        v.y = 0;
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
    } else if (m_is_mega == 0) {
        reach = FX32_CONST(120);
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
        v.x = 0;
        v.y = 0;
        reach = height;
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(160);
            reach = FX32_CONST(120);
        }
    } else {
        v.x = 0;
        v.y = -FX32_CONST(64);
        v.z = FX32_CONST(128);
        height = FX32_CONST(256);
        reach = FX32_CONST(192);
    }
    hit_flags = (DCC_DIVE | DCC_GRAB);
    if (create_param == PLAYER_CHAR_YOSHI)
        hit_flags = DCC_DIVE;
    set_attack_clsn(&v, reach, height, hit_flags, 0);
}

void daPly_c::set_slide_kick_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (IsVsMode()) {
        v.z = FX32_CONST(160);
        v.x = 0;
        reach = FX32_CONST(120);
        v.y = 0;
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
    } else if (m_is_mega == 0) {
        reach = FX32_CONST(120);
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
        v.x = 0;
        v.y = 0;
        reach = height;
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(160);
            reach = FX32_CONST(120);
        }
    } else {
        v.x = 0;
        v.y = -FX32_CONST(64);
        v.z = FX32_CONST(128);
        height = FX32_CONST(256);
        reach = FX32_CONST(192);
    }
    set_attack_clsn(&v, reach, height, DCC_SLIDE_KICK, 0);
}

void daPly_c::set_sweep_kick_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (IsVsMode()) {
        v.z = FX32_CONST(160);
        v.x = 0;
        reach = FX32_CONST(120);
        v.y = 0;
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
    } else if (m_is_mega == 0) {
        reach = FX32_CONST(120);
        v.z = FX32_CONST(120);
        height = FX32_CONST(80);
        v.x = 0;
        v.y = 0;
        reach = height;
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(160);
            reach = FX32_CONST(120);
        }
    } else {
        v.x = 0;
        v.y = -FX32_CONST(64);
        v.z = FX32_CONST(128);
        height = FX32_CONST(256);
        reach = FX32_CONST(192);
    }
    set_attack_clsn(&v, reach, height, DCC_BREAKDANCE, 0);
}

void daPly_c::set_ground_pound_attack_clsn() {
    FxVec3 v;
    if (IsVsMode()) {
        int reach = FX32_CONST(130);
        v.x = 0;
        v.y = -FX32_CONST(50);
        v.z = 0;
        if (create_param == PLAYER_CHAR_WARIO)
            reach = FX32_CONST(200);
        set_attack_clsn(&v, reach, FX32_CONST(90), DCC_GROUND_POUND, 0);
    } else if (m_is_mega == 0) {
        v.x = 0;
        v.y = -FX32_CONST(50);
        v.z = 0;
        set_attack_clsn(&v, FX32_CONST(50), FX32_CONST(90), DCC_GROUND_POUND, 0);
    } else {
        v.x = 0;
        v.y = -FX32_CONST(64);
        v.z = 0;
        set_attack_clsn(&v, FX32_CONST(192), FX32_CONST(128), DCC_GROUND_POUND, 0);
    }
}

void daPly_c::set_kick_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (IsVsMode()) {
        v.z = FX32_CONST(140);
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(100);
        height = FX32_CONST(190);
        reach = FX32_CONST(120);
    } else if (m_is_mega == 0) {
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(100);
        reach = FX32_CONST(80);
        height = FX32_CONST(190);
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(140);
            reach = FX32_CONST(120);
        }
    } else {
        v.x = 0;
        v.y = FX32_CONST(64);
        v.z = FX32_CONST(208);
        height = FX32_CONST(512);
        reach = FX32_CONST(144);
    }
    set_attack_clsn(&v, reach, height, DCC_KICK, (DCC_PUNCH | DCC_KICK));
}

void daPly_c::set_second_punch_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (IsVsMode()) {
        v.z = FX32_CONST(120);
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(90);
        height = FX32_CONST(130);
        reach = FX32_CONST(100);
    } else if (m_is_mega == 0) {
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(90);
        reach = FX32_CONST(70);
        height = FX32_CONST(130);
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(120);
            reach = FX32_CONST(100);
        }
    } else {
        v.x = 0;
        v.y = FX32_CONST(64);
        v.z = FX32_CONST(224);
        height = FX32_CONST(320);
        reach = FX32_CONST(160);
    }
    set_attack_clsn(&v, reach, height, DCC_PUNCH, (DCC_PUNCH | DCC_KICK));
}

void daPly_c::set_first_punch_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (IsVsMode()) {
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(80);
        height = FX32_CONST(110);
        reach = FX32_CONST(90);
    } else if (m_is_mega == 0) {
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(80);
        reach = FX32_CONST(60);
        height = FX32_CONST(70);
        if (create_param == PLAYER_CHAR_WARIO) {
            v.z = FX32_CONST(110);
            reach = FX32_CONST(90);
        }
    } else {
        v.x = 0;
        v.y = FX32_CONST(64);
        v.z = FX32_CONST(192);
        height = FX32_CONST(256);
        reach = FX32_CONST(128);
    }
    set_attack_clsn(&v, reach, height, DCC_PUNCH, (DCC_PUNCH | DCC_KICK));
}

void daPly_c::set_punch_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (m_is_mega == 0) {
        v.x = 0;
        v.y = FX32_CONST(10);
        v.z = FX32_CONST(60);
        height = FX32_CONST(70);
        reach = FX32_CONST(40);
    } else {
        v.x = 0;
        v.y = FX32_CONST(64);
        v.z = FX32_CONST(192);
        height = FX32_CONST(256);
        reach = FX32_CONST(128);
    }
    set_attack_clsn(&v, reach, height, DCC_GRAB, 0);
}

void daPly_c::set_fire_breath_attack_clsn() {
    FxVec3 v;
    int reach, height;
    if (this->m_is_mega == 0) {
        if (this->m_state_timer & 1) {
            height = FX32_CONST(40);
            v.x = 0;
            v.y = FX32_CONST(40);
            v.z = FX32_CONST(135);
            reach = FX32_CONST(60);
        } else {
            height = FX32_CONST(80);
            v.x = 0;
            v.y = FX32_CONST(40);
            v.z = FX32_CONST(270);
            reach = FX32_CONST(80);
        }
    } else {
        reach = FX32_CONST(128);
        if (this->m_state_timer & 1) {
            v.x = 0;
            v.y = FX32_CONST(128);
            v.z = FX32_CONST(192);
            height = FX32_CONST(128);
        } else {
            v.x = 0;
            v.y = FX32_CONST(128);
            v.z = FX32_CONST(448);
            height = FX32_CONST(256);
        }
    }
    this->set_attack_clsn(&v, reach, height, DCC_FIRE, 0);
}

/* The attack collision's offset, reach and height. pos is a const FxVec3 *: it
   goes straight to dCcAcPos_c::init, whose ROM symbol mangles that
   parameter as RK7Vector3, a const FxVec3 &. Eleven callers in this file each used to spell it void *. */
void daPly_c::set_attack_clsn(const FxVec3 *pos, fx32 reach, fx32 height, u32 flags, u32 vuln_flags) {
    int mega_flag = m_is_mega ? DCC_MEGA_CHARACTER : 0;
    m_attack_clsn.init(this, *pos, reach, height, flags | 2 | mega_flag, vuln_flags);
}

int daPly_c::st_slide_kick_main() {
    extern u16 g_controller_inputs_pressed[];
    play_slide_sound_and_dust();
    if (m_is_airborne == 0) {
        m_is_sliding_on_ground = 1;
        update_sliding(FX32_CONST(4));
        deflect_slide_off_wall();
    }

    if (m_horz_speed == 0) {
        if (this->finished_anim() != 0) {
            if (this->is_anim(PLAYER_ANIM_SLIDING_KICK) != 0) {
                this->set_anim(PLAYER_ANIM_SLIDING_KICK_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            } else {
                m_prev_angle.y = m_angle.y;
                m_state_step = 1;
                this->change_state(st_crouch);
            }
        }
    } else {
        if (snap_to_slide_ground() != 0) {
            if (m_state_work == 0) {
                if (m_prev_vert_speed < 0) {
                    u16 bit = m_state_flags & 1;
                    if (bit == 0) {
                        int t = -m_prev_vert_speed;
                        if (t > FX32_CONST(20))
                            t = FX32_CONST(20);
                        m_speed.y = t;
                        m_state_work = 1;
                    }
                }
            }

            {
                u16 r1 = g_controller_inputs[g_active_player_slot].pressed;
                if ((r1 & 1) || (r1 & 2)) {
                    if (m_slide_type == 0) {
                        this->change_state(st_slide_kick_recover);
                    }
                }
            }
            m_state_step = 0;
        } else {
            m_state_step++;
            if (m_state_step > SLIDE_FALL_STEPS && m_pos.y - m_ground_y > FX32_CONST(100))
                this->change_state(st_fall);
        }

        {
            dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            u32 w = anim.curr_frame;
            if ((u16)(w >> 12) >= 4) {
                set_slide_kick_attack_clsn();
                m_attack_clsn.clear();
                m_attack_clsn.refresh_frame();
            }
        }
    }

    advance_anims();
    m_prev_vert_speed = m_speed.y;
    return 1;
}

int daPly_c::st_slide_kick_init() {
    extern CourseRandom s_player_rng;
    Audio::play_bank0(NCS_SE_PT_SIDE_JUMP_ROLL, m_cam_space_pos);
    unsigned int r = random_int_internal(&s_player_rng.value);
    Audio::play_char_voice(m_character, s_slide_kick_voices[(r >> 4) & 1], m_cam_space_pos);
    this->set_anim(PLAYER_ANIM_SLIDING_KICK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    int *yv = &m_horz_speed;
    m_speed.y = FX32_CONST(20);
    yv[0] += FX32_CONST(15);
    if (m_horz_speed > FX32_CONST(40)) m_horz_speed = FX32_CONST(40);
    m_state_work = 0;
    m_is_sliding_on_ground = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    return 1;
}

int daPly_c::st_sweep_kick_main() {
    extern unsigned short g_controller_inputs_pressed[];
    if (g_controller_inputs[g_active_player_slot].pressed & 2)
        this->change_state(st_jump);
    update_punch_kick_attack(3);
    if (this->finished_anim()) {
        m_state_step = 1;
        this->change_state(st_crouch);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_sweep_kick_init() {
    this->set_anim(PLAYER_ANIM_ROLL_KICK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_horz_speed = 0;
    m_attack_clashed = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_KICK, m_cam_space_pos);
    return 1;
}

#define ADDR(p) ((int *)(p))

void daPly_c::update_slide_steering() {
    extern char g_controller_inputs_mag[];
    approach_linear(m_horz_speed, 0, FX32_TRUNC(0.35));

    {
        int tblval = g_controller_inputs[g_active_player_slot].mag;
        if (tblval != 0) {
            short diff = (short)(m_desired_angle_y - m_prev_angle.y);
            int idx2 = ((unsigned short)diff >> 4) * 2;
            int r1 = _ffix(0x48400000, (unsigned short)diff >> 4);
            int sinv = FX_SinCosTable_[idx2 + 1];
            int scaled = FX_MUL(sinv, FX32_CONST(1.5));
            int combined = FX_MUL(scaled, tblval);
            approach_linear(m_horz_speed, r1, combined);

            {
                short *prev_angle_y = (short *)ADDR(&m_prev_angle.y);
                int cosv = FX_SinCosTable_[idx2];
                int tblval2 = g_controller_inputs[g_active_player_slot].mag;
                int scaled2 = FX_MUL(cosv, FX32_CONST(0.125));
                int combined2 = FX_MUL(scaled2, tblval2);
                *prev_angle_y = (short)(*prev_angle_y + combined2);
            }
        }
    }

    {
        short cur = m_prev_angle.y;
        int ad = angle_delta(cur, m_angle.y);
        short target = cur;
        if (ad >= DEG(90))
            target = (short)(m_prev_angle.y + DEG(180));
        approach_angle(&m_angle.y, target, 8, DEG(90), 16);
    }

    if (_fgr(_fflt(m_horz_speed), 0x48400000) != 0) {
        *ADDR(&m_horz_speed) -= FX32_CONST(1.0);
    }

    if (_fls(_fflt(m_horz_speed), -0x3e800000) != 0) {
        *ADDR(&m_horz_speed) += FX32_CONST(2);
    }
}

#undef ADDR

int daPly_c::st_butt_slide_main() {
    extern u16 g_controller_inputs_pressed[];
    switch (m_state_phase) {
    case 0:
        play_slide_sound_and_dust();
        if (m_is_airborne == 0) {
            m_is_sliding_on_ground = 1;
            update_sliding(FX32_CONST(4));
            deflect_slide_off_wall();
        }
        if (m_horz_speed == 0) {
            if (m_slide_type == 0) {
                m_state_phase = 2;
                m_state_work = 0;
                break;
            }
            (this->m_slide_stopped_timer)++;
            if (m_slide_stopped_timer >= 30) {
                m_state_phase = 2;
                m_state_work = 0;
                break;
            }
        } else {
            m_slide_stopped_timer = 0;
        }
        if (snap_to_slide_ground() != 0) {
            if ((g_controller_inputs[g_active_player_slot].pressed & 2) != 0 && m_state_wait_timer == 0) {
                m_jump_combo_stage = 0;
                this->change_state(st_jump);
                return 1;
            }
            m_looping_sound_handle = sound_keep_looping_at_scaled(m_looping_sound_handle, 0, m_ground_sound_type + NCS_SE_PL_SLIP_NOCODE,
                                                &m_cam_space_pos, m_horz_speed, 0);
        } else {
            m_state_step = 0;
            m_state_phase = 1;
            m_state_work = 0;
            if ((m_state_arg | m_slide_type) != 0)
                m_speed.y = FX32_CONST(21);
            play_jump_sound(0);
            m_is_airborne = 1;
            m_land_sound_played = 0;
            break;
        }
        tilt_to_floor(0);
        tilt_body_butt_slide();
        break;
    case 1:
        m_angle.z = 0;
        m_angle.x = m_angle.z;
        if (m_is_airborne == 0) {
            if (m_land_sound_played == 0) {
                m_land_sound_played = 1;
                Audio::play_bank0(m_ground_sound_type + NCS_SE_PT_BOUND_NOCODE, m_cam_space_pos);
            }
            if (m_state_work == 0 && m_floor_normal.y >= SLIDE_BOUNCE_MIN_NORMAL_Y) {
                m_speed.y = -m_prev_vert_speed / 2;
                (this->m_state_work)++;
            } else {
                m_state_phase = 0;
                m_speed.y = 0;
                break;
            }
        } else {
            update_slide_steering();
        }
        (this->m_state_step)++;
        if (m_state_step > SLIDE_FALL_STEPS && m_pos.y - m_ground_y > FX32_CONST(500)) {
            this->change_state(st_fall);
            return 1;
        }
        break;
    case 2:
        m_angle.z = 0;
        m_angle.x = m_angle.z;
        if (m_state_work == 0) {
            this->set_anim(PLAYER_ANIM_SLIPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_prev_angle.y = m_angle.y;
            m_state_work = 1;
        } else if (this->finished_anim() != 0) {
            this->change_state(st_walk);
        }
        break;
    }

    m_prev_vert_speed = m_speed.y;
    advance_anims();
    m_state_arg = m_slide_type;
    return 1;
}

int daPly_c::st_butt_slide_init() {
    extern dCamera_c *g_camera;
    this->set_anim(PLAYER_ANIM_SLIP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    if (m_slide_type) {
        g_camera->set_slide_state(m_player_no);
    }
    m_state_phase = 0;
    m_state_arg = m_slide_type;
    m_state_wait_timer = 6;
    m_is_sliding_on_ground = 0;
    return 1;
}

void daPly_c::tilt_body_butt_slide() {
    s16 spine_rot_y = 0, spine_rot_z = 0;
    s16 stick_x, stick_y;

    if (m_horz_speed != 0) {
        stick_x = g_controller_inputs[g_active_player_slot].nx;
        stick_y = g_controller_inputs[g_active_player_slot].ny;
        spine_rot_y = (s16)FX_MUL(stick_x, DEG(15));
        spine_rot_z = (s16)FX_MUL(-stick_y, DEG(30));
    }

    if (angle_delta(m_angle.y, m_prev_angle.y) >= DEG(90)) {
        spine_rot_y = (s16)(-spine_rot_y);
        spine_rot_z = (s16)(-spine_rot_z);
    }

    approach_angle(&m_spine_rot[1], spine_rot_y, 8, DEG(2.8125), 32);
    approach_angle(&m_spine_rot[2], spine_rot_z, 8, DEG(2.8125), 32);
}

int daPly_c::st_stomach_slide_main() {
    extern u16 g_controller_inputs_pressed[];
    /* Raw on purpose: g_debug_settings (untyped arm9 .bss, 8 TUs) has no recovered layout. */
    extern u8 g_debug_settings;
    dActor_c *light0 = m_held_obj;
    if (light0 != 0) {
        u32 *p = &light0->m_flags;
        *p |= ACTOR_FLAG_CARRIED;
    }

    switch (m_state_phase) {
    case 0:
        play_slide_sound_and_dust();
        if (m_is_airborne == 0) {
            m_is_sliding_on_ground = 1;
            if (this->is_state(st_dive) && m_held_obj != 0) {
                m_horz_speed = 0;
            } else {
                {
                    u32 arg = FX32_CONST(4);
                    if (m_slide_type == 0)
                        arg = FX32_CONST(8);
                    update_sliding(arg);
                }
                deflect_slide_off_wall();
                if (this->is_state(st_dive) && (u16)(m_state_flags & 1)) {
                    begin_sliding(2);
                }
            }
        }
        if (m_horz_speed == 0) {
            if (m_slide_type == 0) {
                m_state_step = 0;
                m_state_phase = 2;
                break;
            }
            {
                {
                    u8 *p = &m_slide_stopped_timer;
                    *p = (u8)(*p + 1);
                }
            }
            if (m_slide_stopped_timer >= 30) {
                m_state_step = 0;
                m_state_phase = 2;
                break;
            }
        } else {
            m_slide_stopped_timer = 0;
        }

        if (snap_to_slide_ground()) {
            if (try_enter_big_fall_landing()) {
                return 1;
            }
            if (this->is_anim(PLAYER_ANIM_SLDCT) && this->finished_anim()) {
                this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            }
            {
                u16 flags = g_controller_inputs[g_active_player_slot].pressed;
                if ((flags & 1) || (flags & 2)) {
                    if (!(u16)(m_state_flags & 1)) {
                        this->change_state(st_slide_kick_recover);
                    }
                }
            }
            tilt_to_floor(0);
        } else {
            if (this->is_state(st_stomach_slide)) {
                m_state_phase = 1;
                m_state_step = 0;
                if (*(int*)((char*)&g_debug_settings + DEBUG_SETTING_SLOPE_PUSH) != 0) {
                    if ((m_state_arg | m_slide_type) != 0) {
                        m_speed.y = FX32_CONST(21);
                    }
                }
                play_jump_sound(0);
                this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            }
        }
        set_stomach_slide_attack_clsn();
        m_attack_clsn.clear();
        m_attack_clsn.refresh_frame();
        break;

    case 1:
        set_stomach_slide_attack_clsn();
        m_attack_clsn.clear();
        m_attack_clsn.refresh_frame();
        if (m_is_airborne == 0) {
            m_state_phase = 0;
            m_speed.y = 0;
            m_state_step = 0;
            this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            break;
        }
        update_slide_steering();
        {
            u8 *p = &m_state_step;
            *p = (u8)(*p + 1);
        }
        if (m_state_step <= SLIDE_FALL_STEPS)
            break;
        if (m_pos.y - m_ground_y <= FX32_CONST(500))
            break;
        this->change_state(st_fall);
        return 1;

    case 2:
        m_angle.z = 0;
        m_angle.x = m_angle.z;
        if (m_state_step == 0) {
            dActor_c *light = m_held_obj;
            if (is_holding_object(this)) {
                u32 animId = PLAYER_ANIM_CARRY_LOST;
                if (is_flag_set(light, ACTOR_FLAG_CARRY_HIGH)) {
                    animId = PLAYER_ANIM_N_CARRY_LOST;
                    if (create_param == PLAYER_CHAR_WARIO) {
                        if (is_actor_id(light, da_ply_actor_bombhei)) {
                            animId = PLAYER_ANIM_CARRY_LOST;
                        }
                    }
                }
                this->set_anim(animId, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            } else {
                this->set_anim(PLAYER_ANIM_LOST, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            }
            m_prev_angle.y = m_angle.y;
            {
                u8 *p = &m_state_step;
                *p = (u8)(*p + 1);
            }
            break;
        }
        if (this->finished_anim()) {
            if (try_enter_crazed_crate_state(m_held_obj)) {
                return 1;
            }
            this->change_state(st_walk);
        }
        break;
    }

    if (m_is_airborne != 0) {
        s16 v = CoreLib::atan2(m_horz_speed >> 8, m_speed.y >> 8) - DEG(90);
        if (v < 0) v = 0;
        if (v >= 10922) v = 10922;
        approach_linear2(m_angle.x, v, DEG(2.8125));
    }
    advance_anims();
    m_state_arg = m_slide_type;
    return 1;
}

int daPly_c::st_stomach_slide_init() {
    extern dCamera_c *g_camera;
    this->set_anim(PLAYER_ANIM_SLDCT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    if (m_slide_type) {
        g_camera->set_slide_state(m_player_no);
    }
    m_state_work = 0;
    m_state_phase = 0;
    m_slide_stopped_timer = 0;
    m_state_arg = m_slide_type;
    m_is_sliding_on_ground = 0;
    return 1;
}

int daPly_c::st_dive_init() {
    extern CourseRandom s_player_rng;
    Audio::play_bank0(NCS_SE_PT_SIDE_JUMP_ROLL, m_cam_space_pos);
    unsigned int r = random_int_internal(&s_player_rng.value);
    Audio::play_char_voice(m_character, s_dive_voices[(r >> 4) & 1], m_cam_space_pos);
    this->set_anim(PLAYER_ANIM_SLDCT, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_step = 0;
    int *yv = &m_horz_speed;
    m_speed.y = FX32_CONST(30);
    yv[0] += FX32_CONST(15);
    if (m_horz_speed > FX32_CONST(40)) m_horz_speed = FX32_CONST(40);
    m_is_airborne = 1;
    m_land_sound_played = 0;
    m_state_work = 0;
    m_state_phase = 0;
    m_slide_stopped_timer = 0;
    m_is_sliding_on_ground = 0;
    m_state_arg = m_slide_type;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_dive;
}

int daPly_c::is_diving() {

    return this->is_state(st_dive) != 0;
}

int daPly_c::lost_grabbed_object() {
    return ((this))->is_anim(PLAYER_ANIM_CARRY_LOST) || ((this))->is_anim(PLAYER_ANIM_N_CARRY_LOST);
}

int daPly_c::is_front_sliding() {
    return ((this))->is_anim(PLAYER_ANIM_SLPBK) || ((this))->is_anim(PLAYER_ANIM_SLDCT);
}

int daPly_c::deflect_slide_off_wall() {
    int atan;

    if (!(m_clsn_flags & 2))
        return 0;

    atan = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z);
    if (angle_delta(atan, m_prev_angle.y) < DEG(135))
        return 0;

    if (floor_is_slippery() != 0) {
        m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(0.9));
        if (m_horz_speed < FX32_CONST(4))
            m_horz_speed = FX32_CONST(4);
        m_prev_angle.y = atan - (s16)(m_prev_angle.y - atan) + DEG(180);
    }
    return 0;
}

int daPly_c::st_punch_kick_main() {
    extern u16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    u16 st = m_state_timer;

    if (st != 0) {
        if (st == 1) {
            start_punch_kick_step();
        }
    } else {
        if (m_punch_kick_cooldown == 0) {
            u8 idx = g_active_player_slot;
            u16 flags = g_controller_inputs[idx].pressed;
            if ((flags & 1) != 0 && m_punch_kick_step < 2) {
                m_punch_kick_step++;
                this->st_punch_kick_init();
                return 1;
            }
        }

        update_punch_kick_attack(m_punch_kick_step);

        if (m_is_airborne == 0) {
            if (m_punch_kick_step == 2 && m_state_phase == 0) {
                m_state_phase = 1;
                if (check_fall_damage() != 0)
                    return 1;
            }

            approach_linear(m_horz_speed, 0, FX32_CONST(0.5));
            play_landing_sound_once();

            if (should_begin_sliding() != 0) {
                begin_sliding(3);
                return 1;
            }

            if (this->finished_anim() || m_punch_kick_step == 2) {
                this->change_state(st_walk);
                m_punch_kick_cooldown = 16;

                if (m_punch_kick_step != 2)
                    m_horz_speed = 0;

                if (m_prev_angle.y != m_angle.y) {
                    m_horz_speed = 0;
                    m_prev_angle.y = m_angle.y;
                }

                {
                    u8 idx2 = g_active_player_slot;
                    s16 val = g_controller_inputs[idx2].mag;
                    if (val == 0 && m_punch_kick_step == 2) {
                        this->set_anim(PLAYER_ANIM_JMPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                        m_prev_angle.y = m_angle.y;
                        m_horz_speed = 0;
                    }
                }

                if (m_punch_kick_step == 2 && m_is_in_shallow_water == 0)
                    spawn_mega_landing_puff();
            }
        }
    }

    advance_anims();
    return 1;
}

/* st_punch_kick_main: starts the current step m_punch_kick_step (a held 0x2 button forces the kick,
 * step 2): anim s_punch_kick_anims[step] from frame 0, the step's cooldown, the kick's hop
 * (speed.y 0x20000 airborne or button held, else 0xc000), a voice and a swing sound (0xd5 for
 * Mega, 7 for punches, 8 for the kick). */
void daPly_c::start_punch_kick_step() {
    extern u16 g_controller_inputs_held[];
    extern CourseRandom s_player_rng;
    int model;
    u32 r;
    int idx;
    if (g_controller_inputs[g_active_player_slot].held & 2) {
        m_punch_kick_step = 2;
    }
    set_anim(s_punch_kick_anims[m_punch_kick_step], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    model = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    dExtFrameCtrl_c *ctrl = &(dExtFrameCtrl_c &)*m_models.m_body_models[model];
    if ((this && this) && this) {
    }
    ctrl->curr_frame = 0;
    m_punch_kick_cooldown = s_punch_kick_cooldowns[m_punch_kick_step];
    if ((m_punch_kick_step) == 2) {
        if (((g_controller_inputs[g_active_player_slot].held & 2) != 0) || ((m_is_airborne) != 0)) {
            m_speed.y = FX32_CONST(32);
            m_vert_accel = -FX32_CONST(4);
        } else {
            m_speed.y = FX32_CONST(12);
            m_vert_accel = -FX32_CONST(1.5);
        }
        m_is_airborne = 1;
        m_land_sound_played = 0;
    }
    idx = m_punch_kick_step;
    if (idx != 2) {
        r = random_int_internal(&s_player_rng.value);
        idx = (idx + (r >> 4)) & 1;
    }
    Audio::play_char_voice(m_character, s_punch_kick_voices[idx], m_cam_space_pos);
    if ((m_is_mega) != 0) {
        Audio::play_bank0(NCS_SE_PT_BIG_PUNCHKICK, m_cam_space_pos);
        return;
    }
    if ((m_punch_kick_step) != 2) {
        Audio::play_bank0(NCS_SE_PT_PUNCH_SWING, m_cam_space_pos);
    } else {
        Audio::play_bank0(NCS_SE_PT_KICK_SWING, m_cam_space_pos);
    }
}

int daPly_c::st_punch_kick_init() {
    m_peak_y = m_pos.y;
    m_attack_clashed = 0;
    m_state_timer = 2;
    m_state_phase = 0;
    if (m_punch_kick_step == 2 || this->is_collecting_cap())
        return 1;
    if (m_is_mega == 0) {
        set_punch_attack_clsn();
        m_attack_clsn.clear();
        m_attack_clsn.refresh_frame();
    } else {
        m_attack_clsn.clear();
    }
  return 1;
}

int daPly_c::try_enter_dizzy_stars_state() {
    if (m_is_airborne)
        return 0;
    if (is_vulnerable() == 0)
        return 0;
    if (m_is_metal)
        return 0;
    if (md_cc_ac_pos_c.other_owner == 0)
        return 0;
    if (md_cc_ac_pos_c.hit_flags & DCC_STUN_HIT) {
        return change_state(st_dizzy_stars) != 0;
    }
    return 0;
}

/* In the ground pound's falling and impact phase (st_ground_pound_main's
 * m_state_step 0), not the spin-up or the recovery. */
int daPly_c::is_ground_pounding() {
    if (!is_state(st_ground_pound))
        return 0;
    if (m_state_step == 0)
        return 1;
    return 0;
}

void daPly_c::fall_off_climb() {
    change_state(st_fall);
}

/* st_ground_pound_main, VS only: every other player on a climb (m_climb_clsn set) within 0x12c000
 * horizontally of the pound is dropped into st_fall. */
void daPly_c::knock_off_climbing_players() {}

/* Leaving the ground pound clears bit 0x20 of the body collider flags. */
int daPly_c::st_ground_pound_cleanup() {
    md_cc_ac_pos_c.flags &= ~DCC_GROUND_POUND;
    return 1;
}

/* Ground pound, per frame. m_state_step is read SIGNED and acts as a three-way
 * selector: positive counts down the spin-up animations, 0 is the falling and
 * impact phase, and negative (0xff, set on impact) is the recovery. The impact
 * branch picks one of three particle sets by cap state and character, shakes
 * the camera, and skips the upper particles in shallow water.
 */

int daPly_c::st_ground_pound_main() {
    extern dCamera_c *g_camera;
    extern char g_controller_inputs_mag[];
    s8 timer = m_state_step;
    if (timer > 0) {
        m_speed.y = 0;
        if (m_state_step == 2)
            m_speed.y = FX32_CONST(10);
        if (finished_anim() != 0) {
            m_state_step -= 1;
            if (m_state_step != 0) {
                u32 anim = PLAYER_ANIM_HIPAT;
                if (m_is_mega != 0) anim = PLAYER_ANIM_SU_HIPAT;
                this->set_anim(anim, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            } else {
                u32 anim = PLAYER_ANIM_HIPED;
                if (m_is_mega != 0) anim = PLAYER_ANIM_SU_HIPED;
                this->set_anim(anim, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_speed.y = -FX32_CONST(50);
                Audio::play_char_voice(m_character, NCS_SE_VO_HIP_ATK, m_cam_space_pos);
                m_peak_y = m_pos.y;
            }
        }
    } else if (timer == 0) {
        u16 st;
        ((TerrainContactEvent *)&m_mesh_clsn)->notify_floor_ground_pounded(this);
        st = m_state_timer;
        if (st != 0) {
            if (st == 1) {
                play_landing_sound_once();
                this->set_anim(PLAYER_ANIM_SLIPED, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
                m_state_step = 255;
                *&md_cc_ac_pos_c.flags &= ~DCC_GROUND_POUND;
            }
            {
                u16 f = m_state_flags & 1;
                if (f != 0) {
                    begin_sliding(1);
                    return 1;
                }
            }
        } else {
            if (m_is_airborne == 0) {
                if (check_fall_damage() == 2)
                    return 1;
                knock_off_climbing_players();
                if (m_is_mega != 0) {
                    Audio::play_bank0(NCS_SE_PT_BIG_HIPATTACK, m_cam_space_pos);
                } else {
                    Audio::play_bank0((u32)m_ground_sound_type + NCS_SE_PT_HIPATTACK_NOCODE, m_cam_space_pos);
                }
                {
                    FxVec3 v;
                    int x = m_pos.x;
                    v.x = x;
                    v.y = m_pos.y;
                    int z = m_pos.z;
                    v.z = z;
                    if (m_is_mega != 0) {
                        int yy = m_pos.y + FX32_CONST(20);
                        v.y = yy;
                        coop_particle_simple(PTCL_MEGA_GROUND_POUND_A, x, yy, z);
                        coop_particle_simple(PTCL_MEGA_GROUND_POUND_B, v.x, v.y, v.z);
                        if (m_is_in_shallow_water == 0) {
                            coop_particle_simple(PTCL_MEGA_GROUND_POUND_DRY_A, v.x, v.y, v.z);
                            int y2 = m_pos.y + FX32_CONST(60);
                            int xx = v.x;
                            int zz = v.z;
                            v.y = y2;
                            coop_particle_simple(PTCL_MEGA_GROUND_POUND_DRY_B, xx, y2, zz);
                        }
                    } else if (create_param != PLAYER_CHAR_WARIO) {
                        int yy = m_pos.y + FX32_CONST(10);
                        v.y = yy;
                        coop_particle_simple(PTCL_GROUND_POUND, x, yy, z);
                        if (m_is_in_shallow_water == 0) {
                            int y2 = m_pos.y + FX32_CONST(60);
                            int xx = v.x;
                            int zz = v.z;
                            v.y = y2;
                            coop_particle_simple(PTCL_GROUND_POUND_DRY_A, xx, y2, zz);
                            coop_particle_simple(PTCL_GROUND_POUND_DRY_B, v.x, v.y, v.z);
                        }
                    } else {
                        int yy = m_pos.y + FX32_CONST(10);
                        v.y = yy;
                        coop_particle_simple(PTCL_WARIO_GROUND_POUND_A, x, yy, z);
                        coop_particle_simple(PTCL_WARIO_GROUND_POUND_B, v.x, v.y, v.z);
                        if (m_is_in_shallow_water == 0) {
                            int y2 = m_pos.y + FX32_CONST(50);
                            int xx = v.x;
                            int zz = v.z;
                            v.y = y2;
                            coop_particle_simple(PTCL_WARIO_GROUND_POUND_DRY_A, xx, y2, zz);
                            coop_particle_simple(PTCL_WARIO_GROUND_POUND_DRY_B, v.x, v.y, v.z);
                        }
                    }
                }
                coop_pound_shake(g_camera, &m_pos, FX32_CONST(1400)); /* sm64ds-coop: the other's pound shakes ours too */
                m_state_timer = 6;
            } else {
                set_ground_pound_attack_clsn();
                m_attack_clsn.clear();
                m_attack_clsn.refresh_frame();
            }
        }
    } else {
        if (g_controller_inputs[g_active_player_slot].mag != 0 || finished_anim() != 0) {
            this->change_state(st_walk);
            return 1;
        }
        check_ground_cancels(1);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_ground_pound_init() {
  unsigned int anim;
  release_held_actor();
  m_jump_combo_stage = 0;
  m_speed.y = 0;
  m_horz_speed = 0;
  m_prev_angle.y = m_angle.y;
  anim=PLAYER_ANIM_HIPSR;
  if (m_is_mega)
      anim = PLAYER_ANIM_SU_HIPSR;
  this->set_anim(anim, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
  m_state_step = 2;
  Audio::play_bank0(NCS_SE_PT_ROLL, m_cam_space_pos);
  md_cc_ac_pos_c.flags |= DCC_GROUND_POUND;
  return 1;
}

int daPly_c::begin_attack() {
    extern char g_controller_inputs_held[];
    if (is_holding_object(this)) {
        change_state(st_throw);
        return 1;
    }
    if (create_param == PLAYER_CHAR_YOSHI && m_is_mega == 0) {
        change_state(st_yoshi_power);
        return 1;
    }
    if (!(g_controller_inputs[g_active_player_slot].held & 2) && m_is_mega == 0 &&
        (m_horz_speed >= scale_by_char_factor(FX32_CONST(32)) || is_state(st_side_flip) ||
         (is_state(st_jump) && m_jump_combo_stage == 2))) {
        if (m_horz_speed < scale_by_char_factor(FX32_CONST(36)))
            m_horz_speed = scale_by_char_factor(FX32_CONST(36));
        return change_state(st_dive);
    }

    if (m_is_airborne != 0)
        m_punch_kick_step = 2;
    else
        m_punch_kick_step = 0;
    return change_state(st_punch_kick);
}

/* Being carried up a tornado. The player orbits m_attached_actor: the horizontal
 * offset is rotated by an ever-increasing m_angle_y_speed while m_attach_offset_y
 * climbs at m_speed.y. Leaving happens at the tornado's own height limit
 * (a field of the tornado actor) or on a collision bit. A dBgCh_Gnd from 0x64000 above the
 * candidate position decides whether the player is placed there or clamped to
 * m_ground_y.
 */
int daPly_c::st_tornado_spin_main() {
    FxVec3 pos;
    FxVec3 clsn_pos;
    int dx = m_pos.x - m_attached_actor->m_pos.x;
    int dz = m_pos.z - m_attached_actor->m_pos.z;
    int sx = FX_MUL(dx, FX32_CONST(0.95));
    int sz = FX_MUL(dz, FX32_CONST(0.95));
    int spd = m_speed.y;
    if (spd < 0) {
        m_speed.y = FX32_ONE;
    } else if (spd < FX32_CONST(60)) {
        m_speed.y += FX32_ONE;
    }
    m_attach_offset_y += m_speed.y;
    if (m_attach_offset_y < 0)
        m_attach_offset_y = 0;
    /* The attached actor is the tornado: enter_tornado, the only way
       into this state, is called only by daTor_c with itself. */
    if (m_attach_offset_y > ((daTor_c *)m_attached_actor)->md_cc_ac_c.height || (m_clsn_flags & 4) != 0) {
        m_state_phase = 0;
        this->change_state(st_spin);
        if (m_speed.y < FX32_CONST(20))
            m_speed.y = FX32_CONST(20);
        return 1;
    }
    if (m_angle_y_speed < DEG(67.5))
        m_angle_y_speed += DEG(1.40625);
    m_angle.y += m_angle_y_speed;
    {
        int v = m_angle_y_speed;
        if (v >= FX32_CONST(1)) v = FX32_CONST(1);
        {
            int k = (u16)v >> 4;
            int sinv = FX_SinCosTable_[k * 2 + 1];
            int cosv = FX_SinCosTable_[k * 2];
            pos.x = FX_MUL(sz, cosv) + (m_attached_actor->m_pos.x + FX_MUL(sx, sinv));
            pos.z = FX_MUL(sz, sinv) + (m_attached_actor->m_pos.z - FX_MUL(sx, cosv));
            pos.y = m_attach_offset_y + m_attached_actor->m_pos.y;
        }
    }
    dBgCh_Gnd rc;
    clsn_pos = pos;
    clsn_pos.y += FX32_CONST(100);
    rc.set_obj_and_pos(clsn_pos, this);
    if (rc.detect_clsn() != 0) {
        m_pos.x = pos.x;
        m_pos.y = pos.y;
        m_pos.z = pos.z;
    } else {
        if (m_pos.y >= m_ground_y)
            m_pos.y = pos.y;
        else
            m_pos.y = m_ground_y;
    }
    advance_anims();
    return 1;
}

int daPly_c::st_tornado_spin_init() {
    extern dCamera_c *g_camera;
    release_held_actor();
    this->set_anim(PLAYER_ANIM_SPIN_JUMP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_speed.y = 0;
    m_vert_accel = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    g_camera->set_carried_state(m_player_no);
    m_attach_offset_y = m_pos.y - m_attached_actor->m_pos.y;
    Audio::play_char_voice(m_character, NCS_SE_VO_TATSUMAKI, m_cam_space_pos);
    return 1;
}

int daPly_c::is_tornado_spinning() {
    return this->is_state(st_tornado_spin);
}

/* Caught by a tornado: unless under no-control, already spinning in one or in
 * the crazed-crate state, attach to it and enter st_tornado_spin. */
int daPly_c::enter_tornado(dActor_c *tornado) {
    if (m_is_no_control != 0 || is_state(st_tornado_spin) || is_state(st_crazed_crate))
        return 0;
    m_attached_actor = tornado;
    change_state(st_tornado_spin);
    return 1;
}

int daPly_c::st_balloon_cleanup() {
    end_balloon();
    return 1;
}

/* Spring step of st_balloon_main's sway: r2 is the angular speed and r1 the angle; the speed is
 * damped by 0x20 beyond +-0x100, pulled back by 0x10 against the angle's sign, then added to the
 * angle. Called for the z roll with m_angle_y_speed and the x pitch with m_angle_x_speed. */
void daPly_c::update_balloon_wobble(short *angle, short *velocity) {
    if (*velocity >= BALLOON_WOBBLE_LIMIT)
        *velocity -= BALLOON_WOBBLE_DAMP;
    if (*velocity <= -BALLOON_WOBBLE_LIMIT)
        *velocity += BALLOON_WOBBLE_DAMP;
    if (*angle < 0)
        *velocity += BALLOON_WOBBLE_PULL;
    else
        *velocity -= BALLOON_WOBBLE_PULL;
    *angle = *angle + *velocity;
}

/* Balloon bounce sound: st_balloon_main calls it on a bounce; unless the m_state_arg cooldown
 * (which st_balloon_main counts down) is still running it plays sound 0xbd at m_cam_space_pos and
 * arms a 0x1e frame cooldown. */
void daPly_c::play_balloon_bounce_sound() {
    if (m_state_arg)
        return;
    Audio::play_bank0(NCS_SE_PT_BALOON_BOUND, m_cam_space_pos);
    m_state_arg = BALLOON_BOUNCE_SOUND_FRAMES;
}

/* Balloon (wing-cap style) flight, per frame. Bails out to one of two states
 * when the balloon timer runs out or the global flag says so; otherwise the
 * A-button bit adds lift in one of two bands, a collision bit bounces the
 * player off a wall by reflecting m_prev_angle.y, and the pitch/roll pair is
 * driven from the turn rate.
 */
/* local extern: the call passes an untyped this, so it cannot use the header method. */

s32 daPly_c::st_balloon_main() {
    extern s16 g_controller_inputs_pressed[];
    extern s16 g_controller_inputs_mag[];
    if (m_state_arg != 0) {
        m_state_arg--;
    }
    m_peak_y = m_pos.y;
    m_vert_accel = 0;
    m_terminal_velocity = -FX32_CONST(12);
    approach_linear(m_speed.y, -FX32_CONST(6), FX32_CONST(0.5));

    if (m_balloon_timer == 0) {
        end_balloon();
        this->change_state(st_fall);
        return 1;
    }

    u16 flags = g_controller_inputs[g_active_player_slot].pressed;
    if (flags & PLAYER_INPUT_CROUCH) {
        end_balloon();
        this->change_state(st_ground_pound);
        return 1;
    }

    if ((flags & 2) && m_state_wait_timer == 0) {
        if (m_state_timer == 0) {
            m_speed.y += FX32_CONST(12);
            if (m_speed.y < FX32_CONST(12))
                m_speed.y = FX32_CONST(12);
            if (m_speed.y > FX32_CONST(16))
                m_speed.y = FX32_CONST(16);
        } else {
            m_speed.y += FX32_CONST(6);
            if (m_speed.y < FX32_CONST(6))
                m_speed.y = FX32_CONST(6);
            if (m_speed.y > FX32_CONST(12))
                m_speed.y = FX32_CONST(12);
        }
        Audio::play_bank0(NCS_SE_PT_BALOON_JUMP, m_cam_space_pos);
        m_state_timer = 8;
    }

    if (m_clsn_flags & 2) {
        s16 ang = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z);
        s16 diff = angle_delta(ang, m_prev_angle.y);
        if (diff > DEG(90)) {
            this->play_balloon_bounce_sound();
            m_prev_angle.y = (s16)((ang * 2 + DEG(180)) - m_prev_angle.y);
            m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(1.25));
            if (m_horz_speed > FX32_CONST(20))
                m_horz_speed = FX32_CONST(20);
            if (m_horz_speed < FX32_CONST(4))
                m_horz_speed = FX32_CONST(4);
            s32 idx = ((u16)diff >> 4) * 2;
            s16 t0 = FX_SinCosTable_[idx + 1];
            s32 v1 = FX_MUL(m_horz_speed, t0);
            s32 v = FX_MUL(v1, FX32_CONST(0.0390625));
            s16 t1 = FX_SinCosTable_[idx];
            m_angle_y_speed = (s16)FX_MUL(t1, v);
            m_angle_x_speed = (s16)FX_MUL(t0, v);
        }
    }

    u8 mode = m_clsn_flags;
    if (mode & 1) {
        s32 g = m_prev_vert_speed;
        if (g < 0) {
            m_speed.y = -FX_MUL(g, FX32_CONST(2.5));
            this->play_balloon_bounce_sound();
        }
    } else if (mode & 4) {
        s32 g = m_prev_vert_speed;
        if (g > 0) {
            m_speed.y = -(s32)((((long long)g << 14) + FX32_CONST(0.5)) >> 12);
            m_state_wait_timer = 30;
            this->play_balloon_bounce_sound();
        }
    }

    if (m_speed.y >= FX32_CONST(10))
        m_speed.y = FX32_CONST(10);

    s32 target_speed = 0;
    if (g_controller_inputs[g_active_player_slot].mag != 0) {
        approach_angle(&m_prev_angle.y, m_desired_angle_y, 32, DEG(45), 16);
        target_speed = FX32_CONST(16);
    }
    approach_linear2(m_angle.y, m_prev_angle.y, DEG(2.8125));
    approach_linear(m_horz_speed, scale_by_stick_mag(target_speed, 0), FX32_CONST(0.0625));
    update_balloon_wobble(&m_angle.z, &m_angle_y_speed);
    update_balloon_wobble(&m_angle.x, &m_angle_x_speed);
    m_prev_vert_speed = m_speed.y;
    m_models.m_anm_model1.advance();
    return 1;
}

int daPly_c::st_balloon_init() {
    extern dCamera_c *g_camera;
    extern int g_b_mario_start_animation_file[];
    release_held_actor();
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    if (m_speed.y >= FX32_CONST(16))
        m_speed.y = FX32_CONST(16);
    if (m_speed.y <= -FX32_CONST(16))
        m_speed.y = -FX32_CONST(16);
    m_horz_speed = 0;
    m_model_offset_y = FX32_CONST(100);
    g_camera->set_float_state(m_player_no);
    m_angle_y_speed = DEG(1.40625);
    m_angle_x_speed = DEG(1.40625);
    m_prev_vert_speed = m_speed.y;
    m_models.m_anm_model1.set_anim((BCAFile *)((void *)g_b_mario_start_animation_file[1]), PLAYER_ANIM_FLAG_ONCE,
                               FX32_ONE, 0);
    m_models.m_anm_model1.curr_frame = 0;
    return 1;
}

// local extern: this file's local FxVec3/fx32 shadow the shared headers, so it cannot include daPly_c.h and use the member

void daPly_c::end_balloon() {
    m_balloon_timer = 0;
    if (m_is_balloon != 1)
        return;
    m_is_balloon = 0;
    m_opacity = PLAYER_OPACITY_MAX;
    end_powerup_music(NCS_BGM_BALLOON);
    FxVec3 v;
    v.x = m_pos.x;
    v.y = m_pos.y;
    v.z = m_pos.z;
    v.y = m_pos.y + FX32_CONST(80);
    coop_particle_simple(PTCL_BALLOON_POWER_A, v.x, v.y, v.z);
    coop_particle_simple(PTCL_BALLOON_POWER_B, v.x, v.y, v.z);
    Audio::play_bank0(NCS_SE_PT_BALOON_RET, m_cam_space_pos);
}

void daPly_c::init_balloon_mario() {
    FxVec3 v;

    if (m_is_balloon != 0) return;

    end_all_powerups();
    m_is_balloon = 1;
    m_balloon_timer = 600;
    this->change_state(st_balloon);
    start_powerup_music(NCS_BGM_BALLOON);
    start_event(2);

    v.x = m_pos.x;
    v.y = m_pos.y;
    v.z = m_pos.z;
    v.y = m_pos.y + FX32_CONST(80);
    coop_particle_simple(PTCL_BALLOON_POWER_A, v.x, v.y, v.z);
    coop_particle_simple(PTCL_BALLOON_POWER_B, v.x, v.y, v.z);

    Audio::play_bank0(NCS_SE_PT_BALOON_CHG, m_cam_space_pos);
}

int daPly_c::st_wind_carry_main() {

    if (m_is_airborne == 0) {
        this->play_landing_sound_once();
        this->change_state(st_dive);
        this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_speed.y = 0;
        return 1;
    }

    update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
    {
        int val = m_pos.y + FX32_CONST(1300);
        if (m_surface_type == SURFACE_TYPE_WIND && val > -FX32_CONST(8500) && val < FX32_CONST(2200)) {
            int speed;
            if (val < 0)
                speed = FX32_CONST(50);
            else
                speed = FX32_CONST(10000) / ((val + FX32_CONST(200)) >> 12);
            if (m_speed.y < speed) {
                int *p = &this->m_speed.y;
                *p = *p + (speed >> 3);
                if (m_speed.y > speed)
                    m_speed.y = speed;
            }
        }
    }

    if (m_state_step == 0 && finished_anim() != 0) {
        this->set_anim(PLAYER_ANIM_SHOOT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        {
            u8* q = &this->m_state_step;
            *q = *q + 1;
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_wind_carry_init() {
    extern dCamera_c *g_camera;
    drop_held_obj();
    this->set_anim(PLAYER_ANIM_JUMP_TO_FLY, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    g_camera->set_float_state(m_player_no);
    return 1;
}

/* In a wind column: flow particle and sound, and st_wind_carry when airborne. */
int daPly_c::try_enter_wind_carry() {
    int t = m_pos.y + FX32_CONST(1300);
    if (t < -FX32_CONST(8500))
        return 0;
    {
        Vector316f v;
        v.z = 0;
        v.y = FX32_CONST(1);
        v.x = v.z;
        coop_wind_flow(v); /* sm64ds-coop (1.4): ours marked for our copies (coop_flow_mine) */
    }
    m_surface_sound_handle = Audio::play_long(m_surface_sound_handle, 3, NCS_SE_SCL_BLOWUP_WIND, m_cam_space_pos, 0);
    if (is_state(st_wind_carry) || is_state(st_cannon) || is_state(daPly_c::s_state_owl) ||
        m_is_metal || m_is_mega || m_is_no_control || m_is_airborne == 0)
        return 0;
    if (is_flying() != 0 || m_is_balloon != 0) {
        if (t < FX32_CONST(2200))
            m_pos.y += FX32_CONST(8);
        return 0;
    }
    change_state(st_wind_carry);
    return 1;
}

int daPly_c::st_jump_quicksand_main() {

    u8 t = m_state_work;
    m_state_work++;
    if (t < 6) {
        m_sink_depth -= FX_MUL((7 - m_state_work) << 12, FX32_TRUNC(0.8));
        if (m_sink_depth < FX32_CONST(1))
            m_sink_depth = FX32_CONST(1.0625);
    } else {
        this->change_state(st_land);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_jump_quicksand_init() {
    m_jumped_from_quicksand = 1;
    this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_state_work = 0;
    m_speed.y = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    return 1;
}

/* Leaving the cannon clears bit 0x20 of the body collider flags. */
int daPly_c::st_cannon_cleanup() {
    md_cc_ac_pos_c.flags &= ~DCC_GROUND_POUND;
    return 1;
}

int daPly_c::st_cannon_main() {
    extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
    extern u16 g_controller_inputs_pressed[];
    extern dCamera_c *g_camera;
    switch (m_state_step) {
    case 0:
        break;
    case 1: {
        if ((g_controller_inputs[g_active_player_slot].pressed & 3) == 0)
            break;

        dCamera_c *p = g_camera;
        m_prev_angle.y = coop_cannon_yaw(m_player_no) + DEG(180); /* sm64ds-coop: the other's own pitch */
        m_angle.y = m_prev_angle.y;

        int ang = (u16)p->m_angle_x;
        int j = ang >> 4;
        m_horz_speed = FX_MUL(FX_SinCosTable_[j * 2 + 1], FX32_CONST(100));
        m_speed.y = FX_MUL(FX_SinCosTable_[j * 2], FX32_CONST(100));
        m_angle.x = 0;
        m_state_step = 2;
        m_opacity = PLAYER_OPACITY_MAX;
        m_is_body_clsn_enabled = 1;
        md_cc_ac_pos_c.flags |= DCC_GROUND_POUND;
        coop_cannon_fly(p, m_player_no); /* sm64ds-coop: our camera's pitch back */
        play_bank3_sound_at_position(NCS_SE_SCT_THO_LAUNCH, &m_cam_space_pos);
        Audio::play_bank0(NCS_SE_PT_GO_UP, m_cam_space_pos);
        Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_T0, m_cam_space_pos);
        clear_no_control();
        m_is_control_disabled = 0;
        break;
    }
    case 2:
        if ((m_clsn_flags & 6) != 0) {
            start_wall_bonk((short)(m_angle.y + DEG(180)));
            return 1;
        }
        if (m_is_airborne == 0) {
            if (m_state_work != 0) {
                this->change_state(st_stomach_slide);
                return 1;
            }
            this->change_state(st_stomach_slide);
            m_is_airborne = 1;
            m_land_sound_played = 0;
            m_speed.y = FX32_CONST(10);
            return 1;
        }
        if (m_has_wings != 0 && m_speed.y < 0) {
            this->set_anim(PLAYER_ANIM_SHOOT_TO_FLY, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            m_state_step = 3;
            return 1;
        }
        m_horz_speed -= FX32_CONST(0.03125);
        if (m_horz_speed < FX32_CONST(10))
            m_horz_speed = FX32_CONST(10);
        if (m_speed.y >= 0)
            coop_dust_at(m_pos.x, m_pos.y, m_pos.z);
        if (m_state_work == 0)
            m_angle.x = CoreLib::atan2(m_horz_speed >> 8, m_speed.y >> 8) - DEG(90);
        advance_anims();
        // fall through
    case 3:
        if (this->finished_anim()) {
            m_state_step = 1;
            this->change_state(st_fly);
        }
        advance_anims();
        break;
    }
    return 1;
}

int daPly_c::st_cannon_init() {
    disable_interaction();
    m_is_underwater = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    release_held_actor();
    m_state_step = 0;
    this->set_anim(PLAYER_ANIM_SHOOT, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_vert_accel = -FX32_CONST(1.125);
    m_opacity = 0;
    m_is_body_clsn_enabled = 0;
    m_state_work = 0;
    m_is_control_disabled = 1;
    return 1;
}

extern "C" {
extern daPly_c::MachineState st_cannon;
}

int daPly_c::is_inside_of_cannon() {

    if (!this->is_state(st_cannon))
        return 0;
    if (m_state_step != 2)
        return 1;
    return 0;
}

extern "C" {
extern daPly_c::MachineState st_cannon;
}

int daPly_c::is_being_shot_out_of_cannon() {

    if (!this->is_state(st_cannon))
        return 0;
    if (m_state_step == 2)
        return 1;
    return 0;
}

extern "C" {
int player_start_cannon_aim(daPly_c *player) {
    extern dCamera_c *g_camera;
    if (player->m_state_step)
        return 0;
    player->m_state_step = 1;
    coop_cannon_inside(g_camera, player->m_player_no); /* sm64ds-coop: the aim starts (any player) */
    return 1;
}
}


int daPly_c::try_enter_cannon_state() {
    extern dCamera_c *g_camera;
    if (m_is_no_control != 0 || coop_cannon_busy(this) != 0 || is_state(st_ledge_hang) != 0) { /* sm64ds-coop: one rider per cannon */
        return 0;
    }
    m_state_step = 0;
    change_state(st_cannon);
    g_camera->set_enter_cannon_state(m_player_no);
    return 1;
}

int daPly_c::st_owl_cleanup() {
    end_state_music(NCS_BGM_OWLFLY);
    m_held_obj = 0;
    return 1;
}

int daPly_c::st_owl_main() {
    extern unsigned char g_controller_inputs_held[];
    extern char g_controller_inputs_mag[];
    extern dCamera_c *g_camera;
    unsigned char st;

    m_peak_y = m_pos.y;
    st = m_state_step;
    if (st != 2 && st != 3) {
        if (m_held_obj == 0 || (g_controller_inputs[g_active_player_slot].held & 2) == 0 || (m_clsn_flags & 2)) {
            this->change_state(st_fall);
            return 1;
        }
    }

    switch (st) {
    case 0:
        if (m_attach_offset_y <= m_pos.y) {
            (this->m_state_step)++;
            m_vert_accel = -FX32_CONST(2.75);
        }
        if (m_is_airborne != 0) {
            if (m_speed.y < 0) {
                approach_linear(m_speed.y, FX32_CONST(60), FX32_CONST(8));
            } else {
                approach_linear(m_speed.y, FX32_CONST(60), FX32_CONST(2));
            }
        } else {
            m_speed.y = FX32_CONST(8);
            m_is_airborne = 1;
            m_land_sound_played = 0;
        }
        approach_angle(&m_angle.y, m_angle_y_speed, 16, DEG(1.40625), 0);
        break;

    case 1:
    case 4: {
        int frame = (u16)((u32)((daOwl_c *)m_held_obj)->m_anm_model.curr_frame >> 12);
        short ang = (frame + 11) * DEG_TRUNC(18);
        m_speed.y = FX_CosIdx((u16)ang >> 4) * 10;
        m_horz_speed = FX32_CONST(20);
        if (g_controller_inputs[g_active_player_slot].mag != 0) {
            approach_angle(&m_angle.y, m_desired_angle_y, 32, DEG(1.40625), 0);
        }
        if (m_state_step == 1) {
            if (m_attach_offset_y - FX32_CONST(3800) > m_pos.y) {
                m_owl_far_camera = 1;
                coop_owl_message(this); /* sm64ds-coop: its message and camera, on its own console */
                m_vert_accel = 0;
                disable_interaction();
                m_state_step = 2;
            }
        } else {
            if (m_state_timer == 0) {
                this->change_state(st_fall);
                return 1;
            }
        }
        break;
    }

    case 2:
        m_horz_speed = 0;
        m_speed.y = m_horz_speed;
        if (!coop_talk_waiting(this)) {
            m_state_step = 3;
            coop_owl_carry(this);
        }
        break;

    case 3:
        if (!coop_camera_wait()) {
            m_state_step = 4;
            m_state_timer = 60;
            clear_no_control();
            m_owl_far_camera = 0;
        }
        break;
    }

    if (this->finished_anim()) {
        this->set_anim(PLAYER_ANIM_MONKEY_WAIT_R, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    m_prev_angle.y = m_angle.y;
    advance_anims();
    return 1;
}

int daPly_c::st_owl_init() {
    extern dCamera_c *g_camera;
    m_terminal_velocity = -FX32_CONST(75);
    m_vert_accel = 0;
    m_state_step = 0;
    m_horz_speed = 0;
    this->set_anim(PLAYER_ANIM_MONKEY_START, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    g_camera->set_carried_state(m_player_no);
    start_state_music(NCS_BGM_OWLFLY);
    return 1;
}

/* (WP-H: coop_world/w_mount.inc's coop_wph_release_owl, retail's there: a puppet lets go on its own console only) */
extern "C" int coop_wph_release_owl(daPly_c *p);
asm int daPly_c::release_owl() {
    b coop_wph_release_owl
}

/* daOwl_c: -1 when the player does not hang from it, else whether he lets go. */
int daPly_c::get_owl_grip_state() {
    if (!this->is_state(daPly_c::s_state_owl) || this->m_held_obj == 0)
        return -1;
    return this->m_state_step != 0;
}

int daPly_c::grab_owl(dActor_c *obj, FxVec3 *pos) {
    extern u16 g_controller_inputs_held[];
    if (this->m_is_mega != 0 || this->m_is_balloon != 0)
        return 0;
    if ((g_controller_inputs[g_active_player_slot].held & 2) == 0)
        return 0;
    if (this->m_held_obj != 0)
        return 0;
    this->change_state(daPly_c::s_state_owl);
    this->m_held_obj = obj;
    this->m_attach_offset_y = pos->y;
    this->m_angle_y_speed = vec3_horz_angle(&this->m_pos, pos);
    return 1;
}

/* st_fly_main's motion update: stores the speed magnitude sqrt(speed.y^2 + horz^2) in
 * m_prev_vert_speed; eases the pitch rate m_angle_x_speed (stick Y, scaled by that speed / 5) and the
 * yaw rate m_angle_y_speed (stick X, speed / 4) with approach_linear2; adds the yaw rate to
 * m_prev_angle.y and sets the roll m_prev_angle.z = -m_angle_y_speed * 0x14; decays the speed with the
 * pitch and turn, drifts the pitch with the speed and clamps it to +-0x2aaa, derives m_speed.y
 * and m_horz_speed from speed * sin/cos of the pitch, and copies the angles to m_angle with the
 * visual pitch clamped by speed. */
void daPly_c::update_fly_motion() {
    typedef unsigned long long u64;
    int vb = this->m_speed.y;
    int va = this->m_horz_speed;
    int b = vb >> 8;
    int sq = b * b;
    int a = va >> 8;
    sq += a * a;
    this->m_prev_vert_speed = CoreLib::sqrt((u64)sq) << 8;

    {
        s16 tval = g_controller_inputs[g_active_player_slot].ny;
        int div5 = this->m_prev_vert_speed / 5;
        int v = FX_MUL((tval >> 6), div5);
        if (v < -32768) v = -32768;
        if (v >= 32768) v = S16_MAX;

        if (v > 0) {
            if (this->m_angle_x_speed < 0) {
                this->m_angle_x_speed += 64;
                if (this->m_angle_x_speed > 32)
                    this->m_angle_x_speed = 32;
            } else {
                s16 step;
                if (this->m_angle_x_speed < v)
                    step = 32;
                else
                    step = 64;
                approach_linear2(this->m_angle_x_speed, (s16)v, step);
            }
        } else if (v < 0) {
            if (this->m_angle_x_speed > 0) {
                this->m_angle_x_speed -= 64;
                if (this->m_angle_x_speed < -32)
                    this->m_angle_x_speed = -32;
            } else {
                s16 step;
                if (this->m_angle_x_speed < v)
                    step = 64;
                else
                    step = 32;
                approach_linear2(this->m_angle_x_speed, (s16)v, step);
            }
        } else {
            approach_linear2(this->m_angle_x_speed, 0, 64);
        }
    }

    {
        int u2 = this->m_prev_vert_speed;
        s16 tval2 = g_controller_inputs[g_active_player_slot].nx;
        int quarter = u2 / 4;
        int v2 = 0 - FX_MUL((tval2 >> 6), quarter);
        if (v2 < -32768) v2 = -32768;
        if (v2 >= 32768) v2 = S16_MAX;

        if (v2 > 0) {
            if (this->m_angle_y_speed < 0) {
                this->m_angle_y_speed += 64;
                if (this->m_angle_y_speed > 16)
                    this->m_angle_y_speed = 16;
            } else {
                s16 step;
                if (this->m_angle_y_speed < v2)
                    step = 16;
                else
                    step = 32;
                approach_linear2(this->m_angle_y_speed, (s16)v2, step);
            }
        } else if (v2 < 0) {
            if (this->m_angle_y_speed > 0) {
                this->m_angle_y_speed -= 64;
                if (this->m_angle_y_speed < -16)
                    this->m_angle_y_speed = -16;
            } else {
                s16 step;
                if (this->m_angle_y_speed < v2)
                    step = 32;
                else
                    step = 16;
                approach_linear2(this->m_angle_y_speed, (s16)v2, step);
            }
        } else {
            approach_linear2(this->m_angle_y_speed, 0, 64);
        }
    }

    this->m_prev_angle.y += this->m_angle_y_speed;
    this->m_prev_angle.z = (s16)((0 - this->m_angle_y_speed) * 20);

    this->m_prev_vert_speed -= ((this->m_prev_angle.x >> 1) + DEG(1.40625));
    if (this->m_prev_vert_speed < 0)
        this->m_prev_vert_speed = -this->m_prev_vert_speed;

    {
        int *p = &this->m_prev_vert_speed;
        *p -= (FX32_CONST(1) - FX_SinCosTable_[((u16)(this->m_angle_y_speed) >> 4) * 2 + 1]) >> 1;
    }
    if (this->m_prev_vert_speed < 0)
        this->m_prev_vert_speed = 0;

    if (this->m_prev_vert_speed > FX32_CONST(16)) {
        this->m_prev_angle.x += ((this->m_prev_vert_speed - FX32_CONST(32.0)) * 6) >> 12;
    } else if (this->m_prev_vert_speed <= FX32_CONST(4)) {
        this->m_prev_angle.x -= DEG(8.4375);
    } else {
        this->m_prev_angle.x += ((this->m_prev_vert_speed - FX32_CONST(32.0)) * 10) >> 12;
    }

    this->m_prev_angle.x += this->m_angle_x_speed;
    if (this->m_prev_angle.x > DEG_TRUNC(60))
        this->m_prev_angle.x = DEG_TRUNC(60);
    if (this->m_prev_angle.x < -DEG_TRUNC(60))
        this->m_prev_angle.x = -DEG_TRUNC(60);

    this->m_speed.y =
        FX_MUL(this->m_prev_vert_speed, FX_SinCosTable_[((u16)this->m_prev_angle.x >> 4) * 2]);
    this->m_horz_speed =
        FX_MUL(this->m_prev_vert_speed, FX_SinCosTable_[((u16)this->m_prev_angle.x >> 4) * 2 + 1]);

    {
        this->m_angle.x = this->m_prev_angle.x;
        this->m_angle.y = this->m_prev_angle.y;
        this->m_angle.z = this->m_prev_angle.z;
        s16 r = (s16)(0 - this->m_prev_angle.x);
        int spd = this->m_prev_vert_speed;
        int t = spd >> 5;
        if (t >= FX32_CONST(1)) t = FX32_CONST(1);
        s16 P = (s16)FX_MUL(t, 10922U);
        if (r > P) r = P;
        if (r < -P) r = (s16)(-P);
        this->m_angle.x = r;
    }
}

int daPly_c::st_fly_main() {
    extern u16 g_controller_inputs_pressed;
    extern u16 g_controller_inputs_held;
    m_peak_y = m_pos.y;

    if ((g_controller_inputs[g_active_player_slot].pressed & PLAYER_INPUT_CROUCH) != 0) {
        if (has_swallowable_mouth_obj() != 0) {
            this->change_state(st_swallow);
        } else {
            this->change_state(st_ground_pound);
        }
        return 1;
    }

    if (m_has_wings == 0) {
        this->change_state(st_fall);
        return 1;
    }
    if (m_is_airborne == 0) {
        this->play_landing_sound_once();
        this->change_state(st_dive);
        this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_speed.y = 0;
        return 1;
    }

    if (this->is_anim(PLAYER_ANIM_JUMP_TO_FLY) != 0) {
        if (m_speed.y > FX32_CONST(32)) {
            m_vert_accel = -FX32_CONST(3.25);
            if (m_speed.y >= 0) {
                if ((g_controller_inputs[g_active_player_slot].held & 2) == 0) {
                    m_vert_accel = -FX32_CONST(8);
                }
            } else {
                m_vert_accel = -FX32_CONST(2);
                this->m_horz_speed = this->m_horz_speed + FX32_CONST(0.875);
            }
            if (this->finished_anim() != 0) {
                m_vert_accel = 0;
                m_terminal_velocity = -FX32_CONST(75);
                this->set_anim(PLAYER_ANIM_FLY_POSE, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            }
        } else {
            m_vert_accel = 0;
            m_terminal_velocity = -FX32_CONST(75);
            (this)->update_fly_motion();
        }
    } else {
        (this)->update_fly_motion();
    }

    Vector316f dir;
    FxVec3 joint_pos;
    {
        s16 n = FX_SinCosTable_[((u16)m_prev_angle.x >> 4) * 2 + 1];
        s32 neg_cos_pitch = (s16)-n;
        s16 t = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2];
        dir.x = (s16)FX_MUL(neg_cos_pitch, t);
        dir.y = FX_SinCosTable_[((u16)m_angle.x >> 4) * 2];
        s16 t2 = FX_SinCosTable_[((u16)m_angle.y >> 4) * 2 + 1];
        dir.z = (s16)FX_MUL(neg_cos_pitch, t2);
    }

    if (m_prev_vert_speed >= FX32_CONST(40)) {
        m_particle1 = coop_particle_new(m_particle1, PTCL_FLY_BODY, m_pos.x, m_pos.y, m_pos.z, &dir, 0);
    }

    if (m_prev_vert_speed >= FX32_CONST(48)) {
        if (m_prev_angle.x > DEG(11.25)) {
            if (m_state_arg == 0) {
                Audio::play_bank0(NCS_SE_PT_GO_UP, m_cam_space_pos);
                play_jump_sound(2);
                m_state_arg++;
            }
            {
                Mat4x3 *bone =
                    &m_models.m_body_models[this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                         ->data.transforms[14];
                dExtAnmModel_c *m2 =
                    m_models.m_body_models[this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
                MTX_MultVec43(&bone->t, &m2->mat4x3, &joint_pos);
                vec3_mul_scalar_in_place(&joint_pos, FX32_CONST(8));
                m_particle2 = coop_particle_new(m_particle2, PTCL_FLY_JOINT, joint_pos.x, joint_pos.y,
                                                   joint_pos.z, (const Vector316f *)(&dir), 0);
            }
            {
                Mat4x3 *bone =
                    &m_models.m_body_models[this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)]
                         ->data.transforms[11];
                dExtAnmModel_c *m2 =
                    m_models.m_body_models[this->get_body_model_id(this->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
                MTX_MultVec43(&bone->t, &m2->mat4x3, &joint_pos);
                vec3_mul_scalar_in_place(&joint_pos, FX32_CONST(8));
                m_particle3 = coop_particle_new(m_particle3, PTCL_FLY_JOINT, joint_pos.x, joint_pos.y,
                                                   joint_pos.z, (const Vector316f *)(&dir), 0);
            }
        }
    } else {
        m_state_arg = 0;
    }

    {
        s32 v = m_prev_vert_speed;
        s32 r1 = (v / FX32_ONE) * 3;
        if (r1 >= FLY_LOOP_PITCH_MAX) {
            r1 = FLY_LOOP_PITCH_MAX;
        }
        m_looping_sound_handle = sound_keep_looping_at_with_pitch(m_looping_sound_handle, 0, NCS_SE_PL_FLY_LV, 3, r1, &m_cam_space_pos, 0);
    }
    advance_anims();
    return 1;
}


int daPly_c::st_fly_init() {
    extern dCamera_c *g_camera;
    m_angle_x_speed = 0;
    m_angle_y_speed = 0;
    m_prev_angle.x = 0;
    m_prev_angle.z = 0;
    m_prev_angle.y = m_angle.y;
    release_held_actor();
    if (m_state_step == 0) {
        m_speed.y = FX32_CONST(93);
        this->set_anim(PLAYER_ANIM_JUMP_TO_FLY, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_terminal_velocity = -FX32_CONST(4);
    } else {
        m_vert_accel = 0;
        this->set_anim(PLAYER_ANIM_FLY_POSE, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
    g_camera->set_fly_state(m_player_no);
    return 1;
}

void daPly_c::end_wings() {
    if (m_has_wings == 0)
        return;
    m_has_wings = 0;
    if (!IsVsMode()) {
        if ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0)
            return;
        if (is_castle_fall_cutscene_running())
            return;
    }
    end_powerup_music(NCS_BGM_MUTEKI);
}

void daPly_c::init_wing_feathers(bool b_) {
    int b = b_;

    if (!IsVsMode()) {
        if (create_param != PLAYER_CHAR_MARIO) return;
    }
    end_mega();
    m_has_wings = 1;
    m_powerup_timer = 1800;
    {
        if (!IsVsMode())
            start_powerup_music(NCS_BGM_MUTEKI);
        else
            start_powerup_music(NCS_BGM_VSMUTEKI);
    }
    if (b == 0) return;
    start_event(1);
}

int daPly_c::is_flying() {
    return is_state(st_fly) != 0;
}

void daPly_c::spawn_landing_run_dust() {
    if (g_controller_inputs[g_active_player_slot].mag < FX32_CONST(0.375))
        return;
    spawn_ground_dust();
}

int daPly_c::st_land_main() {
    extern u16 g_controller_inputs_pressed[];
    extern u16 g_controller_inputs_held[];
    extern s16 g_controller_inputs_mag[];
    if (should_begin_sliding()) {
        begin_sliding(3);
        update_sliding(FX32_CONST(4));
        return 1;
    }

    spawn_landing_run_dust();
    u16 state_flags = m_state_flags;

    if ((u16)(state_flags & PLAYER_SF_TALK_PENDING) == 0) {
        if ((g_controller_inputs[g_active_player_slot].pressed & 2) || (u16)(state_flags & PLAYER_SF_JUMP_BUFFERED) != 0) {
            m_state_flags &= ~PLAYER_SF_JUMP_BUFFERED;
            if (was_state(&st_long_jump) != 0 &&
                (g_controller_inputs[g_active_player_slot].held & PLAYER_INPUT_CROUCH) && m_horz_speed >= 0) {
                this->change_state(st_long_jump);
                return 1;
            }
            if (this->is_anim(PLAYER_ANIM_TJMP2) != 0) {
                m_angle.y = m_prev_angle.y;
            }
            if (is_holding_object(this)) {
                m_jump_combo_timer = 0;
            }
            this->change_state(st_jump);
            return 1;
        }
        if (try_resume_mouthful() != 0) {
            return 1;
        }
        if (g_controller_inputs[g_active_player_slot].pressed & 1) {
            return begin_attack();
        }
    } else {
        m_state_flags &= ~PLAYER_SF_JUMP_BUFFERED;
    }

    approach_linear(m_horz_speed, scale_by_stick_mag(scale_by_char_factor(FX32_CONST(32)), 0), FX32_CONST(4));

    if (was_state(&st_back_flip) != 0) {
        m_horz_speed = 0;
    }

    if (m_state_timer == 0) {
        if ((g_controller_inputs[g_active_player_slot].mag != 0) || (this->finished_anim() != 0)) {
            if (this->is_anim(PLAYER_ANIM_BROAD_JUMP_END) != 0) {
                this->set_anim(PLAYER_ANIM_SQUAT_END, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            } else {
                if (this->is_anim(PLAYER_ANIM_TJMP2) != 0) {
                    m_angle.y = (s16)(m_angle.y + DEG(180));
                }
                if ((g_controller_inputs[g_active_player_slot].mag != 0) &&
                    angle_delta(m_angle.y, m_prev_angle.y) >= DEG(90)) {
                    if (angle_delta(m_desired_angle_y, m_angle.y) >= DEG(90)) {
                        m_angle.y = m_prev_angle.y;
                    } else {
                        m_horz_speed = 0 - m_horz_speed;
                    }
                }
                m_prev_angle.y = m_angle.y;
                this->change_state(st_walk);
                if (this->is_state(st_walk) != 0 && m_state_step != 0 &&
                    m_horz_speed >= scale_by_char_factor(FX32_CONST(28))) {
                    m_spine_rot[2] = DEG(90);
                }
                return 1;
            }
        } else if (was_state(&st_jump) == 0) {
            m_horz_speed = 0;
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_land_init() {
    extern char g_controller_inputs_mag[];
    daPly_c::MachineState *prev_state;

    this->play_landing_sound_once();
    prev_state = m_prev_state;

    if (m_jumped_from_quicksand == 0) {
        int v = m_surface_type;
        if (v >= 6 && v <= 9) {
            int s = m_sink_depth;
            if (s < FX32_CONST(30)) {
                m_sink_depth = FX32_CONST(30);
            }
        }
    }

    int r1;
    if (prev_state == &st_jump) {
        r1 = get_landing_anim();
    } else if (prev_state == &st_fall) {
        r1 = PLAYER_ANIM_LAEND;
    } else if (prev_state == &st_side_flip) {
        r1 = PLAYER_ANIM_TJMP2;
    } else if (prev_state == &st_back_flip) {
        m_prev_angle.y = m_angle.y;
        m_horz_speed = 0;
        r1 = PLAYER_ANIM_BACK_JUMP_END;
    } else if (prev_state == &st_headstand_jump || prev_state == &st_small_launch_up) {
        r1 = PLAYER_ANIM_2JMPED;
    } else if (prev_state == &st_long_jump) {
        r1 = PLAYER_ANIM_BROAD_JUMP_END;
    } else if (prev_state == &st_spin) {
        r1 = PLAYER_ANIM_SPIN_JUMP_END;
    } else {
        r1 = PLAYER_ANIM_JMPED;
    }

    this->set_anim(r1, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);

    int idx = g_active_player_slot;
    short sval = g_controller_inputs[idx].mag;
    if (sval == 0 && (is_anim(PLAYER_ANIM_BACK_JUMP_END) || is_anim(PLAYER_ANIM_ROLL_JUMP_END))) {
        (this)->play_land_voice();
    }
    m_state_step = 0;
    if (prev_state == &st_jump && m_jump_combo_stage == 2) {
        m_state_step = 1;
    }

    m_state_timer = 2;
    if (check_fall_damage() != 2 && m_is_in_shallow_water == 0) {
        this->spawn_mega_landing_puff();
    }

    return 1;
}

int daPly_c::get_landing_anim() {
    if (is_anim(PLAYER_ANIM_LAND) == 0)
        m_jump_combo_timer = 8;
    if (m_is_mega != 0)
        return PLAYER_ANIM_SU_JUMP_END;
    return s_jump_combo_land_anims[m_jump_combo_stage];
}

int daPly_c::st_small_launch_up_main() {

  if(m_is_airborne==0){
    this->change_state(st_land);
  }
  advance_anims();
  return 1;
}

int daPly_c::st_small_launch_up_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_speed.y = FX32_CONST(42);
    m_horz_speed = 0;
    m_angle.x = m_prev_angle.x;
    m_angle.y = m_prev_angle.y;
    m_angle.z = m_prev_angle.z;
    return 1;
}

int daPly_c::st_slope_jump_main() {
    extern unsigned short g_controller_inputs_pressed[];
    approach_linear(m_horz_speed, 0, FX32_CONST(0.5));
    if (m_is_airborne == 0) {
        this->change_state(st_walk);
    }
    if (g_controller_inputs[g_active_player_slot].pressed & 1) {
        m_prev_angle.y = m_angle.y;
        if (m_is_mega == 0) {
            if (create_param == PLAYER_CHAR_YOSHI) {
                this->change_state(st_yoshi_power);
            } else {
                this->change_state(st_dive);
            }
        }
    }
    advance_anims();
    return 1;
}

int daPly_c::st_slope_jump_init() {
    m_jumped_from_quicksand = 0;
    if (try_quicksand_jump())
        return 1;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = FX32_CONST(42);
    apply_quicksand_to_jump();
    if (m_horz_speed > 0) {
        m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(0.75));
    }
    play_jump_sound(0);
    return 1;
}

int daPly_c::try_enter_crazed_crate_state(dActor_c *held) {
    if (held == 0)
        return 0;
    if (!is_actor_id(held, da_ply_actor_batta_block))
        return 0;
    change_state(st_crazed_crate);
    return 1;
}

int daPly_c::st_crazed_crate_cleanup() {
    md_cc_ac_pos_c.flags &= ~DCC_GROUND_POUND;
    m_jump_combo_stage = 0;
    return 1;
}

int daPly_c::st_crazed_crate_main() {
    update_air_movement(FX32_CONST(1), FX32_CONST(1.5));

    if (m_clsn_flags & 2) {
        int atan = CoreLib::atan2(m_wall_normal.x, this->m_wall_normal.z);
        int diff = angle_delta(atan, this->m_angle.y);
        if (diff >= DEG(135)) {
            m_angle.y = (s16)(2 * atan - m_angle.y) + DEG(180);
            m_prev_angle.y = m_angle.y;
            m_pos.x += FX_MUL(m_horz_speed, FX_CosIdx((u16)m_prev_angle.y >> 4));
            m_pos.z += FX_MUL(m_horz_speed, FX_SinIdx((u16)m_prev_angle.y >> 4));
        }
    }

    m_angle.y = m_prev_angle.y;

    if (m_is_airborne == 0) {
        if (m_jump_combo_stage < 2) {
            m_jump_combo_stage++;
            bounce_on_crazed_crate(this->m_jump_combo_stage);
        } else {
            if (create_param == PLAYER_CHAR_YOSHI) {
                if (m_obj_in_mouth != 0) {
                    ((fBase_c *)m_obj_in_mouth)->mark_for_destruction();
                }
                FxVec3 pos;
                pos.x = m_pos.x;
                pos.y = m_pos.y;
                pos.z = m_pos.z;
                this->spawn_coins(pos, 5, FX32_CONST(15), 0);
                clear_mouth_object();
            } else {
                release_held_actor();
            }
            this->change_state(st_stomach_slide);
            this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }
    }

    int horz_speed = m_horz_speed;
    int vert_speed = m_speed.y;
    int atan2 = CoreLib::atan2(horz_speed >> 8, vert_speed >> 8);
    m_angle.x = (s16)(atan2 - DEG(90));

    return 1;
}

void daPly_c::bounce_on_crazed_crate(int a) {
    m_speed.y = s_crazed_crate_bounce_vert_speeds[a];
    m_horz_speed = s_crazed_crate_bounce_horz_speeds[a];
    if (a != 0)
        landing_dust(true);
    if (a != 2)
        play_bank3_sound_at(NCS_SE_SCT_BOXJUMP_S, &m_cam_space_pos);
    else
        play_bank3_sound_at(NCS_SE_SCT_BOXJUMP_L, &m_cam_space_pos);
}

int daPly_c::st_crazed_crate_init() {
  m_jumped_from_quicksand = 0;
  m_is_in_air_state = 1;
  m_is_fall_screaming = 0;
  m_jump_combo_stage = 0;
  m_is_airborne = 1;
  m_land_sound_played = 0;
  this->set_anim(PLAYER_ANIM_SLPBK, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
  bounce_on_crazed_crate(m_jump_combo_stage);
  m_prev_angle.y = m_angle.y;
  md_cc_ac_pos_c.flags |= DCC_GROUND_POUND;
  return 1;
}

void daPly_c::spin_bounce(fx32 f) {
    if (this->is_state(st_ground_pound))
        return;
    if (this->get_health() == 0)
        return;
    this->m_speed.y = f;
    Audio::play_char_voice(this->m_character, NCS_SE_VO_POIN, this->m_cam_space_pos);
    Audio::play_bank0(NCS_SE_PT_STEP_HIT, this->m_cam_space_pos);
    this->m_state_phase = 1;
    this->change_state(st_spin);
}

int daPly_c::is_spinning() {
    return this->is_state(st_spin) != 0;
}

int daPly_c::st_spin_cleanup() {
    md_cc_ac_pos_c.flags &= ~DCC_GROUND_POUND;
    return 1;
}

/* Spin-jump, per frame. Landing hands off to another state after snapping the
 * facing angle back to m_prev_angle.y. The global bit at g_controller_inputs_held selects
 * between two spin rates and two terminal velocities.
 */

int daPly_c::st_spin_main() {
    extern u16 g_controller_inputs_held[];
    update_air_movement(FX32_CONST(1), FX32_CONST(1));
    if (m_is_airborne == 0) {
        m_angle.y = m_prev_angle.y;
        this->change_state(st_land);
    }
    if (g_controller_inputs[g_active_player_slot].held & 2) {
        m_terminal_velocity = -FX32_CONST(9);
        m_angle.y += DEG(45);
    } else {
        m_terminal_velocity = -FX32_CONST(12);
        m_angle.y += DEG(33.75);
    }
    advance_anims();
    return 1;
}

int daPly_c::st_spin_init() {
    extern dCamera_c *g_camera;
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_SPIN_JUMP, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    m_terminal_velocity = -FX32_CONST(16);
    if (m_state_phase) {
        m_speed.y = FX32_CONST(80);
        play_jump_sound(2);
    }
    u32 *p = &md_cc_ac_pos_c.flags;
    int old = *p;
    dCamera_c **cam = &g_camera;
    *p = old | DCC_GROUND_POUND;
    unsigned char pid = m_player_no;
    (*cam)->set_spin_state(pid);
    return 1;
}

int daPly_c::st_long_jump_main() {
    update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
    if (m_is_airborne == 0) {
        this->change_state(st_land);
    }
    advance_anims();
    return 1;
}

/* Three guards get first refusal on the long jump; if any takes it, this
 * returns without entering. Otherwise: airborne flags, the jump animation,
 * an upward kick, then horizontal speed scaled by 1.5 (0x1800 in 12.4 fixed
 * point, with the usual +0x800 round-to-nearest) and clamped to 0x3c000.
 */

int daPly_c::st_long_jump_init() {
    m_jumped_from_quicksand = 0;
    if (try_steep_jump()) {
        return 1;
    }
    if (try_mega_jump()) {
        return 1;
    }
    if (try_quicksand_jump()) {
        return 1;
    }
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_BROAD_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = FX32_CONST(30);
    apply_quicksand_to_jump();
    m_vert_accel = -FX32_CONST(2);
    m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(1.5));
    if (m_horz_speed >= FX32_CONST(60)) {
        m_horz_speed = FX32_CONST(60);
    }
    if (m_is_metal == 0) {
        Audio::play_bank0((u32)m_ground_sound_type + NCS_SE_PT_JUMP_NOCODE, m_cam_space_pos);
    } else {
        Audio::play_bank0(NCS_SE_PT_METAL_JUMP, m_cam_space_pos);
    }
    Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_B0, m_cam_space_pos);
    return 1;
}

int daPly_c::st_side_flip_main() {
    extern u16 g_controller_inputs_pressed[];
    extern u16 g_controller_inputs_held[];
    ((TerrainContactEvent *)&m_mesh_clsn)->notify_ceiling_hit_from_underneath(this);

    if (is_state(st_water_jump)) {
        if (m_speed.y < 0) {
            m_horz_speed = FX32_CONST(18);
        }
        update_air_movement(0, FX32_CONST(0.5));
    } else {
        update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
    }

    if (m_is_airborne == 0) {
        this->change_state(st_land);
    } else {
        if (!is_state(st_slide_kick_recover)) {
            u16 r0v = g_controller_inputs[g_active_player_slot].pressed;
            if (r0v & PLAYER_INPUT_CROUCH) {
                if (is_state(st_back_flip)) {
                    m_prev_angle.y = m_angle.y;
                }
            }
            if (check_air_cancels()) {
                return 1;
            }
        } else {
            if (this->finished_anim()) {
                this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
            }
        }

        m_vert_accel = -FX32_CONST(4);

        if (m_speed.y >= 0) {
            u16 r1v = g_controller_inputs[g_active_player_slot].held;
            if ((r1v & 2) != 0 || is_state(st_side_flip) || is_state(st_slide_kick_recover) ||
                is_state(st_back_flip)) {
                m_vert_accel = -FX32_CONST(3.25);
            }
        } else {
            if (create_param == PLAYER_CHAR_LUIGI && is_state(st_back_flip)) {
                m_state_phase = 0;
                this->change_state(st_spin);
                return 1;
            }
        }

        if (is_state(st_side_flip)) {
            dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            u32 w = anim.curr_frame;
            if ((u16)(w >> 12) == 16) {
                Audio::play_bank0(NCS_SE_PT_ROLL_SWING, m_cam_space_pos);
            }
        }
    }

    advance_anims();
    return 1;
}

int daPly_c::st_water_jump_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = FX32_CONST(42);
    m_horz_speed = FX32_CONST(18);
    Audio::play_bank0(NCS_SE_PT_JUMP_FROM_WATER, m_cam_space_pos);
    play_jump_sound(0);
    return 1;
}

int daPly_c::st_headstand_jump_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_HANDSTAND_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = FX32_CONST(62);
    m_horz_speed = FX32_CONST(24);
    Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_T0, m_cam_space_pos);
    return 1;
}

int daPly_c::st_wall_jump_main() {
    extern unsigned short g_controller_inputs_pressed[];
    extern void (daPly_c::*s_character_air_handlers[])();
    ((TerrainContactEvent *)&m_mesh_clsn)->notify_ceiling_hit_from_underneath(this);
    update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
    if (m_is_airborne == 0) {
        this->change_state(st_land);
    } else {
        if (g_controller_inputs[g_active_player_slot].pressed & PLAYER_INPUT_CROUCH) {
            if (this->is_state(st_back_flip)) {
                m_prev_angle.y = m_angle.y;
            }
        }
        if (check_air_cancels())
            return 1;
        (this->*s_character_air_handlers[create_param])();
    }
    advance_anims();
    return 1;
}

/* Entering the wall jump: clear the airborne
 * bookkeeping, start anim 0x28, set the launch speeds, TURN AROUND, and shout.
 *
 * The turn is the whole move. m_angle.y += 0x8000 is exactly half a revolution
 * on a 16-bit angle, and m_prev_angle.y is snapped to the new value in the same
 * breath so nothing interpolates through the 180 degrees -- the player faces
 * away from the wall instantly rather than spinning.
 *
 * Every offset the placeholder body carried is a named field of daPly_c or of
 * its dActor_c base, so the shadow `struct daPly_c` it used to declare is gone.
 * The vertical speed is chosen by create_param: character 2 gets a fixed 0x2aa00,
 * everyone else goes through the ov002 worker with 0x3e000.
 *
 * `x = x + k` AND `x += k` ARE NOT THE SAME FUNCTION HERE, and that one line
 * is the whole difference between this file matching and not. On the s16
 * member the compound form makes mwcc materialise &m_angle.y into a register --
 * `add r,r,#0x8e` then `ldrsh r,[r]` and later `strh r,[r]` -- one instruction
 * more than the ROM, which addresses the field directly off the object both
 * times (`ldrsh r,[r,#0x8e]` / `strh r,[r,#0x8e]`). Written out longhand it
 * matches. Nothing else in the function was ever wrong: the draft was 44 of 45
 * instructions correct and had been sitting unenrolled for it.
 */
int daPly_c::st_wall_jump_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_WJMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    if (create_param == PLAYER_CHAR_WARIO) {
        m_speed.y = FX32_CONST(42.625);
    } else {
        set_vert_speed_by_char_factor(FX32_CONST(62));
    }
    m_horz_speed = FX32_CONST(24);
    m_angle.y = m_angle.y + DEG(180);
    m_prev_angle.y = m_angle.y;
    m_state_work = 1;
    m_state_step = 0;
    Audio::play_char_voice(m_character, NCS_SE_VO_JUMP_T0, m_cam_space_pos);
    return 1;
}

int daPly_c::st_back_flip_init() {
    m_jumped_from_quicksand = 0;
    if (try_steep_jump())
        return 1;
    if (try_mega_jump())
        return 1;
    if (try_quicksand_jump())
        return 1;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    this->set_anim(PLAYER_ANIM_BACK_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_speed.y = FX32_CONST(62);
    if (create_param == PLAYER_CHAR_LUIGI)
        m_speed.y = FX32_CONST(76);
    apply_quicksand_to_jump();
    m_horz_speed = FX32_CONST(16);
    m_prev_angle.y = m_angle.y + DEG(180);
    play_jump_sound(0);
    return 1;
}

int daPly_c::st_slide_kick_recover_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    release_held_actor();
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    m_speed.y = FX32_CONST(32);
    this->set_anim(PLAYER_ANIM_ROLL, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    play_jump_sound(0);
    Audio::play_bank0(NCS_SE_PT_ROLL_SWING, m_cam_space_pos);
    return 1;
}

int daPly_c::st_side_flip_init() {
    m_jumped_from_quicksand = 0;
    if (try_steep_jump())
        return 1;
    if (try_mega_jump())
        return 1;
    if (try_quicksand_jump())
        return 1;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    m_horz_speed = FX32_CONST(8);
    m_speed.y = FX32_CONST(62);
    apply_quicksand_to_jump();
    this->set_anim(PLAYER_ANIM_TJMP1, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    m_prev_angle.y = m_desired_angle_y;
    m_angle.y = m_desired_angle_y + DEG(180);
    play_jump_sound(0);
    return 1;
}

int daPly_c::st_fall_main() {
    update_air_movement(FX32_CONST(1.5), FX32_CONST(0.5));
    if (m_is_airborne == 0) {
        this->change_state(st_land);
    } else if (check_air_cancels()) {
        return 1;
    }
    advance_anims();
    if (m_horz_speed >= scale_by_char_factor(FX32_CONST(40)))
        m_horz_speed = scale_by_char_factor(FX32_CONST(40));
    return 1;
}

int daPly_c::st_fall_init() {
    m_jumped_from_quicksand = 0;
    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    m_jump_combo_stage = 0;
    m_is_airborne = 1;
    m_land_sound_played = 0;
    if (this->is_anim(PLAYER_ANIM_SLIP)) {
        this->set_anim(PLAYER_ANIM_SLPLA, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_state_step = 1;
    } else {
        this->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        m_state_step = 0;
    }
    m_peak_y = m_pos.y;
    return 1;
}

/* Yoshi's flutter jump, entry 3 of the per-character air table s_character_air_handlers that
 * st_jump_main and st_wall_jump_main index by create_param. A ceiling or head-bonk hit (m_clsn_flags & 0xc) drops to st_fall; it
 * starts (step 1, anim 0x3f) when button 2 is held while falling faster than -0x8000 with
 * m_state_work 1, then holds with loop sound 0x18 and lift while held, and ends in anim 0x54 when
 * speed.y passes 0x11000 or the button is released. */
void daPly_c::update_yoshi_flutter() {
    extern unsigned char g_controller_inputs_held[];
    if ((m_clsn_flags) & (PLAYER_CLSN_CEILING | PLAYER_CLSN_HEAD_BONK)) {
        change_state(st_fall);
        return;
    }

    if ((m_state_step) != 0) {
        if ((g_controller_inputs[g_active_player_slot].held) & 2) {
            if ((m_clsn_flags) & 4) {
                m_speed.y = -FX32_CONST(32);
            }
            m_looping_sound_handle =
                play_char_voice_long(m_looping_sound_handle, m_character, NCS_SE_VO_STRADDLE, &m_cam_space_pos, 0);
            m_horz_speed = FX_MUL(m_horz_speed, FX32_CONST(0.9375));
            if ((m_speed.y) < 0) {
                int *p = (&m_speed.y);
                *p = *p + FX32_CONST(0.75);
            } else {
                int *p = (&m_speed.y);
                *p = *p + FX32_CONST(1);
            }
            if ((m_speed.y) < FX32_CONST(17)) {
                return;
            }
        }
        m_state_step = 0;
        m_state_work = 0;
        set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        return;
    }

    m_vert_accel = scale_gravity_by_char_factor(-FX32_CONST(4.0));
    if ((m_speed.y) >= 0) {
        m_vert_accel = -FX32_CONST(8);
        if ((g_controller_inputs[g_active_player_slot].held) & 2) {
            m_vert_accel = scale_gravity_by_char_factor(-FX32_CONST(3.0));
        }
        return;
    }

    if ((m_speed.y) >= -FX32_CONST(8)) {
        return;
    }

    if ((g_controller_inputs[g_active_player_slot].held) & 2) {
        if ((m_state_work) == 1) {
            m_state_step = 1;
            m_vert_accel = 0;
            set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
            anim.speed = FX32_CONST(4);
        }
    }
}

// leftover: member form DIFFs
extern "C" {
/* Luigi's air handler: holding B while falling plays the scuttle and cuts gravity. */
void player_update_luigi_scuttle(daPly_c *player) {
    extern unsigned char g_controller_inputs_held[];
    player->m_vert_accel = -FX32_CONST(4);
    player->m_terminal_velocity = -FX32_CONST(75);
    if ((player->m_speed.y) >= 0) {
        player->m_vert_accel = -FX32_CONST(8);
        if ((g_controller_inputs[g_active_player_slot].held) & 2) {
            player->m_vert_accel = -FX32_CONST(3.25);
        }
    }
    if ((player->m_speed.y) >= 0) {
        return;
    }
    if ((g_controller_inputs[g_active_player_slot].held) & 2) {
        player->set_anim(PLAYER_ANIM_RUN, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        dExtFrameCtrl_c &anim =
            *player->m_models.m_body_models[player->get_body_model_id(player->create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        anim.speed = FX32_CONST(4);
        player->m_looping_sound_handle = play_char_voice_long(player->m_looping_sound_handle, player->m_character,
                                                    NCS_SE_VO_STRADDLE, &player->m_cam_space_pos, 0);
        if ((player->m_has_wings) != 0) {
            player->m_vert_accel = player->scale_gravity_by_char_factor(-FX32_CONST(4.0)) >> 1;
            player->m_terminal_velocity = -FX32_CONST(37.5);
        } else {
            player->m_vert_accel = player->scale_gravity_by_char_factor(-FX32_CONST(4.0));
        }
    } else if (player->is_anim(PLAYER_ANIM_RUN) != 0) {
        player->set_anim(PLAYER_ANIM_LAND, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }
}
}

// leftover: member form DIFFs
extern "C" {
/* Mario's and Wario's air handler: hold-jump gravity and the wing glide. */
void player_update_jump_gravity(daPly_c *player) {
    extern unsigned char g_controller_inputs_held[];
    player->m_vert_accel = player->scale_gravity_by_char_factor(-FX32_CONST(4.0));
    player->m_terminal_velocity = -FX32_CONST(75);
    if (player->m_speed.y >= 0) {
        player->m_vert_accel = -FX32_CONST(8);
        if (g_controller_inputs[g_active_player_slot].held & 2)
            player->m_vert_accel = -FX32_CONST(3.25);
    }
    if (player->m_speed.y >= 0)
        return;
    if (player->m_jump_combo_stage == 1)
        player->set_anim(PLAYER_ANIM_2JMP2, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
    if ((g_controller_inputs[g_active_player_slot].held & 2) == 0)
        return;
    if (player->m_has_wings == 0)
        return;
    player->m_vert_accel = -FX32_CONST(2);
    player->m_terminal_velocity = -FX32_CONST(37.5);
}
}

int daPly_c::st_jump_main() {
    extern u16 g_controller_inputs_pressed[];
    extern void (daPly_c::*s_character_air_handlers[])();
    ((TerrainContactEvent *)&m_mesh_clsn)->notify_ceiling_hit_from_underneath(this);
    update_air_movement(FX32_CONST(0.8125), FX32_CONST(0.5));

    if (m_is_airborne == 0) {
        if (m_state_timer != 0) {
            m_state_flags |= PLAYER_SF_JUMP_BUFFERED;
        }
        this->change_state(st_land);
    } else {
        {
            if (g_controller_inputs[g_active_player_slot].cnt != 0) {
                g_controller_inputs[g_active_player_slot].cnt = 5;
            }
            if (g_controller_inputs[g_active_player_slot].pressed & 2) {
                m_state_timer = 5;
            }
        }

        if (check_air_cancels())
            return 1;

        if (m_jump_combo_stage == 2) {
            m_vert_accel = -FX32_CONST(4);
            m_terminal_velocity = -FX32_CONST(75);
            if (m_speed.y >= 0) {
                m_vert_accel = -FX32_CONST(3.25);
            }

            {
                dExtFrameCtrl_c &anim = *m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
                u32 w = anim.curr_frame;
                u16 t = (u16)(w >> 12);
                if (t == 4 || t == 24 || t == 44) {
                    Audio::play_bank0(NCS_SE_PT_ROLL_SWING, m_cam_space_pos);
                }
            }
        } else {
            int idx = create_param;
            if (m_is_mega != 0) {
                idx = 0;
            }
            (this->*s_character_air_handlers[idx])();
        }
    }

    advance_anims();
    return 1;
}

/* Entering the jump state. Two guards get first refusal. Then the triple-jump
 * combo stage advances (mod 3) if the combo timer is still running, and is
 * reset by any of: sinking deeper than 0x1000, carrying something, being mega,
 * or -- at stage 2 without wings -- not running fast enough. Wings at stage 2
 * divert to a different state entirely; otherwise the per-stage launch speed
 * and animation are looked up by stage, speed is scaled by 0.8, quartered on a
 * sharp turn, and zeroed if a ledge check fires.
 */
/* launch speed, by combo stage */
/* jump animation, by combo stage */
/* the winged-jump state */
int daPly_c::st_jump_init() {

    m_jumped_from_quicksand = 0;
    if (try_steep_jump() != 0)
        return 1;
    if (try_quicksand_jump() != 0)
        return 1;

    m_is_in_air_state = 1;
    m_is_fall_screaming = 0;
    if (m_jump_combo_timer == 0) {
        m_jump_combo_stage = 0;
    } else {
        m_jump_combo_stage = (m_jump_combo_stage + 1) % 3;
    }

    if (m_sink_depth > FX32_CONST(1) || is_holding_object(this))
        m_jump_combo_stage = 0;

    if (m_is_mega != 0)
        m_jump_combo_stage = 0;

    if (m_jump_combo_stage == 2 && m_has_wings == 0) {
        if (m_horz_speed <= scale_by_char_factor(FX32_CONST(20)))
            m_jump_combo_stage = 0;
    }

    m_is_airborne = 1;
    m_land_sound_played = 0;
    if (m_has_wings == 1 && m_jump_combo_stage == 2) {
        m_state_step = 0;
        this->change_state(st_fly);
    } else {
        int v = s_jump_combo_speeds[m_jump_combo_stage] + (m_horz_speed >> 2);
        if (m_is_mega != 0) {
            set_vert_speed_by_char_factor(FX_MUL(v, FX32_CONST(1.25)));
        } else {
            set_vert_speed_by_char_factor(v);
        }
        apply_quicksand_to_jump();
        if (m_is_mega == 0) {
            this->set_anim(s_jump_combo_anims[m_jump_combo_stage], PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        } else {
            this->set_anim(PLAYER_ANIM_SU_JUMP, PLAYER_ANIM_FLAG_ONCE, FX32_ONE, 0);
        }
        if (m_horz_speed > scale_by_char_factor(FX32_CONST(100))) {
            m_horz_speed = scale_by_char_factor(FX32_CONST(100));
        }
    }

    m_state_work = 0;
    if (create_param == PLAYER_CHAR_YOSHI) {
        if (m_jump_combo_stage != 2)
            m_state_work = 1;
    }

    m_state_step = 0;
    m_state_arg = 0;
    m_unused_jump_word = 0;
    play_jump_sound(m_jump_combo_stage);

    m_horz_speed = FX_MUL(m_horz_speed, FX32_TRUNC(0.8));

    if (angle_delta(m_prev_angle.y, m_angle.y) >= DEG(90)) {
        m_horz_speed >>= 2;
    }

    if (is_wall_ahead(100, 50) != 0) {
        m_state_flags |= PLAYER_SF_NO_WALL_SLIDE;
        m_horz_speed = 0;
    }
    return 1;
}

/* recovered: shared common types */

void daPly_c::play_land_voice() {
    Audio::play_char_voice(this->m_character, NCS_SE_VO_LAND_H, this->m_cam_space_pos);
}

extern "C" {
inline int random_int_inline(int *state) {
    return random_int_internal(state);
}
}

void daPly_c::play_jump_sound(int jump_stage) {
    extern CourseRandom s_player_rng;
    if ((m_is_metal) == 0) {
        Audio::play_bank0((m_ground_sound_type) + NCS_SE_PT_JUMP_NOCODE, m_cam_space_pos);
    } else {
        Audio::play_bank0(NCS_SE_PT_METAL_JUMP, m_cam_space_pos);
    }
    int voice = (jump_stage * 2) + (random_int_inline(&s_player_rng.value) & 1);
    Audio::play_char_voice(m_character, s_jump_voices[voice], m_cam_space_pos);
}

int daPly_c::check_air_cancels() {
    extern u16 g_controller_inputs_pressed[];
    u16 buttons;
    dActor_c *held;

    if (try_resume_mouthful())
        return 1;

    buttons = g_controller_inputs[g_active_player_slot].pressed;
    if (buttons & PLAYER_INPUT_CROUCH) {
        if (is_state(st_side_flip)) {
            m_angle.y = m_angle.y + DEG(180);
        }
        if (has_swallowable_mouth_obj()) {
            change_state(st_swallow);
        } else {
            change_state(st_ground_pound);
        }
        return 1;
    }

    if (buttons & 1) {
        held = m_held_obj;
        if (is_holding_object(this)) {
            if (!is_flag_set(held, ACTOR_FLAG_NOT_THROWABLE)) {
                change_state(st_throw);
            }
            return 1;
        }

        if (is_state(st_jump) && m_jump_combo_stage != 2) {
            if (begin_attack())
                return 1;
        } else {
            if (is_state(st_fall) || is_state(st_headstand_jump) ||
                is_state(st_slide_kick_recover) || is_state(st_back_flip) ||
                is_state(st_long_jump) || is_state(st_water_jump))
                return 0;

            if (is_state(st_side_flip)) {
                m_angle.y = m_angle.y + DEG(180);
            }
            m_prev_angle.y = m_angle.y;

            if (m_is_mega == 0) {
                if (create_param == PLAYER_CHAR_YOSHI) {
                    change_state(st_yoshi_power);
                } else {
                    change_state(st_dive);
                }
            } else {
                m_punch_kick_step = 2;
                change_state(st_punch_kick);
            }

            m_angle.y = m_prev_angle.y;
            return 1;
        }
    }
    return 0;
}

void daPly_c::update_air_movement(int accel, int decel) {
    extern s16 g_controller_inputs_mag[];
    int target_speed;

    if (create_param == PLAYER_CHAR_LUIGI)
        accel <<= 1;

    if (g_controller_inputs[g_active_player_slot].mag != 0) {
        if (m_clsn_flags & 2) {
            int t = CoreLib::atan2(m_wall_normal.x, m_wall_normal.z);
            if (angle_delta((s16)(t + DEG(180)), m_prev_angle.y) < DEG(45)) {
                if (m_horz_speed >= FX32_CONST(3))
                    m_horz_speed = FX32_CONST(3);
            }
        }
        if (is_state(st_long_jump)) {
            target_speed = scale_by_char_factor(FX32_CONST(60));
            s16 yaw_diff = angle_delta(m_desired_angle_y, m_angle.y);
            yaw_diff = yaw_diff + DEG(90);
            s16 cosine = FX_SinCosTable_[((u16)yaw_diff >> 4) * 2];
            target_speed = FX_MUL(target_speed, cosine);
            if (target_speed < 0)
                target_speed = -target_speed;
            if (target_speed < FX32_CONST(10))
                target_speed = FX32_CONST(10);
        } else {
            target_speed = scale_by_stick_mag(scale_by_char_factor(FX32_CONST(33)), scale_by_char_factor(FX32_CONST(10)));
        }

        s16 target_yaw = m_desired_angle_y;
        if (m_horz_speed != 0) {
            if (angle_delta(m_prev_angle.y, target_yaw) > DEG(135)) {
                target_yaw = target_yaw + DEG(180);
                target_speed = -target_speed;
            }
            approach_angle(&m_prev_angle.y, target_yaw, 16, DEG(1.40625), 0);
        } else {
            m_prev_angle.y = target_yaw;
        }
    } else {
        target_speed = 0;
        accel = decel;
    }

    approach_linear(m_horz_speed, target_speed, accel);

    if (angle_delta(m_prev_angle.y, m_angle.y) < DEG(90))
        return;

    if (m_horz_speed >= FX32_CONST(16))
        m_horz_speed -= FX32_CONST(2);
}

void daPly_c::apply_quicksand_to_jump() {
    if (m_sink_depth <= FX32_CONST(1))
        return;
    if (m_quicksand_jump_timer == 0) {
        m_speed.y = FX_MUL(m_speed.y, FX32_CONST(0.5625));
        m_horz_speed >>= 1;
        m_jumped_from_quicksand = 1;
    } else {
        if (m_sink_depth < FX32_CONST(11))
            m_sink_depth = FX32_CONST(11);
    }
}

int daPly_c::try_quicksand_jump() {
    if (m_sink_depth < FX32_CONST(11))
        return 0;
    change_state(st_jump_quicksand);
    return 1;
}

/* Called by the st_back_flip, st_long_jump and st_side_flip inits: a Mega player (m_is_mega) cannot
 * flip, so it switches to st_jump and returns 1; otherwise 0. */
int daPly_c::try_mega_jump() {
    if (m_is_mega == 0)
        return 0;
    change_state(st_jump);
    return 1;
}

int daPly_c::try_steep_jump() {
    int thr;
    if (is_facing_downhill())
        return 0;
    switch (get_floor_class()) {
    case 4:
    case 5:
        thr = SLIDE_FLAT_NORMAL_Y_VERY_SLIPPERY;
        break;
    case 3:
        thr = SLIDE_FLAT_NORMAL_Y_SLIPPERY;
        break;
    default:
        thr = SLIDE_FLAT_NORMAL_Y_DEFAULT;
        break;
    case 1:
    case 2:
        thr = SLIDE_FLAT_NORMAL_Y_DEFAULT;
        break;
    }
    if (m_floor_normal.y > thr)
        return 0;
    change_state(st_slope_jump);
    return 1;
}

int daPly_c::check_fall_damage() {
    extern dCamera_c *g_camera;
    int fall_height;

    fall_height = m_peak_y - m_pos.y;
    shake_camera_on_wario_landing();

    if (was_state(&st_spin) != 0 || was_state(&st_crazed_crate) != 0 || m_is_mega != 0)
        return 0;

    if (try_enter_big_fall_landing() != 0)
        return 2;

    if (fall_height > FX32_CONST(3000)) {
        m_state_step = 2;
        m_hurt_damage = 0;
        change_state(st_hurt);

        if (take_damage((PLAYER_FALL_DAMAGE_BIG * PLAYER_HEALTH_UNIT), 1) != 0) {
            {
                u8 *p = &m_state_step;
                *p &= 1;
            }
            change_state(st_dead_hit);
            return 1;
        }

        g_camera->shake_from_point(&m_pos, FX32_CONST(2000));
        m_is_fall_screaming = 0;
        Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_H, m_cam_space_pos);
    } else if (fall_height > FX32_CONST(1150)) {
        if (floor_is_slippery() == 0) {
            if (take_damage((PLAYER_FALL_DAMAGE_MEDIUM * PLAYER_HEALTH_UNIT), 1) != 0) {
                if (is_state(st_hurt) != 0) {
                    {
                        u8 *p = &m_state_step;
                        *p &= 1;
                    }
                    change_state(st_dead_hit);
                } else {
                    die(2);
                }
                return 1;
            }

            start_scale_anim(1);
            m_speed.y = 0;
            g_camera->shake_from_point(&m_pos, FX32_CONST(2000));
            m_is_fall_screaming = 0;
            Audio::play_char_voice(m_character, NCS_SE_VO_DAMAGE_H, m_cam_space_pos);
        }
    }

    m_peak_y = m_pos.y;
    return 0;
}

int daPly_c::try_enter_big_fall_landing() {
    signed char c = g_current_sublevel;

    if (c == SUBLEVEL_SNOW_LAND || c == SUBLEVEL_SNOW_MT || c == SUBLEVEL_DESERT_LAND || c == SUBLEVEL_RAINBOW_MARIO) {
        int val = m_surface_type;
        if (val == 1 || val == 14) {
            return 0;
        }

        if (!m_mesh_clsn.is_on_ground()) {
            return 0;
        }

        dBgPi *cr = m_mesh_clsn.get_floor_result();
        if (cr->get_clsn_id() != -1) {
            if (dActor_c::find_with_id(cr->get_clsn_id()) != 0) {
                return 0;
            }
        }

        int diff = m_peak_y - m_pos.y;
        if (diff > FX32_CONST(1000) && m_floor_normal.y >= FX32_CONST(0.866)) {
            m_state_step = 0;
            if (is_state(st_dive)) {
                m_state_step = 1;
            } else if (is_state(st_ground_pound)) {
                m_state_step = 2;
            } else {
                if (was_state(&st_side_flip)) {
                    m_angle.y = m_prev_angle.y;
                }
            }

            m_state_arg = 0;
            if (c == SUBLEVEL_DESERT_LAND) {
                m_state_arg = 1;
            } else if (c == SUBLEVEL_RAINBOW_MARIO) {
                m_state_arg = 2;
            }

            change_state(st_stuck_in_ground);
            return 1;
        }
    }
    return 0;
}

void daPly_c::shake_camera_on_wario_landing() {
    extern dCamera_c *g_camera;
    if (create_param != PLAYER_CHAR_WARIO)
        return;
    if (m_peak_y - m_pos.y < FX32_CONST(400))
        return;
    g_camera->shake_from_point(&m_pos, FX32_CONST(800));
}

struct Player3078 { char p[1024]; };
int daPly_c::was_state(void *s) {
    return m_prev_state == s;
}

/* Five instructions, and every one of them is in the source now:
     ldr r0, [r0, #0x370]   -> m_state
     cmp r0, r1             -> == &state
     moveq r0, #1 / movne r0, #0
     bx lr
   The moveq/movne pair is the compiler normalising to a truth value, which is
   what makes bool the honest return type rather than int -- contrast the
   dBgCh_Actr accessors, which return a raw mask straight out of an `and`.

   The parameter is a reference, so the caller passes an address and this
   compares pointer identity: two distinct State objects with identical
   contents are NOT the same state. That is the whole semantic. */
bool daPly_c::is_state(daPly_c::MachineState &state) {
    return m_state == &state;
}

/* The parameter is a REFERENCE -- the ROM name says RNS_5StateE -- so it is
 * taken as one and bound to a local pointer, leaving every expression in the
 * body exactly as it was.
 */

int daPly_c::change_state(daPly_c::MachineState &state) {
    extern dCamera_c *g_camera;
    daPly_c::MachineState *new_state = &state;
    m_requested_state = new_state;

    {
        daPly_c::MachineState *cur;
        int ok;
        /* Test the pointer-to-member itself, not `*(void**)&cur->m_cleanup`:
           taking the ADDRESS of one makes mwcc materialise the whole 8-byte
           pmf first and costs 4 words. */
        cur = m_state;
        if (cur == 0)
            ok = 1;
        else if (cur->m_cleanup == 0)
            ok = 1;
        else
            ok = (this->*(cur->m_cleanup))();
        if (!ok) return 0;
    }

    if (m_state == &st_no_control
        && (unsigned short)(m_state_flags & PLAYER_SF_RELEASE_NO_CONTROL) == 0
        && m_is_no_control != 0
        && new_state != &st_walk
        && new_state != &st_swim
        && new_state != &st_metal_water_ground
        && new_state != &st_no_control)
    {
        return 0;
    }

    if (is_holding_object(this)) {
        if (new_state == &st_walk) {
            m_state_step = 1;
            new_state = &st_hold_light;
        }
    }

    m_looping_sound_handle = 0;
    m_particle3 = 0;
    m_particle2 = m_particle3;
    m_particle1 = m_particle2;

    m_prev_state = m_state;
    m_state = new_state;

    m_hide_shadow = 0;
    m_is_body_clsn_enabled = 1;
    m_skip_ground_update = 0;

    m_model_offset_z = 0;
    m_model_offset_y = m_model_offset_z;

    m_is_in_air_state = 0;
    m_tongue_hit_dist = 0;

    m_angle.z = 0;
    m_angle.x = m_angle.z;

    m_is_control_disabled = 0;
    m_detect_water = 0;
    m_attack_clashed = 0;

    m_state_flags &= ~PLAYER_SF_NO_WALL_SLIDE;

    {
        int v1 = FX32_CONST(4);
        int v2 = FX32_CONST(75);
        v1 = -v1;
        v2 = -v2;
        m_vert_accel = v1;
        m_terminal_velocity = v2;
    }

    m_state_timer = 0;

    clear_braking();

    m_is_taking_damage = 0;
    clear_no_control();

    reset_head_and_spine_rot();

    if (g_camera != 0) {
        g_camera->set_default_state(m_player_no);
    }

    {
        daPly_c::MachineState *s = m_state;
        if (s->m_init == 0)
            return 1;
        return (this->*(s->m_init))();
    }
}

/* _020bdef0, _020bdd9c, _020e032c and __cxa_vec_delete come from decl_common.h
   above; redeclaring one here with `char *` where that header says `void *`
   is not a redeclaration but an attempt to overload a C-linkage name, which
   mwccarm rejects outright. end_mega is a daPly_c member now and
   comes from daPly_c.h. */

int daPly_c::cleanup_resources() {
    void unload_silver_star_and_number(void);
    void unload_key_models(int kind);
    extern AnimationFileRef g_y_head_eat_out_animation_file;
    extern AnimationFileRef g_b_mario_start_animation_file;
    extern AnimationFileRef g_y_head_eat_animation_file;
    int i;

    end_mega();
    end_vanish();
    end_metal();
    end_wings();
    for (i = 0; i < 4; i++) {
        int j;
        if (m_models.m_body_models[i] != 0)
            delete m_models.m_body_models[i];
        if (m_models.m_head_models[i] != 0)
            delete m_models.m_head_models[i];
        j = i + 4;
        if (m_models.m_head_models[j] != 0)
            delete m_models.m_head_models[j];
        {
            int *q = m_models.m_body_tex_params[i];
            if (q != 0)
                ::operator delete[]((void *)q);
            q = m_models.m_head_tex_params[i];
            if (q != 0)
                ::operator delete[]((void *)q);
            q = m_models.m_head_tex_params[j];
            if (q != 0)
                ::operator delete[]((void *)q);
        }
    }
    if (m_models.m_body_models[4] != 0)
        delete m_models.m_body_models[4];
    if (m_models.m_sleep_bubble_model != 0)
        delete m_models.m_sleep_bubble_model;
    {
        if (m_trail_pos != 0)
            delete[] m_trail_pos;
        if (m_trail_flags != 0)
            ::operator delete[](m_trail_flags);
        if (m_held_obj_queue != 0)
            ::operator delete[]((void *)m_held_obj_queue);
    }
    ((g_player_anim_files[m_char_file_base + (create_param & 3)]))->release();
    if (IsVsMode())
        release_vs_anim_files();
    g_mario_model_file.release();
    g_luigi_model_file.release();
    g_wario_model_file.release();
    g_yoshi_model_file.release();
    g_mario_head_cap_model_file.release();
    g_luigi_head_cap_model_file.release();
    g_wario_head_cap_model_file.release();
    g_mario_head_nocap_model_file.release();
    g_luigi_head_nocap_model_file.release();
    g_wario_head_nocap_model_file.release();
    g_yoshi_head_model_file.release();
    g_yoshi_head_fill_model_file.release();
    g_carry_pose_animation_file.release();
    g_w_carry_pose_animation_file.release();
    g_y_head_eat_out_animation_file.release();
    g_y_head_eat_animation_file.release();
    g_y_head_eat_fail_animation_file.release();
    g_y_head_eat_success_animation_file.release();
    g_wing_flutter_animation_file.release();
    g_tx_wait_tex_seq_file.release();
    g_tx_sdown_tex_seq_file.release();
    g_tx_bkdwn_tex_seq_file.release();
    g_tx_jfdwn_tex_seq_file.release();
    g_tx_firejmp_tex_seq_file.release();
    g_tx_fjpend_tex_seq_file.release();
    g_l_tx_wait_tex_seq_file.release();
    g_l_tx_sdown_tex_seq_file.release();
    g_l_tx_bkdwn_tex_seq_file.release();
    g_l_tx_jfdwn_tex_seq_file.release();
    g_l_tx_firejmp_tex_seq_file.release();
    g_l_tx_fjpend_tex_seq_file.release();
    g_w_tx_wait_tex_seq_file.release();
    g_w_tx_sdown_tex_seq_file.release();
    g_w_tx_bkdwn_tex_seq_file.release();
    g_w_tx_jfdwn_tex_seq_file.release();
    g_w_tx_firejmp_tex_seq_file.release();
    g_w_tx_fjpend_tex_seq_file.release();
    g_y_tx_wait_tex_seq_file.release();
    g_y_tx_sdown_tex_seq_file.release();
    g_y_tx_bkdwn_tex_seq_file.release();
    g_y_tx_jfdwn_tex_seq_file.release();
    g_y_tx_firejmp_tex_seq_file.release();
    g_y_tx_fjpend_tex_seq_file.release();
    g_l_tx_bodytrans_tex_seq_file.release();
    g_l_tx_headtrans_tex_seq_file.release();
    if (!IsVsMode()) {
        g_number_model_file.release();
        g_big1_up_number_model_file.release();
        g_abuku_model_file.release();
        g_b_mario_start_animation_file.release();
        g_n_carry_pose_animation_file.release();
        g_tx_gas_wait_tex_seq_file.release();
        g_tx_damage_wait_tex_seq_file.release();
        g_tx_damage_start_tex_seq_file.release();
        g_tx_sleep_wait_tex_seq_file.release();
        g_tx_sleep_start_tex_seq_file.release();
        g_tx_sleep_end_tex_seq_file.release();
        g_tx_sleep_to_lie_tex_seq_file.release();
        g_tx_lie_wait_tex_seq_file.release();
        g_tx_lie_end_tex_seq_file.release();
        g_tx_return_down_tex_seq_file.release();
        g_tx_ed_kiss_to_pose_tex_seq_file.release();
        g_tx_ed_kiss_wait_tex_seq_file.release();
        g_l_tx_gas_wait_tex_seq_file.release();
        g_l_tx_damage_wait_tex_seq_file.release();
        g_l_tx_damage_start_tex_seq_file.release();
        g_l_tx_sleep_wait_tex_seq_file.release();
        g_l_tx_sleep_start_tex_seq_file.release();
        g_l_tx_sleep_end_tex_seq_file.release();
        g_l_tx_sleep_to_lie_tex_seq_file.release();
        g_l_tx_lie_wait_tex_seq_file.release();
        g_l_tx_lie_end_tex_seq_file.release();
        g_l_tx_return_down_tex_seq_file.release();
        g_l_tx_ed_amazed_tex_seq_file.release();
        g_w_tx_gas_wait_tex_seq_file.release();
        g_w_tx_damage_wait_tex_seq_file.release();
        g_w_tx_damage_start_tex_seq_file.release();
        g_w_tx_sleep_wait_tex_seq_file.release();
        g_w_tx_sleep_start_tex_seq_file.release();
        g_w_tx_sleep_end_tex_seq_file.release();
        g_w_tx_sleep_to_lie_tex_seq_file.release();
        g_w_tx_lie_wait_tex_seq_file.release();
        g_w_tx_lie_end_tex_seq_file.release();
        g_w_tx_return_down_tex_seq_file.release();
        g_w_tx_ed_amazed_tex_seq_file.release();
        g_y_tx_gas_wait_tex_seq_file.release();
        g_y_tx_damage_wait_tex_seq_file.release();
        g_y_tx_damage_start_tex_seq_file.release();
        g_y_tx_sleep_wait_tex_seq_file.release();
        g_y_tx_sleep_start_tex_seq_file.release();
        g_y_tx_sleep_end_tex_seq_file.release();
        g_y_tx_sleep_to_lie_tex_seq_file.release();
        g_y_tx_lie_wait_tex_seq_file.release();
        g_y_tx_lie_end_tex_seq_file.release();
        g_y_tx_return_down_tex_seq_file.release();
    }
    if (m_loaded_resource_flags & 1)
        unload_silver_star_and_number();
    if (m_loaded_resource_flags & 2)
        g_mario_cap_model_file.release();
    if (m_loaded_resource_flags & 4)
        g_luigi_cap_model_file.release();
    if (m_loaded_resource_flags & 8)
        g_wario_cap_model_file.release();
    if (m_loaded_resource_flags & PLAYER_RES_KEY_MODELS)
        unload_key_models(m_key_model_id);
    if (!IsVsMode()) {
        if (m_loaded_resource_flags & PLAYER_RES_POWERUP_MODELS) {
            g_b_mario_all_model_file.release();
            g_wing_model_file.release();
            g_wario_metal_model_file.release();
        }
    } else {
        g_wing_model_file.release();
    }
    if (m_loaded_resource_flags & PLAYER_RES_OTHER_CHAR_ANIMS) {
        u32 idx = m_hat_character;
        if (idx == create_param)
            idx = m_prev_character;
        ((g_player_anim_files[m_char_file_base + idx]))->release();
    }
    return 1;
}

/* Vtable slot 12. Empty override; daPly_c does nothing when marked for destruction.
 */
void daPly_c::on_pending_destroy() {}

int daPly_c::render() {
    struct VObj {
        virtual void d00();
        virtual void d04();
        virtual void d08();
        virtual void d0c();
        virtual void d10();
        virtual void m14(void* a);
        virtual void m18(void* a, void* b);
    };
    extern Mat4x3 g_scratch_mtx;
    if (IsVsMode()) {
        if (g_session_slot_present[m_player_no] == 0)
            return 1;
    } else if (coop_is_active() && m_player_no != 0) {
        s8 localArea = g_players[0] ? g_players[0]->m_area_id : m_area_id;
        if (!coop_cannon_peer_gate(m_player_no, (u8)g_current_sublevel, localArea)) /* (its cannon drawn) */
            return 1;
    }
    if (this->is_state(st_electrocute)) {
        if (m_invincible_timer & 2)
            return 1;
    } else {
        if (m_invincible_timer & 1)
            return 1;
    }
    if (m_opacity == 0)
        return 1;
    if (!(m_flags & MFLAG_FAR_AWAY)) {
        dExtAnm2Model_c *body_mdl;
        int i;
        body_mdl = m_models.m_body_models[this->get_body_model_id(m_body_model_id, 1)];
        if (m_is_balloon == 0) {
            body_mdl->apply_opacity(m_opacity, 0);
            {
                if (IsVsMode() || coop_is_active()) {
                    /* sm64ds-coop: the drawn model's character, not create_param: a door's
                       set_real_character(3) after our Execute leaves Mario's model drawn
                       one frame with create_param == 3, which put Yoshi's palette in it */
                    if (m_body_model_id == 3) {
                        int *p = (int *)(int)&body_mdl->data;
                        BMDFile *hdr = (BMDFile *)p[0];
                        BMDMaterial *rec = (BMDMaterial *)p[1];
                        u32 colorParam = (u32)(m_vs_yoshi_material_param - (m_player_no << 1) +
                                               (coop_color_aid(m_player_no) << 1));
                        u32 i2;
                        for (i2 = 0; i2 < hdr->num_materials; i2++) {
                            rec->tex_image_param = colorParam;
                            rec++;
                        }
                    }
                }
            }
            body_mdl->dExtSimpleModel_c::render(&m_scale);
            if (create_param == PLAYER_CHAR_LUIGI) {
                m_models.m_tex_seq_player[0].refresh_frame(m_models.m_body_models[1]->data);
                m_models.m_tex_seq_player[0].curr_frame = m_player_tex_frame << 12;
            }
            player_render_mirror_reflection(body_mdl, &m_scale, m_opacity);
            if (m_drawn_has_wings != 0) {
                m_models.m_anm_model2.apply_opacity(m_opacity, 0);
                if (m_body_model_id == 3) {
                    matrix4_x3_from_translation(&g_scratch_mtx, -FX32_CONST(1.7), -FX32_CONST(0.4), 0);
                    matrix4_x3_apply_in_place_to_rotation_z(&g_scratch_mtx, DEG(90));
                    MTX_Concat43(&g_scratch_mtx, &body_mdl->data.transforms[8], &g_scratch_mtx);
                    ((VObj *)((char *)&m_models.m_anm_model2))->m18(&g_scratch_mtx, &m_scale);
                } else {
                    m_models.m_anm_model2.render_from_root((u32)&body_mdl->data.transforms[15], &m_scale);
                }
            }
        } else {
            m_models.m_anm_model1.apply_opacity(m_opacity, 0);
            m_models.m_anm_model1.render(&m_scale);
        }
        i = get_head_model_id(m_body_model_id, 1);
        {
            dExtSimpleModel_c *mdl4 = m_models.m_head_models[i];
            if (mdl4 != 0 && i != 9 && i != 8) {
                mdl4->apply_opacity(m_opacity, 0);
                {
                    if (IsVsMode() || coop_is_active()) {
                        if (m_body_model_id == 3) { /* sm64ds-coop: as the body's */
                            int *p = (int *)(int)&m_models.m_head_models[i]->data;
                            BMDFile *hdr = (BMDFile *)p[0];
                            BMDMaterial *rec = (BMDMaterial *)p[1];
                            u32 colorParam = (u32)(m_vs_yoshi_material_param - (m_player_no << 1) +
                                                   (coop_color_aid(m_player_no) << 1));
                            u32 i2;
                            for (i2 = 0; i2 < hdr->num_materials; i2++) {
                                rec->tex_image_param = colorParam;
                                rec++;
                            }
                        }
                    }
                }
                if (i == 3) {
                    m_models.m_head_models[i]->dExtSimpleModel_c::render(&m_scale);
                } else {
                    Mat4x3 *dst = m_models.m_head_models[i]->data.transforms;
                    Mat4x3 *src = &body_mdl->data.transforms[15];
                    *dst = *src;
                    ((VObj *)(char *)m_models.m_head_models[i])->m14(&m_scale);
                }
                if (create_param == PLAYER_CHAR_LUIGI) {
                    m_models.m_tex_seq_player[1].refresh_frame(m_models.m_head_models[1]->data);
                    m_models.m_tex_seq_player[1].curr_frame = m_player_tex_frame << 12;
                }
                if (is_changing_cap() == 0) {
                    m_models.m_tex_seq_body[m_body_model_id].refresh_frame(m_models.m_head_models[i]->data);
                }
                player_render_mirror_reflection((dExtSimpleModel_c *)(char *)m_models.m_head_models[i], &m_scale,
                                    m_opacity);
                if (has_sleep_bubble()) {
                    m_models.m_sleep_bubble_model->render(&m_sleep_bubble_scale);
                }
            }
        }
    }
    return 1;
}

//
/* decl_common.h is deliberately NOT included. This file declares its callees
   concretely -- `const int *`, `unsigned int`, `dExtSimpleModel_c *` -- while the header
   declares the same symbols with generic `void*`/`int`. Under `extern "C"`
   those are not compatible redeclarations but illegal overloads, so the file
   did not compile AT ALL (errors on the MTX_Concat33, clear_material_flags and
   player_render_mirror_reflection lines) for as long as the include was here -- which is
   why no gate ever noticed: an uncompilable file is dropped by all of them.
   Only two declarations were ever needed from the header; they are restated
   below under their real names. */
/* The two ov055 data words below are named by the module that declares them. */

extern "C" void player_render_mirror_reflection(dExtSimpleModel_c *obj, FxVec3 *vec, unsigned int opacity) {
    extern Mat4x3 g_scratch_mtx;
    void MTX_Scale43_Veneer(void *m, int sx, int sy, int sz);
    void MTX_Concat33(const Mat4x3 *a, const Mat4x3 *b, Mat4x3 *ab);
    int ip = (g_current_sublevel == SUBLEVEL_EX_LUIGI);

    if (!ip) {
        if (g_current_sublevel != 5)
            return;
        if (g_current_area_id != 3)
            return;
    }

    if (ip) {
        int ok;
        if (g_mirror_luigi_fade == 0 || (g_mirror_luigi_fade_dither & MIRROR_LUIGI_HIDE_BIT) != 0)
            ok = 1;
        else
            ok = 0;
        if (!ok) return;
    }

    Mat4x3 saved;
    Mat4x3 *src = &obj->mat4x3;
    saved = *src;

    int mirror_x;
    if (ip)
        mirror_x = 0;
    else
        mirror_x = 0x1086000;
    int t = mirror_x >> 3;
    t <<= 1;
    int diff = t - src->t.x;
    src->t.x = diff;

    MTX_Scale43_Veneer(&g_scratch_mtx, -FX32_CONST(1), FX32_CONST(1), FX32_CONST(1));
    MTX_Concat33(src, &g_scratch_mtx, src);

    obj->clear_material_flags(128);
    obj->set_material_flags(64);
    obj->dExtSimpleModel_c::render(vec);
    obj->apply_opacity(opacity, 0);
    obj->set_material_flags(128);
    obj->clear_material_flags(64);

    *src = saved;
}

/* While held by a player or an actor: the pose from its carry matrix. */
int daPly_c::update_grabbed_pose() {
    extern Mat4x3 g_scratch_mtx;
    ShortVec3 angs;
    FxVec3 v;
    FxVec3 tgt;
    daPly_c *p;
    unsigned int n;
    char* m;

    if (m_grabbed_by_actor == 0)
        return 0;
    if (m_grabbed_by_actor->m_carry_matrix == 0)
        return 0;

    v.x = 0;
    v.y = 0;
    v.z = 0;
    g_scratch_mtx = *m_grabbed_by_actor->m_carry_matrix;
    p = (daPly_c *)m_grabbed_by_actor;
    if (is_player_actor(p)) {
        if (!is_holding_object(p))
            return 0;
        if (!is_flag_set(this, ACTOR_FLAG_CARRIED))
            return 0;
        if ((unsigned int)(((int)p->m_char_file_base >> 2) - 108) <= 1) {
            tgt.x = -FX32_CONST(3);
            tgt.y = -FX32_ONE;
            tgt.z = -FX32_CONST(4);
            angs.x = -DEG(45);
            angs.y = -DEG(22.5);
            angs.z = -DEG(22.5);
        } else {
            tgt.x = 0;
            tgt.y = -FX32_CONST(3);
            tgt.z = -FX32_CONST(4);
            angs.x = DEG(22.5);
            angs.y = DEG(157.5);
            angs.z = 0;
        }
        approach_linear(m_state_target.x, tgt.x, FX32_CONST(0.25));
        approach_linear(m_state_target.y, tgt.y, FX32_CONST(0.25));
        approach_linear(m_state_target.z, tgt.z, FX32_CONST(0.25));
        approach_angle(&m_angle.x, angs.x, 16, DEG(22.5), DEG(1.40625));
        approach_angle(&m_angle.y, angs.y, 16, DEG(22.5), DEG(1.40625));
        approach_angle(&m_angle.z, angs.z, 16, DEG(22.5), DEG(1.40625));
        matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, m_state_target.x, m_state_target.y,
                                            m_state_target.z);
        matrix4_x3_apply_in_place_to_rotation_y(&g_scratch_mtx, m_angle.y);
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, m_angle.x);
        matrix4_x3_apply_in_place_to_rotation_z(&g_scratch_mtx, m_angle.z);
    } else {
        if (is_actor_id(p, da_ply_actor_bombking)) {
            matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, FX32_CONST(5.5), -FX32_CONST(6.5), -FX32_CONST(2));
            matrix4_x3_apply_in_place_to_rotation_xyz_ext(&g_scratch_mtx, DEG(84.996), DEG(5), -DEG(109.995));
        } else {
            matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, FX32_CONST(5.5), FX32_CONST(5), FX32_CONST(11));
            matrix4_x3_apply_in_place_to_rotation_xyz_ext(&g_scratch_mtx, -DEG(8.4375), -DEG(53.4375), 0);
        }
    }
    m_shadow_matrix = g_scratch_mtx;
    v.x = g_scratch_mtx.t.x;
    v.y = g_scratch_mtx.t.y;
    v.z = g_scratch_mtx.t.z;
    m_pos.x = v.x << 3;
    m_pos.y = v.y << 3;
    m_pos.z = v.z << 3;
    m_prev_angle.y = m_grabbed_by_actor->m_angle.y;
    n = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m = (char *)m_models.m_body_models[n];
    ((dExtSimpleModel_c *)m)->mat4x3 = g_scratch_mtx;
    m_models.m_anm_model2.mat4x3 = g_scratch_mtx;
    n = get_head_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    if (n != 9 && n != 8) {
        m = (char *)m_models.m_head_models[n];
        if (m != 0) {
            ((dExtSimpleModel_c *)m)->mat4x3 = g_scratch_mtx;
        }
    }
    return 1;
}

void daPly_c::get_shadow_size(int *depth, int *radius) {
    int v;
    int m;
    *depth = (m_model_offset_y + (m_pos.y - m_sink_depth) + FX32_CONST(15)) - m_ground_y;
    if (m_is_balloon != 0)
        *depth -= FX32_CONST(112);
    if (*depth <= FX32_CONST(1)) *depth = FX32_CONST(1);
    m = FX32_CONST(100);
    if (m_is_mega != 0 || m_scale.y > FX32_CONST(1.5)) { /* sm64ds-coop: a Mega puppet is only scaled */
        m = m_scale.y * 100;
    } else if (m_is_balloon != 0) {
        m = FX32_CONST(200);
    }
    v = FX_MUL(*depth, FX32_CONST(0.09375));
    *radius = m - v;
    if (*radius < FX32_CONST(10)) *radius = FX32_CONST(10);
    *depth += FX32_CONST(40);
}

/* Body, head and bubble matrices from m_pos and the angles, then the drop shadow. */
void daPly_c::update_player_matrices() {
    extern union Mat4x3 g_scratch_mtx;
    int depth, radius;

    if (update_grabbed_pose() == 0) {
        int y = m_model_offset_y + (m_pos.y - m_sink_depth) + FX32_CONST(15);
        if (m_is_balloon != 0)
            y -= FX32_CONST(112);
        matrix4_x3_from_translation(&g_scratch_mtx, m_pos.x >> 3, y >> 3, m_pos.z >> 3);
        m_shadow_matrix = g_scratch_mtx;

        {
            FxVec3 out;
            FxVec3 src;
            int offset_z = m_model_offset_z;
            src.y = m_model_offset_y - m_sink_depth;
            src.z = offset_z;
            src.x = 0;
            vec3_rotate_y_and_translate(&out, &m_pos, m_angle.y, &src);
            matrix4_x3_from_translation(&g_scratch_mtx, out.x >> 3, out.y >> 3, out.z >> 3);
        }

        matrix4_x3_apply_in_place_to_rotation_y(&g_scratch_mtx, m_angle.y);
        matrix4_x3_apply_in_place_to_rotation_x(&g_scratch_mtx, m_angle.x);
        matrix4_x3_apply_in_place_to_rotation_z(&g_scratch_mtx, m_angle.z);

        if (m_is_balloon == 0) {
            int bodyID = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
            m_models.m_body_models[bodyID]->mat4x3 = g_scratch_mtx;
            m_models.m_anm_model2.mat4x3 = g_scratch_mtx;
        } else {
            m_models.m_anm_model1.mat4x3 = g_scratch_mtx;
        }

        {
            int head_model = get_head_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
            if (head_model != 9 && head_model != 8) {
                dExtSimpleModel_c *q = m_models.m_head_models[head_model];
                if (q != 0) {
                    q->mat4x3 = g_scratch_mtx;
                }
            }
        }

        if (has_sleep_bubble() != 0) {
            int z = FX_MUL(m_sleep_bubble_scale.z, FX32_CONST(2.25)) + FX32_CONST(12.0);
            matrix4_x3_apply_in_place_to_translation(&g_scratch_mtx, 0, FX32_CONST(7), z);
            m_models.m_sleep_bubble_model->mat4x3 = g_scratch_mtx;
        }
    }

    get_shadow_size(&depth, &radius);

    if ((m_opacity | m_is_vanish) == 0)
        m_hide_shadow = 1;

    if (m_mesh_clsn.is_on_ground() != 0) {
        dBgPi *fr = m_mesh_clsn.get_floor_result();
        if (fr->get_clsn_id() != -1) {
            void *a = dActor_c::find_with_id(fr->get_clsn_id());
            if (a != 0) {
                if (is_actor_id((dActor_c *)a, da_ply_actor_dosun)) {
                    depth += FX32_CONST(60);
                }
            }
        }
    }

    if (m_hide_shadow != 0)
        return;

    drop_shadow_rad_height(m_shadow_model, m_shadow_matrix, radius, depth, PLY_SHADOW_ALPHA);
}

// local extern: include-free shard, the call passes the object as an untyped pointer so it cannot use the header member

/* The bone pass, then the held object's and the head's matrices. */
void daPly_c::update_bone_matrices() {
    extern Mat4x3 g_scratch_mtx;
    unsigned int mid;
    dExtAnm2Model_c *comp;
    int idx;

    mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    comp = m_models.m_body_models[mid];
    coop_player_anim_bones(comp); /* sm64ds-coop: comp->update_bones_only(), the other player's limbs left out when not drawn here */

    update_bone_rotations();

    mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    comp = m_models.m_body_models[mid];
    coop_player_bone_matrix(&comp->data); /* sm64ds-coop: comp->data.update_verts_using_bones(), the same */

    idx = get_head_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);

    if (idx == 3) {
        comp = m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        m_models.m_head_models[idx]->pose_from_root(comp->data.transforms[15]);
    }

    {
        if (is_holding_object(this)) {
            mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
            comp = m_models.m_body_models[mid];
            g_scratch_mtx = comp->mat4x3;

            mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
            comp = m_models.m_body_models[mid];
            MTX_Concat43(&comp->data.transforms[14], &g_scratch_mtx, &g_scratch_mtx);

            m_held_obj_matrix = g_scratch_mtx;
            m_carry_matrix = &m_held_obj_matrix;
        }
    }

    mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    comp = m_models.m_body_models[mid];
    g_scratch_mtx = comp->mat4x3;

    mid = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    comp = m_models.m_body_models[mid];
    MTX_Concat43(&comp->data.transforms[15], &g_scratch_mtx, &g_scratch_mtx);

    m_head_matrix = g_scratch_mtx;
}

dExtAnm2Model_c *daPly_c::get_body_model() {
    int id = get_body_model_id(m_body_model_id, 1);
    return m_models.m_body_models[id];
}

/* Sets the hands' model flag while carrying outside the carry anims. */
int daPly_c::update_carry_hand_pose() {
    int id;
    id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m_models.m_body_models[id]->release_bone_to_main_anim(8);
    if (!is_holding_object(this))
        return 0;
    if (is_anim(PLAYER_ANIM_CARRY_THROW) || is_anim(PLAYER_ANIM_CARRY_START) || is_anim(PLAYER_ANIM_CARRY_WAIT) || is_anim(PLAYER_ANIM_CARRY_LOST) || is_anim(PLAYER_ANIM_N_CARRY_PUT) ||
        is_anim(PLAYER_ANIM_N_CARRY_WAIT) || is_anim(PLAYER_ANIM_N_CARRY_LOST) || is_anim(PLAYER_ANIM_Y_EAT_OUT) || is_anim(PLAYER_ANIM_Y_EAT_SUCCESS) || is_anim(PLAYER_ANIM_Y_EAT) ||
        is_anim(PLAYER_ANIM_H_CARRY_THROW) || is_anim(PLAYER_ANIM_H_CARRY_START) || is_anim(PLAYER_ANIM_H_CARRY_WAIT) || is_anim(PLAYER_ANIM_H_CARRY_WALK) || is_anim(PLAYER_ANIM_SLPBK) ||
        is_anim(PLAYER_ANIM_MONKEY_START) || is_anim(PLAYER_ANIM_MONKEY_WAIT_R) || is_anim(PLAYER_ANIM_P_KOOPA_HOLD) || is_anim(PLAYER_ANIM_P_KOOPA_H_WAIT) || is_anim(PLAYER_ANIM_SWIM_CARRY) ||
        is_anim(PLAYER_ANIM_PADDLE_CARRY))
        return 0;
    id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    m_models.m_body_models[id]->pose_bone_from_other_anim(8);
    return 1;
}

/* Behavior: blinking powerups, the matrices, and the mDrawn* copies Render reads. */
void daPly_c::prepare_draw() {
    u8 was_balloon;
    u8 was_metal;
    u8 was_vanish;
    u8 had_wings;

    update_character_change();

    was_balloon = m_is_balloon;
    was_metal = m_is_metal;
    was_vanish = m_is_vanish;
    had_wings = m_has_wings;

    m_powerup_blink_on = 0;
    if (m_powerup_timer < 63) {
        m_powerup_blink_on = (u8)(m_powerup_timer & 1);
        if (m_powerup_blink_on == 0) {
            if (m_has_wings == 1 || m_is_vanish != 0) {
                m_is_vanish = 0;
                m_has_wings = m_is_vanish;
            }
            if (m_is_metal != 0) {
                u32 v;
                u32 id;
                dExtAnm2Model_c *dst;
                dExtAnm2Model_c *src;
                SharedFileRef *pool_entry;
                char* p;

                m_is_metal = 0;
                v = create_param;
                id = get_body_model_id((u8)v, 0);
                dst = m_models.m_body_models[id];
                src = m_models.m_body_models[4];
                pool_entry = g_player_anim_files[m_char_file_base + v];
                p = (char *)pool_entry->file_ptr;
                dst->copy_state_from(*src, p, 0);
            }
        }
    }

    if (m_balloon_timer < 63) {
        if (m_is_balloon != 0) {
            m_is_balloon = (u8)(m_balloon_timer & 1);
            m_hide_shadow = 0;
            if (m_is_balloon == 0) {
                m_opacity = 0;
            } else {
                m_opacity = PLAYER_OPACITY_MAX;
            }
        }
    }

    update_player_matrices();
    update_carry_hand_pose();
    update_bone_matrices();

    m_body_model_id = (u8)create_param;
    m_drawn_is_balloon = m_is_balloon;
    m_drawn_is_metal = m_is_metal;
    m_player_tex_frame = m_is_vanish;
    m_drawn_has_wings = m_has_wings;
    m_drawn_has_no_cap = (u8)has_no_cap();

    m_is_balloon = was_balloon;
    m_is_metal = was_metal;
    m_is_vanish = was_vanish;
    m_has_wings = had_wings;
}

/* local extern: the call passes an untyped this, so it cannot use the header method. */
#define LAU(p) (p)

int daPly_c::behavior() {
    struct C3;
    typedef int (C3::*PMF)();
    struct DebugSettingsView {
        char pad[620];
        s32 force_ledge_hang;
    };
    extern DebugSettingsView g_debug_settings;
    extern s16 g_controller_inputs_ang;
    s32 scale;
    s32 mesh_scale;
    s32 size;
    s32 mul;
    s32 fall_flag;
    FxVec3 v0;
    FxVec3 v1;

    if (IsVsMode() && g_session_slot_present[m_player_no] == 0)
        return 1;

    /* sm64ds-coop: the other player is a puppet of its owner's state */
    if (m_player_no != 0 && coop_puppet_behavior(this))
        return 1;

    scale = FX32_CONST(1.0);
    mesh_scale = scale;
    if (m_is_mega != 0) {
        scale = FX32_CONST(3.0);
        mesh_scale = 16896;
    } else if (m_is_balloon != 0) {
        scale = FX32_CONST(1.25);
        mesh_scale = FX32_CONST(2);
    }
    size = FX_MUL(mesh_scale, FX32_CONST(50));
    m_mesh_clsn.set_radius(size);
    m_mesh_clsn.set_height(size);
    md_cc_ac_pos_c.radius = scale * 40;
    mul = 150;
    if (is_state(st_crouch)
        || is_state(st_crawl)
        || is_state(st_butt_slide)
        || is_state(st_stomach_slide)
        || is_state(st_dive)
        || is_state(st_sweep_kick)
        || is_state(st_slide_kick)) {
        mul = 90;
    }
    md_cc_ac_pos_c.height = mul * scale;

    if (m_is_mega != 0)
        md_cc_ac_pos_c.flags |= DCC_MEGA_CHARACTER;
    else
        md_cc_ac_pos_c.flags &= ~DCC_MEGA_CHARACTER;

    if (g_session_state == 0 && !is_kuppa_script_running() && !coop_native_running())
        g_active_player_slot = 0;
    else
        g_active_player_slot = m_player_no;

    if (update_event() != 0)
        goto coop_publish; /* sm64ds-coop: the star dance and other events are sent too */

    dec_if_above0_short(&m_state_timer);
    dec_if_above0_short(&m_state_wait_timer);
    dec_if_above0_short(&m_invincible_timer);
    dec_if_above0_short(&m_jump_combo_timer);
    dec_if_above0_short(&m_punch_kick_cooldown);
    dec_if_above0_short(&m_stick_grace_timer);
    dec_if_above0_short(&m_crouch_timer);
    dec_if_above0_short(&m_scale_anim_timer);
    dec_if_above0_short(&m_hold_heavy_timer);
    dec_if_above0_short(&m_climb_cooldown);
    dec_if_above0_short(&m_walk_timer);
    dec_if_above0_short(&m_water_run_timer);
    dec_if_above0_short(&m_quicksand_run_timer);
    dec_if_above0_short(&m_quicksand_jump_timer);
    dec_if_above0_short(&m_teleport_timer);

    if (m_teleport_timer == 1)
        coop_warp_arrows_off(this); /* sm64ds-coop: g_show_touch_screen_arrows = 0, the same */

    if (m_is_control_disabled == 0) {
        dec_if_above0_short(&m_balloon_timer);
        if (dec_if_above0_short(&m_fire_timer) == 0)
            end_fire();
        if (dec_if_above0_short(&m_powerup_timer) == 0) {
            end_wings();
            end_vanish();
            end_metal();
        }
        if (dec_if_above0_short(&m_mega_timer) == 0)
            end_mega();

        if (m_prev_area_id != m_area_id) {
            m_prev_area_id = m_area_id;
            m_mouth_hold_timer = 0;
        }
        if (dec_if_above0_short(&m_mouth_hold_timer) == 0 && m_obj_in_mouth != 0)
            release_mouthful();
    }

    {
        s16 ang = m_desired_angle_y;
        m_prev_desired_angle_y = ang;
        m_desired_angle_y = g_controller_inputs[g_active_player_slot].ang;
        if (g_session_state == 0 && !coop_native_running()) {
            s16 add = get_angle_to_camera(0);
            s16 *p = &m_desired_angle_y;
            *p = (s16)(*p + add);
        } else {
            s16 add = get_angle_to_camera(m_player_no);
            s16 *p = &m_desired_angle_y;
            *p = (s16)(*p + add);
        }
    }

    check_warp_request();
    update_camera_mode();
    try_become_fire_yoshi();

    {
        daPly_c::MachineState *st = m_state;
        if (st->m_main != 0)
            (this->*(st->m_main))();
    }

    if ((u16)(m_state_flags & PLAYER_SF_ANIM_CHANGED) != 0) {
        this->change_state(st_respawn);
        m_state_flags &= ~PLAYER_SF_ANIM_CHANGED;
    }

    if (m_is_no_control != 0)
        fall_flag = 1;
    else
        fall_flag = 0;
    if (g_current_sublevel == SUBLEVEL_HABATAKE && is_state(st_level_enter) != 0)
        fall_flag = 0;

    if (m_is_airborne == 0 || fall_flag != 0 || m_peak_y < m_pos.y)
        m_peak_y = m_pos.y;

    if (m_is_airborne == 0 && m_is_fall_screaming != 0) {
        Audio::play_char_voice(m_character, NCS_SE_VO_STOP, m_cam_space_pos);
        m_is_fall_screaming = 0;
    }
    if (m_is_airborne != 0 && m_is_fall_screaming == 0 && is_state(st_spin) == 0 &&
        (m_peak_y - m_pos.y) > FX32_CONST(1150)) {
        m_is_fall_screaming = 1;
        Audio::play_char_voice(m_character, NCS_SE_VO_FALL, m_cam_space_pos);
    }

    if (m_is_in_shallow_water != 0 && m_is_underwater == 0 && m_is_airborne == 0)
        spawn_water_surface_effect(m_horz_speed);

    m_pre_clsn_angle_y = m_angle.y;
    m_state_flags &= ~(PLAYER_SF_RELEASE_NO_CONTROL | PLAYER_SF_TALK_PENDING);

    if (m_has_wings != 0)
        m_models.m_anm_model2.advance();

    m_pre_clsn_pos = m_pos;
    update_pos_with_surface_forces(&md_cc_ac_pos_c);
    update_yoshi_trail();

    {
        s32 *p = (s32 *)LAU((int)&v0);
        s32 z = 0;
        p[0] = z;
        p[1] = z;
        {
            daPly_c::MachineState *st = &st_ledge_hang;
            p[2] = z;
            if (is_state(*st) != 0) {
                if (m_is_mega != 0) {
                    s32 t = FX32_CONST(300);
                    v0.y = -t;
                } else {
                    s32 t = FX32_CONST(100);
                    v0.y = -t;
                }
            } else if (is_state(st_headstand) != 0) {
                v0.y = FX32_CONST(100);
            }
        }
    }
    v1.x = v0.x;
    v1.y = v0.y;
    v1.z = v0.z;
    md_cc_ac_pos_c.set_pos_relative_to_actor(v1);
    update_ground_collision();

    if (m_is_in_shallow_water != 0)
        m_ground_sound_type = 3;

    if (g_debug_settings.force_ledge_hang != 0) {
        g_debug_settings.force_ledge_hang = 0;
        this->change_state(st_fall);
        m_state_step = 0;
        this->change_state(*reinterpret_cast<daPly_c::MachineState *>(&st_ledge_hang));
    }

    refresh_scale_anim();
    update_player_contact();

    {
        u16 t = m_invincible_timer;
        if (t != 0) {
            if (t == 1)
                md_cc_ac_pos_c.vuln_flags |= DCC_NO_VERTICAL_PUSHBACK;
            else
                md_cc_ac_pos_c.vuln_flags &= ~DCC_NO_VERTICAL_PUSHBACK;
        }
    }

    md_cc_ac_pos_c.clear();
    if (m_is_body_clsn_enabled != 0)
        md_cc_ac_pos_c.refresh_frame();

    if (g_session_state == 0 || coop_native_running())
        g_active_player_slot = 0; /* sm64ds-coop: slot 0 is this console's own player */
    else
        g_active_player_slot = g_local_player_id;

    prepare_draw();

    {
        s32 mesh_scale = m_tongue_hit_dist;
        if (mesh_scale != 0) {
            u8 ch = m_use_alt_body_model;
            Mat4x3 *t4 = &m_models.m_head_models[(ch << 2) + 3]->data.transforms[3];
            if (mesh_scale < 0)
                mesh_scale = -mesh_scale;
            t4->t.z = mesh_scale >> 3;
        }
    }

    g_carried_yoshi_egg_params = 0;
    if (create_param == PLAYER_CHAR_YOSHI) {
        void *p = m_held_obj_queue[0];
        if (p != 0)
            g_carried_yoshi_egg_params = ((daYegg_c *)p)->m_param_high;
    }

coop_publish:
    /* sm64ds-coop: publish local player state & ensure remote puppets exist */
    if (m_player_no == 0) {
        coop_tick_outside(); /* link step (link_step) never runs outside VS; in a session NsStep sends */
    }
    if (coop_is_active() && !IsVsMode() && m_player_no == 0)
        coop_player_publish_fx(this);
    if (coop_is_active() && !IsVsMode() && m_player_no == 0) {
        dExtAnmModel_c *body = m_models.m_body_models[get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0)];
        int slotMask = coop_publish_local_state(
            (u8)g_current_sublevel, m_area_id, &m_pos.x, m_angle.y,
            (u16)(m_char_file_base >> 2), (u16)(body ? (body->curr_frame >> 8) : 0),
            (u8)(create_param & 3), (u8)(m_character & 3));
        int slot;
        if (coop_native()) {
            slotMask = 0; /* native: the link step spawns the other player (coop_sync_step) */
        }
        for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
            if ((slotMask & (1 << slot)) != 0 && g_players[slot] == 0) {
                FxVec3 at = m_pos;
                g_players[slot] = (daPly_c *)dActor_c::spawn(
                    PROFILE_PLAYER, ((u32)(slot & 3) << 6) | (u32)(PLAYER_CHAR_YOSHI << 3 | PLAYER_CHAR_YOSHI), at, &m_angle, -1, -1);
            }
        }
    }

    return 1;
}

#undef LAU

// daPly_c::init_resources.
// The 0x14-byte block allocated for m_held_obj_queue is zeroed in place with
// mwccarm's __builtin__clear intrinsic: that is the compiler's inline CLEAR
// (5 x 4 strb post-inc, subs/bne) aimed at the heap pointer itself. Value-
// init, placement new, struct assignment and memset all go through a stack
// temporary or an out-of-line __clear/memset call instead.
// Also: decl order td,tx,tz + load order for dBgCh_Gnd pos regs.

s32 daPly_c::init_resources() {
    extern void d_bg_ch_actr_set_wall_rejection_half_extent(int *p, int a);
    void load_silver_star_and_number(void);
    void set_cap_held_by_toad(void);
    int start_with_far_camera(void);
    extern s8 g_star_select_picked_character;
    extern u8 g_prev_return_state;
    FxVec3 pos;
    unsigned int a, b;
    u8 n8;
    u8 sub;
    int changed;
    int i; unsigned int u;
    u8 f254;
    u8 cur;
    int td, tx, tz;

    a = create_param;
    m_player_no = (a >> 6) & 3;
    if (m_player_no == 0)
        coop_native_begin(); /* sm64ds-coop native sync: a stage session starts */
    n8 = a >> 8;
    b = create_param;
    sub = (b >> 3) & 7;
    m_character = b & 7;
    pad_6da[0] = sub;
    changed = 0;
    if (!IsVsMode()) {
        if (sublevel_to_level(g_current_sublevel) == COURSE_CASTLE) {
            g_carried_yoshi_egg_params = 0;
            cur = m_character;
            if (sub != cur) {
                g_star_select_picked_character = -1;
                sub = cur;
                g_player_characters[m_player_no] = m_character;
                changed = 1;
            }
        }
        if (g_star_select_picked_character >= 0) sub = m_character;
    }
    create_param = sub;
    if (!is_castle_fall_cutscene_running() &&
        (IsVsMode() || (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) != 0 ||
         is_kuppa_script_running())) {
        if (m_player_no == g_local_player_id) {
            play_character_sound();
            load_character_voices();
        }
    }
    load_models_and_anims();
    if (changed != 0)
        start_cap_change();
    m_trail_pos = da_ply_alloc_trail_positions();
    m_trail_flags = (u8 *)::operator new[](50);
    m_held_obj_queue = (dActor_c **)::operator new[](5 * sizeof(dActor_c *));
    __builtin__clear((void *)m_held_obj_queue, 5 * sizeof(dActor_c *));
    m_scale.x = FX32_ONE;
    m_scale.y = FX32_ONE;
    m_scale.z = FX32_ONE;
    init_body_clsn();
    m_mesh_clsn.init(this, FX32_CONST(50.0), FX32_CONST(50.0), &m_prev_angle, &m_angle);
    d_bg_ch_actr_set_wall_rejection_half_extent((int *)&m_mesh_clsn, FX32_CONST(40));
    m_terminal_velocity = -FX32_CONST(75);
    m_spawn_pos = m_pos;
    m_spawn_angle_y = m_angle.y;
    m_ground_y = PLY_NO_FLOOR_Y;
    m_water_surface_y = PLY_NO_FLOOR_Y;
    m_toxic_surface_y = PLY_NO_FLOOR_Y;
    m_opacity = PLAYER_OPACITY_MAX;
    m_floor_path_id = 255;
    m_prev_area_id = m_area_id;
    f254 = g_carried_yoshi_egg_params;
    if (f254 != 0) {
        if (create_param == PLAYER_CHAR_YOSHI) {
            m_egg_params = f254;
            spawn_egg();
            if ((f254 & 0x80) != 0) {
                if ((m_loaded_resource_flags & 1) == 0) {
                    load_silver_star_and_number();
                    m_loaded_resource_flags |= 1;
                }
            }
        }
    }
    g_carried_yoshi_egg_params = 0;
    if (g_prev_return_state == 1) {
        if (SaveImage::has_player_lost_cap() != 0)
            set_cap_held_by_toad();
    }
    start_level_entry(n8);
    dBgCh_Gnd rc;
    tz = m_pos.z;
    tx = m_pos.x;
    td = g_level_max_y;
    pos.x = tx;
    pos.y = td;
    pos.z = tz;
    rc.m_probe_height = td * 2;
    rc.set_obj_and_pos(pos, this);
    rc.start_detecting_water();
    if (g_current_sublevel == SUBLEVEL_PEACH_SLIDER) {
        g_return_sublevel = 2;
        g_return_entrance_id = 14;
    }
    if (start_with_far_camera() != 0) m_use_far_camera = 1;
    m_peak_y = m_pos.y;
    return 1;
}

/* defined in src/game/actors/d_a_obj1up_logo.cpp */

void daPly_c::load_models_and_anims() {
    extern s8 g_num_stage_stars[];
    extern AnimationFileRef g_y_head_eat_out_animation_file;
    extern AnimationFileRef g_y_head_eat_animation_file;
    extern AnimationFileRef g_b_mario_start_animation_file;
    s32 i;
    s32 j;
    s32 bodyId;
    void* ma;
    void* p;
    s32 n;
    s32 k;
    s32 outer;
    dExtAnmTexPat_c *texseq;
    SharedFileRef *entry;

    dExtFrameCtrl_c::load_file(g_carry_pose_animation_file);
    dExtFrameCtrl_c::load_file(g_w_carry_pose_animation_file);
    dExtFrameCtrl_c::load_file(g_y_head_eat_out_animation_file);
    dExtFrameCtrl_c::load_file(g_y_head_eat_fail_animation_file);
    dExtFrameCtrl_c::load_file(g_y_head_eat_success_animation_file);
    dExtFrameCtrl_c::load_file(g_y_head_eat_animation_file);
    dExtFrameCtrl_c::load_file(g_wing_flutter_animation_file);

    if (g_num_stage_stars[m_player_no] != 0) {
        load_silver_star_and_number();
        m_loaded_resource_flags |= 1;
    }

    {
        s32 b = create_param;
        s32 a = m_character;
        if (a != b) {
        switch (b) {
        case PLAYER_CHAR_MARIO:
            dExtSimpleModel_c::load_file(g_mario_cap_model_file);
            m_loaded_resource_flags |= 2;
            break;
        case PLAYER_CHAR_LUIGI:
            dExtSimpleModel_c::load_file(g_luigi_cap_model_file);
            m_loaded_resource_flags |= 4;
            break;
        case PLAYER_CHAR_WARIO:
            dExtSimpleModel_c::load_file(g_wario_cap_model_file);
            m_loaded_resource_flags |= 8;
            break;
        }
    }
    }

    dExtAnmTexPat_c::load_file(g_tx_wait_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_tx_sdown_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_tx_bkdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_tx_jfdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_tx_firejmp_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_tx_fjpend_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_wait_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_sdown_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_bkdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_jfdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_firejmp_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_fjpend_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_wait_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_sdown_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_bkdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_jfdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_firejmp_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_w_tx_fjpend_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_wait_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_sdown_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_bkdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_jfdwn_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_firejmp_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_y_tx_fjpend_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_bodytrans_tex_seq_file);
    dExtAnmTexPat_c::load_file(g_l_tx_headtrans_tex_seq_file);

    if (!IsVsMode()) {
        dExtFrameCtrl_c::load_file(g_b_mario_start_animation_file);
        dExtSimpleModel_c::load_file(g_number_model_file);
        dExtSimpleModel_c::load_file(g_big1_up_number_model_file);
        dExtFrameCtrl_c::load_file(g_n_carry_pose_animation_file);
        dExtAnmTexPat_c::load_file(g_tx_gas_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_damage_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_damage_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_sleep_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_sleep_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_sleep_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_sleep_to_lie_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_lie_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_lie_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_return_down_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_ed_kiss_to_pose_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_tx_ed_kiss_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_gas_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_damage_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_damage_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_sleep_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_sleep_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_sleep_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_sleep_to_lie_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_lie_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_lie_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_return_down_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_l_tx_ed_amazed_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_gas_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_damage_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_damage_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_sleep_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_sleep_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_sleep_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_sleep_to_lie_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_lie_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_lie_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_return_down_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_w_tx_ed_amazed_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_gas_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_damage_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_damage_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_sleep_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_sleep_start_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_sleep_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_sleep_to_lie_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_lie_wait_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_lie_end_tex_seq_file);
        dExtAnmTexPat_c::load_file(g_y_tx_return_down_tex_seq_file);
    }

    if (!IsVsMode()) {
        m_char_file_base = 0;
    } else {
        m_char_file_base = (PLAYER_ANIM_E_SHOCK * PLAYER_ANIM_FILES_PER_ANIM);
        load_vs_anim_files();
    }

    dExtFrameCtrl_c::load_file(*g_player_anim_files[m_char_file_base]);

    i = 0;
    do {
        m_models.m_body_models[i] = new dExtAnm2Model_c;
        m_models.m_body_models[i]->set_file(dExtSimpleModel_c::load_file(*s_body_model_files[i]), 1, 1);
        m_models.m_body_models[i]->set_other_anim((BCAFile *)g_player_anim_files[i + 196]->file_ptr, 0,
                                              FX32_ONE, 0);
        m_models.m_body_tex_params[i] = player_save_tex_image_params(m_models.m_body_models[i]);
        i++;
    } while (i < 4);

    reset_head_and_spine_rot();

    i = 0;
    do {
        if (i == 3) {
            m_models.m_head_models[i] = new dExtAnmModel_c;
            m_models.m_head_models[i]->set_file(dExtSimpleModel_c::load_file(*s_head_cap_model_files[i]), 1,
                                            1);
            ((dExtAnmModel_c *)m_models.m_head_models[i])
                ->set_anim((BCAFile *)g_y_head_eat_animation_file.file_ptr, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        } else {
            m_models.m_head_models[i] = new dExtSimpleModel_c;
            m_models.m_head_models[i]->set_file(dExtSimpleModel_c::load_file(*s_head_cap_model_files[i]), 1,
                                            1);
        }
        m_models.m_head_tex_params[i] = player_save_tex_image_params(m_models.m_head_models[i]);
        i++;
    } while (i < 4);

    j = 0;
    do {
        p = new dExtSimpleModel_c;
        {
            s32 idx = j + 4;
            m_models.m_head_models[idx] = (dExtSimpleModel_c *)p;
            m_models.m_head_models[idx]->set_file(dExtSimpleModel_c::load_file(*s_head_no_cap_model_files[j]),
                                              1, 1);
            m_models.m_head_tex_params[idx] = player_save_tex_image_params(m_models.m_head_models[idx]);
        }
        j++;
    } while (j < 4);

    if (!IsVsMode()) {
        m_models.m_sleep_bubble_model = new dExtSimpleModel_c;
        m_models.m_sleep_bubble_model->set_file(dExtSimpleModel_c::load_file(g_abuku_model_file), 1, -1);

        if (g_current_sublevel != 2 && g_current_sublevel != 5 && g_current_sublevel != 4) {
            m_loaded_resource_flags |= PLAYER_RES_POWERUP_MODELS;
            m_models.m_body_models[4] = new dExtAnm2Model_c;
            m_models.m_body_models[4]->set_file(dExtSimpleModel_c::load_file(g_wario_metal_model_file), 1,
                                            -1);
            m_models.m_body_models[4]->set_other_anim((BCAFile *)g_player_anim_files[(PLAYER_ANIM_CARRY_POSE * PLAYER_ANIM_FILES_PER_ANIM + PLAYER_CHAR_WARIO)]->file_ptr, 0,
                                                  FX32_ONE, 0);
            m_models.m_anm_model1.set_file(dExtSimpleModel_c::load_file(g_b_mario_all_model_file), 1, 1);
            m_models.m_anm_model1.set_anim((BCAFile *)g_b_mario_start_animation_file.file_ptr, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
            m_models.m_anm_model2.set_file(dExtSimpleModel_c::load_file(g_wing_model_file), 1, 1);
            m_models.m_anm_model2.set_anim((BCAFile *)g_wing_flutter_animation_file.file_ptr, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
        }
    } else {
        m_models.m_anm_model2.set_file(dExtSimpleModel_c::load_file(g_wing_model_file), 1, 1);
        m_models.m_anm_model2.set_anim((BCAFile *)g_wing_flutter_animation_file.file_ptr, PLAYER_ANIM_FLAG_LOOP, FX32_ONE, 0);
    }

    m_shadow_model.init_cylinder();

    bodyId = get_body_model_id(3, 0);
    ma = m_models.m_body_models[bodyId];
    m_vs_yoshi_material_param =
        (m_player_no << 1) + ((dExtAnmModel_c *)ma)->data.materials->tex_image_param;
    if (m_player_no != 0 && g_players[0] != 0) /* the shared model's material holds the colour drawn last */
        m_vs_yoshi_material_param = (m_player_no << 1) + g_players[0]->m_vs_yoshi_material_param;

    n = 0;
    if (IsVsMode())
        n = PLAYER_TEXSEQ_VS_FIRST;

    if (n < PLAYER_TEXSEQ_END) {
        outer = n * 4;
        do {
            k = 0;
            texseq = m_models.m_tex_seq_body;
            do {
                entry = g_player_tex_seq_files[outer + k];
                dExtAnmTexPat_c::prepare(*(BMDFile *)s_head_cap_model_files[k]->file_ptr,
                                         *(BTPFile *)entry->file_ptr);
                if (n == (PLAYER_TEXSEQ_END - 1)) {
                    texseq->set_file(*(BTPFile *)entry->file_ptr, 0, FX32_ONE, 0);
                }
                k++;
                texseq++;
            } while (k < 4);
            n++;
            outer += 4;
        } while (n < PLAYER_TEXSEQ_END);
    }

    dExtAnmTexPat_c::prepare(*(BMDFile *)g_luigi_model_file.file_ptr,
                             *(BTPFile *)g_l_tx_bodytrans_tex_seq_file.file_ptr);
    m_models.m_tex_seq_player[0].set_file(*(BTPFile *)g_l_tx_bodytrans_tex_seq_file.file_ptr, 0, FX32_ONE, 0);
    dExtAnmTexPat_c::prepare(*(BMDFile *)g_luigi_head_cap_model_file.file_ptr,
                             *(BTPFile *)g_l_tx_headtrans_tex_seq_file.file_ptr);
    m_models.m_tex_seq_player[1].set_file(*(BTPFile *)g_l_tx_headtrans_tex_seq_file.file_ptr, 0, FX32_ONE, 0);
}

void daPly_c::play_character_sound() {
    coop_voice_group((void *)s_character_sound_groups[m_character & 3]);
}

void daPly_c::load_character_voices() {
    if (IsVsMode())
        return;
    sound_load_group_above_voices((void *)s_character_voice_groups[create_param & 3]);
}

void daPly_c::init_body_clsn() {
    FxVec3 v;
    v.x = s_body_clsn_offset[0];
    v.y = s_body_clsn_offset[1];
    v.z = s_body_clsn_offset[2];
    md_cc_ac_pos_c.init(this, v, FX32_CONST(40), FX32_CONST(150), 0x400008, 0x4f3ffe0);
}

/* Writes the head (bone 15) and spine (bone 8) rotations, reads bone 1's
   translation as root motion, and resets every other bone's translation
   from the BMD file's rest pose. */
void daPly_c::update_bone_rotations() {
    ModelJoint *md;
    BMDFile *mp;
    BMDBone *r4p;
    int id;
    FxVec3 d;

    id = get_body_model_id(create_param & PLAYER_PARAM_CHAR_MASK, 0);
    {
        ModelParts *p = &m_models.m_body_models[id]->data;
        md = p->bones;
        mp = p->model_file;
    }
    r4p = mp->bones;

    md[8].rot_y += m_spine_rot[1];
    md[8].rot_z += m_spine_rot[2];

    {
        int b = m_head_rot_mode;
        if (b == 0) {
        } else if (b == 1) {
            md[15].rot_x += (u16)m_head_rot[0];
            md[15].rot_y += (u16)m_head_rot[1];
            md[15].rot_z += (u16)m_head_rot[2];
        } else if (b == 2) {
            md[15].rot_x = *m_head_rot;
            md[15].rot_y = m_head_rot[1];
            md[15].rot_z = m_head_rot[2];
        } else if (b == 3) {
            md[15].rot_z = (s16)(*m_head_rot + DEG(90));
            md[15].rot_y = m_head_rot[1];
            md[15].rot_x = m_head_rot[2];
            md[8].rot_z = *m_spine_rot;
            md[8].rot_x = m_spine_rot[1];
            md[8].rot_y = m_spine_rot[2];
        } else if (b == 4) {
            approach_linear2(m_head_rot[0], (s16)(md[15].rot_z - DEG(90)), DEG(5.625));
            approach_linear2(m_head_rot[1], md[15].rot_y, DEG(5.625));
            approach_linear2(m_head_rot[2], md[15].rot_x, DEG(5.625));
            md[15].rot_z = (s16)(*m_head_rot + DEG(90));
            md[15].rot_y = m_head_rot[1];
            md[15].rot_x = m_head_rot[2];
        }
    }

    m_head_bone_rot[0] = md[15].rot_x;
    m_head_bone_rot[1] = md[15].rot_y;
    m_head_bone_rot[2] = md[15].rot_z;

    md->trans_x = r4p->trans_x;
    md->trans_y = r4p->trans_y;
    md->trans_z = r4p->trans_z;

    {
        int b = m_root_motion_mode;
        if (b != 0) {
            if ((b & 1) == 1) {
                m_state_target.x = md[1].trans_x;
                if (m_root_motion_mode < 3)
                    m_state_target.y = 0;
                else
                    m_state_target.y = md[1].trans_y;
                m_state_target.z = md[1].trans_z;
                m_state_anchor = m_state_target;
                m_root_motion_mode++;
            } else {
                d.x = (md[1].trans_x - m_state_target.x) << 3;
                if (m_root_motion_mode < 3)
                    d.y = 0;
                else
                    d.y = (md[1].trans_y - m_state_target.y) << 3;
                d.z = (md[1].trans_z - m_state_target.z) << 3;
                vec3_rotate_y_and_translate(&m_pos, &m_pos, m_angle.y, &d);
                m_state_target.x = md[1].trans_x;
                if (m_root_motion_mode >= 3)
                    m_state_target.y = md[1].trans_y;
                m_state_target.z = md[1].trans_z;
            }
            md[1].trans_x = 0;
            if (m_root_motion_mode >= 3)
                md[1].trans_y = 0;
            md[1].trans_z = 0;
        }
    }

    md += 2;
    r4p += 2;
    {
        s16 i = 2;
        if (mp->num_bones > 2) {
            do {
                md->trans_x = r4p->trans_x;
                md->trans_y = r4p->trans_y;
                md->trans_z = r4p->trans_z;
                i = (s16)(i + 1);
                md++;
                r4p++;
            } while ((u32)i < mp->num_bones);
        }
    }
}

void daPly_c::reset_head_and_spine_rot() {
    m_spine_rot[0] = 0;
    m_spine_rot[1] = 0;
    m_spine_rot[2] = 0;
    m_head_rot[0] = 0;
    m_head_rot[1] = 0;
    m_head_rot[2] = 0;
    m_head_rot_mode = 0;
}

/* Out-of-line ~daPly_c is the key function. The variants come out D2, D0,
 * D1; the cartridge order is D0 then D1, and D2 is not in the cartridge. The
 * vtable's typeinfo and type name are compared against the cartridge's
 * records. */
daPly_c::~daPly_c() {}

/* Every member is built by the compiler. m_models' implicit constructor is
 * inlined with its own `this` (daPly_c + 0xdc), which is the second base
 * register the retail body carries. C2 is not in the cartridge. */
daPly_c::daPly_c() {}

int daPly_c::on_yoshi_try_eat() {
    return 1;
}

extern "C" {
extern unsigned short s_rainbow_toon_table[];
void player_rotate_toon_table(void *) {
    unsigned short *dst = s_rainbow_toon_table;
    unsigned short a = *dst;
    unsigned short b = dst[1];
    /* byte +4 kept: &dst[2] adds a word (measured). */
    unsigned short *src = (unsigned short *)((char *)dst + 4);
    int i;
    for (i = 2; i < 32; i++) {
        *dst++ = *src++;
    }
    dst[0] = a;
    dst[1] = b;
}

/* Blends one RGB555 channel: to * t plus the already-scaled from term. */
static inline int color_lerp(int to, int t, int from_scaled) {
    return (to * t) + from_scaled;
}

/* Blends RGB555 colour from toward to by the fx12 weight t (0..0x1000).
 * The first argument is not read. */
int color_interp(int unused, int from, int to, int t) {
    int r;
    int g;
    int b;
    int s;
    unsigned int out;
    if (t >= FX32_CONST(1)) {
        return to;
    }
    if (t <= 0) {
        return from;
    }
    s = FX32_CONST(1) - t;
    r = (from & RGB555_R_MASK) * s;
    g = (from & RGB555_G_MASK) * s;
    b = (from & RGB555_B_MASK) * s;
    r = color_lerp(to & RGB555_R_MASK, t, r);
    g = color_lerp(to & RGB555_G_MASK, t, g);
    b = color_lerp(to & RGB555_B_MASK, t, b);
    out = ((r | g) | b) << 4;
    return out >> 16;
}
}

extern "C" {
/* Blends the 32-entry ramp toward s_rainbow_toon_table (which
 * player_rotate_toon_table rotates) by blend, into the ramp's second half,
 * and hands that half to G3X_SetToonTable. */
void player_blend_toon_table(void *ramp, int blend) {
    unsigned short *src = ((blend_color_ramp *)ramp)->base;
    unsigned short *target = s_rainbow_toon_table;
    unsigned short *dst = ((blend_color_ramp *)ramp)->blended;
    int i;
    for (i = 0; i < 32; i++) {
        *dst++ = color_interp((int)ramp, *src++, *target++, blend);
    }
    G3X_SetToonTable(((blend_color_ramp *)ramp)->blended);
}

/* Fills both halves of the ramp with the grey ramp (i, i, i) and clears
 * DISP3DCNT bits 1, 12 and 13. */
blend_color_ramp::blend_color_ramp() {
    unsigned short *dst = base;
    unsigned short *copy = blended;
    int i = 0;
    do {
        unsigned short grey = (i * 1024) | (i | (i * 32));
        *dst++ = grey;
        *copy++ = grey;
        i++;
    } while (i < 32);
    REG_DISP3DCNT &= ~(REG_G3X_DISP3DCNT_THS_MASK | REG_G3X_DISP3DCNT_RO_MASK | REG_G3X_DISP3DCNT_GO_MASK);
}
}

/* What the three material helpers below read from a model: its resource
 * at +0x08 (material count at +0x24) and its runtime materials at +0x0c,
 * 0x30 bytes each with TEXIMAGE_PARAM at +0x1c. */
struct ModelMaterialRes {
    char pad[36];
    unsigned int num_materials; /* 0x24 */
};

struct ModelMaterial {
    char pad[28];
    unsigned int tex_image_param; /* 0x1c */
    char pad2[16];
};
extern "C" {
/* Zeroes every material's TEXIMAGE_PARAM (the untextured cap flash). */
void player_clear_tex_image_params(void *model) {
    void **p = (void **)((char *)model + 8);
    ModelMaterialRes *res = (ModelMaterialRes *)p[0];
    unsigned int n = res->num_materials;
    ModelMaterial *mat = (ModelMaterial *)p[1];
    unsigned int i;
    for (i = 0; i < n; i++, mat++)
        mat->tex_image_param = 0;
}

/* Writes the words player_save_tex_image_params saved back into the materials. */
void player_restore_tex_image_params(void *model, int *saved) {
    void **p = (void **)((char *)model + 8);
    ModelMaterialRes *res = (ModelMaterialRes *)p[0];
    unsigned int n = res->num_materials;
    ModelMaterial *dst = (ModelMaterial *)p[1];
    unsigned int i;
    for (i = 0; i < n; i++, dst++, saved++)
        dst->tex_image_param = *saved;
}

/* Allocates one word per material and saves each TEXIMAGE_PARAM into it. */
int *player_save_tex_image_params(void *model) {
    void **pp;
    ModelMaterialRes *res;
    unsigned int count;
    int *out;
    int *p;
    ModelMaterial *src;
    unsigned int i;

    pp = (void **)((long long)(int)((char *)model + 8));
    res = (ModelMaterialRes *)pp[0];
    count = res->num_materials;
    out = (int *)::operator new[](count << 2);

    p = out;
    src = (ModelMaterial *)pp[1];
    for (i = 0; i < count; i++, src++)
        *p++ = src->tex_image_param;
    return out;
}
}

/* Zero-filled .bss owned by this TU that nothing constructs. */
extern "C" {
int s_body_clsn_offset[3];
script_command s_script_commands[14];
unsigned int s_script_commands_ready;
anim_script_step s_anim_script_ed_kiss_wait[1];
}

/* The player's files: archive IDs of the models, animations and texture
 * sequences the handles below load. Unnamed IDs are spelled as numbers. */
enum PlayerAssetId {
    ASSET_B_MARIO_ALL_BMD = 0x04be,
    ASSET_B_MARIO_BODY_BMD = 0x04bf,
    ASSET_B_MARIO_HEAD_CAP_BMD = 0x04c0,
    ASSET_B_MARIO_START_BCA = 0x04c1,
    ASSET_COLD_WAIT_BCA = 1218,
    ASSET_COLD_WAIT_END_BCA = 1219,
    ASSET_COLD_WAIT_START_BCA = 1220,
    ASSET_DAMAGE_START_BCA = 0x04c5,
    ASSET_DAMAGE_WAIT_BCA = 0x04c6,
    ASSET_DOOR_PULL_BCA = 0x04c7,
    ASSET_DOOR_PUSH_BCA = 0x04c8,
    ASSET_DROWN_DIE_BCA = 1225,
    ASSET_ED_CAP_OFF_BCA = 0x04ca,
    ASSET_ED_CAP_OFF_WAIT_BCA = 0x04cb,
    ASSET_ED_FLY_BCA = 0x04cc,
    ASSET_ED_FLY_START_BCA = 0x04cd,
    ASSET_ED_KISS_TO_POSE_BCA = 0x04ce,
    ASSET_ED_KISS_WAIT_BCA = 0x04cf,
    ASSET_ED_LOOK_LEFT_BCA = 0x04d0,
    ASSET_ED_LOOK_LEFT_END_BCA = 0x04d1,
    ASSET_ED_LOOK_LEFT_WAIT_BCA = 0x04d2,
    ASSET_ED_NOD_BCA = 0x04d3,
    ASSET_ED_PUTUP_WAIT_BCA = 0x04d4,
    ASSET_ED_WAIT_BCA = 0x04d5,
    ASSET_ED_WAVE_BCA = 0x04d6,
    ASSET_E_DOWN_BCA = 0x04d7,
    ASSET_FALL_DIE_BCA = 0x04d8,
    ASSET_FALL_SAND_BCA = 0x04d9,
    ASSET_FIRST_CHANGE_BCA = 0x04da,
    ASSET_GAS_DIE_BCA = 0x04db,
    ASSET_GAS_WAIT_BCA = 0x04dc,
    ASSET_H_CARRY_START_BCA = 0x04dd,
    ASSET_H_CARRY_THROW_BCA = 1246,
    ASSET_H_CARRY_WAIT_BCA = 0x04df,
    ASSET_H_CARRY_WALK_BCA = 0x04e0,
    ASSET_KEY_GET_BCA = 0x04e1,
    ASSET_KEY_OPEN_BCA = 0x04e2,
    ASSET_LIE_END_BCA = 0x04e3,
    ASSET_LIE_WAIT_BCA = 0x04e4,
    ASSET_L_ED_AMAZED_BCA = 0x04e5,
    ASSET_L_ED_CAP_OFF_BCA = 0x04e6,
    ASSET_L_ED_CAP_OFF_WAIT_BCA = 0x04e7,
    ASSET_L_ED_LOOKUP_WAIT_BCA = 0x04e8,
    ASSET_L_ED_LOOK_MARIO_BCA = 0x04e9,
    ASSET_L_ED_LOOK_M_WAIT_BCA = 0x04ea,
    ASSET_L_ED_WAIT_BCA = 0x04eb,
    ASSET_L_ENTRY_WAIT_BCA = 0x04ec,
    ASSET_L_ENTRY_WAIT_END_BCA = 0x04ed,
    ASSET_L_FIRST_CHANGE_BCA = 0x04ee,
    ASSET_L_LIE_END_BCA = 0x04ef,
    ASSET_L_LIE_WAIT_BCA = 0x04f0,
    ASSET_L_OP_LOOK_WARIO_BCA = 0x04f1,
    ASSET_L_OP_NOD_BCA = 0x04f2,
    ASSET_L_OP_TURN_BCA = 0x04f3,
    ASSET_L_SLEEP_END_BCA = 0x04f4,
    ASSET_L_SLEEP_START_BCA = 0x04f5,
    ASSET_L_SLEEP_TO_LIE_BCA = 0x04f6,
    ASSET_L_SLEEP_WAIT_BCA = 0x04f7,
    ASSET_L_TX_DAMAGE_START_BTP = 0x04f8,
    ASSET_L_TX_DAMAGE_WAIT_BTP = 0x04f9,
    ASSET_L_TX_ED_AMAZED_BTP = 0x04fa,
    ASSET_L_TX_GAS_WAIT_BTP = 0x04fb,
    ASSET_L_TX_LIE_END_BTP = 0x04fc,
    ASSET_L_TX_LIE_WAIT_BTP = 0x04fd,
    ASSET_L_TX_RETURN_DOWN_BTP = 0x04fe,
    ASSET_L_TX_SLEEP_END_BTP = 0x04ff,
    ASSET_L_TX_SLEEP_START_BTP = 0x0500,
    ASSET_L_TX_SLEEP_TO_LIE_BTP = 0x0501,
    ASSET_L_TX_SLEEP_WAIT_BTP = 0x0502,
    ASSET_M_ENTRY_WAIT_BCA = 0x0503,
    ASSET_M_ENTRY_WAIT_END_BCA = 0x0504,
    ASSET_N_CARRY_LOST_BCA = 0x0505,
    ASSET_N_CARRY_POSE_BCA = 0x0506,
    ASSET_N_CARRY_PUT_BCA = 0x0507,
    ASSET_N_CARRY_START_BCA = 0x0508,
    ASSET_N_CARRY_WAIT_BCA = 0x0509,
    ASSET_N_CARRY_WALK_BCA = 0x050a,
    ASSET_OP_GO_BCA = 0x050b,
    ASSET_OP_WAIT_BCA = 0x050c,
    ASSET_PADDLE_1_BCA = 0x050d,
    ASSET_PADDLE_2_BCA = 0x050e,
    ASSET_PADDLE_CARRY_BCA = 0x050f,
    ASSET_PADDLE_END_BCA = 0x0510,
    ASSET_PUTON_T_CAP_BCA = 0x0511,
    ASSET_P_KOOPA_HOLD_BCA = 0x0512,
    ASSET_P_KOOPA_H_WAIT_BCA = 0x0513,
    ASSET_P_KOOPA_THROW_BCA = 1300,
    ASSET_RETURN_DOWN_BCA = 0x0515,
    ASSET_RETURN_NOCAP_BCA = 0x0516,
    ASSET_RETURN_STAR_BCA = 0x0517,
    ASSET_SCALE_UP_BCA = 0x0518,
    ASSET_SDROP_HEAD_BCA = 0x0519,
    ASSET_SDROP_HEAD_END_BCA = 0x051a,
    ASSET_SDROP_HEAD_WAIT_BCA = 0x051b,
    ASSET_SDROP_HIP_BCA = 0x051c,
    ASSET_SDROP_HIP_END_BCA = 0x051d,
    ASSET_SDROP_HIP_WAIT_BCA = 0x051e,
    ASSET_SDROP_LEG_BCA = 0x051f,
    ASSET_SDROP_LEG_END_BCA = 0x0520,
    ASSET_SDROP_LEG_WAIT_BCA = 0x0521,
    ASSET_SDROP_WAIT_BCA = 0x0522,
    ASSET_SDROP_WALK_BCA = 0x0523,
    ASSET_SHF_DIE_BCA = 0x0524,
    ASSET_SHOOT_BCA = 0x0525,
    ASSET_SHOOT_TO_FLY_BCA = 0x0526,
    ASSET_SLEEP_END_BCA = 0x0527,
    ASSET_SLEEP_START_BCA = 0x0528,
    ASSET_SLEEP_TO_LIE_BCA = 0x0529,
    ASSET_SLEEP_WAIT_BCA = 0x052a,
    ASSET_STAR_OPEN_BCA = 0x052b,
    ASSET_SU_HIPAT_BCA = 0x052c,
    ASSET_SU_HIPED_BCA = 0x052d,
    ASSET_SU_HIPSR_BCA = 0x052e,
    ASSET_SU_JUMP_BCA = 0x052f,
    ASSET_SU_JUMP_END_BCA = 0x0530,
    ASSET_SU_RUN_BCA = 0x0531,
    ASSET_SU_WAIT_BCA = 0x0532,
    ASSET_SU_WALK_BCA = 0x0533,
    ASSET_SU_WALK_END_BCA = 0x0534,
    ASSET_SU_WALK_START_BCA = 0x0535,
    ASSET_SWIM_BCA = 0x0536,
    ASSET_SWIM_ATTACK_BCA = 0x0537,
    ASSET_SWIM_CARRY_BCA = 0x0538,
    ASSET_SWIM_DAMAGE_BCA = 0x0539,
    ASSET_SWIM_DIE_BCA = 0x053a,
    ASSET_SWIM_IN_BCA = 0x053b,
    ASSET_SWIM_STAR_GET_BCA = 0x053c,
    ASSET_SWIM_THROW_BCA = 1341,
    ASSET_SWIM_WAIT_BCA = 0x053e,
    ASSET_S_DIE_BCA = 0x053f,
    ASSET_TX_DAMAGE_START_BTP = 0x0540,
    ASSET_TX_DAMAGE_WAIT_BTP = 0x0541,
    ASSET_TX_ED_KISS_TO_POSE_BTP = 0x0542,
    ASSET_TX_ED_KISS_WAIT_BTP = 0x0543,
    ASSET_TX_GAS_WAIT_BTP = 0x0544,
    ASSET_TX_LIE_END_BTP = 0x0545,
    ASSET_TX_LIE_WAIT_BTP = 0x0546,
    ASSET_TX_RETURN_DOWN_BTP = 0x0547,
    ASSET_TX_SLEEP_END_BTP = 0x0548,
    ASSET_TX_SLEEP_START_BTP = 0x0549,
    ASSET_TX_SLEEP_TO_LIE_BTP = 0x054a,
    ASSET_TX_SLEEP_WAIT_BTP = 0x054b,
    ASSET_WARIO_METAL_MODEL_BMD = 0x054c,
    ASSET_W_ED_AMAZED_WAIR_BCA = 0x054d,
    ASSET_W_ED_CAP_OFF_BCA = 0x054e,
    ASSET_W_ED_CAP_OFF_WAIT_BCA = 0x054f,
    ASSET_W_ED_LOOKUP_WAIT_BCA = 0x0550,
    ASSET_W_ED_WAIT_BCA = 0x0551,
    ASSET_W_ED_WAVE_BCA = 0x0552,
    ASSET_W_ENTRY_WAIT_BCA = 0x0553,
    ASSET_W_ENTRY_WAIT_END_BCA = 0x0554,
    ASSET_W_FIRST_CHANGE_BCA = 0x0555,
    ASSET_W_KEY_GET_BCA = 0x0556,
    ASSET_W_LIE_END_BCA = 0x0557,
    ASSET_W_LIE_WAIT_BCA = 0x0558,
    ASSET_W_OP_LOOK_LUIGI_BCA = 0x0559,
    ASSET_W_OP_NOD_BCA = 0x055a,
    ASSET_W_OP_POINT_BCA = 0x055b,
    ASSET_W_OP_TURN_BCA = 0x055c,
    ASSET_W_SLEEP_END_BCA = 0x055d,
    ASSET_W_SLEEP_START_BCA = 0x055e,
    ASSET_W_SLEEP_TO_LIE_BCA = 0x055f,
    ASSET_W_SLEEP_WAIT_BCA = 0x0560,
    ASSET_W_TX_DAMAGE_START_BTP = 0x0561,
    ASSET_W_TX_DAMAGE_WAIT_BTP = 0x0562,
    ASSET_W_TX_ED_AMAZED_BTP = 0x0563,
    ASSET_W_TX_GAS_WAIT_BTP = 0x0564,
    ASSET_W_TX_LIE_END_BTP = 0x0565,
    ASSET_W_TX_LIE_WAIT_BTP = 0x0566,
    ASSET_W_TX_RETURN_DOWN_BTP = 0x0567,
    ASSET_W_TX_SLEEP_END_BTP = 0x0568,
    ASSET_W_TX_SLEEP_START_BTP = 0x0569,
    ASSET_W_TX_SLEEP_TO_LIE_BTP = 0x056a,
    ASSET_W_TX_SLEEP_WAIT_BTP = 0x056b,
    ASSET_Y_ED_LOOKUP_WAIT_BCA = 1388,
    ASSET_Y_ED_LOOK_CAM_BCA = 1389,
    ASSET_Y_ED_SHY_TO_WAIT_BCA = 1390,
    ASSET_Y_ED_SHY_WAIT_BCA = 1391,
    ASSET_Y_ED_TURN_BCA = 1392,
    ASSET_Y_ED_WAIT_BCA = 1393,
    ASSET_Y_EGG_RUN_BCA = 1394,
    ASSET_Y_EGG_WAIT_BCA = 1395,
    ASSET_Y_LIE_END_BCA = 1396,
    ASSET_Y_LIE_WAIT_BCA = 1397,
    ASSET_Y_OP_LIE_TO_SIT_BCA = 1398,
    ASSET_Y_OP_SIT_TO_STAND_BCA = 1399,
    ASSET_Y_OP_SIT_WAIT_BCA = 1400,
    ASSET_Y_OP_STAND_WAIT_BCA = 1401,
    ASSET_Y_SLEEP_END_BCA = 1402,
    ASSET_Y_SLEEP_START_BCA = 1403,
    ASSET_Y_SLEEP_TO_LIE_BCA = 1404,
    ASSET_Y_SLEEP_WAIT_BCA = 1405,
    ASSET_Y_TX_DAMAGE_START_BTP = 1406,
    ASSET_Y_TX_DAMAGE_WAIT_BTP = 1407,
    ASSET_Y_TX_GAS_WAIT_BTP = 1408,
    ASSET_Y_TX_LIE_END_BTP = 1409,
    ASSET_Y_TX_LIE_WAIT_BTP = 1410,
    ASSET_Y_TX_RETURN_DOWN_BTP = 1411,
    ASSET_Y_TX_SLEEP_END_BTP = 1412,
    ASSET_Y_TX_SLEEP_START_BTP = 1413,
    ASSET_Y_TX_SLEEP_TO_LIE_BTP = 1414,
    /* Files inside an archive: 0x8000 | archive << 10 | index in it.
       Archive 0 is ARCHIVE/arc0.narc, archive 1 ARCHIVE/en1.narc. */
    ASSET_2JMP1_BCA = 0x801d,
    ASSET_2JMP2_BCA = 0x801e,
    ASSET_2JMPED_BCA = 0x801f,
    ASSET_L_RUN_BCA = 0x8020,
    ASSET_L_TX_BKDWN_BTP = 0x8021,
    ASSET_L_TX_BODYTRANS_BTP = 0x8022,
    ASSET_L_TX_FIREJMP_BTP = 0x8023,
    ASSET_L_TX_FJPEND_BTP = 0x8024,
    ASSET_L_TX_HEADTRANS_BTP = 0x8025,
    ASSET_L_TX_JFDWN_BTP = 0x8026,
    ASSET_L_TX_SDOWN_BTP = 0x8027,
    ASSET_L_TX_WAIT_BTP = 0x8028,
    ASSET_L_WAIT_BCA = 0x8029,
    ASSET_L_WALK_BCA = 0x802a,
    ASSET_W_CARRY_LOST_BCA = 0x802b,
    ASSET_W_CARRY_POSE_BCA = 0x802c,
    ASSET_W_CARRY_START_BCA = 0x802d,
    ASSET_W_CARRY_THROW_BCA = 32814,
    ASSET_W_CARRY_WAIT_BCA = 0x802f,
    ASSET_W_GSWING_END_BCA = 0x8030,
    ASSET_W_GSWING_POSE_BCA = 0x8031,
    ASSET_W_GSWING_START_BCA = 0x8032,
    ASSET_W_GSWING_THROW_BCA = 32819,
    ASSET_W_RUN_BCA = 0x8034,
    ASSET_W_TX_BKDWN_BTP = 0x8035,
    ASSET_W_TX_FIREJMP_BTP = 0x8036,
    ASSET_W_TX_FJPEND_BTP = 0x8037,
    ASSET_W_TX_JFDWN_BTP = 0x8038,
    ASSET_W_TX_SDOWN_BTP = 0x8039,
    ASSET_W_TX_WAIT_BTP = 0x803a,
    ASSET_W_WAIT_BCA = 0x803b,
    ASSET_W_WALK_BCA = 0x803c,
    ASSET_Y_EAT_BCA = 32829,
    ASSET_Y_EAT_FAIL_BCA = 32830,
    ASSET_Y_EAT_OUT_BCA = 32831,
    ASSET_Y_EAT_SUCCESS_BCA = 32832,
    ASSET_Y_ENTRY_WAIT_BCA = 32833,
    ASSET_Y_ENTRY_WAIT_END_BCA = 32834,
    ASSET_Y_HEAD_EAT_BCA = 32835,
    ASSET_Y_HEAD_EAT_FAIL_BCA = 32836,
    ASSET_Y_HEAD_EAT_OUT_BCA = 32837,
    ASSET_Y_HEAD_EAT_SUCCESS_BCA = 32838,
    ASSET_Y_LAY_EGG_BCA = 32839,
    ASSET_Y_RUN_BCA = 32840,
    ASSET_Y_TX_BKDWN_BTP = 32841,
    ASSET_Y_TX_FIREJMP_BTP = 32842,
    ASSET_Y_TX_FJPEND_BTP = 32843,
    ASSET_Y_TX_JFDWN_BTP = 32844,
    ASSET_Y_TX_SDOWN_BTP = 32845,
    ASSET_Y_TX_SLEEP_WAIT_BTP = 32846,
    ASSET_Y_TX_WAIT_BTP = 32847,
    ASSET_Y_WAIT_BCA = 32848,
    ASSET_Y_WALK_BCA = 32849,
    ASSET_ATTACK_1_BCA = 0x8052,
    ASSET_ATTACK_2_BCA = 0x8053,
    ASSET_ATTACK_3_BCA = 0x8054,
    ASSET_BACK_JUMP_BCA = 0x8055,
    ASSET_BACK_JUMP_END_BCA = 0x8056,
    ASSET_BKDWN_BCA = 0x8057,
    ASSET_BRAKE_BCA = 0x8058,
    ASSET_BREND_BCA = 0x8059,
    ASSET_BROAD_JUMP_BCA = 0x805a,
    ASSET_BROAD_JUMP_END_BCA = 0x805b,
    ASSET_CARRY_LOST_BCA = 0x805c,
    ASSET_CARRY_POSE_BCA = 0x805d,
    ASSET_CARRY_START_BCA = 0x805e,
    ASSET_CARRY_THROW_BCA = 32863,
    ASSET_CARRY_WAIT_BCA = 0x8060,
    ASSET_CARRY_WALK_BCA = 0x8061,
    ASSET_CRAWL_BCA = 0x8062,
    ASSET_CRAWL_END_BCA = 0x8063,
    ASSET_CRAWL_START_BCA = 0x8064,
    ASSET_E_SHOCK_BCA = 0x8065,
    ASSET_ENTRY_REPLY_BCA = 0x8066,
    ASSET_ENTRY_REPLY_END_BCA = 0x8067,
    ASSET_FIREJMP_BCA = 0x8068,
    ASSET_FJPEND_BCA = 0x8069,
    ASSET_FLY_POSE_BCA = 0x806a,
    ASSET_HANDSTAND_END_BCA = 0x806b,
    ASSET_HANDSTAND_JUMP_BCA = 0x806c,
    ASSET_HANDSTAND_START_BCA = 0x806d,
    ASSET_HANDSTAND_WAIT_BCA = 0x806e,
    ASSET_HANG_JUMP_UP_BCA = 0x806f,
    ASSET_HANG_START_BCA = 0x8070,
    ASSET_HANG_UP_BCA = 0x8071,
    ASSET_HANG_WAIT_BCA = 0x8072,
    ASSET_HIPAT_BCA = 0x8073,
    ASSET_HIPED_BCA = 0x8074,
    ASSET_HIPSR_BCA = 0x8075,
    ASSET_JFDWN_BCA = 0x8076,
    ASSET_JMPED_BCA = 0x8077,
    ASSET_JUMP_BCA = 0x8078,
    ASSET_JUMP_TO_FLY_BCA = 0x8079,
    ASSET_LAEND_BCA = 0x807a,
    ASSET_LAND_BCA = 0x807b,
    ASSET_LOSE_BCA = 0x807c,
    ASSET_LOST_BCA = 0x807d,
    ASSET_LUIGI_HEAD_CAP_BMD = 0x807e,
    ASSET_LUIGI_HEAD_NOCAP_BMD = 0x807f,
    ASSET_LUIGI_MODEL_BMD = 0x8080,
    ASSET_MARIO_HEAD_CAP_BMD = 0x8081,
    ASSET_MARIO_HEAD_NOCAP_BMD = 0x8082,
    ASSET_MARIO_MODEL_BMD = 0x8083,
    ASSET_MONKEY_L_TO_R_BCA = 0x8084,
    ASSET_MONKEY_R_TO_L_BCA = 0x8085,
    ASSET_MONKEY_START_BCA = 0x8086,
    ASSET_MONKEY_WAIT_L_BCA = 0x8087,
    ASSET_MONKEY_WAIT_R_BCA = 0x8088,
    ASSET_PUSH_BCA = 0x8089,
    ASSET_PUTON_CAP_BCA = 0x808a,
    ASSET_RIDE_BCA = 0x808b,
    ASSET_RIDE_START_BCA = 0x808c,
    ASSET_ROLL_BCA = 0x808d,
    ASSET_ROLL_JUMP_BCA = 0x808e,
    ASSET_ROLL_JUMP_END_BCA = 0x808f,
    ASSET_ROLL_KICK_BCA = 0x8090,
    ASSET_RUN_BCA = 0x8091,
    ASSET_SDOWN_BCA = 0x8092,
    ASSET_SFBDN_BCA = 0x8093,
    ASSET_SFFDN_BCA = 0x8094,
    ASSET_SHFDN_BCA = 0x8095,
    ASSET_SLDCT_BCA = 0x8096,
    ASSET_SLIDING_KICK_BCA = 0x8097,
    ASSET_SLIDING_KICK_END_BCA = 0x8098,
    ASSET_SLIP_BCA = 0x8099,
    ASSET_SLIPED_BCA = 0x809a,
    ASSET_SLPBK_BCA = 0x809b,
    ASSET_SLPLA_BCA = 0x809c,
    ASSET_SOFT_STEP_BCA = 32925,
    ASSET_SPIN_JUMP_BCA = 0x809e,
    ASSET_SPIN_JUMP_END_BCA = 0x809f,
    ASSET_SQUAT_END_BCA = 0x80a0,
    ASSET_SQUAT_START_BCA = 0x80a1,
    ASSET_SQUAT_WAIT_BCA = 0x80a2,
    ASSET_STAR_GET_BCA = 0x80a3,
    ASSET_STRUGGLE_BCA = 0x80a4,
    ASSET_TJMP1_BCA = 0x80a5,
    ASSET_TJMP2_BCA = 0x80a6,
    ASSET_TREE_CLIMB_BCA = 0x80a7,
    ASSET_TREE_POSE_BCA = 0x80a8,
    ASSET_TREE_START_BCA = 0x80a9,
    ASSET_TREE_WAIT_BCA = 0x80aa,
    ASSET_TRNED_BCA = 0x80ab,
    ASSET_TURN_BCA = 0x80ac,
    ASSET_TX_BKDWN_BTP = 0x80ad,
    ASSET_TX_FIREJMP_BTP = 0x80ae,
    ASSET_TX_FJPEND_BTP = 0x80af,
    ASSET_TX_JFDWN_BTP = 0x80b0,
    ASSET_TX_SDOWN_BTP = 0x80b1,
    ASSET_TX_WAIT_BTP = 0x80b2,
    ASSET_WAIT_BCA = 0x80b3,
    ASSET_WALK_BCA = 0x80b4,
    ASSET_WALL_WAIT_BCA = 0x80b5,
    ASSET_WALL_WALK_L_BCA = 0x80b6,
    ASSET_WALL_WALK_R_BCA = 0x80b7,
    ASSET_WARIO_HEAD_CAP_BMD = 0x80b8,
    ASSET_WARIO_HEAD_NOCAP_BMD = 0x80b9,
    ASSET_WARIO_MODEL_BMD = 0x80ba,
    ASSET_WIN_BCA = 0x80bb,
    ASSET_WING_FLUTTER_BCA = 0x80bc,
    ASSET_WING_MODEL_BMD = 0x80bd,
    ASSET_WJMP_BCA = 0x80be,
    ASSET_WSLD_BCA = 0x80bf,
    ASSET_YOSHI_CUBE_EGG_BMD = 0x80c0,
    ASSET_YOSHI_EGG_BMD = 0x80c1,
    ASSET_YOSHI_HEAD_BMD = 0x80c2,
    ASSET_YOSHI_HEAD_FILL_BMD = 0x80c3,
    ASSET_YOSHI_MODEL_BMD = 0x80c4,
    ASSET_Y_VS_HAND_UP_BCA = 33817,
    ASSET_Y_VS_HANDUP_WAIT_BCA = 33818,
    ASSET_Y_VS_LOSE_A_BCA = 33819,
    ASSET_Y_VS_LOSE_B_BCA = 33820,
    ASSET_Y_VS_LOSE_C_BCA = 33821,
    ASSET_Y_VS_WAIT_1P_BCA = 33822,
    ASSET_Y_VS_WAIT_1P_END_BCA = 33823,
    ASSET_Y_VS_WAIT_2P_BCA = 33824,
    ASSET_Y_VS_WAIT_2P_END_BCA = 33825,
    ASSET_Y_VS_WAIT_3P_BCA = 33826,
    ASSET_Y_VS_WAIT_3P_END_BCA = 33827,
    ASSET_Y_VS_WAIT_4P_BCA = 33828,
    ASSET_Y_VS_WAIT_4P_END_BCA = 33829,
    ASSET_Y_VS_WIN_WAIT_BCA = 33830
};

extern "C" void random_state_seed(int *p, int v);

/* daPly_c's random state, seeded to 1234 rather than CourseRandom's default 1. */
inline CourseRandom::CourseRandom(int seed) {
    random_state_seed(&value, seed);
}

/* The objects this file constructs at startup, in construction order:
 * mwcc emits __sinit_d_a_ply_methods.cpp from these definitions, with one
 * __register_global_object node per handle and the random state. Their .bss
 * homes are the ROM addresses their names carry. */
CourseRandom s_player_rng(1234);
ModelFileRef g_b_mario_all_model_file(ASSET_B_MARIO_ALL_BMD);
ModelFileRef g_b_mario_body_model_file(ASSET_B_MARIO_BODY_BMD);
ModelFileRef g_b_mario_head_cap_model_file(ASSET_B_MARIO_HEAD_CAP_BMD);
ModelFileRef g_luigi_head_cap_model_file(ASSET_LUIGI_HEAD_CAP_BMD);
ModelFileRef g_luigi_head_nocap_model_file(ASSET_LUIGI_HEAD_NOCAP_BMD);
ModelFileRef g_luigi_model_file(ASSET_LUIGI_MODEL_BMD);
ModelFileRef g_mario_head_cap_model_file(ASSET_MARIO_HEAD_CAP_BMD);
ModelFileRef g_mario_head_nocap_model_file(ASSET_MARIO_HEAD_NOCAP_BMD);
ModelFileRef g_mario_model_file(ASSET_MARIO_MODEL_BMD);
ModelFileRef g_wario_head_cap_model_file(ASSET_WARIO_HEAD_CAP_BMD);
ModelFileRef g_wario_head_nocap_model_file(ASSET_WARIO_HEAD_NOCAP_BMD);
ModelFileRef g_wario_metal_model_file(ASSET_WARIO_METAL_MODEL_BMD);
ModelFileRef g_wario_model_file(ASSET_WARIO_MODEL_BMD);
ModelFileRef g_wing_model_file(ASSET_WING_MODEL_BMD);
ModelFileRef g_yoshi_cube_egg_model_file(ASSET_YOSHI_CUBE_EGG_BMD);
ModelFileRef g_yoshi_egg_model_file(ASSET_YOSHI_EGG_BMD);
ModelFileRef g_yoshi_head_model_file(ASSET_YOSHI_HEAD_BMD);
ModelFileRef g_yoshi_head_fill_model_file(ASSET_YOSHI_HEAD_FILL_BMD);
ModelFileRef g_yoshi_model_file(ASSET_YOSHI_MODEL_BMD);
AnimationFileRef g2_jmp1_animation_file(ASSET_2JMP1_BCA);
AnimationFileRef g2_jmp2_animation_file(ASSET_2JMP2_BCA);
AnimationFileRef g2_jmped_animation_file(ASSET_2JMPED_BCA);
AnimationFileRef g_l_ed_amazed_animation_file(ASSET_L_ED_AMAZED_BCA);
AnimationFileRef g_l_ed_cap_off_animation_file(ASSET_L_ED_CAP_OFF_BCA);
AnimationFileRef g_l_ed_cap_off_wait_animation_file(ASSET_L_ED_CAP_OFF_WAIT_BCA);
AnimationFileRef g_l_ed_look_m_wait_animation_file(ASSET_L_ED_LOOK_M_WAIT_BCA);
AnimationFileRef g_l_ed_look_mario_animation_file(ASSET_L_ED_LOOK_MARIO_BCA);
AnimationFileRef g_l_ed_lookup_wait_animation_file(ASSET_L_ED_LOOKUP_WAIT_BCA);
AnimationFileRef g_l_ed_wait_animation_file(ASSET_L_ED_WAIT_BCA);
AnimationFileRef g_l_entry_wait_animation_file(ASSET_L_ENTRY_WAIT_BCA);
AnimationFileRef g_l_entry_wait_end_animation_file(ASSET_L_ENTRY_WAIT_END_BCA);
AnimationFileRef g_l_first_change_animation_file(ASSET_L_FIRST_CHANGE_BCA);
AnimationFileRef g_l_lie_end_animation_file(ASSET_L_LIE_END_BCA);
AnimationFileRef g_l_lie_wait_animation_file(ASSET_L_LIE_WAIT_BCA);
AnimationFileRef g_l_op_look_wario_animation_file(ASSET_L_OP_LOOK_WARIO_BCA);
AnimationFileRef g_l_op_nod_animation_file(ASSET_L_OP_NOD_BCA);
AnimationFileRef g_l_op_turn_animation_file(ASSET_L_OP_TURN_BCA);
AnimationFileRef g_l_run_animation_file(ASSET_L_RUN_BCA);
AnimationFileRef g_l_sleep_end_animation_file(ASSET_L_SLEEP_END_BCA);
AnimationFileRef g_l_sleep_start_animation_file(ASSET_L_SLEEP_START_BCA);
AnimationFileRef g_l_sleep_to_lie_animation_file(ASSET_L_SLEEP_TO_LIE_BCA);
AnimationFileRef g_l_sleep_wait_animation_file(ASSET_L_SLEEP_WAIT_BCA);
AnimationFileRef g_l_wait_animation_file(ASSET_L_WAIT_BCA);
AnimationFileRef g_l_walk_animation_file(ASSET_L_WALK_BCA);
AnimationFileRef g_m_entry_wait_animation_file(ASSET_M_ENTRY_WAIT_BCA);
AnimationFileRef g_m_entry_wait_end_animation_file(ASSET_M_ENTRY_WAIT_END_BCA);
AnimationFileRef g_w_carry_lost_animation_file(ASSET_W_CARRY_LOST_BCA);
AnimationFileRef g_w_carry_pose_animation_file(ASSET_W_CARRY_POSE_BCA);
AnimationFileRef g_w_carry_start_animation_file(ASSET_W_CARRY_START_BCA);
AnimationFileRef g_w_carry_throw_animation_file(ASSET_W_CARRY_THROW_BCA);
AnimationFileRef g_w_carry_wait_animation_file(ASSET_W_CARRY_WAIT_BCA);
AnimationFileRef g_w_ed_amazed_wair_animation_file(ASSET_W_ED_AMAZED_WAIR_BCA);
AnimationFileRef g_w_ed_cap_off_animation_file(ASSET_W_ED_CAP_OFF_BCA);
AnimationFileRef g_w_ed_cap_off_wait_animation_file(ASSET_W_ED_CAP_OFF_WAIT_BCA);
AnimationFileRef g_w_ed_lookup_wait_animation_file(ASSET_W_ED_LOOKUP_WAIT_BCA);
AnimationFileRef g_w_ed_wait_animation_file(ASSET_W_ED_WAIT_BCA);
AnimationFileRef g_w_ed_wave_animation_file(ASSET_W_ED_WAVE_BCA);
AnimationFileRef g_w_entry_wait_animation_file(ASSET_W_ENTRY_WAIT_BCA);
AnimationFileRef g_w_entry_wait_end_animation_file(ASSET_W_ENTRY_WAIT_END_BCA);
AnimationFileRef g_w_first_change_animation_file(ASSET_W_FIRST_CHANGE_BCA);
AnimationFileRef g_w_gswing_end_animation_file(ASSET_W_GSWING_END_BCA);
AnimationFileRef g_w_gswing_pose_animation_file(ASSET_W_GSWING_POSE_BCA);
AnimationFileRef g_w_gswing_start_animation_file(ASSET_W_GSWING_START_BCA);
AnimationFileRef g_w_gswing_throw_animation_file(ASSET_W_GSWING_THROW_BCA);
AnimationFileRef g_w_key_get_animation_file(ASSET_W_KEY_GET_BCA);
AnimationFileRef g_w_lie_end_animation_file(ASSET_W_LIE_END_BCA);
AnimationFileRef g_w_lie_wait_animation_file(ASSET_W_LIE_WAIT_BCA);
AnimationFileRef g_w_op_look_luigi_animation_file(ASSET_W_OP_LOOK_LUIGI_BCA);
AnimationFileRef g_w_op_nod_animation_file(ASSET_W_OP_NOD_BCA);
AnimationFileRef g_w_op_point_animation_file(ASSET_W_OP_POINT_BCA);
AnimationFileRef g_w_op_turn_animation_file(ASSET_W_OP_TURN_BCA);
AnimationFileRef g_w_run_animation_file(ASSET_W_RUN_BCA);
AnimationFileRef g_w_sleep_end_animation_file(ASSET_W_SLEEP_END_BCA);
AnimationFileRef g_w_sleep_start_animation_file(ASSET_W_SLEEP_START_BCA);
AnimationFileRef g_w_sleep_to_lie_animation_file(ASSET_W_SLEEP_TO_LIE_BCA);
AnimationFileRef g_w_sleep_wait_animation_file(ASSET_W_SLEEP_WAIT_BCA);
AnimationFileRef g_w_wait_animation_file(ASSET_W_WAIT_BCA);
AnimationFileRef g_w_walk_animation_file(ASSET_W_WALK_BCA);
AnimationFileRef g_y_eat_animation_file(ASSET_Y_EAT_BCA);
AnimationFileRef g_y_eat_fail_animation_file(ASSET_Y_EAT_FAIL_BCA);
AnimationFileRef g_y_eat_out_animation_file(ASSET_Y_EAT_OUT_BCA);
AnimationFileRef g_y_eat_success_animation_file(ASSET_Y_EAT_SUCCESS_BCA);
AnimationFileRef g_y_ed_look_cam_animation_file(ASSET_Y_ED_LOOK_CAM_BCA);
AnimationFileRef g_y_ed_lookup_wait_animation_file(ASSET_Y_ED_LOOKUP_WAIT_BCA);
AnimationFileRef g_y_ed_shy_to_wait_animation_file(ASSET_Y_ED_SHY_TO_WAIT_BCA);
AnimationFileRef g_y_ed_shy_wait_animation_file(ASSET_Y_ED_SHY_WAIT_BCA);
AnimationFileRef g_y_ed_turn_animation_file(ASSET_Y_ED_TURN_BCA);
AnimationFileRef g_y_ed_wait_animation_file(ASSET_Y_ED_WAIT_BCA);
AnimationFileRef g_y_egg_run_animation_file(ASSET_Y_EGG_RUN_BCA);
AnimationFileRef g_y_egg_wait_animation_file(ASSET_Y_EGG_WAIT_BCA);
AnimationFileRef g_y_entry_wait_animation_file(ASSET_Y_ENTRY_WAIT_BCA);
AnimationFileRef g_y_entry_wait_end_animation_file(ASSET_Y_ENTRY_WAIT_END_BCA);
AnimationFileRef g_y_head_eat_animation_file(ASSET_Y_HEAD_EAT_BCA);
AnimationFileRef g_y_head_eat_fail_animation_file(ASSET_Y_HEAD_EAT_FAIL_BCA);
AnimationFileRef g_y_head_eat_out_animation_file(ASSET_Y_HEAD_EAT_OUT_BCA);
AnimationFileRef g_y_head_eat_success_animation_file(ASSET_Y_HEAD_EAT_SUCCESS_BCA);
AnimationFileRef g_y_lay_egg_animation_file(ASSET_Y_LAY_EGG_BCA);
AnimationFileRef g_y_lie_end_animation_file(ASSET_Y_LIE_END_BCA);
AnimationFileRef g_y_lie_wait_animation_file(ASSET_Y_LIE_WAIT_BCA);
AnimationFileRef g_y_op_lie_to_sit_animation_file(ASSET_Y_OP_LIE_TO_SIT_BCA);
AnimationFileRef g_y_op_sit_to_stand_animation_file(ASSET_Y_OP_SIT_TO_STAND_BCA);
AnimationFileRef g_y_op_sit_wait_animation_file(ASSET_Y_OP_SIT_WAIT_BCA);
AnimationFileRef g_y_op_stand_wait_animation_file(ASSET_Y_OP_STAND_WAIT_BCA);
AnimationFileRef g_y_run_animation_file(ASSET_Y_RUN_BCA);
AnimationFileRef g_y_sleep_end_animation_file(ASSET_Y_SLEEP_END_BCA);
AnimationFileRef g_y_sleep_start_animation_file(ASSET_Y_SLEEP_START_BCA);
AnimationFileRef g_y_sleep_to_lie_animation_file(ASSET_Y_SLEEP_TO_LIE_BCA);
AnimationFileRef g_y_sleep_wait_animation_file(ASSET_Y_SLEEP_WAIT_BCA);
AnimationFileRef g_y_vs_hand_up_animation_file(ASSET_Y_VS_HAND_UP_BCA);
AnimationFileRef g_y_vs_handup_wait_animation_file(ASSET_Y_VS_HANDUP_WAIT_BCA);
AnimationFileRef g_y_vs_lose_a_animation_file(ASSET_Y_VS_LOSE_A_BCA);
AnimationFileRef g_y_vs_lose_b_animation_file(ASSET_Y_VS_LOSE_B_BCA);
AnimationFileRef g_y_vs_lose_c_animation_file(ASSET_Y_VS_LOSE_C_BCA);
AnimationFileRef g_y_vs_wait1_p_animation_file(ASSET_Y_VS_WAIT_1P_BCA);
AnimationFileRef g_y_vs_wait1_p_end_animation_file(ASSET_Y_VS_WAIT_1P_END_BCA);
AnimationFileRef g_y_vs_wait2_p_animation_file(ASSET_Y_VS_WAIT_2P_BCA);
AnimationFileRef g_y_vs_wait2_p_end_animation_file(ASSET_Y_VS_WAIT_2P_END_BCA);
AnimationFileRef g_y_vs_wait3_p_animation_file(ASSET_Y_VS_WAIT_3P_BCA);
AnimationFileRef g_y_vs_wait3_p_end_animation_file(ASSET_Y_VS_WAIT_3P_END_BCA);
AnimationFileRef g_y_vs_wait4_p_animation_file(ASSET_Y_VS_WAIT_4P_BCA);
AnimationFileRef g_y_vs_wait4_p_end_animation_file(ASSET_Y_VS_WAIT_4P_END_BCA);
AnimationFileRef g_y_vs_win_wait_animation_file(ASSET_Y_VS_WIN_WAIT_BCA);
AnimationFileRef g_y_wait_animation_file(ASSET_Y_WAIT_BCA);
AnimationFileRef g_y_walk_animation_file(ASSET_Y_WALK_BCA);
AnimationFileRef g_attack1_animation_file(ASSET_ATTACK_1_BCA);
AnimationFileRef g_attack2_animation_file(ASSET_ATTACK_2_BCA);
AnimationFileRef g_attack3_animation_file(ASSET_ATTACK_3_BCA);
AnimationFileRef g_b_mario_start_animation_file(ASSET_B_MARIO_START_BCA);
AnimationFileRef g_back_jump_animation_file(ASSET_BACK_JUMP_BCA);
AnimationFileRef g_back_jump_end_animation_file(ASSET_BACK_JUMP_END_BCA);
AnimationFileRef g_bkdwn_animation_file(ASSET_BKDWN_BCA);
AnimationFileRef g_brake_animation_file(ASSET_BRAKE_BCA);
AnimationFileRef g_brend_animation_file(ASSET_BREND_BCA);
AnimationFileRef g_broad_jump_animation_file(ASSET_BROAD_JUMP_BCA);
AnimationFileRef g_broad_jump_end_animation_file(ASSET_BROAD_JUMP_END_BCA);
AnimationFileRef g_carry_lost_animation_file(ASSET_CARRY_LOST_BCA);
AnimationFileRef g_carry_pose_animation_file(ASSET_CARRY_POSE_BCA);
AnimationFileRef g_carry_start_animation_file(ASSET_CARRY_START_BCA);
AnimationFileRef g_carry_throw_animation_file(ASSET_CARRY_THROW_BCA);
AnimationFileRef g_carry_wait_animation_file(ASSET_CARRY_WAIT_BCA);
AnimationFileRef g_carry_walk_animation_file(ASSET_CARRY_WALK_BCA);
AnimationFileRef g_cold_wait_animation_file(ASSET_COLD_WAIT_BCA);
AnimationFileRef g_cold_wait_end_animation_file(ASSET_COLD_WAIT_END_BCA);
AnimationFileRef g_cold_wait_start_animation_file(ASSET_COLD_WAIT_START_BCA);
AnimationFileRef g_crawl_animation_file(ASSET_CRAWL_BCA);
AnimationFileRef g_crawl_end_animation_file(ASSET_CRAWL_END_BCA);
AnimationFileRef g_crawl_start_animation_file(ASSET_CRAWL_START_BCA);
AnimationFileRef g_damage_start_animation_file(ASSET_DAMAGE_START_BCA);
AnimationFileRef g_damage_wait_animation_file(ASSET_DAMAGE_WAIT_BCA);
AnimationFileRef g_door_pull_animation_file(ASSET_DOOR_PULL_BCA);
AnimationFileRef g_door_push_animation_file(ASSET_DOOR_PUSH_BCA);
AnimationFileRef g_drown_die_animation_file(ASSET_DROWN_DIE_BCA);
AnimationFileRef g_e_down_animation_file(ASSET_E_DOWN_BCA);
AnimationFileRef g_e_shock_animation_file(ASSET_E_SHOCK_BCA);
AnimationFileRef g_ed_cap_off_animation_file(ASSET_ED_CAP_OFF_BCA);
AnimationFileRef g_ed_cap_off_wait_animation_file(ASSET_ED_CAP_OFF_WAIT_BCA);
AnimationFileRef g_ed_fly_animation_file(ASSET_ED_FLY_BCA);
AnimationFileRef g_ed_fly_start_animation_file(ASSET_ED_FLY_START_BCA);
AnimationFileRef g_ed_kiss_to_pose_animation_file(ASSET_ED_KISS_TO_POSE_BCA);
AnimationFileRef g_ed_kiss_wait_animation_file(ASSET_ED_KISS_WAIT_BCA);
AnimationFileRef g_ed_look_left_animation_file(ASSET_ED_LOOK_LEFT_BCA);
AnimationFileRef g_ed_look_left_end_animation_file(ASSET_ED_LOOK_LEFT_END_BCA);
AnimationFileRef g_ed_look_left_wait_animation_file(ASSET_ED_LOOK_LEFT_WAIT_BCA);
AnimationFileRef g_ed_nod_animation_file(ASSET_ED_NOD_BCA);
AnimationFileRef g_ed_putup_wait_animation_file(ASSET_ED_PUTUP_WAIT_BCA);
AnimationFileRef g_ed_wait_animation_file(ASSET_ED_WAIT_BCA);
AnimationFileRef g_ed_wave_animation_file(ASSET_ED_WAVE_BCA);
AnimationFileRef g_entry_reply_animation_file(ASSET_ENTRY_REPLY_BCA);
AnimationFileRef g_entry_reply_end_animation_file(ASSET_ENTRY_REPLY_END_BCA);
AnimationFileRef g_fall_die_animation_file(ASSET_FALL_DIE_BCA);
AnimationFileRef g_fall_sand_animation_file(ASSET_FALL_SAND_BCA);
AnimationFileRef g_firejmp_animation_file(ASSET_FIREJMP_BCA);
AnimationFileRef g_first_change_animation_file(ASSET_FIRST_CHANGE_BCA);
AnimationFileRef g_fjpend_animation_file(ASSET_FJPEND_BCA);
AnimationFileRef g_fly_pose_animation_file(ASSET_FLY_POSE_BCA);
AnimationFileRef g_gas_die_animation_file(ASSET_GAS_DIE_BCA);
AnimationFileRef g_gas_wait_animation_file(ASSET_GAS_WAIT_BCA);
AnimationFileRef g_h_carry_start_animation_file(ASSET_H_CARRY_START_BCA);
AnimationFileRef g_h_carry_throw_animation_file(ASSET_H_CARRY_THROW_BCA);
AnimationFileRef g_h_carry_wait_animation_file(ASSET_H_CARRY_WAIT_BCA);
AnimationFileRef g_h_carry_walk_animation_file(ASSET_H_CARRY_WALK_BCA);
AnimationFileRef g_handstand_end_animation_file(ASSET_HANDSTAND_END_BCA);
AnimationFileRef g_handstand_jump_animation_file(ASSET_HANDSTAND_JUMP_BCA);
AnimationFileRef g_handstand_start_animation_file(ASSET_HANDSTAND_START_BCA);
AnimationFileRef g_handstand_wait_animation_file(ASSET_HANDSTAND_WAIT_BCA);
AnimationFileRef g_hang_jump_up_animation_file(ASSET_HANG_JUMP_UP_BCA);
AnimationFileRef g_hang_start_animation_file(ASSET_HANG_START_BCA);
AnimationFileRef g_hang_up_animation_file(ASSET_HANG_UP_BCA);
AnimationFileRef g_hang_wait_animation_file(ASSET_HANG_WAIT_BCA);
AnimationFileRef g_hipat_animation_file(ASSET_HIPAT_BCA);
AnimationFileRef g_hiped_animation_file(ASSET_HIPED_BCA);
AnimationFileRef g_hipsr_animation_file(ASSET_HIPSR_BCA);
AnimationFileRef g_jfdwn_animation_file(ASSET_JFDWN_BCA);
AnimationFileRef g_jmped_animation_file(ASSET_JMPED_BCA);
AnimationFileRef g_jump_animation_file(ASSET_JUMP_BCA);
AnimationFileRef g_jump_to_fly_animation_file(ASSET_JUMP_TO_FLY_BCA);
AnimationFileRef g_key_get_animation_file(ASSET_KEY_GET_BCA);
AnimationFileRef g_key_open_animation_file(ASSET_KEY_OPEN_BCA);
AnimationFileRef g_laend_animation_file(ASSET_LAEND_BCA);
AnimationFileRef g_land_animation_file(ASSET_LAND_BCA);
AnimationFileRef g_lie_end_animation_file(ASSET_LIE_END_BCA);
AnimationFileRef g_lie_wait_animation_file(ASSET_LIE_WAIT_BCA);
AnimationFileRef g_lose_animation_file(ASSET_LOSE_BCA);
AnimationFileRef g_lost_animation_file(ASSET_LOST_BCA);
AnimationFileRef g_monkey_l_to_r_animation_file(ASSET_MONKEY_L_TO_R_BCA);
AnimationFileRef g_monkey_r_to_l_animation_file(ASSET_MONKEY_R_TO_L_BCA);
AnimationFileRef g_monkey_start_animation_file(ASSET_MONKEY_START_BCA);
AnimationFileRef g_monkey_wait_l_animation_file(ASSET_MONKEY_WAIT_L_BCA);
AnimationFileRef g_monkey_wait_r_animation_file(ASSET_MONKEY_WAIT_R_BCA);
AnimationFileRef g_n_carry_lost_animation_file(ASSET_N_CARRY_LOST_BCA);
AnimationFileRef g_n_carry_pose_animation_file(ASSET_N_CARRY_POSE_BCA);
AnimationFileRef g_n_carry_put_animation_file(ASSET_N_CARRY_PUT_BCA);
AnimationFileRef g_n_carry_start_animation_file(ASSET_N_CARRY_START_BCA);
AnimationFileRef g_n_carry_wait_animation_file(ASSET_N_CARRY_WAIT_BCA);
AnimationFileRef g_n_carry_walk_animation_file(ASSET_N_CARRY_WALK_BCA);
AnimationFileRef g_op_go_animation_file(ASSET_OP_GO_BCA);
AnimationFileRef g_op_wait_animation_file(ASSET_OP_WAIT_BCA);
AnimationFileRef g_p_koopa_h_wait_animation_file(ASSET_P_KOOPA_H_WAIT_BCA);
AnimationFileRef g_p_koopa_hold_animation_file(ASSET_P_KOOPA_HOLD_BCA);
AnimationFileRef g_p_koopa_throw_animation_file(ASSET_P_KOOPA_THROW_BCA);
AnimationFileRef g_paddle1_animation_file(ASSET_PADDLE_1_BCA);
AnimationFileRef g_paddle2_animation_file(ASSET_PADDLE_2_BCA);
AnimationFileRef g_paddle_carry_animation_file(ASSET_PADDLE_CARRY_BCA);
AnimationFileRef g_paddle_end_animation_file(ASSET_PADDLE_END_BCA);
AnimationFileRef g_push_animation_file(ASSET_PUSH_BCA);
AnimationFileRef g_puton_cap_animation_file(ASSET_PUTON_CAP_BCA);
AnimationFileRef g_puton_t_cap_animation_file(ASSET_PUTON_T_CAP_BCA);
AnimationFileRef g_return_down_animation_file(ASSET_RETURN_DOWN_BCA);
AnimationFileRef g_return_nocap_animation_file(ASSET_RETURN_NOCAP_BCA);
AnimationFileRef g_return_star_animation_file(ASSET_RETURN_STAR_BCA);
AnimationFileRef g_ride_animation_file(ASSET_RIDE_BCA);
AnimationFileRef g_ride_start_animation_file(ASSET_RIDE_START_BCA);
AnimationFileRef g_roll_animation_file(ASSET_ROLL_BCA);
AnimationFileRef g_roll_jump_animation_file(ASSET_ROLL_JUMP_BCA);
AnimationFileRef g_roll_jump_end_animation_file(ASSET_ROLL_JUMP_END_BCA);
AnimationFileRef g_roll_kick_animation_file(ASSET_ROLL_KICK_BCA);
AnimationFileRef g_run_animation_file(ASSET_RUN_BCA);
AnimationFileRef g_s_die_animation_file(ASSET_S_DIE_BCA);
AnimationFileRef g_scale_up_animation_file(ASSET_SCALE_UP_BCA);
AnimationFileRef g_sdown_animation_file(ASSET_SDOWN_BCA);
AnimationFileRef g_sdrop_head_animation_file(ASSET_SDROP_HEAD_BCA);
AnimationFileRef g_sdrop_head_end_animation_file(ASSET_SDROP_HEAD_END_BCA);
AnimationFileRef g_sdrop_head_wait_animation_file(ASSET_SDROP_HEAD_WAIT_BCA);
AnimationFileRef g_sdrop_hip_animation_file(ASSET_SDROP_HIP_BCA);
AnimationFileRef g_sdrop_hip_end_animation_file(ASSET_SDROP_HIP_END_BCA);
AnimationFileRef g_sdrop_hip_wait_animation_file(ASSET_SDROP_HIP_WAIT_BCA);
AnimationFileRef g_sdrop_leg_animation_file(ASSET_SDROP_LEG_BCA);
AnimationFileRef g_sdrop_leg_end_animation_file(ASSET_SDROP_LEG_END_BCA);
AnimationFileRef g_sdrop_leg_wait_animation_file(ASSET_SDROP_LEG_WAIT_BCA);
AnimationFileRef g_sdrop_wait_animation_file(ASSET_SDROP_WAIT_BCA);
AnimationFileRef g_sdrop_walk_animation_file(ASSET_SDROP_WALK_BCA);
AnimationFileRef g_sfbdn_animation_file(ASSET_SFBDN_BCA);
AnimationFileRef g_sffdn_animation_file(ASSET_SFFDN_BCA);
AnimationFileRef g_shf_die_animation_file(ASSET_SHF_DIE_BCA);
AnimationFileRef g_shfdn_animation_file(ASSET_SHFDN_BCA);
AnimationFileRef g_shoot_animation_file(ASSET_SHOOT_BCA);
AnimationFileRef g_shoot_to_fly_animation_file(ASSET_SHOOT_TO_FLY_BCA);
AnimationFileRef g_sldct_animation_file(ASSET_SLDCT_BCA);
AnimationFileRef g_sleep_end_animation_file(ASSET_SLEEP_END_BCA);
AnimationFileRef g_sleep_start_animation_file(ASSET_SLEEP_START_BCA);
AnimationFileRef g_sleep_to_lie_animation_file(ASSET_SLEEP_TO_LIE_BCA);
AnimationFileRef g_sleep_wait_animation_file(ASSET_SLEEP_WAIT_BCA);
AnimationFileRef g_sliding_kick_animation_file(ASSET_SLIDING_KICK_BCA);
AnimationFileRef g_sliding_kick_end_animation_file(ASSET_SLIDING_KICK_END_BCA);
AnimationFileRef g_slip_animation_file(ASSET_SLIP_BCA);
AnimationFileRef g_sliped_animation_file(ASSET_SLIPED_BCA);
AnimationFileRef g_slpbk_animation_file(ASSET_SLPBK_BCA);
AnimationFileRef g_slpla_animation_file(ASSET_SLPLA_BCA);
AnimationFileRef g_soft_step_animation_file(ASSET_SOFT_STEP_BCA);
AnimationFileRef g_spin_jump_animation_file(ASSET_SPIN_JUMP_BCA);
AnimationFileRef g_spin_jump_end_animation_file(ASSET_SPIN_JUMP_END_BCA);
AnimationFileRef g_squat_end_animation_file(ASSET_SQUAT_END_BCA);
AnimationFileRef g_squat_start_animation_file(ASSET_SQUAT_START_BCA);
AnimationFileRef g_squat_wait_animation_file(ASSET_SQUAT_WAIT_BCA);
AnimationFileRef g_star_get_animation_file(ASSET_STAR_GET_BCA);
AnimationFileRef g_star_open_animation_file(ASSET_STAR_OPEN_BCA);
AnimationFileRef g_struggle_animation_file(ASSET_STRUGGLE_BCA);
AnimationFileRef g_su_hipat_animation_file(ASSET_SU_HIPAT_BCA);
AnimationFileRef g_su_hiped_animation_file(ASSET_SU_HIPED_BCA);
AnimationFileRef g_su_hipsr_animation_file(ASSET_SU_HIPSR_BCA);
AnimationFileRef g_su_jump_animation_file(ASSET_SU_JUMP_BCA);
AnimationFileRef g_su_jump_end_animation_file(ASSET_SU_JUMP_END_BCA);
AnimationFileRef g_su_run_animation_file(ASSET_SU_RUN_BCA);
AnimationFileRef g_su_wait_animation_file(ASSET_SU_WAIT_BCA);
AnimationFileRef g_su_walk_animation_file(ASSET_SU_WALK_BCA);
AnimationFileRef g_su_walk_end_animation_file(ASSET_SU_WALK_END_BCA);
AnimationFileRef g_su_walk_start_animation_file(ASSET_SU_WALK_START_BCA);
AnimationFileRef g_swim_animation_file(ASSET_SWIM_BCA);
AnimationFileRef g_swim_attack_animation_file(ASSET_SWIM_ATTACK_BCA);
AnimationFileRef g_swim_carry_animation_file(ASSET_SWIM_CARRY_BCA);
AnimationFileRef g_swim_damage_animation_file(ASSET_SWIM_DAMAGE_BCA);
AnimationFileRef g_swim_die_animation_file(ASSET_SWIM_DIE_BCA);
AnimationFileRef g_swim_in_animation_file(ASSET_SWIM_IN_BCA);
AnimationFileRef g_swim_star_get_animation_file(ASSET_SWIM_STAR_GET_BCA);
AnimationFileRef g_swim_throw_animation_file(ASSET_SWIM_THROW_BCA);
AnimationFileRef g_swim_wait_animation_file(ASSET_SWIM_WAIT_BCA);
AnimationFileRef g_tjmp1_animation_file(ASSET_TJMP1_BCA);
AnimationFileRef g_tjmp2_animation_file(ASSET_TJMP2_BCA);
AnimationFileRef g_tree_climb_animation_file(ASSET_TREE_CLIMB_BCA);
AnimationFileRef g_tree_pose_animation_file(ASSET_TREE_POSE_BCA);
AnimationFileRef g_tree_start_animation_file(ASSET_TREE_START_BCA);
AnimationFileRef g_tree_wait_animation_file(ASSET_TREE_WAIT_BCA);
AnimationFileRef g_trned_animation_file(ASSET_TRNED_BCA);
AnimationFileRef g_turn_animation_file(ASSET_TURN_BCA);
AnimationFileRef g_wait_animation_file(ASSET_WAIT_BCA);
AnimationFileRef g_walk_animation_file(ASSET_WALK_BCA);
AnimationFileRef g_wall_wait_animation_file(ASSET_WALL_WAIT_BCA);
AnimationFileRef g_wall_walk_l_animation_file(ASSET_WALL_WALK_L_BCA);
AnimationFileRef g_wall_walk_r_animation_file(ASSET_WALL_WALK_R_BCA);
AnimationFileRef g_win_animation_file(ASSET_WIN_BCA);
AnimationFileRef g_wing_flutter_animation_file(ASSET_WING_FLUTTER_BCA);
AnimationFileRef g_wjmp_animation_file(ASSET_WJMP_BCA);
AnimationFileRef g_wsld_animation_file(ASSET_WSLD_BCA);
TexPatternFileRef g_l_tx_bkdwn_tex_seq_file(ASSET_L_TX_BKDWN_BTP);
TexPatternFileRef g_l_tx_bodytrans_tex_seq_file(ASSET_L_TX_BODYTRANS_BTP);
TexPatternFileRef g_l_tx_damage_start_tex_seq_file(ASSET_L_TX_DAMAGE_START_BTP);
TexPatternFileRef g_l_tx_damage_wait_tex_seq_file(ASSET_L_TX_DAMAGE_WAIT_BTP);
TexPatternFileRef g_l_tx_ed_amazed_tex_seq_file(ASSET_L_TX_ED_AMAZED_BTP);
TexPatternFileRef g_l_tx_firejmp_tex_seq_file(ASSET_L_TX_FIREJMP_BTP);
TexPatternFileRef g_l_tx_fjpend_tex_seq_file(ASSET_L_TX_FJPEND_BTP);
TexPatternFileRef g_l_tx_gas_wait_tex_seq_file(ASSET_L_TX_GAS_WAIT_BTP);
TexPatternFileRef g_l_tx_headtrans_tex_seq_file(ASSET_L_TX_HEADTRANS_BTP);
TexPatternFileRef g_l_tx_jfdwn_tex_seq_file(ASSET_L_TX_JFDWN_BTP);
TexPatternFileRef g_l_tx_lie_end_tex_seq_file(ASSET_L_TX_LIE_END_BTP);
TexPatternFileRef g_l_tx_lie_wait_tex_seq_file(ASSET_L_TX_LIE_WAIT_BTP);
TexPatternFileRef g_l_tx_return_down_tex_seq_file(ASSET_L_TX_RETURN_DOWN_BTP);
TexPatternFileRef g_l_tx_sdown_tex_seq_file(ASSET_L_TX_SDOWN_BTP);
TexPatternFileRef g_l_tx_sleep_end_tex_seq_file(ASSET_L_TX_SLEEP_END_BTP);
TexPatternFileRef g_l_tx_sleep_start_tex_seq_file(ASSET_L_TX_SLEEP_START_BTP);
TexPatternFileRef g_l_tx_sleep_to_lie_tex_seq_file(ASSET_L_TX_SLEEP_TO_LIE_BTP);
TexPatternFileRef g_l_tx_sleep_wait_tex_seq_file(ASSET_L_TX_SLEEP_WAIT_BTP);
TexPatternFileRef g_l_tx_wait_tex_seq_file(ASSET_L_TX_WAIT_BTP);
TexPatternFileRef g_w_tx_bkdwn_tex_seq_file(ASSET_W_TX_BKDWN_BTP);
TexPatternFileRef g_w_tx_damage_start_tex_seq_file(ASSET_W_TX_DAMAGE_START_BTP);
TexPatternFileRef g_w_tx_damage_wait_tex_seq_file(ASSET_W_TX_DAMAGE_WAIT_BTP);
TexPatternFileRef g_w_tx_ed_amazed_tex_seq_file(ASSET_W_TX_ED_AMAZED_BTP);
TexPatternFileRef g_w_tx_firejmp_tex_seq_file(ASSET_W_TX_FIREJMP_BTP);
TexPatternFileRef g_w_tx_fjpend_tex_seq_file(ASSET_W_TX_FJPEND_BTP);
TexPatternFileRef g_w_tx_gas_wait_tex_seq_file(ASSET_W_TX_GAS_WAIT_BTP);
TexPatternFileRef g_w_tx_jfdwn_tex_seq_file(ASSET_W_TX_JFDWN_BTP);
TexPatternFileRef g_w_tx_lie_end_tex_seq_file(ASSET_W_TX_LIE_END_BTP);
TexPatternFileRef g_w_tx_lie_wait_tex_seq_file(ASSET_W_TX_LIE_WAIT_BTP);
TexPatternFileRef g_w_tx_return_down_tex_seq_file(ASSET_W_TX_RETURN_DOWN_BTP);
TexPatternFileRef g_w_tx_sdown_tex_seq_file(ASSET_W_TX_SDOWN_BTP);
TexPatternFileRef g_w_tx_sleep_end_tex_seq_file(ASSET_W_TX_SLEEP_END_BTP);
TexPatternFileRef g_w_tx_sleep_start_tex_seq_file(ASSET_W_TX_SLEEP_START_BTP);
TexPatternFileRef g_w_tx_sleep_to_lie_tex_seq_file(ASSET_W_TX_SLEEP_TO_LIE_BTP);
TexPatternFileRef g_w_tx_sleep_wait_tex_seq_file(ASSET_W_TX_SLEEP_WAIT_BTP);
TexPatternFileRef g_w_tx_wait_tex_seq_file(ASSET_W_TX_WAIT_BTP);
TexPatternFileRef g_y_tx_bkdwn_tex_seq_file(ASSET_Y_TX_BKDWN_BTP);
TexPatternFileRef g_y_tx_damage_start_tex_seq_file(ASSET_Y_TX_DAMAGE_START_BTP);
TexPatternFileRef g_y_tx_damage_wait_tex_seq_file(ASSET_Y_TX_DAMAGE_WAIT_BTP);
TexPatternFileRef g_y_tx_firejmp_tex_seq_file(ASSET_Y_TX_FIREJMP_BTP);
TexPatternFileRef g_y_tx_fjpend_tex_seq_file(ASSET_Y_TX_FJPEND_BTP);
TexPatternFileRef g_y_tx_gas_wait_tex_seq_file(ASSET_Y_TX_GAS_WAIT_BTP);
TexPatternFileRef g_y_tx_jfdwn_tex_seq_file(ASSET_Y_TX_JFDWN_BTP);
TexPatternFileRef g_y_tx_lie_end_tex_seq_file(ASSET_Y_TX_LIE_END_BTP);
TexPatternFileRef g_y_tx_lie_wait_tex_seq_file(ASSET_Y_TX_LIE_WAIT_BTP);
TexPatternFileRef g_y_tx_return_down_tex_seq_file(ASSET_Y_TX_RETURN_DOWN_BTP);
TexPatternFileRef g_y_tx_sdown_tex_seq_file(ASSET_Y_TX_SDOWN_BTP);
TexPatternFileRef g_y_tx_sleep_end_tex_seq_file(ASSET_Y_TX_SLEEP_END_BTP);
TexPatternFileRef g_y_tx_sleep_start_tex_seq_file(ASSET_Y_TX_SLEEP_START_BTP);
TexPatternFileRef g_y_tx_sleep_to_lie_tex_seq_file(ASSET_Y_TX_SLEEP_TO_LIE_BTP);
TexPatternFileRef g_y_tx_sleep_wait_tex_seq_file(ASSET_Y_TX_SLEEP_WAIT_BTP);
TexPatternFileRef g_y_tx_wait_tex_seq_file(ASSET_Y_TX_WAIT_BTP);
TexPatternFileRef g_tx_bkdwn_tex_seq_file(ASSET_TX_BKDWN_BTP);
TexPatternFileRef g_tx_damage_start_tex_seq_file(ASSET_TX_DAMAGE_START_BTP);
TexPatternFileRef g_tx_damage_wait_tex_seq_file(ASSET_TX_DAMAGE_WAIT_BTP);
TexPatternFileRef g_tx_ed_kiss_to_pose_tex_seq_file(ASSET_TX_ED_KISS_TO_POSE_BTP);
TexPatternFileRef g_tx_ed_kiss_wait_tex_seq_file(ASSET_TX_ED_KISS_WAIT_BTP);
TexPatternFileRef g_tx_firejmp_tex_seq_file(ASSET_TX_FIREJMP_BTP);
TexPatternFileRef g_tx_fjpend_tex_seq_file(ASSET_TX_FJPEND_BTP);
TexPatternFileRef g_tx_gas_wait_tex_seq_file(ASSET_TX_GAS_WAIT_BTP);
TexPatternFileRef g_tx_jfdwn_tex_seq_file(ASSET_TX_JFDWN_BTP);
TexPatternFileRef g_tx_lie_end_tex_seq_file(ASSET_TX_LIE_END_BTP);
TexPatternFileRef g_tx_lie_wait_tex_seq_file(ASSET_TX_LIE_WAIT_BTP);
TexPatternFileRef g_tx_return_down_tex_seq_file(ASSET_TX_RETURN_DOWN_BTP);
TexPatternFileRef g_tx_sdown_tex_seq_file(ASSET_TX_SDOWN_BTP);
TexPatternFileRef g_tx_sleep_end_tex_seq_file(ASSET_TX_SLEEP_END_BTP);
TexPatternFileRef g_tx_sleep_start_tex_seq_file(ASSET_TX_SLEEP_START_BTP);
TexPatternFileRef g_tx_sleep_to_lie_tex_seq_file(ASSET_TX_SLEEP_TO_LIE_BTP);
TexPatternFileRef g_tx_sleep_wait_tex_seq_file(ASSET_TX_SLEEP_WAIT_BTP);
TexPatternFileRef g_tx_wait_tex_seq_file(ASSET_TX_WAIT_BTP);

/* The states, each its Init, Main and Cleanup handlers. The initializer
 * copies every pointer to member from its .data constant. */
daPly_c::MachineState st_walk = {&daPly_c::st_walk_init, &daPly_c::st_walk_main, 0};
daPly_c::MachineState daPly_c::s_state_wait = {&daPly_c::st_wait_init, &daPly_c::st_wait_main,
                                   &daPly_c::st_wait_cleanup};
daPly_c::MachineState st_turn_around = {&daPly_c::st_turn_around_init, &daPly_c::st_turn_around_main,
                                      0};
daPly_c::MachineState st_jump = {&daPly_c::st_jump_init, &daPly_c::st_jump_main, 0};
daPly_c::MachineState st_fall = {&daPly_c::st_fall_init, &daPly_c::st_fall_main, 0};
daPly_c::MachineState st_side_flip = {&daPly_c::st_side_flip_init, &daPly_c::st_side_flip_main, 0};
daPly_c::MachineState st_slide_kick_recover = {&daPly_c::st_slide_kick_recover_init,
                                      &daPly_c::st_side_flip_main, 0};
daPly_c::MachineState st_fly = {&daPly_c::st_fly_init, &daPly_c::st_fly_main, 0};
daPly_c::MachineState daPly_c::s_state_owl = {&daPly_c::st_owl_init, &daPly_c::st_owl_main,
                                  &daPly_c::st_owl_cleanup};
daPly_c::MachineState st_wind_carry = {&daPly_c::st_wind_carry_init, &daPly_c::st_wind_carry_main, 0};
daPly_c::MachineState st_balloon = {&daPly_c::st_balloon_init, &daPly_c::st_balloon_main,
                                      &daPly_c::st_balloon_cleanup};
daPly_c::MachineState st_tornado_spin = {&daPly_c::st_tornado_spin_init, &daPly_c::st_tornado_spin_main,
                                      0};
daPly_c::MachineState st_cannon = {&daPly_c::st_cannon_init, &daPly_c::st_cannon_main,
                                      &daPly_c::st_cannon_cleanup};
daPly_c::MachineState st_shell = {&daPly_c::st_shell_init, &daPly_c::st_shell_main,
                                      &daPly_c::st_shell_cleanup};
daPly_c::MachineState st_stomach_slide = {&daPly_c::st_stomach_slide_init,
                                      &daPly_c::st_stomach_slide_main, 0};
daPly_c::MachineState st_butt_slide = {&daPly_c::st_butt_slide_init, &daPly_c::st_butt_slide_main, 0};
daPly_c::MachineState st_hold_light = {&daPly_c::st_hold_light_init, &daPly_c::st_hold_light_main,
                                      &daPly_c::st_hold_light_cleanup};
daPly_c::MachineState st_hold_heavy = {&daPly_c::st_hold_heavy_init, &daPly_c::st_hold_heavy_main, 0};
daPly_c::MachineState st_wall_slide = {&daPly_c::st_wall_slide_init, &daPly_c::st_wall_slide_main, 0};
daPly_c::MachineState st_wall_jump = {&daPly_c::st_wall_jump_init, &daPly_c::st_wall_jump_main, 0};
daPly_c::MachineState st_slope_jump = {&daPly_c::st_slope_jump_init, &daPly_c::st_slope_jump_main, 0};
daPly_c::MachineState st_land = {&daPly_c::st_land_init, &daPly_c::st_land_main, 0};
daPly_c::MachineState st_on_wall = {&daPly_c::st_on_wall_init, &daPly_c::st_on_wall_main, 0};
daPly_c::MachineState st_spin = {&daPly_c::st_spin_init, &daPly_c::st_spin_main,
                                      &daPly_c::st_spin_cleanup};
daPly_c::MachineState st_crazed_crate = {&daPly_c::st_crazed_crate_init, &daPly_c::st_crazed_crate_main,
                                      &daPly_c::st_crazed_crate_cleanup};
daPly_c::MachineState st_wait_quicksand = {&daPly_c::st_wait_quicksand_init,
                                      &daPly_c::st_wait_quicksand_main, 0};
daPly_c::MachineState st_jump_quicksand = {&daPly_c::st_jump_quicksand_init,
                                      &daPly_c::st_jump_quicksand_main, 0};
daPly_c::MachineState st_crouch = {&daPly_c::st_crouch_init, &daPly_c::st_crouch_main, 0};
daPly_c::MachineState st_crawl = {&daPly_c::st_crawl_init, &daPly_c::st_crawl_main, 0};
daPly_c::MachineState st_back_flip = {&daPly_c::st_back_flip_init, &daPly_c::st_side_flip_main, 0};
daPly_c::MachineState st_long_jump = {&daPly_c::st_long_jump_init, &daPly_c::st_long_jump_main, 0};
daPly_c::MachineState st_punch_kick = {&daPly_c::st_punch_kick_init, &daPly_c::st_punch_kick_main, 0};
daPly_c::MachineState st_ground_pound = {&daPly_c::st_ground_pound_init, &daPly_c::st_ground_pound_main,
                                      &daPly_c::st_ground_pound_cleanup};
daPly_c::MachineState st_dive = {&daPly_c::st_dive_init, &daPly_c::st_stomach_slide_main, 0};
daPly_c::MachineState st_throw = {&daPly_c::st_throw_init, &daPly_c::st_throw_main, 0};
daPly_c::MachineState st_grab_bowser_tail = {&daPly_c::st_grab_bowser_tail_init,
                                      &daPly_c::st_grab_bowser_tail_main,
                                      &daPly_c::st_grab_bowser_tail_cleanup};
daPly_c::MachineState st_swing_player = {&daPly_c::st_swing_player_init, &daPly_c::st_swing_player_main,
                                      &daPly_c::st_swing_player_cleanup};
daPly_c::MachineState st_sweep_kick = {&daPly_c::st_sweep_kick_init, &daPly_c::st_sweep_kick_main, 0};
daPly_c::MachineState st_slide_kick = {&daPly_c::st_slide_kick_init, &daPly_c::st_slide_kick_main, 0};
daPly_c::MachineState st_camera_zoom = {&daPly_c::st_camera_zoom_init, &daPly_c::st_camera_zoom_main,
                                      &daPly_c::st_camera_zoom_cleanup};
daPly_c::MachineState st_null = {&daPly_c::st_null_init, &daPly_c::st_null_main,
                                      &daPly_c::st_null_cleanup};
daPly_c::MachineState st_swim = {&daPly_c::st_swim_init, &daPly_c::st_swim_main,
                                      &daPly_c::st_swim_cleanup};
daPly_c::MachineState st_water_jump = {&daPly_c::st_water_jump_init, &daPly_c::st_side_flip_main, 0};
daPly_c::MachineState st_metal_water_ground = {&daPly_c::st_metal_water_ground_init,
                                      &daPly_c::st_metal_water_ground_main,
                                      &daPly_c::st_swim_cleanup};
daPly_c::MachineState st_metal_water_water = {&daPly_c::st_metal_water_water_init,
                                      &daPly_c::st_metal_water_water_main, &daPly_c::st_swim_cleanup};
daPly_c::MachineState st_climb = {&daPly_c::st_climb_init, &daPly_c::st_climb_main,
                                      &daPly_c::st_climb_cleanup};
daPly_c::MachineState st_headstand = {&daPly_c::st_headstand_init, &daPly_c::st_headstand_main,
                                      &daPly_c::st_climb_cleanup};
daPly_c::MachineState st_climb_jump = {&daPly_c::st_wall_jump_init, &daPly_c::st_wall_jump_main, 0};
daPly_c::MachineState st_headstand_jump = {&daPly_c::st_headstand_jump_init, &daPly_c::st_side_flip_main,
                                      0};
daPly_c::MachineState st_ledge_hang = {&daPly_c::st_ledge_hang_init, &daPly_c::st_ledge_hang_main,
                                      &daPly_c::st_ledge_hang_cleanup};
daPly_c::MachineState st_ledge_grab = {&daPly_c::st_ledge_grab_init, &daPly_c::st_ledge_grab_main, 0};
daPly_c::MachineState st_ceiling_grate = {&daPly_c::st_ceiling_grate_init,
                                      &daPly_c::st_ceiling_grate_main, 0};
daPly_c::MachineState st_yoshi_power = {&daPly_c::st_yoshi_power_init, &daPly_c::st_yoshi_power_main,
                                      &daPly_c::st_yoshi_power_cleanup};
daPly_c::MachineState st_swallow = {&daPly_c::st_swallow_init, &daPly_c::st_swallow_main, 0};
daPly_c::MachineState st_in_yoshi_mouth = {&daPly_c::st_in_yoshi_mouth_init,
                                      &daPly_c::st_in_yoshi_mouth_main,
                                      &daPly_c::st_in_yoshi_mouth_cleanup};
daPly_c::MachineState st_small_launch_up = {&daPly_c::st_small_launch_up_init,
                                      &daPly_c::st_small_launch_up_main, 0};
daPly_c::MachineState st_hurt = {&daPly_c::st_hurt_init, &daPly_c::st_hurt_main,
                                      &daPly_c::st_hurt_cleanup};
daPly_c::MachineState st_hurt_water = {&daPly_c::st_hurt_water_init, &daPly_c::st_hurt_water_main, 0};
daPly_c::MachineState st_electrocute = {&daPly_c::st_electrocute_init, &daPly_c::st_electrocute_main,
                                      0};
daPly_c::MachineState st_burn_fire = {&daPly_c::st_burn_fire_init, &daPly_c::st_burn_fire_main, 0};
daPly_c::MachineState st_burn_lava = {&daPly_c::st_burn_lava_init, &daPly_c::st_burn_lava_main, 0};
daPly_c::MachineState st_dead_hit = {&daPly_c::st_dead_hit_init, &daPly_c::st_dead_hit_main, 0};
daPly_c::MachineState st_dead_pit = {&daPly_c::st_dead_pit_init, &daPly_c::st_dead_pit_main, 0};
daPly_c::MachineState st_grabbed = {&daPly_c::st_grabbed_init, &daPly_c::st_grabbed_main,
                                      &daPly_c::st_grabbed_cleanup};
daPly_c::MachineState st_thrown = {&daPly_c::st_thrown_init, &daPly_c::st_thrown_main,
                                      &daPly_c::st_thrown_cleanup};
daPly_c::MachineState st_no_control = {&daPly_c::st_no_control_init, &daPly_c::st_no_control_main,
                                      &daPly_c::st_no_control_cleanup};
daPly_c::MachineState st_debug_fly = {&daPly_c::st_debug_fly_init, &daPly_c::st_debug_fly_main, 0};
daPly_c::MachineState st_teleport = {&daPly_c::st_teleport_init, &daPly_c::st_teleport_main, 0};
daPly_c::MachineState st_squish = {&daPly_c::st_squish_init, &daPly_c::st_squish_main,
                                      &daPly_c::st_squish_cleanup};
daPly_c::MachineState st_dizzy_stars = {&daPly_c::st_dizzy_stars_init, &daPly_c::st_dizzy_stars_main,
                                      &daPly_c::st_dizzy_stars_cleanup};
daPly_c::MachineState st_bonk = {&daPly_c::st_bonk_init, &daPly_c::st_bonk_main, 0};
daPly_c::MachineState st_bowser_earthquake = {&daPly_c::st_bowser_earthquake_init,
                                      &daPly_c::st_bowser_earthquake_main, 0};
daPly_c::MachineState st_stuck_in_ground = {&daPly_c::st_stuck_in_ground_init,
                                      &daPly_c::st_stuck_in_ground_main, 0};
daPly_c::MachineState st_talk = {&daPly_c::st_talk_init, &daPly_c::st_talk_main,
                                      &daPly_c::st_talk_cleanup};
daPly_c::MachineState st_level_enter = {&daPly_c::st_level_enter_init, &daPly_c::st_level_enter_main,
                                      &daPly_c::st_level_enter_cleanup};
daPly_c::MachineState st_respawn = {&daPly_c::st_respawn_init, &daPly_c::st_respawn_main, 0};
daPly_c::MachineState st_opening_wake_up = {&daPly_c::st_opening_wake_up_init,
                                      &daPly_c::st_opening_wake_up_main, 0};
daPly_c::MachineState st_ending_fly = {&daPly_c::st_ending_fly_init, &daPly_c::st_ending_fly_main, 0};

/* The cap palette ramps player_rotate_toon_table and player_blend_toon_table work on. */
blend_color_ramp s_cap_toon_ramp;

/* daPly_c handler tables; the second is indexed by m_no_ctrl_kind, the third by
 * m_state_work. Entries that copy a PlayerFreePmf name a free handler. */
void (daPly_c::*s_character_air_handlers[4])() = {
    pmf_player_update_jump_gravity.pmf,
    pmf_player_update_luigi_scuttle.pmf,
    pmf_player_update_jump_gravity_2.pmf,
    &daPly_c::update_yoshi_flutter,
};
void (daPly_c::*s_no_control_starts[20])() = {
    pmf_player_start_collect.pmf,
    pmf_player_start_collect_2.pmf,
    pmf_player_start_collect_3.pmf,
    pmf_player_start_collect_4.pmf,
    &daPly_c::start_no_control_facing_camera,
    &daPly_c::start_watch_event,
    &daPly_c::start_warp,
    &daPly_c::start_enter_door,
    &daPly_c::start_change_cap,
    &daPly_c::start_boo_cage_jump,
    &daPly_c::start_enter_star_door,
    &daPly_c::start_unlock_key_door,
    &daPly_c::start_wait_before_walk,
    &daPly_c::start_mega_grow,
    &daPly_c::start_unlock_star_door,
    &daPly_c::start_put_on_cap,
    &daPly_c::start_character_intro,
    &daPly_c::start_white_door_reward,
    &daPly_c::start_head_track_target,
    &daPly_c::start_wait_for_big_door,
};
void (daPly_c::*s_level_enter_steps[7])() = {
    &daPly_c::update_level_enter_fall, &daPly_c::update_level_enter_landing,
    &daPly_c::finish_level_enter,     &daPly_c::update_level_enter_fly_in,
    pmf_player_level_enter_find_water.pmf,        &daPly_c::launch_level_enter,
    &daPly_c::update_level_enter_show_key,
};
/* Reconstructed source-style name: SM64DS proves daPly_c through RTTI,
 * allocation size, vtable identity, and the PLAYER registry profile;
 * later EAD lineage supplies class_init. Exact original spelling is not
 * preserved. Historical alias: Player_Spawn. Defined last so it ends the
 * object under defer_codegen off. */
daPly_c *da_ply_c_class_init() {
    return new daPly_c;
}

/* Super Mario 64's sJumboStarKeyframes: the jumbo star flight's path.
   After the take-off it circles the origin at radius ~4000 for two laps,
   climbing from y 713 to 2300. anim_spline_poll blends four consecutive rows
   and advances by speed / 1000; the three speed-0 rows end the flight. The
   N64 table is the same but for its first row, {20, 0, 678, -2916}. */
EndingFlightPoint g_jumbo_star_keyframes[27] = {
    {20, 0, 713, -2970},      {30, 0, 680, -3500},      {40, 1000, 700, -4000},
    {50, 2500, 750, -3500},   {50, 3500, 800, -2000},   {50, 4000, 850, 0},
    {50, 3500, 900, 2000},    {50, 2000, 950, 3500},    {50, 0, 1000, 4000},
    {50, -2000, 1050, 3500},  {50, -3500, 1100, 2000},  {50, -4000, 1150, 0},
    {50, -3500, 1200, -2000}, {50, -2000, 1250, -3500}, {50, 0, 1300, -4000},
    {50, 2000, 1350, -3500},  {50, 3500, 1400, -2000},  {50, 4000, 1450, 0},
    {50, 3500, 1500, 2000},   {50, 2000, 1600, 3500},   {50, 0, 1700, 4000},
    {50, -2000, 1800, 3500},  {50, -3500, 1900, 2000},  {30, -4000, 2000, 0},
    {0, -3500, 2100, -2000},  {0, -2000, 2200, -3500},  {0, 0, 2300, -4000},
};




/* sm64ds-coop: deal a level-object hit (unit0203d7b8's coop_object_event, and the
   replay of the other player's hits there). */

/* sm64ds-coop: an enemy's dropped coins get its shared tag (unit0203d7b8). */

extern unsigned char g_game_mode;

/* dCc_c::process: a puppet's collision cylinders only meet the local player's
   (the VS interactions); enemies, coins, stars and objects never see it --
   what its player touches is settled on that player's own console. */

/* ---- sm64ds-coop: shared enemy/object poses (unit0203d7b8 sends them) ---- */
#include "game/actors/enemy/goomba.h"
#include "game/actors/enemy/bob_omb.h"
#include "game/actor/enemy.h"
#include "coop.h"
static inline int coop_is_enemy_kind(const dActor_c *a) {
    u16 id = a->actor_id_value;
    return (id >= 200 && id <= 202) /* Goombas */ || id == 206 /* Bob-omb */;
}
static dExtAnmModel_c *coop_enemy_model(dActor_c *a) {
    if (a->actor_id_value == 206)
        return &((daBmb_c *)a)->m_anm_model;
    return &((daKrb_c *)a)->m_anm_model;
}

int coop_owns_enemy(const dActor_c *a);
int coop_is_held_hidden(const dActor_c *a);
int coop_is_bg(const dActor_c *a);
int coop_file_id(const void *ptr);
void *coop_file_ptr(int id);
int coop_models(dActor_c *a, dExtSimpleModel_c **out);
dExtAnmModel_c *coop_anim_model(dActor_c *a);
extern "C" void matrix4_x3_from_rotation_zxy_ext(Mat4x3 *, int, int, int);

#if !COOP_NATIVE /* (dead, l47) as their one caller, coop_sync_enemies (wireless_session.cpp): the native sync
                    runs the enemies on every console, and these 640 bytes of OV002 went with it, called by nothing */
/* Something we run whose state the others mirror: any object with a shared
   id that moves or plays an animation (spinning in place, like a coin, is
   the same everywhere). */
int coop_is_shared(dActor_c *a) {
    dExtAnmModel_c *m;
    if (a->m_death_table_id == -1 || a->should_be_killed || a->actor_id_value == PROFILE_PLAYER || !coop_owns_enemy(a))
        return 0;
    if (coop_is_enemy_kind(a) || a->m_pos.x != a->m_prev_pos.x || a->m_pos.y != a->m_prev_pos.y ||
        a->m_pos.z != a->m_prev_pos.z)
        return 1;
    m = coop_is_bg(a) ? 0 : coop_anim_model(a);
    return m != 0 && m->file != 0;
}

/* The owner's object -> one packet entry. */
void coop_pose_out(dActor_c *a, CoopEnemy *e) {
    u32 f = 0;
    dExtAnmModel_c *m;
    e->id = a->m_death_table_id;
    e->x = (s16)(a->m_pos.x >> 12);
    e->y = (s16)(a->m_pos.y >> 12);
    e->z = (s16)(a->m_pos.z >> 12);
    e->rx = (u8)((u16)a->m_angle.x >> 8);
    e->ry = (u8)((u16)a->m_angle.y >> 8);
    e->rz = (u8)((u16)a->m_angle.z >> 8);
    e->file = 0;
    e->frame = 0;
    e->st = 0;
    m = coop_is_enemy_kind(a) ? coop_enemy_model(a) : coop_is_bg(a) ? 0 : coop_anim_model(a);
    if (m != 0) {
        e->file = (u16)coop_file_id(m->file);
        e->frame = (u16)(m->curr_frame >> 12);
    }
    if (a->actor_id_value == 206) {
        daBmb_c *b = (daBmb_c *)a;
        f = b->m_fuse;
        e->st = (u8)((b->m_state & COOP_ENEMY_ST_STATE_MASK) | (b->m_should_render ? COOP_ENEMY_ST_DRAWN : 0));
    } else if (coop_is_enemy_kind(a))
        e->st = (u8)((dEnemyBase_c *)a)->m_death_state;
    e->aux = (u8)((f > COOP_ENEMY_AUX_FUSE_MASK ? COOP_ENEMY_AUX_FUSE_MASK : f) | (a->m_eating_player != 0 ? COOP_ENEMY_AUX_HIDDEN : 0));
}
#endif

/* One packet entry -> our copy, which runs no update of its own (but a
   platform's, coop_is_bg). */
void coop_pose_in(dActor_c *a, const CoopSnap *sn) {
    const CoopEnemy *e = &sn->e;
    int t = sn->age > 8 ? 8 : sn->age; /* frames since it was sent: run it on */
    s32 dx = a->m_pos.x, dy = a->m_pos.y, dz = a->m_pos.z;
    int turned;
    dExtAnmModel_c *m;
    a->m_pos.x = ((s32)e->x << 12) + sn->vx * t;
    a->m_pos.y = ((s32)e->y << 12) + (a->m_death_table_id <= -FX32_CONST(0.25) ? 0 : sn->vy * t); /* spawned items: their own fall and floor */
    a->m_pos.z = ((s32)e->z << 12) + sn->vz * t;
    turned = (u8)((u16)a->m_angle.x >> 8) != e->rx || (u8)((u16)a->m_angle.y >> 8) != e->ry ||
             (u8)((u16)a->m_angle.z >> 8) != e->rz;
    if (turned) {
        a->m_angle.x = (s16)(e->rx << 8);
        a->m_angle.y = (s16)(e->ry << 8);
        a->m_angle.z = (s16)(e->rz << 8);
    }
    if (coop_is_bg(a))
        return; /* its own update draws it there */
    m = coop_is_enemy_kind(a) ? coop_enemy_model(a) : coop_anim_model(a);
    if (m != 0 && e->file != 0) {
        BCAFile *want = (BCAFile *)coop_file_ptr(e->file);
        if (want != 0 && m->file != want)
            m->set_anim(want, 0, 4096, 0);
        if (sn->age == 0)
            m->curr_frame = (s32)e->frame << 12;
        else
            m->advance(); /* between receipts it keeps playing */
    }
    if (a->actor_id_value == 206) {
        daBmb_c *b = (daBmb_c *)a;
        int st = e->st & COOP_ENEMY_ST_STATE_MASK;
        if (st == 5 && b->m_state != 5) /* it went off over there */
            b->explode();
        b->m_state = st;
        b->m_should_render = (e->st & COOP_ENEMY_ST_DRAWN) ? 1 : 0;
        b->update_attached_pose();
    } else if (coop_is_enemy_kind(a)) {
        ((dEnemyBase_c *)a)->m_death_state = e->st;
        ((daKrb_c *)a)->update_pose();
    } else { /* any other: move its models' matrices along */
        dExtSimpleModel_c *ms[2];
        int i, n = coop_models(a, ms);
        dx = (a->m_pos.x - dx) >> 3;
        dy = (a->m_pos.y - dy) >> 3;
        dz = (a->m_pos.z - dz) >> 3;
        for (i = 0; i < n; i++) {
            Mat4x3 *mt = &ms[i]->mat4x3;
            s32 tx = mt->t.x + dx, ty = mt->t.y + dy, tz = mt->t.z + dz;
            if (a->m_death_table_id <= COOP_SPAWN_ID_TOP) {
                /* spawned here for the other console: never placed by an
                   update of its own -- place it outright */
                tx = a->m_pos.x >> 3;
                ty = a->m_pos.y >> 3;
                tz = a->m_pos.z >> 3;
                turned = 1;
            }
            if (turned)
                matrix4_x3_from_rotation_zxy_ext(mt, a->m_angle.x, a->m_angle.y, a->m_angle.z);
            mt->t.x = tx;
            mt->t.y = ty;
            mt->t.z = tz;
        }
    }
}



/* sm64ds-coop: in the other Yoshi's mouth when it left the course: we go
   along, to where it went (coop_sync_world) */
extern "C" void load_level_no_return(int level_id, u32 entrance_id, u32 star_id, u32 load_mode);
extern unsigned int g_next_actor_update_mask;
extern unsigned int g_actor_update_mask;
void coop_follow_to(int level) {
    if (g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAGE_ENDING) /* ACTOR_UPDATE_MASK_STAGE_ENDING: leaving already */
        return;
    load_level_no_return(level, 0, (u32)-1, 0);
    g_next_actor_update_mask |= ACTOR_UPDATE_MASK_STAGE_ENDING;
    g_actor_update_mask = g_next_actor_update_mask;
}
