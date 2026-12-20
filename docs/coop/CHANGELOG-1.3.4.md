# Super Mario 64 DS - Co-op Edition: v1.3.4 (draft)

Changes since v1.3.3 (tag `v1.3.3`). The game code changes: v1.3.4 does not
pair with v1.3.3 or older, every console needs it.

## Fixed

- Castle, upper floor: crash at the Power Flowers in the mirror room
  ([#24](https://github.com/RoxasYTB/sm64ds-coop/issues/24)). These flowers
  belong to Luigi: the game makes them only when Luigi is the player nearest
  to them. With a Luigi in the group, every console had them, and a Mario
  touching one froze every console (the balloon's music, which the castle
  does not load). Only Luigi can now take them, as in the game alone.
  Checked in the Coop Lab (2 consoles, Luigi and Mario, each flower touched
  by Mario): no freeze, Mario stays Mario.
- 4 players, Exit Course from the pause menu by the host (and any load on
  the host while the others play a level without it). The host relays the
  others' packets, so while it loads (its castle, or a level) the three
  others hear nothing. After half a second they ended their session, each
  played on alone, and the session they formed again went out of step in 3
  runs of 5. Now, while the host is not in their session, they wait for it
  through its load (up to about 3 seconds) and play on together in the same
  session. A host that goes silent while it plays in their session is still
  treated as gone after half a second (switched off, out of range).

## Pairing

- Two different versions no longer pair (a v1.3.2 paired with a v1.3.3, and
  the game then went out of step). The host's beacon now carries the co-op's
  protocol version, and a guest joins a host of its own version only. A
  guest that finds a host of another version does not join: it plays the
  link's error sound and keeps waiting, as when no host is there. A v1.3.3
  or older guest does not see a v1.3.4 host either. The game alone does not
  change.

## Build

- `setup.sh` and `build.sh` are enough to build the ROM. The co-op's
  messages, the banner (its title and icon) and the title menu's HOST and
  JOIN buttons came from files changed by hand in the decomp's extracted ROM.
  They now come from this repository: `tools/add_coop_messages.py` (the
  texts), and text patches in `assets/` (the changed bytes of the icon and
  of the menu's texture banks, with the SHA-1 of the retail file and of the
  result; no retail file is in the repository). `build.sh` applies them with
  `tools/coop_assets.py`, from the retail files kept in
  `extracted/originals/`. `setup.sh` extracts the retail ROM when it is
  given. The ROM built is byte for byte the same.
- `tools/message_bank.py` (from the SM64DS decomp, MIT) is in the repository:
  `add_coop_messages.py` needs it.

## Known issues

- Castle Courtyard, 4 players: the Boos still go out of step now and then
  (about 1 session in 5 in the lab). Each console runs every player from the
  same inputs, and corrects its copies of the others with what their owners
  send (their "truth"). A copy that cannot follow its owner (a player met in
  the middle of a jump) is held at its last truth, which comes in at a
  different moment on each console. Applying every truth at a fixed frame on
  every console was tried: it went out of step more, because the owner's own
  console never waits for its truth, so the copies stayed apart from it for
  longer. Not fixed in this version.
