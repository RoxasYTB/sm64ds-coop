# SM64DS co-op : tests

Légende : [ok] validé en jeu, [test] à tester, [en cours], [non fait] connu, pas encore fait.
Les codes `COOP xx` sont dans `test/user/log` (format `COOP aid t code a b c`).

## Validé
- [ok] Synchro lockstep de base (inputs, pause, corrections du joueur distant)
- [ok] Niveaux indépendants, sauvegarde partagée (étoiles prises dans deux niveaux différents : les deux sur la sauvegarde)
- [ok] Session qui démarre en plein niveau, sans fondu ni rechargement
- [ok] Objets disparus partagés : pièces, pièces rouges, 1-up, ennemis tués, boîtes (au join et pendant la session)
- [ok] Palette rouge des œufs du Yoshi rouge
- [ok] Œuf derrière le Yoshi à l'arrivée de l'autre (code 61)
- [ok] Étoile de château (Peach) : message de sauvegarde seulement chez celui qui la prend
- [ok] Tremblements de caméra partagés dans le même niveau (sauf ground pound, voir plus bas)

## À tester (dernière ROM)
- [test] Éclats rouges quand un œuf du Yoshi rouge éclate (jeté, contre un mur, tenu)
- [test] Étoile de course prise par l'autre : seul lui danse et sort, l'autre continue (codes 51/52)
- [test] Rendu OpenGL par défaut dans `tools/coopplay.sh` (fluidité ; `COOP_GL=0 tools/coopplay.sh` pour revenir au logiciel)

## Étoiles à passer (Bob-omb Battlefield d'abord)
- [test] Étoile 1, Roi Bob-omb : un joueur se bat, l'autre arrive pendant le combat
- [test] Étoile 2, course contre Koopa le Rapide : la réponse « oui » part avec l'entrée, la course démarre chez les deux (log 81 x 2 1)
- [test] 8 pièces rouges partagées entre les deux : l'étoile apparaît-elle, chez qui, à combien ?
- [test] Étoile des 100 pièces : à quel total ?
- [test] Une mission à étoiles d'argent
- [test] Clé de Bowser (Bowser des Ténèbres) : l'autre quitte-t-il le niveau aussi ?
- [test] Une étoile avec message « sauvegarder ? » dans un niveau secret

## Situations à passer
- [test] Un joueur perd une vie pendant que l'autre reste : la session redémarre à son retour
- [test] Sortir puis revenir dans le niveau de l'autre : il réapparaît à sa vraie place
- [test] Arriver pendant que l'autre est en pause ou dans un dialogue : la session démarre quand il a fini
- [test] Portes de personnage : modèle et icône de minimap de l'autre joueur

## À tester (cette passe)
- [test] Minimap : vrai Yoshi avec casquette = icône Yoshi-casquette ; vrai Mario/Luigi/Wario (après la porte) = vraie icône de minimap de l'histoire ; l'autre joueur = même icône en petit (code 62 : `slot, perso*10+casquette, têtes chargées`)
- [test] Santé : l'autre joueur arrive avec sa propre santé (code 70), puis suit celle de sa console après ~5 s d'écart stable (code 71)
- [test] Mort de l'autre joueur pendant la session : ma console ne recommence plus le niveau (code 72)
- [test] Positions : moins de dérive du joueur distant (vitesses corrigées ; code 50 = mode marionnette quand son état ne peut pas être reproduit)
- [test] Ground pound de l'autre : ma caméra tremble aussi
- [test] Poteaux de BoB enfoncés 1, 2, 3 fois puis l'autre arrive : mêmes hauteurs chez lui (code 64) ; Chomp libéré : grille cassée et Chomp parti chez l'arrivant
- [test] Compteurs : pièce d'un ennemi désynchronisé, plus d'écart durable (code 63)

## À tester (passe portes / étoiles)
- [test] Portes simples : l'autre passe une porte, même position chez les deux à la sortie (code 73 : 1 ouverte, 2 finie, 3 lâchée)
- [test] Deux étoiles différentes dans la même course : pas de second joueur, pas de session, objets non partagés
- [test] Pancartes enfoncées (1 ou 2 ground pounds) puis l'autre arrive : même hauteur chez lui
- [test] Minimap : perso avec la casquette d'un autre (Mario-casquette Luigi, etc.) = vraie icône de l'histoire, en grand et en petit
- [test] « Touch to start » → « YOU ARE » direct (pas de « One moment please », pas de fondu) ; mêmes modèles texturés en haut, main levée + flèche seulement à ce moment ; grosse tête de la sélection d'étoile en bas ; host et guest

## À tester (passe lobby / château)
- [test] Tout à la main (plus d'appuis auto) : START aux titres, host/fichier ou Join, « Touch to start » par l'host
- [test] Lobby : arrivée du joueur 2 vue en même temps des deux côtés ; « Touch to start » bloqué tant que tous ne sont pas en attente
- [test] Lobby guest : nom de l'host en ligne 1 dès l'arrivée (plus son propre nom d'abord)
- [test] Étoiles argentées portées (Jango, chaîne du Chomp) prises avant l'arrivée de l'autre : disparues chez lui (codes 68/69)
- [test] Portes de personnage : s'ouvrent, animation de passage, même chose chez l'autre (code 73, un seul 56 par échange)
- [test] Yoshi → Mario → Yoshi → Mario (et Luigi, Wario) : plus de texture bruitée
- [test] Placard des mini-jeux / lapin à clé utilisé par l'autre : moi je reste en jeu (code 81)
- [test] Voix de l'autre joueur (persos différents) : sauts, coups, Yoshi ; code 84 = fichiers chargés et mémoire libre

## À tester (passe portes / casquettes / menu)
- [test] Minimap : petite icône de l'autre avec la casquette d'un autre = plus de bord de l'ancienne casquette (deux calques alignés)
- [test] Casquettes au sol : toutes visibles chez les deux (et sur la minimap) ; on ne prend pas la sienne ; prise par l'un = disparue chez l'autre
- [test] Porte à étoiles / à clé ouverte par l'autre : son animation de déblocage chez moi (code 73 valeur 4)
- [test] L'autre dans une autre salle : toujours dessiné
- [test] Menu principal : gauche/droite ne vont plus que sur HOST/JOIN
- [test] Étoile qui sort (porte à étoiles), clé (porte à clé), étoile brandie quand l'autre prend une étoile : visibles chez moi (code 73 valeur 5 = déblocage forcé)
- [test] Porte débloquée par l'un puis passée par l'autre : pas de second déblocage
- [test] YOU ARE : voix du perso (celle de la sortie de sa porte) au lieu de Yoshi ; flèche du guest reste sur son perso jusqu'au fondu
- [test] Casquettes au sol : log 85 (crochet posé)

## À tester (v1.1, deux consoles)
Les captures de `docs/screenshots/` valent pour ce qu'elles montrent seulement (marqué « capture »).

Dialogues PNJ avec l'autre tenu (`coop_talk.cpp`, codes 130-132)
- [ok] (capture) Bob-omb copain rose : canon ouvert chez les deux
- [test] Bob-omb copain : l'autre lui parle pendant qu'il est tenu chez moi ; la trappe s'ouvre à la même image des deux côtés (132 avec le même F x2) ; seule la caméra de celui qui parle va au canon et revient (131 chez lui)
- [test] Roi Bob-omb : l'autre lui parle, ma caméra reste sur mon joueur ; le combat démarre chez les deux pour le bon joueur
- [test] Toad du château qui donne une étoile : elle sort une seule fois, à la même image
- [test] Pancarte sur poteau et panneau mural lus par l'autre : sa lecture chez moi, la boîte seulement chez lui (130 `F actorID death-id`)
- [ok] (capture) Message de porte à étoiles : boîte chez celui qui lit, scène chez l'autre
- [test] Arriver plus de 8 images après le début d'un dialogue : rien n'est forcé (pas de 130), aucun blocage

Sauvegarde en arrière-plan (`coop_save.cpp`, codes 124/125/29)
- [test] Au démarrage : `125 0 1 0` (écrivain lancé)
- [test] Sauvegarder (pause, étoile, fin de niveau, message) : plus de gel ; 124 `slot pages ms`
- [test] L'autre sauvegarde en pleine session : ma copie ~2 s après (29 `F attente 1`), sans à-coup
- [test] Couper l'émulateur juste après « Saved », relancer : ancienne ou nouvelle sauvegarde, jamais abîmée
- [test] Sélection de fichier, copie et effacement de fichier, mini-jeux : comme avant (125 `2 ms 0` = attente normale hors niveau)

Cache d'animations (`coop_anim.cpp`, ROM perf : 54/57/115/116, 67)
- [test] Yoshi : attendre, marcher, courir en boucle : plus de 67 pour `Y_wait`/`Y_walk`/`Y_run`
- [test] Gros niveaux et château : pas d'échec d'allocation ; 116 (2ᵉ champ) > 0 si le tas est serré
- [test] Arrivée de l'autre (perso différent) : ses wait/walk/run préchargés, pic de spawn plus petit (100-103)

Alarme de désynchro et arrivée en cours de niveau (codes 20, 140-147)
- [test] Longue session dans BoB : plus de 20 causé par les voix ou les œufs ; si 20 : `tools/coopdump.py test/user/log` nomme l'objet
- [test] Arrivée après des pièces lâchées (ennemis, blocs) : mêmes pièces chez les deux (145 `pièces boulets*100+bombes créées*1000+laissées`)
- [test] Arrivée près d'un lanceur de boulets et de bombes à eau : plus de boulet ni de bombe d'un seul côté (145)
- [test] Fin du transfert : 146/147 listent les objets d'un seul côté
- [test] Plates-formes mobiles, piliers de JRB, blocs poussés, interrupteurs « ! » : mêmes états après l'arrivée
- [non fait] Bullet Bills, livres volants : pas alignés à l'arrivée

Musique et sons de l'autre (`coop_music.cpp`)
- [test] L'autre change de casquette pendant ma musique de bonus (ailes, métal, invisible) : ma musique continue
- [test] L'autre prend une étoile, un champignon géant, un tuyau, débloque une porte à étoiles : pas de jingle chez moi
- [test] L'autre a peu de vie sous l'eau : pas d'alarme chez moi ; volume de la musique inchangé quand il rend une casquette
- [test] L'autre s'endort : ma caméra ne zoome pas

Tête (`coop_head.cpp`)
- [ok] (capture) Vue première personne (R) de l'autre : sa tête suit chez moi
- [test] Dialogue : la tête de celui qui parle s'incline vers son interlocuteur chez les deux

Icône réseau (`coop_net.cpp`, code 121)
- [ok] (capture) En jeu : icône en bas à gauche de l'écran du haut, 3 barres
- [test] Barres qui baissent (éloigner les consoles, figer une instance), remontent une à une ; icône vide qui clignote si le lien est perdu
- [test] Fin de niveau : le message « Congratulations » est intact (tuiles rendues)
- [test] Invité sur « LOADING GAME DATA... » : icône au niveau radio ; lobby : plus toujours 0 barre

Portes (`coop_door.cpp`, `coop_door_step`, code 73)
- [ok] (capture) Porte à clé ouverte par l'autre : s'ouvre chez moi
- [test] Porte à étoiles : compte les étoiles de celui qui entre
- [test] L'autre passe une porte avant que ma console l'ait rattrapé : il la passe en retard, porte au bon moment (73 6)
- [test] Grande porte à étoiles (STAR_GATE) ouverte par l'autre : déblocage et ouverture chez moi (73 14 puis 11, 12) ; codé, pas encore testé ni capturé

États après une arrivée
- [test] Partir puis revenir pendant que l'autre dort ou pend à un rebord : bonne pose et bonne frame (31) ; à vérifier en jeu, une capture ne le prouve pas

Release
- [test] ROM release (`COOP_LOG 0`) : aucune ligne `COOP` dans le log, tout marche
- [test] Une console en 1.1 et l'autre en 1.0 : ne se voient pas (GGID `0x64C2`)
- [non fait] Rien de la dernière passe n'est vérifié sur vraie DS

## Connu, pas encore fait
- [non fait] Goombas / Boos porteurs de casquette : égalité de distance peut différer
- [non fait] Deux joueurs avec le même perso : leurs voix se coupent l'une l'autre
- [non fait] Château et quelques niveaux : seule une partie des voix de l'autre (manque de mémoire son)
- [non fait] Animations d'attente du lobby : celles de Yoshi sur le corps du perso
- [non fait] Grand lapin (sauvegarde 8 lapins), interrupteur de casquette, étoiles à message : réponse lue chez l'autre console aussi
- [test] Boss : pas de session qui démarre pendant un combat (musique de boss), Whomps qui suivent les deux joueurs, boîte de dialogue et caméra d'intro vues pareil des deux côtés (Roi Whomp, Big Boo, Bowser), égalité de distance tranchée par aid
- [non fait] Big Boo : retour à la maison (IsAreaShowing) et timing des sons secrets encore locaux
- [test] Plateformes mobiles, piliers de JRB, blocs poussés, interrupteurs « ! » : la synchro d'arrivée 1.1 devrait les aligner (voir plus haut)
- [non fait] Dialogues PNJ : seulement Bob-omb copain, Roi Bob-omb, Toad, pancartes et panneaux muraux ; rien de forcé au-delà de 8 images de dialogue
- [non fait] « Saved » s'affiche avant l'écriture sur la carte : éteindre dans les 0,5-2 s perd cette sauvegarde (l'ancienne reste valable)
- [non fait] Délai d'entrée adaptatif pas fait ; `COOP_WM_RETRY` codé mais désactivé
- [non fait] Champignon géant, icône bombe de la minimap (absents de la feuille VS ; la clé du château est copiée depuis la 1.1)
- [non fait] Clés de Bowser (probable sortie de niveau chez les deux)
- [non fait] Si un Yoshi avale quelque chose dans les 0,1 s du début de session, l'œuf peut différer

## Nettoyage final
- Retirés : niveau de test (COOP_TEST_LEVEL → départ normal du fichier), déblocages de test, maintien forcé de l'autre dans la bouche de Yoshi, log 86.
- Profil (logs 14-16) derrière COOP_PROF (0). Journal derrière COOP_LOG : 1 = build de test, 0 = release (−2,2 Ko, plus d'écriture au port debug).
- Mesuré : 30 fps stables (moyenne 17506 ticks/frame pour 17476 visés, pire 17778, 0 frame lente), coop_tick ≈ 0,6 % d'une frame.

- Retirés aussi : appuis automatiques (rôle ROM), détecteur de plantage/VBlank (seulement avec COOP_LOG), bloc START simulé.
- [test] Nouvelle sauvegarde en co-op (2, 3, 4 joueurs) : l'intro du jeu seul (lettre « Dear Mario », Lakitu, Mario/Luigi/Wario, rebond de Luigi sur Wario), un Yoshi endormi par joueur sur le toit (sa couleur, même rangée partout), pas d'icône co-op ni de flèche ni d'icône de lien pendant la cinématique ; réveil au jardin écartés, contrôle en même temps
- [test] Ombres du toit (nouvelle sauvegarde, build release) : 2J et 4J, une ombre sous chaque Yoshi endormi, plus aucune au milieu (place solo) ; vérifié à la caméra du jeu et à la caméra libre (dsfreecam, rendu avec et sans les polygones d'ombre)
- [test] Sauvegarde existante : pas d'intro, joueurs écartés ; build debug (COOP_START_LEVEL) : pas d'intro
- [test] Join pendant l'intro de l'hôte (3J, 4J) : l'invité attend au lobby, pas sur le toit, puis arrive en contrôle sans intro
- [test] Loader simulé (LAB_LOADER=1, tools/loader_check.py) : sweep 2J et 4J niveaux 1-12, motif intact, pas de log 191 ; sans loader, le tas ExHeap existe toujours (#32, #20)
- [test] "YOU ARE" vers le niveau (2J, hôte et invité, fichier existant et nouveau fichier) : blanc continu du fondu du lobby au fondu d'entrée du niveau, aucune image noire ni image du niveau avant son fondu (vidéo du lab, LAB_IOLOG=1 : run/io_N.tsv)
- [test] Pièces (#25, coins25.py du tri) : 3J à BoB, 2 pièces chacun (6), P3 part puis revient : 6 partout ; 2J : 4 puis 4
- [test] Lapin du jardin (#29) : nouveau fichier, 2J, P1 (Yoshi) mange le lapin : chez P2 la musique du lapin s'arrête (log 288) ; P2 parle ensuite au lapin : la boîte s'ouvre, pas de gel ; g_sub_sound_id à -1 sur les deux à la fin
- [test] BBH étoile 1 (#30) : 2J, chacun bat des Boos (3 + 2) : chaque Boo battu disparaît sur les deux consoles, le Big Boo apparaît sur les deux après le 5e (pas rejoué au lab : viser les Boos par script n'a pas marché)
- [test] Couleur des lapins (#37) : 2J, P1 au sous-sol, P2 arrive après : chez P2 le lapin transféré est recalé (log 289 base 3954 → 3944), même couleur sur les deux
- [test] Lapins de chaque perso joué : 2J (Mario + Luigi) et 4J (M, L, W, Y) : mêmes lapins et mêmes couleurs sur toutes les consoles au jardin, à la cour, aux étages (B1, 1F, 2F) et à la salle de jeu, div 0 ; une console seule dans un autre niveau voit les lapins du perso de l'autre ; Mario et Wario frappent un lapin de Luigi : pas d'attrape, il ne fuit pas ; Luigi l'attrape : tenu par Luigi sur toutes les consoles, message et clé chez Luigi ; premier chargement après le démarrage : seulement les persos déjà connus (lapins des autres au chargement suivant)
- [test] Lapins, perso dans un autre niveau : 2J, Luigi (P2) dans Bataille Bob-omb sans avoir croisé Mario depuis son changement de perso, Mario entre au jardin puis au 2F : les lapins de Luigi y sont (4L, 6L ; 5L), visibles (l'état du pair, envoyé de partout : le record de lockstep n'est que celui de son niveau) ; un lapin qui attend son perso est dessiné (avant : drapeaux de caméra jamais rafraîchis, invisible)
- [test] Lapins superposés : aucun lapin de deux persos au même endroit (les plus proches à ~1300 unités : B1 5Y/4M, 2F 6M/5L, jardin 4L/4Y)
- [connu] Après une capture, la clé suit le joueur qui l'a (gel du talk différent) : ~4 unités d'écart entre consoles, réparé (div 4 parts objets créés) jusqu'à sa disparition ; aussi sur la base
- [test] Casquette d'un autre (#27) : Mario avec la casquette de Luigi (create_param 1 au lab) : casquette verte sur la minimap, l'icône de vies garde la casquette rouge de Mario (comme en solo) ; celle de Wario : jaune sur la minimap ; la tête garde ses couleurs
- [test] Perso non débloqué (#36) : fichier A de l'hôte mis en Wario (non débloqué) avant START : l'hôte part en Yoshi (log 290 2 9) ; départ normal : P1 Yoshi, P2 Mario, pas de log 290
- [test] DDD (#31) : 2J à l'entrée 0, personne n'est aspiré ; P1 posé sur le tourbillon (place_sync) : P1 meurt seul, P2 reste ; puis P2 posé dessus : P2 aspiré et meurt
- Déverrouillage de test des portes et des persos retiré (portes et persos selon la sauvegarde, comme le jeu de base)

## Release 1.3.6 : liste de contrôle
- [ok] Chaque correctif rejoué au lab sur son build : #25 (3J 6/6/6, 2J 4/4/4), #29 (log 288, pas de gel), #37 (log 289), #27 (casquettes verte et jaune), #36 (log 290 2 9), #31, #32/#20 (LAB_LOADER=1, 2J et 4J, niveaux 1-12)
- [test] #30 : seulement dans le code (le script du lab ne vise pas les Boos), à vérifier en jeu à 2
- [ok] « YOU ARE » vers le niveau : blanc continu (journal des registres LAB_IOLOG=1), fichier existant et nouveau fichier, hôte et invité
- [ok] Intro d'une nouvelle sauvegarde 2J, 3J, 4J, vérifiée par rapport au jeu seul (par l'user)
- [ok] Écran de plantage au démarrage, logo Nintendo, écran titre, menus, en session (cmd 8 du lab, build de test)
- [ok] Build debug final (ysh5-d : tous les correctifs, les lapins de chaque perso joué, les ombres du toit) : samestate 2J et 4J PASS (château 1F, 0 image d'écart), sweeps 2J et 4J niveaux 1-12 : 30 i/s, div 0
- [ok] Build release en français (LANG_FW=2, r136b, SHA-1 6d3a5c31) : deux consoles s'apparient en v1.3.6 et jouent
- [ok] Patch : xdelta3 -e -9 -S none (Rom Patcher JS), réappliqué sur la ROM EU : SHA-1 6d3a5c31e67ba5aa983cc6532d99799e1fa4907a
- [non fait] Rien de 1.3.6 vérifié sur vraie DS ni sur nds-bootstrap réel (#32, #20 : loader simulé au lab)

## Release 1.3.7 : liste de contrôle
- [ok] Chaque correctif rejoué au lab sur le cas de son issue, 2J et 4J : casquette perdue (Klepto, Ukiki, le vent, le Toad, la sauvegarde d'un invité, le salon), #41, #39/#42, #44, #40, #28, #43, les vies après « continuer seul » (un invité part, ou les trois à 4)
- [ok] Build debug final (d137f, cf8c9969) : sweeps 2J et 4J niveaux 1-40 et wsweep L7 : 30 i/s ; mêmes cas connus que la base : L28 « wait » à 4, L7 #0 DIV 2 (même signature sur la base, sw28/base)
- [ok] 4J en français (d137f) : 1-27 et 29-40 OK ; L28 (Course Arc-en-ciel) « wait » ou, 2 fois sur 4, plus de mémoire (log 191 : 8604 octets, tas racine à 32 octets libres). Build lean137 (COOP_DEBUG 1, COOP_LOG 0, COOP_STATS 0 : SDK_MAIN_ARENA_LO 0x021880A0, la release 0x021873C0, la debug 0x0218E040) : L28 OK 4 fois sur 4, session formée, 30 i/s
- [ok] Build release en français (LAB_LANG=2, r137f, SHA-1 da0c1760) : 2J et 4J s'apparient, jouent au jardin (bot du lab), mêmes positions sur chaque console. Trouvé avant : écran blanc après YOU ARE en français (log 191, 257 Ko d'un bloc pour le menu principal, les fichiers du salon encore là), corrigé en 90073ab
- [ok] Une v1.3.6 (release) qui rejoint une v1.3.7 : VERSION MISMATCH (LAB_ROM2)
- [ok] Patch : xdelta3 -e -9 -S none, réappliqué sur la ROM EU : SHA-1 da0c17605c12db41957b2a8fd45ae1d208244f49
- [connu, 1.3.8] Après « Practice alone » au salon ou « continuer seul » : un invité qui fait JOIN reste sur LOADING GAME DATA (la radio de l'hôte est coupée)
- [non fait] Rien de 1.3.7 vérifié sur vraie DS

## Release 1.3.8 : liste de contrôle
- [ok] Chaque correctif rejoué au lab sur le cas de son issue, 2J et 4J : #46, #48, #47 (le perso), #37 (v1.3.7 à 3J et 4J), le gel de l'hôte (un invité qui a sauvegardé s'éteint), la mémoire des portes (même tas sur 4 allers-retours au château)
- [ok] Salles : 1 à 5 hôtes (lettres, barre de défilement), arrivées une à une jusqu'à 4/4, salle pleine, hôte qui quitte, invité qui part, rejoindre pendant l'ouverture, RETOUR et CONTINUER de l'hôte avec 0 à 3 invités
- [ok] Trouvé : HOST ou JOIN, BACK, puis le titre laissé 30 à 90 s : arrêt mémoire (coop_anim_heap_alloc). Le titre sur le visage de Yoshi, sa scène suivante trouve le tas racine coupé (plus grand bloc 265 Ko au lieu de 440, même total 651 Ko). Sur ab4fbb8 (lean EN et FR, release FR ; hôte et invité) et ff5d202 : pas lié au titre des salles ; chemin nouveau en 1.3.8 (en 1.3.7, B ne quitte pas LOADING GAME DATA). Corrigé en 07d20d7 (visage de Mario dès que la coop a tourné, comme après un soft reset) : plus aucun plantage sur 180 s (EN et FR, lean et release, hôte et invité, et la ROM release finale en FR) ; CONNECTION LOST puis A (e04fa6b) sans régression
- [ok] Build lean final (finlean 979a5362 : COOP_DEBUG 1, COOP_LOG 0, COOP_STATS 0) : sweeps 2J et 4J niveaux 1-40 (warp, joueurs immobiles) : 40/40 et 40/40, 30 i/s, 0 plantage. Tas racine par niveau = ab4fbb8 (a0lean, sw2-a0/sw4-a0) au Ko près en 2J ; en 4J, les niveaux au plus bas (L12, L17) rejoués sur les deux builds : identiques au Ko (l'écart du sweep vient de l'instant de mesure). SDK_MAIN_ARENA_LO : release 0x02188060 sur les deux, lean 0x02188CC0 (32 octets d'alignement)
- [ok] Build release en français (LAB_LANG=2, finrel, SHA-1 e74e2f80) : 2J et 4J s'apparient, jouent au jardin (bot du lab), mêmes positions sur chaque console
- [ok] Une v1.3.7 invitée d'une v1.3.8, et une v1.3.8 invitée d'une v1.3.7 (LAB_ROM2, LAB_ROM1) : VERSION MISMATCH
- [ok] Patch : xdelta3 -e -9 -S none, réappliqué sur la ROM EU : SHA-1 e74e2f8065bd6666cbabe056c69ac81381b4e4d9
- [1.3.9] Le titre LOOKING FOR A GROUP... seulement au-dessus d'une liste avec une salle (idée de RedRobocon) : branche locale rooms-title-1.3.9 (f12b2758), pas dans la 1.3.8
- [non fait] Rien de 1.3.8 vérifié sur vraie DS

## Release
- Builder avec `#define COOP_LOG 0` (include/coop.h).
- Passer `COOP_PROTO` (include/coop.h) au numéro de la version (0x0138 pour la 1.3.8) : c'est la version affichée sur l'écran de plantage, celle de son code (tools/crash_decode.py) et de la table des noms, et le GGID (pas d'appariement entre versions).
- Patch : `xdelta3 -e -9 -S none -s <ROM EU> release.nds "dist/Super Mario 64 DS - Co-op Edition (Europe) (En,Fr,De,Es,It).xdelta"` (ROM EU sha1 1367529f2cb23e76ef295cb1727333ae8f0a6cd7).
- Les deux consoles doivent avoir exactement la même version (le paquet et le blob ont changé de format ; 1.1 : GGID `0x64C2`, ne s'appaire pas avec la 1.0).
- Distribuer un patch (xdelta / BPS) à appliquer sur sa propre ROM, pas la ROM.
- Avant : passer toute cette liste, vérifier une partie complète à deux (château → une course → Bowser).
