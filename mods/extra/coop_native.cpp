/* sm64ds-coop native sync (lockstep). A mods/extra file: no retail slot, the
   relocatable link places it (tools/fast_mod_build.py, coopx). */
#pragma define_section ITCM ".itcm" ".itcm.bss" abs32 RWX
/* the lobby scene's overlay (ov075: tools/fast_mod_build.py OV_SECTIONS): code only an ENTRY
   scene that is alive runs (coop_entry_scene), the rooms' screen and the lobby's (lobby.inc) */
#pragma define_section coop_rmui ".coop_rmui" ".coop_rmui_bss" RWX
/* the title's overlay (OV007, tools/fast_mod_build.py OV_SECTIONS): code only the title scene (dScDSMT_c,
   mods/menu_scene.cpp) calls, its data resident (title.inc, voice.inc, lobby.inc) */
#pragma define_section coop_ov007 ".coop_ov007" ".coop_ov007_bss" RWX
/* the player's overlay (OV002, OV_SECTIONS): code only mods/player_states.cpp calls (session.inc) */
#pragma define_section coop_ov002 ".coop_ov002" ".coop_ov002_bss" RWX
#include "base_types.h"
#include "coop.h"
#include "nitro/hw/memory_map.h"
#include "nitro/hw/io_registers.h"
#include "nitro/pad/pad_key_masks.h"
#include "nitro/gx/gx_2d_oam.h"
#include "nitro/hw/cpu_arch.h"
#include "game/player/player_actor.h"
#include "game/actor/game_actor.h"
#include "game/player/player_input_log.h"
#include "nitro/mi/mi_memory_ops.h"
#include "engine/input/controller_state.h"
#include "game/actor/profile_ids.h"
/* MI_CpuCopy8 copies a byte a time; when both ends and the size are word
   aligned MIi_CpuCopy32 writes the same bytes (no copy here overlaps) */
static inline void coop_copy(const void *s, void *d, u32 n) {
    if ((((u32)s | (u32)d | n) & 3) == 0)
        MIi_CpuCopy32(s, d, n);
    else
        MI_CpuCopy8(s, d, n);
}
extern "C" {
extern InputLogRecord g_local_input_record;
extern InputLogRecord g_player_input_records[4];
extern signed char g_current_sublevel;
extern PadInputState g_controller_inputs[];
extern u8 g_game_paused;
extern u8 g_msg_box_open; /* a message box is open */
extern u8 g_msg_choice_result; /* the last message's choice (1 + its index) */
extern u8 g_level_clear_screen_active;
extern u8 g_vs_exit_screen_active;
extern daPly_c *g_players[];
int coop_get_local_aid(void);
}
extern "C" int coop_puppet_to_aid(int slot);
#include "nitro/fx/fx_trigonometry.h"
#include "game/framework/process_manager.h"
/* the rest, by subject, in its order (one translation unit) */
#include "coop_native/sync_state.inc"
#include "coop_native/crash_log.inc"
#include "coop_native/cap_loss.inc"
#include "coop_native/session.inc"
#include "coop_native/nols.inc"
#include "coop_native/opening.inc"
#include "coop_native/perf.inc"
#include "coop_native/late_arrival.inc"
#include "coop_native/coins_char_doors.inc"
#include "coop_native/radio.inc"
#include "coop_native/race_timer.inc"
#include "coop_native/transfer_stream.inc"
#include "coop_native/transfer_four.inc"
#include "coop_native/frame.inc"
#include "coop_native/players.inc"
#include "coop_native/view.inc"
#include "coop_native/cine.inc" /* (WP-S) the camera rule: a cinematic on its trigger's console only */
#include "coop_native/actor_fixes.inc"
#include "coop_native/title.inc"
#include "coop_native/health_objects.inc"
#include "coop_native/boss_arena.inc"
#include "coop_native/four_sessions.inc"
#include "coop_native/eggs.inc"
#include "coop_native/icons.inc"
#include "coop_native/doors.inc"
#include "coop_native/lobby.inc"
#include "coop_native/rooms.inc"
#include "coop_native/talks_bosses.inc"
#include "coop_native/voice.inc"
#include "coop_native/caps.inc"
#include "coop_native/closest_player.inc"
#include "coop_native/collision.inc"
#include "coop_native/shadows_fx.inc"
#include "coop_native/hooks.inc"
#include "coop_native/lab.inc"
#if COOP_NOLS
#include "coop_native/clock.inc" /* (G12) the CLOCK actors' phase */
#endif
