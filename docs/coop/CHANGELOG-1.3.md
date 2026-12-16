# Super Mario 64 DS - Co-op Edition: v1.3

Changes since v1.2 (tag `v1.2`, commit `1571023`). The headline: **faster
games of 3 and 4 players** in the biggest levels.

Measured in the Coop Lab (four melonDS consoles at a DS Lite's own timing,
the same scripted moves on every run), not on a real DS.

## Changed

- **3 and 4 players: objects far away rest and are not drawn.** With three
  or four players, an object farther than about 60 % of the distance the
  base game uses is neither updated nor drawn (players and bosses are not
  touched; nor are the objects the base game always runs). Every console
  decides it the same way, so the consoles still agree. With 2 players
  nothing changes. Whether there are 3 or 4 players is the session's own
  count of members (the host's plan), the same number on every console of it.

  Frame rate with 4 players (mean of the four consoles, the same moves):

  | Level | v1.2 | v1.3 |
  |:--|--:|--:|
  | Jolly Roger Bay | 28.1 | 29.2 |
  | Wet-Dry World | 27.3 | 28.6 |
  | Hazy Maze Cave | 28.4 | 28.4 |

  What it costs: with 3 or 4 players, distant objects appear later
  (pop-in at about 60 % of the usual distance) and stand still until a
  player comes nearer.

## Fixed

## Known issues

See [KNOWN-ISSUES.md](KNOWN-ISSUES.md).
