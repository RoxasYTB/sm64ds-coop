#include "engine/heap/heap_core.h"
#include "engine/heap/memory_api.h"
#include "nitro/os/os_threads.h"
#include "nitro/os/os_alarms.h"
#include "nitro/os/os_ticks.h"

#define HEAP_NODE_ID_INIT 2
#define HEAP_NODE_ID_MAIN 3

extern void init_game(void);
extern void run_main_loop(void);
/* sm64ds-coop: the crash screen's handler (mods/extra/coop_crash.cpp) in place of
   the game's, from the boot on (the game's still runs it while not armed) */
extern "C" void coop_crash_boot(void);

void NitroMain(void)
{
    OS_InitTick();
    OS_InitAlarm();
    coop_crash_boot();
    Memory::root_heap_ptr->set_node_id(HEAP_NODE_ID_INIT);
    init_game();
    Memory::root_heap_ptr->set_node_id(HEAP_NODE_ID_MAIN);
    run_main_loop();
}
