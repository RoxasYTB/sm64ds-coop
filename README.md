# Super Mario 64 DS - Co-op Edition

Play the whole Super Mario 64 DS adventure with friends: two to four DS
consoles, one castle, one save file, over local wireless.

[Video](https://youtu.be/_yII69C8Voo) ·
[YouTube channel](https://www.youtube.com/@RoxasYTB) ·
[SM64DS Modding Discord](https://discord.gg/xntXAtprnr) ·
[Download](../../releases/latest) · [En français](#en-français)

<p align="center"><img src="docs/screenshots/four-players.png" width="720" alt="Four players on the castle grounds, the top screen of each of the four consoles"></p>

<p align="center"><img src="docs/screenshots/real-hardware-four-ds.jpg" width="355" alt="Four real consoles running the co-op: a DS Lite, a New 2DS XL, an original DS and a DSi, four Yoshis on the castle grounds"> <img src="docs/screenshots/real-hardware-playing.jpg" width="355" alt="The same four consoles, a player pressing the buttons of the original DS"></p>

*On real hardware, from a video by Madelaine (@madelaine_ on the Discord).*

- **Together or apart.** Players in the same level and star play it together.
  The others play their own level, and anyone can join them at any time.
- **Your own character.** One Mario, one Luigi, one Wario and any number of
  Yoshis, each with their own camera and map.
- **One adventure.** Stars, coins, doors, caps and switches count for everyone.

Found a bug? Please [report it](#report-a-bug).

## What's new in 1.4.1

- The ending and its credits go all the way to the end, also on real consoles.
- No more crash when Yoshi eats an enemy that gives a coin.
- Doors, slopes, Wario's throws and Bowser look right on every screen.
- Levels load faster from an SD card.
- New HOST and JOIN buttons.

## What's new in 1.4

- The multiplayer is a native part of the game, rebuilt from its decompiled source
  code: smoother on a bad connection, with far fewer bugs.
- The USA game (Rev 1) has its own patch, and plays with the European one.
- The consoles no longer wait for each other: each one plays its own player at
  full speed, and the level stays the same on every screen.
- Only the player who starts a cutscene watches it. The others keep playing.
- Every character can go to the last Bowser. Everyone who beats him is in the
  ending, and Peach thanks each of you by name.
- Yoshi's eggs hit the other players, with no damage.
- Fixes for the bugs reported since 1.3.9.

**1.4.1 does not pair with 1.4.0 or older.** The full notes of every version are
on the [Releases](../../releases) page.

## Get it

1. Dump your own cartridge, for example with a modded 3DS or DSi. No ROM is
   provided here, and none will be.
2. It must be one of these two games. Any other version, or a trimmed dump, will
   not work.
   - Europe (En,Fr,De,Es,It), code `ASMP` on the label, SHA-1
     `1367529f2cb23e76ef295cb1727333ae8f0a6cd7`.
   - USA, **Rev 1 only** (the first USA version, Rev 0, does not work), code
     `ASME`, SHA-1 `7bf8a92b259e303899851034d85c531ccdc532e2`.
3. Download the `.xdelta` of your game (`Europe` or `USA.Rev.1`) from the
   [latest release](../../releases/latest), under *Assets*.
4. Apply it to your dump, for example with
   [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/). For v1.4.1 the result's SHA-1 is
   `7d2825f20f2f7b31a193906603fcd4250936d94f` (Europe) or
   `aa95bdd1e4737b2691dad627d77648d64fd39855` (USA).
5. Give the patched ROM a short name and keep that name: your save is stored
   under it.

To update, patch your original dump again (never a patched ROM), on every
console, with the same file name.

## Play

**On a PC, with [melonDS](https://melonds.kuribo64.net/) 1.1 or newer:**

1. Open the patched ROM.
2. For each extra player, choose *System > Multiplayer > Launch new instance*,
   and open the same ROM in the new window. Do not start melonDS twice: only
   windows made this way see each other.
3. In each window, pick a controller in *Config > Input and hotkeys*.
4. In *Config > Interface settings*, untick *Pause emulation when window is not
   in focus*. If not, a window leaves the game a few seconds after you click
   another one.

On several PCs, use *System > Multiplayer > Host LAN game* on one, and *Join LAN
game* on the others.

**On real consoles:** one flashcart per DS, 2DS or 3DS, each with the same
patched ROM. Download Play is not used. Different models can play together.

**In the game:**

<table>
<tr>
<td width="33%"><img src="docs/screenshots/title-host-join.png" alt="Title screen with HOST and JOIN"></td>
<td width="33%"><img src="docs/screenshots/host-lobby.png" alt="The host's lobby: WAITING FOR FRIENDS..., two players, BACK and CONTINUE"></td>
<td width="33%"><img src="docs/screenshots/rooms-list.png" alt="JOIN: LOOKING FOR A GROUP..., room A, 2/4"></td>
</tr>
<tr>
<td>One player picks <b>HOST</b>, then the save file everyone plays on. The others pick <b>JOIN</b>.</td>
<td>The host waits here. <b>CONTINUE</b> starts the game, alone or not.</td>
<td>Guests pick a room with <b>A</b>. A game already started can be joined too.</td>
</tr>
</table>

If a guest leaves, the others play on. If the host quits, the guests see
*CONNECTION LOST* and go back to the title.

**Saves:** everyone plays on the host's file, and only the host's console writes
it. A guest's own files are never touched. After *Saved*, wait about 2 seconds
before you turn the console off.

## How we test for real consoles

On a real DS, most people play from a flashcart's SD card, through
[TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu). It starts games
with [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap), which stays in
the console's memory while you play and reads the game from the SD card. That
leaves the game less memory and longer loads than a plain cartridge, so a test
with the ROM opened as a cartridge can miss a crash.

Before each release, we therefore run the patched game in our own lab (several
melonDS consoles linked over an emulated local wireless) started by the real,
unmodified nds-bootstrap, from an emulated SD card with a delay on each read. Our
everyday tests keep the memory nds-bootstrap can use taken.

What this does not cover: TWiLight Menu++'s own menu and the flashcart itself (an
R4, for example) are not emulated, the SD card's speed is an estimate, and melonDS
lets through some memory errors that stop a real DS. Reports from real consoles
are still the best proof, so please send them.

## Report a bug

Open a [new issue](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md),
one bug per issue, with:

- the version, the emulator or the consoles, how many players and which
  characters;
- where it happens (level and star), what each player was doing, and whether it
  happens every time;
- a video or photos of every screen. After THE GAME CRASHED or THE GAME FROZE:
  a photo of both screens, and the CODE at the bottom.

First have a look at the [open issues](../../issues) and the
[known issues](docs/coop/KNOWN-ISSUES.md). You can also ask on the
[Discord](https://discord.gg/xntXAtprnr).

## How it works, and how to build it

This repository holds only the co-op's own files, on top of a decompilation of
the game. See [HOW-IT-WORKS.md](docs/coop/HOW-IT-WORKS.md) for the design and the
build.

## Credits and license

See [CREDITS.md](CREDITS.md). Thanks to Madelaine and
[CodeThokk](https://github.com/CodeThokk), who played it first on real consoles,
and to everyone on the Discord who reports bugs. The original code here is under the MIT License
(see [LICENSE](LICENSE), which also carries the notice the third-party files
require). It grants no rights to any Nintendo material, none of which is
included.

---

## En français

Toute l'aventure de Super Mario 64 DS à plusieurs : de deux à quatre consoles, un
seul château, une seule sauvegarde, en Wi-Fi local. Chacun a son personnage, sa
caméra et sa carte. Les étoiles, les pièces, les portes et les casquettes
comptent pour tout le monde.

**Nouveautés de la 1.4 :** le multijoueur fait partie du jeu lui-même, reconstruit
depuis son code source décompilé : plus fluide quand la connexion est mauvaise, et
bien moins de bugs. Le jeu USA (Rev 1) a son patch et joue avec le jeu européen. Les consoles ne s'attendent plus, chacune fait jouer
son joueur à pleine vitesse. Seul le joueur qui déclenche une cinématique la
regarde. Tous les personnages peuvent aller jusqu'au dernier Bowser. Tous ceux qui
le battent sont dans la fin, et Peach remercie chacun par son nom. **Dans la 1.4.1 :** la fin et son
générique vont jusqu'au bout, aussi sur vraies consoles, plusieurs
plantages et défauts chez les autres joueurs sont corrigés, et les niveaux chargent
plus vite depuis une carte SD. **La 1.4.1 ne marche pas avec la 1.4.0 ni les versions
d'avant.**

**Installer**

1. Dumpez votre propre cartouche. Aucune ROM n'est fournie ici.
2. Il faut un de ces deux jeux :
   - Europe (En,Fr,De,Es,It), code `ASMP` sur l'étiquette, SHA-1
     `1367529f2cb23e76ef295cb1727333ae8f0a6cd7` ;
   - USA, **Rev 1 seulement** (la première version USA, Rev 0, ne marche pas), code
     `ASME`, SHA-1 `7bf8a92b259e303899851034d85c531ccdc532e2`.
3. Téléchargez le `.xdelta` de votre jeu (`Europe` ou `USA.Rev.1`) dans la
   [dernière version](../../releases/latest) et appliquez-le à votre dump avec
   [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/).
4. Donnez un nom court au fichier et gardez-le : la sauvegarde porte ce nom.

Pour mettre à jour, repartez toujours de votre dump d'origine, sur toutes les
consoles.

**Jouer**

- Sur PC, avec melonDS 1.1 ou plus récent : ouvrez la ROM, puis *System >
  Multiplayer > Launch new instance* pour chaque joueur en plus, avec la même ROM.
  Décochez *Pause emulation when window is not in focus*.
- Sur de vraies consoles : une carte flash par DS, 2DS ou 3DS, avec la même ROM.
- Un joueur choisit HÉBERGER, puis la sauvegarde. Les autres choisissent
  REJOINDRE, puis une salle avec A. On peut aussi rejoindre une partie en cours.
- Tout le monde joue sur la sauvegarde de l'hôte. Celles des invités ne changent
  pas.

**Nos tests, au plus près des vraies consoles**

Sur une vraie DS, on joue le plus souvent depuis la carte SD d'un linker, avec
TWiLight Menu++. Il lance les jeux avec nds-bootstrap, qui reste en mémoire pendant
la partie et lit le jeu sur la carte SD : moins de mémoire et des chargements plus
longs qu'une cartouche. Avant chaque version, nous testons donc le jeu dans notre
lab (plusieurs melonDS reliés par un Wi-Fi local émulé), lancé par le vrai
nds-bootstrap depuis une carte SD émulée et ralentie. Le menu de TWiLight Menu++ et
le linker lui-même (une R4 par exemple) ne sont pas émulés, et la vitesse de la
carte est une estimation : vos retours sur vraies consoles restent la meilleure
preuve.

Un bug ? Ouvrez une
[issue](https://github.com/RoxasYTB/sm64ds-coop/issues/new?template=bug_report.md)
ou parlez-en sur le [Discord](https://discord.gg/xntXAtprnr), avec une vidéo si
possible.
