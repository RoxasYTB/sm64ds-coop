# Super Mario 64 DS - Co-op Edition: v1.3.9

Changes since v1.3.8 (tag `v1.3.8`). The co-op version is now v1.3.9
(COOP_PROTO 0x0139): v1.3.9 does not pair with v1.3.8 or older, every console
needs it (a v1.3.8 guest shows VERSION MISMATCH).

## The rooms screen with no room

With no room nearby, JOIN now shows its title, LOOKING FOR A GROUP..., over
the empty list, with BACK and a grey JOIN under it, and nothing else: no more
WAITING FOR A HOST.... The rows come in with the rooms, and JOIN turns green
with the first one. The title stays, whatever the list holds. JOINING...
after JOIN is as before. (RedRobocon's idea, on the Discord.)

![The bottom screen on JOIN: v1.3.8 with no room (WAITING FOR A HOST...), now with no room (the title alone), and now with one room](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/rooms-empty.png)

## Fixes

- A white screen entering Hazy Maze Cave or Rainbow Ride ([#51](https://github.com/RoxasYTB/sm64ds-coop/issues/51)):
  a loader that keeps code in the ARM7's memory (nds-bootstrap's B4DS mode,
  some flashcards, as in #32) leaves the game less memory, and these levels
  stopped at their load on a white screen, out of memory. Now, in a level,
  the game also uses the free part of the sound memory, and gives it back
  before the next level. On such consoles, the other players' voices can be
  silent in some levels (Tall, Tall Mountain, Hazy Maze Cave). Tall, Tall
  Mountain, where these consoles froze in v1.3.8
  ([#50](https://github.com/RoxasYTB/sm64ds-coop/issues/50)), now has about
  twice as much memory to spare there. Consoles with no such loader use
  their memory as before.

  ![Hazy Maze Cave, 2 players, the lab's loader memory: v1.3.8 stops on a white screen, now both players play](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix51-before-after.png)

- Red coins after a fall ([#52](https://github.com/RoxasYTB/sm64ds-coop/issues/52)):
  a player who goes to another part of the same course (a fall in Luigi's
  course back to its start, a boss's arena back to the map, a pipe) keeps
  its coins, red coins and stars, but the other players also added them to
  their own: once together again, they counted twice, and once more at each
  move (2 players: 9 red coins for 6, 4 players: up to 30 for 12). Taking a
  red coin past 8 then froze the consoles. Now each player's coins are
  counted in one place only.

  ![Luigi's course, 2 players, after a fall: v1.3.8 has 9 red coins and 30 coins for 6 and 20, now 6 and 20](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix52-before-after.png)

- The water in Wet-Dry World ([#53](https://github.com/RoxasYTB/sm64ds-coop/issues/53)):
  in co-op the downtown room's water ran all the time, even with nobody in
  it, and wrote its height over the main pool's. The rafts and the Skeeters
  sank to the floor, and a player swimming up met a surface that was not
  there. Now each room keeps its own water height.

  ![Wet-Dry World, 2 players: in v1.3.8 the raft and the players sink to the bottom; now the raft floats and the players stay at the surface](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix53-before-after.png)

- Two Marios through a double door ([#54](https://github.com/RoxasYTB/sm64ds-coop/issues/54)):
  a character door changes its player only once it has shut behind them.
  A second player pushing the other half of the double door meanwhile came
  out as the same character. Now the character is taken as soon as the
  first player goes in: for the others, the other half is a white door
  ("Mamma mia") until then, on every console.

  ![Mario's double door, 2 players, one after the other: v1.3.8 gives two Marios, now the second one stays a Yoshi](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix54-before-after.png)

- Two Marios after a Save & Quit ([#55](https://github.com/RoxasYTB/sm64ds-coop/issues/55)):
  the host's file kept each guest's character by its place in the game,
  and whoever came back in that place got it, even if the host had taken
  it meanwhile. Now the host's file remembers which console plays Mario,
  Luigi and Wario. A console that comes back gets its character back if
  nobody plays it now; if someone does, it comes in as its Yoshi until it
  takes a door. A v1.3.8 file does not have this yet: its guests come in as
  their Yoshi once, then they are remembered. A file copied or erased in
  the file menu forgets it.

  ![2 players, the guest took Mario, Save & Quit, then the host took Mario, Save & Quit, and the guest joined again: v1.3.8 has two Marios, now Mario and the guest's red Yoshi](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix55-before-after.png)

- Yoshis in the host's lobby after a Save & Quit ([#56](https://github.com/RoxasYTB/sm64ds-coop/issues/56)):
  after a Save & Quit to the title, HOST or JOIN again (the console still
  on) put the last lobby's looks on new figures. The host saw Yoshis in
  place of its players, and a guest saw a Yoshi above a room whose row
  showed Mario. Now each lobby dresses every figure as its player's own
  character, in 2 and 4 players. A guest coming back into the host's
  running game after a Save & Quit also waits for the host's save again,
  as the first time.

  ![2 players, host Mario and guest Luigi, both back from a Save & Quit: in v1.3.8 the guest's rooms screen shows a Yoshi above Mario's room and the host's lobby two Yoshis; now Mario, then Mario and Luigi on both consoles](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix56-before-after.png)

- A crash, or a fall out of the level, when the connection drops while a Yoshi holds another player ([#58](https://github.com/RoxasYTB/sm64ds-coop/issues/58)):
  if the wireless link dropped while a Yoshi held another player in its
  mouth, or just after it spat them out, the swallowed player could be
  hidden again with no Yoshi to follow, and its console crashed (THE GAME
  CRASHED, as on the player's photo). It could also be spat from a place
  under the level and lose a life, or stay stuck in the mouth of a Yoshi
  whose console left. Now that player jumps out of the mouth where it is,
  the same on every console, and the Yoshi's mouth is empty.

  ![The castle's hall, the radio cut just after a Yoshi spits the other player: v1.3.8's guest on THE GAME CRASHED, now the red Yoshi plays on](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix58-before-after.png)


## Tested

- In the Coop Lab, each fix on the case of its issue, in 2 and 4 players,
  v1.3.8 then v1.3.9 (players moved by the lab's bot, no teleport), then
  again on the final build:
  - #51, with the memory a loader in the ARM7's memory leaves: Hazy Maze
    Cave, Tall, Tall Mountain and Rainbow Ride, two stars each, everyone at
    once and one after the other: no white screen.
  - #52: after trips to another part of the course and back, one player or
    several at once, each console counts every red coin and coin once
    (2 players: 6 red coins and 20 coins, 4 players: 8 and 40).
  - #53: the pool at both of the painting's heights: every console has the
    pool's height, and the swimmers stay under its surface. The crystals
    raise and lower the water on every console within a frame of each
    other. Rising slowly to the surface, strokes at the surface and dives,
    at both heights: no block, and every console sees the swimmer at the
    same place.
  - #54: 8 tries each in 2 and 4 players, the second player a little later
    each time: never the same character twice.
  - #55: in 2 players, the guest's Mario after a Save & Quit while the host
    took Mario, coming back through the host's lobby and into its started
    game; in 4 players, two guests taking Mario in turn, then everyone back
    through the host's lobby after the host took Mario: each console gets
    its own character back, and every console agrees.
  - #56: host Mario and guest Luigi, the first lobby after the boot, then
    both Save & Quit (the host's room first, or the guest listening first),
    the host alone, and the guest alone joining the running game: Mario and
    Luigi in every lobby on both consoles, and Mario above the host's row on
    the guest's rooms screen; the guest joining the running game waits for
    the host's save. In 4 players, Mario, Luigi, Wario and a Yoshi
    on every console. A new file (everyone a Yoshi) as before.
  - #58: the radio cut for 1.6 s in the castle's hall while a Yoshi holds
    another player, or right after the spit. In v1.3.8, the held player died
    under the level 51 times in 64 in 2 players, and its console crashed 4
    times in 7 in 4 players. Now 24 out of 24 in 2 players and 12 out of 12
    in 4 players: the player jumps out where it is, and the consoles still
    together agree on every player.
- On the final test build (the lab's controls on, its logs off): the level
  sweeps in 2 and 4 players, levels 1 to 40: 40 out of 40 in both, at
  30 fps, with no error, crash or freeze screen, and no difference between
  the consoles (in 4 players, Bowser in the Fire Sea and its fight after a
  second run: in the first, one console slowed down there and the players
  split up).
- Memory: Rainbow Ride in French with 4 players, the level and language
  with the least to spare: it loads and plays, with 27 KB left.
- Speed, with the DS's caches emulated: the loads take the same time as in
  v1.3.8 (hosting, joining and leaving, 4 consoles), and 4 players in
  Bob-omb Battlefield run as in v1.3.8.
- The release build in French, in 2 and 4 players: the consoles pair, play
  the castle grounds (moved by the lab's bot), and every console sees every
  player at the same place.
- A v1.3.8 guest of a v1.3.9 host, and a v1.3.9 guest of a v1.3.8 host,
  show VERSION MISMATCH.

## Known issues

- Open: the connection between 3DS consoles, with lag and short freezes
  ([#57](https://github.com/RoxasYTB/sm64ds-coop/issues/57)).
- Open: a freeze in Tall, Tall Mountain on DSpico flashcards
  ([#50](https://github.com/RoxasYTB/sm64ds-coop/issues/50)). The fix for
  #51 leaves about twice as much memory there: please tell us if it still
  happens. Not reproduced in the lab: with a simulated loader, v1.3.9
  leaves the second player's actors 86 KB free there, where v1.3.8 went
  down to a single 8 KB block when another player arrived.
- Still open, waiting for a photo of the crash screen or a way to make it
  happen: the crashes in Lethal Lava Land ([#33](https://github.com/RoxasYTB/sm64ds-coop/issues/33)).
- The caps' crash (#47, #49) is guarded, but we could not make it happen in
  the lab: please tell us if you still see it.
- On consoles with a loader in the ARM7's memory (#51): the other players'
  voices can be silent in some levels.
- The lost cap: a few rare cases are listed in
  [KNOWN-ISSUES.md](https://github.com/RoxasYTB/sm64ds-coop/blob/v1.3.9/docs/coop/KNOWN-ISSUES.md#lost-cap-v137).
- melonDS with its JIT recompiler on (off by default) runs on after a bad
  memory access, so the crash screen may not come up there.
- The other known issues of v1.3.4 are still there (Castle Courtyard's
  Boos in 4 players, the star select screen when the host leaves).

---

## Français

Changements depuis la v1.3.8 (tag `v1.3.8`). La version coop est maintenant
la v1.3.9 (COOP_PROTO 0x0139) : la v1.3.9 ne s'apparie pas avec la v1.3.8 ni
les plus anciennes, chaque console en a besoin (un invité v1.3.8 affiche
MAUVAISE VERSION).

### L'écran des salles sans salle

Sans salle à proximité, REJOINDRE n'affiche plus que son titre, CHOISIS UNE
PARTIE, au-dessus de la liste vide, avec RETOUR et un REJOINDRE gris en
dessous, et rien d'autre : plus de EN ATTENTE D'UN HÔTE.... Les lignes
arrivent avec les salles, et REJOINDRE passe au vert avec la première. Le
titre reste, quoi que contienne la liste. CONNEXION... après REJOINDRE ne
change pas. (L'idée de RedRobocon, sur le Discord.)

![L'écran du bas sur REJOINDRE : la v1.3.8 sans salle (EN ATTENTE D'UN HÔTE...), maintenant sans salle (le titre seul), et maintenant avec une salle](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/rooms-empty.png)

### Corrections

- Un écran blanc en entrant dans la Caverne Brumeuse ou la Course Arc-en-ciel (#51) :
  un loader qui garde du code dans la mémoire de l'ARM7 (le mode B4DS de
  nds-bootstrap, certains linkers, comme dans #32) laisse moins de mémoire
  au jeu, et ces niveaux s'arrêtaient au chargement sur un écran blanc,
  faute de mémoire. Maintenant, dans un niveau, le jeu utilise aussi la
  partie libre de la mémoire du son, et la rend avant le niveau suivant.
  Sur ces consoles, les voix des autres joueurs peuvent être muettes dans
  certains niveaux (Montagne Trop Haute, Caverne Brumeuse). Dans la
  Montagne Trop Haute, où ces consoles se bloquaient en v1.3.8 (#50), il
  reste maintenant à peu près deux fois plus de mémoire libre. Les
  consoles sans ce genre de loader gèrent leur mémoire comme avant.

  ![La Caverne Brumeuse, 2 joueurs, la mémoire d'un loader simulée au lab : la v1.3.8 s'arrête sur un écran blanc, maintenant les deux joueurs jouent](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix51-before-after.png)

- Les pièces rouges après une chute (#52) : un joueur qui passe dans une
  autre partie du même niveau (une chute dans le niveau de Luigi qui le
  ramène au départ, l'arène d'un boss qui le ramène sur la carte, un tuyau)
  garde ses pièces, ses pièces rouges et ses étoiles, mais les autres
  joueurs les ajoutaient aussi aux leurs : une fois réunis, elles
  comptaient deux fois, et une fois de plus à chaque passage (2 joueurs :
  9 pièces rouges pour 6, 4 joueurs : jusqu'à 30 pour 12). Prendre une
  pièce rouge au-delà de 8 bloquait ensuite les consoles. Maintenant, les
  pièces de chaque joueur ne sont comptées qu'à un seul endroit.

  ![Le niveau de Luigi, 2 joueurs, après une chute : la v1.3.8 a 9 pièces rouges et 30 pièces pour 6 et 20, maintenant 6 et 20](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix52-before-after.png)

- L'eau du Monde Trempe-Sèche (#53) : en coop, l'eau de la ville du bas
  tournait tout le temps, même sans personne dedans, et écrivait sa hauteur
  à la place de celle du grand bassin. Les radeaux et les Skeeters
  coulaient au fond, et un joueur qui remontait à la nage tombait sur une
  surface qui n'existait pas. Maintenant, chaque salle garde la hauteur de
  sa propre eau.

  ![Le Monde Trempe-Sèche, 2 joueurs : en v1.3.8, le radeau et les joueurs coulent au fond ; maintenant, le radeau flotte et les joueurs restent à la surface](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix53-before-after.png)

- Deux Mario par une porte double (#54) : une porte de personnage ne change
  son joueur qu'une fois refermée derrière lui. Un deuxième joueur qui
  poussait l'autre battant entre-temps ressortait avec le même personnage.
  Maintenant, le personnage est pris dès que le premier joueur entre :
  pour les autres, l'autre battant est une porte blanche (« Mamma mia »)
  jusque-là, sur chaque console.

  ![La porte double de Mario, 2 joueurs, l'un après l'autre : la v1.3.8 donne deux Mario, maintenant le deuxième reste un Yoshi](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix54-before-after.png)

- Deux Mario après un « sauvegarder et quitter » (#55) : le fichier de
  l'hôte gardait le personnage de chaque invité selon sa place dans la
  partie, et celui qui revenait à cette place le récupérait, même si
  l'hôte l'avait pris entre-temps. Maintenant, le fichier de l'hôte retient
  quelle console joue Mario, Luigi et Wario. Une console qui revient
  récupère son personnage si personne ne le joue ; sinon, elle arrive en
  Yoshi jusqu'à ce qu'elle passe une porte. Un fichier de la v1.3.8 n'a
  pas encore ces informations : ses invités arrivent une fois en Yoshi,
  puis ils sont retenus. Un fichier copié ou effacé dans le menu des
  fichiers les oublie.

  ![2 joueurs, l'invité prend Mario, sauvegarde et quitte, puis l'hôte prend Mario, sauvegarde et quitte, et l'invité revient : la v1.3.8 a deux Mario, maintenant Mario et le Yoshi rouge de l'invité](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix55-before-after.png)

- Des Yoshi dans le salon de l'hôte après un « sauvegarder et quitter »
  (#56) : après un retour à l'écran titre (console toujours allumée),
  HÉBERGER ou REJOINDRE remettait l'apparence du salon d'avant sur de
  nouvelles figurines. L'hôte voyait des Yoshi à la place de ses joueurs,
  et un invité voyait un Yoshi au-dessus d'une salle dont la ligne
  affichait Mario. Maintenant, chaque salon donne à chaque figurine le
  personnage de son joueur, à 2 comme à 4 joueurs. Un invité qui revient
  dans la partie lancée de l'hôte après un « sauvegarder et quitter »
  attend aussi de nouveau la sauvegarde de l'hôte, comme la première fois.

  ![2 joueurs, l'hôte Mario et l'invité Luigi, de retour après un « sauvegarder et quitter » : en v1.3.8, l'écran des salles de l'invité montre un Yoshi au-dessus de la salle de Mario, et le salon de l'hôte deux Yoshi ; maintenant Mario, puis Mario et Luigi sur les deux consoles](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix56-before-after.png)

- Un plantage, ou une chute hors du niveau, quand la connexion coupe
  pendant qu'un Yoshi tient un autre joueur (#58) : si la liaison sans fil
  coupait pendant qu'un Yoshi avait un joueur dans la bouche, ou juste
  après l'avoir recraché, ce joueur pouvait être caché à nouveau sans
  Yoshi à suivre, et sa console plantait (LE JEU A PLANTÉ, comme sur la
  photo du joueur). Il pouvait aussi être recraché sous le niveau et
  perdre une vie, ou rester coincé dans la bouche d'un Yoshi dont la
  console était partie. Maintenant, ce joueur sort de la bouche d'un saut,
  là où il est, pareil sur chaque console, et la bouche du Yoshi est vide.

  ![Le hall du château, la radio coupée juste après qu'un Yoshi recrache l'autre joueur : en v1.3.8, l'invité sur LE JEU A PLANTÉ ; maintenant, le Yoshi rouge continue de jouer](https://raw.githubusercontent.com/RoxasYTB/sm64ds-coop/release-media/v1.3.9/fix58-before-after.png)


### Testé

- Au Coop Lab, chaque correction sur le cas de son issue, à 2 et à 4
  joueurs, en v1.3.8 puis en v1.3.9 (joueurs déplacés par le bot du lab,
  sans téléportation), puis encore une fois sur la version finale :
  - #51, avec la mémoire que laisse un loader dans la mémoire de l'ARM7 :
    la Caverne Brumeuse, la Montagne Trop Haute et la Course Arc-en-ciel,
    deux étoiles chacune, tout le monde en même temps puis l'un après
    l'autre : aucun écran blanc.
  - #52 : après des allers-retours vers une autre partie du niveau, d'un
    joueur ou de plusieurs à la fois, chaque console compte chaque pièce
    rouge et chaque pièce une seule fois (2 joueurs : 6 pièces rouges et
    20 pièces, 4 joueurs : 8 et 40).
  - #53 : le bassin aux deux hauteurs que donne le tableau : chaque console
    a la hauteur du bassin, et les nageurs restent sous sa surface. Les
    cristaux font monter et descendre l'eau sur chaque console à une image
    près. Remonter lentement à la surface, nager en surface et plonger, aux
    deux hauteurs : aucun blocage, et chaque console voit le nageur au même
    endroit.
  - #54 : 8 essais à 2 et à 4 joueurs, le deuxième joueur un peu plus tard
    à chaque fois : jamais deux fois le même personnage.
  - #55 : à 2 joueurs, le Mario de l'invité après un « sauvegarder et
    quitter » pendant que l'hôte prenait Mario, le retour par le salon de
    l'hôte et dans sa partie déjà lancée ; à 4 joueurs, deux invités qui
    prennent Mario chacun leur tour, puis tout le monde qui revient par le
    salon de l'hôte après que l'hôte a pris Mario : chaque console récupère
    son personnage, et toutes sont d'accord.
  - #56 : l'hôte Mario et l'invité Luigi, le premier salon après le
    démarrage, puis les deux qui sauvegardent et quittent (la salle de
    l'hôte d'abord, ou l'invité qui cherche d'abord), l'hôte seul, puis
    l'invité seul qui rejoint la partie en cours : Mario et Luigi dans
    chaque salon sur les deux consoles, et Mario au-dessus de la ligne de
    l'hôte sur l'écran des salles de l'invité ; l'invité qui rejoint la
    partie en cours attend la sauvegarde de l'hôte. À 4 joueurs, Mario, Luigi,
    Wario et un Yoshi sur chaque console. Un nouveau fichier (tout le monde
    en Yoshi) comme avant.
  - #58 : la radio coupée 1,6 s dans le hall du château pendant qu'un Yoshi
    tient un autre joueur, ou juste après qu'il l'a recraché. En v1.3.8, le
    joueur tenu mourait sous le niveau 51 fois sur 64 à 2 joueurs, et sa
    console plantait 4 fois sur 7 à 4 joueurs. Maintenant, 24 sur 24 à 2
    joueurs et 12 sur 12 à 4 joueurs : le joueur sort d'un saut là où il
    est, et les consoles encore ensemble sont d'accord sur chaque joueur.
- Sur la version de test finale (les commandes du lab activées, ses
  journaux désactivés) : tous les niveaux (1 à 40) à 2 et à 4 joueurs :
  40 sur 40 dans les deux cas, à 30 images par seconde, sans aucun écran
  d'erreur, de plantage ou de blocage, et sans aucun écart entre les
  consoles (à 4 joueurs, Bowser des Laves et son combat après une deuxième
  passe : à la première, une console y a ralenti et les joueurs se sont
  séparés).
- Mémoire : la Course Arc-en-ciel en français à 4 joueurs, le niveau et la
  langue qui en ont le moins en réserve : elle se charge et se joue, avec
  27 Ko de libre.
- Vitesse, avec les caches de la DS émulés : les chargements prennent le
  même temps qu'en v1.3.8 (héberger, rejoindre et partir, 4 consoles), et à
  4 joueurs, la Guerre Bob-omb tourne comme en v1.3.8.
- La version finale en français, à 2 et à 4 joueurs : les consoles
  s'apparient, jouent dans les jardins du château (déplacées par le bot du
  lab), et chaque console voit chaque joueur au même endroit.
- Un invité v1.3.8 qui rejoint un hôte v1.3.9, et un invité v1.3.9 qui
  rejoint un hôte v1.3.8, affichent MAUVAISE VERSION.

### Problèmes connus

- Ouverte : la connexion entre consoles 3DS, avec du lag et de petits
  blocages (#57).
- Ouverte : un blocage dans la Montagne Trop Haute sur les cartes DSpico
  (#50). La correction de #51 y laisse à peu près deux fois plus de
  mémoire : dites-nous si ça arrive encore. Pas reproduit au lab : avec un
  loader simulé, la v1.3.9 y laisse 86 Ko libres aux acteurs du deuxième
  joueur, là où la v1.3.8 tombait à un seul bloc de 8 Ko quand un autre
  joueur arrivait.
- Toujours ouverte, en attente d'une photo de l'écran de plantage ou d'un
  moyen de le reproduire : les plantages dans Laves Fatales (#33).
- Le plantage des casquettes (#47, #49) est protégé, mais on n'a pas réussi
  à le reproduire au lab : dites-nous si vous le voyez encore.
- Sur les consoles avec un loader dans la mémoire de l'ARM7 (#51) : les
  voix des autres joueurs peuvent être muettes dans certains niveaux.
- La casquette perdue : quelques cas rares sont listés dans
  [KNOWN-ISSUES.md](https://github.com/RoxasYTB/sm64ds-coop/blob/v1.3.9/docs/coop/KNOWN-ISSUES.md#lost-cap-v137).
- melonDS avec son recompilateur JIT activé (désactivé par défaut)
  continue après un accès mémoire invalide : l'écran de plantage peut ne
  pas y apparaître.
- Les autres problèmes connus de la v1.3.4 sont toujours là (les Boos de
  la cour du château à 4 joueurs, l'écran de choix de l'étoile quand
  l'hôte part).
