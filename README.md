# Super Mario 64 DS - Co-op Edition

Play the whole Super Mario 64 DS adventure with a friend: two DS consoles, one
castle, one save file. Each player keeps their own character, and stars, doors,
caps and items are shared between both consoles over local wireless.

> **Early test build.** Expect bugs. Please report them with the
> [issue tracker](../../issues), saying which level and what both players were doing.

<p align="center"><img src="docs/screenshots/bob-omb-battlefield.png" width="640" alt="Two Yoshis together in Bob-omb Battlefield, one on each console"></p>

*Bob-omb Battlefield with two players, one console on each side: something
the base game never allowed outside VS mode. Each bottom screen shows its own
player's head on the map, green Yoshi on the host and red Yoshi on the guest.*

**Video: coming soon.**

## What it does

- **Two players only (v1).** This first version supports exactly two players,
  host and guest. More players may come later.
- **Two players in the adventure.** The host plays on their own save file, the
  guest joins it. Each player picks their own character (Yoshi, Mario, Luigi,
  Wario) through the character doors, as in the base game.
- **Shared progress.** Stars, silver stars, coins, key and star doors,
  caps, signposts and the minigames are kept in step between the two consoles.
- **The other player is drawn live**: their animations, voice, cap, and their
  head on the bottom-screen map.
- **Separate stars stay separate.** If you pick different stars of a course,
  you play them on your own until you are back in the same one.
- New co-op files skip the opening letter and start both players side by side
  on the castle grounds.

## Screenshots

<table>
<tr>
<td width="50%"><img src="docs/screenshots/castle-grounds-both-consoles.png" alt="Castle grounds, both consoles"></td>
<td width="50%"><img src="docs/screenshots/castle-different-rooms.png" alt="Each player in a different castle room"></td>
</tr>
<tr>
<td><b>Castle grounds, both consoles.</b> Mario (host, left) and Luigi (guest, right) each play with their own camera; the bottom-screen map shows both heads with the real Mario and Luigi faces.</td>
<td><b>Free to split up.</b> The two players do not have to stay together: here Mario stands by the character doors in one room while Luigi walks down another hall. Each map still shows where the other one is.</td>
</tr>
<tr>
<td><img src="docs/screenshots/yoshi-eggs.png" alt="Green and red Yoshi with their eggs"></td>
<td><img src="docs/screenshots/yoshi-shell.png" alt="Yoshi riding a Koopa shell, seen on both consoles"></td>
</tr>
<tr>
<td><b>Two Yoshis, two colours.</b> As in VS mode, the guest's Yoshi is red, and so are its eggs.</td>
<td><b>Same world on both consoles.</b> The green Yoshi rides a Koopa shell: both consoles show the same moment.</td>
</tr>
<tr>
<td><img src="docs/screenshots/castle-together.png" alt="Mario and Luigi together in the castle"></td>
<td><img src="docs/screenshots/partner-disconnected.png" alt="Partner disconnected message"></td>
</tr>
<tr>
<td><b>Together inside the castle.</b> Mario and Luigi in Peach's castle at the same time, which the base game cannot do.</td>
<td><b>Link lost.</b> When the other console is closed, the session ends with a clear message instead of freezing.</td>
</tr>
</table>

## Get it

1. You need your own dump of **Super Mario 64 DS (Europe) (En,Fr,De,Es,It)**.
   It must match this SHA-1: `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`.
2. Download `Super Mario 64 DS - Co-op Edition (Europe) (En,Fr,De,Es,It).xdelta`
   from the [Releases](../../releases) page.
3. Apply it with an xdelta tool, for example
   [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/) in a browser, or:
   ```
   xdelta3 -d -s "Super Mario 64 DS (Europe) (En,Fr,De,Es,It).nds" "Super Mario 64 DS - Co-op Edition (Europe) (En,Fr,De,Es,It).xdelta" "Super Mario 64 DS - Co-op Edition (Europe) (En,Fr,De,Es,It).nds"
   ```

No ROM is provided here, and none will be.

## Play

Both players need the patched ROM, on two DS consoles (flashcart) or two
emulator instances linked for local wireless (melonDS: *Multiplayer > Launch new
instance*).

1. **Host:** in the main menu, choose **HOST**, then your save file.
2. **Guest:** choose **JOIN**.
3. Once the guest has walked in, the host touches **Touch to start**.

Both consoles must run exactly the same version of the patch.

<table>
<tr>
<td width="25%"><img src="docs/screenshots/ds-menu.png" alt="DS menu"></td>
<td width="25%"><img src="docs/screenshots/title-host-join.png" alt="Title screen with HOST and JOIN"></td>
<td width="25%"><img src="docs/screenshots/lobby.png" alt="Lobby"></td>
<td width="25%"><img src="docs/screenshots/you-are.png" alt="YOU ARE screen"></td>
</tr>
<tr>
<td><b>1. DS menu.</b> The patched cartridge shows its own icon (Mario and Luigi) and the title <i>Super Mario 64 DS CO-OP</i>.</td>
<td><b>2. Title screen.</b> The solo Adventure button is replaced by <b>HOST</b> and <b>JOIN</b>.</td>
<td><b>3. Lobby.</b> Both players walk in as the characters they play in the save file, here Mario and Luigi.</td>
<td><b>4. "YOU ARE".</b> Each console points at its own player, with that character's head and voice.</td>
</tr>
</table>

<table>
<tr>
<td width="50%"><img src="docs/screenshots/lobby-mario-luigi.png" alt="Lobby on both consoles"></td>
<td width="50%"><img src="docs/screenshots/lobby-saved-characters.png" alt="Lobby keeps the saved characters"></td>
</tr>
<tr>
<td><b>The lobby on both consoles.</b> Host and guest see the same lobby and the host's name.</td>
<td><b>Characters are remembered.</b> The lobby shows the character each player last used in this save (here Mario and the red Yoshi), not two Yoshis.</td>
</tr>
</table>

## How it works

### The idea: the same game on both consoles

Super Mario 64 DS already knows how to run several real players in one level:
VS mode does it with up to four Yoshis. The co-op build uses the same
approach in the adventure. When both players are in the same level, **each
console runs both players with the real player code**, and the only thing
that travels over the air every frame is each player's controller (buttons,
stick, touch screen, camera angle). Same inputs, same starting state and the
same "random" numbers mean both consoles compute the same world: enemies,
platforms, coins and stars need no special network code.

This is called *lockstep*. In practice:

- **Inputs with a small delay.** A console's own input is applied 3 frames
  late (100 ms at 30 fps). That gives the other console's packet time to
  arrive, so a normal frame never waits. Each packet repeats the last 6
  frames of input, so one lost packet costs nothing.
- **Frame F only runs once both inputs for F are here.** If a packet is late,
  the game holds the picture for a frame instead of letting the two consoles
  drift apart. After about 5 seconds with nothing from the other side, the
  session ends.
- **Shared randomness.** The random number generators are reseeded to the same
  fixed values whenever a new scene is about to be created, and again at the
  moment the two players meet, so whatever objects roll at their creation
  comes out the same on both consoles.
- **A fingerprint now and then.** Every 30 frames each console sends a checksum
  of the level objects' positions and the random state. A mismatch means the
  two worlds diverged; it is logged (a bug to fix), not patched over.
- **The other player's "truth".** Each console also sends where its own player
  really is after each frame (position, angle, animation, state, speeds). If
  the copy running on the other console differs, the difference is applied
  to the copy, speeds included, so it does not slowly drift. When the copy
  cannot reproduce what happened (a door or a talk that only answered on the
  owner's console), it follows the truth as a puppet until the two states
  meet again.

The whole lockstep packet is 108 bytes and takes the place of the older
per-enemy replication block, which is still in the code but stands down
when native sync is on.

### Apart, each console plays alone

The two players do not have to stay together. When they are in different
levels, each console plays its own level alone and the other player simply
is not there. What is shared at all times is the **save file**: stars, flags,
opened doors, cannons. A console also broadcasts a small description of its
level (a "blob", three bytes per frame): which level, coins, red coins,
silver stars, which star it is playing, the level's event flags, and what
has been collected, killed or broken.

### Making the game symmetric

The game was written for one local player: `gPlayers[0]`. The camera, HUD,
pause menu, message boxes and many objects look only at that slot. The
co-op keeps that rule: **on each console, `gPlayers[0]` is that console's own
player**, and the other one is `gPlayers[1]`. The screens and menus then work
unchanged. Everything that decides the *world* had to stop depending on
"which slot is local", and instead use a fixed order shared by both consoles
(the wireless ID: host 0, guest 1):

- **Update order.** On the guest, its own player is moved behind the other
  one in the execute list, so both consoles update host first, then guest,
  and collisions between the two players resolve the same way.
- **Off-screen culling.** Retail freezes or skips objects that are off screen
  or far from the camera. Each console has its own camera, so under co-op
  this is decided from the distance to the nearest player, and nothing is
  skipped just for being out of view (as in VS). The camera's own result is
  kept for drawing only.
- **"Towards the camera".** Items that pop out of a `?` block (a cap, a
  feather) are aimed using the camera. They now use the camera angle of the
  player nearest to the block, which both consoles know from the inputs.
- **The fingerprint, spawn spots and doors** are all ordered by wireless ID,
  not by local slot.

## What we changed

### Networking and link

- **A new wireless layer.** Co-op runs its own link on the DS wireless
  library (parent/child "MP" mode, its own game ID, port 4, room for two
  players). The retail VS wireless functions are left as empty stubs.
- **No Download Play.** Each DS runs its own copy of the game. The retail
  Download Play file share (WFS) and the wireless block transfer (WBT) code
  are stubbed, and the space they used now holds the co-op runtime and part
  of the world sync, so the game's main `.bss` keeps its retail size.
- **The VS lobby, reused.** The VS lobby screens (recruit screen, player
  slots, nicknames) now run over the co-op link. Nicknames travel in the
  lobby packets. The guest sees the host's lobby but cannot operate it.
- **The guest's waiting screen.** The guest shows the Download Play "LOADING
  GAME DATA..." screen until the host has picked its file, with the lobby's
  connecting beep looping. The VS course archive and heap that screen loads
  are freed right away, because keeping them corrupted the heap later.
- **The host's save goes to the guest.** In the lobby, the host's save file
  (and its slot number) is sent to the guest, who plays that file. The guest's
  own character is stored in a spare byte of the host's file.
- **Saving stays in step.** During play, one word of the save is sent each
  frame and merged on the other side (flags, cannons, stars); each player's
  lost cap stays their own. When one console saves (message box or course
  clear), the other saves too, two seconds later.

### Sessions that start mid-level

- **No reload and no waiting room.** Entering a level, a console starts
  playing it alone at once. When the other console is in the same level, a
  *session* starts right there: the guest begins, the host joins as soon as
  it sees the guest waiting.
- **Each player stays where they are.** Frame 0 of the session is wherever
  each player stands. The other player appears 3 frames later on both
  consoles, and the random generators are reseeded at that same frame.
- **Catching up.** What the other console made disappear before you arrived
  (coins, red coins, 1-ups, defeated enemies, broken boxes) disappears here at
  once; later differences are applied about a second late, once both have
  had time to run the same events. The arriving player also takes the star
  already loaded by the other.
- **Object states the "gone" table does not hold** are sent too: how far a
  post or signpost has been pounded, and whether the Chain Chomp is free
  (only ever "further", never their side effects like coins or cutscenes).
- **A session ends** when one player leaves the level, never shows up, or
  stops answering; the other just keeps playing alone.

### Players

- **The other player is a real player** in a session, not a copy pasted from
  packets. Outside a session it is hidden.
- **Health is the owner's.** Each player's health comes from their own
  console. A damage or heal that only one world gave the copy is undone once
  both sides have been stable for a moment.
- **Death is the owner's.** Retail kills the level for everyone when any
  player dies. Now the other player's death restarts only their console; here
  the copy waits for the session to end.
- **Pause and talks.** A paused player stands still on both consoles from the
  same frame. The pause state rides in the input.
- **Eggs.** A Yoshi's carried egg follows it to the meeting. The guest's
  Yoshi is red (VS colours), so its eggs and their shards are recoloured red.
- **Counters.** Coins, red coins and stars collected in a session add up on
  both consoles.
- **Camera shake.** The other player's ground pound shakes your camera as
  your own would.

### Stars

- **Same star or different stars.** Picking a different star of the same
  course loads a different set of objects, so the two cannot share it: each
  plays alone until both are in the same star again. The castle and courses
  without a star select always match.
- **The other player grabs a star.** Only the collector dances and leaves the
  level. On your console the star vanishes, the collect freeze is undone, the
  other player's dance is still shown (with the star in their hands), and the
  level goes on.
- **Silver stars and message stars** stay in lockstep. Silver stars carried by
  an actor (Jango's, the one on the Chain Chomp's chain) have no ID of their
  own, so they are tracked through their carrier: one taken over there is gone
  here.
- **Peach's castle stars** show their "save?" message only to the collector.

### Doors

- **Plain doors.** Retail doors only serve the local player, so the other
  player's door opening never happened on your console and their copy
  drifted. A plain door now takes whichever player reaches it first (ties by
  wireless ID), identically on both consoles, and the other player's door
  swing does not move your camera or change which rooms you see.
- **Character doors.** They also run for the other player: the swap to the
  new character, then the swing. A door whose character the other player
  already is acts as the white door (no change), so the two cannot pick the
  same character through doors.
- **Star and key doors.** The other player's unlock plays on your console too
  (the star that comes out, the key, the turn). The door's save bit is set at
  the first frame of the unlock instead of the last, so nobody finds it locked
  again mid-animation. "N stars" and "no key" refusals stay on their console.

### Caps

- **Caps on the ground.** The cap manager decided which caps exist by
  looking at `gPlayers[0]` only, so each console showed the other player's
  caps and hid its own. It now sees a neutral player, so every cap shows on
  both consoles (and on the map); who may take a cap is decided per player at
  the moment they touch it. A cap taken by one player is gone for the other.
- **Caps on Goombas and Boos.** Retail does not create a cap-wearing enemy
  whose cap belongs to the nearest player. In co-op they are always created.

### Dialogs, NPCs and minigames

- **Message boxes are local.** A box opens only for the player who talks, and
  the camera follows only them. When the box closes, the talker moves on at
  the same frame on both consoles: each console counts its closed boxes in
  its input.
- **Signs** read the talker's own buttons; the owl carries and narrates only
  for its own player.
- **The rec room cupboard and the rabbits' keys.** The other player's answer
  was read from your console's stale message state, which could send *you*
  into the minigame menu. Now their talk ends as "no" on your side; the
  minigame menu and the save banner belong to the talker's console, and the
  session ends when that console changes scene.
- **Yes/no NPCs that start something for everyone** (Koopa the Quick, the
  racing penguin): the talker's answer travels with its closed-box count, and
  the NPC reads it on the other console too, so the race starts on both at the
  same frame.

### Voices and sounds

- **The other player's voice.** The game only loads the local player's voice
  files, so the other one was silent unless both played the same character.
  In a session, the other character's voice files are loaded above yours in
  the sound heap, as long as room remains for the music loaded later.
- **"YOU ARE"** now says the line a character says walking out of its door,
  instead of VS mode's Yoshi voice, when the figure is Mario, Luigi or Wario.

### HUD and bottom-screen map

- **Icon sheet.** Co-op loads the VS bottom-screen icon sheet, whose player
  icons are Yoshis coloured per player. A real Yoshi keeps them.
- **Real heads.** For a Mario, Luigi or Wario, the story-mode map heads are
  copied into tiles the VS sheet leaves empty. Your head is drawn big, the
  other player's at half size.
- **Cap composition.** An icon is two aligned 32x32 layers: the head (with its
  own hair colours) and, when wearing someone else's cap, that cap in its
  owner's colours. Both layers scale together, so nothing slips at small
  size. The story sheet's "Mario in Luigi's cap" overlays do not fit, so the
  VS cap of that colour is used instead.
- **Life icon** in the player's colour (host green, guest red), with the
  story palettes kept in a free palette row for Mario, Luigi and Wario.

### Lobby and "YOU ARE"

- The lobby figures wear the characters saved in the host's file (body,
  cap head and the game's unused per-character lobby animations).
- The second player walks in on both consoles at about the same time.
  "Touch to start" stays locked until every figure stands idle at its slot.
- The guest sees the host's name on the first line from the start, not its own.
- "Practice alone?" is replaced by "Start the game?" where the text fits.
- **"YOU ARE"** now appears directly in the live lobby: no "One moment
  please...", no fade, the same dressed figures. The local figure raises
  its hand under the arrow; the bottom screen shows the star select's big
  head for Mario, Luigi or Wario. The guest's arrow stays on its own figure
  until the fade.

### Main menu and new files

- **No "Adventure" button.** Solo adventure is gone: its button is moved off
  screen and made untouchable, and the d-pad only moves between **HOST** (the
  old VS button) and **JOIN** (the old Rec Room button). A file picked any
  other way starts as the co-op host.
- **HOST** opens the save selector in a green co-op mode, then the lobby.
- **New co-op files skip the intro** (the "Dear Mario" letter and Lakitu), and
  the two players start 300 units apart on the castle grounds instead of one
  inside the other.

### Memory

- **Relocatable link.** The decompilation's build kept every object at its
  retail address, so code could not grow. The build now turns the ~2900
  fixed addresses into offsets relative to their neighbours (byte-identical to
  retail before anything moves), links freely, then shifts every overlay by
  the same amount and patches the few boot values the linker does not
  relocate (overlay ceiling, heap start, static constructors). Two "pointers"
  inside a particle texture that were really texture bytes had to be
  removed from the relocation list.
- **Where co-op lives.** The new code (`mods/extra`) goes into the main
  binary, after its code, data and `.bss`; the overlays sit after it. In the
  current build that moves the overlays and the start of the heap 44,512
  bytes (about 43 KB) up from retail.
- **Size discipline.** Files that replace a retail function (`mods/*.cpp`)
  keep their retail size; only `mods/extra` can grow, and large bodies are
  moved there behind a 4-byte jump. Co-op code is compiled as Thumb where it
  is not speed-critical, and a build option compiles most of the game's own
  code as Thumb to free more room.

### Performance

- Measured with two players: a steady 30 fps (17,506 timer ticks per frame on
  average for 17,476 expected, worst 17,778, no slow frame). The co-op's own
  per-frame work is about 0.6% of a frame.
- Running the second player and not skipping off-screen objects costs CPU,
  as in VS mode, which already runs four players.

### Real hardware

- Each DS boots its own copy from its own card; Download Play is not used.
- Both consoles must run exactly the same build: the packet and blob formats
  change between versions.
- The debug journal writes to an emulator-only debug port, which a real DS
  ignores; release builds (`COOP_LOG 0`) drop it entirely.
- Testing so far has been done on two linked melonDS instances.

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

- Bosses can go out of sync.
- Two players with the same character cut each other's voices; in the castle
  and some levels only part of the other player's voices fit in sound memory.
- The big rabbit, the cap switches and message stars: the answer is also
  read on the other console.
- Goombas and Boos carrying a cap may pick differently when both players are
  at exactly the same distance.
- Moving platforms, Jolly Roger Bay's pillars, pushed blocks: their state is
  not copied to a player who arrives later. A pressed "!" switch stays raised
  for the arriving player (the flag itself is shared).
- The key, the giant mushroom and the map's key and bomb icons are missing
  from the VS icon sheet.
- Bowser's keys are untested (both players may leave the level).
- In the lobby, the figures play Yoshi's idle animations.
- If a Yoshi swallows something in the first tenth of a second of a session,
  its egg can differ.

## Build from source

The ROM is built from the C++ in `src/` (the game) and `mods/` (the co-op),
on top of files extracted from your own ROM. It needs the Metrowerks
CodeWarrior for DS compiler (`mwccarm`), which is proprietary and not included,
plus `dsd`, Python 3 and Wine or wibo. `./build.sh` writes
`build/sm64ds-mod.nds`; the co-op settings (`COOP_LOG`, `COOP_PROF`) are in
`include/coop.h`. Set `COOP_LOG` to 0 for a release build.

The co-op code is in `mods/extra/coop_native.cpp`, `mods/wbt_*.cpp` and
`mods/unit0203d7b8.cpp`; `docs/coop/` holds the design notes and the test list.

## Credits

Built on the [SM64DS decompilation](https://github.com/tangosdev/sm64ds-decomp)
by tangosdev and its contributors (see [CREDITS.md](CREDITS.md)).

## License

The original code here is under the MIT License (see [LICENSE](LICENSE)). It
grants no rights to any Nintendo material, none of which is included.

---

## En français

Super Mario 64 DS en coopération à deux (deux joueurs seulement pour la v1) : deux consoles, un château, une
sauvegarde. Chacun garde son personnage ; étoiles, portes, casquettes et objets
sont partagés en Wi-Fi local.

1. Il faut votre propre ROM **Super Mario 64 DS (Europe) (En,Fr,De,Es,It)**
   (SHA-1 `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`).
2. Téléchargez le `.xdelta` dans [Releases](../../releases) et appliquez-le
   (par exemple avec [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/)).
3. L'hôte choisit **HOST** puis sa sauvegarde, l'invité choisit **JOIN**, puis
   l'hôte touche **Touch to start** une fois l'invité arrivé.

Version de test : signalez les bugs dans les [issues](../../issues).
