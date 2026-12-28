//cpp
/* daCoin_c -- the coin actor: yellow, red (actor 0x121) and blue (0x122).
 *
 * One out-of-line destructor is the key function. Under defer_codegen off
 * it emits D1, D0, then a D2 the cartridge does not keep, and .text follows
 * source order.
 */
// leftovers:
// - The FL_COIN puzzle manager (actor 0x4f) has no header, so its live-coin
//   count at +0xd6 stays a raw offset.
// - get_clsn_pos keeps the free (res, self) spelling: the real member returns
//   FxVec3 by value. get_wall_result and get_floor_result have no header member.
//   dBgCh_Lin and dBgPi C1/D1 run on raw char buffers.
// - spawn_hundred_coin_star stays a free extern "C": give_coins passes a daPly_c,
//   not a coin.
// - DiscreteNoLava_veneer keeps a local extern. Its definition drops the r0
//   it forwards.
// - Several bodies keep `(int)ptr + off` casts. PMF records
//   stay on the sinit side, not this TU's .data.

#pragma defer_codegen off

#include "game/game_common.h"
#include "nitro/fx/fx_types.h"
#include "game/actors/item/coin.h"
#include "game/actor/spawn_params.h"
#include "engine/file/shared_file_ref.h"
#include "engine/model/model_simple.h"
#include "game/player/player_actor.h"
#include "game/actors/item/power_star.h"
#include "game/actors/item/star_marker.h"
#include "game/actors/object/brick_block.h"
#include "game/stage/area_ids.h"
#include "coop.h" /* (COOP_NOLS: kill_if_collected, the takes) */

#define ACTOR_KAITENDAI 156

#define ACTOR_RC_KAITEN 129
#define COIN_STAR_NO_MARKER_PARAM 64
#define COIN_STAR_100_PARAM 32

#define MFLAG_YOSHI_MOUTH_B 0x40000
#define ACTOR_BC_SWITCH 10
#define ACTOR_BLOCK_L 15
#define ACTOR_FL_COIN 79
#define ACTOR_STAR 178
#define ACTOR_STARBASE 180
#define ACTOR_RED_COIN 289
#define ACTOR_BLUE_COIN 290
#define ACTOR_RC_TIKUWA 126
#define MFLAG_BEYOND_FAR 0x10
#define COIN_YOSHI_MOUTH_BITS 0xe0000
#define COIN_BOUNCES_MASK 0x1c
#define COIN_FLOOR_STATE_MASK 0xe0
#define COIN_HEAL_PER_COIN 256
#define COIN_BLUE_VALUE 5
#define COIN_RED_VALUE 2
#define COIN_NO_FILTER 255
#define COIN_EVENT_100_STAR 31
#define COIN_BEHAVIOR_MASK 0xf
#define COIN_PARAM_ANGLE_MASK 0x70
#define COIN_SHADOW_ALPHA 15
#define COIN_TIMER_FOREVER 65535
#define COIN_TIMER_LONG 61440
extern "C" fx32 coop_coin_mag(const VecFx32 *camSpace);
extern "C" int coop_hud_coins(void); /* sm64ds-coop: num_coins() and the coins parked between two sessions (coop_native/title.inc) */
#include "engine/collision/surface_attributes.h"
#include "engine/model/model_base.h"
#include "engine/collision/terrain_query_actor.h"
#include "audio/sound_player.h"
#include "msl/msl_core.h"
#include "engine/particle/particle_engine.h"
#include "engine/particle/particle_effect_ids.h"
#include "nitro/fx/fx_coprocessor.h"
#include "engine/math/calc.h"
#include "game/actors/object/blue_coin_switch.h"
extern daPly_c *g_players[];
#include "game/actors/object/lava_puzzle_manager.h"
#include "engine/math/matrix_stack.h"

namespace Event { s32 get_bit(u32 bit); void set_bit(u32 bit); }

/* m_coin_type. */
enum {
    COIN_YELLOW = 0,
    COIN_RED = 1,
    COIN_BLUE = 2
};

/* m_behavior_type picks the per-frame handler. The movement handlers switch a
 * coin to this state once it has stopped. */
enum {
    BEHAVIOR_RESTING = 4
};

/* CoinFlagBits::floorState. */
enum {
    FLOOR_DYNAMIC = 0,   /* the shadow is ray-cast down every frame */
    FLOOR_FIXED = 1,     /* m_floor_pos_y holds the floor height */
    FLOOR_NO_SHADOW = 2, /* set for behavior 8; no shadow is drawn */
    FLOOR_UNPROBED = 7   /* set for behaviors 1 and 7 until the floor is probed */
};

/* The byte at m_coin_flags (+0x3ae). */
struct CoinFlagBits {
    u8 active : 1;             /* Render draws nothing while it is clear */
    u8 launch_sound_pending : 1; /* Behavior clears it and plays sound 0x30 */
    u8 bounces : 3;            /* bounces so far; scales the next one */
    u8 floorState : 3;         /* FLOOR_* */
};

/* ROM symbols. Mangled spellings live inside extern "C" so the C++ front end
 * does not mangle them a second time. */

extern "C" int sublevel_to_level(int i);

extern void give_coins(int idx, int amount);
extern int give_red_coins(int i, int amt);
extern s8 num_red_coins(void);
extern void play_bank3_sound_at_position(unsigned int id, const FxVec3 *v);
extern int clps_is_water(int *p);

extern unsigned char g_game_mode;

/* g_game_mode is 1 in VS mode: prepare_vs_mode stores it. Actor ID 0x122 is the
   blue coin. dActor_c::m_flags bit 0x08 is written by the framework while the
   actor is off screen. These int-returning predicates are what make the ROM
   materialize 0/1 before testing it. */
static inline int IsVsMode(void) {
    return g_game_mode == 1;
}

static inline int is_blue_coin(dActor_c *actor) {
    return actor->actor_id_value == ACTOR_BLUE_COIN;
}

static inline int is_off_screen(dActor_c *actor) {
    return (actor->m_flags & 8) != 0;
}

daCoin_c::~daCoin_c()
{
}

/* Red coin, first frame: looks for a BLOCK_L actor within 150 units. If there is
 * one the coin is marked as sitting in it (m_in_brick_block) and the block keeps a
 * pointer back to the coin. */
void daCoin_c::link_to_block() {
    dActor_c *block;

    if (m_block_scanned) return;
    if (m_coin_type != COIN_RED) return;
    block = dActor_c::find_with_actor_id(ACTOR_BLOCK_L, 0);
    while (block) {
        if (vec3_dist(&m_pos, &block->m_pos) < FX32_CONST(150)) {
            m_in_brick_block = 1;
            ((daObjBlockL_c *)block)->m_linked_actor = this;
            break;
        }
        block = dActor_c::find_with_actor_id(ACTOR_BLOCK_L, block);
    }
    m_block_scanned = 1;
}

/* If this coin's death-table bit is set, lets its star marker react (see
 * find_star_marker) and kills the coin. Returns 1 when it did. */
int daCoin_c::kill_if_collected() {
    daStarBase_c *marker;

    if (get_bit_in_death_table() == 0) return 0;
#if COOP_NOLS
    /* sm64ds-coop, no lockstep: the bit can be another player's take (its KILL, or its take's end
     * here: coop_take_in), a coin in a Yoshi's mouth or on its tongue here: not now, that Yoshi's
     * pointer to it would dangle (coop_sync_kill ends it once let go; its swallow, as retail) */
    if (m_flags & COIN_YOSHI_MOUTH_BITS) return 0;
#endif
    marker = find_star_marker();
    if (marker) marker->spawn_red_coin_star_if_necessary();
    kill_and_track_in_death_table();
    return 1;
}

/* Floor probe for a coin whose floorState is FLOOR_UNPROBED. In levels 0x1c and
 * 0x27 it first looks for an RC_TIKUWA, RC_KAITEN or KM3_KAITENDAI actor (0x7e,
 * 0x81, 0x9c) just below the coin and takes its top as the floor. Failing that
 * it casts a ray 500 units down: a hit on a surface owned by an actor sets
 * FLOOR_DYNAMIC, any other hit records the hit height and sets FLOOR_FIXED. */
void daCoin_c::find_floor() {
    extern signed char g_current_sublevel;

    int off_screen;
    dActor_c* platform;

    off_screen = ((m_flags & 8) != 0);
    if (off_screen) return;

    if (((CoinFlagBits*)&m_coin_flags)->floorState != FLOOR_UNPROBED) return;

    if (g_current_sublevel == SUBLEVEL_RAINBOW_CRUISE || g_current_sublevel == SUBLEVEL_KOOPA3_MAP) {
        platform = dActor_c::next_after(0);
        if (platform) {
            do {
                u16 type = platform->actor_id_value;
                if (type == ACTOR_RC_TIKUWA || type == ACTOR_RC_KAITEN || type == ACTOR_KAITENDAI) {
                    int dy = m_pos.y - platform->m_pos.y;
                    int radius = platform->m_clip_radius;
                    int dist = vec3_horz_dist(&m_pos, &platform->m_pos);
                    if (dist < (radius << 3) && dy <= FX32_CONST(500) && dy >= 0) {
                        m_floor_pos_y = platform->m_pos.y + FX32_CONST(50);
                        ((CoinFlagBits *)&m_coin_flags)->floorState = FLOOR_FIXED;
                        return;
                    }
                }
                platform = dActor_c::next_after(platform);
            } while (platform);
        }
    }

    {
        dBgCh_Lin ray;
        dBgPi hit;
        FxVec3 ray_top, ray_bottom;
        ray_bottom.x = m_pos.x;
        ray_bottom.y = m_pos.y;
        ray_bottom.z = m_pos.z;
        ray_top.x = ray_bottom.x;
        ray_top.y = ray_bottom.y;
        ray_top.z = ray_bottom.z;
        ray_top.y += FX32_CONST(20);
        ray_bottom.y -= FX32_CONST(500);
        ray.set_obj_and_line(ray_top, ray_bottom, this);
        if (ray.detect_clsn()) {
            ray.copy_to(hit);
            if (hit.get_clsn_id() != (u32)-1 && dActor_c::find_with_id(hit.get_clsn_id()) != 0) {
                ((CoinFlagBits *)&m_coin_flags)->floorState = FLOOR_DYNAMIC;
            } else {
                FxVec3 pos = ray.get_clsn_pos();
                m_floor_pos_y = pos.y;
                ((CoinFlagBits *)&m_coin_flags)->floorState = FLOOR_FIXED;
            }
        }
    }
}

/* Yoshi-mouth check: returns 1 if any of the m_flags bits 0x20000, 0x40000 or
 * 0x80000 is set. Otherwise it zeroes m_eating_player, clears those bits (already
 * clear on this path) and returns 0. */
int daCoin_c::check_in_yoshi_mouth() {
    unsigned int flag_bits;
    unsigned int in_mouth;
    unsigned int zero;
    u32 *flags_ptr;
    unsigned int flags_now;

    flag_bits = m_flags;
    if ((flag_bits & COIN_YOSHI_MOUTH_BITS) != 0) {
        in_mouth = 1;
    } else {
        in_mouth = 0;
    }
    if (in_mouth != 0) {
        return 1;
    }
    zero = 0;
    m_eating_player = (daPly_c *)zero;
    flags_ptr = &m_flags;
    flags_now = *flags_ptr;
    flags_now &= ~COIN_YOSHI_MOUTH_BITS;
    *flags_ptr = flags_now;
    return zero;
}

/* Finds the STARBASE actor (0xb4, a daStarBase_c) whose star id equals this
 * coin's m_spawn_filter and whose state is 0. Null if there is none. */
daStarBase_c *daCoin_c::find_star_marker() {
    daStarBase_c *marker = 0;
    while (1) {
        marker = (daStarBase_c *)dActor_c::find_with_actor_id(ACTOR_STARBASE, marker);
        if (!marker) break;
        if (m_spawn_filter == marker->mStarID)
            if (marker->m_state == 0)
                return marker;
    }
    return 0;
}

/* Bounce off a wall: turns the heading (m_prev_angle.y) around the wall normal. */
void daCoin_c::bounce_off_wall() {
    if (m_with_mesh_clsn.is_on_wall() == 0) return;
    FxVec3 normal;
    dBgPi *wall = m_with_mesh_clsn.get_wall_result();
    wall->surface.copy_normal_to(normal);
    m_prev_angle.y = reflect_angle(normal.x, normal.z, m_prev_angle.y);
}

/* Shared per-frame tail of the movement handlers. Counts down the no-collision
 * timer and the disappear timer (the coin is killed when the latter reaches 1),
 * moves the coin, and runs the mesh collision -- the continuous variant when
 * the speed vector (m_speed) is longer than the collision
 * radius. Landing on a floor with surface flag 0x20 while falling makes a big
 * splash and leaves the coin sinking slowly (gravity -0x800, terminal velocity
 * -0x5000). */
void daCoin_c::StepProc() {
    dec_if_above0_byte(&m_no_clsn_timer);
    if (dec_if_above0_short(&m_disappear_timer) == 1) {
        kill_and_track_in_death_table();
        return;
    }
    update_pos(&md_cc_c);
    if (VEC_Mag(&m_speed) > m_with_mesh_clsn.m_radius)
        d_bg_ch_actr_update_continuous_veneer(&m_with_mesh_clsn);
    else
        d_bg_ch_actr_update_discrete_no_lava_veneer(&m_with_mesh_clsn);
    if (!m_with_mesh_clsn.is_on_ground()) return;
    if (clps_is_water((int *)&m_with_mesh_clsn.get_floor_result()->surface) == 0)
        return;
    if (m_speed.y > 0)
        return;
    play_bank3_sound_at_position(NCS_SE_SCT_DIVE, &m_cam_space_pos);
    ParticleFx::EffectSystem::new_big_splash(m_pos.x, m_pos.y, m_pos.z);
    m_horz_speed = 0;
    m_vert_accel = -FX32_CONST(0.5);
    m_terminal_velocity = -FX32_CONST(5);
    m_with_mesh_clsn.stop_detecting_water();
}

/* Refreshes the model matrices (rotation from m_angle.y, translation as position
 * >> 3) and the shadow, once per frame. The shadow is skipped while the
 * 0x40000 yoshi-mouth state bit is set, for an inactive coin, and for a red
 * coin sitting in a block.
 * FLOOR_DYNAMIC drops it 500 units with a fixed radius; FLOOR_FIXED sizes it
 * from the distance down to m_floor_pos_y. */
void daCoin_c::update_model_matrix() {
    int in_yoshi_mouth;
    int floorState;

    matrix4_x3_from_rotation_y(&m_common_model1.mat4x3, m_angle.y);
    m_common_model1.mat4x3.t.x = m_pos.x >> 3;
    m_common_model1.mat4x3.t.y = m_pos.y >> 3;
    m_common_model1.mat4x3.t.z = m_pos.z >> 3;
    m_common_model2.mat4x3 = m_common_model1.mat4x3;
    m_shadow_mat = g_identity_matrix4x3;
    m_shadow_mat.t.x = m_pos.x >> 3;
    m_shadow_mat.t.y = m_pos.y >> 3;
    m_shadow_mat.t.z = m_pos.z >> 3;

    in_yoshi_mouth = m_flags & MFLAG_YOSHI_MOUTH_B;
    in_yoshi_mouth = in_yoshi_mouth != 0;
    if (in_yoshi_mouth) return;

    if (((CoinFlagBits*)&m_coin_flags)->active == 0) return;

    if (m_coin_type == COIN_RED) {
        if (m_in_brick_block != 0) return;
    }

    floorState = ((CoinFlagBits*)&m_coin_flags)->floorState;
    if (floorState == FLOOR_DYNAMIC) {
        drop_shadow_rad_height(m_shadow_model, m_shadow_mat, FX32_CONST(80), FX32_CONST(500), COIN_SHADOW_ALPHA);
        m_clip_radius = FX32_CONST(62.5);
        return;
    }
    if (floorState != FLOOR_FIXED) return;

    {
        int depth = m_pos.y - m_floor_pos_y;
        m_clip_radius = (depth + FX32_CONST(80)) >> 3;
        drop_shadow_rad_height(m_shadow_model, m_shadow_mat, FX32_CONST(80), depth + FX32_CONST(40), COIN_SHADOW_ALPHA);
    }
}

/* Blue coin picked up: 5 coins and 0x500 health for the player. */
void daCoin_c::collect_blue_coin(daPly_c *player) {
    m_disappear_timer = 0;
    kill_and_track_in_death_table();
    play_bank3_sound_at_position(NCS_SE_SCT_BLUE_COIN, &m_cam_space_pos);
    give_coins(player->m_player_no, 5);
    player->heal((COIN_BLUE_VALUE * COIN_HEAL_PER_COIN));
}

/* Red coin picked up: plays bank-3 sound 0x11 (0x12 for a swimming player),
 * gives 2 coins and 0x200 health. For a coin with a spawn filter of 1..7 it
 * also counts the red coin, puts up the running total as a score popup and plays
 * sound 0x2f + total. When the eighth is collected it spawns a STAR (0xb2) 120
 * units above the coin's STARBASE and hands that marker over to the star.
 * sm64ds-coop, no lockstep (mods/extra/coop_world/w_star.inc): the coin also
 * goes into the set of the level's red coins taken by every player
 * (coop_wps_red_count, with give_red_coins), whose 8th brings the star
 * everywhere; in a session this one never puts it out (coop_wps_red_n). */
#include "coop.h"
#if COOP_NOLS
extern "C" void coop_wps_red_count(daCoin_c *c, daPly_c *player);
extern "C" int coop_wps_red_n(void);
extern "C" u32 coop_wps_red_shown(void); /* (its number, never past 8: w_star.inc) */
#define COOP_GIVE_RED(c, p) coop_wps_red_count((c), (p))
#define COOP_RED_N() coop_wps_red_n()
#define COOP_RED_SHOWN() coop_wps_red_shown()
#else
#define COOP_GIVE_RED(c, p) give_red_coins((p)->m_player_no, 1)
#define COOP_RED_N() num_red_coins()
#define COOP_RED_SHOWN() num_red_coins()
#endif
void daCoin_c::collect_red_coin(daPly_c *player) {
    FxVec3 pos;
    FxVec3 star_pos;
    FxVec3 popup_pos;
    daStarBase_c *marker;
    daStar_c *star;
    FxVec3 *marker_pos;
    u8 filter;

    m_disappear_timer = 0;
    kill_and_track_in_death_table();
    if (player->m_is_underwater != 0)
        Audio::play_bank3(NCS_SE_SCT_COIN_WATER, m_cam_space_pos);
    else
        Audio::play_bank3(NCS_SE_SCT_COIN_OUTDOOR, m_cam_space_pos);

    filter = m_spawn_filter;
    if (filter != 0 && filter <= 7) {
        COOP_GIVE_RED(this, player);
        pos = m_pos;
        pos.y += FX32_CONST(100);
        popup_pos = pos;
        spawn_number(popup_pos, COOP_RED_SHOWN(), 0, 0, 0);
        sound_play_bank2_2_d(COOP_RED_SHOWN() + NCS_SE_SYS_REDCOIN);
    }

    give_coins(player->m_player_no, 2);
    player->heal((COIN_RED_VALUE * COIN_HEAL_PER_COIN));
    if (COOP_RED_N() != 8) return;
    marker = find_star_marker();
    if (marker == 0) return;
    marker_pos = &marker->m_pos;
    star_pos = *marker_pos;
    star_pos.y += FX32_CONST(120);
    star = (daStar_c *)dActor_c::spawn(
        ACTOR_STAR, m_spawn_filter | COIN_STAR_NO_MARKER_PARAM, star_pos, 0, marker->m_area_id, -1);
    if (star == 0) return;
    if (m_area_id != star->m_area_id)
        star->m_area_id = -1;
    star->add_star_marker();
    star->m_star_flags |= daStar_c::FLAG_COIN_REWARD;
    star->m_marker_id = marker->unique_id;
    marker->m_bits.spawned = 1;
}

/* Yellow coin picked up: same sound choice as the red coin, 1 coin and 0x100
 * health. */
void daCoin_c::collect_yellow_coin(daPly_c *player) {
    m_disappear_timer = 0;
    kill_and_track_in_death_table();
    if (player->m_is_underwater)
        Audio::play_bank3(NCS_SE_SCT_COIN_WATER, m_cam_space_pos);
    else
        Audio::play_bank3(NCS_SE_SCT_COIN_OUTDOOR, m_cam_space_pos);
    give_coins(player->m_player_no, 1);
    player->heal(COIN_HEAL_PER_COIN);
}

/* Hundred-coin star. Takes the daPly_c (give_coins calls it with the player
 * number's entry already counted): unless event bit 0x1f is set, the level is
 * below 0xf and the player's coin total has reached 100, spawns a STAR (0xb2,
 * param 0x20) 300 units above the player, sets the event bit and gives the
 * star a marker. */
void spawn_hundred_coin_star(char *raw) {
    extern signed char g_current_sublevel;

    daPly_c *player = (daPly_c *)raw;
    daStar_c* star;
    struct FxVec3 spawn_pos;
    struct FxVec3* player_pos;
    int y;
    if (Event::get_bit(COIN_EVENT_100_STAR)) return;
    if (sublevel_to_level(g_current_sublevel) >= COURSE_KOOPA1)
        return;
    if (player == 0) return;
    if (coop_hud_coins() < 100)
        return; /* sm64ds-coop: the coins of all players together, the parked ones too: the HUD's (coop_native/title.inc) */
    player_pos = &player->m_pos;
    spawn_pos.x = player_pos->x;
    y = player_pos->y;
    spawn_pos.y = y;
    spawn_pos.z = player_pos->z;
    spawn_pos.y = y + FX32_CONST(300);
    star = (daStar_c*)dActor_c::spawn(ACTOR_STAR, COIN_STAR_100_PARAM, spawn_pos, 0, player->m_area_id, -1);
    if (star == 0) return;
    Event::set_bit(COIN_EVENT_100_STAR);
    star->add_star_marker();
}

/* Collection by the player: if the coin was hit by a player (hit_flags 0x400000)
 * it stops its disappear timer and hands out the reward for its coin type
 * (blue: collect_blue_coin, red: collect_red_coin, else
 * collect_yellow_coin). Returns 1 when it did.
 * sm64ds-coop, no lockstep: our player's touch only, and a shared coin's take
 * first (mods/extra/coop_world/w_take.inc, coop_world_take: with another player
 * near, the first one there has it; its verdict for us takes it through
 * on_turn_into_egg, below). A puppet's touch (its player's HIT played here) takes
 * nothing: that player's take ends our copy. One not shared (born in play, a box's,
 * a Goomba's: coop_world_wid none, coop_world_take's "as retail"): as before, any
 * player's touch, our copy gone at once (its taker's count here: its blob). In Thumb,
 * in this object's room: its one caller is Thumb (mods/extra/coop_actors.cpp,
 * coop_coin_behavior). */
#if COOP_NOLS
#include "game/actor/profile_ids.h"
#include "coop_world.h"
extern "C" int coop_world_take(dActor_c *a);
extern "C" daPly_c *coop_world_player(int aid);
extern "C" short g_num_coins[];
#pragma thumb on
int daCoin_c::check_player_hit() {
    unsigned int player_id = md_cc_c.other_owner;
    daPly_c *player;
    if (player_id == 0 || (player = (daPly_c *)dActor_c::find_with_id(player_id)) == 0 || !(md_cc_c.hit_flags & DCC_PLAYER))
        return 0;
    if (player != g_players[0] ? coop_world_wid(this) != COOP_WID_NONE : !coop_world_take(this))
        return 0;
    if (should_be_killed)
        return 1; /* (the authority's own verdict took it just now: done, as a take) */
    m_disappear_timer = 0;
    if (m_coin_type == COIN_RED)
        collect_red_coin(player);
    else if (m_coin_type == COIN_BLUE)
        collect_blue_coin(player);
    else
        collect_yellow_coin(player);
    return 1;
}
/* The takes' end here, in this overlay (OV002, this object's room: no arena): the core's
 * (w_take.inc's coop_wtake_class) for each take and verdict about a here, aid its taker.
 * 1 if a is a coin, a 1-up or a silver star (done here), 0 for any other object.
 * - Ours (our verdict, or our free take as the authority): the payout as Yoshi's mouth's
 *   (on_turn_into_egg: the coin's sound, count and heal, the 1-up's life; a silver star
 *   collected, even with our player gone from it, unless ours already).
 * - Another's: our copy ends (its death table bit, coop_sync_kill: once let go, in a Yoshi's
 *   mouth or on its tongue), with no sound, heal, life or count here (its taker's console has
 *   them, its blob its count; a silver star: WP-S's TAKEN ends our copy, w_star.inc, its glass
 *   box collected here as there). A coin's
 *   sparkle shows here too, as at its taker's: its disappear timer 0, its end puts it up
 *   (cleanup_resources, PTCL_ITEM_VANISH, effect 210; a placed coin's timer is 210 from its
 *   init, never counted down at rest: none here before, SYNC-FX on BOT-S6 s38, PSS 4J). A red
 *   coin still in its brick here (its taker's hit on the brick not played yet): the brick holds
 *   itself instead, so its break later neither touches the coin gone nor makes coins of its own
 *   (brick_block.cpp: notify_linked_actor, spawn_coins with no linked actor). Any brick linked
 *   to it, with no test of m_in_brick_block: only its brick ever is (link_to_block), and once
 *   broken that one has done with it (notify_linked_actor on itself: nothing). A red coin's
 *   number shows here too (the 1.4's rule: what is seen is the same, but the camera and its
 *   taker's HUD; BOT-S5 s5s TTC 6, at its taker's only): collect_red_coin's, all players'
 *   red coins with this one (its taker's count here comes with its blob, up to 2.5 s on), at
 *   the coin (its taker's: 100 above it; no room here for the vector). Every placed red coin
 *   is of a star's set (spawn filter 1-7: 208, 26 sets of 8): no filter's test. A copy killed
 *   already: nothing. */
void coop_sync_kill(dActor_c *a); /* (coop_native's sync_state.inc, C++) */
extern "C" u32 coop_wps_red_next(void);
extern "C" int coop_take_in(dActor_c *a, int aid) {
    daPly_c *p = coop_world_player(aid);
    dActor_c *b = 0;
    u32 k = a->actor_id_value, c = k - PROFILE_COIN; /* (c: 0-2 a coin, 1 a red one) */
    if (c >= 3u && k != PROFILE_ONEUPKINOKO && k != PROFILE_SILVER_STAR)
        return 0;
    if (a->should_be_killed == 0) {
        if (p == g_players[0]) {
            if (k != PROFILE_SILVER_STAR || ((daStar_c *)a)->m_player == 0)
                a->on_turn_into_egg(*p);
        } else if (k != PROFILE_SILVER_STAR) {
            if (c < 3u)
                ((daCoin_c *)a)->m_disappear_timer = 0;
            if (c == PROFILE_RED_COIN - PROFILE_COIN) {
                a->spawn_number(a->m_pos, coop_wps_red_next(), 0, 0, 0); /* (never past 8: w_star.inc) */
                while ((b = dActor_c::find_with_actor_id(ACTOR_BLOCK_L, b)) != 0)
                    if (((daObjBlockL_c *)b)->m_linked_actor == a)
                        ((daObjBlockL_c *)b)->m_linked_actor = b;
            }
            a->track_in_death_table();
            coop_sync_kill(a);
        } else if ((b = dActor_c::find_with_id(((daStar_c *)a)->m_marker_id)) != 0 && ((daStarBase_c *)b)->m_bits.visible) {
            ((daStarBase_c *)b)->collect(); /* (B 28/12: a silver star's glass box, as at its taker's, check_pickup; its
                                               sparks 300 there alone 0.7 s, Fort 1 in 2J, BOT-NAV on l62) */
        }
    }
    return 1;
}
/* mods/power_star.cpp's check_pickup, its collect call (our player's touch; the same size there): a silver
 * star through the take first. 1 also when the authority's own verdict took it just now (coop_take_in,
 * inside coop_world_take): check_pickup goes on as after its collect (its marker). */
extern "C" int coop_star_collect(daStar_c *s, daPly_c *p) {
    int r;
    if (s->actor_id_value != PROFILE_SILVER_STAR || ((r = coop_world_take(s)) != 0 && s->m_player == 0))
        r = s->collect(p);
    return r;
}
#pragma thumb off
#else
int daCoin_c::check_player_hit() {
    /* sm64ds-coop: any player (both run on every console, in lockstep) */
    unsigned int player_id = md_cc_c.other_owner;
    if (player_id != 0) {
        daPly_c *player = (daPly_c *)dActor_c::find_with_id(player_id);
        if (player != 0) {
            if (md_cc_c.hit_flags & DCC_PLAYER) {
                m_disappear_timer = 0;
                if (m_coin_type == COIN_RED)
                    collect_red_coin(player);
                else if (m_coin_type == COIN_BLUE)
                    collect_blue_coin(player);
                else
                    collect_yellow_coin(player);
                return 1;
            }
        }
    }
    return 0;
}
#endif

/* Follows m_follow_target: copies its position (raised by 0xc8000), and marks
 * the coin for destruction once the disappear timer, counted up here, passes
 * 0x40. */
void daCoin_c::state_follow_target() {
    m_disappear_timer += 1;
    {
        int *target_pos = &m_follow_target->m_pos.x;
        m_pos.x = target_pos[0];
        m_pos.y = target_pos[1];
        m_pos.z = target_pos[2];
    }
    m_pos.y += FX32_CONST(200);
    if (m_disappear_timer < 65)
        return;
    mark_for_destruction();
    m_disappear_timer = 0;
}

/* Handler that launches the coin when the player comes near: with no bounces
 * yet, and the closest player within 1200 units (600 in level 0xb), it takes
 * the player's horizontal speed (clamped to 20..40 units, doubled in level
 * 0xb) as its own, gets an upward speed of 20 units, counts one bounce, enables
 * limited movement and sets the disappear timer to 0x1c2. On any landing on a
 * floor without surface flag 0x20 it plays sound 0x52 and hops (0x19000). */
void daCoin_c::state_launch_near_player() {
    extern signed char g_current_sublevel;

    daPly_c *player;
    int range;
    int speed;

    if (((CoinFlagBits *)&m_coin_flags)->bounces == 0) {
        player = closest_player();
        if (player == 0) return;
        range = (g_current_sublevel == SUBLEVEL_SNOW_SLIDER) ? FX32_CONST(600) : FX32_CONST(1200);
        if (vec3_dist(&m_pos, &player->m_pos) > range)
            return;
        speed = player->m_horz_speed;
        if (speed < FX32_CONST(20)) speed = FX32_CONST(20);
        else if (speed > FX32_CONST(40)) speed = FX32_CONST(40);
        if (g_current_sublevel == SUBLEVEL_SNOW_SLIDER)
            speed <<= 1;
        m_horz_speed = speed;
        m_speed.y = FX32_CONST(20);
        ((CoinFlagBits *)&m_coin_flags)->bounces++;
        m_with_mesh_clsn.set_lim_mov_flag();
        m_disappear_timer = 450;
    }
    if (m_with_mesh_clsn.just_hit_ground()) {
        if (clps_is_water((int *)&m_with_mesh_clsn.get_floor_result()->surface) == 0) {
            Audio::play_bank3(NCS_SE_SCT_COIN_BOUND, m_cam_space_pos);
            m_speed.y = FX32_CONST(25);
        }
    }
    StepProc();
    bounce_off_wall();
}

/* Movement handler: runs the shared tail and wall bounce, and on a landing on a
 * floor without surface flag 0x20 plays sound 0x52 and hops. A coin with no
 * horizontal speed is given 0x13000 and a disappear timer of 0x12c; the hop
 * then heads back toward the closest player if one is within 1200 units, else
 * toward the farthest one. */
void daCoin_c::state_slide_away_from_mario() {
    StepProc();
    bounce_off_wall();
    if (!m_with_mesh_clsn.just_hit_ground()) return;
    if (clps_is_water((int *)&m_with_mesh_clsn.get_floor_result()->surface) != 0)
        return;
    Audio::play_bank3(NCS_SE_SCT_COIN_BOUND, m_cam_space_pos);
    if (m_horz_speed == 0) {
        m_horz_speed = FX32_CONST(19);
        m_disappear_timer = 300;
    } else {
        if (m_horz_speed > FX32_CONST(19)) m_horz_speed = FX32_CONST(19);
    }
    m_speed.y = FX32_CONST(35);
    if (dist_to_c_player() < FX32_CONST(1200)) {
        m_prev_angle.y = horz_angle_to_c_player() + DEG(180);
    } else {
        m_prev_angle.y = horz_angle_to_f_player();
    }
}

/* Tumbling handler for the coins that bounce and slide: bounces off an FL_COIN
 * (0x4f) puzzle manager found through m_puzzle_manager_id once the coin has fallen
 * to its height, and otherwise off the floor. Each bounce bumps the bounce
 * count and scales the vertical speed by an fx32 factor that shrinks with it
 * (2/3, 1/3, then 0x555/0x1000) and halves the horizontal speed. On a sloped
 * floor it accelerates along the surface normal by s_slope_accel_by_floor_class for the
 * floor's class, caps the speed at 0x1c000 and steers toward the slope. The
 * coin settles (BEHAVIOR_RESTING) once its vertical speed is spent. */
void daCoin_c::state_bounce() {
    extern const int s_slope_accel_by_floor_class[];

    FxVec3 normal;
    dBgPi *floor;
    int floorClass;
    int is_fl_coin;
    int bounces;
    int damping;
    CoinFlagBits *bits;
    dActor_c *fl_coin;

    StepProc();
    bounce_off_wall();
    fl_coin = dActor_c::find_with_id(m_puzzle_manager_id);
    if (fl_coin != 0) {
        is_fl_coin = fl_coin->actor_id_value;
        is_fl_coin = is_fl_coin == ACTOR_FL_COIN;
        if (is_fl_coin != 0) {
            if (m_pos.y <= fl_coin->m_pos.y) {
                m_pos.y = fl_coin->m_pos.y;
                Audio::play_bank3(NCS_SE_SCT_COIN_BOUND, m_cam_space_pos);
                bits = (CoinFlagBits *)&m_coin_flags;
                bits->bounces++;
                bounces = ((CoinFlagBits *)&m_coin_flags)->bounces;
                if (bounces < 3u)
                    damping = ((3 - bounces) << 12) / 3;
                else
                    damping = FX32_CONST(0.3333);
                m_speed.y = -m_speed.y * damping / FX32_ONE;
                m_horz_speed >>= 1;
                if (m_speed.y >= -m_vert_accel)
                    return;
                m_speed.y = 0;
                m_horz_speed = 0;
                m_vert_accel = 0;
                m_behavior_type = BEHAVIOR_RESTING;
                return;
            }
        }
    }

    if (m_with_mesh_clsn.is_on_ground() == 0)
        return;

    floor = m_with_mesh_clsn.get_floor_result();
    floorClass = floor->surface.clps.get_floor_class();
    floor->surface.copy_normal_to(normal);

    if (m_with_mesh_clsn.just_hit_ground() != 0) {
        if (clps_is_water((int *)&m_with_mesh_clsn.get_floor_result()->surface) == 0) {
            if (m_disappear_timer > COIN_TIMER_LONG)
                m_disappear_timer = 15;
            Audio::play_bank3(NCS_SE_SCT_COIN_BOUND, m_cam_space_pos);
            bits = (CoinFlagBits *)&m_coin_flags;
            bits->bounces++;
            bounces = ((CoinFlagBits *)&m_coin_flags)->bounces;
            if (bounces < 3u)
                damping = ((3 - bounces) << 12) / 3;
            else
                damping = FX32_CONST(0.3333);
            m_speed.y = -m_speed.y * damping / FX32_ONE;
            m_horz_speed >>= 1;
        }
    }

    if (normal.x != 0 || normal.z != 0) {
        int slide = s_slope_accel_by_floor_class[floorClass];
        m_speed.x += normal.x * slide;
        m_speed.z += normal.z * slide;
        m_horz_speed = vec3_horz_len(&m_speed);
        if (m_horz_speed > FX32_CONST(28)) {
            m_horz_speed = FX32_CONST(28);
            update_pos_with_horz_speed_and_ang();
        }
        m_prev_angle.y = CoreLib::atan2(m_speed.x, m_speed.z);
    }

    if (m_with_mesh_clsn.just_hit_ground() != 0)
        return;
    if (clps_is_water((int *)&m_with_mesh_clsn.get_floor_result()->surface) != 0)
        return;

    if (normal.y != 0) {
        int dot_x = FX_MUL(normal.x, m_speed.x);
        int dot_z = FX_MUL(normal.z, m_speed.z);
        m_speed.y = -(FX_Div(dot_x + dot_z, normal.y) + FX32_CONST(8));
    }

    if ((unsigned)(floorClass - 1) <= 1) {
        m_horz_speed = 0;
    } else {
        m_horz_speed = m_horz_speed * FX32_CONST(0.75) / FX32_ONE;
    }

    if (m_horz_speed >= FX32_CONST(1.0))
        return;
    m_speed.y = 0;
    m_horz_speed = 0;
    m_vert_accel = 0;
    m_behavior_type = BEHAVIOR_RESTING;
}

/* Timer-only handler: counts down the disappear and no-collision timers and
 * kills the coin when the disappear timer reaches 1. */
void daCoin_c::state_rest() {
    dec_if_above0_short(&m_disappear_timer);
    dec_if_above0_byte(&m_no_clsn_timer);
    if (m_disappear_timer == 1)
        kill_and_track_in_death_table();
}

/* Waiting handler for a coin that starts inactive (the blue coins whose spawn
 * filter is under 8). Once event bit m_spawn_filter is set it becomes active,
 * re-enables its collider, rests, and takes its disappear timer from the
 * BC_SWITCH actor (0xa) if there is one, else 0xfa. */
void daCoin_c::run_idle() {
    dActor_c *found;

    link_to_block();
    if (((CoinFlagBits *)&m_coin_flags)->active) return;
    if (Event::get_bit(m_spawn_filter) == 0) return;
    ((CoinFlagBits *)&m_coin_flags)->active = 1;
    m_behavior_type = BEHAVIOR_RESTING;
    md_cc_c.flags &= ~1;
    found = dActor_c::find_with_actor_id(ACTOR_BC_SWITCH, 0);
    if (found) {
        m_disappear_timer = ((daObjBC_Switch_c *)found)->m_coin_timer_seed;
    } else {
        m_disappear_timer = 250;
    }
}

/* Movement handler that stops the coin dead on contact: shared tail, zero
 * horizontal speed on a wall, and on the ground zero vertical speed and
 * gravity, then BEHAVIOR_RESTING. */
void daCoin_c::state_drop() {
    StepProc();
    if (m_with_mesh_clsn.is_on_wall()) m_horz_speed = 0;
    if (m_with_mesh_clsn.is_on_ground()) {
        m_speed.y = 0;
        m_vert_accel = 0;
        m_behavior_type = BEHAVIOR_RESTING;
    }
}

static inline int is_actor_id(dActor_c *actor, int id) {
    return actor->actor_id_value == id;
}

s32 daCoin_c::cleanup_resources()
{
    /* Vtable slot 3. Releases the files this coin's own type loaded, gives up its
     * star-tracking slot, decrements the live-coin count on the FL_COIN puzzle
     * manager that spawned it and, unless it is disappearing on a timer, puts up
     * the collection sparkle a little above itself. */
    extern ModelFileRef g_number_model_file;
    extern SharedFileRef *const s_coin_poly32_model_files[];
    extern SharedFileRef *const s_coin_poly4_model_files[];

    dActor_c *manager;
    if (is_actor_id(this, ACTOR_RED_COIN))
        g_number_model_file.release();
    if (m_coin_type == COIN_BLUE) {
        s_coin_poly32_model_files[m_coin_type]->release();
        s_coin_poly4_model_files[m_coin_type]->release();
    }
    untrack_star(m_track_star_id);
    manager = dActor_c::find_with_id(m_puzzle_manager_id);
    if (manager != 0) {
        if (is_actor_id(manager, ACTOR_FL_COIN)) {
            if (((daObjFl_Coin_c *)manager)->m_live_coin_count != 0) {
                ((daObjFl_Coin_c *)manager)->m_live_coin_count--;
            }
        }
    }
    if (m_disappear_timer != 0) return 1;
    ParticleFx::EffectSystem::new_simple(PTCL_ITEM_VANISH, m_pos.x, m_pos.y + FX32_CONST(40), m_pos.z);
    return 1;
}

int daCoin_c::render()
{
    int flags;
    int in_yoshi_mouth;

    if (!((CoinFlagBits *)&m_coin_flags)->active) return 1;
    flags = m_flags;
    in_yoshi_mouth = (flags & MFLAG_YOSHI_MOUTH_B) != 0;
    if (in_yoshi_mouth) return 1;
    {
        /* blinks while the disappear timer is below 0x2d */
        unsigned short timer = m_disappear_timer;
        if (timer < 45 && (timer & 1))
            return 1;
    }
    if (!(flags & MFLAG_BEYOND_FAR))
        m_common_model1.render(0);
    else
        m_common_model2.render(0);
    return 1;
}

/* Plays the launch sound once, un-binds a blue coin from its area when it
 * appears, handles collection and Yoshi's mouth, then runs the handler
 * selected by m_behavior_type and refreshes the collider.
 * sm64ds-coop: the body is coop_coin_behavior (mods/extra/coop_actors.cpp):
 * the idle placed coin on a short path, the same results; the rest there as
 * it was here (the off-screen collider from the players, coop_coin_mag). */
extern "C" s32 coop_coin_behavior(daCoin_c *c);
asm int daCoin_c::behavior()
{
    b coop_coin_behavior
}

extern void set_star_marker(int i, dActor_c *actor, int marker_type);

s32 daCoin_c::init_resources()
{
    /* Vtable slot 0. m_behavior_type is the low nibble of create_param (9..15 become 1)
     * and selects the physics (launch speed, gravity, terminal velocity), the
     * floor state and the flag bits in m_coin_flags. The actor ID picks the coin
     * type (0x121 red, 0x122 blue, else yellow), which decides the models
     * loaded and whether a red coin claims a star-tracking slot. The rest builds
     * the two models, the shadow cylinder, the actor collider and the mesh
     * collider, then sets the disappear and no-collision timers.
     *
     * Launders kept: the three `m_coin_flags = (m_coin_flags & ~m) | v` stores
     * go through `*(u8 *)((int)&m_coin_flags)`. Spelled as the plain member,
     * each one changes the code (measured per site); the plain `&=`/`|=`
     * sites take the member as is. */

    extern s8 g_current_sublevel;
    extern u8 g_current_star_id;
    extern dActor_c *g_star_markers[12];
    extern u8 g_game_mode;
    extern SharedFileRef *const s_coin_poly32_model_files[];
    extern SharedFileRef *const s_coin_poly4_model_files[];
    extern ModelFileRef g_number_model_file;

    s32 cc_radius;
    s32 cc_height;
    s32 m_behavior_slot;
    s8 slot;
    s32 type;

    m_coin_flags = 0;
    cc_radius = FX32_CONST(100);
    m_behavior_slot = create_param & COIN_BEHAVIOR_MASK;
    m_behavior_type = m_behavior_slot;
    cc_height = FX32_CONST(64);
    m_behavior_slot = m_behavior_type;
    if (m_behavior_slot >= 9) {
        m_behavior_slot = 1;
        m_behavior_type = m_behavior_slot;
    }
    m_behavior_slot = m_behavior_type;
    if (m_behavior_slot == 8) {
        m_speed.y = FX32_CONST(20);
        m_vert_accel = -FX32_CONST(4);
        m_terminal_velocity = -FX32_CONST(55);
        *(u8 *)((int)&m_coin_flags) = (*(u8 *)((int)&m_coin_flags) & ~COIN_FLOOR_STATE_MASK) | (FLOOR_NO_SHADOW << 5);
    } else if (m_behavior_slot != 1 && m_behavior_slot != 7) {
        if (m_behavior_slot != 5) {
            m_speed.y = FX32_CONST(36);
            m_coin_flags |= 2;
        } else {
            u32 flags = create_param;
            if (flags & 8) {
                m_prev_angle.y = (s16)(((flags & COIN_PARAM_ANGLE_MASK) << 8) + DEG(180));
            } else {
                m_prev_angle.y = (s16)((flags & COIN_PARAM_ANGLE_MASK) << 8);
            }
        }
        m_vert_accel = -FX32_CONST(4);
        m_terminal_velocity = -FX32_CONST(55);
        m_coin_flags &= ~COIN_FLOOR_STATE_MASK;
    } else {
        *(u8 *)((int)&m_coin_flags) = (*(u8 *)((int)&m_coin_flags) & ~COIN_FLOOR_STATE_MASK) | (FLOOR_UNPROBED << 5);
        m_floor_pos_y = m_pos.y - FX32_CONST(500);
        if (m_behavior_type == 7) {
            cc_radius = FX32_CONST(50);
            cc_height = FX32_CONST(40);
        }
    }

    m_shadow_mat = g_identity_matrix4x3;

    m_track_star_id = -1;
    m_spawn_filter = COIN_NO_FILTER;

    {
        u16 id;
        int is_red;
        id = actor_id_value;
        is_red = id;
        is_red = (is_red == ACTOR_RED_COIN);
        if (is_red) {
            m_spawn_filter = ((create_param >> 4) & 7);
            dExtSimpleModel_c::load_file(g_number_model_file);
            m_coin_type = COIN_RED;
            if (sublevel_to_level(g_current_sublevel) == COURSE_EX_LUIGI || m_spawn_filter == g_current_star_id) {
                if (get_bit_in_death_table() == 0) {
                    for (slot = 0; slot < 12; slot = (slot + 1)) {
                        if (g_star_markers[slot] == 0) {
                            set_star_marker(slot, this, 4);
                            m_track_star_id = slot;
                            break;
                        }
                    }
                }
            }
        } else {
            int is_blue;
            is_blue = id;
            is_blue = (is_blue == ACTOR_BLUE_COIN);
            if (is_blue) {
                m_spawn_filter = ((create_param >> 4) & 7);
                m_coin_type = COIN_BLUE;
            } else {
                m_coin_type = COIN_YELLOW;
            }
        }
    }

    type = m_coin_type;
    if (type < COIN_BLUE) {
        if (m_common_model1.set_file((BMDFile *)s_coin_poly32_model_files[type]->file_ptr, 1, 1) == 0) {
            return 0;
        }
        if (m_common_model2.set_file((BMDFile *)s_coin_poly4_model_files[m_coin_type]->file_ptr, 1, 1) ==
            0) {
            return 0;
        }
    } else {
        dExtSimpleModel_c::load_file(*s_coin_poly32_model_files[type]);
        dExtSimpleModel_c::load_file(*s_coin_poly4_model_files[m_coin_type]);
        if (m_common_model1.set_file((BMDFile *)s_coin_poly32_model_files[m_coin_type]->file_ptr, 1, 1) ==
            0) {
            return 0;
        }
        if (m_common_model2.set_file((BMDFile *)s_coin_poly4_model_files[m_coin_type]->file_ptr, 1, 1) ==
            0) {
            return 0;
        }
    }

    if (m_shadow_model.init_cylinder() == 0) {
        return 0;
    }

    md_cc_c.init(this, cc_radius, cc_height, (DCC_CHAR_MOVEMENT | DCC_COLLECTABLE), DCC_YOSHI_TONGUE);
    m_with_mesh_clsn.init(this, FX32_CONST(60), FX32_CONST(60), 0, 0);
    m_with_mesh_clsn.set_lim_mov_flag();
    m_with_mesh_clsn.start_detecting_water();

    m_behavior_slot = m_behavior_type;
    if (m_behavior_slot == 8) {
        m_disappear_timer = 45;
        md_cc_c.flags |= 1;
    } else if (m_behavior_slot == 6 && !IsVsMode()) {
        m_disappear_timer = COIN_TIMER_FOREVER;
        md_cc_c.flags |= 1;
    } else {
        m_disappear_timer = 210;
    }

    *(u8 *)((int)&m_coin_flags) = (*(u8 *)((int)&m_coin_flags) & ~1) | 1;

    m_behavior_slot = m_behavior_type;
    if (m_behavior_slot != 1 && m_behavior_slot != 7) {
        if (m_behavior_slot == 5) {
            m_no_clsn_timer = 0;
        } else {
            m_no_clsn_timer = 15;
        }
    } else {
        m_no_clsn_timer = 0;
        if (m_coin_type == COIN_BLUE && (u32)m_spawn_filter < 8) {
            m_coin_flags &= ~1;
            md_cc_c.flags |= 1;
        }
    }

    m_coin_flags &= ~COIN_BOUNCES_MASK;
    m_puzzle_manager_id = 0;
    return 1;
}

void daCoin_c::on_turn_into_egg(daPly_c &player) {
    /* Vtable slot 19. Each path hands the payout to a helper. */
    int coin_type = m_coin_type;

    if (coin_type == COIN_RED) {
        m_pos.y += FX32_CONST(80);
        collect_red_coin(&player);
    } else if (coin_type == COIN_BLUE) {
        collect_blue_coin(&player);
    } else {
        collect_yellow_coin(&player);
    }
}

s32 daCoin_c::on_yoshi_try_eat()
{
    return 4;
}

/* Blue, red and yellow coin factories, in ROM order. */
daCoin_c *da_coin_c_class_init_blue_coin() {
    return new daCoin_c();
}

daCoin_c *da_coin_c_class_init_red_coin() {
    return new daCoin_c();
}

daCoin_c *da_coin_c_class_init_coin() {
    return new daCoin_c();
}

/* The three coin actor profiles. */
extern "C" SpawnInfo<daCoin_c> g_profile_coin = {
    da_coin_c_class_init_coin,
    288, /* behavior_priority */
    154, /* render_priority */
    0x20000002,
    FX32_CONST(40), /* clip_offset_y */
    FX32_CONST(40), /* clip_radius */
    FX32_CONST(4096), /* clip_distance */
    FX32_CONST(3000), /* far_distance */
};

extern "C" SpawnInfo<daCoin_c> g_profile_red_coin = {
    da_coin_c_class_init_red_coin,
    289, /* behavior_priority */
    155, /* render_priority */
    ACTOR_FLAG_SPAWN_IF_DEAD | 0x00000002,
    FX32_CONST(40), /* clip_offset_y */
    FX32_CONST(40), /* clip_radius */
    FX32_CONST(6144), /* clip_distance */
    FX32_CONST(3000), /* far_distance */
};

extern "C" SpawnInfo<daCoin_c> g_profile_blue_coin = {
    da_coin_c_class_init_blue_coin,
    290, /* behavior_priority */
    156, /* render_priority */
    0x00000002,
    FX32_CONST(40), /* clip_offset_y */
    FX32_CONST(40), /* clip_radius */
    FX32_CONST(4096), /* clip_distance */
    FX32_CONST(3000), /* far_distance */
};

/* Per-behavior handler table (indexed by m_behavior_type). */
typedef void (daCoin_c::*coin_handler)();

coin_handler s_coin_states[9] = {
    &daCoin_c::state_drop,        &daCoin_c::run_idle,
    &daCoin_c::state_bounce,      &daCoin_c::state_slide_away_from_mario,
    &daCoin_c::state_rest,        &daCoin_c::state_launch_near_player,
    &daCoin_c::state_bounce,      &daCoin_c::run_idle,
    &daCoin_c::state_follow_target};

/* Initialized data this file is the only complete referrer for. */
extern ModelFileRef g_coin_yellow_poly4_model_file;
extern ModelFileRef g_coin_red_poly4_model_file;
extern ModelFileRef g_coin_blue_poly4_model_file;
extern ModelFileRef g_coin_yellow_poly32_model_file;
extern ModelFileRef g_coin_red_poly32_model_file;
extern ModelFileRef g_coin_blue_poly32_model_file;
extern SharedFileRef *const s_coin_poly4_model_files[3] = {
    &g_coin_yellow_poly4_model_file,
    &g_coin_red_poly4_model_file,
    &g_coin_blue_poly4_model_file,
};
extern SharedFileRef *const s_coin_poly32_model_files[3] = {
    &g_coin_yellow_poly32_model_file,
    &g_coin_red_poly32_model_file,
    &g_coin_blue_poly32_model_file,
};
extern const int s_slope_accel_by_floor_class[6] = {5, 0, 0, 10, 15, 20};
