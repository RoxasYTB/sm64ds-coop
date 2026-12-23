# Room choice mock-up (1.3.8)

The lobby's bottom screen (256×192) when a guest picks a room: the PictoChat
"Choose a Chat Room" idea in SM64DS's look, to polish before it goes to the DS.

    python3 extract_assets.py      # once: writes assets.js (retail graphics, not in git)
    open index.html                # file:// is fine, nothing is fetched

- The layout is PictoChat's "Choose a Chat Room to join." as measured on its screen:
  header 0..23, rooms x 31..222 in 4 rows of 32 from y 32, footer 169..191,
  Go back / Join at x 31 and 144. In each room: the host's head where PictoChat has the
  room's letter, the DS name in the lobby names' 8×16 font, a box with the
  minimap caps of who is in and n/4, the antenna. More than 4 rooms: the ↕ arrow and the position.
- The choice: PictoChat's 4 corner brackets, in gold that pulses. JOIN turns grey on a full room.
- **A, wood**: each room is a button-gen plank in its colour, the name engraved.
- **B, paper**: rows in the lobby names box's paper, a strip of the room's colour.
- Header, footer, BACK (B) / JOIN (A): button-gen planks, with the message font's pad buttons.
- **DS view**: the lobby's top screen (the room with the figures) above.

Graphics: the ROM (16×16 "3D" font in WAITING FOR FRIENDS...'s blue, 8×16 message
font in the lobby names' brown, heads, minimap caps, antenna 0-3 bars, arrows) and a lab
capture (the parchment's 32×32 tile, the top screen): see `extract_assets.py`. Wooden
buttons: `../button-gen/js` (its `height`, `side`, `align`, `textY` options).

Hash, for captures: `#cap=1&v=a|b&view=btm|ds&z=4&sel=1&n=6&ph=0.75`
(`ph` fixes the pulse; `cap=1` shows the canvas alone).
