# Super Mario 64 DS - Co-op Edition: next release (draft)

Changes since v1.3.6. Draft: not released yet. Every console will need the
new version: it does not pair with v1.3.6 or older.

## A lost cap, for each player

Before, when one player lost their cap, every console mixed it up: the
wrong players showed up without a cap, and a guest got the host's cap state.

- Each player now loses their own cap: hit by Klepto in Shifting Sand Land,
  taken by Ukiki on Tall, Tall Mountain, or blown off by the wind. That
  player shows without a cap on every console, in the level, in the castle
  and on the minimap. The other players keep theirs. Yoshi has no cap.
- Without a cap you take more damage, as in the game alone, and only the
  player without a cap does.
- Only the player who lost the cap can get it back: by hitting Klepto, by
  catching Ukiki, or from the Toad who keeps the caps lost when you leave a
  level. Talking to that Toad gives you back your own cap only.
- The lost cap is saved on your own console, host or guest. A guest who
  saves with their cap lost still has it lost the next time, alone or in
  co-op.

![Mario without his cap and Luigi with his, seen on both consoles: v1.3.6](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-mario-v1.3.6.png)

![The same, fixed: only Mario is capless, in 3D and on the minimap](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-mario-fixed.png)

Luigi and Wario without their cap:
[before](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-luigi-v1.3.6.png),
[after](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-luigi-fixed.png);
[before](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-wario-v1.3.6.png),
[after](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-wario-fixed.png).
In 4 players: [mirror-4p-fixed.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/mirror-4p-fixed.png).

## Fixes

- Coming back to a level with a character's cap ([#41](https://github.com/RoxasYTB/sm64ds-coop/issues/41)):
  a Yoshi who took Mario's cap, left the level and came back showed up as
  Mario on the other players' screens and played the cap change animation
  there. Now the others see them come back as Yoshi right away. The cap
  that came back to its place could also be missing on the returning
  player's console while the other player could still take it. It is now
  there for everyone.

  ![Coming back to the level: v1.3.6 (the other player sees Mario)](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/cap41-1-bug-v1.3.6.png)

  ![The cap change seen by the other player in v1.3.6](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/cap41-1b-bug-v1.3.6-change-on-P1.png)

  ![Fixed: Yoshi on both consoles](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/cap41-2-fixed-unstable.png)

- Minimap icons and a lost cap: when one player had lost their cap, the
  other players' minimap heads showed without a cap too, even though
  they had theirs. Each head now shows its own player's cap.

- Star switches ([#39](https://github.com/RoxasYTB/sm64ds-coop/issues/39), [#42](https://github.com/RoxasYTB/sm64ds-coop/issues/42)):
  when one player pressed a star switch and the other took its star,
  mostly in Bowser's courses, the switch could grow into a giant brown
  pillar, and the star stayed on the other console where nobody could take
  it (nor any other star). The two games then went on differently. Now the
  star is gone for everyone, the switch goes back to normal, and the game
  no longer freezes for only one player during the star dance. The player
  who took the star still gets the save prompt.

  ![v1.3.6: a giant pillar on one console, the star still there on the other](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-1-bug-v1.3.6.png)

  ![Fixed: the switch is back to normal and the star is gone on both consoles](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-2-fixed-unstable.png)

  In 4 players: [sw39-3-fixed-4p.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-3-fixed-4p.png).
