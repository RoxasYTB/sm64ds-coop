# Super Mario 64 DS - Co-op Edition: v1.4.0

Release of Super Mario 64 DS - Co-op Edition (after v1.3.9). This is the biggest update so far: the multiplayer is now a native part of the game, it stays smooth on a bad connection, and it has far fewer bugs. It also works with the USA game now.

Patch: download the `.xdelta` made for your own dump (both attached below) and apply it, for example with [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/).

| Your game | Its SHA-1 | The patch to take | Result SHA-1 |
|---|---|---|---|
| Europe (En,Fr,De,Es,It) | `1367529f2cb23e76ef295cb1727333ae8f0a6cd7` | `...Europe.En.Fr.De.Es.It.xdelta` | `a4d45988886324c83cbaba8ef6c9005277514a1d` |
| USA (Rev 1) | `7bf8a92b259e303899851034d85c531ccdc532e2` | `...USA.Rev.1.xdelta` | `ab6fa2e1d633411f2e86c4d9b629930261def6d6` |

**USA players: you need the Rev 1 game.** The first USA version (Rev 0) does not work with this patch, and the patcher will show an error. Check your dump's SHA-1 against the table if you are not sure.

Both play together: a player with the Europe patch and a player with the USA patch can join the same game.

Play: every player needs the patched ROM, 2 to 4 consoles. Host: HOST, then a save file, then CONTINUE once everyone is in (or right away to play alone). Guests: JOIN, then a room in the list with A.

First time? [The video tutorial](https://youtu.be/OfGfnxPHi6U) shows the whole setup, step by step.

<a href="https://youtu.be/OfGfnxPHi6U"><img src="https://img.youtube.com/vi/OfGfnxPHi6U/maxresdefault.jpg" width="480" alt="The video tutorial: how to install and play"></a>

v1.4.0 does not pair with v1.3.9 or older. Update every console (a v1.3.9 guest shows VERSION MISMATCH).

## Native multiplayer: smoother, with fewer bugs

This is not a cheat code or a hack that patches a few things on top of the finished game. The game is rebuilt from [its decompiled source code](https://github.com/RoxasYTB/sm64ds-decomp-readable), and for 1.4 its multiplayer was rewritten inside that code. The enemies, the platforms, the bosses, the stars, the doors and the cutscenes know that there are several players, and each one was made to handle it.

- **Performance**: a slow connection no longer slows the game down. With 4 players and 20 % of the packets lost, in the lab: v1.3.9 dropped to 26 images per second and stood still for 7 to 8 seconds of every minute. v1.4.0 stayed at 30, with no freeze at all.
- **Fewer bugs**: many bugs of the older versions had the same cause, a part of the game that still believed it had one player. They are fixed at the source, instead of being hidden one by one.

## No more waiting for each other

Up to v1.3.9, every console waited for the buttons of all the others before each frame. One late packet, or one slow console, and everyone stuttered. It got worse with 3 or 4 players (for [#57](https://github.com/RoxasYTB/sm64ds-coop/issues/57)).

Now each console plays its own player at once and never waits. For everything else in the level (enemies, platforms, bosses), one console decides and tells the others: the player who touches a thing, or the one who has been in the level the longest.

In the lab, with 2, 3 and 4 players and up to 20 % of the packets lost, 1.4 had no freeze and no lost session.

The price: another player, or an enemy next to them, can be a little off on your screen for a moment before it catches up.

![Bob-omb Battlefield, 4 players, 20 % of the packets lost, the same losses for both: v1.3.9 on top keeps stopping, v1.4.0 below does not](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/no-more-waiting.png)

## The level is the same for everyone

The whole game was gone through for this, level by level, and played in the lab with 2 and 4 players:

- What you carry, throw, break or stand on: crates, Bob-ombs, shells, bricks, lifts, carpets, Dorrie, Hoot, the baby penguin.
- Enemies and bosses: same place, same health, and one star or key at the end. When an enemy hits a player, the other screens show it.
- Caps: two players on the same cap, only one gets it, the same one on every screen.
- Switches, water levels, cannons, doors and gates, also for a player who comes in later.
- Races: Koopa the Quick and the penguin start for everyone, with the same clock.
- Stars: a star taken by one player counts on every console within a second.

![Bob-omb Battlefield, 4 players: Yoshi eats a Goomba, lays the egg and throws it, and all four screens show each step](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/same-level-4p.png)

## Cutscenes stay with the player who started them

A star coming out, the Chain Chomp breaking free, a boss's speech: only the player who sets it off gets the camera and stops moving. The others see it happen and keep playing. In v1.3.9 it took everyone's camera.

![Bob-omb Battlefield, 4 players: only Wario, who frees the Chomp, gets the cutscene camera](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/cutscene-one-player.png)

## The last Bowser and the ending, together

- With 80 stars, every character can now climb the endless stairs to Bowser in the Sky, not only Mario. (aldjplay's idea, on the Discord.)
- The ending is now made for everyone who is in the arena when the last star is taken (for [#63](https://github.com/RoxasYTB/sm64ds-coop/issues/63), RedRobocon's idea too). The original scene has four parts, one for each character. Here each part goes to a player, in the order of the lobby, with their own character and colour. Player 1 wakes Peach up. She calls every player by name and kisses each of them, up to THE END. In the credits, everyone sees Mario go through the levels, like in the original game, and each player gets their own character back for the goodbye. It works with 2, 3 or 4 players, also with several Yoshis. If only one player beats Bowser while the others are elsewhere, the scene is theirs alone, with their own character.
- The players who were not in the last fight keep playing. In front of the castle they see the ending of the others, and the others see them walk around. (Fox's idea, on the Discord.)

![The ending with four players, drawn in high resolution: Yoshi, Mario, Luigi and Wario with Peach](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/ending-together.png)

## Hearing each other

You now hear the other players: their voice, their jumps, their punches, their steps, their slides and the wings of their cap, louder when they are close.

## Coming in and leaving at any time

A player can turn their console off or come in at the worst moment, and nothing stays stuck for the others: a boss's speech, a race, a cannon, a ride on Hoot, a star about to come out. A player who comes in finds the level as it is: the coins and stars already out, the switches pressed, the right music.

## Other changes

- Yoshi's eggs now hit the other players and push them back, with no damage. (G_Game's idea, on the Discord.)
- The USA game (Rev 1) has its own patch. It is always in English, with the USA texts and credits.
- A 1-Up Mushroom disappears for everyone, and the life goes to the player who touched it.
- A course's coin record is now the team's total, the same on every console.
- The crash screen shows the version, and it now also comes up when the game runs out of memory. If you see it, a photo helps us a lot.

## Fixes

- **Joining with A stayed on CONNECTING...** ([#59](https://github.com/RoxasYTB/sm64ds-coop/issues/59)): the joining console's radio could get stuck half way, for 20 seconds. Now it starts again after 3 seconds and keeps joining the same room.

  ![Joining with A while the radio hangs: before, CONNECTING... then back to the list; now the guest joins](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix59-before-after.png)

- **The wrong character walking into the lobby** ([#61](https://github.com/RoxasYTB/sm64ds-coop/issues/61)): a guest coming back walked in as a red Yoshi for a third of a second. Now they walk in as their own character.

  ![A guest coming back into the host's lobby: before, a red Yoshi walks in; now Luigi](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix61-before-after.png)

- **The sunken ship in Jolly Roger Bay** ([#62](https://github.com/RoxasYTB/sm64ds-coop/issues/62)): inside the ship, the other players could show up out of the water or in a T-pose. Now they swim on every console.

  ![Inside the ship: v1.3.9, then v1.4.0](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix62-before-after.png)

- **Wiggler in Tiny-Huge Island** ([#60](https://github.com/RoxasYTB/sm64ds-coop/issues/60)): when the players came into his room from different places, he froze on one of the consoles. Now he is the same on every screen.

  ![Wiggler, 2 players: the same place and the same pose on both consoles](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix60-wiggler.png)

- **Crashes and freezes in Tall, Tall Mountain** ([#50](https://github.com/RoxasYTB/sm64ds-coop/issues/50)): the Ukiki that steals caps could crash the game, and the Monty Moles could freeze both consoles. Both are gone.
- **Crashes after a cap changed heads** ([#47](https://github.com/RoxasYTB/sm64ds-coop/issues/47), [#49](https://github.com/RoxasYTB/sm64ds-coop/issues/49)): the bottom-screen map could keep pointing at a cap that no longer existed. Now it lets go of it.
- **Crashes in Lethal Lava Land** ([#33](https://github.com/RoxasYTB/sm64ds-coop/issues/33)): on some flashcards, the game wrote over the loader's memory. It no longer does.
- **The spike bombs on the map in the Bowser arenas** ([#64](https://github.com/RoxasYTB/sm64ds-coop/issues/64)): they showed as castle keys.

  ![The three Bowser arenas, both players' screens: before, castle keys; now, spike bombs](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix64-before-after.png)

- **The credits** ([#63](https://github.com/RoxasYTB/sm64ds-coop/issues/63)): with another character than Mario, the credits could stop half way, with a life lost. Now they play to THE END.

  ![Luigi's credits: before, stopped at the castle door with 3 lives; now, THE END](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix63-before-after.png)

- **A star taken in the air**: the other players only saw it once the dance began. Now it stays above the head of the player who took it, from the jump to the dance.
- **Silver stars**: when two players took one at the same time, a star or its number could be wrong on the other screens. Now each player holds their own, with the right number.
- **No player on screen after a level change**: rarely, a console stopped drawing every player until it was turned off. Fixed.
- **Rabbits and minigame records**: the rabbits you had caught and your records in the Rec Room were gone after you turned the console off. Now they stay, like in the original game.
- **The other players' dust, splashes, bubbles and hit stars** were missing on your screen. Now you see them, where the player is.
- **Tick Tock Clock**: two players who jumped in at different clock speeds each kept their own. Now everyone uses the first player's.
- **Koopa the Quick's race**: a player who came in after the start had their own clock, late, and each clock stopped on its own. Now there is one clock for everyone: a newcomer sees the right time and hears the race music, and the first player at the flag stops it.
- **A beaten boss came back**: a player who came into the level after a boss was beaten found him alive again, on their screen only. Now he stays beaten for everyone.
- **Stuck in a Chuckya's hands** (reported on the Discord): the grab now always ends, on every screen.
- **Wario's throw near a wall** (reported on the Discord): the other player could end up in the void. Now they land by the wall.
- **Hoot in Tall, Tall Mountain**: the other console saw his passenger fly alone. Now it sees Hoot too.
- **The pink Bob-omb at the entrance of Jolly Roger Bay**: some consoles did not show it.
- **Water jets in Jolly Roger Bay and Dire, Dire Docks**: they only pushed the closest player. Now they push everyone.
- **Joining while someone is paused**: their character was only a shadow. Now you see them.
- **The other players' heads on the map**: they no longer flicker between cap and no cap.
- **The Italian title screen**: OSPITA was written twice and UNISCITI was cut. (Sonic-kaa's photo, on the Discord.)

  ![The title screen in Italian, before and now](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.4.0/fix-italian-title.png)

## Tested

- While 1.4 was being built, the lab's bot took one star in each of the 30 levels with 2 players, and in each of the 15 main courses with 4 players. Each of these stars counted on every console. The other stars were not all played, so please tell us if one does not work.
- Each issue above, on its own case, with 2 and 4 players.
- The memory with 4 players, in the levels that need the most.
- VERSION MISMATCH between v1.3.9 and v1.4.0, both ways.

## Known issues

- We test on emulated consoles. If something feels off on your 3DS or DS, please tell us, with a photo of the crash screen if there is one.
- A white top screen at the start on a 3DS with TWiLight Menu++: update TWiLight Menu++ (it comes with nds-bootstrap).
- Another player, or an enemy next to them, can be a little off for a moment before it catches up.
- Koopa the Quick's race: the final time can differ by one frame (0.03 s) from one screen to another.
- In the ending, right after three camera cuts, a player or a cap can be missing for a single frame.
- A small puff of dust or a splash can sometimes show on one screen only, for less than a second.
- A player who is in another level, or inside the castle, does not see the ending of the others.
- On consoles with a loader in the ARM7's memory (#51 in v1.3.9), the other players' voices can be silent in some levels.
- melonDS with its JIT recompiler on (off by default) keeps running after a bad memory access, so the crash screen may not come up there.

