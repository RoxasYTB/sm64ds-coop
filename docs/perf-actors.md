# SM64DS co-op : boucle des acteurs (perf/actors)

> v1.3.6 : COOP_OPT_BCA_FUSE, COOP_OPT_BONE_TREE et COOP_OPT_ROT_TR (à 0 après les A/B du 18/12 : aucun gain) ont été retirés du code au nettoyage, avec leur code. Leurs lignes restent ici comme trace des mesures ; le code est dans l'historique git (avant le commit « Dead code: the fixes' switches »). Ensuite mods/extra/coop_bones.cpp, vide, a été supprimé (commit « Dead code: coop_memo.cpp, coop_bones.cpp… »).

But : moins de CPU par image dans la boucle des acteurs (animations, matrices
des os, listes), avec un état du jeu identique au bit près (lockstep).
Base : `origin/unstable` a6d16d4. Profil de départ : `docs/perf-profile.md`
(branche perf/cpu). Rien n'a été mesuré ici : le lot est testé d'un coup par
l'intégrateur.

Chaque optimisation a son interrupteur dans `include/coop.h` (1 par défaut,
0 = le chemin retail). Le code est dans `mods/extra/coop_bones.cpp`, accroché
à chaque image par `Coop_BonesTick` (depuis `Coop_ActorHooks`).

## Optimisations

| Interrupteur | Fonction (lisible / tangosdev) | Pourquoi c'est exact | Gain attendu | Risque |
|---|---|---|---|---|
| `COOP_OPT_BCA_FUSE` | `BCA_SampleBone` / `BCA_SampleBone`, avec `BCA_InterpolateTrack` / `BCA_InterpolateTrack` et `BCA_InterpolateAngle` / `BCA_InterpolateAngle` en ligne | Même C que tangosdev (src/system/model/BCA_SampleBone.cpp), recopié. Mêmes lectures, mêmes écritures dans le ModelBone. Fuzz sur PC (gcc -fwrapv) : 20 M cas, les deux interpolateurs et l'original donnent la même valeur. | 9 appels de moins par os, dont le 5ᵉ argument passe par la pile. 4P HMC : BCA_SampleBone + InterpolateAngle = 2,2 % d'image, gain attendu ~0,5 à 0,8 %. Les autres joueurs en profitent aussi (coop_two.cpp appelle le sampler accroché). | Diviseur, racine, RNG, sons, spawns : aucun (que des produits entiers et des lectures de tables). Cas limite : un `shift` ≥ 3 lirait la table data_02099f80 hors de ses 3 octets. Retail lit alors sa copie sur la pile, ici c'est l'octet suivant en RAM. Toutes les consoles font tourner le même code, donc le lockstep tient quand même. Le format BCA ne donne que 0 (une clé par image) ou 1 (une clé toutes les 2 images) : relevé des fichiers BCA à faire. Cache I : le sampler sort de l'ITCM pour la RAM principale (0x1f0 octets). Quelques défauts par image contre ~135 cycles gagnés par os. |
| `COOP_OPT_BONE_TREE` | `ModelComponents::SampleBoneTree` / `ModelComponents::SampleBoneTree` et `ModelComponents::ComposeBoneTree` / `ModelComponents::ComposeBoneTree` | Même ordre des os, même override `anim`/`animFrame` transmis aux enfants et aux frères. L'appel au frère était la dernière instruction : ici une boucle. Sampler et matrice de rotation en ligne (voir les deux autres lignes). L'os racine (parent à l'offset 0) a pour parent lui-même, qu'UpdateVertsUsingBones vient de mettre à l'identité. `MTX_Concat43(m, I, out)` donne m mot pour mot, donc m est copié. On vérifie à chaque fois que la matrice est bien l'identité, sinon c'est le Concat43 retail. | Par os, 2 appels de moins (sampler, rotation). Un Concat43 de moins par modèle. ~0,3 à 0,5 % à 4P HMC (SampleBoneTree 0,78 + ComposeBoneTree 0,57 + une part de Concat43 3,02). | Diviseur, racine, RNG, sons, spawns : aucun. Fuzz du Concat43 par l'identité : exact. Pile : moins profonde que retail (frères en boucle). Cache I : 0x274 + 0x380 octets en RAM principale, à la place de 0xbc + 0x104 + 0x1a4 (sans compter le sampler en ITCM). |
| `COOP_OPT_ROT_TR` | `Matrix4x3_FromRotationTranslation` / `Matrix4x3_FromRotationTranslation` (hook global, sert aussi à ComposeBoneTree en ligne) | Mêmes produits. Si l'index de table de l'angle x est 0 (sinus 0, cosinus 0x1000, vérifié au hook : `sBoneRot0`), alors `(0x1000*c)>>12 == c` et `FX_MUL(b,0) == 0`, et 5 des 10 produits disparaissent. Si les trois angles sont d'index 0, la rotation est l'identité. Fuzz : 1 M matrices, les 3 chemins identiques à l'original. | Petit, ~0,2 à 0,4 % (la fonction fait 1,24 % à 4P HMC). Beaucoup d'os ne tournent que sur y/z, ou pas du tout. | Diviseur, racine, RNG, sons, spawns : aucun. Rien d'autre. |

## A/B à chaud (build COOP_DEBUG seulement)

La commande lab 5 (`gCoopPerfAB`, définie dans coop_memo.cpp de perf/cpu) remet chaque optimisation sur le chemin retail sans rebuild :

- bit 0x10 = BONE_TREE ;
- bit 0x20 = BCA_FUSE ;
- bit 0x40 = ROT_TR.

Le hook est retiré : ses deux mots d'origine sont gardés et remis. Les parcours appellent alors le sampler ou la rotation retail.

La release n'a pas ce code : les raccourcis y sont fixes.

Un build debug de perf/actors seule ne linke pas sans perf/cpu, qui définit `gCoopPerfAB`. Vérifié avec un stub temporaire, non commité.

## Vérifications faites

- Build release (COOP_DEBUG 0, COOP_DEBUG_LEVEL -1) : compile et linke (`./build.sh`, 41 s). ITCM inchangée (704 octets libres, 192 utilisables).
- Équivalence : harnais C sur PC, l'original tangosdev contre la version en ligne. 20 M tirages pour les interpolateurs, 1 M pour la rotation et le Concat43 par l'identité. 0 écart.
- Aucune mesure au lab : le test du lot est à faire (A/B 10 s HMC/BoB 4P, sweeps 2P/4P).

## À faire, ou écarté

- Faire appeler directement `Coop_BcaSample` / `Coop_BoneRotFn` par `Coop_LimbSample` / `Coop_LimbCompose` (coop_two.cpp), sans passer par le saut du hook. C'est ~5 cycles par os.
- Mettre `Coop_BoneSampleTree` en ITCM si on y libère ~0x280 octets.
- `fBase_c::Process`, `connectProc`, `RunEachNode`, `GetTreeNext` (~7,7 % ensemble) : surtout des défauts de cache D au premier accès à chaque nœud, donc peu à gagner sur le code. Les versions en ligne d'agA (11/12) ont donné des désyncs. Pas retenté.
- `UpdateModelMatrix` et les sondes d'ombre des acteurs que cette console ne dessine pas (modèle Coop_CoinMtx) : il faut prouver, acteur par acteur, que la logique ne lit pas la matrice. Le diviseur et la racine doivent aussi rester dans le même état. Pas fait faute de temps, c'est le plus gros levier restant (acteurs hors caméra : 34 % du temps occupé à 4P HMC).
