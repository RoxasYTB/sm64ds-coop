# Super Mario 64 DS - Co-op Edition: v1.1

Changes since v1.0 (tag `v1.0`, commit `c22e688`). Most of this release has
been tested in melonDS only (two linked instances). None of the latest
changes has been checked on a real DS yet (see Known issues).

> **Compatibility.** v1.1 does not pair with v1.0. The wireless game ID
> changed (`COOP_GGID_LO` `0x64C0` -> `0x64C2`) because the packet layout
> changed. Both consoles must run the same v1.1 patch.

## Added

- **Cannons seen from outside.** In the base game you never see a cannon
  while someone is in it: the player only gets the aiming view. Now, when
  the other player is in a cannon, your console draws the cannon itself (the
  barrel model of the Bob-omb Battlefield cannon), risen out of its hole and
  turning and tilting with their aim, frame by frame, in any level with a
  cannon. You never see your own cannon: your aiming view is unchanged.
  The aim is rebuilt from the other player's controller on both consoles,
  so the shot flies the same way on both
  ([screenshot](../screenshots/cannon.png): Whomp's Fortress).
- **One player per cannon.** A cannon the other player is in refuses you
  (within 200 units of it), the same way on both consoles. If both players
  climb in on the same frame, the host's player gets it. While it is
  occupied, from the end of the rise until the shot, the cannon is solid
  (the Bob-omb Battlefield cannon's collision): you bump into it instead of
  dropping in.
- **Joining mid-level without a freeze.** When one player enters a level the
  other is already playing, both keep playing straight away. In the
  background, the newcomer's copy of the level (enemies, objects) is brought
  in line with the other console's, one small piece at a time, and both
  consoles apply each piece on the same frame. Coins dropped by enemies and
  blocks, iron balls and water bombs are made the same on both too.
- **NPC talks seen on both consoles.** When the other player talks to the
  Bob-omb Buddy, King Bob-omb, a castle Toad or a sign (on a pole or on a
  wall), the talk now also happens on your console, even when your console
  showed the other player as a "held" copy:
  - **Bob-omb Buddy**: the cannon's shutter opens on the same frame on both
    consoles. Only the talker's camera pans to the cannon and back.
  - **King Bob-omb**: his talks and the fight start for the right player, and
    your camera is not taken while you watch.
  - **Castle Toad**: his star comes out once, on the same frame on both.
  - **Signs**: the other player reads them on your screen too.
- **Link quality icon in game.** The VS lobby's antenna and bars now show in
  play, bottom-left of the top screen. The bars combine the radio signal,
  time spent waiting for the other console, gaps between packets and frames
  with no packet at all. They drop at once and come back slowly. The empty
  icon blinks when the link is lost. The guest's "LOADING GAME DATA..."
  screen shows it too (radio level).
- **The other player's moves look right after a mid-level join.** If you
  join while the other player is hanging from a ledge, on a pole, asleep,
  crouching, going through a door, talking and so on, you now see that pose
  with the right animation and frame. Before, your console could only show
  what it could simulate itself.
- **Sleep and other multi-stage animations stay in step.** Lying down,
  waking up, crouch and crawl phases, and ledge stages now follow the other
  console.
- **The other player's head.** Looking around with R (the first-person look)
  turns the other player's head on your screen too. In a dialog, the
  talker's head turns toward who they are talking to (up and down too), as
  on their console.
- **Progress is shared during a session.** The Lakitu intro, the cap
  tutorials, the Bob-omb Buddy, key doors and star doors, keys, switches,
  minigame rabbits, cannons and stars: whatever one player triggers now also
  counts for the other right away, even while you play together, and is
  written by the next save. (v1.0 only shared these outside a session.)
- **The castle key's icon on the bottom-screen map.** Co-op uses the VS map
  sheet, which has no key icon. The story sheet's key is now copied in.

## Changed

- **Lower input lag.** The input delay went from 3 frames to 2 (100 ms to
  67 ms at 30 fps). The first shared frame of a session still waits 3.
- **Fresher input on a waiting frame.** When a console has to wait for the
  other's input, it now reads your buttons after the wait, not before.
- **Steadier frame rate on both consoles.** A short wait for the other
  console no longer costs a whole extra vblank. Each frame's packet is sent
  twice, so one lost packet costs a vblank instead of a frame. A console that
  fell behind catches up a little at a time, mostly during calm moments
  (pause, message box, fade, door, star dance). Sessions start with both
  consoles on the same frame.
- **The other player leaving is noticed sooner.** When the other console
  queues a level change (a star, a death, a door), yours stops waiting for
  it at once.
- **Pausing, message boxes, cutscenes, the save screen and level changes no
  longer leak input.** While one of these holds your player on your console,
  the other console gets neutral input for you. Before, your player could
  jump or punch over there while frozen here. A button still held when the
  lock ends is ignored until you release it (the A that closes a box does not
  jump).
- **Doors.**
  - A key door the other player opens now opens on your console too.
  - A star door decides with the star count of the player who walks in, not
    yours.
  - When the other player reached a door before your console caught up, they
    go through it late, with the door at the right point of its animation.
  - The big star gates now open for the other player as well (implemented,
    not tested yet: see Known issues).
- **Saving no longer stops the game.** A save used to freeze both consoles
  for about 360 ms (measured in melonDS) while the cartridge was written.
  It is now written in the background, and only the parts of the save that
  changed are written. When the other player saves, your console saves its
  copy about 2 seconds later, even in the middle of a session.
- **The other player's music and jingles stay on their console.** Their cap
  change no longer reloads their power-up music over yours (which cut yours
  off). Their star fanfare, mega mushroom, star door, pipe and other system
  jingles, their music volume dips and their low-health alarm no longer play
  on your console. Their sleep no longer zooms your camera.
- **The other player's voice is loaded with the level**, so voices no longer
  reload, and the game no longer stutters, each time you meet or pass a
  character door. Your own voice group is no longer read again.
- **Red Yoshi egg palettes are made when the other player appears**, not at
  the first egg's draw mid-play.
- **The desync check no longer raises false alarms.** It used to count the
  players' own random numbers, which only pick a voice clip or an egg's
  wobble and can differ harmlessly. It now checks three separate parts
  (random state, level objects, spawned objects), so a mismatch says what
  differs.
- **Release build without the debug journal** (`COOP_LOG 0`).

## Performance

User test after the second pass: no visible frame drop (from the work log;
not measured on hardware).

- **Saves**: no more ~360 ms freeze (see Changed).
- **Player animation cache**: animation files stay decompressed instead of
  being reloaded from the cartridge on every animation change (about 5 ms
  for a wait animation). It now covers every player animation, Yoshi's wait,
  walk and run included (they were reloaded on every change before), up to
  48 files (96 KB). It gives memory back when the heap is short, and the
  wait, walk and run of both players' characters are loaded ahead.
- Objects that neither player's camera can see run on the game's lighter
  off-screen path again. In v1.0 everything near either player ran at full
  cost. The two cameras are rebuilt from the shared input, so both consoles
  agree. A code comment gives about 20 fps in Bob-omb Battlefield before
  this change (unverified).
- **Coins**: an idle placed coin runs a short path in fast memory that does
  only what the game really changes. Coins were the most expensive object
  type in the measurements.
- **Collisions**: the collision and actor contact loops skip pairs that are
  too far apart on one axis before computing a square root. The results stay
  the same.
- **Shadows**: shadows outside the camera are not drawn. Objects updated only
  for the other player's view no longer queue a shadow on your screen. The
  1-up and King Bob-omb no longer probe the floor for a shadow that is not
  drawn.
- **The other player far away** (over 2000 units, back under 1800, not in
  cannon view): its model, shadow, held items and new particles are left out
  on your console. It stays on the map. The rule existed before but never
  applied to players: fixed.
- **The other player's leg and arm bones** are not computed when it is not
  visible on your screen. They still are when its reflection is visible in a
  mirror room.
- **The other player's particles** are not created on your console when it
  is off screen. Particles of objects that update only for the other player
  are not created either.
- **Hot code moved into the ARM9's fast memory (ITCM)**: more math, matrix,
  geometry and animation routines. To make room, the soft double-precision
  routines (only used by `printf`'s `%f`) were moved out.
- Lower co-op overhead per frame: one square root instead of two in the
  nearest-player search, batched object lookups at the start of a session,
  the world-sync fingerprints are about 3 to 4 times faster (work log
  estimate), character doors are only scanned in the castle, and a failed
  red-palette load is no longer retried every frame.

## Fixed

- **Both consoles froze when the second player joined the first mid-level**
  (seen twice in Whomp's Fortress, frame 5 of the session). The join
  transfer's tables (~45 KB) were taken from the current heap, which in a
  level can be the level's own nearly full heap. A failed allocation there
  stops the game on both consoles. The tables now come from the root heap.
  The free room is checked first (with a 16 KB margin), and the kept
  animation files are released if it is short. If there is still no room,
  the transfer is skipped and each console plays on alone (log 95), instead
  of freezing. New log `155 <KB free> <KB free after release> <KB needed>`.
- **Your power-up music cut off** when the other player changed caps.
- **The other player teleporting no longer fades your screen, moves your
  camera or shows the touch-screen arrows** on your console.
- **The hidden Lakitu no longer flies to you and talks again** when the
  other player already had the talk.
- **Off-screen coins** decided whether they could be touched from each
  console's own camera, which could differ between consoles. The nearer
  player now decides, the same on both.
- **Chain Chomp release with two players**: the Chomp could lock one player
  and free the other, so the release never ended or broke the other player's
  star dance.
- **The other player in mirror rooms**: its reflection is drawn even when
  its body is off screen.
- **Mid-level join leftovers**: dropped coins (rebuilt on the newcomer, up
  to 36), iron balls and water bombs (removed on both, their spawners reset)
  were different on each console after a join. Gaps in the join transfer
  were fixed too (a role decided late, full tables), and objects only one
  console has are now reported in the log.
- **The lobby's link icon** always showed 0 bars in co-op. It now shows the
  radio level.
- The far-player rule (2000/1800 units) never applied to players (see
  Performance).
- A meeting sync step that could run on only one console (`Coop_MeetSync`)
  (from the work log).

## Removed

- The other player's teleport effects on your screen (fade, camera snap,
  touch-screen arrows): see Fixed.
- Under native sync, the old v1.0 state streaming paths (`mods/wbt_api.cpp`,
  `mods/wbt_context.cpp`) are compiled out (`Coop_On()` is 0 when
  `COOP_NATIVE`).

## Known issues

- **Nothing of the latest changes has been checked on a real DS**: NPC
  talks, the background save, the animation cache, the desync check, the
  join convergence, the music changes, the head, the network icon, the
  cannons. The wireless exchange timing, the catch-up frames and the second
  packet per frame have not been checked on hardware either.
- **Big star gates opened by the other player**: implemented, not tested yet.
- **NPC talks**: only the five NPC types above are handled. If you meet the
  other player more than 8 frames into a talk, nothing is forced: the talk
  stays on their console only.
- **"Saved" shows before the save is on the cartridge.** Turning the console
  off in the next 0.5 to 2 seconds loses that last save. The previous save
  stays valid.
- **Mid-level joins**: other spawners (Bullet Bills, the flying books) are
  not brought in line at a join.
- The other player's first spawn in a level may still load its animations
  inside the co-op step (about 8 ms on one frame was measured before the
  cache rework; not measured again).
- The adaptive input delay (2 to 5 frames depending on the radio) is not
  done.
- `COOP_WM_RETRY` (radio retry settings) is coded but off.

---

## Technical

### World sync on mid-level join (`mods/extra/coop_native.cpp`, `Coop_Wx*`)

- At frame `COOP_WX_MF` (`COOP_LS_MEET + 2`) both consoles index their level
  objects by death id. Then, 24 ids a frame (`COOP_WX_K`), both fingerprint
  each object per 64-byte block (`COOP_WX_BLK`) on the same frame.
- Role (log 93): the console that has been in the level longer has the
  world (the host on a tie); both just arrived: nothing to send (role 3).
- The newcomer sends its fingerprints. The first console queues the blocks
  that differ (a whole active object goes) and streams them in chunks. Only
  plain values travel: heap/VRAM pointers stay local, uniqueIDs are mapped to
  the newcomer's numbering.
- Nothing is applied on receipt. The number of chunks to apply rides with
  the inputs, and both consoles write the same chunks at the same frame
  (`Coop_WxApplyAt`): the newcomer the received ones, the first console its
  own original copy. Fingerprint mismatches (log 20) are not counted while it
  runs.
- 296 bytes a packet: the player state's 96-byte particle area plus a new
  200-byte bulk room (`COOP_BULK`, `CoopChildPacket.bulk`; parent:
  `players[1]`). Selective acknowledgements, resend after 8 packets
  (`COOP_WX_RESEND`), receive queue of 4. The tables (~45 KB) live on the
  root heap (`Memory::Allocate(size, 4, rootHeapPtr)`, never the current
  heap) for the transfer only. `Coop_WxIndex` asks
  `VMaxAllocatableSize()` first (size + 16 KB), calls `Coop_AnimFlush()`
  when short, logs `155`, and allocates only if there is room. No room: the
  session goes on without the transfer (each plays alone, log
  `95 0 <size> x2`).
- Spawned actors (`mods/extra/coop_spawn.cpp`): the first console's stream
  ends with a section (death id -2) that both apply at the same frame, after
  every block. Each console removes its own dropped coins, the iron balls a
  spawner made (spawner count and timer reset alike) and dropped water bombs
  and their pieces (`Coop_SpPurge`); then the first console's dropped coins
  (`COOP_SP_N` 36 at most, 22-byte records, 12 a chunk) are spawned again on
  both, resting or hopping as they were. Log 145.
- Leftovers reported once all fingerprints are in: objects only the newcomer
  has, objects only the first console has, blocks a full queue dropped,
  tables full. Logs 146, 147.
- When the bulk room is free, the whole blob (108 bytes) goes in it with a
  checksum (`Coop_BlobSum`) instead of ~46 frames of `echoH` parts (those
  still go).
- Per-object random streams: in a session each level object
  (`mDeathTableID >= 0`, not players) draws from its own state, built from
  the frame and its id, restored after its Behavior (`COOP_RNG_BACK`).
- Logs: 93 role, 94 fingerprints, 95 end, 96 progress, 97 records, 145-147.

### Desync check (`mods/extra/coop_spawn.cpp`, `Coop_SpHash`)

- The fingerprint sent every 30 frames has three parts: bits 24-31 the
  actors' random state (all 32 bits folded; the per-frame check 47/49 only
  sees the low 8), bits 12-23 the level objects (death id >= 0, order-free
  sum), bits 0-11 the spawned ones (no death id). Players and the actors each
  console has its own way (camera, HUD meter and map) are left out.
- The players' random state (`data_ov002_0210e160`) is no longer hashed:
  its only draws pick a voice clip or a Yoshi egg's tilt, and a held or
  corrected player runs them on one console only.
- Log `20 frame parts n` (parts: 1 random state, 2 level objects, 4 spawned;
  the first 3 mismatches of a session). At the first one, both consoles dump
  every object at the mismatch frame + 60 (logs 140-144, at most 400 level
  and 64 spawned lines, once a session, `COOP_LOG` builds only).
  `tools/coopdump.py test/user/log` (new) diffs the two dumps and names the
  actors.

### NPC talks (`mods/extra/coop_talk.cpp`)

- In `St_Talk` the truth names the NPC: death-table id + 1 in 10 spare bits
  (state timer bits 8-13 and step bits 4-7, `Coop_TkId`, read by
  `Coop_NsTakeV`). The timer's low 8 bits still carry the head pitch.
- `Coop_TkTruth` (from `Coop_NsFix`): a truth that began a talk within
  `COOP_TK_FRESH` (8) frames, its box not closed yet, that our run of the
  other player does not have puts ours in the same talk at step 0 with the
  same NPC. The NPC's next update starts it: its talk cylinder is shown that
  player (`Coop_TkPoke`); King Bob-omb's nearest player is set to it.
- The first box close realigns both consoles: its wait counts from the
  owner's record of the truth's frame (`Coop_TkBase`), so a box closed
  before ours opened still counts. What the talk gives (cannon, Toad's star,
  the fight) comes after a close: the same frame on both.
- Bob-omb Buddy cannon scene (state 2): steps 1 and 3 wait on each
  console's own camera pan. The talker's console pans and, arrived, bumps
  its closed-box count (`Coop_TkBump`); every console ends the step when the
  count moves, so the shutter opens at the same frame. Till then the step is
  parked (`TK_PARK`, restored by `Coop_TkAfter`).
- While an NPC updates for the other player's talk (the Buddy's scene, King
  Bob-omb's talks), what it does to our camera (look-at, position, hold bit,
  cannon view) is undone after its update. Shakes stay.
- NPCs: Bob-omb Buddy 181, `KANBAN` 183, `TATEFUDA` 184, Toad 185, King
  Bob-omb 189. Logs 130 (talk forced), 131 (talker's pan arrived), 132 (step
  ended).

### Background save (`mods/extra/coop_save.cpp`)

- `SaveData::SaveDataToCart` and `ReadDataFromCart` jump to `Coop_SvWrite` /
  `Coop_SvRead` (first two words patched at the first frame; retail bodies
  callable from trampolines).
- The image (retail sum and magic, then the data) is queued per slot, a
  newer one replacing a queued one. A thread one priority below the game's
  writes it per 32-byte page, primary then mirror (`+0x1000`), ascending: it
  reads each page back and programs + verifies it only if it differs. The
  mirror is not touched until every primary page is right, so a power-off
  leaves one valid copy, old or new.
- One `CARD_LockBackup` per page: a file load waits one page at most. Async
  requests, result taken in the card thread's callback while the lock is
  held.
- In a stage the call returns at once (success). Elsewhere (file select,
  boot, minigames) it waits for its job, as retail. Every read waits for the
  queue first, and so does a closed lid. Anything else (not the 64 Kbit
  EEPROM, a download-play child, another thread, an unknown slot or size)
  goes to the retail body once the queue is empty.
- `Coop_SaveSync`: the mirror save of the other's file now goes ~120 ticks
  after the peer's save even in a session when the background writer is on
  (`Coop_SaveBg`). If the writer could not start (log `125 0 0 <reason>`),
  the mirror save waits as before: no session or a queued exit, forced
  after 3600 ticks. Logs 29, 124, 125.

### Frame pacing (`mods/extra/coop_pace.cpp`, `mods/unit0203d7b8.cpp`)

- Wake from the last wake: the main loop's vblank count runs from its
  previous wake, not from the end of the link step's hold.
- Second packet: `Coop_OnSendDone` jumps to `Coop_OnSendDoneX`, which sends
  the same frame's packet once more in the intermediate vblank, or the next
  world-sync chunk during a transfer (`Coop_WxBuildB`). Never on a catch-up
  frame or during a hold.
- Catch-up (`COOP_PACE_CATCH 1`): the console behind may run one frame in 1
  vblank, at most 1 in 4 (1 in 2 when calm).
- Meeting alignment: frame 0 waits for the other's first packet. Log 89.
- `COOP_LS_DELAY 2`, new `COOP_LS_MEET 3` (meeting, spawn, `Coop_MeetSync`,
  `COOP_WX_MF`, `COOP_NS_VF` keep the old timing). Compile-time check
  `CoopLsDelayOk`.
- Late capture: a held frame re-reads `PAD_Read()` after the hold. Each
  frame's record is written once (`sLsW`). Log 98.
- Leaver detection: `Coop_PeerLeft` (its control part reports another level)
  ends the hold at once. Log 99. The exit is announced as soon as it is
  queued (`NsEnd(3)` in `Coop_BlobStep`).
- `COOP_WM_RETRY` (MP retry 1, fixFreq 0) is coded and off.
- `Coop_TickOutside` replaces `Coop_Tick` in `daPly_c` and `dMeter`: in a
  session `Coop_NsStep` sends.
- The link runtime struct moved to `include/coop_rt.h` so mods/extra can
  read the send state.

### Other player sync (`coop_native.cpp` `Coop_NsFix`, `mods/extra/coop_head.cpp`)

- A held player (`sNs.stDiff >= 2`, or at once during the first 30 truths
  after a meeting, `COOP_NS_MEETW`) skips its state logic
  (`Coop_PuppetBehavior`) and shows the owner's animation and frame. Its
  collider stays active. Crouch and crawl became "free" states.
- From `COOP_NS_VF` the truths carry speeds (`sx..sz`), state timer (`sry`)
  and step (`sch`) with no extra bytes (`Coop_NsTakeV`). Log 31. In
  `St_Talk` the timer field carries the head pitch toward the talk target
  (`Coop_NsTalkSt`) and the NPC's id (see NPC talks).
- Animation frame fixed by difference. The owner's animation is adopted at
  its current frame (`Coop_AnimAdopt`), with loop or once mode from bit 15.
- `St_CameraZoom`'s head pitch for the other player is rebuilt from its
  stick input (`Coop_ZoomLook`, swapped in for `func_ov002_020cac60`).

### Music and system sounds (`mods/extra/coop_music.cpp`)

- `SetNewHatCharacter` (`Coop_HatChange`): the `NCS_GRP_CHARBGM_x` reload
  (`func_ov002_020e6350`) runs for `gLocalPlayerId` only, and the cap
  change's 2D sound for our player only. `Coop_OurCharBgm` reloads our group
  when the other's character change or voice load freed one of its wave
  archives.
- For the other player (`gActivePlayerSlot != 0` or `p != gPlayers[0]` in a
  session): no `func_02012790` system sound (`Coop_SysSe`: Kuppa laugh, pipe,
  power-up, return to castle, `GET_STAR`, `STARDOOR_UNLOCK`, buzzer), no
  `SYS_BIG` (`Coop_MegaStart`), no music duck or restore
  (`Coop_MusicDuck`/`Coop_MusicBack`), no castle music after its first talk
  (`Coop_TalkBgm`), no Big Boo merry-go-round sub music (`Coop_GroundSub`),
  no low-health alarm (`Coop_AlarmLong`).
- The sleep zoom (camera flag `0x2000`) is set and cleared for the local
  player only (`mods/d_a_ply_methods.cpp`). The call sites keep the retail
  `.text` budget.

### Flags (`mods/extra/coop_flags.cpp`)

- Save words `flags1`, `flags2`, rabbits, cannons and `stars[0..29]` go one
  word per frame in the player state (`eventSeq/Type/Param`, index in
  `fx.deathPage`'s high nibble) and are ORed in. Masked out: each
  character's lost cap and the cap a Toad holds (`flags1` bits 24..29),
  `flags2` 0x10000 (the main door's "Lakitu, come"), and the coin records.
- Outside a session `Coop_SyncWorld` hands them to `Coop_FlagsRx`. In a
  session `Coop_FlagsStep` sends and takes them.
- `Coop_FlagsLakitu` removes the hidden `C_JUGEM` variant 1 once `flags2`
  0x20000 is set by the other. Log 120.

### Input locks (`mods/extra/coop_lock.cpp`)

- Lock reasons: pause, our message box (`data_0209d660`), a Kuppa script,
  the level-clear screen, a queued level change. While locked, the sent
  record has no buttons, d-pad or touch (camera yaw kept). Local menus still
  get the real sample. Buttons held across the lock stay out until
  released. Log 114.

### Doors (`coop_native.cpp` `Coop_DoorStep`/`Coop_DoorUnlock`/`Coop_DoorLateIn`, `mods/extra/coop_door.cpp`)

- Star count for a door: the owner's, from the truths' spare byte
  (`Coop_DoorStars`). A held player decides nothing (`Coop_DoorHeld`).
- Late entry: a push/pull door (no-control kind 7) the other went through
  is entered late from a parked state (kind 0x13). Log 73 6.
- Star gates (`daStarGate_c`, actor 354): the first player in front, by aid,
  is served on every console. The unlock and opening run here for the other
  player, minus our view (camera hold, ChangeArea, music fade). Log 73
  11-14. Not tested yet.

### Cannons (`mods/extra/coop_cannon.cpp`)
- The barrel is the cannon actor's own model (`houdai.bmd`, `daCnn_c` variant 2), drawn for the other player only while it aims (step 3), at its lockstep aim. The pitch is rebuilt on both consoles from each slot's input record, the way the cannon camera computes it, so the other player's shot no longer reads this console's camera pitch (a desync).
- One rider: retail's own refusal plus a refusal within 200 units of a cannon the other player is in; same-frame ties go to aid 0 on both consoles.
- Occupied cannons switch their collider back on (radius 160, height 300, the water-bomb cannon's settings) from the end of the rise to the shot.
- Logs 150-154.

### Network icon (`mods/extra/coop_net.cpp`)

- Top screen at 8,184 (the lobby's spot). It borrows OBJ tiles
  0x1d6/0x1d7/0x1f6/0x1f7 from `LC_CONGRATULATIONS` and gives them back at
  level clear. Graphics come from the download-play scene's lobby icons,
  recoloured into palette rows 8 and 9.
- Bars = min(hold vblanks, longest packet gap, frames without a packet, WM
  link level) over 32-frame windows. Drop at once, +1 bar after two better
  windows. Link lost (no packet for ~8 s, or the radio gone and 1.5 s
  silent): the empty icon blinks. During a hold the frozen OAM entry is
  patched. Log 121.
- `func_0203d9f4` (the lobby icon) returns `Coop_NetLevel()` when co-op is
  active. On `dScMB_c` ("LOADING GAME DATA...") slot 3 of the graph callback
  is ours (`Coop_NetMb`) and draws the lobby icon at the WM link level.

### Voices, saves, spawn

- `Coop_VoPeer` / `Coop_VoiceGroup`: the other's voice group goes above ours
  at level load. Ours is not reloaded. Log 84 (35 in the perf build).
- `Coop_SaveSync` moved from `mods/unit0203d7b8.cpp` to `coop_native.cpp`
  (see Background save). File record only. Log 29.
- `Coop_RedPrep`: the red Yoshi egg palettes at `Coop_NsSpawn`.

### CPU work (`mods/extra/coop_actors.cpp`, `coop_two.cpp`, `coop_anim.cpp`, `coop_native.cpp`)

- `daCoin_c::Behavior` is now `asm b Coop_CoinBehavior` (keeps the retail
  size of `mods/d_a_coin.cpp`): an ITCM fast path (~180 bytes) for idle
  placed coins, otherwise a verbatim copy of the retail Behavior.
  `Coop_CoinMag` replaces `VEC_Mag(&mCamSpacePos)` for the off-screen
  collider under native sync. Logs 75-77.
- `dBgCh_*` loops and `dCc_c::Process` (`Coop_CcProcess`): single-axis
  reject before the root, owner read after the position tests.
- `Coop_ShadowRenderAll`: frustum cull of queued shadow volumes. `DropShadow*`
  hooks: shadows follow this console's camera (`CamBits`).
- Virtual cameras (`COOP_CAM_D` 1000): each player's camera is rebuilt from
  its record's `inputYaw`, with a wide wedge plus a ring around the player,
  so logic culling is identical on both consoles.
- `Coop_FxHide`: during an update that runs only for the other player, the
  particle manager's free list is emptied (spawns fail as on a full pool),
  then restored. Excluded: bosses, Mr. I (0x106/0x107), Pokey (0xf0/0xf1).
- `mods/d_a_ply_methods.cpp` call swaps into `coop_two.cpp`:
  `Coop_PlyAnimBones`/`Coop_PlyBoneMtx` (limb subtrees left out, mirror check
  `Coop_MirrorSees` for sublevel 0x2f and 5/area 3), `Coop_TpSnap`,
  `Coop_TpBright`, `Coop_TpEnd`, `Coop_TpArrowsOff` (local player only).
- Animation cache (`coop_anim.cpp`): `SharedFilePtr::Release` ends in
  `Coop_FileFree`. A player animation file whose last holder lets go is kept
  with one reference of its own. It covers both handle tables
  (`data_ov002_020ff480`, anims 0-48, and `data_ov002_020ff790`, anims
  49-183: 736 entries); v1.1's first version only knew the first one.
  `COOP_AN_N` 48 files, `COOP_AN_BYTES` 96 KB unused at most, files over
  12 KB not kept, root heap only, kept only while the root heap's largest
  free block stays over 64 KB; the one unused longest goes first.
  `Heap_t::Allocate` is hooked: a failed root allocation lets every unused
  kept file go and tries again. Wait, walk and run of each player's character
  are read ahead, one file a frame. Let go on a scene change request or with
  no scene alive. The flush at `COOP_WX_MF` is gone. Logs 54, 57, 115, 116
  (perf build).
- `Coop_Closest`: one hardware root from the squares (checked on 300,000
  cases against the old one). `Coop_ObjById` batches lookups.
  `Coop_WxIsUid` range early-out. `Coop_Native`/`NativeRunning` read the
  runtime directly. Rare blocks moved out of `Coop_NsCull`, a 17-id
  special-case table (`sNsOwn`).
- `Coop_ChompPin`: in `daWanwan_c` state 3, the nearest player is the one it
  locked. Log 74.

### Build (`tools/fast_mod_build.py`)

- `ITCM_EVICT`: `_dadd`, `_dmul`, `_dsub`, `_ll_ufrom_d` (4,984 bytes) leave
  ITCM. `fix_boot_words` patches `_start`'s IRQ handler address, the ITCM
  arena start and `CARDi_IsInTcm`'s ITCM start.
- `ITCM_OBJS` (final link only): vector math, `cstd_sqrt`/`atan2`, clipper,
  `FX_mtx43`, `ApproachAngle`, `Matrix4x3`, `FX_cp`, `GX_g3imm`,
  `GX_SendFifo48B`, `func_020458a8`, `func_0204547c`. mods/extra can use
  `#pragma section ITCM` (`.itcm` added to `COOPX_SECS`). `check_itcm_obj`
  rejects data in ITCM. The build stops if ITCM runs into the top 0x200
  exception stack, and prints the free and usable ITCM.
- Final 1.1 ROMs: 1312 usable ITCM bytes. Main RAM arena from retail:
  release -102,944 bytes, play (debug log) -108,320, perf -134,592.
- Release ROM: `COOP_LOG 0`, `COOP_PERF 0`.

### Perf build and tools

- `COOP_PERF 1` (new switch in `include/coop.h`, off by default): bottom
  screen stats every 64 frames (`COOP_PF_WIN`; the comment in `coop.h`
  says 32). Logs 17/18/11 (frames), 90/91 (per actor
  type), 80 (two players), 82-88 (pacing), 27/28 (radio), 100-103 (spikes),
  104-109 (PC sampler on timer 3, ~4.1 kHz, `mods/extra/coop_prof.cpp`), 60/67
  (file loads), 66 (stack), 110-113 (blocking waits: `OS_SleepThread`, EEPROM
  writes, sound archive reads, with caller chains), 54/57/115/116 (animation
  cache). `dActor_c::AfterRender` goes through `Coop_AfterRender` (timed).
- `tools/perflog.py` (new): summary of a perf log, host against guest. It
  matches spikes across consoles, shows what came just before
  (`--before N`), names profiler buckets from the link map, and keeps
  melonDS's own lines (EEPROM flushes) in the timeline.
- `tools/coopdump.py` (new): diffs the desync dumps (140-144) and lists the
  join's lines (20, 145-147).
- `tools/coopplay.sh`: OpenGL renderer by default (`COOP_GL=0` for the
  software one).
- Docs: `docs/coop/optimisation.md` (French work log for 1.1),
  `docs/coop/TESTS.md` (1.1 tests), `docs/coop-debug-codes.html` (log codes),
  `docs/coop/native-sync.html` / `native-sync-en.html` (1.1 overview).

### README

- Screenshots with captions: Bob-omb Battlefield with two players, castle
  grounds, separate rooms, Yoshi eggs and shell, the DS menu, title,
  lobby, "YOU ARE", and the "partner disconnected" message (commit
  `f9253cc`); for 1.1, the network icon, a message read on both consoles, a
  key door, the Bob-omb Buddy's cannon and the first-person look.
