# Super Mario 64 DS - Co-op Edition: how it works

How the co-op keeps two to four consoles in step, and what it changes in the
game. For playing, see the [README](../../README.md).

## How it works

The sections below were first written for two players (1.0 and 1.1), so they
often say "both consoles" and "the other player". From 1.2 the same design
runs with up to four: the host's console relays every guest's input to the
others, and each console runs every player of its level. The
[1.2 changelog](CHANGELOG-1.2.md) has the details.

### The idea: the same game on both consoles

Super Mario 64 DS already knows how to run several real players in one level:
VS mode does it with up to four Yoshis. The co-op build uses the same
approach in the adventure. When both players are in the same level, each
console runs both players with the real player code, and the only thing
that travels over the air every frame is each player's controller (buttons,
stick, touch screen, camera angle). Same inputs, same starting state and the
same "random" numbers mean both consoles compute the same world: enemies,
platforms, coins and stars need no special network code.

This is called *lockstep*. In practice:

- Inputs with a small delay. A console's own input is applied 2 frames
  late (67 ms at 30 fps; 3 frames for the very first shared frame). That
  gives the other console's packet time to arrive, so a normal frame never
  waits. Each packet repeats the last 6 frames of input and is sent twice,
  so one lost packet costs a vblank at most.
- Frame F only runs once both inputs for F are here. If a packet is late,
  the game holds the picture instead of letting the two consoles drift
  apart; a frame that had to wait reads your buttons after the wait. The
  console that fell behind catches up one quick frame at a time, mostly in
  calm moments (pause, message box, door). After about 5 seconds with
  nothing from the other side, the session ends.
- Shared randomness. The random number generators are reseeded to the same
  fixed values whenever a new scene is about to be created, and again at the
  moment the two players meet, so whatever objects roll at their creation
  comes out the same on both consoles. In a session, each level object also
  draws from its own stream (made from the frame and its ID), so one object
  that differs does not shift the rolls of all the others.
- A fingerprint now and then. Every 30 frames each console sends a checksum
  in three parts: the random state, the level objects, and the objects
  spawned since the level began (dropped coins and the like). A mismatch
  means the two worlds diverged; it is logged with the part that differs,
  and both consoles list their objects so the difference can be found (a
  bug to fix), not patched over.
- The other player's "truth". Each console also sends where its own player
  really is after each frame (position, angle, animation, state, speeds). If
  the copy running on the other console differs, the difference is applied
  to the copy, speeds included, so it does not slowly drift. When the copy
  cannot reproduce what happened (a ledge, a pole, a door or a talk that only
  answered on the owner's console), it is *held*: it runs no logic of its
  own and plays the owner's animation at the owner's frame until the two
  states meet again. The truth also carries the state's timer and step
  (sleep stages, crouch, ledge) and, in a talk, which NPC is talked to.

The lockstep part of the packet is 108 bytes and takes the place of the
older per-enemy replication block, which is still in the code but stands
down when native sync is on. A further 200-byte room carries the mid-level
join transfer.

### Apart, each console plays alone

The two players do not have to stay together. When they are in different
levels, each console plays its own level alone and the other player simply
is not there. What is shared at all times is the save file: stars, flags,
opened doors, cannons. A console also broadcasts a small description of its
level (a "blob", three bytes per frame): which level, coins, red coins,
silver stars, which star it is playing, the level's event flags, and what
has been collected, killed or broken.

### Making the game symmetric

The game was written for one local player: `gPlayers[0]`. The camera, HUD,
pause menu, message boxes and many objects look only at that slot. The
co-op keeps that rule: on each console, `gPlayers[0]` is that console's own
player, and the other one is `gPlayers[1]`. The screens and menus then work
unchanged. Everything that decides the *world* had to stop depending on
"which slot is local", and instead use a fixed order shared by both consoles
(the wireless ID: host 0, guest 1):

- Update order. On the guest, its own player is moved behind the other
  one in the execute list, so both consoles update host first, then guest,
  and collisions between the two players resolve the same way.
- Off-screen culling. Retail freezes or skips objects that are off screen
  or far from the camera. Each console has its own camera, so under co-op
  this is decided from the distance to the nearest player, and nothing is
  skipped just for being out of view (as in VS). The camera's own result is
  kept for drawing only.
- "Towards the camera". Items that pop out of a `?` block (a cap, a
  feather) are aimed using the camera. They now use the camera angle of the
  player nearest to the block, which both consoles know from the inputs.
- The fingerprint, spawn spots and doors are all ordered by wireless ID,
  not by local slot.

## What we changed

### Networking and link

- A new wireless layer. Co-op runs its own link on the DS wireless
  library (parent/child "MP" mode, its own game ID, port 4). From 1.2 the
  host takes up to three children, and relays what each sends to the
  others. The retail VS wireless functions are left as empty stubs.
- No Download Play. Each DS runs its own copy of the game. The retail
  Download Play file share (WFS) and the wireless block transfer (WBT) code
  are stubbed, and the space they used now holds the co-op runtime and part
  of the world sync, so the game's main `.bss` keeps its retail size.
- The VS lobby, reused. The VS lobby screens (recruit screen, player
  slots, nicknames) now run over the co-op link. Nicknames travel in the
  lobby packets. The guest sees the host's lobby but cannot operate it.
- The guest's waiting screen. The guest shows the Download Play "LOADING
  GAME DATA..." screen until the host has picked its file, with the lobby's
  connecting beep looping. The VS course archive and heap that screen loads
  are freed right away, because keeping them corrupted the heap later.
- The host's save goes to the guest. In the lobby, the host's save file
  (and its slot number) is sent to the guest, who plays that file. The guest's
  own character is stored in a spare byte of the host's file. The guest's
  console never writes that file to its own cartridge: its own three files
  stay as they were (up to 1.3.2 a guest's save, or the save that followed
  the host's, wrote the host's file over the guest's file in the same slot,
  issue #10).
- Saving stays in step. During play, one word of the save is sent each
  frame and merged on the other side (flags, cannons, stars), in a session
  too: a key door, a cap tutorial or Lakitu's talk done by one counts for
  both. Each player's lost cap stays their own. When a guest saves (message
  box, course clear or Save & Quit), the host saves the shared file too,
  about two seconds later, even mid-session.
- Saves in the background. A save used to freeze the game (and so both
  consoles) for about a third of a second. A background thread now writes
  only the 32-byte pages of the cartridge's save chip that changed, the main
  copy first, then the backup copy, which is not touched until the main one
  checks out: a power cut leaves one valid save, old or new.
- Link icon. The VS lobby's antenna and bars show in play at the bottom
  left of the top screen ([screenshot](../screenshots/network-icon.png)).
  The bars take the worst of the radio level, the time spent waiting for the
  other console, the gaps between its packets and the frames with no packet;
  they drop at once and rise one bar at a time. The empty icon blinks when
  the link is lost. It shows only in play with another player linked: not
  in the rooms screen, JOINING... or YOU ARE, nor for a host playing alone.

### Sessions that start mid-level

- No reload and no waiting room. Entering a level, a console starts
  playing it alone at once. When the other console is in the same level, a
  *session* starts right there: the guest begins, the host joins as soon as
  it sees the guest waiting.
- Each player stays where they are. Frame 0 of the session is wherever
  each player stands. The other player appears 3 frames later on both
  consoles, and the random generators are reseeded at that same frame.
- Catching up. What the other console made disappear before you arrived
  (coins, red coins, 1-ups, defeated enemies, broken boxes) disappears here at
  once; later differences are applied about a second late, once both have
  had time to run the same events. The arriving player also takes the star
  already loaded by the other.
- Object states the "gone" table does not hold are sent too: how far a
  post or signpost has been pounded, and whether the Chain Chomp is free
  (only ever "further", never their side effects like coins or cutscenes).
- The rest of the level, without a freeze. While both play, the two
  consoles compare every level object block by block, a few objects each
  frame. The one that was there first sends the blocks that differ, and both
  consoles write them on the same frame. Coins dropped by enemies and blocks
  are rebuilt the same on both (up to 36), and iron balls and water bombs
  are cleared on both with their spawners reset.
- A session ends when one player leaves the level, never shows up, or
  stops answering; the other just keeps playing alone.

### Players

- The other player is a real player in a session, not a copy pasted from
  packets. Outside a session it is hidden.
- Health is the owner's. Each player's health comes from their own
  console. A damage or heal that only one world gave the copy is undone once
  both sides have been stable for a moment.
- Death is the owner's. Retail kills the level for everyone when any
  player dies. Now the other player's death restarts only their console; here
  the copy waits for the session to end.
- Pause and talks. A paused player stands still on both consoles from the
  same frame. The pause state rides in the input.
- No input leaks. While your pause menu, a message box, a cutscene, the
  level-clear screen or a level change holds your player, the other console
  gets neutral input for you. A button still held afterwards counts only
  once released.
- Held poses. Hanging from a ledge, on a pole, asleep, crouching or in a
  door: the other player shows the right animation at the right frame, even
  if you joined in the middle of it.
- The head. The other player's first-person look (R) turns its head on
  your screen too, rebuilt from its controller
  ([screenshot](../screenshots/first-person-view.png)), and in a dialog its
  head tilts toward who it talks to.
- Eggs. A Yoshi's carried egg follows it to the meeting. The guest's
  Yoshi is red (VS colours), so its eggs and their shards are recoloured red.
- Counters. Coins, red coins and stars collected in a session add up on
  both consoles.
- Camera shake. The other player's ground pound shakes your camera as
  your own would.
- Cannons. Retail hides the cannon while you are in it: you only see the
  aiming view. When the other player is in a cannon, your console now draws
  the cannon itself (the same barrel model as the Bob-omb Battlefield
  cannon), out of its hole, turning and tilting with their aim at the same
  frame as their console ([screenshot](../screenshots/cannon.png)). You
  never see your own cannon: your aiming view is the retail one. The aim is
  rebuilt from their controller on both consoles, the way the cannon camera
  computes it, so the shot lands the same on both.
- One player per cannon. A cannon the other player is in (or within 200
  units of it) refuses you, the same way on both consoles; if both enter on
  the same frame, the host's player gets it. While it is occupied the cannon
  is solid (the Bob-omb Battlefield cannon's collision), so you bump into it
  instead of dropping in.

### Stars

- Same star or different stars. Picking a different star of the same
  course loads a different set of objects, so the two cannot share it: each
  plays alone until both are in the same star again. The castle and courses
  without a star select always match.
- The other player grabs a star. Only the collector dances and leaves the
  level. On your console the star vanishes, the collect freeze is undone, the
  other player's dance is still shown (with the star in their hands), and the
  level goes on.
- Silver stars and message stars stay in lockstep. Silver stars carried by
  an actor (Jango's, the one on the Chain Chomp's chain) have no ID of their
  own, so they are tracked through their carrier: one taken over there is gone
  here.
- Peach's castle stars show their "save?" message only to the collector.

### Doors

- Plain doors. Retail doors only serve the local player, so the other
  player's door opening never happened on your console and their copy
  drifted. A plain door now takes whichever player reaches it first (ties by
  wireless ID), identically on both consoles, and the other player's door
  swing does not move your camera or change which rooms you see.
- Character doors. They also run for the other player: the swap to the
  new character, then the swing. A door whose character the other player
  already is acts as the white door (no change), so the two cannot pick the
  same character through doors.
- Star and key doors. The other player's unlock plays on your console too
  (the star that comes out, the key, the turn). The door's save bit is set at
  the first frame of the unlock instead of the last, so nobody finds it locked
  again mid-animation. "N stars" and "no key" refusals stay on their console.
  A key door the other player opens opens on your console too
  ([screenshot](../screenshots/key-door.png)), and a star door counts the
  stars of the player who walks in.
- Late doors. If the other player went through a door before your console
  caught up with them, they go through it late, the door already at the
  right point of its swing.
- Big star gates now also open for the other player (implemented, not
  tested yet).

### Caps

- Caps on the ground. The cap manager decided which caps exist by
  looking at `gPlayers[0]` only, so each console showed the other player's
  caps and hid its own. It now sees a neutral player, so every cap shows on
  both consoles (and on the map); who may take a cap is decided per player at
  the moment they touch it. A cap taken by one player is gone for the other.
- Caps on Goombas and Boos. Retail does not create a cap-wearing enemy
  whose cap belongs to the nearest player. In co-op they are always created.

### Dialogs, NPCs and minigames

- Message boxes are local. A box opens only for the player who talks, and
  the camera follows only them. When the box closes, the talker moves on at
  the same frame on both consoles: each console counts its closed boxes in
  its input.
- Signs read the talker's own buttons; the owl carries and narrates only
  for its own player.
- NPC talks on both consoles. When the other player talks to the Bob-omb
  Buddy, King Bob-omb, a castle Toad or a sign (on a pole or a wall), the
  talk also starts on your console, even if their copy was held, and both
  move on at the same frame. The Buddy's cannon opens on both on the same
  frame and only the talker's camera pans to it
  ([screenshot](../screenshots/bob-omb-buddy.png)); King Bob-omb does not
  take the watcher's camera; Toad's star comes out once. The NPC is named in
  the talker's truth by its level ID. A talk you meet more than 8 frames
  after it began stays on the talker's console only.
- The rec room cupboard and the rabbits' keys. The other player's answer
  was read from your console's stale message state, which could send *you*
  into the minigame menu. Now their talk ends as "no" on your side; the
  minigame menu and the save banner belong to the talker's console, and the
  session ends when that console changes scene.
- Yes/no NPCs that start something for everyone (Koopa the Quick, the
  racing penguin): the talker's answer travels with its closed-box count, and
  the NPC reads it on the other console too, so the race starts on both at the
  same frame.

### Voices and sounds

- The other player's voice. The game only loads the local player's voice
  files, so the other one was silent unless both played the same character.
  In a session, the other character's voice files are loaded above yours in
  the sound heap, as long as room remains for the music loaded later.
- "YOU ARE" now says the line a character says walking out of its door,
  instead of VS mode's Yoshi voice, when the figure is Mario, Luigi or Wario.
- The other player's music is theirs. Their power-up and state music,
  their system jingles (star fanfare, mega mushroom, star door, pipe...),
  their music volume dips and their low-health alarm play on their console
  only. Their cap change no longer reloads their power-up music over yours,
  and their sleep no longer zooms your camera.
- Voices load with the level, so meeting the other player or passing a
  character door no longer reloads them (no stutter).

### HUD and bottom-screen map

- Icon sheet. Co-op loads the VS bottom-screen icon sheet, whose player
  icons are Yoshis coloured per player. A real Yoshi keeps them.
- Real heads. For a Mario, Luigi or Wario, the story-mode map heads are
  copied into tiles the VS sheet leaves empty. Your head is drawn big, the
  other player's at half size.
- Cap composition. An icon is two aligned 32x32 layers: the head (with its
  own hair colours) and, when wearing someone else's cap, that cap in its
  owner's colours. Both layers scale together, so nothing slips at small
  size. The story sheet's "Mario in Luigi's cap" overlays do not fit, so the
  VS cap of that colour is used instead.
- Life icon in the player's colour (host green, guest red), with the
  story palettes kept in a free palette row for Mario, Luigi and Wario.

### Lobby and "YOU ARE"

- The lobby figures wear the characters saved in the host's file (body,
  cap head and the game's unused per-character lobby animations).
- The second player walks in on both consoles at about the same time.
  "Touch to start" stays locked until every figure stands idle at its slot.
- The guest sees the host's name on the first line from the start, not its own.
- "Practice alone?" is replaced by "Start the game?" where the text fits.
- "YOU ARE" now appears directly in the live lobby: no "One moment
  please...", no fade, the same dressed figures. The local figure raises
  its hand under the arrow; the bottom screen shows the star select's big
  head for Mario, Luigi or Wario. The guest's arrow stays on its own figure
  until the fade.

### Main menu and new files

- No "Adventure" button. Solo adventure is gone: its button is moved off
  screen and made untouchable, and the d-pad only moves between HOST (the
  old VS button) and JOIN (the old Rec Room button). A file picked any
  other way starts as the co-op host.
- HOST opens the save selector in a green co-op mode, then the lobby.
- New co-op files skip the intro (the "Dear Mario" letter and Lakitu), and
  the two players start 300 units apart on the castle grounds instead of one
  inside the other.

### Memory

- Relocatable link. The decompilation's build kept every object at its
  retail address, so code could not grow. The build now turns the ~2900
  fixed addresses into offsets relative to their neighbours (byte-identical to
  retail before anything moves), links freely, then shifts every overlay by
  the same amount and patches the few boot values the linker does not
  relocate (overlay ceiling, heap start, static constructors). Two "pointers"
  inside a particle texture that were really texture bytes had to be
  removed from the relocation list.
- Where co-op lives. The new code (`mods/extra`) goes into the main
  binary, after its code, data and `.bss`; the overlays sit after it. In the
  1.0 build that moved the overlays and the start of the heap 44,512 bytes
  (about 43 KB) up from retail; the 1.1 build moves them
  102,944 bytes (about 101 KB; 108,320 with the debug log). Hot code (math, matrices, coins) runs from
  the ARM9's fast internal memory (ITCM).
- Size discipline. Files that replace a retail function (`mods/*.cpp`)
  keep their retail size; only `mods/extra` can grow, and large bodies are
  moved there behind a 4-byte jump. Co-op code is compiled as Thumb where it
  is not speed-critical.

### Performance

- Measured with two players: a steady 30 fps (17,506 timer ticks per frame on
  average for 17,476 expected, worst 17,778, no slow frame). The co-op's own
  per-frame work is about 0.6% of a frame.
- Running the second player costs CPU, as in VS mode, which already runs
  four players.
- 1.1: objects neither player's camera sees run the game's lighter off-screen
  path again (both consoles rebuild both cameras from the inputs, so they
  agree); idle coins take a short path; shadows, particles and bones that
  only the other console shows are skipped; the other player far away is not
  drawn; player animations stay in memory (48 files) instead of being read
  from the cartridge at every change; saves no longer block the game. The
  last user test showed no visible frame drop (melonDS).

### Hardware notes

- Each DS boots its own copy from its own card; Download Play is not used.
- Every console must run exactly the same build: the packet and blob formats
  change between versions.
- The debug journal writes to an emulator-only debug port, which a real DS
  ignores; release builds (`COOP_DEBUG 0`) drop it entirely.
- See [Real hardware](../../README.md#real-hardware) in the README for what was played on real
  consoles.

### What was removed

- The solo adventure entry and the solo start.
- Download Play, WFS and WBT code, and the retail VS wireless functions
  (stubs only).
- Test helpers: the test level, the test unlocks of doors and characters
  (doors and characters now follow the save, as in the base game), the
  forced hold in Yoshi's mouth, automatic button presses, and a simulated
  START.
- Debug-only code behind switches: the journal (`COOP_LOG`, -2.2 KB when
  off), the crash and hang detector (only with `COOP_LOG`), and the frame
  profile (`COOP_PROF`, off).

### Known limitations

This list dates from 1.1. The current one is in
[KNOWN-ISSUES.md](KNOWN-ISSUES.md), the latest release notes and
the [open issues](https://github.com/RoxasYTB/sm64ds-coop/issues).

- Bosses can go out of sync.
- Two players with the same character cut each other's voices; in the castle
  and some levels only part of the other player's voices fit in sound memory.
- The big rabbit, the cap switches and message stars: the answer is also
  read on the other console.
- Goombas and Boos carrying a cap may pick differently when both players are
  at exactly the same distance.
- Moving platforms, Jolly Roger Bay's pillars, pushed blocks and "!"
  switches: 1.1's join transfer should now bring them in line for a player
  who arrives later; not checked one by one yet. Other spawners (Bullet
  Bills, the flying books) are not brought in line at a join.
- NPC talks: only the Bob-omb Buddy, King Bob-omb, castle Toads and signs
  are handled, and a talk met more than 8 frames after it began is not
  started on the other console.
- "Saved" shows before the bytes are on the cartridge: turning the console
  off in the next 0.5 to 2 seconds loses that last save (the previous one
  stays valid).
- Big star gates opened by the other player: implemented, not tested yet.
- The input delay is fixed: 2 frames with 2 players in a level, 3 frames
  (100 ms) with 3 or 4 (no adaptive delay yet).
- The giant mushroom and the map's bomb icon are missing from the VS icon
  sheet (the castle key's icon is copied in since 1.1).
- Bowser's keys are untested (both players may leave the level).
- In the lobby, the figures play Yoshi's idle animations.
- If a Yoshi swallows something in the first tenth of a second of a session,
  its egg can differ.

## Build details

The co-op builds on the readable decompilation (sm64ds-decomp-readable, the
[sm64ds-decomp](https://github.com/tangosdev/sm64ds-decomp) fork where the
`func_0201a4bc` / `data_0209d514` placeholders have real names:
`WaitForNextFrame`, `gVBlanksThisFrame`). Our files use its names, and each
`mods/*.cpp` is the readable file it replaces with our changes. That
repository is private until its video is out:
`./setup.sh --readable <its path or URL>` puts it in
`../sm64ds-deps/decomp-readable` at the pinned commit with
`patches/decomp-readable.patch`; then `./build.sh`.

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

The co-op code is in `mods/extra/` (`coop_native.cpp` for the lockstep and
the join transfer, plus `coop_talk`, `coop_save`, `coop_anim`, `coop_spawn`,
`coop_music`, `coop_head`, `coop_net`, `coop_lock`, `coop_door`,
`coop_flags`, `coop_pace`, `coop_actors`, `coop_two`, `coop_four` for the
4-player link, `coop_prof`...),
`mods/wbt_*.cpp` and `mods/wireless_session.cpp`; `docs/coop/` holds the design
notes, the changelog and the test list, and
[`docs/coop-debug-codes.html`](../coop-debug-codes.html) the debug codes.
