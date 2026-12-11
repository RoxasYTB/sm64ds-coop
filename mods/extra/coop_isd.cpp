/* sm64ds-coop: the IS-NITRO debugger's overlay registry, left out of the
   shipped link (config/coop-drop.txt: isdoverlay.o, isdprintf.o,
   isdconsole.o; this object is in the final link only). The retail
   functions return 0 at once without a debugger (their table pointers,
   data_020a9ec0, stay null on a DS and in emulators): the overlay loader
   (func_02018b64, FS_EndOverlay) calls these instead. */
#include "types.h"
extern "C" int _ISDbgLib_RegistOverlayInfo(int, u32, u32, u32) { return 0; }
extern "C" int _ISDbgLib_UnregistOverlayInfo(int, u32, u32) { return 0; }
