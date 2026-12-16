# Super Mario 64 DS - Co-op Edition: v1.3.1

Changes since v1.3 (tag `v1.3`, commit `424c940`). A fix release: the game
code is the same as v1.3 (ARM9, ARM7 and every overlay byte-identical), and
v1.3.1 pairs with v1.3 in any game.

## Fixed

- **Black screen when entering the rec room** (the 1-star door on the castle's
  first floor, [issue #1](https://github.com/RoxasYTB/sm64ds-coop/issues/1)).
  The build emptied two pictures it took for VS-mode-only files,
  `data/picture/for_vs_cross.bmd` and `data/picture/for_vs_island.bmd`, but
  the rec room shows them, and the game stops (`OS_Terminate` in
  `SharedFilePtr::Load`) when it loads a file of 8 bytes or less. The console
  that went through the door froze on a black screen and the others lost it.
  Both pictures are back, and `data/Y_vs_wait_1P.bca` too (not proven to be
  read outside VS mode, 4 KB). Only the three VS stage archives stay emptied.
  Reproduced and checked in the Coop Lab with 2 players: one player in the
  rec room and the other outside, and both in it.

Every console should update: a v1.3 console still freezes when its own
player enters the rec room.
