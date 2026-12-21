# Super Mario 64 DS - Co-op Edition: v1.3.5

Changes since v1.3.4 (tag `v1.3.4`). The co-op version is now v1.3.5
(COOP_PROTO 0x0135): v1.3.5 does not pair with v1.3.4 or older, every console
needs it (the error screen of v1.3.4 says so, VERSION MISMATCH).

## Crash and freeze screens

- When the game crashes (a bad memory access, a jump to no code, an
  undefined instruction), the console now shows THE GAME CRASHED instead of
  stopping on whatever was on screen. In a co-op session, when the game
  stops moving for 6 seconds (the main loop stuck, not waiting for a frame),
  it shows THE GAME FROZE. Both screens look like the error screens of v1.3.4:
  the title in the game's big letters, waving, and a short text in the
  game's language (English, French, German, Italian, Spanish): take a photo
  of both screens, report it on GitHub, then turn the console off and on.
  They play the "LOADING GAME DATA..." chime, then the link error alarm.
- The bottom screen lists what a bug report needs: the version, the kind of
  crash, the PC and LR registers with the function names under them, the
  address the access went to, SP, CPSR, the thread, the calls under the
  crash (return addresses found on the stack, with their names), the level
  (number, name, area, star), the actor running, the frame, the game's
  process, the player number and HOST or GUEST.
- The names come from a symbol table written into the ROM's unused padding
  at build time (`tools/crash_syms.py`, about 310 KB, after the last file:
  no file of the ROM moves). The crash screen reads it from the cartridge
  at crash time. Code in an overlay is named from that overlay's own table
  (the overlay loaded at that address).
- At the bottom, a CODE of 34 letters and digits in groups of four holds
  the main fields (version, kind, PC, LR, address, actor, level, overlays)
  and a check. `tools/crash_decode.py CODE --rom ROM` prints them back with
  the names, from a photo or a typed code (G reads as 6, O as 0, I and L as
  1). The code carries the version, and the ROM's table its own: given
  another version's ROM, the tool refuses the names (they would be wrong
  ones) and says which version it needs. The game itself names nothing
  from a table of another build.
- If the crash screen itself cannot come up (a crash inside an interrupt,
  or a second crash while it loads), a plain text screen in the debug font
  shows the same details, without the function names (the cartridge, which
  holds their table, cannot be read at that moment).
- The bug report template asks for a photo of both screens and the code.
- Both screens cover the co-op session, from the LOADING GAME DATA screen
  after HOST or JOIN on. A crash before that (on the title screen or the
  menus) still stops on the picture.
- Memory: nothing while the game runs. At a crash or a freeze, the screen
  borrows the actor index's pool (8 KB) for its buffers (its thread's
  stack, the exception's stack, the text) and the actor lookups fall back
  to the list. The code itself takes about 6 KB.

## Checked

- In the Coop Lab, on purpose (a debug command): a data abort, a prefetch
  abort, an undefined instruction, a busy loop and a thread asleep for
  good, in a level and in the lobby, in English and French; and a data
  abort inside an interrupt (the plain screen). Each code decoded back to
  the same values with `tools/crash_decode.py`.
- The Coop Lab's melonDS runs the game with its JIT, which handles a data
  abort wrongly (the block goes on after the abort). Crashes were tested
  with the interpreter (`LAB_CACHE=1`). melonDS's BLX to no code also
  loses the jump's target; the screen finds it again from the register.
- The whole battery on the final debug build: the 40-level sweeps in 2
  and 4 players 40/40, the warp sweep in 4 players (no worse than 1.3.4),
  the same state on every console (2P, 4P), the exits by the host and by
  a guest, the courtyard runs; no error, crash or freeze screen. One run
  of the host's exit (1 in 20) saw a fingerprint mismatch right after the
  level's start, repaired; v1.3.4 shows the same kind.
- The release build in French (the tightest heap): two consoles pair in
  v1.3.5 and play.

## Known issues

- melonDS with its JIT recompiler on (off by default) runs on after a bad
  memory access instead of stopping, so the crash screen may not come up
  there, or come up later. The interpreter (the default), and real DS
  consoles, stop at the crash.
- The game itself is the same as v1.3.4: its known issues are still there
  (Castle Courtyard's Boos in 4 players, the star select screen when the
  host leaves, #20 on TWiLight Menu++), and the issues reported after
  v1.3.3 (#25 to #30) are not fixed in this version.
