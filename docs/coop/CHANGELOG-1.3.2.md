# Super Mario 64 DS - Co-op Edition: v1.3.2

Changes since v1.3.1 (tag `v1.3.1`, commit `61bbefd`). A fix release for the
issues reported on v1.3 and v1.3.1. The game code changes: v1.3.2 does not pair
with v1.3 or v1.3.1, every console needs it.

## Fixed

- **White screen in Sunshine Isles** ([#2](https://github.com/RoxasYTB/sm64ds-coop/issues/2)).
  The build still emptied the three VS stage archives (`vs1.narc`, `vs2.narc`,
  `vs4.narc`), but adventure levels 42, 43 (Sunshine Isles) and 51 load them,
  and the game stops on an empty file. Nothing is emptied any more (the ROM
  still fits in 16 MiB). Checked in the Coop Lab with 2 players in the three
  levels.
- **White screen on HOST or JOIN after Save & Quit** ([#8](https://github.com/RoxasYTB/sm64ds-coop/issues/8)).
  Quitting left the wireless link up and the session state set, so the next
  HOST/JOIN waited forever. Back on the title screen, the console now shuts
  the link down (`WM_Reset` then `WM_End`, waiting up to 0.5 s) and clears the
  session state as at boot. Checked in the Coop Lab: quit on both, then a new
  game with the same and with swapped roles.
- **The other consoles after one quits** (#8). The "disconnected" message used
  to stay up forever. Now, when the link is gone, A closes it: the host plays
  on alone, a guest goes back to the title screen and can join a new game.
  New texts: "Partner disconnected... Press A to go on playing alone." and
  "Host disconnected... Press A to go back to the title screen."
- **Softlock with the key rabbit at the start** ([#3](https://github.com/RoxasYTB/sm64ds-coop/issues/3),
  [#4](https://github.com/RoxasYTB/sm64ds-coop/issues/4)). The rabbit's talk and
  key went to the player closest to it, not to the one who caught it, so a
  second player nearby could take the key or end up stuck in the talk. The talk
  and the key now go to the player who caught the rabbit, and a player left
  waiting on a rabbit that is gone is let go. Fixed from the code (the
  catch could not be driven in the lab), to be confirmed.
- **Cap face after a second cap** ([#5](https://github.com/RoxasYTB/sm64ds-coop/issues/5)).
  The face texture is set again from the character's file each time a cap
  changes the character, so a lost and re-taken cap no longer shows a wrong
  face. Fixed from the code, to be confirmed. The jingle on the second cap
  is the game's own behaviour (solo too).
- **A player still shown with an old cap** ([#6](https://github.com/RoxasYTB/sm64ds-coop/issues/6)).
  When two players meet again in a level, the other console now sets the
  copy's character from the owner's current one, so a player who lost a cap
  (dying, for example) no longer comes back as the cap's character.
  Fixed from the code, to be confirmed.
- **Frozen after Yoshi's tongue** ([#7](https://github.com/RoxasYTB/sm64ds-coop/issues/7)).
  A player caught by another Yoshi's tongue while the other console no longer
  had them in the mouth stayed stuck in the "in Yoshi's mouth" state. They are
  spat out (or let go if that Yoshi is gone). Fixed from the code, to be confirmed.
- Hardening for [#6](https://github.com/RoxasYTB/sm64ds-coop/issues/6) (going
  through the ice block in Cool Cool Mountain): the level transfer to a late
  console no longer copies the collision registration of moving collision
  objects. Not reproduced yet, more details asked on the issue.

## Good to know

- v1.3.2 does not pair with v1.3 or v1.3.1: every console must update.
- Everything else (known bugs included) is as in v1.3.
