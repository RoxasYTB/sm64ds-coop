# Super Mario 64 DS - Co-op Edition

Play the whole Super Mario 64 DS adventure with friends: two to four DS
consoles, one castle, one save file. Each player keeps their own character, and
stars, doors, caps and items are shared between every console over local
wireless.

This co-op edition is one more Super Mario 64 DS mod from the community around
the [SM64DS Modding Discord](https://discord.gg/xntXAtprnr), where you can share
your own mods and hacks, ask questions, report what you find in co-op and
follow what comes next. Videos about it are on
[the YouTube channel](https://www.youtube.com/@RoxasYTB); start with
[I Turned SUPER MARIO 64 DS Into a CO-OP Adventure!](https://youtu.be/_yII69C8Voo).

> This is a test build, so expect bugs. Please report them in the
> [issue tracker](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md): see
> [Report a bug](#report-a-bug) for what to write.

<p align="center"><img src="docs/screenshots/real-hardware-four-ds.jpg" width="360" alt="Four real consoles running the co-op: a DS Lite, a New 2DS XL, an original DS and a DSi, four Yoshis on the castle grounds"> <img src="docs/screenshots/real-hardware-playing.jpg" width="360" alt="The same four consoles, a player pressing the buttons of the original DS"></p>

*On real hardware: four different consoles, a DS Lite, a New 2DS XL, an original DS
and a DSi, in the same game. From a video by Madelaine (@madelaine_ on the Discord).*

<p align="center"><img src="docs/screenshots/four-players.png" width="720" alt="Four players on the castle grounds, the top screen of each of the four consoles"></p>

*Version 1.2: four players on the castle grounds, the top screen of each of
the four consoles. Mario and three Yoshis, one colour per console.*

## What it does

One host and up to three guests play together. Players in the same level and
star play it together, in groups of 2, 3 or 4; the others play their own level,
and anyone can join them at any time.

The host plays on their own save file and the guests join it. Each player picks
a character through the character doors: one Mario, one Luigi, one Wario, and any
number of Yoshis, one colour per console. Stars, silver stars, coins, key and
star doors, caps, signposts and the minigames are kept in step between every
console. The other players are drawn live, with their animations, voice and cap,
and their heads are on the bottom-screen map. If you pick different stars of a
course, you play them on your own until you are back in the same one.

New co-op files skip the opening letter and start the players side by side on
the castle grounds.

## What's new

Each release has its own notes on the [Releases](../../releases) page, and a
full changelog in [`docs/coop/`](docs/coop).

- 1.3.7 (latest): each player now loses their own cap (Klepto, Ukiki, the
  wind) and gets it back on their own; it is saved on their own console and
  shows in the lobby too. Fixes for the star switches (#39), a cap back in
  a level (#41), the camera stuck on a star (#44), silver stars and Klepto
  (#40), the icons after "practice alone" (#28) and the slide's timer
  (#43), and no more life lost when you go on alone after your partner
  left. **1.3.7 does not pair with 1.3.6 or older.** See the
  [1.3.7 changelog](docs/coop/CHANGELOG-1.3.7.md).
- 1.3.6: a new file plays the game's opening in co-op (Peach's
  letter, Lakitu, the roof), no more white and black flicker after "YOU
  ARE", no more white screen or crash with TWiLight Menu++ or a flashcard's
  loader (#32, #20), Dire, Dire Docks' whirlpool takes only the player it
  caught (#31), and fixes for the coin count (#25), the castle grounds'
  rabbit (#29), the Ghost Hunt's Big Boo (#30), the rabbits' colours (#37),
  the cap icons (#27) and cloned files (#36). The crash screen now covers
  the whole game, from the boot on. **1.3.6 does not pair with 1.3.5 or
  older.** See the [1.3.6 changelog](docs/coop/CHANGELOG-1.3.6.md).
- 1.3.5: when the game crashes or freezes, both screens now say
  so, in the game's language, with what a bug report needs: the place in
  the code (function names), the level, the players and a short code that
  `tools/crash_decode.py` reads back. A photo of both screens is enough to
  report it. **1.3.5 does not pair with 1.3.4 or older.** See the
  [1.3.5 changelog](docs/coop/CHANGELOG-1.3.5.md).
- 1.3.4: the castle's mirror room no longer freezes when Mario
  touches a Power Flower (issue #24); in 4 players the others keep playing
  together while the host loads (Exit Course); a guest shows an error screen,
  in the game's language, when the host left or runs another version; the
  host refuses a guest of another version; the lobby says "WAITING FOR
  FRIENDS...". **1.3.4 does not pair with 1.3.3 or older.** See the
  [1.3.4 changelog](docs/coop/CHANGELOG-1.3.4.md).
- 1.3.3: fixes for issues #9 to #23: a guest's console no longer
  writes the host's file over its own saves, and a console joining a running
  game plays the host's file (no more random stars, the right figures in the
  lobby); red coins, silver stars and coins kept when a player leaves; one
  boss fight for players arriving a moment apart; the pause menu while
  another player reads a message; Lakitu in front of the castle; the endless
  cap grab; a Yoshi swallowing a player in an animation; Jolly Roger Bay's
  water; the Boo with Luigi's key; a guest stuck in the lobby after the host
  left. 3-4 player joins are faster. **1.3.3 does not pair with 1.3.2 or
  older.** See the [1.3.3 changelog](docs/coop/CHANGELOG-1.3.3.md).
- 1.3.2: no more white screen in Sunshine Isles; HOST and JOIN
  work again after Save & Quit; the "disconnected" message closes with A (the
  host plays on alone, a guest goes back to the title screen); the key
  rabbit's talk and key go to the player who caught it; fixes for the face
  after a second cap, a player shown with an old cap, and a player frozen
  after another Yoshi's tongue (issues #2 to #8). **1.3.2 does not pair with
  1.3 or 1.3.1.** See the [1.3.2 changelog](docs/coop/CHANGELOG-1.3.2.md).
- 1.3.1: no more black screen when entering the rec room, the 1-star door
  on the castle's first floor (issue #1). Same game code as 1.3, so it pairs
  with 1.3. See the [1.3.1 changelog](docs/coop/CHANGELOG-1.3.1.md).
- 1.3: faster games of 3 and 4 players in the biggest levels: with three
  or four players, objects far from every player rest and are not drawn. With
  2 players nothing changes. In a game of 3 or 4, 1.3 does not pair with 1.2.
  See the [1.3 changelog](docs/coop/CHANGELOG-1.3.md).
- 1.2: up to four players, the cannon going back down after a shot,
  many more objects kept the same on every console, and faster 4-player
  levels. See the [1.2 changelog](docs/coop/CHANGELOG-1.2.md). Version 1.2
  does not pair with 1.1.
- 1.1: talks with NPCs and signs seen on both consoles, the
  other player's cannon seen from outside (one player per cannon), a link
  icon in game, saves that no longer freeze the game, less input lag, and
  joining a level the other is playing without a freeze. See the
  [1.1 changelog](docs/coop/CHANGELOG-1.1.md). Version 1.1 does not pair
  with 1.0.

What is still wrong: the [open issues](../../issues),
[KNOWN-ISSUES.md](docs/coop/KNOWN-ISSUES.md), and the known bugs listed in
the [v1.3 release notes](../../releases/tag/v1.3) and in the
[1.3.4 changelog](docs/coop/CHANGELOG-1.3.4.md#known-issues) (still true in 1.3.7).

## Screenshots

<table>
<tr>
<td width="50%"><img src="docs/screenshots/four-bob.png" alt="Four players by the cannon in Bob-omb Battlefield, the top screen of each of the four consoles"></td>
<td width="50%"><img src="docs/screenshots/four-aquarium.png" alt="Four players swimming in the Secret Aquarium, both screens of each console, each map showing its own player"></td>
</tr>
<tr>
<td><b>Four players, four consoles (1.2).</b> Mario and three Yoshis in green, blue and yellow at the start of Bob-omb Battlefield, each console with its own camera.</td>
<td><b>Each player has their own map.</b> In the Secret Aquarium the bottom screen of each console shows its own player's head and life icon, in that player's colour.</td>
</tr>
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
<tr>
<td><img src="docs/screenshots/network-icon.png" alt="Mario and the red Yoshi sitting on the castle grounds, a link icon with full bars at the bottom left of each top screen"></td>
<td><img src="docs/screenshots/star-door-message.png" alt="The red Yoshi reading a star door's message: the text box on its own console, the two players at the door on the other"></td>
</tr>
<tr>
<td><b>Link icon (1.1).</b> The VS lobby's antenna and bars, bottom-left of each top screen, show how the link is doing; here full bars on both consoles. Mario (host, left) and the red Yoshi (guest, right) on the castle grounds.</td>
<td><b>A message on one console, the scene on both.</b> The red Yoshi reads a star door's message: the text box and its camera are only on its own console (right), while Mario's console (left) shows both players at the door.</td>
</tr>
<tr>
<td><img src="docs/screenshots/key-door.png" alt="The red Yoshi at a key door, seen from the green Yoshi's console on the left and from its own on the right"></td>
<td><img src="docs/screenshots/bob-omb-buddy.png" alt="Both Yoshis next to the pink Bob-omb Buddy, the cannon open on both consoles"></td>
</tr>
<tr>
<td><b>Key doors (1.1).</b> The red Yoshi opens a key door: the green Yoshi's console (left) plays the unlock and the door opens there too.</td>
<td><b>The pink Bob-omb Buddy (1.1).</b> The red Yoshi talks to the Buddy: the cannon opens on both consoles on the same frame. Only the talker's camera pans to it.</td>
</tr>
<tr>
<td colspan="2" align="center"><img src="docs/screenshots/cannon.png" width="640" alt="The green Yoshi aiming from a cannon in Whomp's Fortress on its console, its cannon seen out of the ground next to the red Yoshi on the other console"></td>
</tr>
<tr>
<td colspan="2"><b>Cannons seen from outside (1.1).</b> In Whomp's Fortress the green Yoshi aims from a cannon (left: its own first-person aiming view, unchanged). On the red Yoshi's console (right) the cannon is out of its hole and points where the green Yoshi aims. It is solid while someone is in it, and nobody else can climb in.</td>
</tr>
<tr>
<td colspan="2" align="center"><img src="docs/screenshots/first-person-view.png" width="640" alt="The green Yoshi in the first-person look on its console, seen looking around on the red Yoshi's console"></td>
</tr>
<tr>
<td colspan="2"><b>First-person look on both consoles (1.1).</b> The green Yoshi looks around with R (left); on the red Yoshi's console (right) its head follows the same look, rebuilt from its controller.</td>
</tr>
</table>

## Get it

1. Dump your own cartridge. No ROM is provided here, and none will be:
   don't ask for one, and don't post links to ROMs in the issues. Dump your
   own cartridge, for example with a modded 3DS or DSi.
2. Europe only. It must be Super Mario 64 DS (Europe) (En,Fr,De,Es,It),
   game code `ASMP` on the cartridge label, with this SHA-1:
   `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`.
   Any other version (USA, Japan...) or a trimmed dump will not work, and can
   crash anywhere. Rom Patcher JS (below) shows your file's SHA-1.
3. Download the `.xdelta` from the
   [Latest release](../../releases/latest), under *Assets*. Its name carries
   the version, for example
   `Super.Mario.64.DS.-.Co-op.Edition.v1.3.7.Europe.En.Fr.De.Es.It.xdelta`.
   It is not the game, only the list of changes to make to your dump.
4. Apply it with an xdelta tool, for example
   [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/) in a browser
   (ROM file, Patch file, Apply patch), or:
   ```
   xdelta3 -d -s "<your original EU dump>.nds" "<the .xdelta you downloaded>" "sm64ds-coop.nds"
   ```
5. Check the result. Each release's notes give the SHA-1 of the patched
   ROM. For v1.3.7: `da0c17605c12db41957b2a8fd45ae1d208244f49`.
6. Give the patched ROM a short name and keep it (for example
   `sm64ds-coop.nds`). Your save is stored under that name (see
   [Saves](#saves)).

### Updating to a new version

- Patch your original EU dump again, the one with SHA-1 `1367529f...6cd7`,
  with the new `.xdelta`. Never apply a new `.xdelta` to an already patched
  ROM: it will not work.
- Update every console. Versions often do not pair with each other
  (1.3.7 does not pair with 1.3.6 or older).
- Keep the same file name, in the same folder, so the emulator finds your
  save again. Keep a copy of your `.sav` files first: this is a test build.

## Play

Every player needs the same patched ROM: one DS each with its own flashcart,
or one melonDS window each.

### On one PC, with melonDS

1. Use melonDS 1.1 or newer, from the
   [official site](https://melonds.kuribo64.net/) (1.1 is the version the
   co-op is tested with).
2. Open the patched ROM with *File > Open ROM...*.
3. For each extra player, choose *System > Multiplayer > Launch new
   instance* (up to four windows), and open the same patched ROM in each new
   window.
4. **Do not start melonDS twice as two separate programs.** The windows only
   see each other's local wireless when they come from *Launch new instance*.
5. The keyboard only controls the window you clicked last. For several
   players, plug in controllers and, in each window, pick a different one in
   *Config > Input and hotkeys*, *Joystick* list.
6. If every window stops when you click another one, untick *Pause emulation
   when window is not in focus* in *Config > Interface settings*: the consoles
   wait for each other, so one paused window stops everyone.

### On several PCs, with melonDS (LAN)

This works too (tested by the author): on one PC choose *System >
Multiplayer > Host LAN game*, on the others *System > Multiplayer > Join
LAN game*, with the same patched ROM version on every PC. Then host and
join in the game as below.

### On real DS consoles

Each DS needs its own flashcart with the same patched ROM. Download Play is
not used: each DS runs its own copy of the game. The co-op runs on real DS
consoles, also between different models (see [Real hardware](#real-hardware)).

### Host and join

1. Host: in the main menu, choose HOST, then the save file everyone
   will play on.
2. Guests (up to three): choose JOIN, wait on the *LOADING GAME
   DATA...* screen until the host has picked a file, then walk into the lobby.
   Guests play on the host's save, not on their own.
3. Once every figure stands still at its place, the host touches *Touch to
   start*.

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

Every console must run exactly the same version of the patch. If JOIN never
finds the host, check that first, then (in melonDS) that every window came
from *Launch new instance*.

If a console leaves or stops answering for about five seconds, the others get
*Partner disconnected*: press A, the host plays on alone and a guest goes back
to the title screen. If the host quits, everyone starts over: a DS game cannot
pass the host role to another console.

### Saves

- The host's save file is the one everyone plays; it is sent to the guests in
  the lobby and only the host's console writes it. A guest's own save files
  are never touched (up to 1.3.2 a guest's save wrote the host's file over
  the guest's file in the same slot, issue #10).
- melonDS writes the save next to the ROM, under the ROM's name:
  `sm64ds-coop.sav` for the first window, then `sm64ds-coop.sav.2`,
  `.sav.3`, `.sav.4` for the windows from *Launch new instance*. That is why
  the patched ROM must keep the same name after an update: a new name starts
  with no save. (A save folder set in melonDS's *Path settings* is used
  instead of the ROM's folder.)
- On a flashcart, the save is usually a `.sav` named after the ROM (where
  it goes depends on the flashcart and its menu), so keep the name there too.
- When the game says *Saved*, wait about 2 seconds before turning the console
  off, or that last save can be lost (the previous one stays valid).

## Real hardware

The co-op runs on real DS consoles, also between different models. Thanks
to the community for testing it:

- Madelaine (madelaine_ on the [Discord](https://discord.gg/xntXAtprnr))
  played a game of 3 on a New 2DS XL, an original DS and a DS Lite, and
  shared a photo of it on the Discord.
- [CodeThokk](https://github.com/CodeThokk) reported bugs found on real
  consoles, with photos, in issues [#8](../../issues/8), [#9](../../issues/9)
  and [#10](../../issues/10).

Each console needs its own flashcart with the same patched ROM. Games of 2
and 3 on real hardware have been reported; 4 real consoles together are
less tested. The frame rates in the release notes come from the Coop Lab
(four emulated consoles at a DS Lite's own timing), not from a real DS.
Reports from real hardware are very welcome.

## Report a bug

Open a [new issue](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md),
one bug per issue, titled with what happens and where. The template asks
for:

1. The version of the co-op (v1.3.7...) and that the ROM is the Europe
   one (SHA-1 `1367529f...6cd7` before patching).
2. Where it runs: emulator and its version (melonDS 1.1...) and how the
   players were started (*Launch new instance*, several PCs), or real DS
   (which models, which flashcarts).
3. How many players, and which characters.
4. Where and how to make it happen again (level, star, what each player was
   doing), every time or sometimes, new save file or not.
5. What you see, and on which console: black or white screen, freeze, reset,
   melonDS closing; and what the other consoles show.
6. A video of every screen or window, even filmed with a phone: it helps
   the most. Issue #1 was reproduced and fixed the same day thanks to one.
7. If a console shows THE GAME CRASHED or THE GAME FROZE: a photo of both
   of its screens, and the CODE at the bottom typed in the issue.

After a fix, patch every console again from your original EU dump, with
the same ROM file name to keep your save.

You can also ask on the [Discord](https://discord.gg/xntXAtprnr).

## How it works

The sections below were first written for two players (1.0 and 1.1), so they
often say "both consoles" and "the other player". From 1.2 the same design
runs with up to four: the host's console relays every guest's input to the
others, and each console runs every player of its level. The
[1.2 changelog](docs/coop/CHANGELOG-1.2.md) has the details.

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
  left of the top screen ([screenshot](docs/screenshots/network-icon.png)).
  The bars take the worst of the radio level, the time spent waiting for the
  other console, the gaps between its packets and the frames with no packet;
  they drop at once and rise one bar at a time. The empty icon blinks when
  the link is lost. The guest's "LOADING GAME DATA..." screen and the lobby
  show the radio level.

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
  ([screenshot](docs/screenshots/first-person-view.png)), and in a dialog its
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
  frame as their console ([screenshot](docs/screenshots/cannon.png)). You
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
  ([screenshot](docs/screenshots/key-door.png)), and a star door counts the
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
  ([screenshot](docs/screenshots/bob-omb-buddy.png)); King Bob-omb does not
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
- See [Real hardware](#real-hardware) above for what was played on real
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
[KNOWN-ISSUES.md](docs/coop/KNOWN-ISSUES.md), the latest release notes and
the [open issues](../../issues).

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

## Build from source

This repository holds only the co-op's own files. The decompilation they build
on is a separate checkout, set up once by `./setup.sh`. The game's files come
from your own ROM (`./setup.sh --rom "<your EU dump>.nds" --mwccarm DIR --bin DIR`).
It needs the Metrowerks CodeWarrior for DS compiler (`mwccarm`), which is
proprietary and not included, plus `dsd`, Python 3 and Wine or wibo.
`./build.sh` copies the co-op's files into that checkout, builds there and
writes `build/sm64ds-mod.nds`.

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
[`docs/coop-debug-codes.html`](docs/coop-debug-codes.html) the debug codes.

## Credits

See [CREDITS.md](CREDITS.md).

## License

The original code here is under the MIT License (see [LICENSE](LICENSE), which
also carries the notice the third-party files require). It
grants no rights to any Nintendo material, none of which is included.

---

## En français

<p align="center"><img src="docs/screenshots/real-hardware-four-ds.jpg" width="480" alt="Quatre vraies consoles : une DS Lite, une New 2DS XL, une DS originale et une DSi, quatre Yoshis dans la cour du château"></p>

*Sur de vraies consoles : une DS Lite, une New 2DS XL, une DS originale et une DSi,
dans la même partie. Tiré d'une vidéo de Madelaine (@madelaine_ sur le Discord).*

Super Mario 64 DS en coopération de 2 à 4 joueurs : une console par
joueur, un château, une sauvegarde. Chacun garde son personnage ; étoiles,
portes, casquettes et objets sont partagés en Wi-Fi local. Vidéos sur
[la chaîne YouTube](https://www.youtube.com/@RoxasYTB), à commencer par
[celle de la coop](https://youtu.be/_yII69C8Voo).

### Installer

1. Dumpez votre propre cartouche (par exemple avec une 3DS ou une DSi
   moddée). Aucune ROM n'est fournie ici, et il n'y en aura jamais.
2. Version européenne uniquement : Super Mario 64 DS (Europe)
   (En,Fr,De,Es,It), code `ASMP` sur l'étiquette, SHA-1
   `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`. Une ROM américaine,
   japonaise ou tronquée ne marche pas et peut planter n'importe où.
3. Téléchargez le `.xdelta` de la [dernière version](../../releases/latest)
   (*Latest*, rubrique *Assets*) et appliquez-le à votre dump, par exemple
   avec [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/). Le SHA-1
   du résultat est dans les notes de chaque version (v1.3.7 :
   `da0c17605c12db41957b2a8fd45ae1d208244f49`).
4. Donnez un nom court au fichier patché et gardez-le : la sauvegarde est
   rangée sous ce nom.

Mettre à jour : repatchez votre dump européen d'origine, jamais
l'ancienne ROM patchée, et ce sur toutes les consoles (la 1.3.7 ne
s'apparie pas avec la 1.3.6 ni les plus anciennes). Gardez le même nom de fichier, dans
le même dossier, pour retrouver vos sauvegardes.

### Jouer

- melonDS 1.1 ou plus récent : ouvrez la ROM patchée, puis pour chaque
  joueur en plus *System > Multiplayer > Launch new instance*, et ouvrez la
  même ROM dans chaque fenêtre. Ne lancez pas melonDS deux fois comme deux
  programmes séparés : les fenêtres ne se voient que si elles viennent de
  *Launch new instance*. Chaque fenêtre a sa sauvegarde à côté de la ROM :
  `nom.sav`, puis `nom.sav.2`, `.sav.3`, `.sav.4`.
- Plusieurs PC en réseau local : ça marche aussi (testé par l'auteur).
  Sur un PC, *System > Multiplayer > Host LAN game*, sur les autres
  *System > Multiplayer > Join LAN game*, avec la même version de la ROM
  patchée partout.
- Vraies consoles : une carte flash par DS, avec la même ROM patchée (pas
  de Téléchargement DS). La coop tourne sur de vraies DS, même entre modèles
  différents : merci à Madelaine (madelaine_ sur le Discord) pour sa partie à
  3 sur New 2DS XL, DS et DS Lite, et à CodeThokk pour ses rapports avec
  photos (issues #8 à #10). Une partie sur 4 vraies consoles est moins
  testée.
- L'hôte choisit HOST puis la sauvegarde, les invités (jusqu'à trois)
  choisissent JOIN, puis l'hôte touche *Touch to start* quand tout le
  monde est arrivé. Toutes les consoles doivent avoir exactement la même
  version.

Nouveautés : [1.3.7](docs/coop/CHANGELOG-1.3.7.md) (chaque joueur perd
sa propre casquette, avec Klepto, Ukiki ou le vent, et la récupère lui-même ;
elle est sauvegardée sur sa console et se voit aussi au salon ; corrections
des interrupteurs d'étoile #39, d'une casquette au retour dans un niveau #41,
de la caméra bloquée sur une étoile #44, des étoiles d'argent et de Klepto
#40, des icônes après une partie seul #28 et du chrono de la Glissade de la
Princesse #43 ; plus de vie perdue quand on continue seul après le départ de
l'autre), [1.3.6](docs/coop/CHANGELOG-1.3.6.md) (une nouvelle
sauvegarde joue l'introduction du jeu en coop ; plus de clignotement blanc
et noir après « YOU ARE » ; plus d'écran blanc ni de plantage avec TWiLight
Menu++ ou le loader d'une carte flash, #32, #20 ; le tourbillon
d'Affreux Bassin ne prend que le joueur qu'il a attrapé, #31 ; corrections des
pièces #25, du lapin des jardins #29, du Roi Boo du Safari Fantôme
#30, des couleurs des lapins #37, des icônes de casquette #27 et des fichiers
clonés #36 ; l'écran de plantage couvre tout le jeu dès le démarrage),
[1.3.5](docs/coop/CHANGELOG-1.3.5.md) (quand le jeu plante
ou se bloque, les deux écrans le disent dans la langue du jeu, avec ce
qu'il faut pour un rapport de bug : l'endroit dans le code, le niveau, les
joueurs et un code court ; une photo des deux écrans suffit),
[1.3.4](docs/coop/CHANGELOG-1.3.4.md) (plus de blocage
devant les fleurs de la salle du miroir, issue #24 ; à 4, les autres
continuent ensemble pendant le chargement de l'hôte ; écran d'erreur dans la
langue du jeu quand l'hôte est parti ou n'a pas la même version ; l'hôte
refuse un invité d'une autre version ; « ATTENTE D'AMIS... » dans le salon),
[1.3.3](docs/coop/CHANGELOG-1.3.3.md) (issues #9 à #23 :
la sauvegarde d'un invité n'écrase plus ses propres fichiers, une console qui
rejoint une partie en cours joue le fichier de l'hôte, pièces rouges et
étoiles d'argent gardées quand un joueur part, un seul combat de boss,
arrivées plus rapides à 3 et 4), [1.3.2](docs/coop/CHANGELOG-1.3.2.md) (écran blanc à
Sunshine Isles, HOST/JOIN après Save & Quit, le lapin à clé, issues #2
à #8), [1.3.1](docs/coop/CHANGELOG-1.3.1.md) (écran noir dans la salle de
jeux), [1.3](docs/coop/CHANGELOG-1.3.md) (parties à 3 et 4 plus rapides),
[1.2](docs/coop/CHANGELOG-1.2.md) (jusqu'à 4 joueurs).

Version de test : signalez les bugs dans les
[issues](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md)
(un bug par issue : version, émulateur ou vraie DS, nombre de joueurs,
niveau, ce que faisait chacun, et si possible une vidéo ; après un écran
LE JEU A PLANTÉ ou LE JEU EST BLOQUÉ, une photo des deux écrans et le
CODE du bas), ou sur le
[Discord](https://discord.gg/xntXAtprnr).
