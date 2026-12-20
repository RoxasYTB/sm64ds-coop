//cpp
/* dMap_c -- the touch-screen minimap actor (ov002). It derives from dBase_c; the class
 * name is the cartridge's RTTI spelling (_ZTS6dMap_c, _ZTI6dMap_c,
 * _ZTV6dMap_c).
 *
 * One translation unit, twelve functions, from ~dMap_c up to dMeter_c's: the
 * destructor pair, the two coordinate helpers fix_thi_painting_room_pos and
 * update_level_specific, the five fBase_c/dBase_c virtuals it overrides
 * (init_resources, cleanup_resources, on_pending_destroy, Render, Behavior), the
 * two minimap-space projection helpers (get_pos_from_minimap_pos,
 * get_pos_on_minimap), and the MAP registry factory d_map_c_class_init at the
 * tail, written as `return new dMap_c();`. This is dMap_c's key-function TU, so the object also
 * carries the class's vtable and RTTI chain; the manifest licenses those
 * against their ROM homes (config/tu_manifest.d/ov002/dMap_c.json).
 *
 * leftovers:
 * - The camera's follow word is m_target_player in dCamera_c.h, a dActor_c *;
 *   this TU reads it as the object the map follows.
 * - The player-list copy keeps an (int) launder on &o->m_pos: the ROM
 *   forms the copy source with `add r, o, #0x5c` plus three offset loads;
 *   a plain `player_pos = o->m_pos` uses [r8,#0x5c] addressing and shortens
 *   Behavior by 4 bytes. The focus copy already goes through a pointer
 *   local, so `&focus->m_pos` needs no launder.
 * - get_pos_from_minimap_pos and get_pos_on_minimap are static fx32 methods.
 */
#include "menu/hud/minimap.h"
#include "game/actor/spawn_params.h"
#include "game/game_decls.h"
#include "base_types.h"
#include "nitro/fx/fx_types.h"
#include "nitro/fx/fx_trigonometry.h"
#include "game/player/player_controls.h"
#include "engine/input/controller_state.h"
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "game/camera/camera.h"
#include "engine/display/fader_brightness.h"
#include "engine/save/save_file.h"
#include "engine/render/sprite_oam.h"
#include "nitro/gx/gx_2d.h"
#include "nitro/gx/gx_display.h"
#include "nitro/gx/gx_vram_load.h"
#include "nitro/gx/gx_background_control.h"
#include "nitro/hw/io_registers.h"
#include "nitro/fx/fx_coprocessor.h"
#include "engine/math/calc.h"
#include "coop.h"

#pragma defer_codegen off
/* Codegen is deferred by default in mwccarm 2004/b56. With it off, .text is
 * emitted in SOURCE order, so this file is written in ascending ROM order.
 * Every member now builds under the default optimisation settings. */

struct Event {
    static int get_bit(unsigned int bit);
};

/* An icon is drawn when it lies within 16 pixels of the 256x192 screen. */
#define ICON_X_VISIBLE(x) ((u16)((x) + 0x10) < 0x120)
#define ICON_Y_VISIBLE(y) ((u16)((y) + 0x10) < 0xe0)

extern "C" {
extern signed char g_current_sublevel;
extern u8 g_current_star_id;
}

extern "C" int sublevel_to_level(int i);
int is_star_collected(int level, int star);
extern "C" {
extern u8 g_level_clear_screen_active;
extern u8 g_game_paused;
extern u8 g_vs_exit_screen_active;
extern u8 g_local_player_id;
extern u8 g_level_clear_step;
extern u8 g_game_mode;
extern daPly_c *g_players[];
extern s8 g_current_minimap_id;
/* Per star-marker slot: the marker type (4 = draw a red-coin icon instead). */
extern u8 g_star_marker_types[];
extern int g_frame_step;
/* Set by the red Bob-omb Buddy's red-coin hint (messages 0x15b..0x15f) until
   that talk ends: type-4 marker slots draw g_mm_red_coin. */
extern u8 g_show_red_coin_markers;
/* Per cap slot: the cap icon is shown on the map (written by CapIconMgr's
   cap_icon_mgr_set_map_icon_shown), and the character it shows (0 M, 1 L, 2 W). */
extern u8 g_map_cap_icon_shown[];
extern u8 g_map_cap_icon_characters[];
extern u8 g_msg_box_open;
extern s32 g_global_timer;
extern dFdBrightness_c *g_scene_fader;
extern dCamera_c *g_camera;
extern u32 g_next_actor_update_mask;
extern u8 g_camera_press_state[];
extern s8 g_next_sublevel;
extern u8 g_game_over_screen_active;
extern u8 g_vs_exiting_course;
extern PadInputState g_controller_inputs[];
extern u8 g_sub_screen_layers;
extern u8 g_map_intro_rotating;
extern u8 g_map_intro_zooming;
extern dActor_c *g_star_markers[12];
extern int g_map_cap_icon_owners[];
extern dActor_c *g_spike_bombs[];
extern dActor_c *g_castle_key_rabbit;
extern void set_sub_bg2_offset(s32 a, s32 b);
}

/* g_game_mode is 0 in the adventure (start_file stores it), 1 in VS and 2 in
   the castle-fall cutscene. This int-returning predicate is what makes the
   ROM materialize 0/1 before testing it. */
static inline int is_game_mode(int mode) {
    return g_game_mode == mode;
}

extern s32 get_minimap_id(dActor_c *actor, s32 arg);
extern s32 get_minimap_scale(s32 idx);
struct MinimapDesc;
extern void update_minimap(MinimapDesc *a, u32 b, u32 c, u32 d, u32 e);
FxVec3 *vec3_div_scalar_in_place(FxVec3 *v, int s);

/* The centre of the 256x192 touch screen, (128, 96) in 20.12 fixed point:
 * the screen point the minimap is drawn around. A file-scope FxVec3 with a
 * non-trivial destructor, so mwcc emits __sinit_d_map.cpp to construct it
 * and register ~FxVec3() (was the handwritten __sinit_ov002_0210804c). */
static FxVec3 s_map_screen_center(0x80000, 0, 0x60000);

/* The complete-object destructor: store this class's vptr and chain to
 * dBase_c's destructor. dMap_c adds no member with a destructor of its own,
 * so the body is empty and the compiler writes the whole thing.
 */
dMap_c::~dMap_c() {}
/* The deleting destructor has no text of its own: the single ~dMap_c() above
 * emits D1, D0 and D2 together, and D0 is D1 plus the inline operator
 * delete. The cartridge keeps D1 and D0 only; the manifest deadstrips D2.
 */

/*
 * Bends a position inside the THI painting room so the minimap draws it in the
 * right place -- the room's real geometry and its map are not the same shape.
 *
 * It only fires on one specific place: level 0x1d, sublevel 5, room 2. Three
 * guards in a row, and any of them failing leaves the position untouched.
 *
 * Two zones, split at p0.z, each anchored on its own reference point and
 * scaled DIFFERENTLY per axis -- the far zone's x scale is even computed from
 * how far past the anchor the point is (`0xc00 - depth/-0x2e60`), so the
 * correction stretches with distance rather than being a fixed factor.
 *
 * No `this`: the ROM keeps r0 (the FxVec3) in r4 and clobbers r1 before any
 * use, so the only incoming pointer is the argument. See include/dMap_c.h.
 */
void dMap_c::fix_thi_painting_room_pos(FxVec3 &v_) {
    struct FxVec3 *v = &v_;
    struct FxVec3 p0, p1, out, out2;

    p0.x = 0xfee30000;
    p0.y = 0;
    p0.z = 0xff564000;
    p1.x = -0x1440000;
    p1.y = 0;
    p1.z = 0xff741000;

    if (sublevel_to_level(g_current_sublevel) != 0x1d)
        return;
    if (g_current_sublevel != 5)
        return;
    if (g_current_minimap_id != 2)
        return;

    if (v->z <= p0.z) {
        int factor;
        vec3_sub(&out, v, &p0);
        factor = 0xc00 - (FX_Div(out.z, 0xffffd1a0) >> 12);
        v->x = p0.x + FX_MUL(out.x, factor);
        v->z = p0.z + FX_MUL(out.z, 0x200);
    } else {
        if (v->x > p1.x)
            return;
        vec3_sub(&out2, v, &p1);
        v->x = p1.x + FX_MUL(out2.x, 0x400);
        v->z = p1.z + FX_MUL(out2.z, 0xe00);
    }
}

/* Per-sublevel touch-ups to the minimap tilemaps. Each tile object is one
 * 32x32 screen block, the blocks stacked downward from just below BG3's
 * character base (init_resources), so a fixed patch position is a negative
 * offset from G2S_GetBG3CharPtr -- the screen base register itself moves
 * with the active minimap. Each case writes rows of consecutive u16 tile
 * numbers, and only when its condition holds (cases 7 and 8 also need
 * g_current_star_id >= 2): a star collected, an event bit, or a bit in
 * g_save_block. */
void dMap_c::update_level_specific() {
    int sublevel = g_current_sublevel;
    switch (sublevel) {
    case 7: {
        u16 *p;
        u16 tile;
        int i;
        if (!is_star_collected(sublevel_to_level(sublevel), 1))
            return;
        if (g_current_star_id < 2)
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x734);
        tile = 0x39c;
        for (i = 0; i < 4; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 8: {
        u16 tile;
        int i;
        u16 *p;
        if (!is_star_collected(sublevel_to_level(sublevel), 1))
            return;
        if (g_current_star_id < 2)
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x6ea);
        tile = 0x35c;
        for (i = 0; i < 6; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 0x12: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.flags1 & 0x204))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x748);
        tile = 0x35d;
        for (i = 0; i < 6; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 1: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.flags2 & 0x80000))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x73a);
        tile = 0x396;
        for (i = 0; i < 4; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p[4] = tile + 4;
            p[5] = tile + 5;
            p[6] = tile + 6;
            p[7] = tile + 7;
            p[8] = tile + 8;
            p[9] = tile + 9;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 4: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.flags2 & 0x80000))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x1ca4);
        tile = 0x38e;
        for (i = 0; i < 4; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p[4] = tile + 4;
            p[5] = tile + 5;
            p[6] = tile + 6;
            p[7] = tile + 7;
            p[8] = tile + 8;
            p[9] = tile + 9;
            p[10] = tile + 10;
            p[11] = tile + 11;
            p[12] = tile + 12;
            p[13] = tile + 13;
            p[14] = tile + 14;
            p[15] = tile + 15;
            p[16] = tile + 16;
            p[17] = tile + 17;
            p += 0x20;
            tile += 0x20;
        }
        break;
    }
    case 0x10: {
        u16 tile;
        int i;
        u16 *p;
        if (!Event::get_bit(0xe))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x736);
        tile = 0x3de;
        for (i = 0; i < 2; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 0x18: {
        u16 tile;
        int i;
        u16 *p;
        if (!Event::get_bit(0xe))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - 0x752);
        tile = 0x3be;
        for (i = 0; i < 3; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p += 0x10;
            tile += 0x20;
        }
        break;
    }
    case 0x19: {
        u16 *p;
        if (!Event::get_bit(0xe))
            return;
        p = (u16 *)((int)G2S_GetBG3CharPtr() - 0x712);
        p[0] = 0x3fe;
        p[1] = 0x3ff;
        break;
    }
    }
}

/* dMap_c::cleanup_resources() (ov002) -- vtable slot 3.
 * Returns VS_FAIL (1); the minimap holds no SharedFileRef/heap resources
 * to release on death. dMap_c : dBase_c : fBase_c.
 */
s32 dMap_c::cleanup_resources() {
    return 1;
}

/* dMap_c::on_pending_destroy() (ov002) -- vtable slot 12.
 * Empty override; the minimap does nothing when marked for destruction.
 */
void dMap_c::on_pending_destroy() {}

static inline int IsVsMode(void) {
    return g_game_mode == 1;
}

int dMap_c::render() {
    u8 flag20c = g_level_clear_screen_active;
    u8 flag2c4 = g_game_paused;
    u8 flag294 = 0;
    int i;
    int j;
    u8 idx = g_local_player_id;

    if ((u8)(flag294 | (flag2c4 | flag20c)) == 0 ||
        !(g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) ||
        (flag20c != 0 && g_level_clear_step < 3)) {
        daPly_c *player = g_players[idx];
        /* sm64ds-coop: co-op uses the VS minimap (every player, coloured per AID). */
        int coop = Coop_IsActive();
        if (coop) {
            Coop_MapPlayerIcon(idx, this->m_player_icon_x[idx], this->m_player_icon_y[idx], 1);
            {
                u16 ang = this->m_angle + ((player->m_angle.y ^ 0xffff) + 0x8001);
                s16 cs = FX_CosIdx((u16)(s16)ang >> 4);
                this->m_arrow_matrix_a = (s16)FX_MUL(cs, this->m_arrow_scale);
                s16 sn = FX_SinIdx((u16)(s16)ang >> 4);
                this->m_arrow_matrix_b = (s16)FX_MUL(sn, this->m_arrow_scale);
                this->m_arrow_matrix_c = -this->m_arrow_matrix_b;
                this->m_arrow_matrix_d = this->m_arrow_matrix_a;
                g_oam::render(1, &g_oam::g_mm_arrow, this->m_player_icon_x[idx], this->m_player_icon_y[idx], -1,
                            2, this->m_arrow_scale, ang);
            }
            {
                for (i = 0, j = 0; i < 4; i++, j += 4) {
                    if (i != idx && g_players[i] != 0) {
                        int y = this->m_player_icon_y[i];
                        if (ICON_Y_VISIBLE(y)) {
                            int x = this->m_player_icon_x[i];
                            if (ICON_X_VISIBLE(x)) {
                                if (g_current_minimap_id == this->m_player_map_i_ds[i]) {
                                    Coop_MapPlayerIcon(i, x, y, 0);
                                }
                            }
                        }
                    }
                }
            }
        } else {
            u16 flicker_timer = player->m_teleport_timer;
            /* While the timer is nonzero the icon is skipped on alternate
             * spans of 10. */
            if (flicker_timer == 0 || ((flicker_timer / 10) & 1) == 0) {
                if (this->m_in_intro_cutscene == 0) {
                    int icon;
                    if (player->has_no_cap() != 0)
                        icon = player->m_character * 4 + 3;
                    else
                        icon = player->param1 + player->m_character * 4;
                    g_oam::render_sub(g_oam::g_mm_player_icons[icon], this->m_player_icon_x[idx],
                                   this->m_player_icon_y[idx], -1, 2);
                }
                if (g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) {
                    u8 s = this->m_arrow_type;
                    if (s != 0) {
                        u16 ang;
                        if (s == 1)
                            ang = (player->m_angle.y ^ 0xffff) + 0x8001;
                        else
                            ang = this->m_angle + ((player->m_angle.y ^ 0xffff) + 0x8001);
                        {
                            s16 cs = FX_CosIdx((u16)(s16)ang >> 4);
                            this->m_arrow_matrix_a = (s16)FX_MUL(cs, this->m_arrow_scale);
                            s16 sn = FX_SinIdx((u16)(s16)ang >> 4);
                            this->m_arrow_matrix_b = (s16)FX_MUL(sn, this->m_arrow_scale);
                            this->m_arrow_matrix_c = -this->m_arrow_matrix_b;
                            this->m_arrow_matrix_d = this->m_arrow_matrix_a;
                            g_oam::render(1, &g_oam::g_mm_arrow, this->m_player_icon_x[idx],
                                        this->m_player_icon_y[idx], -1, 2, this->m_arrow_scale, ang);
                        }
                    }
                }
            }
        }

        {
            u8 *p = g_star_marker_types;
            for (i = 0; i < 12; p++, i++) {
                s8 lvl = this->m_star_map_i_ds[i];
                if (lvl >= 0) {
                    if (*p != 4) {
                        if (g_current_minimap_id == lvl) {
                            this->m_star_icon_anim_frame[i] += g_frame_step;
                            if (this->m_star_icon_anim_frame[i] >= 12)
                                this->m_star_icon_anim_frame[i] = 0;
                            {
                                int flag = 0;
                                u8 k = *p;
                                if (k != 3) {
                                    if (this->m_star_icon_anim_frame[i] % 12 > 4)
                                        flag = 1;
                                }
                                int icon = flag + k * 2;
                                {
                                    int y = this->m_star_icon_y[i];
                                    if (ICON_Y_VISIBLE(y)) {
                                        int x = this->m_star_icon_x[i];
                                        if (ICON_X_VISIBLE(x)) {
                                            g_oam::render_sub(g_oam::g_mm_star_markers[icon], x, y, -1, 2);
                                        }
                                    }
                                }
                            }
                        } else {
                            this->m_star_icon_anim_frame[i] = 0;
                        }
                    } else {
                        if (g_show_red_coin_markers != 0) {
                            g_oam::render(true, &g_oam::g_mm_red_coin, this->m_star_icon_x[i],
                                        this->m_star_icon_y[i], -1, 2, 0);
                        }
                    }
                } else {
                    this->m_star_icon_anim_frame[i] = 0;
                }
            }
        }

        {
            u8 *p1 = g_map_cap_icon_shown;
            u8 *p2 = g_map_cap_icon_characters;
            OamEntry **tbl = g_oam::g_mm_cap_icons; /* coop ROM: no VS mode (Coop_FixLifeIcon points it at the VS icons) */
            for (i = 0; i < 9; i++, p1++, p2++) {
                if (*p1 != 0) {
                    if (g_current_minimap_id == this->m_cap_map_i_ds[i]) {
                        int y = this->m_cap_icon_y[i];
                        if (ICON_Y_VISIBLE(y)) {
                            int x = this->m_cap_icon_x[i];
                            if (ICON_X_VISIBLE(x)) {
                                g_oam::render(true, tbl[*p2], x, y, -1, 2, 0);
                            }
                        }
                    }
                }
            }
        }

        if (!(g_save_block.file.flags1 & 0x40) && (g_save_block.file.flags2 & 0x20000)) {
            this->m_star_key_blink_timer += 1;
            if (this->m_star_key_blink_timer >= 5)
                this->m_star_key_blink_timer = 0;
            if (this->m_star_key_map_id >= 0) {
                if (g_msg_box_open == 0 || !(g_global_timer & 8)) {
                    int sel = this->m_star_key_blink_timer < 2;
                    g_oam::render(true, g_oam::g_mm_star_keys[sel], this->m_star_key_icon_x,
                                this->m_star_key_icon_y, -1, 2, 0);
                }
            }
        }

        for (i = 0; i < 8; i++) {
            if (g_current_minimap_id == this->m_spike_bomb_map_i_ds[i]) {
                int y = this->m_spike_bomb_icon_y[i];
                if (ICON_Y_VISIBLE(y)) {
                    int x = this->m_spike_bomb_icon_x[i];
                    if (ICON_X_VISIBLE(x)) {
                        g_oam::render(true, &g_oam::g_mm_spike_bomb, x, y, -1, 2, 0);
                    }
                }
            }
        }
    }

    return 1;
}

/* One frame of the minimap: pick the map for the focus object, scroll and
 * scale the BG, then project every icon onto the screen.
 */
s32 dMap_c::behavior() {
    dActor_c *focus;
    FxVec3 mini_pos, focus_pos, clamped_world, player_pos, scroll_delta;
    FxVec3 *focus_pos_src;
    daPly_c *player;
    dCamera_c *cam;
    u32 flags_or;
    s32 i;

    cam = g_camera;
    player = g_players[g_local_player_id];
    focus = 0;

    if (g_scene_fader->is_at_start() != 0 && !(g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAGE_ENDING) &&
        g_transition_fader == 0 && g_camera_press_state[g_local_player_id] == 0 &&
        player->get_camera_zoom_state() != 1) {
        u8 touching;

        if (this->m_touch_circle_timer != 0) {
            this->m_touch_circle_timer -= g_frame_step;
        }

        flags_or = g_game_paused | g_level_clear_screen_active;
        if (!(u8)flags_or && g_next_sublevel < 0 && g_game_over_screen_active == 0 && g_vs_exiting_course == 0 &&
            g_msg_box_open == 0 &&
            ((touching = g_controller_inputs[g_active_player_slot].touching) != 0 ||
             this->m_touch_circle_timer != 0)) {
            g_sub_screen_layers |= 4;
            if (touching != 0) {
                this->m_touch_circle_timer = 30;
                set_sub_bg2_offset(256 - g_controller_inputs[g_active_player_slot].tx,
                                128 - g_controller_inputs[g_active_player_slot].ty);
            }
            G2S_SetBlendAlpha(4, 0x28, 4, 0xd);
            if (g_controller_inputs[g_active_player_slot].mode != 2)
                G2S_SetBG2ControlText(GX_BG_SCRSIZE_TEXT_512x256, GX_BG_COLORMODE_16,
                                      GX_BG_SCRBASE_0x9800, GX_BG_CHARBASE_0x00000);
            else
                G2S_SetBG2ControlText(GX_BG_SCRSIZE_TEXT_512x256, GX_BG_COLORMODE_16,
                                      GX_BG_SCRBASE_0xa800, GX_BG_CHARBASE_0x00000);
        } else {
            if (g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) {
                g_sub_screen_layers &= ~4;
                if (!(u8)flags_or) {
                    GXS_SetVisiblePlane(g_sub_screen_layers);
                    G2S_BlendNone();
                }
                this->m_touch_circle_timer = 0;
            }
        }
    } else {
        if ((g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) || g_transition_fader != 0)
            g_sub_screen_layers &= ~4;
    }

    if (cam != 0) {
        if ((sublevel_to_level(g_current_sublevel) == 0x1d && g_current_sublevel != 1 &&
             g_current_sublevel != 0x33 && g_current_sublevel != 3) ||
            sublevel_to_level(g_current_sublevel) == 4 ||
            (sublevel_to_level(g_current_sublevel) == 0x13 && g_current_sublevel == 0x2e) ||
            (is_game_mode(0) && (g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) == 0 &&
             this->m_in_intro_cutscene == 0)) {
            this->m_angle = 0;
        } else if (this->m_in_intro_cutscene != 0) {
            if (g_map_intro_rotating != 0) {
                this->m_angle += 0x40;
                if ((u16)this->m_angle >= 0x8000)
                    g_map_intro_rotating = 0;
            }
        } else if (g_msg_box_open == 0 && !(cam->m_flags & 0xc000) && !(cam->m_flags & 8)) {
            this->m_angle = (cam->m_angle_y & 0xffe0);
        }
        /* The camera's target player is what the map follows. */
        focus = cam->m_target_player;
    }

    if (focus != 0) {
        if (this->m_in_intro_cutscene != 0) {
            if (g_map_intro_zooming != 0) {
                this->m_inv_scale -= 9;
                if (this->m_target_inv_scale > this->m_inv_scale) {
                    this->m_inv_scale = this->m_target_inv_scale;
                    g_map_intro_zooming = 0;
                    g_map_intro_rotating = 1;
                }
            }
        } else if (g_msg_box_open != 0) {
            if (this->m_inv_scale < 0xbb8)
                this->m_inv_scale += 0x1c;
        } else if (this->m_target_inv_scale > this->m_inv_scale) {
            this->m_inv_scale += 0x1c;
            if (this->m_target_inv_scale < this->m_inv_scale)
                this->m_inv_scale = this->m_target_inv_scale;
        } else if (this->m_target_inv_scale < this->m_inv_scale) {
            this->m_inv_scale -= 0x1c;
            if (this->m_target_inv_scale > this->m_inv_scale)
                this->m_inv_scale = this->m_target_inv_scale;
        }

        this->m_current_scale = FX_Div(this->m_scale, this->m_inv_scale);
        {
            fx32 cs = FX_CosIdx((u16)this->m_angle >> 4);
            this->m_bg_matrix_a = FX_MUL(cs, this->m_inv_scale);
        }
        {
            fx32 sn = FX_SinIdx((u16)this->m_angle >> 4);
            this->m_bg_matrix_b = FX_MUL(sn, this->m_inv_scale);
        }
        this->m_bg_matrix_c = -this->m_bg_matrix_b;
        this->m_bg_matrix_d = this->m_bg_matrix_a;
        this->m_map_center_world = this->m_map_origin;
        this->m_map_center_x = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.x, this->m_scale) + 0x800) >> 12);
        this->m_map_center_y = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.z, this->m_scale) + 0x800) >> 12);

        focus_pos_src = &focus->m_pos;
        focus_pos = *focus_pos_src;
        fix_thi_painting_room_pos(focus_pos);
        get_pos_on_minimap(&focus_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                        &mini_pos);
        {
            s32 p = g_local_player_id;
            this->m_player_icon_x[p] = (mini_pos.x + 0x800) >> 12;
            this->m_player_icon_y[p] = (mini_pos.z + 0x800) >> 12;

            /* The small clamp box. Unlike the other three copies of this level test, the ROM
             * branches on `!= 1` here, so the 0x1d arm passes for every sublevel. */
            if ((sublevel_to_level(g_current_sublevel) == 0x1d &&
                 (g_current_sublevel != 1 || (g_current_sublevel != 0x33 && g_current_sublevel != 3))) ||
                (sublevel_to_level(g_current_sublevel) == 0x13 && g_current_sublevel == 0x2e)) {
                if (this->m_player_icon_x[p] < 0x60) {
                    mini_pos.x = 0x60000;
                } else if (this->m_player_icon_x[p] > 0xa0) {
                    mini_pos.x = 0xa0000;
                }
                if (this->m_player_icon_y[p] < 0x40) {
                    mini_pos.z = 0x40000;
                } else if (this->m_player_icon_y[p] > 0x80) {
                    mini_pos.z = 0x80000;
                }
            } else {
                if (this->m_player_icon_x[p] < 0x24) {
                    mini_pos.x = 0x24000;
                } else if (this->m_player_icon_x[p] > 0xdc) {
                    mini_pos.x = 0xdc000;
                }
                if (this->m_player_icon_y[p] < 0x24) {
                    mini_pos.z = 0x24000;
                } else if (this->m_player_icon_y[p] > 0x9c) {
                    mini_pos.z = 0x9c000;
                }
            }
        }

        get_pos_from_minimap_pos(mini_pos, this->m_map_center_world, this->m_current_scale, this->m_angle,
                             clamped_world);
        vec3_sub(&scroll_delta, &focus_pos, &clamped_world);
        VEC_Add(&this->m_map_center_world, &scroll_delta, &this->m_map_center_world);
        this->m_map_center_x = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.x, this->m_scale) + 0x800) >> 12);
        this->m_map_center_y = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.z, this->m_scale) + 0x800) >> 12);

        /* Project each object list onto the map. A missing object gets map id -1. Stars whose
         * kind byte in g_star_marker_types is 4 are the ones Render draws as g_mm_red_coin. */
        for (i = 0; i < 4; i++) {
            daPly_c *o = g_players[i];
            if (o != 0) {
                /* the (int) launder keeps the ROM's precomputed copy source */
                player_pos = *(FxVec3 *)((int)&o->m_pos);
                fix_thi_painting_room_pos(player_pos);
                get_pos_on_minimap(&player_pos, &this->m_map_center_world, this->m_current_scale,
                                this->m_angle, &mini_pos);
                this->m_player_icon_x[i] = (mini_pos.x + 0x800) >> 12;
                this->m_player_icon_y[i] = (mini_pos.z + 0x800) >> 12;
                if (i != g_local_player_id)
                    /* sm64ds-coop: a puppet has no floor info; trust the peer's stage/area. */
                    this->m_player_map_i_ds[i] = !Coop_IsActive() ? get_minimap_id(o, -1)
                        : (Coop_IsPeerInStage(i, (u8)g_current_sublevel, g_players[g_local_player_id]->m_area_id) ? g_current_minimap_id : -1);
                else
                    this->m_player_map_i_ds[i] = get_minimap_id(o, g_current_minimap_id);
            } else {
                this->m_player_map_i_ds[i] = -1;
            }
        }

        for (i = 0; i < 12; i++) {
            dActor_c *o = g_star_markers[i];
            if (o != 0) {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_star_icon_x[i] = (mini_pos.x + 0x800) >> 12;
                this->m_star_icon_y[i] = (mini_pos.z + 0x800) >> 12;
                if (g_star_marker_types[i] != 4)
                    this->m_star_map_i_ds[i] = get_minimap_id(o, -1);
                else
                    this->m_star_map_i_ds[i] = 1;
            } else {
                this->m_star_map_i_ds[i] = -1;
            }
        }

        for (i = 0; i < 9; i++) {
            dActor_c *o = (dActor_c *)g_map_cap_icon_owners[i];
            if (o != 0) {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_cap_icon_x[i] = (mini_pos.x + 0x800) >> 12;
                this->m_cap_icon_y[i] = (mini_pos.z + 0x800) >> 12;
                this->m_cap_map_i_ds[i] = get_minimap_id(o, -1);
            } else {
                this->m_cap_map_i_ds[i] = -1;
            }
        }

        /* The star key: Render blinks it under the same two flag tests. */
        if (!(g_save_block.file.flags1 & 0x40) && (g_save_block.file.flags2 & 0x20000)) {
            dActor_c *o = g_castle_key_rabbit;
            if (o == 0) {
                this->m_star_key_map_id = -1;
            } else {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_star_key_icon_x = (mini_pos.x + 0x800) >> 12;
                this->m_star_key_icon_y = (mini_pos.z + 0x800) >> 12;
                this->m_star_key_map_id = 1;
            }
        }

        for (i = 0; i < 8; i++) {
            dActor_c *o = g_spike_bombs[i];
            if (o != 0) {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_spike_bomb_icon_x[i] = (mini_pos.x + 0x800) >> 12;
                this->m_spike_bomb_icon_y[i] = (mini_pos.z + 0x800) >> 12;
                this->m_spike_bomb_map_i_ds[i] = o->m_area_id;
            } else {
                this->m_spike_bomb_map_i_ds[i] = -1;
            }
        }
    }

    {
        s32 id = get_minimap_id(focus, g_current_minimap_id);
        if (id != g_current_minimap_id && id < 0x10) {
            if (id >= 0) {
                if ((sublevel_to_level(g_current_sublevel) == 0x1d && g_current_sublevel != 1 &&
                     g_current_sublevel != 0x33 && g_current_sublevel != 3) ||
                    sublevel_to_level(g_current_sublevel) == 4 ||
                    (sublevel_to_level(g_current_sublevel) == 0x13 && g_current_sublevel == 0x2e) ||
                    sublevel_to_level(g_current_sublevel) == -1)
                    REG_DB_BG3CNT = ((0x1f - id) << 8) | ((REG_DB_BG3CNT & 0x43) | 0x4010);
                else
                    REG_DB_BG3CNT = ((0x1f - id) << 8) | ((REG_DB_BG3CNT & 0x43) | 0x10);
                g_sub_screen_layers |= DISPLAY_LAYER_BG3;
            } else {
                g_sub_screen_layers &= ~DISPLAY_LAYER_BG3;
            }
            GXS_SetVisiblePlane(g_sub_screen_layers);
            g_current_minimap_id = id;
            this->m_target_inv_scale = get_minimap_scale(id);
        }
    }

    update_minimap((MinimapDesc *)&this->m_bg_matrix_a, this->m_map_center_x, this->m_map_center_y,
                  this->m_map_center_x - 0x80, this->m_map_center_y - 0x60);
    return 1;
}

/* What init_resources loads the map graphics with. */

int get_minimap_tiles_file(void);
extern "C" {
void *load_file(int handle);
void decompress_lz16(void *src, void *dst);
}

extern "C" void deallocate(void *ptr);
int get_minimap_palette_file(void);

int get_level_minimap_scale(void);
extern "C" {
extern u8 g_num_minimap_tile_objs;
extern u16 *g_minimap_tile_objs;
extern s32 g_running_kuppa_script;
}

static inline int is_kuppa_script_running() {
    return g_running_kuppa_script != 0;
}

int dMap_c::init_resources() {
    u16 *p;
    s32 i;

    G2S_SetBG3Priority(2);
    G2S_SetBG3ControlText(GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, GX_BG_SCRBASE_0xf800,
                          GX_BG_CHARBASE_0x10000);
    G2S_BG3Mosaic(0);

    {
        int id1 = get_minimap_tiles_file();
        if (id1 != 0) {
            void *f1 = load_file(id1);
            decompress_lz16(f1, G2S_GetBG3CharPtr());
            deallocate(f1);
        }
    }

    {
        int id2 = get_minimap_palette_file();
        if (id2 != 0) {
            void *f2 = load_file(id2);
            GXS_BeginLoadBGExtPltt();
            GXS_LoadBGExtPltt(f2, 0x6000, 0x200);
            GXS_EndLoadBGExtPltt();
            GXS_LoadBGPltt(f2, 0, 2);
            deallocate(f2);
        }
    }

    p = g_minimap_tile_objs;
    for (i = 0; i < g_num_minimap_tile_objs; i++) {
        if (*p != 0) {
            void *f3 = load_file(*p);
            /* Each tile object fills one 32x32 text screen block,
             * stacked downward from BG3's screen base. */
            decompress_lz16(f3, (char *)G2S_GetBG3ScrPtr() - i * sizeof(u16[32][32]));
            deallocate(f3);
        }
        p++;
    }

    {
        update_level_specific();
    }

    g_current_minimap_id = get_minimap_id(g_players[g_local_player_id], -1);

    if (g_current_minimap_id >= 0) {
        if ((sublevel_to_level(g_current_sublevel) == 0x1d && g_current_sublevel != 1 &&
             g_current_sublevel != 0x33 && g_current_sublevel != 3) ||
            sublevel_to_level(g_current_sublevel) == 4 ||
            (sublevel_to_level(g_current_sublevel) == 0x13 && g_current_sublevel == 0x2e) ||
            sublevel_to_level(g_current_sublevel) == -1) {
            REG_DB_BG3CNT = (((0x1f - g_current_minimap_id) << 8) | ((REG_DB_BG3CNT & 0x43) | 0x4010));
            m_map_width = 256;
            m_map_center_offset = 0x80;

            if (sublevel_to_level(g_current_sublevel) == 4) {
                m_map_origin.x = 0x258000;
                m_map_origin.y = 0;
                m_map_origin.z = 0x64000;
            } else if (sublevel_to_level(g_current_sublevel) == 0x1d && g_current_sublevel != 1 &&
                       g_current_sublevel != 0x33 && g_current_sublevel != 3) {
                m_map_origin.x = -0x2bc000;
                m_map_origin.y = 0;
                m_map_origin.z = -0x2bc000;
            } else {
                sublevel_to_level(g_current_sublevel);
                m_map_origin.x = 0;
                m_map_origin.y = 0;
                m_map_origin.z = 0;
            }
            m_arrow_type = 1;
        } else {
            REG_DB_BG3CNT = (((0x1f - g_current_minimap_id) << 8) | ((REG_DB_BG3CNT & 0x43) | 0x10));
            m_map_width = 128;
            m_map_center_offset = 0x40;
            m_map_origin.x = 0;
            m_map_origin.y = 0;
            m_map_origin.z = 0;
            m_arrow_type = 2;
        }
        g_sub_screen_layers |= DISPLAY_LAYER_BG3;
    } else {
        g_sub_screen_layers &= ~DISPLAY_LAYER_BG3;
    }

    m_target_inv_scale = get_minimap_scale(g_current_minimap_id);

    if (is_game_mode(0) && (g_save_block.file.flags2 & FILE_FLAGS2_INTRO_DONE) == 0 &&
        !is_kuppa_script_running()) {
        m_inv_scale = m_target_inv_scale << 1;
        m_angle = 0;
        m_in_intro_cutscene = 1;
    } else {
        m_inv_scale = m_target_inv_scale;
        m_in_intro_cutscene = 0;
    }

    g_vs_exiting_course = 0;
    m_bg_matrix_a = 0x1000;
    m_bg_matrix_b = 0;
    m_bg_matrix_c = 0;
    m_bg_matrix_d = 0x1000;
    m_arrow_matrix_a = 0x1000;
    m_arrow_matrix_b = 0;
    m_arrow_matrix_c = 0;
    m_arrow_matrix_d = 0x1000;
    m_unused_map_word = 0;
    m_arrow_scale = 0x1000;
    m_unused_word0 = 0;
    m_unused_word1 = 0;
    m_unused_word2 = 0;
    m_unused_word3 = 0;

    m_scale = get_level_minimap_scale();
    m_scale = ((m_map_width) << 12) / (m_scale) / 10;

    return 1;
}

void dMap_c::get_pos_from_minimap_pos(FxVec3 &minimap_pos, FxVec3 &center, fx32 scale, short angle,
                                  FxVec3 &out) {
    FxVec3 offset;
    vec3_sub(&offset, &minimap_pos, &s_map_screen_center);
    vec3_div_scalar_in_place(&offset, scale);
    vec3_rotate_y_and_translate(&out, &center, angle, &offset);
}

void dMap_c::get_pos_on_minimap(FxVec3 *pos, FxVec3 *center, fx32 scale, short angle, FxVec3 *out) {
    FxVec3 offset;
    vec3_sub(&offset, pos, center);
    vec3_mul_scalar_in_place(&offset, scale);
    vec3_rotate_y_and_translate(out, &s_map_screen_center, -angle, &offset);
}

/* Reconstructed source-style name: SM64DS proves dMap_c through RTTI,
 * allocation size, vtable identity, and the MAP registry profile;
 * later EAD lineage supplies class_init. Exact original spelling is not
 * preserved. Historical alias: Minimap_Spawn. It was once labelled
 * the dMap_c constructor, but it takes no `this`: it is the registry factory. */
dMap_c *d_map_c_class_init() {
    return new dMap_c();
}

extern "C" BaseSpawnInfo<dMap_c> g_profile_map = {
    d_map_c_class_init, 0x014f, /* behavior priority */
    0x014f,                   /* render priority */
};

OamEntry *g_oam::g_mm_player_icons[17] = {
    &g_oam::g_mm_mario_icon,       g_oam::g_mm_mario_l_cap_icon,  g_oam::g_mm_mario_w_cap_icon,
    g_oam::g_mm_mario_no_cap_icon, g_oam::g_mm_luigi_m_cap_icon,  &g_oam::g_mm_luigi_icon,
    g_oam::g_mm_luigi_w_cap_icon,  g_oam::g_mm_luigi_no_cap_icon, g_oam::g_mm_wario_m_cap_icon,
    g_oam::g_mm_wario_l_cap_icon,  &g_oam::g_mm_wario_icon,       g_oam::g_mm_wario_no_cap_icon,
    g_oam::g_mm_yoshi_m_cap_icon,  g_oam::g_mm_yoshi_l_cap_icon,  g_oam::g_mm_yoshi_w_cap_icon,
    &g_oam::g_mm_yoshi_icon,       &g_oam::g_mm_luigi_icon,
};
