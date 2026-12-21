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
  protocol version (the second word of its game id: 0 in every build before
  v1.3.4), and a guest joins a host of its own version only. A guest that
  finds a host of another version does not join: it shows the error screen
  below (VERSION MISMATCH, with the host's version and its own).
- The other way round, a v1.3.4 host lets in only a v1.3.4 guest: the guest
  now gives its version as it connects (the connection's child SSID), and
  the host disconnects any other guest before it takes a seat in the lobby.
  A v1.3.3 guest never joins a v1.3.4 host anyway (it joins a host whose
  version word is 0 only, and keeps searching); v1.3.2 and older check
  nothing, and joined. Checked in the Coop Lab with the published v1.3.2 and
  v1.3.3 ROMs (their xdelta on the retail ROM), both ways.
- The game alone does not change.

## Error screen

- A guest that cannot play on now shows an error screen, in the style of
  "LOADING GAME DATA...": a title in the game's big letters, which wave like
  that screen's, and a short description in the dialogue boxes' font, on
  both screens, in the game's language (English, French, German, Italian,
  Spanish). It plays the chime of "LOADING GAME DATA..." as it comes up,
  then the game's link error alarm. It stays until the console is turned
  off (the link and the music are stopped). The cases:
  - VERSION MISMATCH: the host runs another version. "Host: v1.3.3 or
    older" (or the host's version), "This console: v1.3.4", "Use the same
    version everywhere."
  - CONNECTION LOST: the host left (turned off, out of range), in a level or
    in the lobby. "The host left or is out of range. Turn this console off
    and on to play again." The guest's "Host disconnected" box went back to
    the title on A, and in the lobby the guest went back to the title.
  The host keeps its "Partner disconnected" box: it can close it and play on
  alone. Checked in the Coop Lab: a v1.3.2 and a v1.3.3 host with a v1.3.4
  guest, the host turned off in the lobby, in the castle and in Whomp's
  Fortress, in the five languages.
- Lobby, the host gone: for about 4 seconds before the guest's screen came
  up, the lobby's list showed the guest's name twice and the host's player
  was gone (the list is made again from the consoles still linked). The
  guest now shows the error screen as soon as the link to the host is down.

## Lobby

- The co-op lobby says "WAITING FOR FRIENDS..." instead of "WAITING FOR
  OPPONENTS..." (French "ATTENTE D'AMIS...", German "WARTE AUF FREUNDE...",
  Italian "IN ATTESA DI AMICI...", Spanish "ESPERANDO AMIGOS..."), in the
  game's 16x16 letters and the lobby's colours, waving as before. Versus
  mode keeps its text.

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
- A guest on the star select screen when the host leaves stays there (as in
  v1.3.3): the error screen does not cover that moment yet.
