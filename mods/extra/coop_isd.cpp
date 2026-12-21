/* sm64ds-coop: the IS-NITRO debugger's overlay registry, left out of the
   shipped link (config/coop-drop.txt: isdoverlay.o, isdprintf.o,
   isdconsole.o; this object is in the final link only). The retail
   functions return 0 at once without a debugger (their table pointers,
   sIsdOverlayTables, stay null on a DS and in emulators): the overlay loader
   (myFS_LoadOverlayImage, FS_EndOverlay) calls these instead.
   v1.3.5: they keep track of the ARM9 overlays loaded, for the crash
   screen (coop_crash.cpp: which overlay a code address is in). */
#include "base_types.h"
#define COOP_ISD_ARM9 0 /* OVERLAYPROC_ARM9 */
extern "C" void coop_crash_overlay_in(u32 ram, u32 rom, u32 size);
extern "C" void coop_crash_overlay_out(u32 ram);
extern "C" int _ISDbgLib_RegistOverlayInfo(int proc, u32 ram, u32 rom, u32 size) {
    if (proc == COOP_ISD_ARM9)
        coop_crash_overlay_in(ram, rom, size);
    return 0;
}
extern "C" int _ISDbgLib_UnregistOverlayInfo(int proc, u32 ram, u32) {
    if (proc == COOP_ISD_ARM9)
        coop_crash_overlay_out(ram);
    return 0;
}
