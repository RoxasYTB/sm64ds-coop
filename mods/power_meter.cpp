//cpp
/* dMeter_c -- the in-game HUD (METER), ov002.
 *
 * One translation unit, twenty functions, the way the cartridge's own build
 * had it: nineteen members, which replaced nineteen one-function shards, plus
 * the METER registry factory. The members' bodies are
 * unchanged apart from spelling: the four members include/dMeter_c.h did not
 * declare are now real methods rather than hand-mangled extern "C" free
 * functions, the offset casts that reached this object's fields are now the
 * field names, and the destructor is inline in the header.
 *
 * dMeter_c derives from dBase_c, and the cartridge says so itself: the
 * __si_class_type_info record _ZTI8dMeter_c points its name
 * word at _ZTS8dMeter_c (the ten bytes "8dMeter_c" and a NUL) and
 * its base word, which is _ZTI7dBase_c. So the class name is
 * the ROM's own, not a coinage. _ZTV8dMeter_c is an eighteen-slot table, the
 * fBase_c shape dBase_c passes down unchanged, and six of those slots plus both
 * destructor variants resolve into this range.
 *
 * THIS TU OWNS THE CLASS VTABLE. The destructor is inline in the class body, so
 * the key function is init_resources -- the first virtual this class declares out
 * of line -- and that anchors _ZTV8dMeter_c (its ov002 storage, 8 bytes before
 * the public address point) here, together with the typeinfo and type-name
 * records it drags in for the whole ancestor chain (dMeter_c, dBase_c, fBase_c).
 * None of that data lies inside this entry's licensed .text range, and it could
 * not be licensed as one interval even if it were: the cartridge puts four
 * unnamed sprite tables between this class's typeinfo pair and the
 * vtable storage, and g_profile_meter immediately below the pair.
 * So dsd keeps supplying the cartridge's own bytes and production isolation
 * discards the emitted duplicates; the manifest's compiler_only_output block
 * licenses each one at its measured ROM home.
 *
 * Inlining the destructor is also what puts D1 and D0 in cartridge order.
 * Written out of line, mwcc emits the synthesized D0 ahead of the written D1 and
 * the licensed .text is no longer ROM-ascending; inlining additionally deletes
 * the homeless D2 that no module gives a symbol to.
 *
 * The registry factory d_meter_c_class_init closes the
 * unit, written as `return new dMeter_c();`. dMap_c's translation unit ends
 * immediately below; src/game/stages/LevelObjects.cpp starts
 * immediately above.
 *
 * FUNCTION ORDER IS THE REVERSE OF THE ROM'S -- mwccarm 2004/b56 emits one
 * .text section per function in reverse source order, so the highest-address ROM
 * function is written first. Do not reorder.
 *
 * leftovers:
 * - The HUD globals are data_ names: symbols.txt has no recovered name for them.
 * - init_resources keeps one launder: the `u16 *` pun on m_vs_timer in the
 *   g_current_sublevel == 0x2B branch (a plain member store emits different code).
 * - g_game_mode is CURRENT_GAMEMODE (symbols/verified.tsv); mode 1 is the one
 *   dMap_c draws its VS icons for.
 */

#include "game/stage/area_ids.h"
#include "nitro/pad/pad_key_masks.h"

#define METER_RED_COIN_STEP    11
#define METER_SCREEN_PLTT_SIZE 0xE0
#define METER_CAM_S_ROW_Y      173
#define METER_CAM_ZOOM_ROW_Y_DUAL 133

#define METER_TWO_DIGITS_MAX   99
#define METER_ICON_Y           10
#define METER_ICON_WIDTH       16
#define METER_LIFE_DIGITS_X    24
#define METER_ICON_ROW_X       16
#define METER_RED_COIN_Y_LOWERED 28
#define METER_SILVER_STAR_STEP 17
#define METER_LIFE_X           16
#define METER_STAR_X           240
#define METER_STAR_OFFSCREEN_X 288
#define METER_HEALTH_X         128
#define METER_HEALTH_Y_RESTING 25
#define METER_HEALTH_Y_HIT     57
#define METER_VS_TICK_FRAMES   180
#define METER_VS_WARNING_PALETTE 11
#define METER_VS_TIMER_Y_START 10
#define METER_VS_TIMER_Y_SLIDE_END 48
#define METER_VS_TIMER_Y_FINAL 56
#define METER_VS_CAPTION_X     132
#define METER_VS_TENS_X        116
#define METER_VS_ONES_X        132
#define METER_VS_SINGLE_DIGIT_X 124
#define METER_VS_TIME_UP_X     128
#define METER_ICON_BANK_OFFSET 0x2000
#define METER_CMN_PLTT_SIZE    0x120
#define METER_CAM_L_LEFT_X     25
#define METER_CAM_L_RIGHT_X    191
#define METER_CAM_R_LEFT_X     65
#define METER_CAM_R_RIGHT_X    231
#define METER_CAM_ROW_Y        165
#define ASSET_D_2D_CMN_ICON_E_NCL_BIN        0xa00a
#define ASSET_D_2D_UPR_ICON_E_NCG_BIN        0xa00e
#define ASSET_D_2D_CMN_ICON_F_NCL_BIN        0xa40a
#define ASSET_D_2D_UPR_ICON_F_NCG_BIN        0xa40e
#define ASSET_D_2D_CMN_ICON_G_NCL_BIN        0xa80a
#define ASSET_D_2D_UPR_ICON_G_NCG_BIN        0xa80e
#define ASSET_D_2D_CMN_ICON_I_NCL_BIN        0xac0a
#define ASSET_D_2D_UPR_ICON_I_NCG_BIN        0xac0e
#define ASSET_D_2D_CMN_ICON_S_NCL_BIN        0xb00a
#define ASSET_D_2D_UPR_ICON_S_NCG_BIN        0xb00e

/* Runtime asset handles resolved through the overlay 0 file table. */
enum DMeterCAssetId {
    ASSET_D_2D_BTM_ICON_NCG_BIN = 0x0229,
    ASSET_D_2D_BTM_ICON_NCL_BIN = 0x022a,
    ASSET_D_2D_CMN_ICON_E_NCG_BIN = 0x0269,
    ASSET_D_2D_CMN_ICON_F_NCG_BIN = 0x026a,
    ASSET_D_2D_CMN_ICON_G_NCG_BIN = 0x026c,
    ASSET_D_2D_CMN_ICON_I_NCG_BIN = 0x026e,
    ASSET_D_2D_CMN_ICON_S_NCG_BIN = 0x0270,
    ASSET_D_2D_UPR_ICON_P_NCL_BIN = 0x980f
};

#include "coop.h"
#include "menu/message/message_screen.h"
#include "menu/hud/power_meter.h"
#include "engine/render/sprite_oam.h"
#include "nitro/gx/gx_vram_load.h"
#include "game/stage/course_timer.h"
#include "game/game_decls.h"
#include "engine/display/fader_brightness.h"
#include "base_types.h"
#include "game/player/player_decls.h"
#include "game/player/player_actor.h"
#include "game/camera/camera.h"
#include "game/stage/stage_scene.h"
#include "game/player/player_controls.h"
#include "engine/save/save_file.h"
#include "engine/input/controller_state.h"
#include "audio/sound_player.h"
#include "game/actor/spawn_params.h"
#include "game/stage/stage_events.h"
#include "nitro/gx/gx_background_control.h"
#include "engine/link/wireless_session.h"

/* The declarations below are the union of what the nineteen shards declared
 * locally, minus everything a shared header already supplies. What is left is
 * the sprite layer and a handful of globals the tree has not named yet; each
 * entry says why it cannot come from a shared header. */

struct OamEntry;
struct Mat2x2;

extern "C" {
/* render_time_timer draws g_race_timer only while this is set. The writers
   start that timer with it: daPly_c on surface type 15 and the Koopa the
   Quick race (daRNk_c). init_resources clears it. */
extern unsigned char g_show_race_timer;
extern CourseTimer g_race_timer;
extern unsigned char g_local_player_id;
extern unsigned char g_meter_counter_slide_state;
extern signed char g_num_lives;
struct OamEntry;
extern daPly_c *g_players[];
extern u8 g_zoom_button_active_timer;
extern dCamera_c *g_camera;
extern PadInputState g_controller_inputs[];
extern int g_frame_step;
extern u32 g_next_actor_update_mask;
extern u8 g_msg_box_open;
extern signed char g_num_stage_stars[];
extern unsigned char g_game_mode;
extern unsigned char g_prev_return_state;
extern unsigned char g_new_star_collected;
extern unsigned char g_level_clear_step;
extern int g_global_timer;
extern signed char g_num_red_coins[];
extern signed char g_current_sublevel;
extern int sublevel_to_level(int i);
extern unsigned char g_game_paused;
extern unsigned char g_level_clear_screen_active;
extern unsigned char g_vs_exit_screen_active;
extern unsigned char g_game_over_screen_active;
extern int get_owner_language(void);

extern unsigned char g_vs_countdown_number;
extern unsigned short g_vs_timer_tick_timer;
extern unsigned char g_sub_screen_layers;
extern unsigned char g_meter_shown_health;
extern unsigned char g_show_touch_screen_arrows;
extern dFdBrightness_c *g_scene_fader;
void *load_file(int handle);
void decompress_lz16(void *src, void *dst);
void deallocate(void *handle);
}
signed char num_red_coins(void); /* sm64ds-coop: C++ names (d_s_stage_methods) */
short num_coins(void);
extern "C" int coop_hud_coins(void); /* sm64ds-coop: num_coins() with the coins parked between two sessions (coop_native/title.inc) */
extern "C" int coop_hud_stars(void); /* sm64ds-coop: num_vs_stars_obtained() with the silver stars parked between two sessions (coop_native/title.inc) */
extern unsigned char count_stars(void);

/* Mode 1 is versus mode. This int-returning predicate is what makes the ROM
   materialize 0/1 before testing it. */
static inline int IsVsMode(void) {
    return g_game_mode == 1;
}

/* 0 on the off frames of the blink after a new star is collected
   (g_global_timer is FRAME_TIMER).
   Flattening the nested ifs into one && chain changes the ROM's code. */
static inline int star_count_visible(void) {
    if (g_new_star_collected != 0) {
        if (g_level_clear_step == 3 && (g_global_timer & 0x18) == 0)
            return 0;
        return 1;
    }
    return 1;
}

/* ROM ordinal 19 -- d_meter_c_class_init, size 0x3c.
 * Reconstructed source-style name: SM64DS proves dMeter_c through RTTI,
 * allocation size, vtable identity, and the METER registry profile;
 * later EAD lineage supplies class_init. Exact original spelling is not
 * preserved. Historical alias: HUD_Spawn. It was once labelled
 * the dMeter_c constructor, but it takes no `this`: it is the registry factory. */
dMeter_c *d_meter_c_class_init() {
    return new dMeter_c();
}

extern "C" BaseSpawnInfo<dMeter_c> g_profile_meter = {
    d_meter_c_class_init, 334, /* behavior priority */
    334,                     /* render priority */
};

/* Place values calculate_digits divides by. Volatile so each iteration reloads
   the divisor instead of folding it across the division call. */
extern "C" volatile unsigned short g_meter_decimal_divisors[4] = {100, 10, 1, 0};

OamEntry *g_oam::g_health_meters[9] = {
    &g_oam::g_health_meter_0, &g_oam::g_health_meter_1, &g_oam::g_health_meter_2,
    &g_oam::g_health_meter_3, &g_oam::g_health_meter_4, &g_oam::g_health_meter_5,
    &g_oam::g_health_meter_6, &g_oam::g_health_meter_7, &g_oam::g_health_meter_8,
};

extern "C" {
extern OamEntry g_health_meter_es0;
extern OamEntry g_health_meter_es1;
extern OamEntry g_health_meter_es2;
extern OamEntry g_health_meter_es3;
extern OamEntry g_health_meter_es4;
extern OamEntry g_health_meter_es5;
extern OamEntry g_health_meter_es6;
extern OamEntry g_health_meter_es7;
extern OamEntry g_health_meter_es8;
extern OamEntry g_health_meter_fr_it0;
extern OamEntry g_health_meter_fr_it1;
extern OamEntry g_health_meter_fr_it2;
extern OamEntry g_health_meter_fr_it3;
extern OamEntry g_health_meter_fr_it4;
extern OamEntry g_health_meter_fr_it5;
extern OamEntry g_health_meter_fr_it6;
extern OamEntry g_health_meter_fr_it7;
extern OamEntry g_health_meter_fr_it8;
}

OamEntry *g_oam::g_health_meters_es[9] = {
    &g_health_meter_es0, &g_health_meter_es1, &g_health_meter_es2,
    &g_health_meter_es3, &g_health_meter_es4, &g_health_meter_es5,
    &g_health_meter_es6, &g_health_meter_es7, &g_health_meter_es8,
};

OamEntry *g_oam::g_health_meters_fr_it[9] = {
    &g_health_meter_fr_it0, &g_health_meter_fr_it1, &g_health_meter_fr_it2,
    &g_health_meter_fr_it3, &g_health_meter_fr_it4, &g_health_meter_fr_it5,
    &g_health_meter_fr_it6, &g_health_meter_fr_it7, &g_health_meter_fr_it8,
};

/* Palette-bank offsets indexed by the health shown. */
extern "C" int g_health_meter_palette_offsets[9] = {
    GX_RGB(16, 1, 0), GX_RGB(16, 1, 0), GX_RGB(16, 1, 0), GX_RGB(0, 1, 0), GX_RGB(0, 1, 0), GX_RGB(16, 0, 0), GX_RGB(16, 0, 0), 0, 0,
};

extern "C" short g_health_meter_palettes[64] = {
    GX_RGB(31, 21, 11), GX_RGB(17, 15, 10), GX_RGB(4, 4, 10), GX_RGB(3, 6, 15), GX_RGB(1, 6, 24), GX_RGB(1, 7, 27), GX_RGB(2, 10, 22), GX_RGB(1, 8, 31), GX_RGB(1, 11, 27), GX_RGB(1, 11, 31), GX_RGB(1, 13, 30),
    GX_RGB(1, 16, 31), GX_RGB(1, 19, 31), GX_RGB(1, 22, 31), GX_RGB(5, 31, 31), GX_RGB(12, 31, 31), GX_RGB(31, 21, 11), GX_RGB(10, 13, 10), GX_RGB(1, 7, 1), GX_RGB(1, 8, 1), GX_RGB(1, 10, 1), GX_RGB(2, 13, 2),
    GX_RGB(3, 17, 3), GX_RGB(1, 20, 1), GX_RGB(4, 21, 2), GX_RGB(1, 23, 1), GX_RGB(2, 25, 2), GX_RGB(1, 27, 1), GX_RGB(1, 29, 1), GX_RGB(1, 30, 1), GX_RGB(1, 31, 1), GX_RGB(7, 28, 6), GX_RGB(31, 21, 11),
    GX_RGB(13, 11, 7), GX_RGB(4, 3, 1), GX_RGB(5, 4, 1), GX_RGB(6, 5, 1), GX_RGB(7, 6, 1), GX_RGB(9, 7, 1), GX_RGB(10, 9, 1), GX_RGB(13, 11, 2), GX_RGB(17, 14, 3), GX_RGB(22, 21, 3), GX_RGB(25, 25, 2),
    GX_RGB(28, 28, 2), GX_RGB(29, 29, 1), GX_RGB(30, 30, 1), GX_RGB(31, 31, 1), GX_RGB(31, 21, 11), GX_RGB(12, 11, 9), GX_RGB(3, 1, 1), GX_RGB(5, 1, 1), GX_RGB(6, 1, 1), GX_RGB(6, 1, 2), GX_RGB(8, 1, 1),
    GX_RGB(10, 1, 2), GX_RGB(13, 1, 1), GX_RGB(13, 2, 2), GX_RGB(18, 1, 1), GX_RGB(21, 4, 4), GX_RGB(27, 1, 1), GX_RGB(27, 4, 5), GX_RGB(31, 5, 5), GX_RGB(31, 6, 6),
};

/* ROM ordinal 18 -- dMeter_c::init_resources(), size 0x750 */
int dMeter_c::init_resources() {
    /* sm64ds-coop: VS mode removed; co-op loads the VS bottom-screen icon set. */
    {
        void *h;
        if (get_owner_language() == 5)
            h = load_file(ASSET_D_2D_CMN_ICON_S_NCG_BIN);
        else if (get_owner_language() == 4)
            h = load_file(ASSET_D_2D_CMN_ICON_I_NCG_BIN);
        else if (get_owner_language() == 3)
            h = load_file(ASSET_D_2D_CMN_ICON_G_NCG_BIN);
        else if (get_owner_language() == 2)
            h = load_file(ASSET_D_2D_CMN_ICON_F_NCG_BIN);
        else
            h = load_file(ASSET_D_2D_CMN_ICON_E_NCG_BIN);
        decompress_lz16(h, G2_GetOBJCharPtr());
        decompress_lz16(h, G2S_GetOBJCharPtr());
        deallocate(h);
        if (get_owner_language() == 5)
            h = load_file(ASSET_D_2D_UPR_ICON_S_NCG_BIN);
        else if (get_owner_language() == 4)
            h = load_file(ASSET_D_2D_UPR_ICON_I_NCG_BIN);
        else if (get_owner_language() == 3)
            h = load_file(ASSET_D_2D_UPR_ICON_G_NCG_BIN);
        else if (get_owner_language() == 2)
            h = load_file(ASSET_D_2D_UPR_ICON_F_NCG_BIN);
        else
            h = load_file(ASSET_D_2D_UPR_ICON_E_NCG_BIN);
        decompress_lz16(h, (u8 *)G2_GetOBJCharPtr() + METER_ICON_BANK_OFFSET);
        deallocate(h);
        h = load_file(coop_is_active() ? 32768 : ASSET_D_2D_BTM_ICON_NCG_BIN);
        decompress_lz16(h, (u8 *)G2S_GetOBJCharPtr() + METER_ICON_BANK_OFFSET);
        deallocate(h);
        if (get_owner_language() == 5)
            h = load_file(ASSET_D_2D_CMN_ICON_S_NCL_BIN);
        else if (get_owner_language() == 4)
            h = load_file(ASSET_D_2D_CMN_ICON_I_NCL_BIN);
        else if (get_owner_language() == 3)
            h = load_file(ASSET_D_2D_CMN_ICON_G_NCL_BIN);
        else if (get_owner_language() == 2)
            h = load_file(ASSET_D_2D_CMN_ICON_F_NCL_BIN);
        else
            h = load_file(ASSET_D_2D_CMN_ICON_E_NCL_BIN);
        GX_LoadOBJPltt(h, 0, METER_CMN_PLTT_SIZE);
        GXS_LoadOBJPltt(h, 0, METER_CMN_PLTT_SIZE);
        deallocate(h);
        h = load_file(ASSET_D_2D_UPR_ICON_P_NCL_BIN);
        GX_LoadOBJPltt(h, METER_CMN_PLTT_SIZE, METER_SCREEN_PLTT_SIZE);
        deallocate(h);
        h = load_file(coop_is_active() ? 32769 : ASSET_D_2D_BTM_ICON_NCL_BIN);
        GXS_LoadOBJPltt(h, METER_CMN_PLTT_SIZE, METER_SCREEN_PLTT_SIZE);
        deallocate(h);
        if (coop_is_active())
            coop_fix_life_icon_heads();
    }

    m_unused_vs_count = 0;
    m_unused_vs_tick_timer = METER_VS_TICK_FRAMES;
    m_vs_timer_y = METER_VS_TIMER_Y_START;
    if (IsVsMode()) {
        if (g_current_sublevel == SUBLEVEL_VS_MAIN)
            m_vs_timer = 30;
        else if (g_current_sublevel == SUBLEVEL_VS_ISLAND)
            /* Kept (#821, measured 2026-11-16 against ov002,
               0x750). The ROM keeps three separate 30-stores (strheq,
               strheq, strhne) after cmp #0x33 and cmp #0x2b.
                 plain `m_vs_timer = 30` here: 0x740, -4 words (this arm
                   merges with the else).
                 30u here or in the else, `30 * 1`, `(u16)30`, braces,
                   `else if (true)`: 0x740.
                 one unconditional store: 0x6fc. switch: 0x75c.
                 u16 local holding 30: 0x738. `!IsVsMode()` first: 0x73c.
                 (#821 r20) `30L`, `(s16)30` or `(u8)30` here, or `30L` in
                   the else: 0x740. `m_vs_timer = m_vs_timer = 30` matches but
                   is the same trick spelled another way.
               The arms most likely stored different values in another
               build. Nothing in this ROM says what they were. The `u16 *` pun is
               what keeps the stores apart; a `volatile` qualifier on it
               changes nothing. */
            /* Kept (#821 r76): no block-copy or type lever (r72-r75) applies to this scalar pin;
               the measurements above stand.
               Kept (#821 r80): getter tried -> a setter on this arm, the else arm or all
               three lets the stores merge, 0x740 of 0x750. */
            *(u16 *)&m_vs_timer = 30;
        else
            m_vs_timer = 30;
    } else {
        m_vs_timer = 30;
    }

    g_vs_timer_tick_timer = 180;
    g_show_race_timer = 0;
    g_meter_shown_health = g_players[g_local_player_id]->get_health();
    if (g_meter_shown_health == 8) {
        m_health_meter_y = -24;
        m_unused_health_flag = 0;
        m_health_meter_state = 0;
    } else {
        m_health_meter_y = 24;
        m_health_meter_state = 1;
    }

    /* Nine pixels per digit of count_stars(). */
    int star_digits_width = 0;
    if (!IsVsMode()) {
        int n = count_stars();
        if (n > METER_TWO_DIGITS_MAX)
            star_digits_width = 27;
        else if (n > 9)
            star_digits_width = 18;
        else
            star_digits_width = 9;
    }

    if (IsVsMode()) {
        g_meter_counter_slide_state = 0;
        m_life_count_x = METER_LIFE_X;
        m_star_count_x = METER_STAR_X;
        m_star_count_slide_in = 0;
    } else if (!(g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE)) {
        g_meter_counter_slide_state = 6;
        m_life_count_x = -58;
        m_star_count_x = (s16)(star_digits_width + METER_STAR_OFFSCREEN_X);
        m_star_count_slide_in = 1;
    } else if (g_prev_return_state == 2) {
        g_meter_counter_slide_state = 1;
        m_life_count_x = -58;
        m_star_count_x = METER_STAR_X;
        m_star_count_slide_in = 0;
    } else if (g_prev_return_state == 1) {
        g_meter_counter_slide_state = 2;
        m_life_count_x = -58;
        m_star_count_x = (s16)(star_digits_width + METER_STAR_OFFSCREEN_X);
        m_star_count_slide_in = 0;
    } else {
        g_meter_counter_slide_state = 0;
        m_life_count_x = METER_LIFE_X;
        m_star_count_x = METER_STAR_X;
        m_star_count_slide_in = 0;
    }

    clear_link_errors();
    return 1;
}

/* ROM ordinal 17 -- dMeter_c::behavior(), 0x020fd7a4, size 0x260 */
/* sm64ds-coop lobby: while no host is linked, hold a guest's game under a
   message box that the buttons cannot close (g_msg_saving skips
   Message::refresh_frame; g_msg_auto_close_timer = 0 never times out) and freeze the actors
   (update mask bit 31, which update_window clears when the box closes). The
   box closes itself once packets flow again, and reopens on a disconnect.
   coop_tick runs here too, so the link keeps going while the player is
   frozen. */
extern "C" {
extern u8 g_msg_saving;
extern u8 g_msg_closing;
extern u8 g_msg_auto_close_timer;
extern s16 g_current_msg_id;
extern u8 g_game_paused;
void coop_error_host_lost(void);
}
static inline void coop_lobby_step(void) {
    int ours;
    if (!coop_is_active())
        return;
    coop_tick_outside();
    ours = g_msg_box_open != 0 && g_current_msg_id == COOP_MSG_GUEST; /* (a host never opens its box: 1.3.8) */
    if (coop_peer_linked()) {
        if (ours && g_msg_closing == 0)
            g_msg_closing = 1;
        return;
    }
    if (ours) {
        coop_error_host_lost(); /* the host gone: the error screen, A the title (coop_error.cpp, issue #8) */
        g_next_actor_update_mask |= ACTOR_UPDATE_MASK_MESSAGE;
        return;
    }
    if (g_msg_box_open != 0 || g_game_paused != 0 || g_next_actor_update_mask != 0 ||
        g_players[g_local_player_id] == 0 || g_scene_fader->is_at_start() == 0 ||
        (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0)
        return;
    if (coop_is_host())
        return; /* (1.3.8: a host stays open, alone or not) */
    DialogMessage::open_message(COOP_MSG_GUEST);
    g_msg_saving = 1;
    g_msg_auto_close_timer = 0;
    g_next_actor_update_mask |= ACTOR_UPDATE_MASK_MESSAGE;
}

int dMeter_c::behavior() {
    int vs;

    coop_lobby_step();

    /* vs is computed only once the first test passes and is reused below. */
    if (g_scene_fader->is_at_start() == 0 ||
        ((vs = IsVsMode()) == 0 && (g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) == 0))
        return 1;
    if (vs != 0) {
        update_vs_timer();
    } else {
        int flags;
        int n;

        update_health_meter();
        n = count_stars();
        flags = 0;
        if (n > METER_TWO_DIGITS_MAX)
            n = 27;
        else if (n > 9)
            n = 18;
        else
            n = 9;

        switch (g_meter_counter_slide_state) {
        case 2:
            g_meter_counter_slide_state = 3;
            break;
        case 3:
            if (m_life_count_x >= METER_LIFE_X) {
                m_life_count_x = METER_LIFE_X;
                flags = 1;
            } else {
                m_life_count_x += 4;
            }
            if (g_prev_return_state == 1) {
                if (m_star_count_x <= METER_STAR_X) {
                    m_star_count_x = METER_STAR_X;
                    flags |= 2;
                } else {
                    m_star_count_x -= 4;
                }
            } else {
                flags |= 2;
            }
            if (flags == 3)
                g_meter_counter_slide_state = 4;
            break;
        case 5:
            if (m_health_meter_hold_timer == 0) {
                if (m_life_count_x < -56) {
                    flags = 1;
                } else {
                    m_life_count_x -= 4;
                }
                if (g_prev_return_state == 1) {
                    if (m_star_count_x <= n + METER_STAR_OFFSCREEN_X) {
                        m_star_count_x += 4;
                    } else {
                        flags |= 2;
                    }
                } else {
                    flags |= 2;
                }
                if (flags == 3)
                    g_meter_counter_slide_state = 6;
            }
            break;
        case 6:
            if (m_life_count_x >= METER_LIFE_X) {
                m_life_count_x = METER_LIFE_X;
                flags = 1;
            } else {
                m_life_count_x += 4;
            }
            if (g_prev_return_state == 1 || m_star_count_slide_in != 0) {
                if (m_star_count_x <= METER_STAR_X) {
                    m_star_count_x = METER_STAR_X;
                    flags |= 2;
                } else {
                    m_star_count_x -= 4;
                }
            } else {
                flags |= 2;
            }
            if (flags == 3) {
                g_meter_counter_slide_state = 0;
                m_star_count_slide_in = 0;
            }
            break;
        }
    }
    return 1;
}

/* ROM ordinal 16 -- dMeter_c::render(), size 0x1c4 */
int dMeter_c::render() {
    if (IsVsMode()) {
        if (g_vs_msg_box_open == 0) {
            if (((g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) == 0) {
                render_vs_timer();
                render_star_count();
                render_coin_count();
                render_camera_buttons();
            } else {
                if (g_game_over_screen_active != 0) {
                    render_vs_timer();
                }
            }
        }
    } else if ((g_save_block.file.event_flags & FILE_EVENT_INTRO_DONE) != 0) {
        unsigned char v = g_level_clear_screen_active;
        if (((g_game_paused | v | g_vs_exit_screen_active) & U8_MAX) == 0) {
            render_health_meter();
            if (Event::get_bit(EVENT_COLLECTING_STAR) == 0) {
                render_coin_count();
                render_red_coins();
                render_silver_stars();
                render_time_timer();
            }
            if (g_show_touch_screen_arrows != 0) {
                dScStage_c::render_bouncing_arrows();
            }
        } else {
            if (v != 0) {
                render_life_count();
                render_star_count();
            }
        }
        unsigned char v2 = g_level_clear_screen_active;
        if (((g_game_paused | v2 | g_vs_exit_screen_active) & U8_MAX) == 0 ||
            (v2 != 0 && g_level_clear_step < 3)) {
            render_star_count();
            render_camera_buttons();
            render_life_count();
        }
    }
    return 1;
}

/* ROM ordinal 15 -- dMeter_c::on_pending_destroy(), size 0x4 */
/* dMeter_c::on_pending_destroy() (ov002) -- vtable slot 12.
 * Empty override; the dMeter_c does nothing when marked for destruction.
 */
void dMeter_c::on_pending_destroy() {}

/* ROM ordinal 14 -- dMeter_c::cleanup_resources(), size 0x8 */
/* dMeter_c::cleanup_resources() (ov002) -- vtable slot 3.
 * Returns VS_FAIL (1); the dMeter_c holds no SharedFileRef/heap resources to
 * release on death. dMeter_c : dBase_c : fBase_c.
 */
s32 dMeter_c::cleanup_resources() {
    return 1;
}

/* ROM ordinal 13 -- dMeter_c::update_health_meter(), size 0x3bc */
void dMeter_c::update_health_meter() {
    int chr = g_local_player_id;
    daPly_c *player = g_players[chr];
    unsigned int health = (g_player_health[chr] >> 8) & U8_MAX;
    if ((unsigned char)(g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) != 0)
        return;
    if (m_health_meter_hold_timer != 0)
        m_health_meter_hold_timer -= g_frame_step;
    if (m_health_tick_timer != 0)
        m_health_tick_timer -= g_frame_step;
    if (Event::get_bit(EVENT_COLLECTING_STAR)) {
        unsigned char s = m_health_meter_state;
        if (s != 0) {
            if (s < 5)
                m_health_meter_state = 5;
        }
    }
    switch (m_health_meter_state) {
    case 0:
        if (player->m_is_underwater != 0) {
            m_health_meter_y = METER_HEALTH_Y_HIT;
            m_health_meter_state = 1;
            return;
        }
        if (g_meter_shown_health <= health)
            return;
        m_health_meter_y = METER_HEALTH_Y_HIT;
        g_meter_shown_health--;
        m_health_tick_timer = 30;
        m_health_meter_hold_timer = 90;
        m_health_meter_state = 1;
        return;
    case 1:
        if (m_health_meter_hold_timer == 0) {
            if (m_health_meter_y != METER_HEALTH_Y_RESTING) {
                m_health_meter_y -= 4;
                if (m_health_meter_y <= METER_HEALTH_Y_RESTING)
                    m_health_meter_y = METER_HEALTH_Y_RESTING;
            }
        }
        if (m_health_tick_timer != 0)
            return;
        {
            unsigned char cur = g_meter_shown_health;
            if (cur < health) {
                if ((int)(health - cur) > 1) {
                    g_meter_shown_health = cur + 1;
                    sound_play_bank2_2_d(NCS_SE_SYS_RECOVER);
                    m_health_tick_timer = 16;
                    return;
                }
                g_meter_shown_health = health;
                sound_play_bank2_2_d(NCS_SE_SYS_RECOVER);
                if (player->m_is_underwater != 0)
                    return;
                if (health != 8)
                    return;
                if (g_meter_counter_slide_state == 1) {
                    g_meter_counter_slide_state = 3;
                    m_health_meter_state = 2;
                } else {
                    m_health_meter_hold_timer = 60;
                    m_health_meter_state = 4;
                }
                return;
            }
            if (cur > health) {
                g_meter_shown_health = cur - 1;
                m_health_tick_timer = 30;
                return;
            }
            if (cur != 8)
                return;
            if (player->m_is_underwater != 0)
                return;
            if (player->is_in_air())
                return;
            if (g_meter_counter_slide_state == 1) {
                g_meter_counter_slide_state = 3;
                m_health_meter_state = 2;
            } else {
                m_health_meter_hold_timer = 60;
                m_health_meter_state = 4;
            }
        }
        return;
    case 2:
        if (g_meter_counter_slide_state == 4) {
            m_health_meter_hold_timer = 60;
            m_health_meter_state = 3;
        }
        return;
    case 3:
        if (m_health_meter_hold_timer != 0)
            return;
        give_lives(-1);
        sound_play_bank2_2_d(NCS_SE_SYS_REST_DECLIMENT);
        g_meter_counter_slide_state = 5;
        m_health_meter_hold_timer = 60;
        m_health_meter_state = 4;
        return;
    case 4:
    case 5:
        if (m_health_meter_hold_timer != 0)
            return;
        m_health_meter_y -= 4;
        if (m_health_meter_y >= -24)
            return;
        m_health_meter_y = -24;
        if (m_health_meter_state == 4)
            m_health_meter_state = 0;
        else
            m_health_meter_state = 6;
        return;
    case 6:
        if (Event::get_bit(EVENT_COLLECTING_STAR) == 0)
            m_health_meter_state = 1;
        return;
    }
}

/* ROM ordinal 12 -- dMeter_c::render_health_meter(), size 0x22c */
void dMeter_c::render_health_meter() {
    if (g_players[g_local_player_id]->is_inside_of_cannon())
        return;

    if (get_owner_language() == 5) {
        g_oam::render(0, g_oam::g_health_meters_es[g_meter_shown_health], METER_HEALTH_X, m_health_meter_y, -1, 1, FX32_ONE,
                    FX32_ONE, 0, -1);
        g_oam::render(0, &g_oam::g_health_meter_bg_es, METER_HEALTH_X, m_health_meter_y, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
    } else if (get_owner_language() == 4 || get_owner_language() == 2) {
        g_oam::render(0, g_oam::g_health_meters_fr_it[g_meter_shown_health], METER_HEALTH_X, m_health_meter_y, -1, 1,
                    FX32_ONE, FX32_ONE, 0, -1);
        g_oam::render(0, &g_oam::g_health_meter_bg_fr_it, METER_HEALTH_X, m_health_meter_y, -1, 1, FX32_ONE, FX32_ONE, 0,
                    -1);
    } else {
        g_oam::render(0, g_oam::g_health_meters[g_meter_shown_health], METER_HEALTH_X, m_health_meter_y, -1, 1, FX32_ONE,
                    FX32_ONE, 0, -1);
        g_oam::render(0, &g_oam::g_health_meter_bg, METER_HEALTH_X, m_health_meter_y, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
    }

    GX_LoadOBJPltt(&g_health_meter_palettes[g_health_meter_palette_offsets[g_meter_shown_health]], 96, 32);
}

/* ROM ordinal 11 -- dMeter_c::update_vs_timer(), size 0x150 */
void dMeter_c::update_vs_timer() {
    unsigned int v;

    if (g_vs_countdown_number != 0)
        return;
    if (((g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) != 0)
        return;

    if (g_vs_timer_tick_timer != 0)
        g_vs_timer_tick_timer = g_vs_timer_tick_timer - g_frame_step;

    if (g_game_over_screen_active != 0)
        return;

    if (g_vs_timer_tick_timer == 0) {
        g_vs_timer_tick_timer = 180;
        m_vs_timer -= 1;
        v = m_vs_timer;
        if (v <= 3 && v != 0)
            sound_play_bank2_2_d(NCS_SE_SYS_TIMER_T);
        if (m_vs_timer == 0) {
            g_game_over_screen_active = 1;
            g_vs_timer_tick_timer = 60;
            sound_play_bank2_2_d(NCS_SE_SYS_FINISH);
            g_sub_screen_layers &= ~4;
        }
    }

    if (m_vs_timer > 3)
        return;
    if (m_vs_timer_y < METER_VS_TIMER_Y_SLIDE_END) {
        m_vs_timer_y += 4;
    } else {
        m_vs_timer_y = METER_VS_TIMER_Y_FINAL;
    }
}

/* ROM ordinal 10 -- dMeter_c::render_vs_timer(), size 0x484 */
/* The VS-mode countdown: a localised "TIME" caption, and below it either the
 * remaining seconds or a localised "TIME UP".
 *
 * Both captions are chosen by a get_owner_language() ladder testing 5, 4, 3, 2
 * and falling through to OAM::g_vs_time / OAM::g_vs_time_up -- so the OAM symbols
 * are the DEFAULT artwork and the _FR/_DE/_IT/_ES blocks are translations.
 * The ladder re-calls get_owner_language() at every rung rather than caching it;
 * that is the ROM's own shape and is preserved rather than tidied.
 *
 * Digit layout is not uniform, which is the interesting part:
 *   >= 10   two glyphs at x=0x74 and x=0x84, recoloured to palette 0xb once
 *           m_vs_timer <= 5 -- the last-five-seconds warning
 *   4..9    ONE glyph at x=0x7c, centred, there being no tens digit
 *   0..3    not a digit at all: OAM::g_vs_red_numbers[3 - ones], a separate
 *           countdown artwork set, indexed backwards
 *
 * Only the caption is drawn when any of g_game_paused / f20c / f294 is set;
 * they are OR-ed and tested as a single byte.
 */
void dMeter_c::render_vs_timer() {
    int t = m_vs_timer;

    if ((unsigned char)(g_game_paused | g_level_clear_screen_active | g_vs_exit_screen_active) == 0) {
        if (get_owner_language() == 5) {
            g_oam::render(0, &g_oam::g_vs_time_es, METER_VS_CAPTION_X, 9, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 4) {
            g_oam::render(0, &g_oam::g_vs_time_it, METER_VS_CAPTION_X, 9, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 3) {
            g_oam::render(0, &g_oam::g_vs_time_de, METER_VS_CAPTION_X, 9, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 2) {
            g_oam::render(0, &g_oam::g_vs_time_fr, METER_VS_CAPTION_X, 9, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else {
            g_oam::render(0, &g_oam::g_vs_time, METER_VS_CAPTION_X, 9, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        }
    }

    if (g_game_over_screen_active == 0) {
        int pal = (m_vs_timer <= 5) ? METER_VS_WARNING_PALETTE : -1;
        unsigned short tens = t / 10;
        if (tens != 0) {
            g_oam::render(false, g_oam::g_vs_yellow_numbers[tens], METER_VS_TENS_X, m_vs_timer_y, pal, -1, 0);
            g_oam::render(false, g_oam::g_vs_yellow_numbers[t % 10], METER_VS_ONES_X, m_vs_timer_y, pal, -1, 0);
        } else {
            int ones = t % 10;
            if (ones > 3) {
                g_oam::render(0, g_oam::g_vs_yellow_numbers[ones], METER_VS_SINGLE_DIGIT_X, m_vs_timer_y, -1, -1, FX32_ONE, 0);
            } else {
                g_oam::render(false, g_oam::g_vs_red_numbers[3 - ones], METER_VS_ONES_X, m_vs_timer_y, -1, -1, 0);
            }
        }
    } else {
        if (get_owner_language() == 5) {
            g_oam::render(0, &g_oam::g_vs_time_up_es, METER_VS_TIME_UP_X, m_vs_timer_y, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 4) {
            g_oam::render(0, &g_oam::g_vs_time_up_it, METER_VS_TIME_UP_X, m_vs_timer_y, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 3) {
            g_oam::render(0, &g_oam::g_vs_time_up_de, METER_VS_TIME_UP_X, m_vs_timer_y, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else if (get_owner_language() == 2) {
            g_oam::render(0, &g_oam::g_vs_time_up_fr, METER_VS_TIME_UP_X, m_vs_timer_y, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        } else {
            g_oam::render(0, &g_oam::g_vs_time_up, METER_VS_TIME_UP_X, m_vs_timer_y, -1, -1, FX32_ONE, FX32_ONE, 0, -1);
        }
    }
}

/* ROM ordinal 9 -- dMeter_c::render_coin_count(), size 0x1fc */
void dMeter_c::render_coin_count() {
    if (IsVsMode()) {
        int sb = METER_STAR_X;
        calculate_digits(num_coins()); /* sm64ds-coop: every player's coins */
        for (int i = 2; i >= 0; i--) {
            signed char d = m_digits[i];
            if (d >= 0) {
                g_oam::render(true, g_oam::g_numbers[d], sb, 2, -1, 1, 0);
                sb -= 9;
            }
        }
        g_oam::render(true, &g_oam::g_times, sb, METER_ICON_Y, -1, 1, 0);
        g_oam::render(true, &g_oam::COIN, sb - METER_ICON_WIDTH, 2, -1, 1, 0);
    } else {
        if (sublevel_to_level(g_current_sublevel) == COURSE_CASTLE)
            return;
        int i;
        int sb = METER_STAR_X;
        calculate_digits(coop_hud_coins()); /* sm64ds-coop: every player's coins (coop_native/title.inc) */
        for (i = 2; i >= 0; i--) {
            signed char d = m_digits[i];
            if (d >= 0) {
                g_oam::render(false, g_oam::g_numbers[d], sb, 2, -1, 1, 0);
                sb -= 9;
            }
        }
        g_oam::render(false, &g_oam::g_times, sb, METER_ICON_Y, -1, 1, 0);
        g_oam::render(false, &g_oam::COIN, sb - METER_ICON_WIDTH, 2, -1, 1, 0);
    }
}

/* ROM ordinal 8 -- dMeter_c::render_red_coins(), size 0xa0 */
/* Draws one sprite per red coin collected so far, stepping 0xb across from
 * x=0x10. Both the count (g_num_red_coins) and the row selector (g_num_stage_stars)
 * are indexed by the same g_local_player_id.
 *
 * That row selector is the interesting bit: it is the SAME byte
 * dMeter_c::render_silver_stars reads as its star COUNT. Non-zero there means silver
 * stars are being drawn at y=0xa, so the red coins drop to y=0x1c to make room.
 * One byte serving as both a count and an occupancy flag for a shared row.
 *
 * The count is read through an explicit unsigned char cast off a signed char
 * array -- kept as the ROM spells it. render_silver_stars does not read this
 * array; it reads g_num_stage_stars.
 *
 * TOUCHES NO FIELD; the ROM body takes no `this` and now ignores the one it is
 * passed. Byte-free.
 */
extern "C" int coop_wps_red_hud(void); /* sm64ds-coop: num_red_coins(), or the level's red coins between two sessions
                                          (coop_world/w_star.inc) */
void dMeter_c::render_red_coins() {
    /* sm64ds-coop: the red coins and silver stars of every player */
    int flag = coop_hud_stars();
    int count = (unsigned char)coop_wps_red_hud();
    int sl = flag ? METER_RED_COIN_Y_LOWERED : METER_ICON_Y;
    for (int i = 0; i < count; i++) {
        g_oam::render(false, &g_oam::RED_COIN, METER_ICON_ROW_X + i * METER_RED_COIN_STEP, sl, -1, 1, 0);
    }
}

/* ROM ordinal 7 -- dMeter_c::render_star_count(), size 0x324 */
/* Draws the star counter: the star icon, an "x", and up to three digits laid
 * out RIGHT to LEFT from m_star_count_x, skipping the -1 slots calculate_digits
 * blanked.
 *
 * Three paths, and what differs between them is only WHICH count is shown and
 * on WHICH screen:
 *
 *   g_game_mode == 1       a per-slot count out of g_num_stage_stars, main screen
 *   the middle path      count_stars(), main screen, but only while
 *                        g_meter_counter_slide_state has the counter sliding onto,
 *                        resting on or sliding off the main screen, and suppressed
 *                        entirely by the g_new_star_collected / g_level_clear_step test
 *   otherwise            count_stars(), SUB screen -- the leading argument to
 *                        OAM::render flips 0 -> 1
 *
 * The three render blocks are deliberately left duplicated rather than folded
 * into a helper: they are three separate tails in the ROM, and hoisting them
 * would be a rewrite, not a substitution.
 *
 * The digit loop runs i = 2 down to 0 -- least significant first -- which is
 * why the cursor moves left.
 */
void dMeter_c::render_star_count() {
    int x = m_star_count_x;
    int i;

    if (IsVsMode()) {
        calculate_digits(g_num_stage_stars[g_local_player_id]);
        for (i = 2; i >= 0; i--) {
            if (m_digits[i] >= 0) {
                g_oam::render(false, g_oam::g_numbers[m_digits[i]], x, 2, -1, 1, 0);
                x -= 9;
            }
        }
        g_oam::render(false, &g_oam::g_times, x, 10, -1, 1, 0);
        g_oam::render(false, &g_oam::g_power_star, x - 16, 10, -1, 1, 0);
        return;
    }

    calculate_digits(count_stars());

    {
        unsigned char mode = g_prev_return_state;
        if ((mode != 2 && g_meter_counter_slide_state == 4) ||
            (mode == 1 && g_meter_counter_slide_state >= 3 && g_meter_counter_slide_state < 6)) {
            if (!star_count_visible()) {
                return;
            }
            for (i = 2; i >= 0; i--) {
                if (m_digits[i] >= 0) {
                    g_oam::render(false, g_oam::g_numbers[m_digits[i]], x, 2, -1, 1, 0);
                    x -= 9;
                }
            }
            g_oam::render(false, &g_oam::g_times, x, 10, -1, 1, 0);
            g_oam::render(false, &g_oam::g_power_star, x - 16, 10, -1, 1, 0);
            return;
        }
    }

    for (i = 2; i >= 0; i--) {
        if (m_digits[i] >= 0) {
            g_oam::render(true, g_oam::g_numbers[m_digits[i]], x, 2, -1, 1, 0);
            x -= 9;
        }
    }
    g_oam::render(true, &g_oam::g_times, x, 10, -1, 1, 0);
    g_oam::render(true, &g_oam::g_power_star, x - 16, 10, -1, 1, 0);
}

/* ROM ordinal 6 -- dMeter_c::render_silver_stars(), size 0x94 */
/* Draws one sprite per silver star collected, in a row starting at x=0x10 and
 * stepping 0x11 across at y=0xa. The count comes from g_num_stage_stars indexed by
 * g_local_player_id -- the same byte dMeter_c::render_red_coins reads, where a non-zero
 * value instead pushes the red-coin row from y=0xa down to y=0x1c. So this row
 * and that one share a slot, and the red coins move when silver stars occupy it.
 *
 * TOUCHES NO FIELD. The ROM body takes no `this` at all; as a method it now
 * receives one in r0 and ignores it, which is byte-free here. Nothing about the
 * ROM says this was a static -- unlike OAM's methods, whose call sites pass no
 * `this` -- so it is left a normal member.
 */
void dMeter_c::render_silver_stars() {
    int sl = 0;
    unsigned short n = (short)coop_hud_stars(); /* sm64ds-coop: every player's, the parked ones too (coop_native/title.inc) */
    int sb;
    if (sl < n) {
        sb = METER_ICON_ROW_X;
        do {
            g_oam::render(0, &g_oam::SILVER_STAR, sb, METER_ICON_Y, -1, 1, 0);
            sl++;
            sb += METER_SILVER_STAR_STEP;
        } while (sl < n);
    }
}

/* ROM ordinal 5 -- dMeter_c::render_camera_buttons(), size 0x378 */
/* Takes the object only because its caller in this TU passes it; the body
 * never reads it, which is why the legacy source could spell it static. */
void dMeter_c::render_camera_buttons() {
    int idx = g_active_player_slot;
    u8 mode = g_controller_inputs[idx].mode;
    dCamera_c *cam = g_camera;
    u8 t = g_zoom_button_active_timer;

    if (t != 0)
        g_zoom_button_active_timer = t - g_frame_step;

    if (g_next_actor_update_mask & ACTOR_UPDATE_MASK_STAGE_ENDING)
        return;

    if (cam->m_flags & CAMERA_FLAG_USER_TURN) {
        if (mode == 0) {
            if (g_controller_inputs[idx].held & PAD_BUTTON_L) {
                g_oam::render_sub(&g_oam::g_cam_button_l_pressed, METER_CAM_L_LEFT_X, METER_CAM_ROW_Y, -1, 1);
                g_oam::render_sub(&g_oam::g_cam_button_l_pressed, METER_CAM_L_RIGHT_X, METER_CAM_ROW_Y, -1, 1);
            } else {
                g_oam::render_sub(&g_oam::g_cam_button_l, METER_CAM_L_LEFT_X, METER_CAM_ROW_Y, -1, 1);
                g_oam::render_sub(&g_oam::g_cam_button_l, METER_CAM_L_RIGHT_X, METER_CAM_ROW_Y, -1, 1);
            }
            if (g_controller_inputs[g_active_player_slot].held & PAD_BUTTON_R) {
                g_oam::render_sub(&g_oam::g_cam_button_r_pressed, METER_CAM_R_LEFT_X, METER_CAM_ROW_Y, -1, 1);
                g_oam::render_sub(&g_oam::g_cam_button_r_pressed, METER_CAM_R_RIGHT_X, METER_CAM_ROW_Y, -1, 1);
            } else {
                g_oam::render_sub(&g_oam::g_cam_button_r, METER_CAM_R_LEFT_X, METER_CAM_ROW_Y, -1, 1);
                g_oam::render_sub(&g_oam::g_cam_button_r, METER_CAM_R_RIGHT_X, METER_CAM_ROW_Y, -1, 1);
            }
        } else if (mode == 2) {
            if (g_controller_inputs[idx].held & PAD_BUTTON_L) {
                g_oam::render_sub(&g_oam::g_s_cam_button_l_pressed, METER_CAM_L_RIGHT_X, METER_CAM_S_ROW_Y, -1, 1);
            } else {
                g_oam::render_sub(&g_oam::g_s_cam_button_l, METER_CAM_L_RIGHT_X, METER_CAM_S_ROW_Y, -1, 1);
            }
            if (g_controller_inputs[g_active_player_slot].held & PAD_BUTTON_R) {
                g_oam::render_sub(&g_oam::g_s_cam_button_r_pressed, METER_CAM_R_RIGHT_X, METER_CAM_S_ROW_Y, -1, 1);
            } else {
                g_oam::render_sub(&g_oam::g_s_cam_button_r, METER_CAM_R_RIGHT_X, METER_CAM_S_ROW_Y, -1, 1);
            }
        }
    }

    if (mode == 0)
        return;
    if (g_msg_box_open != 0)
        return;

    int y = (mode == 1) ? METER_CAM_ROW_Y : METER_CAM_ZOOM_ROW_Y_DUAL;
    if (mode == 1) {
        if (g_zoom_button_active_timer != 0) {
            g_oam::render_sub(&g_oam::g_cam_zoom_button_pressed, METER_CAM_R_RIGHT_X, y, -1, 1);
            return;
        }
        g_oam::render_sub(&g_oam::g_cam_zoom_button, METER_CAM_R_RIGHT_X, y, -1, 1);
        return;
    }
    if (g_zoom_button_active_timer != 0) {
        g_oam::render_sub(&g_oam::g_s_cam_zoom_button_pressed, METER_CAM_R_RIGHT_X, y, -1, 1);
        return;
    }
    g_oam::render_sub(&g_oam::g_s_cam_zoom_button, METER_CAM_R_RIGHT_X, y, -1, 1);
}

/* ROM ordinal 4 -- dMeter_c::render_life_count(), size 0x214 */
void dMeter_c::render_life_count() {
    unsigned char idx = g_local_player_id;
    daPly_c *player = g_players[idx];
    unsigned char state = g_meter_counter_slide_state;

    if (state >= 3 && state < 6) {
        g_oam::render(0, g_oam::g_life_icons[player->m_character], m_life_count_x, METER_ICON_Y, -1, 1, FX32_ONE, FX32_ONE,
                    0, -1);
        g_oam::render(false, &g_oam::g_times, m_life_count_x + METER_ICON_WIDTH, METER_ICON_Y, -1, 1, 0);
        calculate_digits(g_num_lives);
        int x = m_life_count_x + METER_LIFE_DIGITS_X;
        for (int i = 0; i < 3; i++) {
            signed char d = m_digits[i];
            if (d >= 0) {
                g_oam::render(false, g_oam::g_numbers[d], x, 2, -1, 1, 0);
                x += 9;
            }
        }
    } else {
        g_oam::render_sub(g_oam::g_life_icons[player->m_character], m_life_count_x, METER_ICON_Y, -1, 1);
        g_oam::render(true, &g_oam::g_times, m_life_count_x + METER_ICON_WIDTH, METER_ICON_Y, -1, 1, 0);
        calculate_digits(g_num_lives);
        int i;
        int x = m_life_count_x + METER_LIFE_DIGITS_X;
        for (i = 0; i < 3; i++) {
            signed char d = m_digits[i];
            if (d >= 0) {
                g_oam::render(true, g_oam::g_numbers[d], x, 2, -1, 1, 0);
                x += 9;
            }
        }
    }
}

/* ROM ordinal 3 -- dMeter_c::calculate_digits(unsigned short), size 0x8c */
/* Splits a count into the three decimal digits the dMeter_c draws, most significant
 * first, and blanks leading zeros by writing -1 rather than a digit.
 *
 * The suppression stops at i != 2, so the units digit is always drawn: a value
 * of 0 renders "0", not blank. `flag` latches on the first non-zero digit, so
 * an interior zero (as in 101) is drawn normally.
 *
 * The divisor table is volatile in the ROM's own spelling and stays that way --
 * it forces the 100/10/1 loads to be re-read per iteration instead of folded
 * into immediates, which is what makes this a loop at all.
 * r63: a plain or const table keeps the divisor in a register across the
 * division call, so the modulo's reload of g_meter_decimal_divisors[i] is lost
 * (0x94 against 0x8c).
 */
void dMeter_c::calculate_digits(unsigned short value) {
    int flag = 0;
    int i;
    for (i = 0; i < 3; i++) {
        int digit = value / g_meter_decimal_divisors[i];
        if (digit == 0 && flag == 0 && i != 2) {
            m_digits[i] = -1;
        } else {
            m_digits[i] = digit;
            flag = 1;
        }
        value = value % g_meter_decimal_divisors[i];
    }
}

/* ROM ordinal 2 -- dMeter_c::render_time_timer(), size 0x440 */
void dMeter_c::render_time_timer() {
    unsigned long long t;
    unsigned long long min;
    unsigned long long sec;
    unsigned long long centi;

    if (g_show_race_timer == 0)
        return;

    t = g_race_timer.get_time() << 6;
    sec = t / 33514000;
    centi = t / 33514 % 1000 / 10;
    min = sec / 60;
    sec = sec % 60;

    if (min >= 100) {
        min = 99;
        sec = 59;
        centi = 99;
    }

    if (min / 10 != 0) {
        if (get_owner_language() == 5 || get_owner_language() == 4 || get_owner_language() == 2) {
            g_oam::render(0, &g_oam::g_time_fr_it_es, 164, 30, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
        } else {
            g_oam::render(0, &g_oam::g_time, 164, 30, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
        }
        g_oam::render(false, g_oam::g_numbers[min / 10], 184, 22, -1, 1, 0);
    } else {
        if (get_owner_language() == 5 || get_owner_language() == 4 || get_owner_language() == 2) {
            g_oam::render(0, &g_oam::g_time_fr_it_es, 172, 30, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
        } else {
            g_oam::render(0, &g_oam::g_time, 172, 30, -1, 1, FX32_ONE, FX32_ONE, 0, -1);
        }
    }

    g_oam::render(false, g_oam::g_numbers[min % 10], 192, 22, -1, 1, 0);
    g_oam::render(false, &g_oam::g_minutes, 196, 30, -1, 1, 0);
    g_oam::render(false, g_oam::g_numbers[sec / 10], 207, 22, -1, 1, 0);
    g_oam::render(false, g_oam::g_numbers[sec % 10], 215, 22, -1, 1, 0);
    g_oam::render(false, &g_oam::g_seconds, 219, 30, -1, 1, 0);
    g_oam::render(false, g_oam::g_numbers[centi / 10], 232, 22, -1, 1, 0);
    g_oam::render(false, g_oam::g_numbers[centi % 10], 240, 22, -1, 1, 0);
}

/* ROM ordinal 1 -- dMeter_c::~dMeter_c() (deleting, D0), size 0x44 */
/* No body here, and none is possible: D0 is the deleting destructor and the
 * compiler writes all of it. The inline `~dMeter_c() {}` in include/dMeter_c.h
 * is the whole source, and mwccarm emits D1 and D0 from it in that order, which
 * is cartridge order, and emits no D2 at all.
 *
 * What the cartridge's 0x44 bytes do: the same two vptr stores and the same
 * fBase_c chain call as D1 below, then `ldr r1, =g_game_heap; ldr r1, [r1]`
 * and `bl Memory::deallocate(void*, mHeap::Heap_t*)` (arm9) before returning
 * the object in r0. So the deallocation is fBase_c's operator delete inlined
 * here, and it does name a heap -- the global game heap, loaded from
 * arm9.
 */

/* ROM ordinal 0 -- dMeter_c::~dMeter_c() (complete, D1), size 0x30 */
/* No body here either, for the same reason. The cartridge's 0x30 bytes are two
 * vtable stores and one call, and every one of the three follows from
 * `struct dMeter_c : dBase_c`:
 *
 *     str r2, [r4]     ; _ZTV8dMeter_c
 *     str r1, [r4]     ; _ZTV7dBase_c   -- dBase_c's dtor, INLINED
 *     bl  _ZN7fBase_cD2Ev   ; fBase_c::~fBase_c() (base, D2)
 *
 * The second store is there because include/dBase_c.h defines that class's
 * destructor in its class body, so it inlines into every derived destructor.
 * There is no third store and no second call: dMeter_c adds no member with a
 * destructor of its own.
 */

/* ---- sm64ds-coop helpers kept here for the ov002 .text budgets ---- */
#include "engine/math/calc.h"
extern daPly_c *g_players[];
/* Ours when no visible other player is nearer to it than our own. */
int coop_owns_enemy(const dActor_c *a) {
    int slot;
    s32 mine;
    mine = vec3_dist(&a->m_pos, &g_players[0]->m_pos);
    for (slot = 1; slot < COOP_MAX_PLAYERS; slot++) {
        daPly_c *o = g_players[slot];
        /* a puppet elsewhere is parked far below the map: never nearer */
        if (o != 0 && vec3_dist(&a->m_pos, &o->m_pos) < mine)
            return 0;
    }
    return 1;
}


void coop_spawn_puppet_egg(daPly_c *p);
/* A puppet Yoshi trails as many eggs as its owner. */
void coop_player_sync_eggs(daPly_c *p, int want) {
    dActor_c **q = p->m_held_obj_queue;
    int i;
    if (q == 0)
        return;
    for (i = 0; i < 5; i++) {
        if (i < want) {
            if (q[i] == 0)
                coop_spawn_puppet_egg(p);
        } else if (q[i] != 0) {
            q[i]->mark_for_destruction();
            q[i] = 0;
        }
    }
}
