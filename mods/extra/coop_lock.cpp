/* sm64ds-coop native sync: this console's input locks reach the other one.
   What stops our player's input here alone (our pause menu, a message box of
   ours, our cutscene script, the level-clear screen, a level change queued)
   never reaches the other console, whose run of our player read our raw
   buttons from the lockstep record: frozen here, it jumped and punched
   there. While such a lock is on, the record we send carries no input (no
   buttons, no d-pad, no touch; the camera yaw and the pad byte's counts
   stay), so both consoles run our player alike. Our menus still read our
   real pad: while the lock lasts, slot 0's record gets the sample back for
   them (the same delay as before), and our player's controller is put back
   to neutral just before its own update. A button still held when the lock
   ends stays out of the record till it is released (no press of its own:
   the A that closed a box does not jump). */
#include "base_types.h"
#include "coop.h"
#include "game/player/player_input_log.h"
#include "engine/input/controller_state.h"
#include "nitro/pad/pad_key_masks.h"
extern "C" {
extern PadInputState g_controller_inputs[];
extern PadSample g_pad_data[];   /* each slot's buttons, from its record (update_pad_data) */
extern u8 g_game_paused;
extern u8 g_msg_box_open;          /* a message box is open (this console's own) */
extern u8 g_level_clear_screen_active;          /* the level-clear screen (every actor stops here) */
extern u8 g_vs_exit_screen_active;
extern u8 *g_running_kuppa_script;   /* a cutscene script (check_input zeroes every controller) */
extern s16 s_d_pad_angles[];       /* check_input's d-pad angles: [0] with none held */
}
extern s8 g_next_sublevel;

static CoopLinkStepIn s_lock_raw[32];       /* each frame's sample as taken, by frame (the menus') */
static u32 s_lock_mute;               /* frames (bit f & 31) whose record went out neutral */
static u16 s_lock_held;               /* buttons held since the lock: out of the record till released */
static u8 s_lock_why;                 /* the lock's reasons last frame (log) */
static u8 s_lock_player;                 /* this frame: our player's controller to put back to neutral */

/* bit 0 pause, 1 message box, 2 cutscene script, 3 level-clear screen, 4 level change */
static u32 coop_lock_why(void) {
    return (g_game_paused ? 1u : 0) | (g_msg_box_open ? 2u : 0) | (g_running_kuppa_script ? 4u : 0) |
           (((g_level_clear_screen_active | g_vs_exit_screen_active) & U8_MAX) ? 8u : 0) | (g_next_sublevel >= 0 ? 16u : 0);
}

/* coop_sync_capture: `cur`, this frame's sample, goes under frames lo..hi (and
   F itself before the meeting). Locked: it goes out neutral. */
extern "C" void coop_lock_in(CoopLinkStepIn *cur, s32 F, s32 lo, s32 hi) {
    CoopLinkStepIn raw = *cur;
    u32 why = coop_lock_why();
    u32 bit;
    s32 f;
    if (why != s_lock_why) {
        coop_log(114, F, (int)why, s_lock_why); /* 114 F reasons-now reasons-before */
        s_lock_why = (u8)why;
    }
    if (why != 0) {
        s_lock_held = raw.keys & ~(PAD_KEY_RIGHT | PAD_KEY_LEFT | PAD_KEY_UP | PAD_KEY_DOWN); /* (the d-pad, a stick in mode 0: held on, it walks on) */
        cur->keys = 0;
        cur->tx = cur->ty = 0;
        cur->touch &= ~1;
    } else {
        s_lock_held &= raw.keys;
        cur->keys &= ~s_lock_held;
    }
    bit = why != 0; /* (a record only masked is no lock's: slot 0 keeps it, see coop_lock_player) */
    if (F < COOP_LS_MEET) {
        s_lock_raw[F & 31] = raw;
        s_lock_mute = (s_lock_mute & ~(1u << (F & 31))) | bit << (F & 31);
    }
    for (f = lo; f <= hi; f++) {
        s_lock_raw[f & 31] = raw;
        s_lock_mute = (s_lock_mute & ~(1u << (f & 31))) | bit << (f & 31);
    }
}

/* coop_sync_step, slot 0's record for frame F in place: a lock still on gets
   the sample back for this console's menus (a message box, the level-clear
   screen and the cutscene read slot 0 from the stage, before the actors). */
extern "C" void coop_lock_out(s32 F, InputLogRecord *r) {
    const CoopLinkStepIn *raw = &s_lock_raw[F & 31];
    s_lock_player = 0;
    if (((s_lock_mute >> (F & 31)) & 1) == 0 || coop_lock_why() == 0)
        return;
    r->keys = raw->keys;
    r->touch.x = raw->tx;
    r->touch.y = raw->ty;
    r->touch.touch = raw->touch & 1;
    /* (a cutscene script: check_input already gives the players nothing but
       the presses and the stick the script itself puts there, kept) */
    s_lock_player = g_running_kuppa_script == 0;
}

/* coop_sync_own_run, before our player's update: its controller as the neutral
   record makes it on the other console (check_input with nothing held). */
extern "C" void coop_lock_player(void) {
    PadInputState *c = &g_controller_inputs[0];
    if (!s_lock_player)
        return;
    s_lock_player = 0;
    c->held = 0;
    c->pressed = 0;
    c->mag = 0;
    c->nx = 0;
    c->ny = 0;
    c->ang = s_d_pad_angles[0];
    c->touching = 0;
    g_pad_data[0].held = 0; /* (count_mash_inputs reads the d-pad's presses there) */
    g_pad_data[0].pressed = 0;
}
