# Super Mario 64 DS - Co-op Edition: v1.3.8

Changes since v1.3.7 (tag `v1.3.7`). The co-op version is now v1.3.8
(COOP_PROTO 0x0138): v1.3.8 does not pair with v1.3.7 or older, every console
needs it (a v1.3.7 guest shows VERSION MISMATCH).

## Rooms: the host opens a room, guests pick one

Before, the guests could only join the one game nearby, and only before it
started.

- Host: HOST, then a save file. The host waits in its lobby (WAITING FOR
  FRIENDS...) and its room is listed at once on every console nearby. The
  guests walk in as before. CONTINUE (green, A) starts the game with whoever
  is there, alone or not. BACK (red, B) takes the room down and goes back to
  the title.
- Guests: JOIN opens LOOKING FOR A GROUP..., the list of the games nearby, one
  row per room, as in PictoChat. Each room has a letter (A, B, C...) in its
  own colour, the host's name, the life icons of its players and how many
  play in it (2/4). Past 4 rooms, a scroll bar. The top screen shows the
  players of the room you point at. A (or a tap) joins, B goes back to the
  title. With no room nearby, WAITING FOR A HOST... waits for one.
- After JOIN, JOINING... until the game comes in, then your character walks
  in, YOU ARE, and you play. A full room (4/4) plays an error sound and
  cannot be joined.
- A game already started can be joined: the new player arrives in the castle
  grounds. During the opening of a new file, they wait on JOINING... until it
  is over.
- A host who plays alone (CONTINUE with nobody in, or after everyone left)
  keeps its room open, and others can join later. In v1.3.7 a guest who
  tried stayed on LOADING GAME DATA.
- Every text is in the 5 languages.

![The host in its lobby with BACK and CONTINUE, a guest who joined it, and a third console on JOIN with room A, 2/4](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/rooms-lobby.png)

## When a player leaves

- CONNECTION LOST: a guest whose host is gone (in a level or in the lobby)
  presses A to go back to the title, and HOST or JOIN work again. Before, the
  screen said to turn the console off and on.
- The host plays on when its guests leave, with no box to close. When one
  guest leaves, everyone else plays on, and the room is open again.
- A player who leaves during a star's dance or a talk no longer leaves the
  others frozen.
- When the host goes BACK from its lobby, the guests in it get CONNECTION
  LOST and the others see the room leave their list.

![A guest whose host left: CONNECTION LOST, then A and the title](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/connection-lost.png)

![The host after its guest left: it plays on](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/host-alone.png)

## Smaller changes

- The link icon only shows in play, with another player linked: not on the
  rooms screen, JOINING..., the loading screens, the lobby or YOU ARE, and
  not for a host who plays alone.
- A player who joins (or comes back) is never shown for a moment in the
  wrong body: they could flash as Mario where a red Yoshi arrived.
- Back on the title after HOST or JOIN (BACK from the rooms or the lobby,
  A on CONNECTION LOST, or a soft reset), the title opens on Mario's face,
  as at power-on: on Yoshi's face, the game could stop, out of memory, 30
  to 90 seconds later.

## Fixes

- The glowing white rabbit ([#46](https://github.com/RoxasYTB/sm64ds-coop/issues/46)):
  when one player caught it, the rabbit stayed in its save question on the
  other consoles, its music still on. Now it ends there as a "no" does, and
  the console of the player who caught it asks and saves.

- Stuck behind Mario's door ([#48](https://github.com/RoxasYTB/sm64ds-coop/issues/48)):
  with two Marios in the game, a Mario who became Yoshi at Mario's door came
  out in front of a door turned white. Its "locked" message opened on a
  player who could not talk, stuck behind the door for good. Now a character
  door stays as it was while its player goes through it.

  ![Before: a second Mario turns into Yoshi at Mario's door and stays stuck there](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/fix48-before.png)

  ![Fixed: the red Yoshi comes out into the hall](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/fix48-fixed.png)

- A guest's character after a save ([#47](https://github.com/RoxasYTB/sm64ds-coop/issues/47)):
  a Luigi wearing Mario's cap was saved as Mario at the host's next save,
  and came back as Mario. Now the character is saved, not the cap.

- A crash with the caps on the map ([#47](https://github.com/RoxasYTB/sm64ds-coop/issues/47), [#49](https://github.com/RoxasYTB/sm64ds-coop/issues/49)):
  a cap's place on the bottom-screen map could still point to something
  that was gone, and the game crashed (seen in Shifting Sand Land and in
  Tiny-Huge Island). Now such a place is given back as soon as nothing holds
  it. The crash code of [#50](https://github.com/RoxasYTB/sm64ds-coop/issues/50)
  (Tall, Tall Mountain) is the same one. If this crash still happens to you
  on v1.3.8, please tell us in the issue.

- The rabbits' colours, again ([#37](https://github.com/RoxasYTB/sm64ds-coop/issues/37)):
  with 3 players, a player who came into a room after another could see a
  dark rabbit instead of Luigi's green one. The colours were copied from the
  console that sent the world, but each console keeps the rabbit's picture at
  its own place in its video memory. Now each console uses its own.

  ![v1.3.7, 3 players, Luigi came in last: a dark rabbit on Mario's console](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/fix37-v1.3.7.png)

  ![Fixed: Luigi's green rabbit](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.8/fix37-fixed.png)

- The host's freeze when a guest switches off: on real consoles (reported
  on the Discord, 4 Yoshis in the castle, v1.3.6), the host could freeze
  when a guest turned its console off. The guest leaving was counted as a
  save, and the host wrote its file just as the link let go. Now only a real
  save saves.

- Silver stars: after the 5th silver star, the world could stay frozen
  (enemies and objects still, no star could be taken). Fixed.

- Memory lost at the character doors: each time you left the castle, a
  character door turned white by another player's character kept a few KB
  of memory (8 to 12 KB per console with 4 players), until the game stopped,
  out of memory. Fixed.

- A third guest coming in late could overwrite memory in the lobby (the
  players' names). Fixed.

## Tested

- In the Coop Lab, each fix on the case of its issue, in 2 and 4 players:
  #46, #48, #47, #37 (v1.3.7 with 3 and 4 players), the host's freeze (a
  guest who saved switches off), and the doors' memory (the memory stays the
  same over 4 trips in and out of the castle).
- The rooms: one to five hosts at once (letters, scroll bar), joins one at
  a time up to 4/4, a full room, a host who quits, a guest who leaves,
  joining during the opening, and the host's BACK and CONTINUE with 0 to 3
  guests.
- On the final test build (the lab's controls on, its logs off): the level
  sweeps in 2 and 4 players, levels 1 to 40: 40 out of 40 in both, at 30 fps,
  with no error, crash or freeze screen.
- The release build in French, the language with the least memory to
  spare, in 2 and 4 players: the consoles pair, play the castle grounds
  (moved by the lab's bot), and every console sees every player at the same
  place.
- These checks found a crash: after JOIN or HOST then BACK, the title left
  alone for 30 to 90 seconds stopped the game, out of memory. Fixed before
  the release: once the co-op has run, the title opens on Mario's face, as
  after a soft reset. The title then stayed up for 3 minutes every time,
  for the host and the guest, in English and in French.
- A v1.3.7 guest joining a v1.3.8 host, and a v1.3.8 guest joining a v1.3.7
  host, show VERSION MISMATCH.

## Known issues

- Open, for the next version: a crash when entering Hazy Maze Cave (#51),
  red coins coming back after a respawn in Luigi's level (#52), the water
  levels of Wet-Dry World (#53), and two players with the same character,
  through the character doors (#54) or a Save & Quit (#55). Still open,
  waiting for a photo of the crash screen or a way to make it happen: the
  crashes in Lethal Lava Land (#33).
- The caps' crash (#47, #49, #50) is guarded, but we could not make it
  happen in the lab: please tell us if you still see it.
- The lost cap: a few rare cases are listed in
  [KNOWN-ISSUES.md](https://github.com/RoxasYTB/sm64ds-coop/blob/v1.3.9/docs/coop/KNOWN-ISSUES.md#lost-cap-v137).
- melonDS with its JIT recompiler on (off by default) runs on after a bad
  memory access, so the crash screen may not come up there.
- The other known issues of v1.3.4 are still there (Castle Courtyard's
  Boos in 4 players, the star select screen when the host leaves).
