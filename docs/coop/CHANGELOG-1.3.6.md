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

## Code

- coop_native.cpp is in 29 parts by subject (mods/extra/coop_native/),
  still one translation unit: the ROM is byte for byte the same.
- The co-op's names follow the readable decomp's convention: functions
  coop_snake_case (the crash screen and the decoder show them so), file
  statics s_snake_case, globals g_coop_snake_case, types CoopPascalCase,
  their abbreviations spelled out (Wx transfer, Ns sync, Cr crash...).
  The ROM is byte for byte the same but for the crash screen's name table.
  The list of the old and new names: tools/renames/R1-coop-names.tsv.
