# Super Mario 64 DS - Co-op Edition: v1.3.6

Changes since v1.3.5 (tag `v1.3.5`). The co-op version is now v1.3.6
(COOP_PROTO 0x0136): v1.3.6 does not pair with v1.3.5 or older, every console
needs it (a v1.3.5 guest shows VERSION MISMATCH).

## Crash and freeze screens

- The bottom screen's text keeps a blank column on each side: its first
  and last columns were cut by the screen's edge (the C of CO-OP, PC, LR).
  The longest lines fit: the level's name and its area, star and process
  are now on two rows, and a function's name is cut short before its
  offset (coop_fix_star_s+20), not the offset.
- The plain text screen (a crash inside an interrupt) no longer runs past
  the right edge: it gives the repository as RoxasYTB/sm64ds-coop, after
  "report it on GitHub:".
- The crash screen covers the whole game, not only the co-op session
  (v1.3.5 armed it at LOADING GAME DATA after HOST or JOIN). From the
  boot on (NitroMain: before the first overlay is loaded) a crash shows
  the plain text screen; from the game's first frame (the title screen,
  the menus, a game alone) the full one. On the Nintendo logo, while the
  game still loads its files, the full screen gives way to the plain one.
  Before NitroMain (the SDK's start-up), nothing yet. The freeze screen
  stays a co-op session's. Cost: 4 bytes of code, no memory.
- Out of a level, the bottom screen gives the scene instead of a level 0:
  SCENE BOOT, TITLE AND MENUS, LOBBY, DOWNLOAD PLAY (the guest's LOADING
  GAME DATA), STAR SELECT, START-UP (before the boot scene)...; out of a
  session NO SESSION instead of P1 GUEST. The code carries both (a byte
  more: 36 characters); tools/crash_decode.py reads them, and still reads
  the 34 characters of v1.3.5's.

## From "YOU ARE" to the level

- No more white and black flicker between the lobby's "YOU ARE" screen
  and the level: the screen stays white from the lobby's fade out to the
  level's fade in, as in solo from the file select. On the way, the game
  goes through the main menu and loads the level, and each of those
  showed black for a moment, then the level's first picture before its
  fade.

## Coin count after a player leaves or comes back (#25)

- The coin count no longer grows when a player leaves the level and
  comes back. Each console added the leaving player's coins to its own
  count, and when the players met again each one's count came to the
  others, so the coins doubled at each departure or arrival. A player
  who leaves now gives its coins, red coins and silver stars to one
  player only (the lowest player number still in the level), and a
  player who stays keeps its own.

## The castle grounds' rabbit (#29)

- The rabbit's music no longer plays on for good on the other consoles
  once a player has caught the rabbit. It stopped only when the message
  box closed on the console that showed it: the catcher's. And a player
  who then talked to the rabbit no longer freezes before the message
  (the rabbit waited for its music, which could not start while the
  other one played).

## Big Boo's Haunt, "Go on a Ghost Hunt" (#30)

- The Big Boo now appears when the players beat the five Boos together.
  A beaten Boo talks to the player who beat it, and only then counts
  itself; on the other consoles that player's copy never entered the
  talk, so each console counted only its own player's Boos (3 and 2
  never made 5). The copy now enters the talk too, and the Boo counts
  on every console.

## The rabbits' colours (#37)

- A rabbit no longer takes the wrong colour on the console of a player
  who arrives later (yellow turned brown, green turned orange). Such a
  rabbit took its colour from the model all the rabbits share, after
  another rabbit had already changed it.

## Every played character's rabbits

- The castle's rabbits now follow the session, not the console: a
  character's rabbits are there as soon as one player of the session
  plays that character, wherever that player is (another level too). The
  same rabbits, in the same colours, on every console, in the castle
  grounds, the courtyard, the castle's floors and the playroom (its gate
  too). Before, each console made only its own character's rabbits. A
  rabbit whose character's player is in another level waits where it is,
  drawn (each console's state, sent from any level, gives its character).
- Only the player of the right character catches one of its rabbits. For
  the others, no grab, no Yoshi tongue and no talk: they go through it,
  and it neither notices nor flees them. The catch shows on every
  console, as #29's. A caught rabbit comes back without its key, as alone.
- A player who joins or changes character brings its rabbits at the
  area's next load, not in the middle of it.

## A cap of another character on the map (#27)

- A character wearing another character's cap shows that cap on the map
  (Mario with Luigi's cap: a green cap); the life icon keeps its own, as in
  the game alone (power_meter.cpp render_life_count draws the character's
  own icon, minimap.cpp the cap it wears). The cap's colours had to fit in
  the head's colours, found none free, and took the nearest ones: Luigi's
  cap on Mario showed as Mario's own. Another player's icon takes the cap's
  colours and fits the head's in; a player's own icon shares its colours
  with its life icon, so its cap is a sprite of its own above the head, in
  the nearest of the game's two VS cap palettes.

## A file's character not unlocked (#36)

- A file whose character is not unlocked in it (the files the save
  overwrite bug of v1.3.2 cloned: everyone a Mario) now starts as Yoshi,
  the character every file has.

## Dire, Dire Docks' whirlpool (#31)

- The players no longer all die at the whirlpool on the way in. The
  entrance's second spot is the bottom, under the whirlpool: a player
  went to its x and z, at the surface, right above it (a block's spots
  now count only within 200 units in height: the spawn's own spot).
- The whirlpool drags and kills only the player it caught. It read the
  nearest player every frame and killed each console's own player, so
  one player caught took everybody out of the level. It keeps its catch,
  and only that player's console has it die; once that player has left
  the level, it spins again and can catch the next one.

## Flashcards and nds-bootstrap (#32, #20)

- No more white screen or crash with a loader that stays in memory
  (TWiLight Menu++ on a DS or DS Lite, nds-bootstrap in DS mode, a DSi
  flashcard): Hazy Maze Cave after the star select (#32),
  Bob-omb Battlefield's egg on the host (#20, the same cause). The co-op made a heap of
  the ARM7's free main-RAM arena, where such a loader keeps its card
  engine, its menu and its cheats: Hazy Maze Cave in 2 players filled all
  of it, and the next card read ran into data. The co-op now takes that
  arena only when every word of it is zero (nothing lives there); else
  its allocations go to the actors' heap, as before that heap existed.
  On a 3DS, an emulator or a cartridge, nothing changes.
- Lab: LAB_LOADER=1 fills the loader's range (0x023DA400..0x023FF000)
  with a pattern before the game starts; tools/loader_check.py reads it
  back. 2 and 4 players, levels 1 to 12: the pattern intact, no heap
  failure (log 191).

## A new file's opening

- A new file in co-op plays the game's opening, as alone: Peach's
  letter, Lakitu's flight to the pipe, Mario, Luigi and Wario coming out,
  the roof. v1.3.5 skipped it (the file started in control in the
  garden), and its first try at the opening looped on the letter (the
  co-op ran its puppet logic on the opening's script players).
- In the opening's first part the game's own Yoshi sleeps on the castle's
  roof (the cutscene sets him there on its first frame); after the fade
  he wakes lying in the garden, where the player takes control. The
  co-op moved its player to its spawn on the second frame, so the roof
  was empty: a player now goes on its entrance (spread by aid) only when
  it starts in a level near that entrance, not at a cutscene's spot.
- On the roof, every connected player's Yoshi sleeps in a row around the
  console's own, in its colour (one per player, the same row on every
  console, the host on the right). They go at the fade; then every
  player wakes in the garden, apart, and gets control at the same time.
  Each sleeper has the game's shadow under it (the same cylinder and
  size), and the game's spot, where no one sleeps in a session, none.
- Luigi and Wario are drawn on every console (a co-op gate drew a player
  other than the first only for a peer in the level), and Luigi bounces
  off Wario's head as alone (the co-op sent the stomp to a peer).
- The opening shows the game's screens, without the co-op's: no player
  icon on the map in its first part, no arrow before the control, no
  link icon. Nobody meets nobody before the control (no lost lives, no
  stomps), and the level's age starts at the control.
- Checked against the game alone (EU ROM): the same picture,
  sound and timing on every console in 2, 3 and 4 players, but for the
  roof's sleepers, the player's colour, and the clouds on the bottom
  screen and Mario's smoke, which are random (alone too).
- Nobody joins in the middle of the opening: a guest that joins then
  waits in its lobby until the host has control, then comes in beside the
  others, in control, without the opening (it played it alone, and the
  host's end of the opening came in the middle of it: an empty roof). It
  is not on the roof.
- Debug builds (COOP_START_LEVEL) and an existing file still start in
  control, without the opening.

## Checked

- In the Coop Lab, each fix on its own (the lab's scripts, the issue's
  case): the coins of #25 in 3 players (6, then 6 after a player left and
  came back; 6 then 8 then 16 before), the rabbit of #29 (its music stops
  on the other console, the next talk opens its box), the rabbits'
  colours of #37, the caps of #27 (Luigi's green, Wario's yellow), a file
  set to a character it has not unlocked (#36: Yoshi), the whirlpool of
  #31, the loader's range of #32 and #20 (2 and 4 players, levels 1 to
  12, the pattern intact). #30 is checked in the code only: the lab's
  script could not aim at the Boos.
- From "YOU ARE" to the level, host and guest, an existing file and a new
  one: the screens' brightness read every frame (the lab's register log),
  white from the lobby's fade out to the level's fade in.
- The new file's opening in 2, 3 and 4 players, checked against the game
  alone.
- The crash screen on the title screen, the menus, the Nintendo logo and
  the boot (a crash made on purpose in a test build).
- On the final debug build: the same state on every console in 2 and 4
  players (castle 1F, two runs and a third, the same), and the level
  sweeps in 2 and 4 players, levels 1 to 12: 30 fps, no divergence, no
  error, crash or freeze screen.
- The release build in French (the tightest heap): two consoles pair in
  v1.3.6 and play.

## Known issues

- Still open, waiting for a photo of the v1.3.6 crash screen or a way to
  make it happen: a level that comes back wrong after players leave and
  return (#26), Mario's life icon in green (#28), crashes in Lethal Lava
  Land (#33) and with Shifting Sand Land's crazed crate (#35).
- melonDS with its JIT recompiler on (off by default) runs on after a bad
  memory access, so the crash screen may not come up there.
- The other known issues of v1.3.4 are still there (Castle Courtyard's
  Boos in 4 players, the star select screen when the host leaves).

## Code

- coop_native.cpp is in 29 parts by subject (mods/extra/coop_native/),
  still one translation unit: the ROM is byte for byte the same.
- The co-op's names follow the readable decomp's convention: functions
  coop_snake_case (the crash screen and the decoder show them so), file
  statics s_snake_case, globals g_coop_snake_case, types CoopPascalCase,
  their abbreviations spelled out (Wx transfer, Ns sync, Cr crash...).
  The ROM is byte for byte the same but for the crash screen's name table.
  The list of the old and new names: tools/renames/R1-coop-names.tsv.
