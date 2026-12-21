# Collision et carte : optimisations CPU (branche perf/collision)

> v1.3.6 : COOP_OPT_KCGND_DIV, COOP_OPT_KCGND_NZ, COOP_OPT_CC_HORZSQ et COOP_OPT_GM_BIG (à 0 après les A/B du 18/12 : aucun gain) ont été retirés du code au nettoyage, avec leur code. Leurs lignes restent ici comme trace des mesures ; le code est dans l'historique git (avant le commit « Dead code: the fixes' switches »).

Lot écrit le 18/12 sans mesure ni lab. Le build release et le build debug compilent et linkent.
Chaque interrupteur est dans `include/coop.h`, à 1 par défaut ; à 0, le code redevient celui d'avant.

Base : `origin/unstable` a6d16d4. Profil : `docs/perf-profile.md` de perf/cpu.
`dBgW_Kc::DetectClsn` est la première fonction du profil : 4,9 % d'image à 4P HMC, 2,9 % à 4P BoB.

## Les optimisations

| Interrupteur | Fonction (lisible = tangosdev) | Pourquoi c'est exact | Gain attendu | Risque |
|---|---|---|---|---|
| `COOP_OPT_KCGND_DIV` | `dBgW_Kc::DetectClsn(dBgCh_Gnd&)` (ITCM), son `bl FX_Div` à +0x250 redirigé vers `Coop_KcGndDiv` (coop_actors.cpp) | Pour chaque prisme de sol, H = vtx.y − (FX_Div(N, ny) >> 2) doit passer trois tests purs : H ≥ origin.y, H > bestY et H < rawY. Sinon `continue`. FX_Div vaut (trunc(N·2³²/ny) + 2¹⁹) >> 20, à moins de 1 de X = 4096·N/ny tant que \|N\| < 2²⁰ et ny ≥ 9 (vérifiés, sinon FX_Div normal). Avec L = max(bestY, origin.y − 1) : ny·(vtx.y − L + 4) ≤ 1024·N donne H ≤ L − 3, et ny·(vtx.y − rawY − 4) ≥ 1024·N donne H ≥ rawY + 4. Calcul sur 64 bits. Le prisme part alors au même `continue`, sans rien écrire. | Le sondage descend tout l'octree, donc la plupart des sols testés sont plus bas que le meilleur. On saute un FX_Div (appel + ~34 cycles d'attente) par sol inférieur. HMC a beaucoup d'étages. Estimation : 1 à 2 % d'image à 4P HMC, si `DetectClsn` est surtout la version Gnd. | Faible. Le diviseur matériel garde alors le résultat de la division précédente. La décision ne lit que le sondage et le prisme, donc l'état du diviseur est le même sur toutes les consoles (différent de retail). Un lecteur de REG_DIV sans FX_DivAsync avant lirait une autre valeur, la même partout. Le patch vérifie 4 mots ; si un mot diffère, rien n'est patché. |
| `COOP_OPT_KCGND_NZ` | La même fonction, `bl dBgW_Kc::IsNearZeroDivisor(ny)` à +0x208 | À cet endroit ny > 0 est déjà connu (`ble` à +0x1d8). \|ny\| ≤ 8 revient donc à ny ≤ 8. Le patch écrit `cmp r0,#8` / `ble +0x418` / `nop`. r0 à r3 et r12 sont réécrits avant d'être relus, comme après l'appel. | Un appel de moins (bl + bx, ~8 cycles) par prisme de sol. Environ 0,2 à 0,4 % à 4P HMC. | Très faible : même prédicat. Le patch vérifie 6 mots, plus la cible du bl. |
| `COOP_OPT_CC_HORZSQ` | `dCc_c::Process` = `Coop_CcProcess` (les deux chemins), avant `Vec3_HorzLen` | cstd::sqrt(s) = (⌊√(4s)⌋ + 1) >> 1. On a donc overlap = R − HorzLen ≤ 0 si et seulement si 4s ≥ (2R − 1)², pour R ≥ 1. Appliqué seulement si R < 2²⁷, après le test de boîte : rien ne déborde. Le cas HorzLen = 0 (s = 0) ne passe jamais ce test et suit le chemin retail. En debug, les paires du log 223 prennent toujours la racine. | Petit : on saute une racine matérielle par paire dans la boîte qui ne se touche pas. Environ 0,05 à 0,1 %. | Très faible. Le registre REG_SQRT garde alors une autre valeur, la même sur toutes les consoles (dCc_c::Process est entièrement en lockstep). |
| `COOP_OPT_GM_BIG` | `Coop_GmProbe`, le mémo des sondages de sol de la carte (slot 0) | 128 entrées au lieu de 64, avec la même clé et la même réponse. Le contrôle COOP_GM_VERIFY reste disponible. | À 4P, 4 joueurs plus leurs objets saturaient 64 entrées en accès direct, d'où beaucoup de collisions d'index. Le gain dépend du taux de succès (gCoopGmHit / gCoopGmMiss, en COOP_PERF) : 0 à 1 %. | Faible. +3 Ko de bss. Plus de succès veut dire plus de FX_Div sautés. Le motif succès/échec dépend de l'historique des sondages : le risque est du même ordre que le mémo actuel (passé en sweeps). Si un sondage venait d'un code propre à une console (caméra, ombre seulement dessinée), le diviseur différerait d'une console à l'autre. C'est l'interrupteur à couper en premier si la bisection montre une divergence. |

## Contrôles faits

- Build release (COOP_DEBUG 0, COOP_DEBUG_LEVEL −1) : OK (`itcm free 704 bytes (192 usable)`).
  - `Coop_KcGndDiv` est en RAM principale, pas en ITCM.
- Build debug (COOP_DEBUG 1) : OK.
- Désassemblage de `Coop_KcGndDiv` dans coop_actors.o : mot pour mot l'asm écrit.
- Désassemblage de `dBgW_Kc::DetectClsn(dBgCh_Gnd&)` (build/src/.../d_bg_w_kc_itcm.o) : il donne les offsets et les registres.
  - +0x1d0 ny, +0x208 IsNearZeroDivisor, +0x250 FX_Div ;
  - continue à +0x418 ;
  - bestY [sp,#0x14], rawY [sp,#0x28], vtx r11, file r9.
  - Ces mots-là n'ont pas de relocation. Le patch existant `Coop_KcGndPatch` (+0x25c) n'est pas touché.
- Non vérifié (pas de lab) : que les patchs s'appliquent bien dans la ROM.
  - Dans le lab, lire les mots à `_ZN7dBgW_Kc10DetectClsnER9dBgCh_Gnd` + 0x208 et + 0x250 après une image :
    - +0x208 doit valoir `e3500008` ;
    - +0x250 doit être un `bl` vers `Coop_KcGndDiv`.

## Coupure à chaud (debug seulement)

En build debug (COOP_LOG), un bit de `gCoopPerfAB` (cmd 5 du lab) coupe chaque optimisation et remet le chemin retail.

| Bit | Interrupteur |
|---|---|
| 0x80 | KCGND_DIV : le `bl FX_Div` d'origine est réécrit à +0x250 |
| 0x200 | KCGND_NZ : les 3 mots d'origine sont réécrits à +0x208 |
| 0x400 | CC_HORZSQ |
| 0x800 | GM_BIG : 64 entrées ; le mémo est vidé à chaque changement de taille |

- Les patchs sont posés ou retirés dans `Coop_ActorHooks`, à chaque image.
- En release, ces bits n'existent pas.
- `gCoopPerfAB` est défini dans coop_actors.cpp tant que perf/cpu n'est pas mergé.
  - Au merge avec perf/cpu, coop_memo.cpp le définit aussi : supprimer la définition de coop_actors.cpp, ou compiler avec `-DCOOP_PERFAB_ELSEWHERE`.

## Pour le test du lot (intégrateur)

- Si la mesure A/B ne montre rien sur HMC, vérifier d'abord que les patchs sont posés (ci-dessus).
- Si un sweep diverge, couper `COOP_OPT_GM_BIG` en premier, puis `COOP_OPT_KCGND_DIV`. Les deux autres ne changent qu'un prédicat ou une racine.
- `COOP_GM_VERIFY 1` reste disponible pour vérifier le mémo.
  - gCoopGmBad doit rester à 0.

## À faire (pas écrit, faute de temps ou d'exactitude prouvée)

- Arrêt anticipé de la descente du sondage de sol (Gnd), une fois un sol trouvé et la cellule sous bestY.
  - Ce n'est pas prouvé exact. Avec la tolérance des bords (0x20000), un prisme listé dans une cellule plus basse peut avoir H > bestY sous la sonde.
  - Ça dépend du générateur de KCL. À tenter seulement avec un auto-contrôle de type COOP_GM_VERIFY sur un sweep complet.
- Feuille identique à la précédente dans la colonne du Gnd.
  - Exact : tout prisme y retesté est rejeté, et seul le scratch gKcScratchPc.surface diffère, alors que tous ses lecteurs le remplissent d'abord.
  - Gain inconnu : il faut d'abord compter dans le lab la part de feuilles répétées non vides.
- Descente de l'octree : repartir du nœud parent plutôt que de la racine quand la cellule suivante est une sœur. C'est exact (navigation pure) mais il faut un patch asm plus gros de la boucle.
- `dBgW_Kc::DetectClsn(dBgCh_Lin&)` : `Vec3_Dist` (racine) par candidat touché, avant `bestDist <= dist`.
  - Le même test au carré que COOP_OPT_CC_HORZSQ est possible.
  - Gain faible : une ligne touche rarement plus d'un ou deux prismes.
- `dBgW_Kc::DetectClsn(dBgCh_SphCrr&)` : la boucle par prisme est déjà sans appel avant l'acceptation. Rien de simple et d'exact trouvé.
  - On ne peut pas dédoublonner les prismes vus dans des feuilles non adjacentes : retail les accumule deux fois.
- Doublons du README sur les chemins chauds : `dBgCh_Actr::UpdateContinuous` et `UpdateContinuousExceptSlot0` (1 048 octets chacun, « même code, autres adresses »).
  - Les fusionner demande un paramètre, donc un nouveau corps.
  - Gain en I-cache seulement si les deux tournent dans la même image. Pas fait.
  - Les autres groupes collision du README sont des callbacks de 20 octets et des destructeurs : rien à gagner.
- Mémo de ligne : déjà rejeté en v9l (la tenue du mémo coûtait plus que le gain).
