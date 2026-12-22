# Known issues after v1.2, and the plan for 1.3 and 1.4

Everything the test runs of v1.2 (tag `v1.2`, commit `1571023`) found
and did not fix, with what we know of each, and the 4-player performance
work for the next release. All numbers come from the Coop Lab (`lab/`):
four melonDS consoles at a DS Lite's own timing ("DS time": the ARM9's
cycles at 67 MHz with its caches, the radio in emulated time), not from a
real DS.

Level numbers are the game's stage numbers, as the lab and
`tools/warp2.sh` use them (L8 Jolly Roger Bay, L13 Hazy Maze Cave, L21
Wet-Dry World, L27 Tick Tock Clock, ...).

## Bugs

### Real hardware: 4 consoles together less tested

The co-op has now been played on real consoles, also between
different models: a game of 3 on a New 2DS XL, an original DS and a DS Lite
(Madelaine, on the Discord), and the reports with photos in issues
[#8](https://github.com/RoxasYTB/sm64ds-coop/issues/8) to
[#10](https://github.com/RoxasYTB/sm64ds-coop/issues/10) (CodeThokk). A game
of 4 real consoles is less tested. The numbers below still come from the
lab: its timing model (cycles, caches, radio) is the reference for each of
them.

### Rare disagreements between consoles (4 players only)

The consoles compare a fingerprint of the level every 30 frames (log 20:
part 1 = the random state, 2 = level objects, 4 = objects made during play).
On a mismatch they bring the level back in line (the repair transfer), so
play goes on; the object that differed can jump once.

Seen in the last full runs of v62h, v62i and v62j (4 players, every level,
several runs each). None with 2 players.

| Level | What | How often | Phase | Known so far |
|:--|:--|:--|:--|:--|
| L25 Tiny-Huge Island (tiny) | a Koopa (NOKONOKO_S 0xcc, death id 6) on one console | 2 runs of 3 | moving, F 570, long after the joins | the console that has it is a member (role 4), not the newcomer |
| L27 Tick Tock Clock | a Goomba made during play (KURIBO 0xc8, no death id): missing on one console, elsewhere on another | 1 run of 4 | while 3 players died and left | |
| L3 Castle, 1st floor | the Boos (TERESA state) | about 1 run in 3 | standing, right after the join | old (v9l28 already), intermittent |
| L34 Wing Mario over the Rainbow | one object | 2 runs of 4 | moving | not looked at yet |
| L7 Whomp's Fortress | one object | 1 run of 4 | moving | not looked at yet |
| L14 Lethal Lava Land | one object | 1 run of 4 | moving | not looked at yet |
| L40 Bowser in the Sky, battle | one object | 1 run of 3 (v62j) | arrival (the join) | not looked at yet |

How to look at one: `bwloop.sh` (scratch tooling) runs a level until it
diverges, with the lab's act-watch (`POST /api/watch?act=ID`) writing every
live object of that kind on every console each frame; `wfirst.py` names
the first frame and the words that differ. That is how the rolling rocks
(v62h) and Bowser's speech (v62i) were found.

### After a repair with 4 players, the next check can wait about 20 seconds

After a repair, the fingerprint stream of the console brought back in line
can stall at `txAck 4` for about 600 frames (log 95 "842 4"). No effect on
play: the level is already in line; the next disagreement would only be
seen later.

### Short pauses when the game of 3 or 4 changes

- A player arriving in a level the others play: about 0.1 s for everyone
  (the meeting).
- A guest switching off: about 0.43 s on each remaining console
  (`COOP_GONE_TX`, 20 sends without a packet before the guest is dropped).
  A shorter wait could drop a console that is only loading.

### Rabbits: a character change during a shared load (v1.3.6, lab only)

In the lab, P1 Yoshi and P2 Mario in the castle grounds, then P2's save
character set to Yoshi and every console warped at once: for that load P1
still has Mario's rabbit (0M) and P2 does not; the next load gives both the
same set. P1 reads P2's character from P2's state, still the old one while
both load. Seen only with the save poke; a cap worn in the room changes no
set before the next load (as designed). Not tried: a real character change
in game (character door) while the other console loads.

### Lost cap (next release)

- Klepto and Ukiki pick, as they load, whether they hold a cap from the
  console's own player (Klepto) or the closest one (Ukiki). A player who
  leaves a level after a theft and comes back while others are in it can
  see the thief with or without the cap on one console only, until the cap
  is taken back. Not seen in the lab, found by reading the code.
- A player's character change in a session (character door) moves the cap
  state to the new character a few frames later, through the records.
- One Toad for every lost cap: he shows one cap while at least one player
  has theirs there.

### From 1.1, still true

- "Saved" shows before the save is on the cartridge: wait about 2 s before
  switching off (the previous save stays valid).
- A talk with an NPC that another player meets more than 8 frames after it
  began stays on the talker's console only (`COOP_TK_FRESH`).

### Not a bug, a limit

- The host switching off ends the game for everyone: a DS game cannot pass
  the host role to another console.

## 4-player performance

The goal for 1.3: about 30 fps on every level with 4 players, for every
player, even if that means leaving things out in 4-player games. The
players come first.

### Where it stands (v62i/v62j, players standing at the level's start)

Every level runs at 29.7 fps or more with 2 players. With 4 players:

| Level | 4P fps | CPU (% of the frame) |
|:--|--:|--:|
| L13 Hazy Maze Cave | 26.1 | 104 % |
| L21 Wet-Dry World | 27.1 | 106 % |
| L8 Jolly Roger Bay | 27.5 | 97 % |
| L27 Tick Tock Clock | 27.8 to 29.3 | 95 % |
| L7 Whomp's Fortress | 29.3 | 92 % |
| L40 Bowser in the Sky, battle | 28.2 to 29.9 | 61 to 89 % |
| L6 Bob-omb Battlefield | 29.5 | 92 % |

Over 100 % means some frames take longer than a 30 fps frame.

Moving (players running about) is lower again on some levels: 20 to 24 fps
in the lab's moving phase, but that phase also holds deaths and level exits
(a death's reload is one long frame), so it is not a play number.

### Why 4 players cost so much

In this co-op every console runs every player and every object near any
player: the logic view is the union of the four players' cameras, so the
consoles stay identical (lockstep). Four players spread over a level wake
four times the objects, and every console pays for all of them.

From the earlier per-actor profile of L8 4P (v9l48 build, December 11):

| Bucket | % of DS time |
|:--|--:|
| Objects off our camera (awake for another player) | 28.7 % |
| Drawing (everything but the objects' own draw) | 19.9 % |
| The three other players | 16.6 % |
| Frame work outside the objects (phase 0) | 11.1 % |
| Our player | 6.4 % |
| Co-op code (part of the above): view culling 4.7, view radius 2.0, closest player 1.65 | 19.2 % |

Already ruled out (no gain or within noise): map culling (map drawing is
about 0.3 %), the levers 1 to 3 of December 12 (the cost is the cache miss
on the first touch of each object).

### Current profiles (v62j, December 12)

Lab `detrep.sh PROF=1`, 4 players, the same scripted moves on every run,
console 0's view. "DS time" = the ARM9's time at 67 MHz.

| Bucket | L13 Hazy Maze Cave | L21 Wet-Dry World | L8 |
|:--|--:|--:|--:|
| Objects awake off our camera (for another player) | 27.1 % | 25.2 % | 28.8 % |
| Draw pass (everything drawn, plus the collision gather) | 21.3 % | 19.7 % | 20.4 % |
| The three other players | 17.2 % | 17.3 % | 16.7 % |
| Frame work outside objects (net code, sync) | 10.1 % | 10.5 % | 11.2 % |
| Our player | 4.0 % | 6.5 % | 5.9 % |
| Objects on our camera | 4.6 % | 7.7 % | 3.3 % |

Inside them, nothing stands out: the heaviest single function is under
4 % (`coop_sync_cull` 3.8 %, `MTX_Concat43` 3.1 %, `fBase_c::Process` 2.6 %,
then collision, matrices, model rendering, each 1 to 2 %). The draw pass
is spread over model rendering (about 4.4 %), the actor loop (2.7 %) and
the co-op's render flags and collision gather (3.5 %). The other players
are their physics (map collision about 2 %, Behavior, mesh collision) and
their animation (about 1.5 %). The two "heavy objects" the actor buckets
showed (SECRET_COIN 4.6 % in L21, BLK_GNSHELL_TAG 4 % in L8) are our camera
and the map, booked under a wrong id.

Why the frame rate drops more than the CPU says: a 4-player lockstep game
runs at the pace of its slowest console. A frame over budget costs one
vblank on that console, and the others then wait for its input: in L13 600
frames took 1270 vblanks instead of 1200 (35 lost to the CPU, 35 to
waiting), with 372 frames over budget out of 2400 (four consoles).

### What was tried (v62k/v62d/v62c, December 12)

Mean fps of the four consoles, 600 frames, the same moves (the same build
twice gives the same numbers to 0.1 fps; another build moves the scenario
a little):

| Build | L8 | L13 | L21 |
|:--|--:|--:|--:|
| v62j (v1.2) | 28.06 | 28.44 | 27.25 |
| logic reach 12/16 | 28.48 | 27.38 | 27.84 |
| logic reach 10/16 | 29.07 | 28.03 | 28.47 |
| draw reach 12/16 | | 27.67 | 27.99 |
| draw reach 8/16 | 28.89 | 28.08 | 27.80 |
| logic and draw 8/16 | 29.45 | (lab failed) | 28.32 |

v1.3 takes logic and draw reach 10/16 in games of 3 or 4 (`COOP_LTH4`,
`COOP_DTH4` in `coop_native.cpp`). Hazy Maze Cave does not move: its cost
is around the players, not far away.

### Measured: other players as puppets (December 12)

Experiment ROM `pf_pup` (lab only, never shipped): the three other players
always take the held path of `coop_puppet_behavior` (no logic of their own,
the owner's sent position, angle, animation and frame; head, skeleton and
collider still updated). It desyncs on purpose (the truths arrive at
different frames on each console), so its repairs cost a little. Same
`detrep` script, LAB_CACHE=1, 600 frames, mean of the four consoles, in
Mcycles per frame (budget at 30 fps: 2.234):

| Level | other players | busy | fps v62m | fps puppets |
|:--|--:|--:|--:|--:|
| L8 Jolly Roger Bay | 0.413 → 0.155 | 2.124 → 1.937 | 28.9-29.0 | 29.7 |
| L21 Wet-Dry World | 0.442 → 0.151 | 2.057 → 1.832 | 28.9-29.1 | 29.6 |
| L13 Hazy Maze Cave | 0.393 → 0.161 | 2.176 → 2.066 | 28.4-28.5 | 29.1 |

Heavy frames drop from 45-130 to 7-52 per console, network holds from 5-29
to 0-15. Without the repairs (+0.03 to +0.06) and with a puppet's
skeleton made only when it is seen or carries something, about 0.1 more
would go: standing 4-player levels near 30. Players moving in the big
levels would still be below 30.

### The plan: puppets with a delayed world

The previous idea (each object owned by one console, authority model) is
not needed. Instead:

- Every console runs only its own player live, from its pad, with no
  input delay (today 3 frames with 4 players, 2 with 2).
- It sends its player's state every frame (position, angle, animation and
  frame, state, the flags enemies read: airborne, vertical speed, vanish,
  metal, invincibility, held object...; about 24 bytes, in place of the
  inputs and the truth, 3 frames of redundancy: about 72 of today's 76
  bytes).
- The world (every object, in lockstep as today) sees each player through
  a puppet showing that player's state of frame F - k, k the current input
  delay, on every console the same. Nothing the world reads differs
  between consoles, so no object can diverge because of it.
- What the world does to a player (Hurt, Bounce, grabs, Chuckya and King
  Bob-omb throws, Bubba, whirlpools, cannons, doors, talks, stars, caps,
  power-ups) happens to the puppet on every console; only the owner's
  console passes it on to its live player.
- What a player does to the world goes through its puppet: the collision
  pass already lets each target decide from the attacker's collider and
  state, so a stomp, punch or grab is seen by the world k frames after
  the owner did it. The owner can predict the bounce locally.
- Direct calls from the player's own code into objects (BgChEvt: ground
  pound, hit from below, wall push; `coop_object_event` exists), the Yoshi tongue
  and eggs, held objects, riding a shell, and player against player need
  their own events.

Inventory (December 12, read-only survey of the decomp and mods/): about
ten families; the hardest are enemy stomp/hurt outcomes, grab/carry/throw
(the held object rides the player's bone 14), objects that drive the
player, the Yoshi mouth and eggs, BgChEvt hits, moving platforms (a puppet
fires no `stoodOnCallback`), talks/doors/stars, coins and caps, and
player against player. Several weeks of work; not started.
