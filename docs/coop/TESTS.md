# SM64DS co-op — tests

Légende : ✅ validé en jeu · 🧪 à tester · ⏳ en cours · ❌ connu, pas encore fait.
Les codes `COOP xx` sont dans `test/user/log` (format `COOP aid t code a b c`).

## Validé
- ✅ Synchro lockstep de base (inputs, pause, corrections du joueur distant)
- ✅ Niveaux indépendants, sauvegarde partagée (étoiles prises dans deux niveaux différents : les deux sur la sauvegarde)
- ✅ Session qui démarre en plein niveau, sans fondu ni rechargement
- ✅ Objets disparus partagés : pièces, pièces rouges, 1-up, ennemis tués, boîtes (au join et pendant la session)
- ✅ Palette rouge des œufs du Yoshi rouge
- ✅ Œuf derrière le Yoshi à l'arrivée de l'autre (code 61)
- ✅ Étoile de château (Peach) : message de sauvegarde seulement chez celui qui la prend
- ✅ Tremblements de caméra partagés dans le même niveau (sauf ground pound, voir plus bas)

## À tester (dernière ROM)
- 🧪 Éclats rouges quand un œuf du Yoshi rouge éclate (jeté, contre un mur, tenu)
- 🧪 Étoile de course prise par l'autre : seul lui danse et sort, l'autre continue (codes 51/52)
- 🧪 Rendu OpenGL : `COOP_GL=1 tools/coopplay.sh` (fluidité ; `COOP_GL=0` pour revenir au logiciel)

## Étoiles à passer (Bob-omb Battlefield d'abord)
- 🧪 Étoile 1 — Roi Bob-omb : un joueur se bat, l'autre arrive pendant le combat
- 🧪 Étoile 2 — course contre Koopa le Rapide : la réponse « oui » part avec l'entrée, la course démarre chez les deux (log 81 x 2 1)
- 🧪 8 pièces rouges partagées entre les deux : l'étoile apparaît-elle, chez qui, à combien ?
- 🧪 Étoile des 100 pièces : à quel total ?
- 🧪 Une mission à étoiles d'argent
- 🧪 Clé de Bowser (Bowser des Ténèbres) : l'autre quitte-t-il le niveau aussi ?
- 🧪 Une étoile avec message « sauvegarder ? » dans un niveau secret

## Situations à passer
- 🧪 Un joueur perd une vie pendant que l'autre reste : la session redémarre à son retour
- 🧪 Sortir puis revenir dans le niveau de l'autre : il réapparaît à sa vraie place
- 🧪 Arriver pendant que l'autre est en pause ou dans un dialogue : la session démarre quand il a fini
- 🧪 Portes de personnage : modèle et icône de minimap de l'autre joueur

## À tester (cette passe)
- 🧪 Minimap : vrai Yoshi avec casquette = icône Yoshi-casquette ; vrai Mario/Luigi/Wario (après la porte) = vraie icône de minimap de l'histoire ; l'autre joueur = même icône en petit (code 62 : `slot, perso*10+casquette, têtes chargées`)
- 🧪 Santé : l'autre joueur arrive avec sa propre santé (code 70), puis suit celle de sa console après ~5 s d'écart stable (code 71)
- 🧪 Mort de l'autre joueur pendant la session : ma console ne recommence plus le niveau (code 72)
- 🧪 Positions : moins de dérive du joueur distant (vitesses corrigées ; code 50 = mode marionnette quand son état ne peut pas être reproduit)
- 🧪 Ground pound de l'autre : ma caméra tremble aussi
- 🧪 Poteaux de BoB enfoncés 1, 2, 3 fois puis l'autre arrive : mêmes hauteurs chez lui (code 64) ; Chomp libéré : grille cassée et Chomp parti chez l'arrivant
- 🧪 Compteurs : pièce d'un ennemi désynchronisé, plus d'écart durable (code 63)

## À tester (passe portes / étoiles)
- 🧪 Portes simples : l'autre passe une porte, même position chez les deux à la sortie (code 73 : 1 ouverte, 2 finie, 3 lâchée)
- 🧪 Deux étoiles différentes dans la même course : pas de second joueur, pas de session, objets non partagés
- 🧪 Pancartes enfoncées (1 ou 2 ground pounds) puis l'autre arrive : même hauteur chez lui
- 🧪 Minimap : perso avec la casquette d'un autre (Mario-casquette Luigi, etc.) = vraie icône de l'histoire, en grand et en petit
- 🧪 « Touch to start » → « YOU ARE » direct (pas de « One moment please », pas de fondu) ; mêmes modèles texturés en haut, main levée + flèche seulement à ce moment ; grosse tête de la sélection d'étoile en bas ; host et guest

## À tester (passe lobby / château)
- 🧪 Tout à la main (plus d'appuis auto) : START aux titres, host/fichier ou Join, « Touch to start » par l'host
- 🧪 Lobby : arrivée du joueur 2 vue en même temps des deux côtés ; « Touch to start » bloqué tant que tous ne sont pas en attente
- 🧪 Lobby guest : nom de l'host en ligne 1 dès l'arrivée (plus son propre nom d'abord)
- 🧪 Étoiles argentées portées (Jango, chaîne du Chomp) prises avant l'arrivée de l'autre : disparues chez lui (codes 68/69)
- 🧪 Portes de personnage : s'ouvrent, animation de passage, même chose chez l'autre (code 73, un seul 56 par échange)
- 🧪 Yoshi → Mario → Yoshi → Mario (et Luigi, Wario) : plus de texture bruitée
- 🧪 Placard des mini-jeux / lapin à clé utilisé par l'autre : moi je reste en jeu (code 81)
- 🧪 Voix de l'autre joueur (persos différents) : sauts, coups, Yoshi ; code 84 = fichiers chargés et mémoire libre

## À tester (passe portes / casquettes / menu)
- 🧪 Minimap : petite icône de l'autre avec la casquette d'un autre = plus de bord de l'ancienne casquette (deux calques alignés)
- 🧪 Casquettes au sol : toutes visibles chez les deux (et sur la minimap) ; on ne prend pas la sienne ; prise par l'un = disparue chez l'autre
- 🧪 Porte à étoiles / à clé ouverte par l'autre : son animation de déblocage chez moi (code 73 valeur 4)
- 🧪 L'autre dans une autre salle : toujours dessiné
- 🧪 Menu principal : gauche/droite ne vont plus que sur HOST/JOIN
- 🧪 Étoile qui sort (porte à étoiles), clé (porte à clé), étoile brandie quand l'autre prend une étoile : visibles chez moi (code 73 valeur 5 = déblocage forcé)
- 🧪 Porte débloquée par l'un puis passée par l'autre : pas de second déblocage
- 🧪 YOU ARE : voix du perso (celle de la sortie de sa porte) au lieu de Yoshi ; flèche du guest reste sur son perso jusqu'au fondu
- 🧪 Casquettes au sol : log 85 (crochet posé)

## Connu, pas encore fait
- ❌ Goombas / Boos porteurs de casquette : égalité de distance peut différer
- ❌ Deux joueurs avec le même perso : leurs voix se coupent l'une l'autre
- ❌ Château et quelques niveaux : seule une partie des voix de l'autre (manque de mémoire son)
- ❌ Animations d'attente du lobby : celles de Yoshi sur le corps du perso
- ❌ Grand lapin (sauvegarde 8 lapins), interrupteur de casquette, étoiles à message : réponse lue chez l'autre console aussi
- 🧪 Boss : pas de session qui démarre pendant un combat (musique de boss), Whomps qui suivent les deux joueurs, boîte de dialogue et caméra d'intro vues pareil des deux côtés (Roi Whomp, Big Boo, Bowser), égalité de distance tranchée par aid
- ❌ Big Boo : retour à la maison (IsAreaShowing) et timing des sons secrets encore locaux
- ❌ Portes à étoiles, à clé, de personnage : toujours locales (l'autre passe en marionnette)
- ❌ Plateformes mobiles, piliers de JRB, blocs poussés : état non recopié à l'arrivée
- ❌ Interrupteurs « ! » / étoile : l'interrupteur reste levé chez l'arrivant (le drapeau, lui, est partagé)
- ❌ Clé, champignon géant, icônes clé/bombe de la minimap (absentes de la feuille VS)
- ❌ Clés de Bowser (probable sortie de niveau chez les deux)
- ❌ Si un Yoshi avale quelque chose dans les 0,1 s du début de session, l'œuf peut différer

## Nettoyage final
- Retirés : niveau de test (COOP_TEST_LEVEL → départ normal du fichier), déblocages de test, maintien forcé de l'autre dans la bouche de Yoshi, log 86.
- Profil (logs 14-16) derrière COOP_PROF (0). Journal derrière COOP_LOG : 1 = build de test, 0 = release (−2,2 Ko, plus d'écriture au port debug).
- Mesuré : 30 fps stables (moyenne 17506 ticks/frame pour 17476 visés, pire 17778, 0 frame lente), Coop_Tick ≈ 0,6 % d'une frame.

- Retirés aussi : appuis automatiques (rôle ROM), détecteur de plantage/VBlank (seulement avec COOP_LOG), bloc START simulé.
- 🧪 Nouvelle sauvegarde en co-op : pas d'intro (lettre « Dear Mario », Lakitu), joueurs écartés de 300 unités au jardin
- Déverrouillage de test des portes et des persos retiré (portes et persos selon la sauvegarde, comme le jeu de base)

## Release
- Builder avec `#define COOP_LOG 0` (include/coop.h).
- Patch : `xdelta3 -e -9 -s <ROM EU> release.nds "dist/Super Mario 64 DS - Co-op Edition (Europe) (En,Fr,De,Es,It).xdelta"` (ROM EU sha1 1367529f2cb23e76ef295cb1727333ae8f0a6cd7).
- Les deux consoles doivent avoir exactement la même version (le paquet et le blob ont changé de format).
- Distribuer un patch (xdelta / BPS) à appliquer sur sa propre ROM, pas la ROM.
- Avant : passer toute cette liste, vérifier une partie complète à deux (château → une course → Bowser).
