# Super Mario 64 DS - Co-op Edition: v1.4.1

Bug fixes for v1.4.0, and new HOST and JOIN buttons. Every player needs to update: v1.4.1 does not pair with v1.4.0.

| Your game | Its SHA-1 | Result SHA-1 |
|---|---|---|
| Europe (En,Fr,De,Es,It) | `1367529f2cb23e76ef295cb1727333ae8f0a6cd7` | `7d2825f20f2f7b31a193906603fcd4250936d94f` |
| USA (Rev 1) | `7bf8a92b259e303899851034d85c531ccdc532e2` | `aa95bdd1e4737b2691dad627d77648d64fd39855` |

## Crashes

- **The ending**: the game could crash after the last Bowser, right before the final scene. The shadow of a player from Bowser's level was still in the game's list when the castle loaded (for [#65](https://github.com/RoxasYTB/sm64ds-coop/issues/65)).
- **Yoshi eating an enemy that gives a coin** (a Fly Guy, a Piranha Plant): the other player's console could crash. It received a copy of that coin with no player to follow (for [#66](https://github.com/RoxasYTB/sm64ds-coop/issues/66) and [#68](https://github.com/RoxasYTB/sm64ds-coop/issues/68)).
- **The credits with nds-bootstrap or a flashcard**: the game could run out of memory and stop in the middle of the credits, in the Hazy Maze Cave or Rainbow Ride scene (reported by Generic Bowser Fan on the beta). See below.

## nds-bootstrap and flashcards

nds-bootstrap (the program TWiLight Menu++ uses to start games) and some flashcards stay in the console's memory while you play. They can use up to about 150 KB that the original game never touches. The mod used that space as a reserve when it was free, so it had less room on those setups.

- When memory runs out while a level loads, the mod now gives back 80 KB of its own instead of stopping.
- A big picture in the credits is no longer held in memory twice when there is no room for it.
- All our tests now run with that memory taken, as on those consoles.
- **Confirmed on real consoles**: Generic Bowser Fan watched the whole ending on two of them, up to THE END, with the last beta. This release is the same ROM.
- Levels load faster from an SD card, from the second level you enter: the sounds every level shares stay in memory instead of being read again each time, and the game's list of files is read far less often. In our lab, with an SD card of a plausible speed, a level loads about half a second faster (2.8 to 2.3 seconds for Cool, Cool Mountain).
- We now also test with the real nds-bootstrap, started from an emulated SD card in our lab, like TWiLight Menu++ does on a flashcart. TWiLight Menu++'s menu and the flashcart itself are not emulated.

## What the other players see

- A player who is jumped on is now flat on every screen, not only on their own (for [#70](https://github.com/RoxasYTB/sm64ds-coop/issues/70)).
- A player thrown by Wario no longer stays tilted on the other screens after landing (for [#69](https://github.com/RoxasYTB/sm64ds-coop/issues/69)).
- The clock in front of Tick Tock Clock should no longer spin like mad when you join a player who has been up there for a long time (for [#67](https://github.com/RoxasYTB/sm64ds-coop/issues/67)). We could not make it happen ourselves, so tell us if you still see it.
- A player who goes through a door walks with the door on every screen, instead of going twice as far and jumping back (for [#72](https://github.com/RoxasYTB/sm64ds-coop/issues/72)).
- A player grabbed by Wario stays in his hands on every screen, also after reading a sign or opening a star door (for [#73](https://github.com/RoxasYTB/sm64ds-coop/issues/73) and [#75](https://github.com/RoxasYTB/sm64ds-coop/issues/75)).
- A player who slides down a slope follows the slope on every screen (for [#74](https://github.com/RoxasYTB/sm64ds-coop/issues/74)).
- Bowser in another player's hands (for [#76](https://github.com/RoxasYTB/sm64ds-coop/issues/76)): he is shown held when he is dropped and grabbed again at once, and for a player who joins the fight during the hold. He no longer shakes when he is spun fast.
- The final scene runs at the same speed for everyone: a console that gets ahead slows down a little until the others catch up. The rabbits are no longer there, they ran on one screen and stood still on the others (for [#77](https://github.com/RoxasYTB/sm64ds-coop/issues/77)). During the credits, the consoles can still be slightly apart.

## The menu

- New HOST and JOIN buttons, in the game's own style and in its five languages, with lettering by **Thunder**. Thank you!
