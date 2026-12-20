//cpp
#include "engine/task/background_job.h"
#include "engine/heap/memory_api.h"
#include "audio/sound_player.h"
#include "nitro/fs/fs_archives.h"
#include "nitro/mb/mb_api.h"
#include "coop.h"

extern void start_link(void);
extern "C" {

extern void init_file_system(void);
}

extern void init_sound(void);
extern "C" {

extern int get_sound_mode(void);
extern void set_sound_mode(int mode);
}

extern "C" u32 FS_TryLoadTable(void *p_mem, u32 size);
extern "C" {

extern void load_overlay(int id);
extern void initialize_asset_handle_table(void);
extern void unload_overlay(int id);
}

extern "C" void load_font(unsigned char id);

extern int OVERLAY_0_ID;
extern int OVERLAY_1_ID;
extern char s_rom_archive_name[];

/* The boot job (dScBoot_c and the download-play scene start it through
 * async_job_start). A download-play child first runs the start-up steps
 * init_game left out: the link start (start_link), the file system
 * (init_file_system) and init_sound, then reapplies the sound mode. A card
 * boot loads the FS table into a heap block for the duration. Overlay 0
 * builds the asset handle table and is unloaded again, and overlay 1 stays.
 * A child loads sound group 0x2f with bank 0x36 and no font; a card boot
 * loads the initial sound group and font 0. */
extern "C" void run_boot_job(int unused) {
    int is_child = MB_IsMultiBootChild();
    void *ptr = 0;
    if (is_child) {
        start_link();
        init_file_system();
        init_sound();
        /* (the retail child reapplied the sound mode here; this ROM has no
           Download Play child, and the co-op check needs the room) */
    } else {
        /* sm64ds-coop: the co-op guest borrows the download-play scene on an
           already booted console: nothing to do. */
        if (Coop_IsActive())
            return;
        int size = FS_TryLoadTable(0, 0);
        ptr = Memory::allocate(size);
        FS_TryLoadTable(ptr, size);
    }
    load_overlay((int)&OVERLAY_0_ID);
    initialize_asset_handle_table();
    unload_overlay((int)&OVERLAY_0_ID);
    if (ptr != 0) {
        FS_UnloadArchiveTables(FS_FindArchive(s_rom_archive_name, 3));
        Memory::deallocate(ptr);
    }
    load_overlay((int)&OVERLAY_1_ID);
    if (is_child) {
        Audio::load_group_and_set_bank(0x2f, 0x36);
    } else {
        Audio::load_initial_group(0);
        load_font(0);
    }
}
