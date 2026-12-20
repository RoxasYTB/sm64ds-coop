/* sm64ds-coop: the IS-NITRO debugger's overlay registry, left out of the
   shipped link (config/coop-drop.txt: isdoverlay.o, isdprintf.o,
   isdconsole.o; this object is in the final link only). The retail
   functions return 0 at once without a debugger (their table pointers,
   sIsdOverlayTables, stay null on a DS and in emulators): the overlay loader
   (myFS_LoadOverlayImage, FS_EndOverlay) calls these instead. */
#include "base_types.h"
extern "C" int _ISDbgLib_RegistOverlayInfo(int, u32, u32, u32) { return 0; }
extern "C" int _ISDbgLib_UnregistOverlayInfo(int, u32, u32) { return 0; }
