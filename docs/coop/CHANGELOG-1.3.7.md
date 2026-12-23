# Super Mario 64 DS - Co-op Edition: next release (draft)

Changes since v1.3.6 (tag `v1.3.6`). Draft: not released yet. The lost cap
adds a bit to each player's input record, so every console needs the new
version (`COOP_PROTO` to raise at release).

## A lost cap, for each player

- Each player loses their own cap: hit by Klepto in Shifting Sand Land,
  taken by Ukiki on Tall, Tall Mountain, or blown off by the wind. The
  player is capless on every console (in the level and in the castle,
  on the minimap too), and only that player is: the others keep theirs.
  Yoshi never wears a cap.
- The cap's logic runs for the right player, the same way on every console:
  damage x1.5 without a cap, Klepto and Ukiki stealing from the player who
  wears one, the Toad who holds a lost cap.
- Only the player who lost it can get it back: by hitting Klepto, by
  catching Ukiki, or from the Toad who keeps caps lost on leaving a level.
  The Toad holds a cap while at least one player has theirs there; talking
  to him gives back only the talker's.
- The lost cap is saved on the player's own console: on the host's file for
  the host, and on the guest's own file for a guest (a guest plays the
  host's file and never wrote their own). A guest who saves with their cap
  lost keeps it lost the next time, alone or in co-op.
- How it is shared: each player's console puts its "cap lost" bit, and on
  the next frame the Toad's bit, into its input record; every console reads
  them from the records, so a cap lost or found reaches the others with the
  inputs, in the same frame on all. The Toad's held cap stays out of the
  level's fingerprint (its place depends on the camera).

## Fixes

- Issue #41: a player who left a level wearing a character's cap (Yoshi
  with Mario's cap, say) and came back no longer shows the cap change on
  the others' screens, in the old form, as they arrive: their copy takes
  the form they come back in at once. The cap that came back to its place
  when they took it is now carried to the player who joins: it was on the
  console that stayed only, on its minimap, and the player who stayed could
  take it there.
- The lost cap's minimap and icons: a player who has their cap showed
  capless on the minimap (theirs and the others') as soon as another player
  had lost theirs. The player's own cap functions (has_no_cap,
  is_collecting_cap, take_damage) go in again each stage frame: their
  overlay was loaded again over them.
