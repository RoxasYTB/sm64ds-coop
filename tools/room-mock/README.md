# Room choice mock-up (1.3.8)

The lobby's bottom screen (256×192) when a guest picks a room: the PictoChat
"Choose a Chat Room" idea in SM64DS's look, to polish before it goes to the DS.

    python3 extract_assets.py      # once: writes assets.js (retail graphics, not in git)
    open index.html                # file:// is fine, nothing is fetched

- The layout is PictoChat's "Choose a Chat Room to join." as measured on its screen
  (title band, 4 rows of 32 from y 32, corner brackets, Go back / Join at x 31 and 144),
  rows a little wider (x 8..235) for the life icons.
- A room: a row of the lobby names box's paper, its colour as a strip, its letter
  (A B C D..., the title's font in the strip's colour), the host's DS name in the lobby names' 8×16 font, who
  plays whom (the HUD's life icons; a Yoshi in its player's colour: host green, then red,
  blue, yellow, every one with the story Yoshi's red scales), n/4, the antenna.
- The choice: PictoChat's 4 corner brackets, in gold that pulses. Up / down to move.
- More than 4 rooms (only then): a scroll bar (a dark veined groove, a thin wooden thumb: button-gen
  wood turned upright); the wheel, a drag or a click on it.
- BACK (B) in the retail VS button's wood (#F66220), JOIN (A) green, grey only while no room is found; the first room (A) is chosen before any press:
  button-gen planks with the message font's pad buttons. No wood behind the title or the buttons.
- **DS view**: the lobby's top screen (the room with the figures) above.

Graphics: the ROM (16×16 "3D" font in WAITING FOR FRIENDS...'s blue, 8×16 message
font in the lobby names' brown, the life icons, antenna 0-3 bars) and a lab
capture (the parchment's 32×32 tile, the top screen): see `extract_assets.py`. Wooden
buttons: `../button-gen/js` (its `height`, `side`, `align`, `textY` options).

Hash, for captures: `#cap=1&view=btm|ds&z=4&sel=1&off=0&n=6&ph=0.75`
(`ph` fixes the pulse; `cap=1` shows the canvas alone).

## Top screen: the hovered room

The host starts its game at once (no screen on its side); the guests join it in
the castle grounds. A guest hovering a room sees on the top screen what that
room's beacon tells: who plays whom, in seat order, and their caps. Each line-up
is a real lobby top screen, taken in the Coop Lab on a debug ROM (file A's
character bytes and lost-cap bits set in the save, P1 hosts, the others join one
by one), kept outside git in `~/youtube/drafts/room-mock/lab/` (`M-L-W-Y.png`,
`m-l.png` capless, `Y-Y-Y-Y.png`...) and packed into `assets.js` by
`extract_assets.py`. A line-up with no capture shows the default lobby, dimmed.
The rooms' editor has a "sans casquette" box for Mario, Luigi and Wario.
