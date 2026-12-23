# Wooden button generator

A standalone page (open `index.html`, or put this folder as is on a website:
no server, no build, no ROM) that draws buttons in the style of the title menu
of Super Mario 64 DS and of the co-op mod's HOST and JOIN buttons. Exports a
PNG at DS size (1x, RGB555 colours) or 4x (nearest-neighbour). The state lives
in the URL hash, so a button can be shared as a link.

## How a button is drawn (`js/button.js`)
Measured on HOST (orange) and JOIN (green) from `menu_edit/coop_atlas.png`, and on
the retail ADVENTURE button (texBank_E, `title_menu_E`):
- 40 px high, corners cut in 3 steps, a dark 1 px outline;
- bevel: light on top (4 rows) and left (4 columns), dark under (3 rows) and right (4 columns);
- wood: the growth rings are contour lines of a smooth height field (the rows, a
  slow bend, 2-4 big elliptical hills and pits), so they curve into arches and close
  into ellipses as on the retail buttons; each ring is a 1-2 px dark line (its width
  measured in pixels, so it never breaks where it turns), a light band right after
  it that darkens slowly to the next ring, plus a broad tone;
- the wood's lightness is set by rank: the field only gives the order, the values
  are the retail percentiles (OKLab offsets from the chosen colour, which is the
  median; lights turn towards yellow, darks of yellowish woods towards orange),
  then a light blur; all the numbers are in `SPEC.md`;
  "grain contrast" scales them (1 = retail);
- the seed is the text: one text always gives the same wood, whatever the colour;
  the "variant" number gives it another grain;
- the letters are cut, in flat colours (crisp at 1x): the same browns on every
  colour, 2 dark rows under the top wall, a lighter lip at the bottom; the wood is
  dark over the cut and on its left, lit under it and on its right; anti-aliasing on
  the cut's steps only (inner corners, diagonals), the straight edges stay sharp;
- each shade is a HOST colour moved to the chosen one in OKLCH (lightness offset,
  chroma ratio, hue towards yellow in the lights; the shadows' lean to red only
  on warm woods).
- text longer than the ADVENTURE button (120 px): 1 px gaps, then columns dropped
  one at a time where they change the glyph least (strokes keep 3 px, holes stay
  open); past that the button grows instead of crushing the letters.

## Font (`js/font.js`)
The game has no font for these letters: each button's text is painted into the
texture. The glyphs are 1-bit masks: H O S T J I N from the mod's HOST/JOIN, A D E
R U V traced from the retail ADVENTURE button (masks only, no colour), F P L built
from E and R, the rest drawn in the same style. Nothing is read from a ROM.

## Fonts of the page
- `fonts/LilitaOne-Regular.ttf`: SIL Open Font License 1.1 (`fonts/LilitaOne-OFL.txt`).
- `fonts/Super-Mario-64-DS.ttf`: "Super Mario 64 DS" by David Fens (FontStruct),
  FontStruct Non-Commercial License (CC BY-NC-SA 3.0): fine for a free site.
Both come from the Coop Lab (`lab/web/fonts/LICENSES.md`); the page's CSS is the lab's.
