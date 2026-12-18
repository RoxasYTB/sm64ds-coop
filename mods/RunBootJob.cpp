//cpp
#include "AsyncJob.h"
#include "Memory.h"
#include "Sound.h"
#include "nitro/fs/archive.h"
#include "nitro/mb/mb.h"
#include "coop.h"

extern void StartLink(void);
extern "C" {

extern void InitFileSystem(void);
}

extern void InitSound(void);
extern "C" {

extern int GetSoundMode(void);
extern void SetSoundMode(int mode);
}

extern "C" u32 FS_TryLoadTable(void *p_mem, u32 size);
extern "C" {

extern void LoadOverlay(int id);
extern void InitializeAssetHandleTable(void);
extern void UnloadOverlay(int id);
}

extern "C" void LoadFont(unsigned char id);

extern int OVERLAY_0_ID;
extern int OVERLAY_1_ID;
extern char sRomArchiveName[];

/* The boot job (dScBoot_c and the download-play scene start it through
 * AsyncJob_Start). A download-play child first runs the start-up steps
 * InitGame left out: the link start (StartLink), the file system
 * (InitFileSystem) and InitSound, then reapplies the sound mode. A card
 * boot loads the FS table into a heap block for the duration. Overlay 0
 * builds the asset handle table and is unloaded again, and overlay 1 stays.
 * A child loads sound group 0x2f with bank 0x36 and no font; a card boot
 * loads the initial sound group and font 0. */
extern "C" void RunBootJob(int unused) {
    int isChild = MB_IsMultiBootChild();
    void *ptr = 0;
    if (isChild) {
        StartLink();
        InitFileSystem();
        InitSound();
        /* (the retail child reapplied the sound mode here; this ROM has no
           Download Play child, and the co-op check needs the room) */
    } else {
        /* sm64ds-coop: the co-op guest borrows the download-play scene on an
           already booted console: nothing to do. */
        if (Coop_IsActive())
            return;
        int size = FS_TryLoadTable(0, 0);
        ptr = Memory::Allocate(size);
        FS_TryLoadTable(ptr, size);
    }
    LoadOverlay((int)&OVERLAY_0_ID);
    InitializeAssetHandleTable();
    UnloadOverlay((int)&OVERLAY_0_ID);
    if (ptr != 0) {
        FS_UnloadArchiveTables(FS_FindArchive(sRomArchiveName, 3));
        Memory::Deallocate(ptr);
    }
    LoadOverlay((int)&OVERLAY_1_ID);
    if (isChild) {
        Sound::LoadGroupAndSetBank(0x2f, 0x36);
    } else {
        Sound::LoadInitialGroup(0);
        LoadFont(0);
    }
}
