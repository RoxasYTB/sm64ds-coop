# Super Mario 64 DS - Co-op Edition

Play the whole Super Mario 64 DS adventure with friends: two to four DS
consoles, one castle, one save file. Each player keeps their own character, and
stars, doors, caps and items are shared between every console over local
wireless.

This co-op edition is one more Super Mario 64 DS mod from the community around
the [SM64DS Modding Discord](https://discord.gg/xntXAtprnr), where you can share
your own mods and hacks, ask questions, report what you find in co-op and
follow what comes next. Videos about it are on
[the YouTube channel](https://www.youtube.com/@RoxasYTB); start with
[I Turned SUPER MARIO 64 DS Into a CO-OP Adventure!](https://youtu.be/_yII69C8Voo).

> This is a test build, so expect bugs. Please report them in the
> [issue tracker](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md): see
> [Report a bug](#report-a-bug) for what to write.

<p align="center"><img src="docs/screenshots/real-hardware-four-ds.jpg" width="360" alt="Four real consoles running the co-op: a DS Lite, a New 2DS XL, an original DS and a DSi, four Yoshis on the castle grounds"> <img src="docs/screenshots/real-hardware-playing.jpg" width="360" alt="The same four consoles, a player pressing the buttons of the original DS"></p>

*On real hardware: four different consoles, a DS Lite, a New 2DS XL, an original DS
and a DSi, in the same game. From a video by Madelaine (@madelaine_ on the Discord).*

<p align="center"><img src="docs/screenshots/four-players.png" width="720" alt="Four players on the castle grounds, the top screen of each of the four consoles"></p>

## What it does

One host and up to three guests play on the host's save file. Players in the
same level and star play it together; the others play their own level, and
anyone can join them at any time. Each player picks a character through the
character doors: one Mario, one Luigi, one Wario, and any number of Yoshis,
one colour per console. Stars, coins, doors, caps, signposts and the
minigames are kept in step between every console, and the other players are
drawn live, with their animations, voice and cap, and their heads on the
bottom-screen map.

## What's new in 1.3.9

With no room nearby, JOIN now shows only its title, LOOKING FOR A GROUP...,
until a host opens one. Fixes for a white screen in Hazy Maze Cave and
Rainbow Ride on some loaders (#51), coins counted twice (#52), Wet-Dry
World's water (#53), two players with the same character (#54, #55), the
characters in the host's lobby after a Save & Quit (#56) and a crash when the
connection drops while a Yoshi holds another player (#58). **1.3.9 does not
pair with 1.3.8 or older.** See the
[1.3.9 changelog](docs/coop/CHANGELOG-1.3.9.md); every version has its notes
on the [Releases](../../releases) page and its changelog in
[`docs/coop/`](docs/coop).

## Get it

1. Dump your own cartridge. No ROM is provided here, and none will be:
   don't ask for one, and don't post links to ROMs in the issues. Dump your
   own cartridge, for example with a modded 3DS or DSi.
2. Europe only. It must be Super Mario 64 DS (Europe) (En,Fr,De,Es,It),
   game code `ASMP` on the cartridge label, with this SHA-1:
   `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`.
   Any other version (USA, Japan...) or a trimmed dump will not work, and can
   crash anywhere. Rom Patcher JS (below) shows your file's SHA-1.
3. Download the `.xdelta` from the
   [Latest release](../../releases/latest), under *Assets*. Its name carries
   the version, for example
   `Super.Mario.64.DS.-.Co-op.Edition.v1.3.9.Europe.En.Fr.De.Es.It.xdelta`.
   It is not the game, only the list of changes to make to your dump.
4. Apply it with an xdelta tool, for example
   [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/) in a browser
   (ROM file, Patch file, Apply patch), or:
   ```
   xdelta3 -d -s "<your original EU dump>.nds" "<the .xdelta you downloaded>" "sm64ds-coop.nds"
   ```
5. Check the result. Each release's notes give the SHA-1 of the patched
   ROM. For v1.3.9: `d40a4b05f8e38092bd3d50bb4670610602368031`.
6. Give the patched ROM a short name and keep it (for example
   `sm64ds-coop.nds`). Your save is stored under that name (see
   [Saves](#saves)).

To update, patch your original EU dump again (never an already patched ROM)
on every console: versions often do not pair with each other (1.3.9 does not
pair with 1.3.8 or older). Keep the same file name, in the same folder, so
the emulator finds your save again, and keep a copy of your `.sav` files
first.

## Play

Every player needs the same patched ROM: one DS each with its own flashcart,
or one melonDS window each.

### On one PC, with melonDS

1. Use melonDS 1.1 or newer, from the
   [official site](https://melonds.kuribo64.net/) (1.1 is the version the
   co-op is tested with).
2. Open the patched ROM with *File > Open ROM...*.
3. For each extra player, choose *System > Multiplayer > Launch new
   instance* (up to four windows), and open the same patched ROM in each new
   window.
4. **Do not start melonDS twice as two separate programs.** The windows only
   see each other's local wireless when they come from *Launch new instance*.
5. The keyboard only controls the window you clicked last. For several
   players, plug in controllers and, in each window, pick a different one in
   *Config > Input and hotkeys*, *Joystick* list.
6. If every window stops when you click another one, untick *Pause emulation
   when window is not in focus* in *Config > Interface settings*: the consoles
   wait for each other, so one paused window stops everyone.

On several PCs (LAN): on one PC choose *System > Multiplayer > Host LAN
game*, on the others *System > Multiplayer > Join LAN game*, with the same
patched ROM on every PC. On real DS consoles, each DS needs its own flashcart
with the same patched ROM (Download Play is not used).

### Host and join

1. Host: in the main menu, choose HOST, then the save file everyone will
   play on. The host waits in its lobby (*WAITING FOR FRIENDS...*), and its
   room shows at once on every console nearby, with the first free letter
   (A, B...). The guests walk in. CONTINUE (A) starts the game with whoever
   is there, alone or not; BACK (B) closes the room.
2. Guests (up to three): choose JOIN. *LOOKING FOR A GROUP...* lists every
   room nearby: its letter, the host's name, its players and how many play
   (2/4). The top screen shows the players of the room you point at. Pick
   one with A. A full room (4/4) cannot be joined.
3. *JOINING...* while the guest gets the host's save, then its character
   walks in and *YOU ARE* shows who it plays. A game already started can be
   joined too: the guest arrives in the castle grounds. Guests play on the
   host's save, not on their own.

<table>
<tr>
<td width="33%"><img src="docs/screenshots/title-host-join.png" alt="Title screen with HOST and JOIN"></td>
<td width="33%"><img src="docs/screenshots/host-lobby.png" alt="The host's lobby: WAITING FOR FRIENDS..., two players, BACK and CONTINUE"></td>
<td width="33%"><img src="docs/screenshots/rooms-list.png" alt="JOIN: LOOKING FOR A GROUP..., room A, 2/4"></td>
</tr>
<tr>
<td><b>1. Title screen.</b> The solo Adventure button is replaced by <b>HOST</b> and <b>JOIN</b>.</td>
<td><b>2. The host's lobby.</b> The players in the room, BACK and CONTINUE.</td>
<td><b>3. JOIN.</b> Room A: the host's name, its players' characters and 2/4. The top screen shows them.</td>
</tr>
<tr>
<td><img src="docs/screenshots/rooms-empty.png" alt="JOIN with no room nearby: only the title, LOOKING FOR A GROUP..., over an empty list"></td>
<td><img src="docs/screenshots/rooms-joining.png" alt="JOINING..."></td>
<td><img src="docs/screenshots/you-are.png" alt="YOU ARE screen"></td>
</tr>
<tr>
<td><b>No room yet.</b> Only the title, <i>LOOKING FOR A GROUP...</i>, until a host opens a room.</td>
<td><b>JOINING...</b> The guest gets the host's save while its character walks in.</td>
<td><b>"YOU ARE".</b> The arrow points at the guest's own player; then the game starts.</td>
</tr>
</table>

Every console must run exactly the same version of the patch. If JOIN never
finds the host, check that first, then (in melonDS) that every window came
from *Launch new instance*.

If a guest leaves, the others play on (the host too, alone or not) and the
room is open again for the next one. If the host quits, its guests get
*CONNECTION LOST*: A takes them back to the title, to JOIN another room or
HOST. A DS game cannot pass the host role to another console.

### Saves

- The host's save file is the one everyone plays; it is sent to the guests
  when they join and only the host's console writes it. A guest's own save
  files are never touched.
- melonDS writes the save next to the ROM, under the ROM's name:
  `sm64ds-coop.sav` for the first window, then `sm64ds-coop.sav.2`,
  `.sav.3`, `.sav.4` for the windows from *Launch new instance*. That is why
  the patched ROM must keep the same name after an update: a new name starts
  with no save. (A save folder set in melonDS's *Path settings* is used
  instead of the ROM's folder.)
- On a flashcart, the save is usually a `.sav` named after the ROM, so keep
  the name there too.
- When the game says *Saved*, wait about 2 seconds before turning the console
  off, or that last save can be lost (the previous one stays valid).

## Screenshots

<table>
<tr>
<td width="50%"><img src="docs/screenshots/four-bob.png" alt="Four players by the cannon in Bob-omb Battlefield, the top screen of each of the four consoles"></td>
<td width="50%"><img src="docs/screenshots/four-aquarium.png" alt="Four players swimming in the Secret Aquarium, both screens of each console, each map showing its own player"></td>
</tr>
<tr>
<td><b>Four players, four consoles.</b> Mario and three Yoshis in Bob-omb Battlefield, each console with its own camera.</td>
<td><b>Each player has their own map.</b> In the Secret Aquarium each console's bottom screen shows its own player, in that player's colour.</td>
</tr>
<tr>
<td><img src="docs/screenshots/castle-different-rooms.png" alt="Each player in a different castle room"></td>
<td><img src="docs/screenshots/cannon.png" alt="The green Yoshi aiming from a cannon in Whomp's Fortress on its console, its cannon seen out of the ground next to the red Yoshi on the other console"></td>
</tr>
<tr>
<td><b>Free to split up.</b> Mario by the character doors, Luigi in another hall; each map still shows where the other one is.</td>
<td><b>A cannon seen from outside.</b> The green Yoshi aims (left); on the red Yoshi's console the cannon points the same way.</td>
</tr>
</table>

## Real hardware

The co-op runs on real DS consoles, also between different models: games
of 2 and 3 have been played on a New 2DS XL, an original DS and a DS Lite
(thanks to Madelaine, madelaine_ on the [Discord](https://discord.gg/xntXAtprnr)),
and [CodeThokk](https://github.com/CodeThokk) and others reported bugs found
on real consoles, with photos. 4 real consoles together are less tested. The
frame rates in the release notes come from the Coop Lab (four emulated
consoles at a DS Lite's own timing). Reports from real hardware are very
welcome.

## Report a bug

Open a [new issue](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md),
one bug per issue, titled with what happens and where. The template asks
for:

1. The version of the co-op (v1.3.9...) and that the ROM is the Europe
   one (SHA-1 `1367529f...6cd7` before patching).
2. Where it runs: emulator and its version (melonDS 1.1...) and how the
   players were started (*Launch new instance*, several PCs), or real DS
   (which models, which flashcarts).
3. How many players, and which characters.
4. Where and how to make it happen again (level, star, what each player was
   doing), every time or sometimes, new save file or not.
5. What you see, and on which console: black or white screen, freeze, reset,
   melonDS closing; and what the other consoles show.
6. A video of every screen or window, even filmed with a phone: it helps
   the most.
7. If a console shows THE GAME CRASHED or THE GAME FROZE: a photo of both
   of its screens, and the CODE at the bottom typed in the issue.

What is still wrong: the [open issues](../../issues) and
[KNOWN-ISSUES.md](docs/coop/KNOWN-ISSUES.md). You can also ask on the
[Discord](https://discord.gg/xntXAtprnr).

## How it works

Each console runs the same game in lockstep: the players' inputs are
exchanged every frame, so every console plays the same world. How it is
done, and everything the co-op changes in the game:
[HOW-IT-WORKS.md](docs/coop/HOW-IT-WORKS.md).

## Build from source

This repository holds only the co-op's own files. The decompilation they build
on is a separate checkout, set up once by `./setup.sh`. The game's files come
from your own ROM (`./setup.sh --rom "<your EU dump>.nds" --mwccarm DIR --bin DIR`).
It needs the Metrowerks CodeWarrior for DS compiler (`mwccarm`), which is
proprietary and not included, plus `dsd`, Python 3 and Wine or wibo.
`./build.sh` copies the co-op's files into that checkout, builds there and
writes `build/sm64ds-mod.nds`. More in
[HOW-IT-WORKS.md](docs/coop/HOW-IT-WORKS.md#build-details).

## Credits

See [CREDITS.md](CREDITS.md).

## License

The original code here is under the MIT License (see [LICENSE](LICENSE), which
also carries the notice the third-party files require). It
grants no rights to any Nintendo material, none of which is included.

---

## En français

<p align="center"><img src="docs/screenshots/real-hardware-four-ds.jpg" width="480" alt="Quatre vraies consoles : une DS Lite, une New 2DS XL, une DS originale et une DSi, quatre Yoshis dans la cour du château"></p>

*Sur de vraies consoles : une DS Lite, une New 2DS XL, une DS originale et une DSi,
dans la même partie. Tiré d'une vidéo de Madelaine (@madelaine_ sur le Discord).*

Super Mario 64 DS en coopération de 2 à 4 joueurs : une console par
joueur, un château, une sauvegarde. Chacun garde son personnage ; étoiles,
portes, casquettes et objets sont partagés en Wi-Fi local. Vidéos sur
[la chaîne YouTube](https://www.youtube.com/@RoxasYTB), à commencer par
[celle de la coop](https://youtu.be/_yII69C8Voo).

### Installer

1. Dumpez votre propre cartouche (par exemple avec une 3DS ou une DSi
   moddée). Aucune ROM n'est fournie ici, et il n'y en aura jamais.
2. Version européenne uniquement : Super Mario 64 DS (Europe)
   (En,Fr,De,Es,It), code `ASMP` sur l'étiquette, SHA-1
   `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`. Une ROM américaine,
   japonaise ou tronquée ne marche pas et peut planter n'importe où.
3. Téléchargez le `.xdelta` de la [dernière version](../../releases/latest)
   (*Latest*, rubrique *Assets*) et appliquez-le à votre dump, par exemple
   avec [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/). Le SHA-1
   du résultat est dans les notes de chaque version (v1.3.9 :
   `d40a4b05f8e38092bd3d50bb4670610602368031`).
4. Donnez un nom court au fichier patché et gardez-le : la sauvegarde est
   rangée sous ce nom.

Mettre à jour : repatchez votre dump européen d'origine, jamais
l'ancienne ROM patchée, et ce sur toutes les consoles (la 1.3.9 ne
s'apparie pas avec la 1.3.8 ni les plus anciennes). Gardez le même nom de
fichier, dans le même dossier, pour retrouver vos sauvegardes.

### Jouer

- melonDS 1.1 ou plus récent : ouvrez la ROM patchée, puis pour chaque
  joueur en plus *System > Multiplayer > Launch new instance*, et ouvrez la
  même ROM dans chaque fenêtre. Ne lancez pas melonDS deux fois comme deux
  programmes séparés : les fenêtres ne se voient que si elles viennent de
  *Launch new instance*. Chaque fenêtre a sa sauvegarde à côté de la ROM :
  `nom.sav`, puis `nom.sav.2`, `.sav.3`, `.sav.4`.
- Plusieurs PC en réseau local : sur un PC, *System > Multiplayer > Host
  LAN game*, sur les autres *System > Multiplayer > Join LAN game*, avec la
  même ROM patchée partout.
- Vraies consoles : une carte flash par DS, avec la même ROM patchée (pas
  de Téléchargement DS), même entre modèles différents.
- L'hôte choisit HÉBERGER puis la sauvegarde : il attend dans son salon, et
  sa salle apparaît sur toutes les consoles proches. Les invités (jusqu'à
  trois) choisissent REJOINDRE, puis une salle dans la liste avec A.
  L'hôte lance la partie avec CONTINUER, seul ou non ; RETOUR ferme la
  salle. On peut aussi rejoindre une partie déjà lancée : on arrive devant
  le château. Toutes les consoles doivent avoir exactement la
  même version.
- Si l'hôte part, ses invités ont CONNEXION PERDUE : A les ramène à
  l'écran titre. Si un invité part, les autres continuent.

Nouveautés de la [1.3.9](docs/coop/CHANGELOG-1.3.9.md) : sans salle à
proximité, REJOINDRE n'affiche plus que son titre, CHOISIS UNE PARTIE, jusqu'à
ce qu'un hôte en ouvre une ; corrections de l'écran blanc dans la Caverne
Brumeuse et la Course Arc-en-ciel avec certains loaders (#51), des pièces
comptées deux fois (#52), de l'eau du Monde Trempe-Sèche (#53), de deux
joueurs avec le même personnage (#54, #55), des personnages du salon de l'hôte
après un « sauvegarder et quitter » (#56) et d'un plantage quand la connexion
coupe pendant qu'un Yoshi tient un autre joueur (#58). La 1.3.9 ne s'apparie
pas avec la 1.3.8 ni les plus anciennes. Les versions précédentes ont leur
journal dans [`docs/coop/`](docs/coop) et leurs notes sur la page
[Releases](../../releases).

Version de test : signalez les bugs dans les
[issues](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md)
(un bug par issue : version, émulateur ou vraie DS, nombre de joueurs,
niveau, ce que faisait chacun, et si possible une vidéo ; après un écran
LE JEU A PLANTÉ ou LE JEU EST BLOQUÉ, une photo des deux écrans et le
CODE du bas), ou sur le
[Discord](https://discord.gg/xntXAtprnr).
