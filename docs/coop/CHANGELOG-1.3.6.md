# Super Mario 64 DS - Co-op Edition: v1.3.6 (draft)

Changes since v1.3.5 (tag `v1.3.5`).

## Crash and freeze screens

- The bottom screen's text keeps a blank column on each side: its first
  and last columns were cut by the screen's edge (the C of CO-OP, PC, LR).
  The longest lines fit: the level's name and its area, star and process
  are now on two rows, and a function's name is cut short before its
  offset (Coop_FixStarSelIc+20), not the offset.
- The plain text screen (a crash inside an interrupt) no longer runs past
  the right edge: it gives the repository as RoxasYTB/sm64ds-coop, after
  "report it on GitHub:".
