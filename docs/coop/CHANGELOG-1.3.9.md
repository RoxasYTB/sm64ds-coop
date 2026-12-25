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
    pool's height, and the swimmers stay under its surface. 2 to 4 of the
    4 square rafts are at the surface, as with one player in v1.3.8: one
    of them rests on its ledge above the middle height, and the one the
    players stand on sinks a little under them. The crystals raise and
    lower the water on every console within a frame of each other; two
    players on two crystals at once make it go up and down over and over,
    the same on every console. Rising slowly to the surface without a
    stroke, strokes at the surface and dives, at both heights: no block,
    and every console sees the swimmer at the same place.
  - #54: 8 tries each in 2 and 4 players, the second player a little later
    each time: never the same character twice.
  - #55: in 2 players, the guest's Mario after a Save & Quit while the host
    took Mario, coming back through the host's lobby and into its started
    game; in 4 players, two guests taking Mario in turn, then everyone back
    through the host's lobby after the host took Mario: each console gets
    its own character back, and every console agrees.
- On the final test build (the lab's controls on, its logs off): the level
  sweeps in 2 and 4 players, levels 1 to 40: 40 out of 40 in both, at
  30 fps, with no error, crash or freeze screen, and no difference between
  the consoles.
- Memory: Rainbow Ride in French with 4 players, the level and language
  with the least to spare: it loads and plays, with 28 KB left.
- Speed, with the DS's caches emulated: the loads take the same time as in
  v1.3.8 (hosting, joining and leaving, 4 consoles), and 4 players in
  Bob-omb Battlefield run at 29.7 fps as in v1.3.8, the CPU as busy.
- The release build in French, in 2 and 4 players: the consoles pair, play
  the castle grounds (moved by the lab's bot), and every console sees every
  player at the same place.
- The title left alone for two and a half to three minutes after HOST or
  JOIN then BACK, for the host and the guest, in English and in French;
  the host's console reset during a game: the guest's CONNECTION LOST,
  then A, then the title for three minutes. No crash.

## Known issues

- Open: two new reports, the characters shown in the host's lobby after
  going back to the title (#56) and the connection between 3DS consoles
  (#57). Still open, waiting for a photo of the crash screen or a way to
  make it happen: the crashes in Lethal Lava Land (#33).
- The caps' crash (#47, #49, #50) is guarded, but we could not make it
  happen in the lab: please tell us if you still see it.
- On consoles with a loader in the ARM7's memory (#51): the other players'
  voices can be silent in some levels.
- The lost cap: a few rare cases are listed in
  [KNOWN-ISSUES.md](KNOWN-ISSUES.md#lost-cap-v137).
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
  - #53 : le bassin aux deux hauteurs que donne le tableau : chaque console a la
    hauteur du bassin, et les nageurs restent sous sa surface. 2 à 4 des 4
    radeaux carrés sont à la surface, comme avec un seul joueur en v1.3.8 :
    l'un d'eux reste posé sur son rebord, au-dessus de la hauteur du
    milieu, et celui où se tiennent les joueurs s'enfonce un peu sous leur
    poids. Les cristaux font monter et descendre l'eau sur chaque console à
    une image près ; deux joueurs sur deux cristaux en même temps la font
    monter et descendre en boucle, pareil sur chaque console. Remonter
    lentement à la surface sans brasser, nager en surface et plonger, aux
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
- Sur la version de test finale (les commandes du lab activées, ses
  journaux désactivés) : tous les niveaux (1 à 40) à 2 et à 4 joueurs :
  40 sur 40 dans les deux cas, à 30 images par seconde, sans aucun écran
  d'erreur, de plantage ou de blocage, et sans aucun écart entre les
  consoles.
- Mémoire : la Course Arc-en-ciel en français à 4 joueurs, le niveau et la
  langue qui en ont le moins en réserve : elle se charge et se joue, avec
  28 Ko de libre.
- Vitesse, avec les caches de la DS émulés : les chargements prennent le
  même temps qu'en v1.3.8 (héberger, rejoindre et partir, 4 consoles), et à
  4 joueurs, la Guerre Bob-omb tourne à 29,7 images par seconde comme en
  v1.3.8, avec le processeur aussi occupé.
- La version finale en français, à 2 et à 4 joueurs : les consoles
  s'apparient, jouent dans les jardins du château (déplacées par le bot du
  lab), et chaque console voit chaque joueur au même endroit.
- L'écran titre laissé seul 2 min 30 à 3 minutes après HÉBERGER ou
  REJOINDRE puis RETOUR, pour l'hôte comme pour l'invité, en anglais et en
  français ; la console de l'hôte qui redémarre en pleine partie :
  CONNEXION PERDUE chez l'invité, puis A, puis l'écran titre pendant
  3 minutes. Aucun plantage.

### Problèmes connus

- Ouvertes : deux nouveaux signalements, les personnages affichés dans le
  salon de l'hôte après un retour à l'écran titre (#56) et la connexion
  entre consoles 3DS (#57). Toujours ouverte, en attente d'une photo de
  l'écran de plantage ou d'un moyen de le reproduire : les plantages dans
  Laves Fatales (#33).
- Le plantage des casquettes (#47, #49, #50) est protégé, mais on n'a pas
  réussi à le reproduire au lab : dites-nous si vous le voyez encore.
- Sur les consoles avec un loader dans la mémoire de l'ARM7 (#51) : les
  voix des autres joueurs peuvent être muettes dans certains niveaux.
- La casquette perdue : quelques cas rares sont listés dans
  [KNOWN-ISSUES.md](KNOWN-ISSUES.md#lost-cap-v137).
- melonDS avec son recompilateur JIT activé (désactivé par défaut)
  continue après un accès mémoire invalide : l'écran de plantage peut ne
  pas y apparaître.
- Les autres problèmes connus de la v1.3.4 sont toujours là (les Boos de
  la cour du château à 4 joueurs, l'écran de choix de l'étoile quand
  l'hôte part).
