/* coop_world/w_mky_cap.inc: the thief Ukiki's cap number, checked before its behavior reads it
   (issue #50, crash 1; Tall, Tall Mountain).

   daMky_c keeps the unique id of the cap it holds (m_cap_unique_id) and reads it back with
   find_with_id with no test: update_model_and_cap (each frame it holds it, from behavior and
   return_to_perch), st_thief_grabbed_main as it gives it back (THIEF_GRAB_STEP_RELEASED),
   st_thief_eaten_main in Yoshi's mouth (while m_has_spawned_cap). Retail never lets that number
   outlive its cap: the cap goes only when given back or spat out, and the number with it.
   v1.3.9's world transfer could put one there: it copied the thief of the console that was
   there first onto the newcomer's, and a cap number made after the transfer's index went over
   as it was, a number no actor had on the newcomer (the report's DATA ABORT at
   update_model_and_cap+0x1EC). 1.4 builds no transfer, and no package writes another
   console's number there; this guard stays for whatever else might.

   The check runs at the start of daMky_c::behavior (its first word branches here: the hook
   below): this frame's DELETE is over and nothing is freed before the next one, so a cap
   found here is still there for every read of this frame. A number no actor has goes to 0
   with what it says (m_has_spawned_cap 0: it holds no cap), logged (329). Its player's cap is
   not lost for good: that player's lost bit is left as it is, and retail makes the cap again
   for a player who lost it (behavior's far branch, every player far off with the Ukiki out of
   sight; init_resources, at the level's next start). A give-back left without its cap
   (RELEASED would write through find_with_id(0)) ends as retail's grab with nothing to give
   (THIEF_GRAB_STEP_WAIT_LET_GO: let go, then flee).

   Resident: Tall, Tall Mountain's overlay (ov030, the Ukiki's code) has no room left in the
   levels' slot for a package of its own. The hook goes in each frame that overlay is the loaded
   one with behavior's first word as built (a reloaded overlay gets it back before its Ukiki can
   hold a cap again: at the level's start the number is its own, none or the cap its
   init_resources just made); it goes with the overlay. The way in keeps no copy in RAM: it runs
   that first word itself (the hook goes in only over that very word), then behavior's second. */
#include "game/actors/enemy/ukiki.h"
#include "game/stage/area_ids.h"
#define COOP_MKY_THIEF_GRABBED    3 /* ukiki.cpp's STATE_THIEF_GRABBED */
#define COOP_MKY_GRAB_RELEASED    3 /* ukiki.cpp's THIEF_GRAB_STEP_RELEASED: the give-back's find_with_id */
#define COOP_MKY_GRAB_WAIT_LET_GO 5 /* ukiki.cpp's THIEF_GRAB_STEP_WAIT_LET_GO: let go, then STATE_FLEE */
#define COOP_MKY_BEHAVIOR_W0 0xe92d4010u /* daMky_c::behavior's first word, as built: stmdb sp!, {r4, lr} */
extern "C" char _ZN7daMky_c8behaviorEv[];
extern int s_loaded_level_overlay;      /* (stage_scene.cpp) the level overlay loaded now (-1: none) */
extern const int s_level_overlay_ids[]; /* (stage_scene.cpp) each level's overlay */
/* (behavior's way in, in Thumb: coop_mky_cap_in's bl becomes a BLX) m's cap number checked; where behavior goes on:
   its second word */
extern "C" u32 coop_mky_cap_route(daMky_c *m) {
    u32 id = (u32)m->m_cap_unique_id;
    if (id != 0 && dActor_c::find_with_id(id) == 0) {
        coop_log(329, m->m_state, m->m_sub_state | m->m_has_spawned_cap << 8, (int)id); /* log 329: a cap number with no cap (#50) */
        m->m_cap_unique_id = 0;
        m->m_has_spawned_cap = 0;
    }
    if (m->m_state == COOP_MKY_THIEF_GRABBED && m->m_sub_state == COOP_MKY_GRAB_RELEASED && !m->m_has_spawned_cap &&
        m->m_cap_unique_id == 0)
        m->m_sub_state = COOP_MKY_GRAB_WAIT_LET_GO; /* (a give-back with nothing to give: retail's never is) */
    return (u32)(_ZN7daMky_c8behaviorEv + 4);
}
#pragma thumb off /* (the hook's way in: ARM, tools/arm_only.txt) */
/* behavior's first word branches here: its arguments kept, the check, then its first word
   (COOP_MKY_BEHAVIOR_W0) and on at its second */
extern "C" asm void coop_mky_cap_in(void) {
    stmdb   sp!, {r0, r1, r2, r3, r12, lr}
    bl      coop_mky_cap_route
    str     r0, [sp, #16]
    ldmia   sp!, {r0, r1, r2, r3, r12, lr}
    stmdb   sp!, {r4, lr}
    bx      r12
}
#pragma thumb on
/* each frame (coop_world_pkg_frame): the hook in, while Tall, Tall Mountain's overlay is the
   loaded one and behavior's first word is as built (not another level's code at that address) */
extern "C" void coop_mky_cap_frame(void) {
    volatile u32 *f = (volatile u32 *)(void *)_ZN7daMky_c8behaviorEv;
    if (s_loaded_level_overlay < 0 || s_loaded_level_overlay != s_level_overlay_ids[SUBLEVEL_HIGH_MT] ||
        f[0] != COOP_MKY_BEHAVIOR_W0)
        return; /* (not its overlay, or in, or not behavior as built: left alone) */
    f[0] = COOP_ARM_B | ((((u32)&coop_mky_cap_in - ((u32)f + 8)) >> 2) & COOP_ARM_BRANCH_OFFSET);
    DC_FlushRange((const void *)f, 4);
    IC_InvalidateRange((void *)f, 4);
}
