# SM64DS co-op : travail CPU inutile (perf/cpu)

> v1.3.6 : COOP_OPT_MBG_MEMO, COOP_OPT_TEX_MTX et COOP_OPT_LZ_FILE (à 0 après les A/B du 18/12 : aucun gain) ont été retirés du code au nettoyage, avec leur code. Leurs lignes restent ici comme trace des mesures ; le code est dans l'historique git (avant le commit « Dead code: the fixes' switches »). Ensuite mods/extra/coop_memo.cpp, vide, a été supprimé ; `g_coop_perf_ab` (commande lab 5) est défini dans coop_native/frame.inc.

But : moins de temps CPU par image, à 2 et à 4 joueurs, sans toucher à l'état
du jeu. Chaque piste rend les mêmes mots bit pour bit que retail, ou ne touche
qu'au dessin.

## Méthode

- Coop Lab, mode « DS réelle » (cycles exacts, caches simulés : `LAB_CACHE=1`),
  ROM de debug sans `COOP_PROBE`.
- Base : `origin/unstable` 57a0676.
- Profil : `/api/prof` (buckets par acteur et par phase, fonctions).
- « % d'image » : temps CPU d'une image de jeu, rapporté à 2 vblanks (30 i/s).
- A/B : la même sauvegarde d'état, les mêmes entrées, et la commande lab 5
  (`gCoopPerfAB`, debug seulement) qui coupe les optimisations à chaud :
  - bit 0 : coop_draw, DrawDisplayList ;
  - bit 1 : coop_memo ;
  - bit 2 : coop_draw, matrices de texture ;
  - bit 3 : coop_memo, copies des fichiers décompressés ;
  - bit 8 : log 272, le hash d'état (F, hash) toutes les 30 images.
  Deux runs d'une même config donnent les mêmes chiffres à 0,1 point près.
- Vérification : builds `COOP_MEMO_VERIFY` / `COOP_DRAW_VERIFY`. Chaque
  résultat optimisé y est recalculé par le chemin retail et comparé.

## Interrupteurs

Chaque optimisation a son interrupteur, actif par défaut. À 0, la fonction
retail n'est ni accrochée ni patchée.

| Interrupteur | Fichier | Optimisation |
|---|---|---|
| `COOP_OPT_MBG_MEMO` | coop_memo.cpp | inverses de KcMbg mémoïsées |
| `COOP_OPT_DRAW_DL` | coop_draw.cpp | DrawDisplayList, séquence GX courte |
| `COOP_OPT_TEX_MTX` | coop_draw.cpp | BindMaterial, matrices de texture gardées |
| `COOP_OPT_LZ_FILE` | coop_memo.cpp | SharedFilePtr::Load, octets décompressés gardés par ID de fichier |

## Départ (base, 600 images, 4 consoles ou 2)

| Niveau | Joueurs | fps | % d'image (par console) | images > 100 % |
|---|---|---|---|---|
| HMC (13) | 4P | 27,4 | 101,7 / 93,9 / 98,3 / 101,4 | 176 / 93 / 127 / 183 |
| BoB (6) | 4P | 29,4 | 87,2 / 88,5 / 86,0 / 81,8 | 31 / 20 / 21 / 9 |
| HMC (13) | 2P | 29,9 | 78,8 / 78,0 | 0 / 0 |

Répartition 4P HMC (part du temps occupé) :

- acteurs hors caméra 33,8 % ;
- dessin 21,2 % ;
- autres joueurs 18,2 % ;
- phase 0 10,0 % ;
- notre joueur 6,4 %.

Fonctions en tête (4P HMC, % du temps occupé) :

| Fonction | % |
|---|---:|
| DetectClsn | 4,95 |
| Coop_NsCull | 4,49 |
| MTX_Concat43 | 3,06 |
| fBase_c::Process | 2,82 |
| Coop_ViewRA | 2,14 |
| RunEachNode | 1,78 |
| Coop_WidenLoop | 1,68 |
| connectProc | 1,45 |
| BCA_SampleBone | 1,43 |
| DrawDisplayList | 1,42 |
| Matrix4x3_FromRotationTranslation | 1,25 |
| ModelComponents::Render | 1,17 |
| MTX_Inverse43 | 0,83 |
| dBgW_KcMbg::Transform | 0,77 |
| GX_SendFifo48B | 0,71 |
| MI_Copy36B | 0,68 |
| DecompressLZ16 | 0,63 |
| BindMaterial | 0,37 |

## Pistes

| Piste | Fonction (lisible / tangosdev) | Coût 2P / 4P | Pourquoi c'est inutile | Gain mesuré 2P / 4P | Risque de désync | Statut |
|---|---|---|---|---|---|---|
| coop_memo | `dBgW_KcMbg::Transform` (même nom) → `MTX_Inverse43` | Transform+Inverse43 : 1,9 % / 1,6 % | Une plateforme au repos redemande les 3 mêmes inverses à chaque image. Une plateforme qui bouge redemande l'inverse que la 3ᵉ inverse de l'image d'avant a déjà calculé. | lot : voir A/B | Clé = les 12 mots d'entrée, sortie copiée. VERIFY : 0 écart sur 430 000 appels (4P HMC/TTC/BoB). Mais l'A/B montre des hashes qui divergent (voir plus bas). Cause probable : le diviseur matériel, que MTX_Inverse43 laisse sur FX_InvAsync(det). Correctif : un hit relance FX_InvAsync(det). | écrit, à revérifier en A/B |
| coop_draw, matrices de texture | `ModelComponents::BindMaterial` / `ModelComponents::BindMaterial` | 0,37 % / 0,37 % | Par matériau TEXCOORD et par dessin : sin, cos, 4 produits et 2 divisions, pour une matrice qui ne change qu'avec le SRT du matériau. Le résultat est gardé par enregistrement de matériau, avec toutes ses entrées comme clé. | non mesuré | aucun, dessin seul | écrit, compile |
| coop_draw | `ModelComponents::DrawDisplayList` / `ModelComponents::DrawDisplayList` | DrawDL+MI_Copy36B+G3_MultMtx33 : 2,3 % / 2,2 % | Par os sans échelle, IDENTITY + 2×MULT_3x3 refont la matrice vecteur que LOAD_4x3 + MULT_4x3 en mode position & vecteur donnent déjà. Cela fait 21 mots GX et ~90 cycles GE de moins par os. | lot : voir A/B | aucun, dessin seul. VERIFY : matrices clip 4×4 et vecteur 3×3 relues et identiques sur 1,9 million d'os (4P HMC/BoB). | fait |

### A/B du lot (coop_memo + coop_draw)

Même état, mêmes entrées, 600 images, 2 runs par config :

| Niveau | Joueurs | % d'image, base → lot | images > 100 %, base → lot | fps, base → lot |
|---|---|---|---|---|
| HMC (13) | 4P | 95,98 → 94,60 (−1,38 pt) | 89,0 → 78,0 | 28,43 → 28,53 |
| BoB (6) | 4P | 85,78 → 83,80 (−1,98 pt) | 18,8 → 14,2 | 29,51 → 29,65 |
| HMC (13) | 2P | 82,38 → 81,79 (−0,6 pt), 300 images, 1 run | 0 → 0 | 29,91 → 29,91 |

Hash d'état (log 272) :

- 2 runs d'une même config : hashes identiques.
- Entrées scriptées à 4P : la base et le lot divergent dès F = 120. Les
  pressions comptent en vblanks, et le lot perd moins d'images, donc
  l'entrée tombe sur une autre image de jeu.
- Sans entrée (immobile, 4P HMC) : les hashes divergent aussi dès F = 180.
  C'est le cas aussi à 2P, sans image lourde. Le lot d'alors n'était donc
  pas bit-exact.
- coop_draw ne touche que le GX. Le suspect est coop_memo, par le diviseur
  matériel (voir le tableau) : son correctif est écrit mais pas encore
  revérifié.
- Les gains ci-dessus ont été mesurés avant ce correctif, sur des états qui
  divergent. Ils sont à refaire.

## Revue statique

### Doublons (décomp lisible, `docs/stats/stats.json`)

Le relevé compte :

- 134 groupes identiques, 19,3 Ko ;
- 316 groupes même code / autres adresses, 77,5 Ko (dont 34,7 Ko émis par le compilateur) ;
- 194 groupes presque identiques, 48,5 Ko.

| Groupe | Type | Gain attendu | Risque | Statut |
|---|---|---|---|---|
| `Render()` ×81, 40 o (`daObjFloatBoard_c::Render`…), CleanupResources ×41, classInit, UpdateModelMatrix ×17 | doublon | RAM nulle : ces fonctions sont dans des overlays. Le budget mods/*.cpp (taille retail gardée) interdit de rendre la place, et un overlay garde sa taille de chargement. I-cache : 40 octets, une fois par objet. | nul | pas rentable |
| `dBgCh_Actr::UpdateContinuous` / `UpdateContinuousExceptSlot0` (1048 o ×2, main) | doublon | I-cache seulement si les deux tournent à la même image. Au profil, seule UpdateContinuous apparaît (0,20 %), ExceptSlot0 jamais. | nul | pas rentable |
| `SPLDraw_Billboard` / `SPLDraw_Child_Billboard`, DirectionalBillboard (main) | doublon | Seule SPLDraw_Billboard est chaude (0,20 %). | nul | pas rentable |
| `Message::LayoutLine` / `LayoutLineVS`, `GX_LoadBG*Char` ×16, `dScMgSound_c::Pop*_Update`, StaffRoll | doublon | Hors jeu ou pas au profil. | nul | pas rentable |
| ctors/dtors/`__sinit` émis par le compilateur (77 × 108 o…) | doublon | Code d'init, une fois par chargement. | nul | pas rentable |

### Optimisations relevées dans les fonctions chaudes

| Fonction (lisible / tangosdev) | Type | Gain attendu | Risque | Statut |
|---|---|---|---|---|
| `dBgW_KcMbg::Transform` → `MTX_Inverse43` ×3 | calcul refait d'une image à l'autre | ~0,5 % CPU | nul (clé exacte) | fait |
| `ModelComponents::DrawDisplayList` / `DrawDisplayList` | commandes GX redondantes | ~1 % CPU, moins de travail GE | nul (dessin) | fait |
| `ModelComponents::BindMaterial` / `BindMaterial` | sin/cos + 2 divisions par matériau TEXCOORD et par dessin, pour une matrice de texture qui ne change que si le matériau change | ≤0,2 % (0,37 % en tout, dont les écritures de registres) | nul (dessin) | fait (`COOP_OPT_TEX_MTX`) |
| `BCA_SampleBone` / `BCA_SampleBone` + `BCA_InterpolateAngle` + `Matrix4x3_FromRotationTranslation` | échantillonneur fusionné en asm | 0,5 à 0,8 % (2,5 % en tout) | à prouver (logique : les joueurs lisent les os) | à faire |
| `IsAreaShowing` (même nom) | lecture `sStageAreas[i].mShowing` en DTCM | ~0,2 % (0,39 %) | nul, mais il faut suivre ShowArea/HideArea | à faire (appelé par Coop_NsCull, zone W1) |
| son (Sound, CaptureEffect) | - | Aucune fonction du son dans les 80 premières du profil | - | pas rentable |
| `OAM::Render` (0,7 %), `src/engine/oam/OAM.cpp` | un appel par sprite du HUD (icônes de carte, compteurs) | - | - | pas rentable, voir ci-dessous |

Le détail de ces lignes :

- DecompressLZ16, gardé par ID de fichier.
  - *Pourquoi il est rappelé* : SharedFilePtr::Load décompresse quand le
    premier preneur d'un fichier le prend. Le fichier part au dernier
    lâcher. Un objet qui réapparaît (étincelle, balle, ennemi) relance donc
    LZ16. Une anim de joueur au-delà de COOP_AN_MAX, que coop_anim ne garde
    pas, aussi.
  - *Pourquoi c'est sûr* : un ID FAT désigne un seul fichier de la ROM, donc
    les octets décompressés sont toujours les mêmes. Coop_FileLoad refait le
    corps de Load avec les mêmes appels dans le même ordre, donc les mêmes
    blocs du tas racine.
  - *Où vivent les copies* : dans Coop_ExHeap, au plus 48 Ko. On laisse
    96 Ko libres au débordement du tas racine, et Coop_AnHeapAlloc libère
    les copies avant d'y renoncer.
  - *Diviseur, racine, RNG* : DecompressLZ16 n'écrit que dst.
- MTX_Concat43.
  - Les appelants chauds sont ComposeBoneTree (`ComposeBoneTree`, os × parent,
    zone W1) et le modèle × vue de dExtSimpleModel_c / dExtCommonModel_c::Render.
  - Le modèle × vue change dès que la caméra ou l'objet bouge. Comparer 24
    mots coûte presque autant que 36 multiplications.
- GX_SendFifo48B, MI_Copy36B.
  - MI_Copy36B, c'est G3_MultMtx33 : DRAW_DL retire les deux appels par os.
  - GX_SendFifo48B, ce sont G3_LoadMtx43 / G3_MultMtx43 : chaque os a
    besoin des deux.
  - À faire, à vérifier à l'œil : le LOAD de la matrice de rendu par os
    remplacé par un MTX_RESTORE d'un emplacement de pile, 11 mots de moins.
- MI_SendGXCommand + MIi_DmaSetParams.
  - Il attend la fin de la DMA du display list.
  - Les commandes GX suivantes doivent passer après dans la FIFO.
- OAM::Render.
  - Le chemin échelle 1 / sans rotation ne fait que lire des tables.
  - Le chemin mis à l'échelle passe par FX_Div, donc par le diviseur. Un
    mémo devrait rejouer la division, pour un gain faible.
| `DecompressLZ16` (0,4 à 0,6 % d'image) via `SharedFilePtr::Load` (même nom) | fichier redécompressé à chaque premier preneur | 0,3 à 0,5 % | nul, voir ci-dessous | écrit, compile (`COOP_OPT_LZ_FILE`) |
| `MTX_Concat43` (1,2 à 3,0 % d'image) | calcul refait ? | - | - | pas rentable dans ma zone, voir ci-dessous |
| `GX_SendFifo48B`, `MI_Copy36B` (0,5 à 0,7 % chacune) | copies redondantes ? | - | - | traité par DRAW_DL, voir ci-dessous |
| `MI_SendGXCommand` + `MIi_DmaSetParams` (~0,6 %) | attente de la DMA | - | - | pas rentable, voir ci-dessous |
| `ModelComponents::Render` (1,17 %) | parcours des os du BMD : surtout des défauts de cache, rien de redondant | - | - | pas rentable |
| `Coop_NsCull`, `Coop_ViewRA` (6,6 %) | déjà en ITCM/asm ; premier accès de l'image à chaque acteur (défauts de D-cache) | - | - | pas rentable |
