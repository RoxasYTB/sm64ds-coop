# SM64DS co-op — optimisation (v1.1)

Objectif : le moins de vblanks perdus et d'attentes possible, avec une synchro
en temps réel exacte (lockstep natif : les deux consoles simulent tout le
monde à partir des entrées échangées).

Rappel clé : en lockstep, si une console rame, l'autre finit par l'attendre.
Une chute d'images sur une console coûte donc les deux.

## Mesures (melonDS, ROM perf, codes du log `test/user/log`)

Format du log : `COOP hôte image code a b c`.

| Code | Contenu |
|------|---------|
| 17 | vblanks perdus (fenêtre de 64 images), pire image en vblanks, attente moyenne % |
| 18 | logique %, dessin %, pire logique+dessin % (d'une image à 30 i/s) |
| 11 | pire attente %, vblanks perdus dans le niveau, coût du pas coop (dixièmes de %) |
| 19 | passe de contact, ombres (dixièmes de %), part d'ombres coupées (‰) |
| 90 / 91 | toutes les 256 images : Behavior / Render par type d'objet (dixièmes de %), `-1` = total |

Relevé du 6 décembre (château + Bataille Bob-omb, deux joueurs) :

- Hors gel du transfert d'arrivée : 0 vblank perdu dans presque toutes les fenêtres.
- Behavior de tous les objets : 23 à 31 % d'une image en moyenne, 47 % au pire.
- Render des objets : 5 à 8 %.
- Types d'objets les plus coûteux (Behavior) :
  1. pièce jaune (`0x120`) — de loin le premier poste (~40 % du Behavior sur un relevé)
  2. joueur (`0xbf`)
  3. Bob-omb (`0xce`)
  4. Goomba (`0xc8`)
  5. objet `0xbd`
  6. panneau (`0xb8`)
  7. champignon 1-up (`0x114`), pièce rouge (`0x121`), plate-forme (`0x1d`), Chomp (`0xdb`), boulet (`0xdc`)

## Déjà fait

- **Code chaud en ITCM** (mémoire rapide du processeur) : calculs de vecteurs,
  racine carrée, `atan2`, clipper, matrices, hooks par objet de la coop.
  Environ 7 Ko libérés en RAM principale. Il reste ~700 octets d'ITCM
  (ROM normale). Dans la ROM perf, `Coop_AfterBehavior`/`Coop_AfterRender`
  restent hors ITCM (leurs chronomètres ne rentrent pas).
- **Attente fine** : la boucle d'attente des entrées de l'autre regarde toutes
  les ~0,1 ms au lieu d'attendre un vblank entier.
- **Synchro d'arrivée progressive (sans gel)** — voir plus bas.
- **Tirage aléatoire par objet** : sous session, chaque objet du niveau
  (`mDeathTableID >= 0`, pas les joueurs) tire ses nombres aléatoires d'un état
  propre, fait de l'image et de son numéro, rendu après son Behavior
  (`COOP_RNG_BACK`). Un objet qui diffère entre les deux consoles ne décale plus
  les tirages des autres.

## Synchro d'arrivée progressive

Plus aucun gel : les deux consoles jouent dès la rencontre.

1. Image `COOP_WX_MF` : chaque console indexe ses objets du niveau par numéro
   (death id).
2. Puis, 24 numéros par image, à la même image sur les deux consoles : une
   empreinte par bloc de 64 octets de chaque objet. Deux empreintes égales =
   même état, et ça le reste.
3. Le nouveau envoie ses empreintes ; l'ancien compare et met en file les
   blocs qui diffèrent (un objet actif part en entier).
4. L'ancien envoie les blocs par morceaux (~270 octets par image). Rien n'est
   appliqué à la réception.
5. Le nombre de morceaux à appliquer voyage avec les entrées, image par image.
   À l'image dite, les deux consoles écrivent les mêmes morceaux : le nouveau
   ceux reçus, l'ancien sa propre copie d'origine. Un objet actif chez l'ancien
   peut faire un petit saut en arrière à ce moment.
6. Pendant le transfert, les écarts d'empreinte (code 20) ne sont pas comptés.

Codes : 93 rôle, 94 empreintes reçues (n, objets, blocs à envoyer),
96 progression toutes les 2 s, 95 fin (images, octets, rôle×10+échec),
97 (enregistrements appliqués, reçus, envoyés). `95 0 <taille> x2` : pas de
mémoire pour les tables (~45 Ko), chacun joue seul.

## Plan

### Phase 0 — mesurer
ROM perf dans un niveau chargé : solo, ensemble, très éloignés. Codes 17/18/11/90/91.

### Phase 1 — gains sûrs (sans risque pour la synchro)
- Côté visuel des objets calculés seulement pour l'autre joueur : ombres,
  particules, sons.
- L'autre joueur au-delà de 900 unités : ni modèle ni ombre ; il reste sur la mini-carte.
- Surcoût de la coop par image : empreinte du monde étalée, joueur le plus proche en cache.
- Logs coupés dans la version publique (`COOP_LOG 0`).
- Plus de code chaud en ITCM.

### Phase 2 — attentes radio
- Envoi à chaque vblank (60/s au lieu de 30) : paquet perdu rattrapé deux fois
  plus vite, débit du transfert d'arrivée doublé.
- Rattrapage : une console en retard revient à l'heure dans un moment calme.
- Délai d'entrée adaptatif (3 à 5 images) selon la radio.

### Phase 3 — objets coûteux
Pièces d'abord, puis panneaux, Goombas, Bob-ombs (voir le relevé).

### Phase 4 — refonte par zones
Seulement si la mesure montre que le calcul des deux zones pèse quand les
joueurs sont éloignés, après les phases 1 à 3.

## Journal

### 6 décembre — passe d'optimisation (non testée en jeu)

Études : 5 agents en lecture seule (rapports dans le scratchpad de la session :
`opt/visual.md`, `player.md`, `overhead.md`, `network.md`, `actors.md`).
Implémentation : 4 agents sur des zones distinctes, compilation fichier par
fichier, puis une compilation complète. Tous les budgets de taille retail
tiennent. ITCM : 1216 octets libres affichés (dont 512 de pile d'exception,
donc ~700 utilisables) ; avant la passe : 704 affichés (~190 utilisables).
RAM principale : +13 Ko de code et de données (arena -67 712 octets contre
-54 784).

Règle : tout ce que la logique lit reste identique sur les deux consoles ;
seuls le dessin, les ombres, les particules et le moment du réveil peuvent
différer.

**Pièces et collisions** (`mods/extra/coop_actors.cpp`, `mods/d_a_coin.cpp`
→ `asm b Coop_CoinBehavior`)
- Pièce posée au repos : chemin court en ITCM (180 octets), qui ne fait que ce
  que le jeu change vraiment, dans le même ordre. Tout autre cas : copie
  verbatim du Behavior d'origine.
- Boucles de collision `dBgCh_*` : rejet sur un seul axe avant la racine
  carrée (exact, preuve dans le rapport). Concerne tous les objets.
- 1-up et Roi Bob-omb : pas de sondage du sol pour une ombre non dessinée.
- Hooks posés chaque image par `Coop_ActorHooks` (depuis `Coop_CapHookIn`),
  seulement si les premières instructions sont celles du jeu (overlays).
- Pas fait (pas exact) : Bob-omb ordinaire, matrices des pièces au Render.
- Log perf : 75 (pièces hors chemin ITCM, chemin lent, rayons de sol),
  76 (rejets rapides, appels complets), 77 (sondages 1-up / Roi évités).

**Surcoût de la coop** (`coop_native.cpp`)
- `Coop_WxIsUid` : sortie immédiate hors de [plus petit, plus grand] uid
  (empreintes du transfert ~3-4× plus rapides).
- `Coop_CcProcess` : propriétaire lu après les tests de position.
- `Coop_Native`/`NativeRunning`/`Closest` : lecture directe du bloc runtime.
- `Coop_GoneApply`/`ObjApply` : une seule passe sur la liste des acteurs
  (table par numéro) au lieu d'une par objet : plus de pic à la rencontre.
- `Coop_RedPal` : un échec de chargement n'est plus retenté chaque image.
- Pas fait : une seule racine dans `Coop_Closest` (+190 octets d'ITCM).

**Visuel** (`coop_native.cpp`)
- Ombres : coupées selon la caméra de cette console (`CamBits & 2`) pour les
  objets que seule la vue de l'autre fait tourner (hook de `DropShadow*`).
- Particules : pendant le Behavior de ces objets, la liste libre du
  gestionnaire est vidée (création refusée comme une réserve pleine), puis
  rendue par `COOP_RNG_BACK`. Exclus : M. Œil (0x106/0x107), Pokey
  (0xf0/0xf1), dont la mort lit la particule sans vérifier.
- L'autre joueur à plus de 2000 unités de notre joueur (réapparaît sous
  1800, pas en vue canon) : ni modèle, ni ombre, ni particules, ni ce qu'il
  porte (carapace, œufs, Bob-omb, bébé pingouin). Mini-carte inchangée.
- ITCM libérée : blocs rares sortis de `Coop_NsCull`/`NsRenderFlags`/
  `AnsRestore`, table des 17 types d'objets à cas particulier, appels
  `Coop_OtherTalk`/`OtherAnswer` filtrés par type (-664 octets d'ITCM).
- Log perf : 78 (passage loin/près : image, état, distance), 79 (toutes les
  256 images : Behaviors sans particules, ombres coupées).

**Rythme et radio** (`mods/extra/coop_pace.cpp`, `mods/Link.cpp`,
`coop_native.cpp`)
- P1 : le réveil suivant est compté depuis le réveil précédent, plus depuis
  la fin de l'attente. Une petite attente ne coûte plus un vblank entier.
- P2a : le même paquet est renvoyé dans le vblank intermédiaire (callback de
  fin d'envoi). Un paquet perdu coûte 1 vblank au lieu de 2.
- P2b : quand le transfert d'arrivée a un morceau, le 2ᵉ paquet en porte un
  nouveau (débit doublé). File de réception de 4 paquets, `COOP_WX_RESEND` 8.
- P3 : la console en retard (l'autre a ≥ 2 images d'avance) peut enchaîner
  une image en 1 vblank si elle a fini.
- P3b : à l'image 0 la console arrivée en premier attend le premier paquet de
  l'autre : les sessions démarrent alignées.
- Log 23 : compte maintenant les attentes courtes qui coûtent un vblank.
- Log 89 (une fois par session) : `attendu, retenu, hôte`.
- Log perf : 82 (réveils P1, réveils de rattrapage, crédits), 83 (attentes,
  attentes au-delà d'un vblank, pas de lien au-delà d'un vblank), 86 (images,
  renvois, radio occupée à l'envoi), 87 (vcount à l'envoi, à la fin de
  l'envoi, fin après son vblank), 88 (images en 1 vblank, avance min, max).
- Pas fait : délai d'entrée adaptatif (P4).
- Non vérifié sur matériel : cadence exacte des échanges MP, rendu des images
  en 1 vblank. Le chronomètre de la course de glissade dépend du temps réel
  (déjà vrai avant).

**Premier test (17 h)** : framerate jugé mauvais, même hors niveaux ; le
log (ROM normale, sans mesures perf) montre le transfert d'arrivée bloqué à
zéro (95 `901 0 x1`, 97 `0 0 0`) : `Coop_WxApplyAt` sortait tant que les
tables n'existaient pas, or c'est lui qui les crée (bug de la synchro
progressive, corrigé). Chaque session finissait donc au bout de 30 s et
recommençait. Les attentes (code 23, cumulées par session) restent rares.
Rattrapage (P3) désactivé par défaut (`COOP_PACE_CATCH 0` dans
`coop_pace.cpp`) : une image en 1 vblank se voit comme un à-coup ; le
log 88 (avance min/max) dira s'il est utile.

### 6 décembre — recherche n°2 (5 agents, lecture seule)

Rapports : `opt2/latency.md`, `engine.md`, `twoplayer.md`, `wifi.md`,
`hitches.md` (scratchpad de la session). Constats principaux :

- Coût permanent faible (logique 8-12 %, dessin 10-14 %) ; les chutes
  viennent de **pics d'une image** (50-80 ms), souvent sur une seule console.
- Log perf de 17 h 52 : l'hôte attend à **chaque** image (83 `256 256`,
  attente moyenne 74 %), l'invité tourne 3 images derrière (88 `-4 -4`).
  Sans rattrapage, l'écart reste au maximum : l'hôte joue avec ses entrées
  lues avant l'attente (sensation de lourdeur).
- À-coup n°1 suspecté : rechargement des voix (`Coop_VoiceSync` →
  `Sound_LoadVoiceGroup`) à chaque début de session et porte de personnage,
  230-300 Ko lus sur la carte.
- Radio peu chargée (~140 o utiles par paquet), jamais en retard dans melonDS.

Pistes retenues (gain / risque) :

| Piste | Gain | Risque |
|---|---|---|
| Rattrapage (P3) réactivé | supprime l'attente permanente de l'hôte | faible (quelques images en 1 vblank) |
| Lecture du pad après l'attente (L2) | ~25 ms de latence en moins pour la console en avance | faible |
| Fusion avant publication (R2) | accusés plus frais, transfert ~20 % plus court | faible |
| Délai d'entrée 3 → 2 (L1, rencontre gardée à 3) | -33 ms pour les deux | faible |
| Voix : pas de rechargement de son propre groupe | supprime 3-8 vblanks à chaque rencontre/porte | moyen |
| Blob entier dans la place libre du paquet (R5) | rencontre jusqu'à 1,5 s plus tôt, plus d'attente au début | moyen (GGID) |
| Sauvegarde miroir différée | 50-250 ms sur DS | faible |
| Départ de l'autre signalé plus tôt | moins d'attente à la sortie | faible |
| `Coop_Closest` une seule racine | 0,2-0,3 ms | faible |
| ITCM : sortir le flottant double du retail (~5 Ko) puis y mettre matrices, angles, copies, animations | 1-3 % | moyen (build) |
| Cache des animations du joueur | ~2 ms par changement d'animation | moyen (mémoire) |
| Profileur + chronos de chargement (ROM perf) | trouve les pics | aucun |
| Os des jambes/bras de l'autre non dessiné | ~0,3 % | faible |

### 6 décembre — passe n°2 (4 agents, non testée en jeu)

Compilation : ROM normale ITCM 1312 octets utilisables, RAM principale
-75 392 octets contre le retail (perf : -98 912). Budgets retail tenus.
ROMs incompatibles avec les précédentes (GGID `0x64C2`).

**Réactivité** (`coop_native.cpp` `Coop_NsStep`/`NsPublish`/`NsCapture`, `coop_pace.cpp`)
- Rattrapage réactivé (`COOP_PACE_CATCH 1`) : au plus une image en 1 vblank
  sur 4 (sur 2 dans un moment calme : pause, message, fondu, St_NoControl,
  animation scriptée) ; écart faible : seulement au calme ou après 30 images.
- Manette lue après l'attente (L2) : une image qui attend capture ses entrées
  après l'attente (`PAD_Read`) ; chaque image écrite une seule fois (`sLsW`).
- Fusion avant publication (R2).
- `COOP_LS_DELAY 2`, `COOP_LS_MEET 3` (rencontre, spawn, MeetSync,
  `COOP_WX_MF`, `COOP_NS_VF` inchangés).
- Départ de l'autre vu dans la boucle d'attente (`Coop_PeerLeft`, log 99).
- Log 98 (256 images) : images capturées tard, envoyées tout de suite, réveils de rattrapage.

**À-coups**
- Voix : notre groupe n'est plus relu ; voix de l'autre préchargée au
  chargement du niveau (`Coop_VoPeer`). Log 84 au chargement, 35 (perf) durée.
- Blob entier (108 o + somme de contrôle) dans la place libre du paquet ;
  reste valable tant que le niveau de l'autre ne change pas ; correction d'un
  `Coop_MeetSync` exécuté d'un seul côté.
- Sauvegarde miroir (`Coop_SaveSync`, déplacée dans `coop_native.cpp`) : hors
  session ou à la sortie, forcée après 3600 ticks. Log 29.
- Départ annoncé dès que la sortie est en file (`NsEnd(3)` dans `Coop_BlobStep`).
- Palette de l'œuf rouge préparée au spawn (`Coop_RedPrep`).
- Radio : compteurs perf (27 paquets/trou max/erreurs, 28 échanges MP et
  vcount) ; `COOP_WM_RETRY` (retry 1, fixFreq 0) codé, désactivé.
- Icône réseau en jeu (`coop_net.cpp`, écran du haut en bas à gauche, 8,184
  comme le lobby VS ; tuiles OBJ 0x1d6/0x1d7/0x1f6/0x1f7 empruntées à
  LC_CONGRATULATIONS, rendues au clear du niveau ; palettes 8 et 9) : barres
  0-3 = min(attentes du lockstep, trou radio max, images sans paquet, niveau
  WM), fenêtre de 32 images ; baisse immédiate, +1 barre après 2 fenêtres
  meilleures ; clignote si lien perdu. Log 121 à chaque changement
  (`état*100+wm*10+barres`, vblanks perdus en attente, `trou*1000+images sans paquet`).
  Sur « LOADING GAME DATA... » (dScMB_c, invité) : l'icône du lobby
  (gLinkIconOamTable, niveau radio WM), que Session_DrawLinkIcon saute car co-op garde
  gSessionState à 0 ; dessinée par notre slot 3 du graph callback (`Coop_NetMb`).
- Reste : le `SetNewHatCharacter` de l'autre recharge sa musique de bonus
  (et remplace la nôtre), dans `d_a_ply_methods.cpp`.

**Moteur / ITCM**
- `ITCM_EVICT` (`fast_mod_build.py`) : `_dadd`, `_dmul`, `_dsub`,
  `_ll_ufrom_d` (4984 o) sortis d'ITCM ; adresse du gestionnaire d'IRQ et
  début d'ITCM de la carte patchés.
- Nouveaux `ITCM_OBJS` : `ApproachAngle`, `Matrix4x3`, `FX_cp`, `GX_g3imm`,
  `GX_SendFifo48B`, `Matrix3x3_NormalizeRows`, `BCA_SampleBone` (4132 o).
- `Coop_Closest` : une seule racine (vérifié sur 300 000 cas contre l'ancien).
- Cache des animations du joueur (`mods/extra/coop_anim.cpp`, appel de
  `SharedFilePtr::Release` dévié) : 16 fichiers / 32 Ko, vidé à chaque
  changement de scène et avant le transfert. Logs perf 54, 57.

**Mesures et joueurs** (`mods/extra/coop_prof.cpp`, `coop_two.cpp`)
- Spike log (perf) quand une image dépasse 2 vblanks ou attend > 5 % :
  100 `F vblanks total`, 101 `execute draw wait`, 102 `step loads gx`,
  103 `other cdc dropped` (dixièmes de % d'une image à 30 i/s). Au plus 4 par
  64 images.
- Profileur (timer 3, ~4,1 kHz) : 104 `échantillons horsCode BIOS`,
  105 `A n overlay` (A = (adresse − 0x01ff8000) / 16), 106 détail des 8 seaux
  les plus chauds, 107 `execute draw horsBoucle`, 108 `create+delete connect
  flags`, 109 overlays chargés. 60 chargements / 64 images, 67 un chargement
  > 523 ticks (`fichier temps phase`), 66 pile restante.
- 80 (256 images) : 0 objets pour l'autre seul, 1 pièces sans joueur,
  2 l'autre joueur, 3/4 ses os (membres sautés / complets).
- Os des jambes (et du bras sans ailes) de l'autre non calculés quand il
  n'est pas visible ici ; tous calculés si son reflet est visible (miroirs).
- Téléportation de l'autre : plus de fondu, de saut de caméra ni de flèches
  tactiles sur notre console.
- Particules de l'autre bloquées dès qu'il est hors vue.
- Corrigé : la règle « autre joueur loin » (2000/1800) ne s'appliquait
  jamais (les joueurs passent par la branche `mFlags & 0x10003`).

Bugs repérés au passage (non vérifiés) : téléportation de l'autre → fondu et
caméra sur notre console ; reflet de l'autre absent dans les salles à miroir.

**À tester**
- Synchro : codes 20 / 49 dans BoB, avec boss, MIP, portes, PNJ de course,
  pause de l'un des deux.
- Pièces : ramassage, rouges dans les blocs, étoile rouge, bleues, dans la
  bouche de Yoshi, 100 pièces, VS.
- Collisions : plates-formes, ascenseurs, caméra.
- Ombres hors session et après une session ; ombres du 1-up et du Roi.
- Autre joueur au loin : disparition à 2000, retour à 1800, objets portés.
- Arrivée : codes 93-97, durée (95) attendue ~2× plus courte.
- ROM perf : `tools/coopplay.sh test/user/perf.nds`.

### 6 décembre — log de 19 h 08, attentes bloquantes (ROM perf)

Lecture du log (`tools/perflog.py`, nouvelle vue « avant le pic ») :

- Hôte F 1633 (23 vblanks, l'invité attend 19) : 22 écritures EEPROM
  (`SaveManager: Flush requested` de melonDS) juste avant, puis la
  sauvegarde miroir de l'invité (29, attendue depuis ~F 1606). C'est une
  sauvegarde retail (`SaveCurrentFile` : fiche + bloc mini-jeux, ~62 pages
  de 32 octets, deux copies) faite pendant l'execute : ~360 ms bloqués.
- Hôte F 470/471 et 1877/1878 : la radio de l'hôte n'a rien reçu pendant
  7 vblanks (27 `494 7 0`, normal 2) ; l'invité tournait à l'heure.
- Chargements lents récurrents (67) : animations de Yoshi rechargées en
  boucle (`Y_wait` 5,1 ms, `Y_run`/`Y_walk` 1,8 ms) : le cache
  d'animations ne les garde pas en jeu (54 : 0-3 gardées / 256 images).
- Début de session F 3 : `Coop_NsSpawn` charge `Y_wait` (5,6 ms) et
  `ed_kiss_wait` (2,2 ms) dans le pas coop.

Mesures ajoutées (`coop_prof.cpp`, crochets d'un mot `Coop_PfHook1`) :
`OS_SleepThread`, `SaveData::SaveDataToCart`, `NNS_SndArcReadFile`, fil
principal seulement. 110 `type temps phase*10000+détail` (1 sommeil > 2 ms
dans mainLoop ou > 50 ms hors, 2 écriture EEPROM `fiche*1000+taille`,
3 lecture d'archive son > 1 ms), 111/113 appelants (H = (adr − 0x01ff8000)/2),
112 `bloqué sommeils plus-long` (image > 2 ms bloquée dans mainLoop).
`coop_anim.cpp` : 115 `tas-non-racine trop-gros tous-tenus`, 116 dernier
fichier refusé (toutes les 256 images).

## Synchro des états, animations et flags (6 déc., soir)

Retour de test : perfs sans drop visible ; manquaient les états et animations
de l'autre joueur après un join en cours de niveau, les flags déjà déclenchés,
les portes et les entrées bloquées.

- **Joueur tenu = marionnette** (`Coop_PuppetBehavior`, `Coop_NsFix`) : un état
  que notre copie ne peut pas prendre (rebord, poteau, porte, élan...) n'exécute
  plus sa logique et affiche l'animation et la frame du propriétaire. Son
  collider reste actif. Au join, la tenue est immédiate pendant 30 vérités.
  Accroupi et ramper deviennent des états « libres ».
- **Étape et minuteur d'état** (sommeil = étapes de St_Wait, accroupi, ramper,
  rebord) : transmis dans `sry`/`sch` après la frame 10, sans octet en plus.
  Log 31.
- **Frame d'animation** corrigée par différence (`dfr`), et animation adoptée
  à la frame actuelle du propriétaire (`coop_head.cpp`, `Coop_AnimAdopt`).
- **Tête** : le regard caméra (R) de l'autre est reconstruit depuis ses
  entrées (`Coop_ZoomLook`). Une marionnette garde une tête neutre plus le
  regard.
- **Flags** (`coop_flags.cpp`) : intro, Lakitu, tutoriels de casquettes,
  Bob-omb copain, portes à clé et à étoiles, clés, interrupteurs, lapins,
  canons et étoiles sont unis en session aussi, un mot par frame. Le Lakitu
  caché est retiré si l'autre a déjà parlé. Log 120.
- **Entrées bloquées** (`coop_lock.cpp`) : pause, boîte de message,
  cinématique, écran de sauvegarde et changement de niveau envoient une
  entrée neutre. Log 114 (bits 1 pause, 2 boîte, 4 cinématique, 8 fin de
  niveau, 16 changement).
- **Portes** (`coop_door.cpp`, `Coop_DoorStep`) :
  - une porte à clé ouverte par l'autre s'ouvre enfin ici ;
  - les étoiles du propriétaire sont prises dans `own.pad` après la frame 10 ;
  - la porte peut s'ouvrir en retard (log 73 6) ;
  - grandes portes à étoiles synchronisées (73 11-14).
- **Perf** : instrumentation des attentes bloquantes (110-113), du cache
  d'animations (115/116), et perflog.py réécrit. Le pic de F 1633 est une
  sauvegarde EEPROM (~360 ms), et les attentes à F 470 et F 1877 sont des
  trous radio de 7 vblanks.
- Reste : dialogues PNJ avec un joueur tenu (Bob-omb copain/canon), sauvegarde
  hors thread, ratés du cache d'animations de Yoshi.

## Alarme de désynchro et objets créés en cours de niveau (6 déc., nuit)

- **Empreinte (code 20) en trois parties** (`mods/extra/coop_spawn.cpp`,
  `Coop_SpHash`) : 8 bits pour l'état aléatoire des objets (ses 32 bits,
  le contrôle 47/49 n'en voit que 8), 12 pour les objets du niveau, 12 pour
  les objets créés (sans death id). Le tirage aléatoire des joueurs
  (`sPlayerRng`) en sort : il ne choisit qu'une voix ou
  l'inclinaison d'un œuf, et un joueur tenu ou corrigé le tire d'un seul côté.
  Log `20 image parties n` (1 aléatoire, 2 niveau, 4 créés).
- **Vidage** au premier écart : les deux consoles listent tous les objets à
  l'image de l'écart + 60 (140-144) ; `tools/coopdump.py test/user/log`
  nomme ce qui diffère.
- **Arrivée en cours de niveau** : le flux de l'ancien finit par une section
  (death id -2) appliquée à la même image des deux côtés : chacun détruit
  ses pièces lâchées, les boulets d'un lanceur (compteur et minuteur du
  lanceur remis pareil) et les bombes à eau lâchées ; puis les pièces de
  l'ancien sont recréées des deux côtés. Log 145. Bilan du transfert :
  146 (objets du nouveau seul, de l'ancien seul, blocs perdus×10+tables
  pleines), 147 (les premiers de chaque).
