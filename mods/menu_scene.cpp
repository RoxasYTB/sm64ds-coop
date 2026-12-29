//cpp
/* dScDSMT_c -- the main menu scene, ov007. It brings the engines up,
 * registers a graphCallback_c with the graph, starts the touch-screen menu
 * module (Menu_*) and pumps it every frame, answers its command codes (sound
 * mode, backlight, erase/copy save files, music, minigame records) and leaves
 * when the menu returns: save file A, B or C, the VS scene (overlays 100 and
 * 102), the minigame menu, or back to scene 1.
 *
 * 20 functions, one TU: the seven dScene_c
 * slots it overrides (0, 3, 6, 9, 12, 16, 17 -- the class adds no new
 * virtual), two slots of the nested dScDSMT_c::graphCallback_c, four small
 * free helpers (dsmt_get_file_buffer, dsmt_set_file_buffers, dsmt_set_pending_music
 * and dsmt_update_boot_args), the menu's command callback dsmt_menu_callback,
 * five allocator/file hooks for the menu, and the factory
 * d_sc_dsmt_c_class_init.
 *
 * The destructor is inline in the class body and the key function is
 * init_resources, so this TU emits D1 then D0 -- the cartridge's order --
 * and both vtables. Source order is the reverse of the ROM's: mwccarm
 * emits one .text section per function in reverse source order. Do not
 * reorder.
 *
 * class_init is `return new dScDSMT_c`: the implicit constructor inlines the
 * fBase_c/dBase_c/dScene_c chain and m_graph_callback's vptr pair, and calls
 * the out-of-line arm9 dFdDummy_c::dFdDummy_c() on the fader member.
 */

// leftovers: the DSMT_* helper and hook names are coined from their bodies
// and from the MenuMenuHooks fields (src/ui/menus/dsmt_menu_main.cpp); the
// ROM keeps no names for them. They keep C linkage because the menu reaches
// the six hooks through a function-pointer table. g_dsmt_boot_args is the
// MenuBootArgs table (MenuSettings.h); this TU is its only reader. The
// dispatcher reads the save block's active-file byte
// (SaveSection::active_file). The overlay operands
// pool-load the absolute linker constants ((int)&OVERLAY_100_ID/102_ID);
// plain literals would compile to mov, and decl_common.h's overlay_N names
// do not link.

#include "menu/menu_scene.h"
#include "coop.h"
#include "menu/core/menu_work.h"
#include "game/actor/spawn_params.h"
#include "base_types.h"
#include "audio/sound_player.h"
#include "engine/save/save_file.h"
#include "engine/heap/heap_core.h"
#include "game/game_decls.h"
#include "engine/link/wireless_settings.h"
#include "nitro/spi/spi_touch_panel.h"
#include "engine/heap/memory_api.h"
#include "nitro/gx/gx_display.h"
#include "engine/render/graphics_state.h"
#include "nitro/hw/io_registers.h"
#include "engine/math/calc.h"
#include "menu/core/settings_screen.h"
#include "menu/item/item_state.h"
#include "engine/link/wireless_session.h"
#include "audio/sound_ids.h"

extern "C" {
extern SaveFileData *g_dsmt_save_files;
extern u8 g_dsmt_boot_args_file_used[];
extern u8 g_dsmt_boot_args_highest_unlocked_plus_one[];
extern u8 g_dsmt_boot_args_level1_d_stars[];
extern u8 g_backlight_enabled;
extern MinigameSaveRecord g_minigame_save;
extern u8 g_soft_reset_pending;
/* The scene's graph callback: the scene registers its own object here and
   clears it on the way out. The frame calls its four slots: graph_callback0 at
   the frame start (BeginFrame), graph_callback1 before the frame wait
   (run_graph_callback1), graph_callback2 and graph_callback3 in the VBlank IRQ
   (commit_display_state, run_graph_callback3). dGraph_c::callback_c is the ROM-proven base
   of every scene's nested graphCallback_c (include/dGraph_c.h). */
extern dGraph_c::callback_c *g_graph_callback;
extern int g_frame_step;
/* Linker-defined overlay IDs: the address is the overlay number. */
extern int OVERLAY_100_ID;
extern int OVERLAY_102_ID;

void enable3_d_engines();
int get_sound_mode(void);
void set_sound_mode(int mode);
void turn_backlight_on(void);
void turn_backlight_off(void);
}
SaveFileData *dsmt_get_file_buffer(int slot);
void dsmt_set_file_buffers(SaveFileData *files);
int dsmt_set_pending_music(int music_id, unsigned int delay_frames);
void dsmt_update_boot_args(u32 save_slot);
int menu_update(u16 x, u16 y, u16 touch, u16 validity, int keys);
int menu_update_display(void);
int is_star_collected(int course, int star);
void start_minigame_menu(u8 return_to_rec_room);

/* The download-play table, and the menu hooks init_resources hands it with. */
extern MenuBootArgs g_dsmt_boot_args;
extern "C" void coop_title_soft_reset(void);
extern MenuMenuHooks s_dsmt_menu_hooks;

/* Factory: the registry's spawn entry point. */
dScDSMT_c *d_sc_dsmt_c_class_init(void) {
    return new dScDSMT_c;
}

/* The menu hooks. init_resources hands start_menu the table at
 * s_dsmt_menu_hooks, which holds them in MenuMenuHooks order: alloc,
 * free, query, file_load, file_release, callback.
 *
 * Heap thunks onto the game heap; `bx ip` sibcalls. */
void *dsmt_menu_alloc(u32 size) {
    return Memory::default_heap_ptr->allocate(size);
}

/* The menu's free hook. */
void dsmt_menu_free(void *ptr) {
    Memory::default_heap_ptr->do_deallocate(ptr);
}

/* The menu's largest-allocation hook. */
void dsmt_menu_max_alloc_size(void) {
    Memory::default_heap_ptr->max_allocation_unit_size();
}

/* File-op veneers: `#pragma long_calls` emits the pooled absolute tail call. */
#pragma long_calls on
extern "C" void *load_file(int);
/* The menu's file loading hook. */
void *dsmt_menu_load_file(int sound_file_id) {
    return load_file(sound_file_id);
}
/* The menu's file release hook. */
void dsmt_menu_release_file(void *file) {
    deallocate(file);
}
#pragma long_calls off

/* The menu's command callback: sound/backlight/save-file/minigame codes. */
u8 dsmt_menu_callback(s32 command) {
    u8 failed = 0;

    if (command == 1) {
        set_sound_mode(2);
    } else if (command == 2) {
        set_sound_mode(0);
    } else if (command == 3) {
        set_sound_mode(1);
    } else if (command == 4) {
        turn_backlight_on();
    } else if (command == 5) {
        turn_backlight_off();
    } else if (command == 8) {
        SaveImage::erase_save_file(0, (char *)dsmt_get_file_buffer(0));
        copy_file_save_data(0, dsmt_get_file_buffer(0), -1, &g_save_block.file);
    } else if (command == 9) {
        SaveImage::erase_save_file(1, (char *)dsmt_get_file_buffer(1));
        copy_file_save_data(1, dsmt_get_file_buffer(1), -1, &g_save_block.file);
    } else if (command == 10) {
        SaveImage::erase_save_file(2, (char *)dsmt_get_file_buffer(2));
        copy_file_save_data(2, dsmt_get_file_buffer(2), -1, &g_save_block.file);
    } else if (command == 11) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(0);
        if (copy_file_save_data(0, file_buffer, 1, dsmt_get_file_buffer(1)) == 0)
            failed = 1;
        copy_file_save_data(1, dsmt_get_file_buffer(1), -1, &g_save_block.file);
    } else if (command == 12) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(0);
        if (copy_file_save_data(0, file_buffer, 2, dsmt_get_file_buffer(2)) == 0)
            failed = 1;
        copy_file_save_data(2, dsmt_get_file_buffer(2), -1, &g_save_block.file);
    } else if (command == 13) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(1);
        if (copy_file_save_data(1, file_buffer, 0, dsmt_get_file_buffer(0)) == 0)
            failed = 1;
        copy_file_save_data(0, dsmt_get_file_buffer(0), -1, &g_save_block.file);
    } else if (command == 14) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(1);
        if (copy_file_save_data(1, file_buffer, 2, dsmt_get_file_buffer(2)) == 0)
            failed = 1;
        copy_file_save_data(2, dsmt_get_file_buffer(2), -1, &g_save_block.file);
    } else if (command == 15) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(2);
        if (copy_file_save_data(2, file_buffer, 0, dsmt_get_file_buffer(0)) == 0)
            failed = 1;
        copy_file_save_data(0, dsmt_get_file_buffer(0), -1, &g_save_block.file);
    } else if (command == 16) {
        SaveFileData *file_buffer = dsmt_get_file_buffer(2);
        if (copy_file_save_data(2, file_buffer, 1, dsmt_get_file_buffer(1)) == 0)
            failed = 1;
        copy_file_save_data(1, dsmt_get_file_buffer(1), -1, &g_save_block.file);
    } else if (command == 17) {
        dsmt_set_pending_music(NCS_BGM_TITLE, 8);
    } else if (command == 18) {
        dsmt_set_pending_music(NCS_BGM_SELECT, 8);
    } else if (command == 20) {
        SaveFileData *files = new SaveFileData[3];
        u32 save_slot;
        dsmt_set_file_buffers(files);
        for (save_slot = 0; (s32)save_slot < 3; save_slot++, files++) {
            if (SaveImage::read_file_data(save_slot, files) == 0)
                failed = 1;
            copy_file_save_data(save_slot, files, -1, &g_save_block.file);
            dsmt_update_boot_args(save_slot);
        }
    } else if (command == 21) {
        /* the mini-game block (slot 3: unlocked, NEW!, records), before the
           files (20), as the game reads it: read_file_data keeps only the
           rabbits of mg.unlocked (x108) */
        if (SaveImage::read_minigame_data(&g_minigame_save) == 0)
            failed = 1;
    } else if (command == 22) {
        s32 save_slot;
        for (save_slot = 0; save_slot < 3; save_slot++) {
            SaveFileData *file_buffer = dsmt_get_file_buffer(save_slot);
            if ((file_buffer->file_flags & 1) == 0)
                SaveImage::erase_save_file(save_slot, (char *)file_buffer);
        }
    } else if (command == 23) {
        SaveImage::save_minigames(&g_minigame_save); /* (the block found bad: a fresh one written) */
    } else if (command == 19) {
        Audio::stop_loaded_music_layer1(60);
    }
    dsmt_update_boot_args(g_save_block.active_file);
    return failed;
}

/* init_resources (key function): engines on, graph callback registered, session seeded. */
s32 dScDSMT_c::init_resources() {
    if (g_soft_reset_pending != 0)
        g_dsmt_boot_args.status = 1;

    coop_title_soft_reset(); /* (clear_soft_reset, the title on Mario's face: coop_native/title.inc) */
    unload_archives();
    unload_overlay_if_loaded((int)&OVERLAY_100_ID);
    unload_overlay_if_loaded((int)&OVERLAY_102_ID);

    if (g_overlay_gap_heap != 0)
        destroy_overlay_gap_heap();

    g_dsmt_boot_args.messages = (void *)g_message_bank_base;
    GX_SetPower(GX_POWER_ALL);
    GX_DispOn();
    GXS_DispOn();
    enable3_d_engines();
    ::initialise3_d_graphics(0);
    g_graph_callback = &m_graph_callback;
    dScene_c::set_faders(&fader);
    g_frame_step = 1;
    Gfx::disable_all_banks();
    s_pending_music_id = -1;
    s_dsmt_menu_hooks.start_menu(&g_dsmt_boot_args);
    menu_update(0, 0, 0, 0, 0);
    Audio::load_initial_group(2);
    return 1;
}

/* cleanup_resources: unregister callback, record exit reason, release voice group. */
s32 dScDSMT_c::cleanup_resources() {
    g_graph_callback = 0;
    dScene_c::set_and_stop_color_fader();
    g_dsmt_boot_args.boot_flags = menu_shutdown();
    g_dsmt_boot_args.status = 2;
    Audio::unset_player_voice_group();
    ::operator delete[](g_dsmt_save_files);
    g_dsmt_save_files = 0;
    return 1;
}

/* Behavior: pump the session state machine and dispatch its return code. */
s32 dScDSMT_c::behavior() {
    int result;

    if (s_pending_music_id >= 0 && dec_if_above0_short(&g_pending_music_delay) == 0) {
        Audio::load_and_set_music_layer1(s_pending_music_id);
        s_pending_music_id = -1;
    }

    if (coop_take_auto_start(&fader))
        return 1;

    {
        TPData *tp = link_get_player_touch(get_local_player_id());
        result = menu_update(tp->x, tp->y, tp->touch, tp->validity,
                                     link_get_player_keys(get_local_player_id()));
        /* sm64ds-coop: VS (choice 6) opens the save selector in Co-Op host
           mode; a test ROM also picks Host + file 1 or Join (coop_menu_hook) */
        result = coop_menu_hook(result);
    }

    if ((unsigned int)(result - 3) <= 2) {
        int save_slot = 0;
        if (result == 4) {
            save_slot = 1;
        } else if (result == 5) {
            save_slot = 2;
        }
        /* Result 3..5 repeats every frame of the fade: only act on the first. */
        copy_file_save_data(save_slot, g_dsmt_save_files + save_slot, -1, &g_save_block.file);
        if (coop_is_save_select_green()) {
            coop_set_save_select_green(0);
            coop_start_host();
            coop_enter_lobby(); /* the VS lobby (dScEntry_c) */
        } else if (!coop_is_active()) {
            start_file(1, 0);
        }
    } else if (result == 7) {
        /* sm64ds-coop: Rec Room button -> join, through the VS lobby */
        coop_start_join();
        copy_file_save_data(0, g_dsmt_save_files + 0, -1, &g_save_block.file);
        coop_enter_lobby();
    } else if (result == 2) {
        coop_set_save_select_green(0);
        coop_stop();
        dScene_c::start_scene_fade(1, 0, FADE_COLOR_WHITE);
    }

    dScene_c::set_faders(&fader);
    return 1;
}

/* Render: forward to the overlay's draw routine + Co-Op Green save-menu tint. */
s32 dScDSMT_c::render() {
    menu_draw();
    return 1;
}

/* on_pending_destroy: no unwind; the slot exists for dScene_c's teardown. */
void dScDSMT_c::on_pending_destroy() {}

/* Refresh the boot-args table: the sound mode and backlight, then save file
 * `save_slot`'s summary (in use, characters, stars and coin records). */
void dsmt_update_boot_args(u32 save_slot) {
    int highest_unlocked_plus_one;
    int character;
    int course;

    if (get_sound_mode() == 0) {
        g_dsmt_boot_args.sound_mode_item = 1;
    } else if (get_sound_mode() == 1) {
        g_dsmt_boot_args.sound_mode_item = 2;
    } else if (get_sound_mode() == 2) {
        g_dsmt_boot_args.sound_mode_item = 0;
    }

    g_dsmt_boot_args.backlight_on = g_backlight_enabled;
    g_dsmt_boot_args_file_used[save_slot] = (g_save_block.file.file_flags & 1) != 0;

    highest_unlocked_plus_one = 3;
    character = 2;
    do {
        if (SaveImage::is_character_unlocked(character))
            break;
        highest_unlocked_plus_one--;
        character--;
    } while (character >= 0);
    g_dsmt_boot_args_highest_unlocked_plus_one[save_slot] = highest_unlocked_plus_one;
    for (course = 0; course < SAVE_NUM_MAIN_COURSES; course++) {
        g_dsmt_boot_args.first_star[save_slot][course] = is_star_collected(course, 0) != 0;
        g_dsmt_boot_args.other_stars[save_slot][course] =
            count_stars_collected_in_level_to_display(course) - g_dsmt_boot_args.first_star[save_slot][course];
        g_dsmt_boot_args.coin_records[save_slot][course] = SaveImage::get_coin_record(course);
    }

    g_dsmt_boot_args_level1_d_stars[save_slot] = count_stars_collected_in_level_to_display(29);
}

/* Arm the deferred music change Behavior commits. Declines if one is pending. */
int dsmt_set_pending_music(int music_id, unsigned int delay_frames) {
    if (s_pending_music_id >= 0) {
        return 0;
    }
    s_pending_music_id = music_id;
    g_pending_music_delay = delay_frames;
    Audio::stop_loaded_music_layer1(delay_frames);
    return 1;
}

/* graphCallback_c slot 0: decline (`mov r0,#0`), against dGraph_c's default 1. */
int dScDSMT_c::graphCallback_c::graph_callback0() {
    return 0;
}

/* graphCallback_c slot 2: hand the callback object to the ov007 routine. */
int dScDSMT_c::graphCallback_c::graph_callback2() {
    menu_update_display();
    return 0;
}

/* Install the three save-file buffers the callback reads and writes. */
void dsmt_set_file_buffers(SaveFileData *files) {
    g_dsmt_save_files = files;
}

/* Address of save file `slot`'s buffer (0x44 stride is in the ROM's mla). */
SaveFileData *dsmt_get_file_buffer(int slot) {
    return &g_dsmt_save_files[slot];
}

extern "C" {
/* Behavior consumes a nonnegative pending music ID after the delay; -1 is idle.
 * Keep the configured identity while its shared declaration is reserved. */
int s_pending_music_id = -1;
BaseSpawnInfo<dScDSMT_c> g_profile_dsmt = {d_sc_dsmt_c_class_init, 1, 3};

/* The menu's memory and file hooks plus its command callback, in
 * MenuMenuHooks order. init_resources hands the record to
 * start_menu, which installs the six entries. */
MenuMenuHooks s_dsmt_menu_hooks = {
    (int)dsmt_menu_alloc,    (int)dsmt_menu_free,        (int)dsmt_menu_max_alloc_size,
    (int)dsmt_menu_load_file, (int)dsmt_menu_release_file, (int (*)(int))dsmt_menu_callback,
};

/* Pending-music delay, counted down by Behavior before it applies the ID. */
extern unsigned short g_pending_music_delay;
}

/* Animation-index bytes, ROM order, one array that runs up to
 * s_item_node_sprites. Create reaches a row only through that
 * table's anim_indices word. */
extern "C" const u8 s_item_node_anim_indices[40] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    4, 0, 0, 0, 2, 0, 0, 0, 0, 1, 2, 3, 0, 1, 2, 3, 4, 5, 0, 0,
};

/* One row per menu item: the sprite bank, the node's animation count and the
 * index bytes above that select entries in that bank. */
extern "C" const MenuNodeSprites s_item_node_sprites[9] = {
    {5, 1, {0}, s_item_node_anim_indices},      {0, 10, {0}, &s_item_node_anim_indices[28]},
    {0, 1, {0}, &s_item_node_anim_indices[20]}, {3, 1, {0}, &s_item_node_anim_indices[16]},
    {3, 1, {0}, &s_item_node_anim_indices[8]},  {3, 1, {0}, &s_item_node_anim_indices[24]},
    {3, 1, {0}, &s_item_node_anim_indices[16]}, {4, 1, {0}, &s_item_node_anim_indices[4]},
    {0, 1, {0}, &s_item_node_anim_indices[12]},
};

/* The nine item placement rows Create hands
 * Create: kind, home position and slide distance. */
extern "C" const MenuItemLayout s_item_node_layouts[9] = {
    {1, 12, 176, 0, 64}, {1, 128, 164, 0, 64}, {1, 232, 11, 0, -32},
    {5, 33, 93, 0, 0},   {5, 162, 61, 0, 0},   {5, 230, 78, 0, 0},
    {5, 213, 67, 0, 0},  {7, 14, 40, 0, -256}, {9, 128, 136, 0, 100},
};

/* Menu selection table: [selected slot * 3 + target slot] -> item id. */
extern "C" const int s_copy_target_item_ids[9] = {
    0, 11, 12, 13, 0, 14, 15, 16, 0,
};

/* BG map palette index for the unselected (0) and selected (1) mode. */
extern "C" const u8 s_settings_row_palettes[4] = {3, 4, 0, 0};
