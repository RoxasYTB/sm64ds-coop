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

- In the lobby, before the game starts, Mario, Luigi and Wario show up
  without their cap when their player lost it, on every console. Each
  player's own save says it. The "YOU ARE" screen shows your figure the same
  way. The big face under it keeps its cap, as on the star select in the
  game alone.

![v1.3.6: the lobby with 4 players, all with their caps](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lobby-caps-v1.3.6.png)

![Now: the host's Mario and a guest's Wario lost their caps, the same on all four DS](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lobby-caps-fixed.png)

With 2 players, Luigi and Wario without their caps: [lobby-caps-2p-fixed.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lobby-caps-2p-fixed.png).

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

  ![v1.3.6: on the DS of the player who took the star, the switch stretches into a giant pillar](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-1-pillar-v1.3.6.png)

  ![Fixed: the same scene, the switch at its normal size on both DS](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-2-pillar-fixed.png)

  In 4 players: [sw39-3-fixed-4p.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/sw39-3-fixed-4p.png).

- The camera stuck on a star ([#44](https://github.com/RoxasYTB/sm64ds-coop/issues/44)):
  when a star appeared and its camera showed it, and another player took
  the star before the camera was done, your camera stayed stuck on the
  star's spot for the rest of the level. You could still move, but not
  see yourself. Now your camera comes back to your player, as it does when
  you take the star yourself. It happened with any star that appears, as
  in Princess's Secret Slide.

  ![v1.3.6: the star is taken, and the camera stays on its spot while Yoshi walks away](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix44-camera-v1.3.6.png)

  ![Fixed: the camera is back on Yoshi](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix44-camera-fixed.png)

  In 4 players: [fix44-camera-fixed-4p.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix44-camera-fixed-4p.png).

- Silver stars and Klepto in the rec room's secret level ([#40](https://github.com/RoxasYTB/sm64ds-coop/issues/40)):
  a silver star you drop when you get hit could be taken for the star
  Klepto carries, if Klepto flew close by. Once Klepto's star was taken,
  your silver star disappeared, and taking your silver star back made
  Klepto's star disappear. Now the silver stars you drop are only yours:
  they stay until you take them back, and Klepto keeps his star.

  ![Before: hit near Klepto, then Klepto's star is gone once the silver star is taken back](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix40-klepto-bug.png)

  ![Fixed: Klepto still carries his star](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix40-klepto-fixed.png)

- Wrong icons after "practice alone" ([#28](https://github.com/RoxasYTB/sm64ds-coop/issues/28)):
  in a game started alone, the first level kept the co-op icons. The
  minimap showed no head for Mario, and a shrunken cap for Luigi. From the
  next level on, the life icon had Yoshi's green colours. The same
  happened when you went on alone after your partner left. Now the game
  switches back to the normal icons as soon as you play alone.

  ![v1.3.6: Luigi alone, a shrunken cap on the minimap, then Yoshi's green on the life icon](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/i28-1-luigi-v1.3.6.png)

  ![Fixed: Luigi's own head on the minimap and his own life icon](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/i28-2-luigi-fixed.png)

  Mario alone:
  [before](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/i28-3-mario-v1.3.6.png),
  [after](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/i28-4-mario-fixed.png).

- One timer in Princess's Secret Slide ([#43](https://github.com/RoxasYTB/sm64ds-coop/issues/43)):
  a player who came into the slide while another was already sliding
  had no timer, then a timer of their own. Only the first player's
  console could make the star for finishing under 21 seconds appear.
  Now everyone in the slide shares the timer of the player who was there
  first, on every console, even when someone pauses. Whoever reaches the end
  stops it for everyone. If the shared time is under 21 seconds, the star
  appears for everyone. Everyone out and back in starts a new run.

  ![v1.3.6: Mario came in during Yoshi's run and has no timer](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix43-timer-v1.3.6.png)

  ![v1.3.6: Mario reaches the end, the star appears for Yoshi only](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix43-star-v1.3.6.png)

  ![Fixed: Mario has Yoshi's timer](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix43-timer-fixed.png)

  ![Fixed: the star appears for both](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix43-star-fixed.png)

  In 4 players: [fix43-timer-fixed-4p.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/fix43-timer-fixed-4p.png).

- Lives after going on alone: when your partner left and you pressed A
  to go on playing alone, you lost a life and went back to the castle
  door, as if you had fallen. The other player's character stayed in the
  level after they left, and when it fell, the game counted it as your
  fall. Now it no longer counts: you stay in the level and keep the
  lives you had. The same goes with 4 players, when all the guests leave.

  ![v1.3.6: after A, back at the castle door with one life less](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lives-v1.3.6.png)

  ![Fixed: still in the level, with the same lives](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lives-fixed.png)

  In 4 players: [lives-4p-fixed.png](https://github.com/RoxasYTB/sm64ds-coop/releases/download/v1.3.7/lives-4p-fixed.png).
