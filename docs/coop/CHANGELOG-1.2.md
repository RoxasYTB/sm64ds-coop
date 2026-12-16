# Super Mario 64 DS - Co-op Edition: v1.2

Changes since v1.1 (tag `v1.1`, commit `5d62f43`). The headline: **2 to 4
players**. Everything 1.1 did for the other player now works for up to three
other players.

This release has been tested in melonDS: up to four linked instances, and
the Coop Lab (see For modders), which runs every level with 2 and with 4
players at a DS's own speed. The final build went through all 40 levels
with 2 and with 4 players there, with no crash. The frame rate of every
level with 2 and with 4 players is in the release notes. It has not been checked on
a real DS yet.

> **Compatibility.** v1.2 does not pair with v1.1, in either direction. A
> v1.2 host uses a new wireless game ID, so a v1.1 console never finds it,
> and a v1.2 guest only looks for that new ID, so it never finds a v1.1
> host. Every console in the game must run the same v1.2 patch.

## Added

- **2 to 4 players.** One host and up to three guests, each on their own DS
  with their own patched ROM. The host's console relays everything between
  the guests, so all of them stay in step with each other.
- **The lobby takes four.** Up to four figures walk in, each wearing the
  character saved for that console in the host's file. "Touch to start"
  stays locked until every figure stands idle at its spot.
- **Sessions of 2, 3 or 4 inside a level.** Players in the same level and
  the same star play it together; the others play their own level alone, as
  in 1.1. A player who enters a level that others are already playing joins
  them straight away. The newcomer's copy of the level (enemies, objects,
  dropped coins and the like) is brought in line in the background while
  everyone keeps playing, with three or four consoles too.
- **Leaving a game of 3 or 4.**
  - A guest switches off or goes out of range: the others keep playing
    together after a short pause (about half a second).
  - The host switches off: the guests' session ends at once, each plays on
    alone, and they get a "Host disconnected... Restart your DS to start a
    new game together." message. A DS game cannot pass the host role to
    another console, so the game ends there.
- **Several Yoshis, one colour per console.** The host's Yoshi is green, the
  guests' are red, blue and yellow, as in VS mode. Each Yoshi's eggs, the
  shards of its eggs, its life icon and its head on the bottom-screen map
  are in its own colour.
- **One Mario, one Luigi, one Wario.** A character door for a character that
  another player is already playing acts as the white door (no change), for
  any number of players. Any number of players can be Yoshi.
- **The cannon goes back down after a shot.** In the base game the cannon
  sinks out of sight in a few frames while nobody can see it. Now every
  player sees it put away: the barrel tilts back down from the shot's aim,
  the cannon turns back to its resting angle, then sinks as slowly as it
  rose, with its sounds. It takes about 3.5 seconds, the same on every
  console, and the cannon takes no new rider until it has sunk.
- **The consoles fix a disagreement themselves.** If the consoles ever end
  up disagreeing about a level after a join, they now start the catch-up
  again on the same frame, and the level is made the same everywhere. With
  three or four players, the consoles that agree decide which one is
  brought back in line.

## Changed

- **Input delay.** In a level shared by two players, the input delay is
  still 2 frames (67 ms at 30 fps), as in 1.1. When three or four players
  share a level it is 3 frames (100 ms): a guest's input reaches the other
  guests through the host, and 2 frames left no room for that extra hop
  (the game kept waiting for inputs, about 22 fps).
- **Everything 1.1 did for "the other player" now works for each of them**:
  NPC talks and signs, doors (key doors, star doors, late doors, big star
  gates), the head following the first-person look, held poses, cannons and
  one rider per cannon, shared progress, the other players' music and
  jingles staying on their own console.
- **The others are drawn up to 6000 units away** (was 2000). Beyond that,
  a player is left out of your screen but stays on the map.
- **Players who enter a level together no longer land inside each other.**
  Each console loads a level on its own, so every player came out of the
  same entrance spot, inside the others, and they pushed each other around
  differently on each console (in Tall, Tall Mountain they slid off the
  mountain together). Where the level has spots for several players, each
  player now lands on their own.
- **Players standing exactly on top of each other** are pushed apart the
  same way on every console.
- **Meeting in a level.** When a session starts, each other player now
  appears exactly where and in the state their owner is in. Before, they
  started in a default pose and were corrected a few frames later, and
  enemies that react to players (the Boos in the Castle Courtyard) could
  react differently on each console.
- **Voices.** In a game of 3 or 4, the voices of every other character in
  your session are loaded, as far as sound memory allows.

## Performance

Measured in the Coop Lab, which runs the game in melonDS at a DS's own
speed (a DS Lite's 67 MHz CPU with its caches), not on a real console.

- **With 2 players, every level runs at 30 fps** (at least 29.7 fps over a
  full run of all 40 levels, players standing and moving).
- **With 4 players, 36 of the 40 levels run at 29.3 fps or more.** The
  largest run below it: Hazy Maze Cave about 26 fps, Wet-Dry World and
  Jolly Roger Bay about 27, Tick Tock Clock 28 to 29 (players standing at the
  level's start; it varies with what they do). In this game every console
  runs every player and every object of the level, so four players cost
  far more than two. The first test builds of the 4-player code ran these
  levels at 22 to 26 fps.
- **A late frame no longer waits for the next screen refresh.** When a frame
  takes a little more than its time, the next one starts at once instead of
  sleeping until the next refresh, and the picture is shown at the next
  refresh. In heavy 4-player levels this raised the frame rate by 2 to 5 fps.
- Objects nobody can see cost less: coins at rest that are off your screen
  are no longer posed for drawing, and more of the per-object co-op work
  (who sees what, the nearest player) is done once per frame.
- Collision checks between objects, and the ground checks under moving
  platforms and in level geometry, skip pairs that cannot touch sooner, and
  repeated ground checks at the same spot are remembered within a frame.
  The results are the same as before.
- The rippling painting (Hazy Maze Cave and the castle) computes the same
  ripples with less work: it was about a fifth of a 4-player frame there.
- The per-object checks run for every object every frame (nearest player,
  who sees it, the view culling test) were rewritten in assembly with the
  same results, about 1.4 % of a 4-player frame.
- A sound mixing routine, the object list lookups and many small co-op
  routines were rewritten to be faster, and more of them run from the DS's
  fast internal memory.
- The background catch-up after a join costs less per frame (fewer objects
  compared per frame, smaller pieces).

## Fixed

- **Enemies and objects that differed between consoles**, found by running
  every level with 2 and 4 players:
  - **A Goomba that could stay frozen on one console** while it walked on
    the others, after players joined a level one after another (found in
    Jolly Roger Bay with four players). Before the session's first shared
    frame, each console decided which objects were awake from its own idea
    of where the other players were. Now each object keeps its state until
    every console knows every player.
  - A player arriving while the previous newcomer's catch-up was still
    running cut that catch-up short; part of the level stayed different.
  - **Water rings in Dire, Dire Docks** (the manta's and the ones that rise
    from the floor) were each console's own; they are now the same on all.
  - Boos, Skeeters (through the water level's wave in Wet-Dry World),
    schools of fish, birds, butterflies, 1-up mushrooms, rolling rocks,
    Dorrie, the Wiggler and the Shifting Sand Land blocks are now made the
    same on every console when someone joins. Shots in flight (Snufits,
    Fly Guys, Bowser's flames), lava fountain bubbles and ice block shots
    are cleared on every console at a join.
  - Objects broken or caps taken on one console before a join stayed on
    the newcomer's.
  - An object brought in line over two frames could run one frame half
    old, half new, and stay off for good (Grindel in the pyramid).
  - **Rolling rocks in Hazy Maze Cave with 3 or 4 players.** When a player
    joined, the catch-up could write a rock's state into a rock that had
    already fallen off the level (its memory was free by then), or into
    another rock on one console only, and one console then had a rock (or
    the star rock) somewhere else. The catch-up now checks that an object
    is still in the game before it writes into it or removes it, finds
    rocks made during the catch-up by their place among the rocks at that
    moment, and no longer re-sends rocks that every console already made
    the same way. In the test runs Hazy Maze Cave with 4 players went from
    a disagreement in about one run in three to none in 13 runs, and the
    Grindel in the Shifting Sand Land pyramid with 2 players from one in
    every run to none.
- **Bowser's opening speech in his three battle arenas.** Bowser starts
  talking on the level's first frame, before the consoles have met, so on
  each console he spoke to that console's own player, and the other players
  walked in free. The consoles then disagreed about Bowser from the first
  seconds of the fight (found with 2 and 4 players). Now every player is
  held for the speech on every console, as in the base game. The player
  Bowser faces reads it, and everyone is let go on the same frame when it
  is closed. This also works for a player who arrives while the speech
  box is open, and for a console that gets Bowser from the catch-up only
  after it met the others (with 4 players its copies of the others stayed
  out of the speech, and the consoles disagreed about Bowser when it
  ended, in about one test run in three; none in 6 runs now).
- **A Yoshi carrying an egg into a level with 3 or 4 players.** The egg
  trails Yoshi as each console has him (another player's Yoshi is a copy,
  corrected a little late), so it stood a few steps apart on each console
  and the consoles' check found them different every 5 seconds, each time
  bringing the level back in line for nothing. The check now counts an egg
  that trails its Yoshi without its place.
- **A crash when Yoshi had an object in its mouth** at the moment the
  catch-up removed that object.
- **Running out of memory with four players.** In Bob-omb Battlefield and
  Whomp's Fortress the game could stop when a level loaded. The lobby's
  figures are now freed before play, and memory the DS's second processor
  never uses is put to work as spare room.
- The catch-up's tables are now sized to the level, so they fit in the
  castle too.

## Removed

- The 1.1 two-player link is no longer used: 2 players now run the same
  link and code as 4 (the old link is still in the source, unused).

## Known issues

- **Not checked on a real DS yet.**
- **4 players in the largest levels run below 30 fps** (about 26 to 29,
  see Performance).
- **Rare disagreements between consoles**, found by the test runs: now and
  then one object (a Koopa in Tiny-Huge Island, a Goomba in Tick Tock
  Clock, a Snufit's shot, a butterfly) ends up different on one console,
  mostly while players die or leave the level. The consoles notice it
  within a few seconds and fix it themselves (the level is brought back in
  line, as described under Added), so play goes on, but the object can
  jump once. In the final test runs (every level, several runs) it showed
  up on about six levels with 4 players, and on none with 2 players.
- **After a repair in a game of 4**, the console brought back in line can
  take up to about 20 seconds before its next check (no effect on play).
- **A short pause when someone joins or leaves a game of 3 or 4**: about a
  tenth of a second when a player arrives in a level others are playing,
  about half a second when a guest switches off. A shorter wait could drop
  a console that is only loading.
- **When the host switches off, the game ends for everyone** (see Added).
- From 1.1, still true: "Saved" shows before the save is on the cartridge
  (wait about 2 seconds before switching off); a talk with an NPC met more
  than 8 frames after it began stays on the talker's console only.

## For modders

- **Minimal repository.** The repository now holds only the co-op's own
  files (`mods/`, the co-op headers and configs, our tools, docs) and the
  Coop Lab (`lab/`). The decompilation and melonDS are pinned dependencies:
  `./setup.sh` fetches the decompilation at its pinned commit into
  `../sm64ds-deps` and applies `patches/decomp.patch`; `lab/setup.sh` does
  the same for melonDS. `./build.sh` copies our files into that checkout
  and builds there. The ROM is the same, byte for byte.
- **Faster build: about 35 to 50 seconds** (was about 170), with the same
  ROM bytes: a faster object file reader, fewer and parallel link passes,
  and the decomp tools' slow loops rewritten.
- **The Coop Lab (`lab/`).** Four melonDS consoles linked in one program,
  driven from a web page: each console's screens, a 3D view of the level
  with every object, per-console performance at a DS's own timing, crash
  and freeze detection, reproducible reruns from a saved moment, and
  scripts to run a lobby and every level with 2 or 4 players.
- **One debug switch.** `COOP_DEBUG` in `include/coop.h` turns on the debug
  journal, an FPS and ping counter under the lives and the debug level warp
  together. Release builds have it at 0.
