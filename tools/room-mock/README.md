# Room choice mock-up (1.3.8)

The lobby's bottom screen (256×192) when a guest picks a room: the PictoChat
"Choose a Chat Room" idea in SM64DS's look, to polish before it goes to the DS.

    python3 extract_assets.py      # once: writes assets.js (retail graphics, not in git)
    open index.html                # file:// is fine, nothing is fetched

- **A, list**: 4 rooms of 228×32, scrolled (the bottom screen's ↕ arrow and the position),
  each with the host's DS name carved in, the VS minimap's caps of who is in, n/4 and
  the lobby's antenna.
- **B, grid**: 2×2 cards of 122×62, the 24 px heads, pages of 4.
- The choice: a light ring that pulses (white ↔ gold) and a dark one around it, following the
  button's cut corners. JOIN turns grey on a full room.
- BACK (B) / JOIN (A): button-gen buttons with the message font's pad buttons where
  HOST/JOIN have the DS icon.
- **DS view**: the lobby's top screen (the room with the figures) above.

Graphics: the ROM (16×16 "3D" font in WAITING FOR FRIENDS...'s blue, 8×16 message
font in the lobby names' brown, heads, minimap caps, antenna 0-3 bars, arrows) and a lab
capture (the parchment's 32×32 tile, the top screen): see `extract_assets.py`. Wooden
buttons: `../button-gen/js` (its `height`, `side`, `align`, `textY` options).

Hash, for captures: `#cap=1&v=a|b&view=btm|ds&z=4&sel=1&n=6&ph=0.75`
(`ph` fixes the pulse; `cap=1` shows the canvas alone).
