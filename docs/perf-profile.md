# SM64DS co-op — profil CPU de base (perf/cpu)

## Conditions

- ROM : base `origin/unstable` 57a0676, build de debug sans `COOP_PROBE`.
- Coop Lab en mode « DS réelle » : cycles exacts, caches simulés (`LAB_CACHE=1`).
- Fenêtre : 600 images après le warp, 4 fois les mêmes entrées scriptées par console.
- Profil `/api/prof` : échantillons attribués par fonction et par bucket.

## Unités

- Les colonnes donnent le **% d'image**, moyenné sur les consoles.
- Une image vaut 2 vblanks, soit 30 i/s, et 100 % = 1 image.
- Au-dessus de 100 % d'image, le jeu perd une image.
- Une cellule à 0.00 veut dire que la fonction est hors des 80 premières de ce relevé.

## Comment lire les noms

- Les noms tangosdev sont ceux du xMAP.
- La colonne « lisible » vient de `symbols/renames` de la décomp lisible (~/Projets/sm64ds-decomp-readable).
- Les `Coop_*` sont nos fonctions de mods/extra.

## Comment lire les buckets

- L'attribution aux acteurs passe par `COOP_HOT.nsCur`.
- Le travail d'après la boucle d'exécution est donc compté au dernier acteur de la liste.

    cpu/frame moyen: 2P HMC 77.8 %, 2P BoB 71.2 %, 4P HMC 98.8 %, 4P BoB 85.9 %
    buckets 2P HMC: actors off cam 38.7%, draw 23.3%, phase0 11.0%, our player 8.2%, other players 8.1%, phase401 3.5%, actors on cam 1.1%, phase404 0.0%, phase402 0.0%
    buckets 2P BoB: actors off cam 28.9%, draw 25.7%, phase0 12.3%, our player 8.9%, other players 8.1%, actors on cam 7.1%, phase401 3.8%, phase404 0.0%, phase402 0.0%
    buckets 4P HMC: actors off cam 33.8%, draw 21.2%, other players 18.2%, phase0 10.0%, our player 6.4%, phase401 2.8%, actors on cam 2.0%, phase404 0.0%, phase402 0.0%
    buckets 4P BoB: actors off cam 24.4%, draw 23.4%, other players 20.0%, phase0 11.1%, our player 7.2%, actors on cam 5.5%, phase401 3.2%, phase404 0.0%, phase402 0.0%

| # | tangosdev | lisible | 2P HMC | 2P BoB | 4P HMC | 4P BoB |
|---|---|---|---:|---:|---:|---:|
| 1 | `dBgW_Kc::DetectClsn` | (même nom) | 3.38 | 2.21 | 4.89 | 2.93 |
| 2 | `Coop_NsCull` | (même nom) | 4.28 | 3.77 | 4.44 | 3.92 |
| 3 | `MTX_Concat43` | (même nom) | 2.33 | 1.19 | 3.02 | 1.79 |
| 4 | `fBase_c::Process` | (même nom) | 2.70 | 2.61 | 2.79 | 2.64 |
| 5 | `Coop_ViewRA` | (même nom) | 1.46 | 1.15 | 2.11 | 1.71 |
| 6 | `Absorb02043fdc::ProcessListDescriptor::RunEachNode` | `Absorb02043fdc::ProcessListDescriptor::RunEachNode` | 1.71 | 1.64 | 1.76 | 1.67 |
| 7 | `Coop_WidenLoop` | (même nom) | 1.53 | 1.52 | 1.66 | 1.55 |
| 8 | `fBase_c::connectProc` | (même nom) | 1.42 | 1.40 | 1.43 | 1.41 |
| 9 | `BCA_SampleBone` | `BCA_SampleBone` | 0.97 | 0.51 | 1.41 | 0.94 |
| 10 | `ModelComponents::DrawDisplayList` | `ModelComponents::DrawDisplayList` | 1.14 | 1.15 | 1.40 | 1.28 |
| 11 | `Matrix4x3_FromRotationTranslation` | `Matrix4x3_FromRotationTranslation` | 0.86 | 0.52 | 1.24 | 0.89 |
| 12 | `ModelComponents::Render` | (même nom) | 1.01 | 0.54 | 1.16 | 0.64 |
| 13 | `Coop_ClosestA` | (même nom) | 0.65 | 0.60 | 1.08 | 0.94 |
| 14 | `Coop_NsRenderFlags` | (même nom) | 0.96 | 1.12 | 0.97 | 1.14 |
| 15 | `Coop_AcClip` | (même nom) | 0.36 | 0.48 | 0.88 | 0.51 |
| 16 | `MTX_Inverse43` | (même nom) | 0.77 | 0.00 | 0.82 | 0.00 |
| 17 | `Coop_LinScan` | (même nom) | 0.42 | 0.36 | 0.82 | 0.38 |
| 18 | `ModelComponents::SampleBoneTree` | `ModelComponents::SampleBoneTree` | 0.58 | 0.28 | 0.78 | 0.47 |
| 19 | `dBgW_KcMbg::Transform` | (même nom) | 0.70 | 0.00 | 0.76 | 0.00 |
| 20 | `BCA_InterpolateAngle` | `BCA_InterpolateAngle` | 0.54 | 0.31 | 0.75 | 0.53 |
| 21 | `Coop_GndClsn` | (même nom) | 0.35 | 0.39 | 0.74 | 0.51 |
| 22 | `OAM::Render` | (même nom) | 0.65 | 0.69 | 0.71 | 0.74 |
| 23 | `GX_SendFifo48B` | (même nom) | 0.56 | 0.48 | 0.70 | 0.56 |
| 24 | `Coop_CcGather` | (même nom) | 0.61 | 1.03 | 0.68 | 1.03 |
| 25 | `MI_Copy36B` | (même nom) | 0.55 | 0.45 | 0.67 | 0.53 |
| 26 | `Coop_CoinMag` | (même nom) | 0.47 | 0.53 | 0.66 | 0.76 |
| 27 | `fBase_c::executePack` | (même nom) | 0.57 | 0.55 | 0.62 | 0.58 |
| 28 | `DecompressLZ16` | (même nom) | 0.40 | 0.41 | 0.62 | 0.51 |
| 29 | `fBase_c::drawPack` | (même nom) | 0.58 | 0.55 | 0.59 | 0.56 |
| 30 | `Coop_NsStep` | (même nom) | 0.50 | 0.50 | 0.57 | 0.56 |
| 31 | `ModelComponents::ComposeBoneTree` | `ModelComponents::ComposeBoneTree` | 0.43 | 0.23 | 0.57 | 0.39 |
| 32 | `Coop_CoinBehavior` | (même nom) | 0.56 | 0.83 | 0.56 | 0.82 |
| 33 | `TreeNd::GetTreeNext` | `TreeNd::GetTreeNext` | 0.54 | 0.53 | 0.55 | 0.54 |
| 34 | `cstd::sqrt` | (même nom) | 0.38 | 0.36 | 0.51 | 0.45 |
| 35 | `FX_GetDivResult` | (même nom) | 0.33 | 0.38 | 0.49 | 0.53 |
| 36 | `Coop_AcFarA` | (même nom) | 0.19 | 0.17 | 0.46 | 0.17 |
| 37 | `Coop_FxHide` | (même nom) | 0.43 | 0.41 | 0.44 | 0.43 |
| 38 | `MIi_DmaSetParams` | (même nom) | 0.38 | 0.36 | 0.44 | 0.41 |
| 39 | `DC_FlushRange` | (même nom) | 0.37 | 0.38 | 0.42 | 0.40 |
| 40 | `dScStage_c::RenderModel` | (même nom) | 0.39 | 0.14 | 0.40 | 0.00 |

## Lecture rapide

- **Boucle des acteurs** (W1) :
  - fBase_c::Process, RunEachNode, connectProc, executePack, drawPack, GetTreeNext ;
  - Coop_NsCull, Coop_ViewRA, Coop_ClosestA, Coop_AcClip, Coop_AcFarA, Coop_NsRenderFlags, Coop_FxHide.
  - Ensemble : ~14 % d'image à 2P HMC, ~16 % à 4P HMC.
  - Les acteurs hors caméra prennent à eux seuls 34 à 39 % du temps occupé à HMC.
- **Collision** (W2) :
  - dBgW_Kc::DetectClsn, Coop_GndClsn, Coop_LinScan, Coop_WidenLoop ;
  - dBgW_KcMbg::Transform + MTX_Inverse43 (déjà mémoïsé dans perf/cpu : coop_memo) ;
  - Coop_CcGather.
  - Ensemble : ~8 % à 2P HMC, ~10 % à 4P HMC.
- **Animation et os** (W1) :
  - BCA_SampleBone, Matrix4x3_FromRotationTranslation, SampleBoneTree, BCA_InterpolateAngle, ComposeBoneTree, MTX_Concat43.
  - Ensemble : ~6 % à 4P HMC.
  - Les autres joueurs en font une grosse part (bucket « other players » 18 % à 4P).
- **Dessin** (perf/cpu) :
  - DrawDisplayList (coop_draw), ModelComponents::Render, BindMaterial, GX_SendFifo48B, MI_Copy36B, OAM::Render, MIi_DmaSetParams, DC_FlushRange.
- **Divers** :
  - DecompressLZ16 : 0,4 à 0,6 %, les changements d'animation des joueurs distants ;
  - cstd::sqrt, FX_GetDivResult.
