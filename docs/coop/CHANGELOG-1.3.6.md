# Super Mario 64 DS - Co-op Edition: v1.3.6 (draft)

Changes since v1.3.5 (tag `v1.3.5`).

## Crash and freeze screens

- The bottom screen's text keeps a blank column on each side: its first
  and last columns were cut by the screen's edge (the C of CO-OP, PC, LR).
  The longest lines fit: the level's name and its area, star and process
  are now on two rows, and a function's name is cut short before its
  offset (coop_fix_star_s+20), not the offset.
- The plain text screen (a crash inside an interrupt) no longer runs past
  the right edge: it gives the repository as RoxasYTB/sm64ds-coop, after
  "report it on GitHub:".
- The crash screen covers the whole game, not only the co-op session
  (v1.3.5 armed it at LOADING GAME DATA after HOST or JOIN). From the
  boot on (NitroMain: before the first overlay is loaded) a crash shows
  the plain text screen; from the game's first frame (the title screen,
  the menus, a game alone) the full one. On the Nintendo logo, while the
  game still loads its files, the full screen gives way to the plain one.
  Before NitroMain (the SDK's start-up), nothing yet. The freeze screen
  stays a co-op session's. Cost: 4 bytes of code, no memory.
- Out of a level, the bottom screen gives the scene instead of a level 0:
  SCENE BOOT, TITLE AND MENUS, LOBBY, DOWNLOAD PLAY (the guest's LOADING
  GAME DATA), STAR SELECT, START-UP (before the boot scene)...; out of a
  session NO SESSION instead of P1 GUEST. The code carries both (a byte
  more: 36 characters); tools/crash_decode.py reads them, and still reads
  the 34 characters of v1.3.5's.

## Code

- coop_native.cpp is in 29 parts by subject (mods/extra/coop_native/),
  still one translation unit: the ROM is byte for byte the same.
- The co-op's names follow the readable decomp's convention: functions
  coop_snake_case (the crash screen and the decoder show them so), file
  statics s_snake_case, globals g_coop_snake_case, types CoopPascalCase,
  their abbreviations spelled out (Wx transfer, Ns sync, Cr crash...).
  The ROM is byte for byte the same but for the crash screen's name table.
  The list of the old and new names: tools/renames/R1-coop-names.tsv.
