# Known issues in 1.4

What we know is still wrong or limited. For the rest, see the
[open issues](https://github.com/RoxasYTB/sm64ds-coop/issues).

## Limits of the design

- Another player, or an enemy next to them, can be a little off on your screen for
  a moment before it catches up.
- The host switching off ends the game for everyone: a DS game cannot pass the
  host role to another console.
- Only the players who are in the last fight are in the ending. In front of the
  castle, the others see it and keep playing. Inside the castle, or in another
  level, they do not see it.
- The short scene for your first cap, and the hints the first time you get a power,
  do not play while someone else is in your level: the level would have to stop for
  everyone.
- "Saved" shows before the save is on the cartridge. Wait about 2 seconds before
  you turn the console off. The previous save stays valid.

## Consoles and emulators

- The co-op is tested on emulated consoles, at a DS Lite's own timing. Games of 2
  and 3 have been played on real consoles, also between different models. Games of
  4 real consoles are less tested. Reports are very welcome.
- A white top screen at the start, on a 3DS with TWiLight Menu++: update
  TWiLight Menu++ (nds-bootstrap comes with it).
- On consoles whose loader stays in the ARM7's memory (nds-bootstrap's B4DS mode,
  some flashcarts), the other players' voices can be silent in some levels
  ([#51](https://github.com/RoxasYTB/sm64ds-coop/issues/51)).
- melonDS with its JIT recompiler on (off by default) keeps running after a bad
  memory access, so the crash screen may not come up there.
