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
#include "game/stage/area_ids.h"

#define DMAP_BG3CNT_CHAR_BASE 0x10
#define DMAP_BG3CNT_EXT_PLTT  0x4000

#define DMAP_BG3CNT_KEEP      0x43
#define DMAP_BG_PLTT_BYTES       0x200
#define DMAP_CIRCLE_BLEND_EV2    13

#define DMAP_SMALL_BOX_LEFT   96
#define DMAP_SMALL_BOX_RIGHT  160
#define DMAP_SMALL_BOX_TOP    64
#define DMAP_SMALL_BOX_BOTTOM 128
#define DMAP_BOX_LEFT         36
#define DMAP_BOX_RIGHT        220
#define DMAP_BOX_TOP          36
#define DMAP_BOX_BOTTOM       156
#define DMAP_ZOOM_STEP        28
#define DMAP_MSGBOX_INV_SCALE 0xbb8
#define DMAP_EVENT_WATER_GONE 0xe
#define DMAP_MAP_SCREEN_BASE_BLOCKS 0x1f
#define DMAP_BATTAN_KING_BACK 0x734
#define DMAP_BATTAN_KING_TILE 0x39c
#define DMAP_KAIZOKU_IRIE_BACK 0x6ea
#define DMAP_KAIZOKU_IRIE_TILE 0x35c
#define DMAP_WATER_LAND_BACK 0x748
#define DMAP_WATER_LAND_TILE 0x35d
#define DMAP_MAIN_CASTLE_BACK 0x73a
#define DMAP_MAIN_CASTLE_TILE 0x396
#define DMAP_CASTLE_B1_BACK 0x1ca4
#define DMAP_CASTLE_B1_TILE 0x38e
#define DMAP_DESERT_LAND_BACK 0x736
#define DMAP_DESERT_LAND_TILE 0x3de
#define DMAP_TIBI_DEKA_D_BACK 0x752
#define DMAP_TIBI_DEKA_D_TILE 0x3be
#define DMAP_TIBI_DEKA_T_BACK 0x712
#define DMAP_PATCH_ROW_ENTRIES   16
#define DMAP_B1_PATCH_ROW_ENTRIES 32
#define DMAP_TILE_SHEET_ROW      32
#define DMAP_THI_FAR_Z_SCALE FX32_CONST(0.125)
#define DMAP_THI_NEAR_X_SCALE FX32_CONST(0.25)
#define DMAP_THI_NEAR_Z_SCALE FX32_CONST(0.875)
#define DMAP_BG_EXT_PLTT_SLOT3   0x6000
#define DMAP_BIG_MAP_WIDTH       256
#define DMAP_SMALL_MAP_WIDTH     128
#define DMAP_PLANEMASK_BACKDROP  0x20

#pragma defer_codegen off
/* Codegen is deferred by default in mwccarm 2004/b56. With it off, .text is
 * emitted in SOURCE order, so this file is written in ascending ROM order.
 * Every member now builds under the default optimisation settings. */

struct Event {
    static int get_bit(unsigned int bit);
};

/* An icon is drawn when it lies within 16 pixels of the 256x192 screen. */
#define ICON_X_VISIBLE(x) ((u16)((x) + 16) < 288)
#define ICON_Y_VISIBLE(y) ((u16)((y) + 16) < 224)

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
static FxVec3 s_map_screen_center(FX32_CONST(128), 0, FX32_CONST(96));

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
    struct FxVec3 p0, p1, far_offset, near_offset;

    p0.x = -FX32_CONST(4560);
    p0.y = 0;
    p0.z = -FX32_CONST(2716);
    p1.x = -FX32_CONST(5184);
    p1.y = 0;
    p1.z = -FX32_CONST(2239);

    if (sublevel_to_level(g_current_sublevel) != COURSE_CASTLE)
        return;
    if (g_current_sublevel != 5)
        return;
    if (g_current_minimap_id != 2)
        return;

    if (v->z <= p0.z) {
        int factor;
        vec3_sub(&far_offset, v, &p0);
        factor = FX32_CONST(0.75) - (FX_Div(far_offset.z, -11872) >> 12);
        v->x = p0.x + FX_MUL(far_offset.x, factor);
        v->z = p0.z + FX_MUL(far_offset.z, DMAP_THI_FAR_Z_SCALE);
    } else {
        if (v->x > p1.x)
            return;
        vec3_sub(&near_offset, v, &p1);
        v->x = p1.x + FX_MUL(near_offset.x, DMAP_THI_NEAR_X_SCALE);
        v->z = p1.z + FX_MUL(near_offset.z, DMAP_THI_NEAR_Z_SCALE);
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
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_BATTAN_KING_BACK);
        tile = DMAP_BATTAN_KING_TILE;
        for (i = 0; i < 4; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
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
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_KAIZOKU_IRIE_BACK);
        tile = DMAP_KAIZOKU_IRIE_TILE;
        for (i = 0; i < 6; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p[3] = tile + 3;
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case SUBLEVEL_WATER_LAND: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.file_flags & 0x204))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_WATER_LAND_BACK);
        tile = DMAP_WATER_LAND_TILE;
        for (i = 0; i < 6; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p[2] = tile + 2;
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case 1: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.event_flags & FILE_EVENT_BASEMENT_WATER_DRAINED))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_MAIN_CASTLE_BACK);
        tile = DMAP_MAIN_CASTLE_TILE;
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
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case 4: {
        u16 tile;
        int i;
        u16 *p;
        if (!(g_save_block.file.event_flags & FILE_EVENT_BASEMENT_WATER_DRAINED))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_CASTLE_B1_BACK);
        tile = DMAP_CASTLE_B1_TILE;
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
            p += DMAP_B1_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case SUBLEVEL_DESERT_LAND: {
        u16 tile;
        int i;
        u16 *p;
        if (!Event::get_bit(DMAP_EVENT_WATER_GONE))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_DESERT_LAND_BACK);
        tile = DMAP_DESERT_LAND_TILE;
        for (i = 0; i < 2; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case SUBLEVEL_TIBI_DEKA_D: {
        u16 tile;
        int i;
        u16 *p;
        if (!Event::get_bit(DMAP_EVENT_WATER_GONE))
            return;
        p = (u16 *)((char *)G2S_GetBG3CharPtr() - DMAP_TIBI_DEKA_D_BACK);
        tile = DMAP_TIBI_DEKA_D_TILE;
        for (i = 0; i < 3; i++) {
            p[0] = tile;
            p[1] = tile + 1;
            p += DMAP_PATCH_ROW_ENTRIES;
            tile += DMAP_TILE_SHEET_ROW;
        }
        break;
    }
    case SUBLEVEL_TIBI_DEKA_T: {
        u16 *p;
        if (!Event::get_bit(DMAP_EVENT_WATER_GONE))
            return;
        p = (u16 *)((int)G2S_GetBG3CharPtr() - DMAP_TIBI_DEKA_T_BACK);
        p[0] = 1022;
        p[1] = 1023;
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
    u8 level_clear_active = g_level_clear_screen_active;
    u8 paused = g_game_paused;
    u8 vs_exit_active = 0;
    int i;
    int j;
    u8 idx = g_local_player_id;

    if ((u8)(vs_exit_active | (paused | level_clear_active)) == 0 ||
        !(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) ||
        (level_clear_active != 0 && g_level_clear_step < 3)) {
        daPly_c *player = g_players[idx];
        /* sm64ds-coop: co-op uses the VS minimap (every player, coloured per AID). */
        int coop = coop_is_active();
        if (coop) {
            if (this->m_in_intro_cutscene == 0) /* (as retail's: none in the opening's first part) */
                coop_map_player_icon(idx, this->m_player_icon_x[idx], this->m_player_icon_y[idx], 1);
            if (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) { /* (as retail's: the arrow once in control) */
                u16 ang = this->m_angle + ((player->m_angle.y ^ 0xffff) + 32769);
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
                                    coop_map_player_icon(i, x, y, 0);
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
                        icon = player->create_param + player->m_character * 4;
                    g_oam::render_sub(g_oam::g_mm_player_icons[icon], this->m_player_icon_x[idx],
                                   this->m_player_icon_y[idx], -1, 2);
                }
                if (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) {
                    u8 s = this->m_arrow_type;
                    if (s != 0) {
                        u16 ang;
                        if (s == 1)
                            ang = (player->m_angle.y ^ 0xffff) + 32769;
                        else
                            ang = this->m_angle + ((player->m_angle.y ^ 0xffff) + 32769);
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
            u8 *shown = g_map_cap_icon_shown;
            u8 *character = g_map_cap_icon_characters;
            OamEntry **tbl = g_oam::g_mm_cap_icons; /* coop ROM: no VS mode (coop_fix_life_icon points it at the VS icons) */
            for (i = 0; i < 9; i++, shown++, character++) {
                if (*shown != 0) {
                    if (g_current_minimap_id == this->m_cap_map_i_ds[i]) {
                        int y = this->m_cap_icon_y[i];
                        if (ICON_Y_VISIBLE(y)) {
                            int x = this->m_cap_icon_x[i];
                            if (ICON_X_VISIBLE(x)) {
                                g_oam::render(true, tbl[*character], x, y, -1, 2, 0);
                            }
                        }
                    }
                }
            }
        }

        if (!(g_save_block.file.file_flags & FILE_FLAG_RABBIT_7_KEY_TAKEN) && (g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE)) {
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
            G2S_SetBlendAlpha(4, (GX_PLANEMASK_BG3 | DMAP_PLANEMASK_BACKDROP), 4, DMAP_CIRCLE_BLEND_EV2);
            if (g_controller_inputs[g_active_player_slot].mode != 2)
                G2S_SetBG2ControlText(GX_BG_SCRSIZE_TEXT_512x256, GX_BG_COLORMODE_16,
                                      GX_BG_SCRBASE_0x9800, GX_BG_CHARBASE_0x00000);
            else
                G2S_SetBG2ControlText(GX_BG_SCRSIZE_TEXT_512x256, GX_BG_COLORMODE_16,
                                      GX_BG_SCRBASE_0xa800, GX_BG_CHARBASE_0x00000);
        } else {
            if (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) {
                g_sub_screen_layers &= ~4;
                if (!(u8)flags_or) {
                    GXS_SetVisiblePlane(g_sub_screen_layers);
                    G2S_BlendNone();
                }
                this->m_touch_circle_timer = 0;
            }
        }
    } else {
        if ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) || g_transition_fader != 0)
            g_sub_screen_layers &= ~4;
    }

    if (cam != 0) {
        if ((sublevel_to_level(g_current_sublevel) == COURSE_CASTLE && g_current_sublevel != 1 &&
             g_current_sublevel != SUBLEVEL_VS_MAIN && g_current_sublevel != 3) ||
            sublevel_to_level(g_current_sublevel) == 4 ||
            (sublevel_to_level(g_current_sublevel) == COURSE_EX_LUIGI && g_current_sublevel == SUBLEVEL_EX_L_MAP) ||
            (is_game_mode(0) && (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 &&
             this->m_in_intro_cutscene == 0)) {
            this->m_angle = 0;
        } else if (this->m_in_intro_cutscene != 0) {
            if (g_map_intro_rotating != 0) {
                this->m_angle += DEG(0.3515625);
                if ((u16)this->m_angle >= DEG(180))
                    g_map_intro_rotating = 0;
            }
        } else if (g_msg_box_open == 0 && !(cam->m_flags & (CAMERA_FLAG_TALK_RESTORE | CAMERA_FLAG_TALK_SAVED)) && !(cam->m_flags & 8)) {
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
            if (this->m_inv_scale < DMAP_MSGBOX_INV_SCALE)
                this->m_inv_scale += DMAP_ZOOM_STEP;
        } else if (this->m_target_inv_scale > this->m_inv_scale) {
            this->m_inv_scale += DMAP_ZOOM_STEP;
            if (this->m_target_inv_scale < this->m_inv_scale)
                this->m_inv_scale = this->m_target_inv_scale;
        } else if (this->m_target_inv_scale < this->m_inv_scale) {
            this->m_inv_scale -= DMAP_ZOOM_STEP;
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
                            ((FX_MUL(this->m_map_center_world.x, this->m_scale) + FX32_CONST(0.5)) >> 12);
        this->m_map_center_y = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.z, this->m_scale) + FX32_CONST(0.5)) >> 12);

        focus_pos_src = &focus->m_pos;
        focus_pos = *focus_pos_src;
        fix_thi_painting_room_pos(focus_pos);
        get_pos_on_minimap(&focus_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                        &mini_pos);
        {
            s32 p = g_local_player_id;
            this->m_player_icon_x[p] = (mini_pos.x + FX32_CONST(0.5)) >> 12;
            this->m_player_icon_y[p] = (mini_pos.z + FX32_CONST(0.5)) >> 12;

            /* The small clamp box. Unlike the other three copies of this level test, the ROM
             * branches on `!= 1` here, so the 0x1d arm passes for every sublevel. */
            if ((sublevel_to_level(g_current_sublevel) == COURSE_CASTLE &&
                 (g_current_sublevel != 1 || (g_current_sublevel != SUBLEVEL_VS_MAIN && g_current_sublevel != 3))) ||
                (sublevel_to_level(g_current_sublevel) == COURSE_EX_LUIGI && g_current_sublevel == SUBLEVEL_EX_L_MAP)) {
                if (this->m_player_icon_x[p] < DMAP_SMALL_BOX_LEFT) {
                    mini_pos.x = FX32_CONST(DMAP_SMALL_BOX_LEFT);
                } else if (this->m_player_icon_x[p] > DMAP_SMALL_BOX_RIGHT) {
                    mini_pos.x = FX32_CONST(DMAP_SMALL_BOX_RIGHT);
                }
                if (this->m_player_icon_y[p] < DMAP_SMALL_BOX_TOP) {
                    mini_pos.z = FX32_CONST(DMAP_SMALL_BOX_TOP);
                } else if (this->m_player_icon_y[p] > DMAP_SMALL_BOX_BOTTOM) {
                    mini_pos.z = FX32_CONST(DMAP_SMALL_BOX_BOTTOM);
                }
            } else {
                if (this->m_player_icon_x[p] < DMAP_BOX_LEFT) {
                    mini_pos.x = FX32_CONST(DMAP_BOX_LEFT);
                } else if (this->m_player_icon_x[p] > DMAP_BOX_RIGHT) {
                    mini_pos.x = FX32_CONST(DMAP_BOX_RIGHT);
                }
                if (this->m_player_icon_y[p] < DMAP_BOX_TOP) {
                    mini_pos.z = FX32_CONST(DMAP_BOX_TOP);
                } else if (this->m_player_icon_y[p] > DMAP_BOX_BOTTOM) {
                    mini_pos.z = FX32_CONST(DMAP_BOX_BOTTOM);
                }
            }
        }

        get_pos_from_minimap_pos(mini_pos, this->m_map_center_world, this->m_current_scale, this->m_angle,
                             clamped_world);
        vec3_sub(&scroll_delta, &focus_pos, &clamped_world);
        VEC_Add(&this->m_map_center_world, &scroll_delta, &this->m_map_center_world);
        this->m_map_center_x = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.x, this->m_scale) + FX32_CONST(0.5)) >> 12);
        this->m_map_center_y = this->m_map_center_offset +
                            ((FX_MUL(this->m_map_center_world.z, this->m_scale) + FX32_CONST(0.5)) >> 12);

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
                this->m_player_icon_x[i] = (mini_pos.x + FX32_CONST(0.5)) >> 12;
                this->m_player_icon_y[i] = (mini_pos.z + FX32_CONST(0.5)) >> 12;
                if (i != g_local_player_id)
                    /* sm64ds-coop: a puppet has no floor info; trust the peer's stage/area. */
                    this->m_player_map_i_ds[i] = !coop_is_active() ? get_minimap_id(o, -1)
                        : (coop_is_peer_in_stage(i, (u8)g_current_sublevel, g_players[g_local_player_id]->m_area_id) ? g_current_minimap_id : -1);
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
                this->m_star_icon_x[i] = (mini_pos.x + FX32_CONST(0.5)) >> 12;
                this->m_star_icon_y[i] = (mini_pos.z + FX32_CONST(0.5)) >> 12;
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
                this->m_cap_icon_x[i] = (mini_pos.x + FX32_CONST(0.5)) >> 12;
                this->m_cap_icon_y[i] = (mini_pos.z + FX32_CONST(0.5)) >> 12;
                this->m_cap_map_i_ds[i] = get_minimap_id(o, -1);
            } else {
                this->m_cap_map_i_ds[i] = -1;
            }
        }

        /* The star key: Render blinks it under the same two flag tests. */
        if (!(g_save_block.file.file_flags & FILE_FLAG_RABBIT_7_KEY_TAKEN) && (g_save_block.file.event_flags & FILE_EVENT_LAKITU_TALK_DONE)) {
            dActor_c *o = g_castle_key_rabbit;
            if (o == 0) {
                this->m_star_key_map_id = -1;
            } else {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_star_key_icon_x = (mini_pos.x + FX32_CONST(0.5)) >> 12;
                this->m_star_key_icon_y = (mini_pos.z + FX32_CONST(0.5)) >> 12;
                this->m_star_key_map_id = 1;
            }
        }

        for (i = 0; i < 8; i++) {
            dActor_c *o = g_spike_bombs[i];
            if (o != 0) {
                get_pos_on_minimap(&o->m_pos, &this->m_map_center_world, this->m_current_scale, this->m_angle,
                                &mini_pos);
                this->m_spike_bomb_icon_x[i] = (mini_pos.x + FX32_CONST(0.5)) >> 12;
                this->m_spike_bomb_icon_y[i] = (mini_pos.z + FX32_CONST(0.5)) >> 12;
                this->m_spike_bomb_map_i_ds[i] = o->m_area_id;
            } else {
                this->m_spike_bomb_map_i_ds[i] = -1;
            }
        }
    }

    {
        s32 id = get_minimap_id(focus, g_current_minimap_id);
        if (id != g_current_minimap_id && id < 16) {
            if (id >= 0) {
                if ((sublevel_to_level(g_current_sublevel) == COURSE_CASTLE && g_current_sublevel != 1 &&
                     g_current_sublevel != SUBLEVEL_VS_MAIN && g_current_sublevel != 3) ||
                    sublevel_to_level(g_current_sublevel) == 4 ||
                    (sublevel_to_level(g_current_sublevel) == COURSE_EX_LUIGI && g_current_sublevel == SUBLEVEL_EX_L_MAP) ||
                    sublevel_to_level(g_current_sublevel) == -1)
                    REG_DB_BG3CNT = ((DMAP_MAP_SCREEN_BASE_BLOCKS - id) << 8) | ((REG_DB_BG3CNT & DMAP_BG3CNT_KEEP) | (DMAP_BG3CNT_EXT_PLTT | DMAP_BG3CNT_CHAR_BASE));
                else
                    REG_DB_BG3CNT = ((DMAP_MAP_SCREEN_BASE_BLOCKS - id) << 8) | ((REG_DB_BG3CNT & DMAP_BG3CNT_KEEP) | DMAP_BG3CNT_CHAR_BASE);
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
                  this->m_map_center_x - 128, this->m_map_center_y - 96);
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
            GXS_LoadBGExtPltt(f2, DMAP_BG_EXT_PLTT_SLOT3, DMAP_BG_PLTT_BYTES);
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
        if ((sublevel_to_level(g_current_sublevel) == COURSE_CASTLE && g_current_sublevel != 1 &&
             g_current_sublevel != SUBLEVEL_VS_MAIN && g_current_sublevel != 3) ||
            sublevel_to_level(g_current_sublevel) == 4 ||
            (sublevel_to_level(g_current_sublevel) == COURSE_EX_LUIGI && g_current_sublevel == SUBLEVEL_EX_L_MAP) ||
            sublevel_to_level(g_current_sublevel) == -1) {
            REG_DB_BG3CNT = (((DMAP_MAP_SCREEN_BASE_BLOCKS - g_current_minimap_id) << 8) | ((REG_DB_BG3CNT & DMAP_BG3CNT_KEEP) | (DMAP_BG3CNT_EXT_PLTT | DMAP_BG3CNT_CHAR_BASE)));
            m_map_width = 256;
            m_map_center_offset = (DMAP_BIG_MAP_WIDTH / 2);

            if (sublevel_to_level(g_current_sublevel) == 4) {
                m_map_origin.x = FX32_CONST(600);
                m_map_origin.y = 0;
                m_map_origin.z = FX32_CONST(100);
            } else if (sublevel_to_level(g_current_sublevel) == COURSE_CASTLE && g_current_sublevel != 1 &&
                       g_current_sublevel != SUBLEVEL_VS_MAIN && g_current_sublevel != 3) {
                m_map_origin.x = -FX32_CONST(700);
                m_map_origin.y = 0;
                m_map_origin.z = -FX32_CONST(700);
            } else {
                sublevel_to_level(g_current_sublevel);
                m_map_origin.x = 0;
                m_map_origin.y = 0;
                m_map_origin.z = 0;
            }
            m_arrow_type = 1;
        } else {
            REG_DB_BG3CNT = (((DMAP_MAP_SCREEN_BASE_BLOCKS - g_current_minimap_id) << 8) | ((REG_DB_BG3CNT & DMAP_BG3CNT_KEEP) | DMAP_BG3CNT_CHAR_BASE));
            m_map_width = 128;
            m_map_center_offset = (DMAP_SMALL_MAP_WIDTH / 2);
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

    if (is_game_mode(0) && (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0 &&
        !is_kuppa_script_running()) {
        m_inv_scale = m_target_inv_scale << 1;
        m_angle = 0;
        m_in_intro_cutscene = 1;
    } else {
        m_inv_scale = m_target_inv_scale;
        m_in_intro_cutscene = 0;
    }

    g_vs_exiting_course = 0;
    m_bg_matrix_a = FX32_ONE;
    m_bg_matrix_b = 0;
    m_bg_matrix_c = 0;
    m_bg_matrix_d = FX32_ONE;
    m_arrow_matrix_a = FX32_ONE;
    m_arrow_matrix_b = 0;
    m_arrow_matrix_c = 0;
    m_arrow_matrix_d = FX32_ONE;
    m_unused_map_word = 0;
    m_arrow_scale = FX32_CONST(1.0);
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
    d_map_c_class_init, 335, /* behavior priority */
    335,                   /* render priority */
};

OamEntry *g_oam::g_mm_player_icons[17] = {
    &g_oam::g_mm_mario_icon,       g_oam::g_mm_mario_l_cap_icon,  g_oam::g_mm_mario_w_cap_icon,
    g_oam::g_mm_mario_no_cap_icon, g_oam::g_mm_luigi_m_cap_icon,  &g_oam::g_mm_luigi_icon,
    g_oam::g_mm_luigi_w_cap_icon,  g_oam::g_mm_luigi_no_cap_icon, g_oam::g_mm_wario_m_cap_icon,
    g_oam::g_mm_wario_l_cap_icon,  &g_oam::g_mm_wario_icon,       g_oam::g_mm_wario_no_cap_icon,
    g_oam::g_mm_yoshi_m_cap_icon,  g_oam::g_mm_yoshi_l_cap_icon,  g_oam::g_mm_yoshi_w_cap_icon,
    &g_oam::g_mm_yoshi_icon,       &g_oam::g_mm_luigi_icon,
};
