# Super Mario 64 DS - Co-op Edition: v1.3.3

Changes since v1.3.2 (tag `v1.3.2`, commit `071d874`). A fix release for the
issues reported on v1.3.1 and v1.3.2 (#9 to #23), and faster joins with 3 and
4 players. The game code changes: v1.3.3 does not pair with v1.3.2 or older,
every console needs it.

## Faster

- 3-4 players: about 1.5 more fps standing in a busy level (Hazy Maze Cave, 4 players: 27.6 to 29.2 fps, measured in the lab in DS-time from one saved state). Objects far from every player now rest a little nearer at 3-4 players, and also at 2 players; coins and room flags read the players' positions once per frame; the nearest player is found on squared distances, with one square root at the end instead of one per player; an object's random seed is made only once it is sure to run this frame.
- Drawing: shorter display-list setup for every model (about 1 % of a frame at 2 and 4 players).
- Fewer detours in the session code: the collision list is built without moving the players' entries every frame, our hooks into the game jump straight to their code, and the particle, object-event and collision wrappers left from the old network mode are gone (a few tenths of a percent of a frame, Hazy Maze Cave, 4 players).
- 3-4 players: the players meet sooner after a warp or a painting: about 1.4 s less on average over 34 levels before all 4 play together (Bob-omb Battlefield 17.8 to 14.9 s, Rainbow Ride 19.8 to 16.2 s, Lethal Lava Land's volcano 25.5 to 18.2 s; the castle's Bob-omb Battlefield painting, 4 players at once: 20.5 to 17.9 s), measured in the lab in DS time. Each newcomer's list of what it already has (the world transfer's manifest) is about a third of its size: one check per object instead of one per 64 bytes, the same choice of what gets sent.
- Every speed-up keeps the consoles in step: the lab's same-state test compares the world fingerprint with each one on and off, with 0 difference.

## Fixed

- Softlock when a Yoshi swallows a player in an animation
  ([#19](https://github.com/RoxasYTB/sm64ds-coop/issues/19)). Another
  player's Yoshi could swallow a player collecting a key or a star, reading
  a message, entering the level, in a cannon or dying: the swallowed player
  stayed frozen and the Yoshi stuck with its tongue out. A player in one of
  these moments can no longer be swallowed.
- A guest's console overwrote its own save files with the host's
  ([#10](https://github.com/RoxasYTB/sm64ds-coop/issues/10)). A guest plays on
  the host's file, but every save on the guest (the pause menu's Save, a star,
  the copy made after each host save) went to the same slot of the guest's own
  cartridge: its file there was replaced by the host's, or an empty slot got a
  copy of it. Present since v1.0. The guest's cartridge now keeps its own three
  files: a save of the lent file is not written there, the host saves its own
  file instead. Checked in the Coop Lab with 2 and 4 consoles, the save files
  compared byte by byte.
- Red coins, silver stars and coins lost when a player leaves
  ([#16](https://github.com/RoxasYTB/sm64ds-coop/issues/16),
  [#15](https://github.com/RoxasYTB/sm64ds-coop/issues/15)). What each player
  collects is counted apart and summed. When a player left the level (a death,
  a star, the pause menu's exit, a door or a pipe), its part was dropped on the
  consoles that stayed, while the objects it took were gone: with red coins or
  silver stars taken by two players, the star could never appear. The leaving
  player's counts now go to the players who stay. Checked in the Coop Lab
  (leaving by a warp, the pause menu and a fall, and the issue's case: the
  eight red coins taken by both players, then the star by one of them).
- No pause menu while another player reads a message
  ([#11](https://github.com/RoxasYTB/sm64ds-coop/issues/11)). A sign or an NPC
  read by one player blocked START for everyone in the level. The pause menu
  now opens, the other player's message goes on.
- Softlock with Lakitu in front of the castle (#11). The locked main door
  calls Lakitu for the player who read it, but Lakitu went to the player
  nearest to it: with another player nearer, the reader got no message while
  Lakitu talked to the other one, or the reader stayed frozen for good when
  the other one stepped onto the bridge as Lakitu came down. Lakitu now always
  comes to the player of its own console (each console has its own Lakitu).
  Reproduced and checked in the Coop Lab with 2 and 4 consoles, both orders.
- Endless cap grab ([#14](https://github.com/RoxasYTB/sm64ds-coop/issues/14),
  #15). A player could take a cap of the character it already is (in Big
  Boo's Haunt, or a Yoshi wearing Mario's cap): the cap came back inside the
  player at once, was taken again, and the grab animation never ended. A
  player can no longer take a cap of the character it is now.
- A guest stuck in the lobby after the host left
  ([#9](https://github.com/RoxasYTB/sm64ds-coop/issues/9)). When the host's
  console went back to the title (or was switched off) while a guest waited in
  the lobby, the guest kept a dead lobby: its own name in the host's place,
  the host's figure gone, and no way out (a guest's lobby takes no keys). A
  new HOST then found nobody and started alone ("YOU ARE" with one Yoshi)
  while the guest still showed the old lobby. Two seconds after the host is
  gone, a guest now goes back to the title screen, where JOIN works again.
  Reproduced and checked in the Coop Lab with 2 and 4 consoles: the host
  restarted in the lobby, every guest back at the title, then HOST and JOIN
  again and the game started together.
- Two players entering a boss room a moment apart each fought their own
  boss ([#12](https://github.com/RoxasYTB/sm64ds-coop/issues/12)). A boss
  starts its intro the moment a player lands in its arena, and no two games
  merge once a fight has begun: half a second was enough. In the six boss
  arenas (Bowser's three, Goomboss, King Boo, Chief Chilly) the boss now waits
  before its intro while another player is on the way (warping in, standing
  in the arena with its boss not started, or still in the room just left, up
  to 8 seconds; 10 seconds at most), then starts on the same frame on every
  console: one fight together. A player who comes after the fight began
  plays its own fight, as before, and no longer tries to join the running
  one (in 4 players that could break the group's session during Bowser's
  intro). Checked in the Coop Lab with 2 and 4 consoles arriving one after
  the other, and by walking through the pipes one player at a time.
- A console joining a running game: lag, coins out of step, the star
  counter raised for everyone
  ([#18](https://github.com/RoxasYTB/sm64ds-coop/issues/18)). A console that
  joined once the host was in a level took the host's in-game data as its
  save file, and the star sharing then added its random stars to every
  console's file. A late console now plays the host's file from its first
  frame, as a console that joined in the lobby does: the same stars,
  characters, doors, keys and cannons (its lobby waits a second or so for
  the host's save data), with no star added anywhere. Its own save files
  stay untouched, and its saves go to the host's file on the host's console
  (#10). And when two guests met while the host
  played alone elsewhere, the world data between them never got through the
  host: the meeting was given up after 30 seconds and made again, over and
  over (the lag, the coins). The host now passes it on even when alone.
  Checked in the Coop Lab with the issue's setup (one player in the castle
  grounds, two in Bob-omb Battlefield, then a fourth console joining).
- A console joining a running game: 21 stars on a new file, and the host
  shown as Mario ([#21](https://github.com/RoxasYTB/sm64ds-coop/issues/21)).
  Reported on v1.3.2, and the same cause as #18: the late console took the
  host's in-game data as its save file, so random stars (21 there, 7 in the
  lab) and characters' unlocks went into every console's file. That part is
  fixed with #18. One more place still read that data: the lobby's figures
  on the joining console, where the host's figure could show Mario on a new
  file. They now show the character each player plays (a figure waits until
  that player's data is all in: half of it could still show Mario). Checked in the Coop
  Lab with new files (3 consoles, the third joining once the others played;
  a guest switched off and joining again): v1.3.2 gave 7 stars and Mario
  unlocked in every file, now 0 stars and the host's own Yoshi in the lobby.
- Jolly Roger Bay: walking under water
  ([#22](https://github.com/RoxasYTB/sm64ds-coop/issues/22)). The game keeps
  one water height for the level, and every player's check wrote it. A
  player near the cave's pool (its surface far below the sea's) set it for
  the others: a swimmer in the bay was then "above the water", fell to the
  floor and walked there, and never found the surface again. Each player now
  keeps their own. Checked in the Coop Lab (one player in the bay, the other
  at the cave's pool; hit by the clam under water).
- Big Boo's Haunt, the Boo with Luigi's key: no text for Yoshi, and stuck
  with more players
  ([#23](https://github.com/RoxasYTB/sm64ds-coop/issues/23)). The Boo stops
  the player it speaks to, but opened its text box on the player nearest to
  it a moment later: another player, who was not in a talk, so the box never
  closed and the fight never started. The box now opens on the stopped
  player. Two of the Boo's lines for Yoshi are empty in the game (Yoshi
  cannot get there alone): Mario's lines are shown instead. And the mirror's
  Luigi in that level copies each console's own player, which the consoles'
  state check counted as a difference: it is now left out. Checked in the Coop Lab with Mario and
  Yoshi (Yoshi talking, Mario beside the Boo).
- Sunshine Isles ([#15](https://github.com/RoxasYTB/sm64ds-coop/issues/15)):
  a player who came while Lakitu had thrown Spinies got none of them, so the
  two Lakitus threw on different clocks and the game ran apart again every
  few seconds. The Spinies now come with the rest of the level.
- Castle, upper floor: the objects that only cue the music no longer count
  in the consoles' state check, since each console's sound engine ends them
  at its own time (false divergences near the doors, also in v1.3.2).
- Castle doors, star doors and teleporters in a group: a door showing one player its message (too few stars, no key, "only Mario") no longer ignores the other players on that console, so a star door's unlock now happens on every console instead of on one (an extra unlock star). Teleporters (Bob-omb Battlefield's warps) now move every player on the same frame on all consoles; before, another player's copy waited a few frames for its owner's position. A console joining while Hazy Maze Cave's rocks rolled no longer gets a fallen rock's data copied onto a live rock, which crashed it (4 players). Checked with the Coop Lab warp sweep on 2 and 4 consoles.
- Shifting Sand Land, 4 players: a console joining near the Pokeys sometimes had a Pokey's body part removed to match the other consoles, but the Pokey still pointed at it, and leaving the level then crashed that console. The part now leaves its Pokey first, as when it is knocked off.
- Lethal Lava Land: a console joining the level sometimes had one puzzle piece (the one at death id 40) sliding 5 frames off the other consoles, or with the wrong piece kind, and the consoles then went out of step. The piece's timer, state and kind share one word, which the world transfer mistook for a video memory pointer and did not copy. They are now copied as plain values. Checked with 10 joins in the Coop Lab, all pieces equal on both consoles, and the warp sweep on 2 and 4 consoles.
- Castle Courtyard, 4 players: the Boos went out of step in 2-3 sessions out
  of 5 (also in v1.3.2). A Boo's hit box follows its body's animation, and
  the game computes that pose only while the Boo is drawn: each console's
  camera draws other Boos, so each console's Boos had their hit box from the
  last frame it drew them (1-2 units apart in height). The pose is now made
  from the Boo's animation frame every frame, drawn or not, the same on
  every console. Checked in the Coop Lab (4 consoles, the courtyard 10
  times: 3 sessions out of 10 still out of step, see Known issues).

## Coop Lab

The test harness only, not the game.

- The debug ROM's mailbox also runs in a game played alone, and
  LAB_LANG sets the consoles' firmware language (2: French).
- The warp sweep's teleports now move a player at the same session
  frame on every console (the debug ROM's cmd 7), instead of on its own
  console only.
- The fast sweep used an old copy of its warp script, without the
  fixes for the Castle Courtyard (its Continue) and the entrances of Dire,
  Dire Docks and the Tower of the Wing Cap: those levels and Lethal Lava Land (its
  entrance faces a sign, read by the warp's own A) were "wait" in every
  sweep, never measured. Harness only, not the game: they are measured now.
- Coop Lab: a teleport asked by the warp sweep (cmd 7) is dropped when the
  level changes, and accepted only in a running session: one left pending
  moved a player in the next level on one console (a false divergence in
  the 4-player sweep, Shifting Sand Land).
- The play bench lost Bowser's levels and Tiny-Huge Island
  ("wait" there and in every level after): its walks and jumps made the
  players fall off level after level until the GAME OVER screen, where no
  player is left for the next warp. A lab warp now gives the lives back
  (4), as it gives the health back. Two more "wait" causes, also the
  harness: a console whose star select stopped on another star (its
  cursor starts on the save's first missing star; the bench now holds
  LEFT there and asks star 1 everywhere), and a warp asked during a
  death's fade, which the lab drops (asked again after 6 s). Harness only,
  not the game: the 4 players meet in every Bowser level and on Tiny-Huge
  Island.
- exit4.py, the pause menu's Exit Course in a session (2 and 4
  consoles, the host or a guest leaving): the leaver lands in the castle,
  the others play on together (no difference when a guest leaves, and
  with 2 consoles), and the leaver joins them again when it comes back.
  It picks the first star at the star select (its cursor starts on the
  save's first missing star: a console back at another star meets no one,
  as it should, other objects there).

## Not reproduced

- Crash after King Whomp ([#13](https://github.com/RoxasYTB/sm64ds-coop/issues/13)).
  Tried in the Coop Lab (2 and 4 consoles): a player falls off the fortress
  (into the void, or onto the ground below) during the fight, the other one
  beats the king and takes its star; the fallen player also coming back into
  the level during the fight, with Mario, Luigi, Wario and Yoshi in both
  roles. No crash. More details asked on the issue.
- Sunshine Isles ([#17](https://github.com/RoxasYTB/sm64ds-coop/issues/17)).
  The white screen there is #2, fixed in v1.3.2. Checked again through its
  painting in the room next to Mario's painting (the game in French), alone
  with each of the four characters and with 2 and 4 consoles, arriving
  together and one after the other, the five silver stars taken (2
  consoles), then back in: no crash.
- From #15: moving platforms out of place after a player joins a level.
  Not reproduced yet. (The stuck Big Boo dialogue as Yoshi is #23, fixed.)

## Known issues

- Castle Courtyard, 4 players: the Boos can still go out of step right
  after the players meet (3 sessions out of 10 in the lab). A player met in
  the middle of a jump is "held" on the other consoles (shown at the newest
  position its owner sent), one frame older on a console its packets reach
  later; a Boo choosing between two players at almost the same distance can
  then fly to a different one there.
- 4 players, the host leaves with the pause menu's Exit Course: its castle
  loading keeps it silent for more than 30 vblanks, the three others end
  their session (log 247) and start a new one together, which went out of
  step in 3 runs of 5 in the lab. The same in v1.3.2. A guest leaving, or
  2 players, is fine.
- An original DS (DS Phat) hosting through nds-bootstrap (TWiLight Menu++)
  can crash in Bob-omb Battlefield when a guest's Yoshi swallows a Goomba
  ([#20](https://github.com/RoxasYTB/sm64ds-coop/issues/20)). Not seen in
  melonDS, nor on a DSpico without TWiLight Menu++.
- Everything else in [KNOWN-ISSUES.md](KNOWN-ISSUES.md) is as in v1.3.2.

## Good to know

- v1.3.3 does not pair with v1.3.2 or older: every console must update.
- Saves: every player plays the host's save file, and only the host's
  console writes it. A guest's own three files stay untouched, whether it
  joined in the lobby or during the game, and a save made on a guest (the
  pause menu, a star) is written to the host's file on the host's console.
- Built on the readable decompilation's new tree (commit `9320100`): our
  files use its new file, symbol and variable names (`tools/readable_port.py
  port`, then `follow`, from its rename registers) and its own build. The game is the same: checked in
  the Coop Lab against the previous build (same-state test, fast and warp
  sweeps, 2 and 4 consoles).
