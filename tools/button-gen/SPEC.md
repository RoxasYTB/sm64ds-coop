# Retail measurements for a faithful render

Sources: retail `title_menu_E` (texBank_E.bmd, EUR) for ADVENTURE (4,40,124,80),
VS (0,0,64,40), REC ROOM (0,80,64,120); the mod's atlas for HOST (0,40,96,80) and
JOIN (0,0,96,40). All values are OKLab lightness offsets from the wood's median
(ΔL), on the RGB555 grid (`q5`, readback `floor(k*255/31)`).

## Wood

Median wood colour: ADVENTURE `#F6A439`, HOST `#FF7320`, JOIN `#A4D539`.

| button | p2 | p10 | p25 | p50 | p75 | p90 | p98 | share ΔL<−.05 |
|---|---|---|---|---|---|---|---|---|
| ADVENTURE | −.050 | −.039 | −.006 | 0 | +.016 | +.050 | +.066 | 1.8 % |
| REC ROOM | −.063 | −.044 | −.019 | 0 | +.027 | +.046 | +.065 | 9.9 % |
| VS | −.033 | −.024 | −.024 | 0 | +.010 | +.010 | +.023 | 0 % |
| HOST | −.056 | −.034 | −.020 | 0 | +.012 | +.024 | +.024 | 3.7 % |
| JOIN | −.096 | −.044 | −.025 | 0 | +.024 | +.030 | +.050 | 9.2 % |

ADVENTURE, every 5th percentile: −.111 −.045 −.039 −.024 −.020 −.006 −.006 −.006 0 0
0 .001 .001 .001 .015 .016 .016 .041 .050 .058 .091 (the plateaus are RGB555 steps).

`TQ` in `button.js` is the smoothed version of this curve (min −.115, max +.095). The
generator ranks its field and maps rank to `TQ`, so the darkest 2 % are the veins,
whatever the field.

Hue and chroma:
- ADVENTURE: darks h 68°, median 74°, lights 85.6° (a vein = −0.08 L but −20°, `#EE8318`).
- HOST: 40° / 42° / 48.7°.
- JOIN: about constant.
- Chroma is nearly constant. Lights lose at most 20 %; darks of yellowish woods gain 25 %.

Rule in `makeWood`:
- lights: hue + min(12°, 200·ΔL) towards yellow;
- darks: on warm woods (h < 80°), −min(8°, 110·|ΔL|) away from yellow; on yellowish
  woods (48–100°), towards 45°.

Shapes:
- veins are 1.3–1.8 px thick, with horizontal runs of 2–3 px;
- they follow arches and closed ellipses (knots) rather than straight rows;
- a cream band lies on one side of each vein;
- broad light and dark patches, about 30 px.
- Model: contour lines of a height field (rows + 3 bend noises + 2–4 flat-topped
  elliptical hills); the vein is exp(−(d/1.35)²) with d measured in pixels
  (|∇h|-normalised); the ramp after a ring is min(1, 3f)·(1 − .55f); tone .4; blur
  centre .76, 4-neighbours .06.

## Letter cut, edge profiles (ADVENTURE; + = outside the letter, 0 = edge pixel)

| side | +3 | +2 | +1 | 0 | −1 | −2 |
|---|---|---|---|---|---|---|
| top (wood above the letter) | eaa645 | eaa341 | c3682b | 783123 | 713024 | 964c3a |
| bottom | — | ebba5a | e0b05e | a45a40 | — | — |
| left | — | d79949 | d28d43 | 994e38 | — | — |
| right | — | — | d99444 | 964d37 | — | — |

HOST / JOIN:
- top +1 `ba5a2a` / `899c3d`;
- top 0 `693025` / `5f3225`;
- bottom +1 `f29043` / `b0c355`.

Inside colours (the same on every colour):
- 2 dark rows under the top wall: `6c3124`, `6e3229`;
- lit lip at the bottom: `a0563c`;
- left wall: `8a4434`;
- fill: `8e4636`.

Outside, in wood ΔL (d0 = the local wood):
- above the letter: d0 − .13;
- under it: d0 + .045, mixed 12 % with `a0563c`, then d0 + .05;
- left: d0 − .05;
- diagonal: d0 − .07;
- right: d0 − .03.

Anti-aliasing:
- only on the cut's steps: outside pixels on a step get 35 % of the edge colour (2+
  edge neighbours), 20 % (1 + diagonals) or 15 % (diagonal only);
- straight edges stay flat, which is why retail is crisp at 1x;
- about 75 colours per button.
