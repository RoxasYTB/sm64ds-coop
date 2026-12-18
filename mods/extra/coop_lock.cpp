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
#include "types.h"
#include "coop.h"
#include "private/player_input_record.h"
#include "private/controller_input.h"
extern "C" {
extern ControllerInput gControllerInputs[];
extern PadData gPadData[];   /* each slot's buttons, from its record (UpdatePadData) */
extern u8 gGamePaused;
extern u8 gMsgBoxOpen;          /* a message box is open (this console's own) */
extern u8 gLevelClearScreenActive;          /* the level-clear screen (every actor stops here) */
extern u8 gVsExitScreenActive;
extern u8 *gRunningKuppaScript;   /* a cutscene script (CheckInput zeroes every controller) */
extern s16 sDPadAngles[];       /* CheckInput's d-pad angles: [0] with none held */
}
extern s8 gNextSublevel;

static CoopLsIn sLkRaw[32];       /* each frame's sample as taken, by frame (the menus') */
static u32 sLkMute;               /* frames (bit f & 31) whose record went out neutral */
static u16 sLkHeld;               /* buttons held since the lock: out of the record till released */
static u8 sLkWhy;                 /* the lock's reasons last frame (log) */
static u8 sLkPly;                 /* this frame: our player's controller to put back to neutral */

/* bit 0 pause, 1 message box, 2 cutscene script, 3 level-clear screen, 4 level change */
static u32 Coop_LockWhy(void) {
    return (gGamePaused ? 1u : 0) | (gMsgBoxOpen ? 2u : 0) | (gRunningKuppaScript ? 4u : 0) |
           (((gLevelClearScreenActive | gVsExitScreenActive) & 0xff) ? 8u : 0) | (gNextSublevel >= 0 ? 16u : 0);
}

/* Coop_NsCapture: `cur`, this frame's sample, goes under frames lo..hi (and
   F itself before the meeting). Locked: it goes out neutral. */
extern "C" void Coop_LockIn(CoopLsIn *cur, s32 F, s32 lo, s32 hi) {
    CoopLsIn raw = *cur;
    u32 why = Coop_LockWhy();
    u32 bit;
    s32 f;
    if (why != sLkWhy) {
        Coop_Log(114, F, (int)why, sLkWhy); /* 114 F reasons-now reasons-before */
        sLkWhy = (u8)why;
    }
    if (why != 0) {
        sLkHeld = raw.keys & ~0xf0; /* (the d-pad, a stick in mode 0: held on, it walks on) */
        cur->keys = 0;
        cur->tx = cur->ty = 0;
        cur->touch &= ~1;
    } else {
        sLkHeld &= raw.keys;
        cur->keys &= ~sLkHeld;
    }
    bit = why != 0; /* (a record only masked is no lock's: slot 0 keeps it, see Coop_LockPly) */
    if (F < COOP_LS_MEET) {
        sLkRaw[F & 31] = raw;
        sLkMute = (sLkMute & ~(1u << (F & 31))) | bit << (F & 31);
    }
    for (f = lo; f <= hi; f++) {
        sLkRaw[f & 31] = raw;
        sLkMute = (sLkMute & ~(1u << (f & 31))) | bit << (f & 31);
    }
}

/* Coop_NsStep, slot 0's record for frame F in place: a lock still on gets
   the sample back for this console's menus (a message box, the level-clear
   screen and the cutscene read slot 0 from the stage, before the actors). */
extern "C" void Coop_LockOut(s32 F, PlayerInputRecord *r) {
    const CoopLsIn *raw = &sLkRaw[F & 31];
    sLkPly = 0;
    if (((sLkMute >> (F & 31)) & 1) == 0 || Coop_LockWhy() == 0)
        return;
    r->keys = raw->keys;
    r->touch.x = raw->tx;
    r->touch.y = raw->ty;
    r->touch.touch = raw->touch & 1;
    /* (a cutscene script: CheckInput already gives the players nothing but
       the presses and the stick the script itself puts there, kept) */
    sLkPly = gRunningKuppaScript == 0;
}

/* Coop_NsOwnRun, before our player's update: its controller as the neutral
   record makes it on the other console (CheckInput with nothing held). */
extern "C" void Coop_LockPly(void) {
    ControllerInput *c = &gControllerInputs[0];
    if (!sLkPly)
        return;
    sLkPly = 0;
    c->held = 0;
    c->pressed = 0;
    c->mag = 0;
    c->nx = 0;
    c->ny = 0;
    c->ang = sDPadAngles[0];
    c->touching = 0;
    gPadData[0].held = 0; /* (CountMashInputs reads the d-pad's presses there) */
    gPadData[0].pressed = 0;
}
