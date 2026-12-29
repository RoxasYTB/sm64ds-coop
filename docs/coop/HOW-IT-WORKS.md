# Super Mario 64 DS - Co-op Edition: how it works

How the co-op keeps two to four consoles in the same level, as of 1.4. For
playing, see the [README](../../README.md).

Up to 1.3.9 the co-op ran in *lockstep*: every console waited for everyone's
buttons before each frame. That design, and the list of what it changed in the
game, are in [this page as it was in v1.3.9](https://github.com/RoxasYTB/sm64ds-coop/blob/v1.3.9/docs/coop/HOW-IT-WORKS.md).

## The idea

Each console runs the whole level with the game's own code, and its own player
from its own buttons, at once. It never waits for another console. What it
cannot know by itself comes from the others in three ways:

- **Truths.** Every frame, each console sends the state of its own player: place,
  angle, speed, animation, cap, what it holds. On the other consoles that player
  is a *puppet*: the game's real player object, whose own code does not run. It is
  put where its owner says, carried on by its last step for the time the packet
  took, and eased when the next one comes.
- **Events.** What must arrive once and in order: an enemy hit, a star taken, a
  switch pressed, a door opened. Each packet carries the oldest ones again until
  every console has them. A lost packet can delay an event, never lose it.
- **Snapshots.** The state of an object that moves on its own (an enemy, a boss, a
  lift), from the console that decides for it. They are never sent again: the next
  one is newer.

## Who decides

One console decides each thing, and the others play its result.

- **Your player: your console, always.** An enemy hurts you only if it touches you
  on your own screen.
- **What your player does to the level: your console.** A stomp, a punch, a coin, a
  star, a grab, a door, a talk. The others receive the hit and play it with the
  game's own code, as if your puppet had hit the object there.
- **What an object does on its own:** the console of the player who holds it, or of
  the nearest player. For the rest of the level, the *authority*: the player who
  has been there the longest. When they leave, the next one takes over, with their
  own copy of the level.
- **Two players on the same thing at once** (a cap, a star): the authority picks
  one, and every console shows that one.

The other consoles run the object too, and ease it toward its owner's snapshots.
Nothing on your screen stops to wait. The price is that another player, or an
enemy next to them, can be a little off for a moment.

What moves on a fixed course (lifts, platforms, the clock's hands) follows the
*level clock*: the frames since the authority came in, the same on every console.

An object born in play (a dropped coin, a thrown bomb, a lost cap) gets a number
from the console that made it, so every console speaks of the same one.

## Coming in, leaving, and the save

- A console that enters a level plays it at once. If others are already there with
  the same star, they show up within a second. It then receives what is gone
  (coins, enemies, boxes) and what has changed (switches, water, open doors,
  broken walls, races).
- Players in another level, or on another star of the same course, play on their
  own. Only the save is shared.
- A console that stops answering is let go after about 2.5 seconds. The others
  keep playing.
- Everyone plays on the host's save file, sent when they join. Stars, doors, keys
  and switches are merged into it as they come, and only the host's console writes
  it to its cartridge.

## What stays with one player

The camera, the message boxes, the cutscenes, the pause, the dance after a star
and its fanfare belong to the player who starts them. The others see that player
do it and keep playing. The one exception is the ending: every player who is in
the last arena plays a part in it, in the order of the lobby.

## What the game needed

Super Mario 64 DS was written for one player on each console, `g_players[0]`. The
co-op keeps that rule: on each console, slot 0 is its own player and the puppets
come after it, so the camera, the HUD and the menus work unchanged. Around it:

- each kind of object says what it shares (`CoopWorldClass`, in
  `include/coop_world.h`): its snapshot, its events, and who decides for it;
- a puppet's body touches nothing by itself, so nothing is ever hit twice;
- the pieces a level or a boss needs (Bowser's arenas, races, the big doors) are
  loaded with that level only, so they cost no memory elsewhere;
- the other players' heads, caps and voices are loaded next to yours, when there
  is room;
- the crash screen says what happened, on both screens, with a code to report.

## The link

- The consoles use the DS wireless library directly, in its parent and child mode.
  The host takes up to three children and relays what each sends to the others.
- Every packet repeats what the others may have missed. No packet is waited for.
- `COOP_PROTO`, in `include/coop.h`, is the link's version. Two consoles with
  different ones show VERSION MISMATCH.
- Download Play is not used: each console runs its own copy of the game.

## Memory

The build shifts the game's overlays to make room for the co-op's code: see
[relocatable-link.md](relocatable-link.md). A file that replaces a retail function
(`mods/*.cpp`) keeps its retail size. The rest is in `mods/extra/`. Every change is
measured with four players, in the levels that leave the least memory.

## Build details

The co-op builds on the
[readable decompilation](https://github.com/RoxasYTB/sm64ds-decomp-readable), the
[sm64ds-decomp](https://github.com/tangosdev/sm64ds-decomp) fork where the
`func_0201a4bc` / `data_0209d514` placeholders have real names:
`WaitForNextFrame`, `gVBlanksThisFrame`. Our files use its names, and each
`mods/*.cpp` is the readable file it replaces with our changes. `./setup.sh`
puts it in `../sm64ds-deps/decomp-readable` at the pinned commit with
`patches/decomp-readable.patch`; then `./build.sh`. Your own ROM and the
compiler are not included: the options at the top of `setup.sh` say where to
put them.

`tools/readable_port.py` is how the names got there: it replays the readable
decompilation's rename registers (`symbols/renames/*.tsv`) on our files,
nothing renamed by hand. `names` applies the first registers (it is
idempotent; `check` lists the old names left). `port` applies the later
ones (`R*.tsv`: file moves, then the snake_case names and their link
names, with the mangled names the tables miss found by address): each
register is a renaming of all its names at once, so `port` runs once per
decompilation commit and writes that commit to `config/readable-names.txt`.

The build is the decompilation's own (`tools/build`): `build.sh` builds the
stock objects once, then `tools/fast_mod_build.py` compiles our files, swaps
them in for their units and links the ROM the way the decompilation's
`build.sh mod` does (a relocatable link, the overlays moved up behind the
grown main binary, their signatures recomputed).

The co-op settings are in `include/coop.h`:
`COOP_DEBUG` 0 for a release build (no debug journal, no FPS counter),
`COOP_PERF` 1 for the measurement ROM. The Coop Lab (`lab/`, four linked
melonDS 1.1 cores in a web page) has its own `lab/setup.sh`.

The co-op code is in `mods/extra/` (`coop_native.cpp` for the sessions and the
puppets, `coop_world.cpp` for the shared world, plus `coop_talk`, `coop_save`, `coop_anim`, `coop_spawn`,
`coop_music`, `coop_head`, `coop_net`, `coop_lock`, `coop_door`,
`coop_flags`, `coop_pace`, `coop_actors`, `coop_two`, `coop_four` for the
4-player link, `coop_prof`...),
`mods/wbt_*.cpp` and `mods/wireless_session.cpp`; `docs/coop/` holds the design
notes, the changelog and the test list, and
[`docs/coop-debug-codes.html`](../coop-debug-codes.html) the debug codes.
