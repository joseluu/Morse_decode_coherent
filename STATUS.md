# STATUS — décodeur cohérent (banc)

## 2026-10-05 13:35 — départ
- Sous-module ajouté dans le dépôt principal (`git@github.com:joseluu/Morse_decode_coherent`, base `de18cdc`),
  branche locale `bench-otsu`.
- Firmware **1.7.0-bench** compilé et flashé sur la carte décodeur (17752810) ; identités des deux cartes vérifiées.
- Modifications par rapport à 1.6.1 : voir PLAN.md phase 0 + `AudioCoherentDemodSegmented4x_F32` (méthodes
  `configure`, `reset_state`, `peak_max/min`, passe-bas Butterworth calculés à l'exécution — vérifiés numériquement
  identiques aux coefficients en dur à 1800 Hz). Le filtre de Bessel n'alimente pas la chaîne de puissance
  (sortie d'affichage uniquement) : seul le pré-filtre Butterworth 4e ordre à 1800 Hz est dans le chemin.
- Premier essai : +10 dB, 10 WPM, décodage correct (`URDECODEURDECW CECIESTUNGENERATEURDET`), sans espaces mots.
  Crête ADC (ligne in niveau 0) : gain codeur 0,05 → 0,076.
- Débit message 10 WPM ≈ 55 s/cycle.

## 2026-10-05 14:50 — Passe 1 (seuil Marge 0,21), 10 WPM, firmware 1.7.0
Courbe CER vs SNR (compensée en niveau, crête ADC 0,09, 165 s/pt, 3 blocs de 50 car., sans espaces) —
`data/coh/curve_coh_marge_10wpm.csv` :

| SNR (dB) | +6 | 0 | −5 | −10 | −15 | −20 |
|---|---|---|---|---|---|---|
| CER | 0,0 % | 4,9 % | 13,0 % | 41,5 % | 58,5 % | 76,8 % |

Dynamique d'entrée à SNR −5 dB (niveaux relatifs au gain codeur 0,05, crête ADC 0,80 → 0,009),
`data/coh/level_coh_marge_10wpm.csv` : CER 13,8 / 15,5 / 16,3 / 17,9 / 13,8 / 4,1 / 13,8 / 13,8 % pour +6 … −36 dB
(8 points, 42 dB) — **plate : le décodeur est indépendant du niveau** (normalisation par maximum glissant) sur toute
la plage testée, sans saturation à crête 0,80 ni perte à crête 0,009 (≈ 0,9 % de l'échelle). Dispersion d'un point
≈ ±4 points (1 erreur ≈ 0,7 %). Objectif README (−20 dB à 10 WPM) non atteint avec les réglages d'origine.

## 2026-10-05 14:30 — Passe 2 Otsu : premier départ abandonné
Premier essai (fw 1.7.0) : +6 dB donnait déjà 23 % (vs 0 % en Marge). Diagnostic : le seuil d'Otsu (sur √puissance)
oscille de fenêtre en fenêtre (0,42 … 0,48, premier seuil à 3 s = 0,66) alors que l'enveloppe filtrée à 3 Hz est lente :
quelques % de seuil = plusieurs 10 ms de durée de tonalité. Ajouté fw 1.7.1 : `set omargin` (seuil×(1+m)) et
`set osmooth` (lissage des seuils successifs), neutres par défaut ; passe 2 relancée avec Otsu « pur » (14:53).

## 2026-10-05 15:30 — Passe 2 (Otsu pur : dvar √puissance, fenêtre 10 s, omargin 0), 10 WPM, firmware 1.7.1
`data/coh/curve_coh_otsu_10wpm.csv`, `data/coh/level_coh_otsu_10wpm.csv` :

| SNR (dB) | +6 | 0 | −5 | −10 | −15 | −20 |
|---|---|---|---|---|---|---|
| CER Marge | 0,0 % | 4,9 % | 13,0 % | 41,5 % | 58,5 % | 76,8 % |
| CER Otsu | 29,3 % | 45,1 % | 33,3 % | 28,5 % | 67,5 % | 78,0 % |

Dynamique (SNR −5 dB, +6 … −36 dB) : Otsu 44/27/22/36/44/28/40/34 % vs Marge 14/15/16/18/14/4/14/14 % — indépendante du
niveau dans les deux cas, mais Otsu pur est nettement pire (erreurs essentiellement des substitutions = erreurs de
durée d'éléments, même à +6 dB). Le gain d'Otsu à −10 dB (28 % vs 41 %) est de l'ordre de la dispersion et le CER d'Otsu
n'est pas monotone en SNR : le défaut est structurel (seuil instable d'une fenêtre à l'autre sur une enveloppe lente),
pas lié au bruit. Pistes testées par Optuna : `omargin`, `osmooth`, `owin`, `dvar`.

## 2026-10-05 15:30 — Optuna lancé (bench/coh_run_optuna.sh)
Étude 1 : Otsu (`coh_otsu_10wpm_snr-10`) jusqu'à 17:05 ; étude 2 : Marge (`coh_marge_10wpm_snr-10`) jusqu'à 18:35 ;
puis confirmation multi-SNR des meilleurs jeux (≈18:35–19:20). SNR −10 dB, 10 WPM, 110 s/essai (+20 s stabilisation),
gain codeur 0,0091 (crête ADC ≈ 0,09). Défaut enqueué en premier (seg 2500, hop 500, fciq 3, fcpow 3, fcpre 1800, τ 23 s).

## 2026-10-05 16:25 — Optuna Otsu à −10 dB : saturé
24 essais (study `coh_otsu_10wpm_snr-10`) : 5 essais à **0 % d'erreur** à −10 dB (défaut 34 %), objectif saturé (≈100 caractères
par essai). Tendance : segment long (3500–4500), hop 500–1000, fc I/Q ≈ 4–6,5 Hz, fc puissance ≈ 8–9 Hz (donc **plus rapides**
que 3 Hz d'origine), omargin −0,07…−0,24, osmooth 0,6–0,85, owin 16–29 s, startref 130–200 ms. Étude interrompue à 16:25 et
remplacée par une étude à −16 dB amorcée avec les 6 meilleurs jeux (jusqu'à 17:40), puis étude Marge à −12 dB (jusqu'à 18:35).
Script : `bench/coh_run_optuna2.sh`.

## 2026-10-05 17:45 — Optuna Otsu à −16 dB terminé (34 essais, `coh_otsu_10wpm_snr-16`)
Meilleurs CER à −16 dB (≈100 car./essai, dispersion ±4 pts ; défaut ≈ 60 %) : **39,0 %** (seg 4500, hop 300, fciq 4,0, fcpow 4,8,
fcpre 1271, decay 0,99987, startref 140, owin 13 s, omargin −0,067, osmooth 0,81), 41,5 % (seg 2600, hop 400, fcpow 9,6),
42,7 % (seg 4700, hop 400, fcpow 10,0), 46,3 % (×2). Essais avec fcpow ≈ 1–1,8 Hz : CER 1,0 (≈ 15–35 car. décodés). À −16 dB l'optimum
est moins net qu'à −10 dB (aucun 0 %). Étude Marge à −12 dB démarrée à 17:42 (jusqu'à 18:35), puis `bench/coh_confirm.sh`
lance automatiquement les courbes de confirmation (SNR 0, −10, −15, −20 dB) des meilleurs jeux Otsu et Marge
(`data/coh/curve_coh_opt_{otsu,marge}_10wpm.csv`).

## 2026-10-05 19:10 — Optuna Marge à −12 dB (25 essais, `coh_marge_10wpm_snr-12`) et confirmation multi-SNR
Défaut (seg 2500, hop 500, fciq 3, fcpow 3, fcpre 1800, marge 0,21) : 43,9 % à −12 dB. Meilleurs essais : **0,0 %** (seg 1600,
hop 650, fciq 9,24, fcpow 3,97, fcpre 2585, decay 0,999796, startref 170, marge 0,218), 3,7 % (seg 2500, hop 900, fciq 9,3,
fcpow 4,9, fcpre 2185, startref 180, marge 0,192), 7,3 %, 9,8 %. Tendance : fc I/Q **nettement plus élevée** (≈ 8–9 Hz vs 3), fc puissance
≈ 3–5 Hz, pré-filtre plus large (≈ 2200–2600 Hz), startref 170–200 ms, marge ≈ 0,19–0,26. (Un seul essai à 0 % sur ≈ 97 caractères : à
confirmer, ±4 pts de dispersion.)

Confirmation (`bench/coh_confirm.sh`, 10 WPM, 165 s/point, compensé en niveau, `--nospace`) avec les meilleurs jeux de chaque étude
(`data/coh/curve_coh_opt_{otsu,marge}_10wpm.csv`) :

| SNR (dB) | 0 | −10 | −15 | −20 |
|---|---|---|---|---|
| Marge, défaut (passe 1) | 4,9 % | 41,5 % | 58,5 % | 76,8 % |
| Otsu pur, défaut (passe 2) | 45,1 % | 28,5 % | 67,5 % | 78,0 % |
| **Marge optimisée** (−12 dB) | 0,0 % | 5,7 % | 43,9 % | 74,0 % |
| **Otsu optimisé** (−16 dB) | 0,0 % | **0,0 %** | **26,8 %** | 72,0 % |

Conclusions : (1) l'optimisation des filtres change tout (Marge −10 dB : 41,5 → 5,7 %) ; (2) Otsu réglé (omargin −0,067, osmooth 0,81,
fenêtre 13 s, seg 4500, hop 300, fcpow 4,8) devient meilleur que Marge réglé de −10 à −15 dB, alors qu'il est pire que Marge aux paramètres
d'origine : l'avantage vient surtout du lissage des seuils (osmooth) et du filtrage, moins d'Otsu lui-même ; (3) à −20 dB les deux sont à ≈ 72–74 %
(limite de l'approche à 10 WPM avec ≈ 140 caractères/point). Limites : un seul SNR d'optimisation, ~100 caractères/essai, un seul jeu confirmé par
algorithme ; la dynamique d'entrée n'a pas été re-mesurée avec les jeux optimisés (le décodeur est invariant en niveau grâce au maximum glissant ;
l'impact d'un `decay` plus lent n'a pas été vérifié).

## État de fin de session (19:10)
Décodeur flashé avec Morse_decode_coherent 1.7.1-bench (OOK V2.0 non remis, conforme à la consigne) ; réglages courants en RAM = jeu Marge
optimisé (perdus au reset/flash). Codeur : gain 0,05, identité vérifiée sur les deux cartes. Modifications du sous-module (branche locale
`bench-otsu`) et fichiers `bench/coh_*`, `data/coh/` : **non commités, rien poussé** ; le dépôt de l'utilisateur n'a pas été modifié en amont.

## 2026-10-06 00:25 — Phase 5.1/5.2 : dynamique d'entrée de l'Otsu optimisé, avec et sans maximum glissant (firmware 1.7.2-bench)
Jeu Otsu retenu (seg 4500, hop 300, fciq 3,99, fcpow 4,82, fcpre 1271, startref 140, dvar 1, owin 13 s, omargin −0,067, osmooth 0,81),
SNR −5 dB, 10 WPM, 110 s/point, niveaux +6 … −48 dB par pas de 6 (gain encodeur 0,0998 … 0,0002), `data/coh/level_coh_opt_norm{1,0}_10wpm.csv` :

| Niveau (dB) | +6 | 0 | −6 | −12 | −18 | −24 | −30 | −36 | −42 | −48 |
|---|---|---|---|---|---|---|---|---|---|---|
| CER, avec normalisation (`norm 1`) | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| CER, sans normalisation (`norm 0`) | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

(CER en %, ≈ 95–98 caractères par point.) Dynamique (CER ≤ 10 %) : **≥ 54 dB dans les deux cas** (la mesure s'arrête à −48 dB, le
bas de la plage n'est donc pas atteint) ; perte due au retrait du maximum glissant : **0 dB**. Critère (dynamique > 35 dB ou perte
< 10 dB) rempli → **le maximum glissant est retiré** (`norm 0` : puissance brute, histogramme log 1e-6…2 sur √puissance, pas de repli Marge :
aucune décision avant le premier seuil Otsu à 3 s). Marge est abandonné comme méthode de décision.
Nota : l'Otsu aux paramètres d'origine (non optimisé) était déjà indépendant du niveau (passe 2) ; ici le jeu optimisé le reste.
Optuna Otsu sans `tau` à −10 dB lancé à 00:09 (`coh_otsu_norm0_snr-10`, amorcé avec les 8 meilleurs jeux des études précédentes).

## 2026-10-06 01:21 — Optuna Otsu sans normalisation à −10 dB : saturé, arrêté
31 essais (`coh_otsu_norm0_snr-10`, ≈ 95 caractères/essai) dont **16 à 0 %** et 19 à ≤ 3 % (défaut : 43,9 %). Les 8 jeux issus des études
précédentes (amorçage) sont presque tous à 0 % sans normalisation : la normalisation n'apportait rien. L'étude est interrompue (objectif saturé) ;
`bench/coh_confirm_multi.py` re-mesure les 5 meilleurs jeux 3 fois × 165 s à −10 dB (nouvelle séquence/bruit à chaque répétition), puis étude à −12 dB (jusqu'à 06:15).

## 2026-10-06 02:17 — Phase 5.3 : confirmation multi-séquences à −10 dB, sans normalisation (`data/coh/confirm_norm0_snr-10.{csv,json}`)
5 meilleurs jeux de l'étude, 3 répétitions × 165 s chacune (reset + nouvelle réalisation du bruit), 10 WPM, ≈ 125 caractères par mesure. CER (%) :

| Jeu | rép. 1 | rép. 2 | rép. 3 |
|---|---|---|---|
| A : seg 4900, hop 700, fciq 6,25, fcpow 9,20, fcpre 1427, startref 200, owin 28 s, omargin −0,077, osmooth 0,65 | 0 | 0 | **0** |
| B : seg 4500, hop 300, fciq 3,98, fcpow 4,82, fcpre 1272, startref 140, owin 13 s, omargin −0,067, osmooth 0,81 (jeu retenu de l'étude −16 dB) | 0 | 0 | **0** |
| C : seg 2600, hop 400, fciq 3,33, fcpow 9,62, fcpre 1733, startref 100, owin 24 s, omargin −0,160, osmooth 0,73 | 0 | 2,4 | 0,8 |
| D : seg 5600, hop 800, fciq 5,78, fcpow 8,82, fcpre 1799, startref 200, owin 23 s, omargin −0,249, osmooth 0,87 | 0 | 0 | 1,6 |
| E : seg 4800, hop 1000, fciq 5,62, fcpow 8,46, fcpre 1582, startref 200, owin 29 s, omargin −0,185, osmooth 0,85 | 0,8 | 0,8 | 0 |

→ **0 % confirmé sur 3 séquences indépendantes à −10 dB** pour A et B (≈ 375 caractères chacun), sans maximum glissant. Étude Optuna à −12 dB
(`coh_otsu_norm0_snr-12`) démarrée à ≈ 02:11, amorcée avec ces jeux (le jeu B y donne 2,4 % au premier essai) ; arrêt prévu à 06:15.

## 2026-10-06 07:17 — Phase 5.4 : Optuna −12 dB (norm 0) et confirmation multi-séquences (`data/coh/optuna_coh_otsu_norm0_snr-12.*`, `confirm_norm0_snr-12.{csv,json,log}`)
- Étude : 109 essais (02:08 → 06:15), amorcée avec 4 jeux confirmés à −10 dB. ≈ 12 essais à 0 % sur une mesure unique de ≈ 97 caractères
  (dispersion ±4 points → ces 0 % isolés sont en grande partie de la chance de tirage).
- Confirmation : 5 meilleurs jeux × 3 répétitions × 165 s (≈ 145 caractères chacune). CER moyen / max :

| Rang | seg/hop | fciq/fcpow | owin | omargin/osmooth | CER moyen | CER max |
|---|---|---|---|---|---|---|
| 1 | 4700/650 | 5,75/7,48 | 8000 | −0,120/0,77 | **1,08 %** | 3,25 % |
| 2 | 4400/800 | 7,97/4,98 | 5000 | −0,058/0,86 | 1,63 % | 4,07 % |
| 3 | 4400/650 | 4,80/10,23 | 10000 | −0,053/0,81 | 1,90 % | 4,07 % |
| 4 | 3900/650 | 9,64/4,22 | 9000 | −0,033/0,88 | 2,17 % | 5,69 % |
| 5 | 4300/650 | 6,06/12,96 | 5000 | −0,099/0,76 | 7,05 % | 8,13 % |

→ **0 % n'est pas atteint de façon reproductible à −12 dB** (meilleur : 1,1 % en moyenne, 0 % sur 1 répétition sur 3 environ) ; −10 dB reste la limite
« 0 % confirmé » (jeux A et B). Pour les essais de suivi de fréquence on utilise le jeu B (−10 dB, 0/0/0 %).

## 2026-10-06 08:16 — Phase 5.5 : suivi de fréquence, essai statique (firmware 1.7.2-bench avec suivi, jeu B, norm 0, SNR −5 dB, 10 WPM, gain 0,0091)
Mesure `bench/coh_freq.py static` (`data/coh/freq_static.{csv,log}`), 110 s par point (~97 caractères, dispersion ±4 points). `foff` = indicateur de décalage (Hz) lu par
la commande `foff`, `fcorr` = correction appliquée par le suivi (Hz).

| Écart encodeur | track 0 : CER / foff | track 1 : CER / foff / fcorr |
|---|---|---|
| 0 Hz | 0 % / +0,1 | 0 % / 0,0 / −0,06 |
| +3 Hz | 2,4 % / +2,7 | 0 % / +2,5 / +2,48 |
| −3 Hz | 0 % / −2,6 | 2,4 % / −2,4 / −2,21 |
| +6 Hz | **100 %** (29 car.) / +5,2 | **0 %** / +5,1 / +4,75 |
| −6 Hz | **100 %** (23 car.) / −5,3 | **0 %** / −5,3 / −5,39 |
| +10 Hz | 77 % / +6,7 | 34 % / +7,5 / +7,91 |
| −10 Hz | 78 % / −7,5 | 59 % / −7,2 / −6,21 |
| +15 Hz | 76 % / +5,2 | 74 % / +5,5 / +6,19 |
| −15 Hz | 74 % / −4,9 | 76 % / −4,3 / −4,35 |

Conclusions : (1) sans suivi la tolérance statique est ≈ ±3 Hz ; (2) le suivi la porte à **≥ ±6 Hz** (0 %) ; (3) au-delà (±10, ±15 Hz) l'indicateur est
sous-estimé (fenêtre de Hann de 100 ms : réponse atténuée vers la région nulle à ≈ 19 Hz, portage par le seuil de porte 0,3·pic) et le suivi ne converge pas
complètement. La plage utile de l'indicateur sans suivi va jusqu'à ≈ ±6 Hz (lecture fidèle à ≈ 10 %), au-delà elle sature vers ≈ 5–7 Hz.
Essai de dérive progressive (12 Hz sur 300 s) lancé à 08:16.

## 2026-10-06 08:31 — Phase 5.5 : dérive progressive 0 → +12 Hz sur 300 s (`data/coh/freq_drift.{csv,log}`, jeu B, SNR −5 dB)
| Suivi | CER | Caractères | fcorr final | foff final | Observation |
|---|---|---|---|---|---|
| track 0 | **47,3 %** | 355 | — | +7,4 (sature) | texte propre ≈ 1 min puis décrochage (≈ +3…4 Hz d'écart) : sortie en E/T parasites |
| track 1 | **4,9 %** | 264 | +5,2 | +6,2 | texte propre sur ≈ 4 min ; erreurs seulement dans la dernière minute (écart > ≈ 10 Hz, hors plage d'acquisition) |

→ le suivi de fréquence divise le CER de la dérive par 10 et prolonge le décodage correct de ≈ 1 min (écart ≈ 3 Hz) à ≈ 4 min (écart ≈ 9–10 Hz). Limite : la fenêtre de Hann de
100 ms atténue le phaseur au-delà de ≈ ±8 Hz et l'indicateur sature (≈ 7 Hz) ; le suivi suit une dérive lente (≈ 0,04 Hz/s ici) mais ne rattrape pas un décalage statique > ≈ 8 Hz.
Comportement par défaut (track 0) : non modifié.

## 2026-10-06 08:50 — Phase 5.5 : variante porte 0,1 rejetée ; clôture phase 5 (5.6)
- Porte 0,3·pic → 0,1·pic (`data/coh/freq_static_gate01.{csv,log}`, track 1, −5 dB) : +10 Hz 59 %, −10 Hz 51 %, +15 Hz 77 %, −15 Hz 78 % (vs 34/59/74/76 % avec 0,3) → **aucune amélioration, 0,3 conservé** (firmware reflashé avec 0,3 à 08:52).
  La plage d'acquisition (≈ ±6…8 Hz) est limitée par la fenêtre de Hann de seg 4500 (100 ms), pas par le seuil de porte.
- État final : firmware `Morse_decode_coherent` 1.7.2-bench sur le décodeur (défauts : algo 0, norm 1, track 0 → comportement historique ; jeu Otsu/norm 0 à appliquer par `set`).
  Les deux cartes vérifiées par by-id (décodeur 17752810 : 1.7.2-bench ; codeur 17765010 : gain 0,05). Code (tracking, norm) non commité dans le sous-module ; aucun push.
- Synthèse phase 5 : abandon de la marge et du maximum glissant (dynamique ≥ 54 dB inchangée) ; Otsu seul 0 % confirmé à −10 dB (jeux A, B), ≈ 1 % à −12 dB ; suivi de fréquence : ±3 → ±6 Hz statique, dérive 12 Hz/300 s 47 % → 4,9 %.

## 2026-10-06 — Synthèse des campagnes Optuna : paramètres, zones de recherche, valeurs retenues
Script `bench/coh_optuna.py` (TPE d'Optuna, graine 1, `n_startup` 12 ; défaut enqueué en essai 0 puis jeux d'amorçage). 10 WPM, gain codeur 0,0091 (crête ADC ≈ 0,09), 110 s par essai + 20 s de stabilisation
(≈ 95–100 caractères, dispersion ≈ ±4 points ; `--nospace`). Unités : `seg`, `hop` en échantillons (fs 43 200 Hz) ; `owin` en ms ; `fc*` en Hz ; `decay` = exp(−(hop/43200)/τ).
Le défaut est celui du firmware d'origine (seg 2500, hop 500, fciq 3, fcpow 3, fcpre 1800, τ 23,1 s, startref 100, marge 0,21 ; Otsu : owin 10 000, omargin 0, osmooth 0).

| Paramètre | Zone de recherche | Étude 1 Otsu −10 dB (norm 1, 24 essais) | Étude 2 Otsu −16 dB (norm 1, 34 essais) | Étude 3 Marge −12 dB (norm 1, 25 essais) | Étude 4 Otsu −10 dB (norm 0, 31 essais) | Étude 5 Otsu −12 dB (norm 0, 109 essais) |
|---|---|---|---|---|---|---|
| `seg` | entier 800 … 6000, pas 100 | 3600 | 4500 | 1600 | A 4900 · B 4500 | **4700** |
| `hop` (≤ seg) | entier 100 … 1000, pas 50 | 750 | 300 | 650 | A 700 · B 300 | **650** |
| `tau` (→ `decay`) | 2 … 120 s, log (seulement si norm 1 ; sinon fixe, sans effet) | 7,3 s | 53,8 s | 73,7 s | sans objet (norm 0) | sans objet |
| `fciq` (passe-bas I/Q) | 0,8 … 12 Hz, log | 5,13 | 3,98 | 9,24 | A 6,25 · B 3,98 | **5,75** |
| `fcpow` (passe-bas puissance) | 0,8 … 14 Hz, log | 8,72 | 4,82 | 3,97 | A 9,20 · B 4,82 | **7,48** |
| `fcpre` (pré-filtre) | 1000 … 4000 Hz, log | 1026 | 1272 | 2585 | A 1427 · B 1272 | **1190** |
| `startref` | entier 60 … 200, pas 10 | 170 | 140 | 170 | A 200 · B 140 | **200** |
| `marge` (algo 0 seulement) | 0,03 … 0,5 | — | — | 0,218 | — | — |
| `dvar` (algo 1) | entier 0 … 1 | 1 | 1 | — | 1 | **1** |
| `owin` (algo 1, fenêtre Otsu) | entier 5000 … 30 000 ms, pas 1000 | 24 000 | 13 000 | — | A 28 000 · B 13 000 | **8000** |
| `omargin` (algo 1) | −0,3 … +0,3 | −0,132 | −0,067 | — | A −0,077 · B −0,067 | **−0,120** |
| `osmooth` (algo 1) | 0 … 0,9 | 0,710 | 0,808 | — | A 0,646 · B 0,808 | **0,766** |
| CER du meilleur essai (mesure de recherche) | — | 0 % (−10 dB) | 39 % (−16 dB) | 0 % (−12 dB) | 0 % (×16 essais) | 0 % (×18 essais) |
| Confirmation indépendante | — | — | courbe : 0 % à −10 dB, 26,8 % à −15 | courbe : 5,7 % à −10, 43,9 % à −15 | A, B : 0/0/0 % à −10 dB (3×165 s) | **1,1 % moyen à −12 dB** (3×165 s) |

Notes : les valeurs « meilleur essai » des études 1–3 sont celles du meilleur essai brut ; pour les études 4–5, les valeurs retenues viennent de la **confirmation multi-séquences**
(5 meilleurs jeux × 3 répétitions × 165 s), car des dizaines d'essais à 0 % sur ≈ 97 caractères ne discriminent plus. Études 4 et 5 : sans normalisation (`set norm 0`, plus de τ), amorcées avec les jeux
des études précédentes. L'étude Marge à −10 dB prévue initialement n'a pas été menée (remplacée par la Marge à −12 dB).

### Jeu retenu à −12 dB (Otsu, `norm 0`, 10 WPM)
Meilleur jeu confirmé (CER moyen 1,08 %, max 3,25 % sur 3 × 165 s à −12 dB ; 0 % attendu à −10 dB, à revérifier : voir revalidation) :
`set norm 0;set algo 1;set seg 4700;set hop 650;set fciq 5.749;set fcpow 7.480;set fcpre 1190.2;set decay 0.999349;set startref 200;set dvar 1;set owin 8000;set omargin -0.120;set osmooth 0.766`
(copie dans `data/coh/freq_pre_best12.txt`). Non adopté comme défaut du firmware (les défauts restent `algo 0`, `norm 1`, `track 0`) ; à appliquer par `set` après chaque flash ou reset.
Revalidation de ce jeu (courbe CER/SNR, dynamique, suivi de fréquence) lancée à 11:27 (`bench/coh_chain5.sh`, `data/coh/campaign_reval12.log`).

## 2026-10-06 12:41 — Revalidation du jeu retenu à −12 dB (norm 0, Otsu ; firmware 1.7.2-bench ; `bench/coh_chain5.sh`, `data/coh/campaign_reval12.log`)
Jeu : seg 4700, hop 650, fciq 5,749, fcpow 7,480, fcpre 1190,2, startref 200, owin 8000, omargin −0,120, osmooth 0,766 (`data/coh/freq_pre_best12.txt`). 10 WPM.

**Courbe CER vs SNR** (niveau compensé, crête ADC 0,09, 165 s/point, une passe, `--nospace`, `data/coh/curve_coh_best12_10wpm.csv`) :
| SNR (dB) | 0 | −6 | −10 | −12 | −14 | −16 | −20 |
|---|---|---|---|---|---|---|---|
| Jeu −12 dB | 0 % | 0 % | **0 %** | 4,9 % | 29,3 % | 58,5 % | 72,4 % |
| (réf. jeu B −16 dB, curve_coh_opt_otsu) | 0 % | – | 0 % | – | – | 26,8 % à −15 | 72,0 % |
→ 0 % jusqu'à −10 dB (une passe de ≈ 145 caractères) ; à −12 dB 4,9 % (S/I/D 2/2/2) : cohérent avec la confirmation (moyenne 1,1 %, max 3,3 %) compte tenu de la dispersion (±4 points).
Le jeu ne devient pas meilleur au-delà de −12 dB (−14 : 29 %, −16 : 59 %) ; le jeu B, optimisé à −16 dB, reste meilleur à −15/−16 dB (26,8 % à −15).

**Dynamique d'entrée** (SNR −5 dB, 110 s/point, `data/coh/level_coh_best12_10wpm.csv`) : **0 % d'erreur aux 10 niveaux, +6 … −48 dB** (n = 94…100 caractères) — dynamique ≥ 54 dB inchangée, la limite
basse n'est toujours pas atteinte (plancher de bruit de l'ADC non atteint).

**Suivi de fréquence, statique** (SNR −5 dB, 110 s/point, `data/coh/freq_static_best12.csv`) :
| Écart | track 0 : CER / foff | track 1 : CER / foff / fcorr |
|---|---|---|
| 0 Hz | 0 % / +0,13 | 0 % / −0,11 / −0,26 |
| +6 Hz | 48,8 % / +5,2 | **0 %** / +5,3 / +5,38 |
| −6 Hz | 34,1 % / −5,1 | **0 %** / −5,3 / −5,03 |
**Dérive 0 → +12 Hz sur 300 s** (`data/coh/freq_drift_best12.csv`) : track 0 : 36,6 % (320 caractères) ; **track 1 : 0,4 %** (262 caractères, fcorr final +6,15, foff +6,3).

**Comparaison avec le jeu B** (−16 dB) : même plage de suivi (±6 Hz statique) ; dérive 36,6 % → 0,4 % (jeu B : 47,3 % → 4,9 %) ; dynamique identique (0 % de +6 à −48 dB) ; courbe : 0 % à −10 dB pour les deux, jeu −12 dB 4,9 % à −12 dB.
Le jeu −12 dB (fciq 5,7, fcpow 7,5) est un peu plus rapide que le jeu B (fciq 4,0, fcpow 4,8) : meilleur suivi de dérive, un peu moins bon à −15/−16 dB. Une seule passe par point (±4 points).
Les deux cartes vérifiées après la chaîne (by-id, gain codeur 0,05).

## 2026-10-06 20:30 — 15 WPM : niveau à 0 % de CER, puis Optuna 2 dB plus bas (norm 0, Otsu ; firmware 1.7.2-bench)
Demande : « optimisation Optuna à 15 WPM, trouver le niveau où l'on atteint 0 % de CER et optimiser 2 dB plus bas ». 15 WPM = `set_speed_15wpm()` du codeur (point ≈ 80 ms contre 120 ms à 10 WPM). Mêmes réglages de banc que la synthèse
ci-dessus (gain codeur 0,0091, `--nospace`, `norm 0`, `algo 1`). Le jeu −12 dB retenu à 10 WPM (seg 4700) ne donne **aucun niveau à 0 %** à 15 WPM (`data/coh15/curve_coh_best12_15wpm.csv`) : fenêtre `seg` trop longue
par rapport au point de 80 ms. D'où trois phases : **A** Optuna exploratoire à −6 dB pour obtenir un jeu adapté à 15 WPM, **B** courbes CER/SNR des meilleurs jeux pour fixer le niveau X à 0 %, **C** Optuna à X − 2 dB.

### Phase B — courbes CER/SNR à 15 WPM (165 s par point, `bench/coh_chain6.sh`, `data/coh15/curve_coh15_t{2,14,20}.csv`)
| Jeu (essai de A) | 0 dB | −6 dB | −8 dB | −10 dB | −12 dB |
|---|---|---|---|---|---|
| essai 2 | 0 % | 0,98 % | **0 %** | 2,4 % | 11,7 % |
| essai 14 | — | — | **0 %** | 1,5 % | 17,6 % |
| essai 20 | — | — | 2,9 % | 4,9 % | 19,5 % |

**X = −8 dB** (CER 0 % pour deux jeux ; −6 dB de l'essai 2 à 0,98 % : dispersion de mesure ≈ ±1 point à ≈ 215 caractères). Phase C visée : **−10 dB**.

### Paramètres optimisés, zones de recherche, valeurs retenues (15 WPM)
Zones de recherche identiques à celles de la synthèse (voir plus haut) : `seg` 800…6000 pas 100, `hop` 100…1000 pas 50 (≤ seg), `fciq` 0,8…12 Hz log, `fcpow` 0,8…14 Hz log, `fcpre` 1000…4000 Hz log,
`startref` 60…200 pas 10, `dvar` 0…1, `owin` 5000…30 000 ms pas 1000, `omargin` −0,3…+0,3, `osmooth` 0…0,9 ; `tau`/`decay` et `marge` hors recherche (`norm 0`, `algo 1` : `decay` sans effet). Défaut enqueué en essai 0.
Phase A : étude `coh15_otsu_norm0_snr-6` (−6 dB, 110 s + 20 s par essai, ≈ 48 caractères seulement pour les essais très mauvais, ≈ 145 sinon ; 22 essais, 15:20 → 16:10 ; amorçage : défaut seul).
Phase C : étude `coh15_otsu_norm0_snr-10` (−10 dB, 56 essais, 17:20 → 19:27 ; amorçage : défaut + jeux A 2, 14, 20, 18, 21 sans `decay`). Les 2 jeux à 0 % de C : essais 47 et 53.

| Paramètre | Zone de recherche | Défaut (essai 0) | Phase A (−6 dB) : essai 2 · essai 14 | Phase C (−10 dB) : **retenu = essai 47** · essai 53 |
|---|---|---|---|---|
| `seg` | 800 … 6000, pas 100 | 2500 | 4900 · 3800 | **3400** · 3200 |
| `hop` | 100 … 1000, pas 50 | 500 | 700 · 600 | **650** · 700 |
| `fciq` (Hz) | 0,8 … 12, log | 3 | 6,25 · 7,20 | **8,955** · 5,95 |
| `fcpow` (Hz) | 0,8 … 14, log | 3 | 9,20 · 13,43 | **9,567** · 9,50 |
| `fcpre` (Hz) | 1000 … 4000, log | 1800 | 1427 · 1534 | **2517** · 2137 |
| `startref` | 60 … 200, pas 10 | 100 | 200 · 200 | **180** · 150 |
| `dvar` | 0 … 1 | 1 | 1 · 1 | **1** · 1 |
| `owin` (ms) | 5000 … 30 000, pas 1000 | 10 000 | 28 000 · 26 000 | **27 000** · 27 000 |
| `omargin` | −0,3 … +0,3 | 0 | −0,077 · −0,017 | **−0,063** · +0,045 |
| `osmooth` | 0 … 0,9 | 0 | 0,646 · 0,672 | **0,776** · 0,802 |
| CER meilleur essai (recherche) | — | 75,6 % (−6 dB) / 80,5 % (−10 dB) | 0 % (6 essais sur 22 : 2, 12, 14, 18, 20, 21) | 0 % (2 essais sur 56 : 47, 53) |
| Confirmation indépendante −10 dB (3 × 165 s) | — | — | essai 2 : 6,8 / 2,4 / 7,8 % (moy. 5,7 %) | **essai 47 : 1,46 / 2,44 / 0 % (moy. 1,30 %)** · essai 53 : 3,9 / 4,9 / 3,9 % (moy. 4,2 %) |

Autres jeux confirmés à −10 dB (la ligne « essai 2 » de A ci-dessus est l’essai 1 de C, qui rejoue ce jeu) (`data/coh15/confirm_snr-10.{csv,json,out}`, 5 jeux × 3 × 165 s) : essai 27 de C : 4,9 / 1,0 / 0 % (moy. 1,95 %) ; essai 20 de C : 6,8 / 0,5 / 8,3 % (5,2 %).
Tendance à 15 WPM : `seg` plus court (3200–4900 contre 4700 à 10 WPM, optimum 3400), `fcpre` plus haut (≈ 2500), `owin` à la limite haute (≈ 27 000 ms, borne 30 000), `startref` 150–200 ; `fciq` 6–9 Hz.
Le 0 % de la recherche (≈ 145 caractères) ne se reproduit pas à l'identique : la confirmation donne **1,3 % moyen à −10 dB** pour le meilleur jeu, contre 1,1 % moyen à −12 dB à 10 WPM — le seuil effectif à 15 WPM est environ 2 dB plus haut (−10 dB au lieu de −12 dB).

### Jeu retenu à −10 dB (15 WPM, Otsu, `norm 0`)
`set norm 0;set algo 1;set seg 3400;set hop 650;set fciq 8.955;set fcpow 9.567;set fcpre 2517.4;set decay 0.999349;set startref 180;set dvar 1;set owin 27000;set omargin -0.063;set osmooth 0.776`
(copie dans `data/coh15/pre_best15_m10.txt`). Non adopté comme défaut du firmware ; à appliquer par `set` après chaque flash.
Fichiers : `data/coh/optuna_coh15_otsu_norm0_snr-{6,10}.{csv,db,log}`, `data/coh/coh15_optuna_snr-{6,10}.out`, `data/coh15/`. Scripts : `bench/coh_chain6.sh`, `bench/coh_pre_trial.py`, `bench/coh_confirm_multi.py --wpm 15`.
Limites : un seul tirage de la graine, pas de test de dynamique ni de suivi de fréquence à 15 WPM avec ce jeu.

### Comparatif des paramètres optimums : 10 WPM contre 15 WPM (Otsu, `norm 0`)
10 WPM : jeu retenu à −12 dB (étude 5, 109 essais, 1,1 % moyen confirmé à −12 dB). 15 WPM : jeu retenu à −10 dB (phase C, 56 essais, 1,3 % moyen confirmé à −10 dB). Point Morse : 120 ms à 10 WPM, 80 ms à 15 WPM (rapport 1,5).
Les jeux « à 0 % à −10 dB » de 10 WPM (A, B de l'étude 4) sont rappelés pour mesurer la dispersion entre bons jeux.

| Paramètre | Zone de recherche | 10 WPM retenu (−12 dB) | 10 WPM jeu A (−10 dB) | 10 WPM jeu B (−10 dB) | 15 WPM retenu (−10 dB) | Rapport 15/10 (retenus) |
|---|---|---|---|---|---|---|
| `seg` (échantillons) | 800 … 6000 | 4700 (108,8 ms) | 4900 | 4500 | 3400 (78,7 ms) | ×0,72 |
| `seg` / durée du point | — | 0,91 | 0,95 | 0,87 | 0,98 | ≈ 1 : fenêtre ≈ un point |
| `hop` (échantillons) | 100 … 1000 | 650 (15,0 ms) | 700 | 300 | 650 (15,0 ms) | ×1,00 |
| `fciq` (Hz) | 0,8 … 12 | 5,75 | 6,25 | 3,98 | 8,955 | ×1,56 |
| `fcpow` (Hz) | 0,8 … 14 | 7,48 | 9,20 | 4,82 | 9,567 | ×1,28 |
| `fcpre` (Hz) | 1000 … 4000 | 1190 | 1427 | 1272 | 2517 | ×2,1 |
| `startref` | 60 … 200 | 200 | 200 | 140 | 180 | ×0,9 |
| `dvar` | 0 … 1 | 1 | 1 | 1 | 1 | = |
| `owin` (ms) | 5000 … 30 000 | 8000 | 28 000 | 13 000 | 27 000 | ×3,4 |
| `omargin` | −0,3 … +0,3 | −0,120 | −0,077 | −0,067 | −0,063 | ≈ −0,06 à −0,12 |
| `osmooth` | 0 … 0,9 | 0,766 | 0,646 | 0,808 | 0,776 | ≈ 0,65 à 0,8 |
| CER confirmé (3 × 165 s) | — | 1,1 % à −12 dB | 0 % à −10 dB | 0 % à −10 dB | 1,3 % à −10 dB | seuil ≈ +2 dB à 15 WPM |

Lecture : `hop` (≈ 15 ms), `dvar 1`, `startref` ≈ 180–200, `omargin` ≈ −0,06…−0,12 et `osmooth` ≈ 0,65…0,8 sont stables d'une vitesse à l'autre. `seg` suit la durée du point (fenêtre ≈ 0,9–1,0 point), `fciq`
(×1,56) suit la vitesse (×1,5). `fcpow` monte moins vite (×1,28). `fcpre` doublerait à 15 WPM mais la plage 1190–2517 Hz est plate à 10 WPM (jeux à 1272…2585 équivalents) : à ne pas sur-interpréter.
`owin` n'est pas discriminant : à 10 WPM des jeux à 0 % existent de 8000 à 28 000 ms, et à 15 WPM tous les bons essais sont à 25 000–29 000 ms (borne haute 30 000, à élargir si on poursuit).
Dispersion : la confirmation à −10/−12 dB classe les jeux à ≈ ±1–2 points ; ces écarts entre jeux voisins sont dans le bruit de mesure.

## 2026-10-07 03:50 — 20 WPM : niveau à 0 % de CER, puis Optuna 2 dB plus bas (norm 0, Otsu ; firmware 1.7.2-bench)
Même méthode qu'à 15 WPM (phases A, B, C), mode codeur `speed 1` (« 20 WPM » existant, point ≈ 60 ms ; `bench/rig.py set_speed_20wpm`, `--wpm 20` dans `coh_optuna.py`, `curve_levelcomp.py`, `coh_confirm_multi.py`). Gain codeur 0,0091, `--nospace`, 110 s + 20 s par essai (≈ 190 caractères par essai).

### Phase A — Optuna exploratoire à −6 dB (`coh20_otsu_norm0_snr-6`, 22:41 → 23:57, 33 essais)
Amorçage : défaut (essai 0, 75,6 %), jeu retenu 15 WPM (essai 47 de C), jeu 27 de C (15 WPM), jeux A14 et A21 de 15 WPM, jeu mis à l'échelle (seg 2500, hop 500, fciq 11, fcpow 11, fcpre 2600). **6 essais à 0 %** : 3, 5, 12, 21, 25, 29 (dont 12, 25, 29 trouvés par TPE).

### Phase B — courbes CER/SNR à 20 WPM (165 s par point, `bench/coh_chain7.sh`, `data/coh20/curve_coh20_t{12,25,29}.csv`)
| Jeu (essai de A) | 0 dB | −6 dB | −8 dB | −10 dB | −12 dB |
|---|---|---|---|---|---|
| essai 12 | 0 % | 0 % | 0,35 % | 4,9 % | 30,3 % |
| essai 25 | — | — | 1,0 % | 12,2 % | 33,1 % |
| essai 29 | — | — | **0 %** | 9,4 % | 37,0 % |

**X = −8 dB** (CER 0 % pour l'essai 29, 0,35 % pour l'essai 12 ; ≈ 288 caractères par point). Phase C : **−10 dB**.

### Phase C — Optuna à −10 dB (`coh20_otsu_norm0_snr-10`, 00:41 → 02:47, 56 essais)
Amorçage : défaut + jeux 12, 29, 25, 21, 3, 5 de A (sans `decay`). **Aucun essai à 0 %** : meilleur #1 (= jeu 12 de A) 3,05 % ; suivants #22 4,9 %, #23/#44/#48 5,5 %. Confirmation : 5 jeux × 3 × 165 s à −10 dB (`--cermax 0,07`, `data/coh20/confirm_snr-10.{csv,json,out}`).

| Essai de C | CER en 3 mesures | Moyenne |
|---|---|---|
| **#23** | 8,0 / 9,1 / 7,3 % | **8,1 %** |
| #1 | 9,4 / 10,6 / 8,4 % | 9,5 % |
| #22 | 8,0 / 10,8 / 10,8 % | 9,9 % |
| #48 | 15,0 / 8,7 / 8,9 % | 10,9 % |
| #44 | 18,7 / 10,1 / 7,0 % | 11,9 % |

Les essais de recherche (3–5 %) sont nettement meilleurs que leur confirmation (≈ 8–12 %) : sur-ajustement au bruit de mesure ; à −10 dB et 20 WPM le niveau réel est ≈ 8 % contre 1,3 % à 15 WPM.

### Paramètres optimisés, zones de recherche, valeurs retenues (20 WPM)
Zones de recherche inchangées (voir synthèse 10 WPM) ; `tau`/`decay` et `marge` hors recherche (`norm 0`, `algo 1`).

| Paramètre | Zone de recherche | Défaut | A (−6 dB) : essai 12 · essai 29 · essai 25 | C (−10 dB) : **retenu #23** · #1 · #22 |
|---|---|---|---|---|
| `seg` | 800 … 6000, pas 100 | 2500 | 2200 · 2300 · 2000 | **3000** · 2200 · 1700 |
| `hop` | 100 … 1000, pas 50 | 500 | 250 · 200 · 300 | **300** · 250 · 250 |
| `fciq` (Hz) | 0,8 … 12, log | 3 | 7,96 · 10,94 · 7,31 | **10,907** · 7,96 · 11,58 |
| `fcpow` (Hz) | 0,8 … 14, log | 3 | 12,22 · 12,74 · 10,40 | **12,253** · 12,22 · 10,79 |
| `fcpre` (Hz) | 1000 … 4000, log | 1800 | 3556 · 2233 · 3753 | **2655** · 3556 · 3832 |
| `startref` | 60 … 200, pas 10 | 100 | 180 · 170 · 190 | **180** · 180 · 200 |
| `dvar` | 0 … 1 | 1 | 1 · 1 · 1 | **1** · 1 · 1 |
| `owin` (ms) | 5000 … 30 000, pas 1000 | 10 000 | 30 000 · 28 000 · 24 000 | **26 000** · 30 000 · 21 000 |
| `omargin` | −0,3 … +0,3 | 0 | −0,027 · −0,094 · −0,028 | **−0,028** · −0,027 · −0,006 |
| `osmooth` | 0 … 0,9 | 0 | 0,750 · 0,667 · 0,471 | **0,277** · 0,750 · 0,548 |
| CER (recherche) | — | 75,6 % (−6 dB) | 0 % (6 essais sur 33) | aucun 0 % ; meilleur 3,05 % (#1) |
| Confirmation −10 dB (3 × 165 s) | — | — | — | **#23 : 8,1 %** · #1 : 9,5 % · #22 : 9,9 % |

Limites de la zone de recherche à 20 WPM : `fcpow`, `fciq`, `fcpre` et `owin` des bons essais se rapprochent des bornes hautes (12,3 et 11,6 Hz contre 14 et 12 ; 3,8 kHz contre 4 ; `owin` jusqu'à 30 000 ms) ; élargir ces zones si la campagne se poursuit.

### Jeu retenu à −10 dB (20 WPM, Otsu, `norm 0`)
`set norm 0;set algo 1;set seg 3000;set hop 300;set fciq 10.907;set fcpow 12.253;set fcpre 2654.5;set decay 0.999699;set startref 180;set dvar 1;set owin 26000;set omargin -0.028;set osmooth 0.277`
(copie dans `data/coh20/pre_best20_m10.txt`). Pour une utilisation à −8 dB (0 %), le jeu 29 de A convient (`bench/coh_pre_trial.py data/coh/optuna_coh20_otsu_norm0_snr-6.csv 29`). Non adopté comme défaut du firmware.
Fichiers : `data/coh/optuna_coh20_otsu_norm0_snr-{6,10}.{csv,db,log}`, `data/coh/coh20_optuna_*.out`, `data/coh20/`, `bench/coh_chain7.sh`.

## 2026-10-07 04:50 — Comparatif 10 / 15 / 20 WPM, décodeur cohérent (jeux retenus de chaque vitesse, norm 0, Otsu)
Courbes CER/SNR à niveau compensé (`bench/coh_chain8.sh`, `data/coh20/curve_coh_retained_{10,15,20}wpm.csv`, 165 s par point, mêmes SNR, `--nospace`, un seul tirage par point :
dispersion ≈ ±1 point à CER faible, davantage à CER fort). Chaque vitesse est mesurée avec son propre jeu retenu (10 WPM : optimisé à −12 dB ; 15 WPM : à −10 dB ; 20 WPM : à −10 dB).

### Résultats à faible SNR (CER %)
| SNR | 10 WPM | 15 WPM | 20 WPM |
|---|---|---|---|
| −6 dB | 0 | 0 | 0 |
| −8 dB | 0 | 0 | 0,7 |
| −10 dB | 0 | 0,5 | 4,9 |
| −12 dB | 1,6 | 10,7 | 29,3 |
| −14 dB | 32,5 | 39,0 | 59,9 |
| Caractères par point | ≈ 143 | ≈ 215 | ≈ 290 |
| SNR du 1er CER > 1 % | −12 dB | −10/−12 dB | −8/−10 dB |

Le seuil de décodage recule d'environ 2 dB à chaque cran de vitesse (10 → 15 → 20 WPM : limite à 0 % vers −10 → −8 → −6/−8 dB) : à puissance de bruit constante par Hz, le rapport signal/bruit dans la bande utile varie comme la bande nécessaire (∝ vitesse), soit +1,8 dB de 10 à 15 WPM et +1,2 dB de 15 à 20 WPM, plus la perte d'intégration due à des fenêtres plus courtes.

### Comparatif des meilleurs paramètres (valeurs retenues)
| Paramètre | Zone de recherche | 10 WPM (−12 dB) | 15 WPM (−10 dB) | 20 WPM (−10 dB) |
|---|---|---|---|---|
| `seg` (échantillons) | 800 … 6000 | 4700 (108,8 ms) | 3400 (78,7 ms) | 3000 (69,4 ms) |
| `seg` / durée du point | — | 0,91 | 0,98 | 1,16 |
| `hop` | 100 … 1000 | 650 (15,0 ms) | 650 (15,0 ms) | 300 (6,9 ms) |
| `fciq` (Hz) | 0,8 … 12 | 5,75 | 8,955 | 10,907 |
| `fcpow` (Hz) | 0,8 … 14 | 7,48 | 9,567 | 12,253 |
| `fcpre` (Hz) | 1000 … 4000 | 1190 | 2517 | 2655 |
| `startref` | 60 … 200 | 200 | 180 | 180 |
| `dvar` | 0 … 1 | 1 | 1 | 1 |
| `owin` (ms) | 5000 … 30 000 | 8000 | 27 000 | 26 000 |
| `omargin` | −0,3 … +0,3 | −0,120 | −0,063 | −0,028 |
| `osmooth` | 0 … 0,9 | 0,766 | 0,776 | 0,277 |
| CER confirmé (3 × 165 s) | — | 1,1 % à −12 dB | 1,3 % à −10 dB | 8,1 % à −10 dB |

Tendances : `fciq` et `fcpow` augmentent avec la vitesse (×1,9 et ×1,6 de 10 à 20 WPM ; la bande I/Q doit suivre le débit de manipulation, les bons essais à 20 WPM touchent presque la borne haute de la zone) ; `seg` diminue
(4700 → 3000, mais moins vite que le point : 0,9 → 1,2 point) ; `hop` à 20 WPM passe à 300 (la modulation est plus rapide, il faut échantillonner plus finement) ; `fcpre` ≈ 2,5–2,7 kHz à 15 et 20 WPM ;
`startref` ≈ 180–200 et `dvar` = 1 stables ; `omargin` se rapproche de 0 ; `owin` ≈ 26 000–27 000 ms à 15/20 WPM (borne haute 30 000 ms). Les jeux voisins sont indiscernables dans le bruit de mesure ; seules ces tendances sont robustes.

## 2026-10-07 10:35 — Comparatif côte à côte cohérent vs K4ICY (V3.0 faithful 0, jeux retenus à 10 / 15 / 20 WPM)
K4ICY : études Optuna `k4_otsu_{10,15,20}wpm_snr-10-12` (60 s, −10/−12 dB), courbes `data/k4wpm/curve_k4_retained_{10,15,20}wpm.csv` (165 s/point) ; détail des paramètres K4ICY dans `Morse_decode_V_3_0_K4ICY_Otsu/STATUS.md` (section du 2026-10-07 10:30).

| CER % | 10 WPM cohérent | 10 WPM K4ICY | 15 WPM cohérent | 15 WPM K4ICY | 20 WPM cohérent | 20 WPM K4ICY |
|---|---|---|---|---|---|---|
| −6 dB | 0 | 0,8 | 0 | 1,0 | 0 | 4,5 |
| −8 dB | 0 | 0,0 | 0 | 2,4 | 0,7 | 10,2 |
| −10 dB | 0 | 12,2 | 0,5 | 9,8 | 4,9 | 26,8 |
| −12 dB | 1,6 | 35,8 | 10,7 | 28,3 | 29,3 | 41,1 |
| −14 dB | 32,5 | 62,8 | 39,0 | 47,3 | 59,9 | 62,2 |

Le cohérent gagne ≈ 2–4 dB : 0 % jusqu'à −10 dB à 10 WPM (K4ICY : plafond à −8 dB), 0,5 % contre 9,8 % à −10 dB à 15 WPM, 4,9 % contre 26,8 % à 20 WPM. L'écart se referme à −14 dB (nul à 20 WPM).
Le K4ICY n'a qu'un jeu de réglages quasi plat (Q = 45 constant, `navg` 6 → 4 → 3, signal bins 20–22) alors que le cohérent a des constantes de temps qui suivent la vitesse (`seg` 4700 → 3000, `fciq` 5,7 → 10,9 Hz, `fcpow` 7,5 → 12,3 Hz, `hop` 650 → 300) : plus performant, mais plus sensible à l'adaptation par vitesse.
Les deux dégradent avec la vitesse (≈ −2 dB de seuil par cran pour le cohérent ; K4ICY : −8 dB à 10/15 WPM, < −6 dB à 20 WPM).

## 2026-10-08 — Variante ML (vraisemblance maximale après la décision Otsu) : intégrée et comparée (NON committé)
- Algorithme : `ml_morse.h` (copie de `ml/ml_morse.h`, sans dépendance Arduino). Viterbi sur l'arbre Morse appliqué au flux marque/espace issu de la décision Otsu : durées gaussiennes autour de k·T ± δ (point/trait 1T/3T ; espaces 1T/3T/≥7T), T et biais δ suivis par NLMS (recherche en grille à l'accrochage), fusion de 3 événements pour absorber un parasite (pénalité `mlglitch` = 8 nats), a priori de lettres, décodage à retard fixe (6 événements), purge après un long silence. Réglages par défaut : `mlsigma` 30 ms, `mlglitch` 8 (choisis sur un test PC synthétique `ml/ml_host.cpp`, pas sur le banc).
- Commandes série : `set ml 0|1|2` (0 = classique seul, 1 = ML remplace le classique, 2 = duel : classique en MAJUSCULES et ML en minuscules dans le log, pour une comparaison appariée sur le même signal), `set mlsigma <ms>`, `set mlglitch <nats>` ; `status` affiche `ml=`, T, δ, nombre de caractères/glitchs. Défaut : `ml 0`.
- Comparatif apparié (`bench/ml_ab_curve.py` via `bench/ml_chain1.sh`, log `data/ml/campaign_ml_chain1.log`, CSV `data/ml/ab_*.csv`) : 10/15/20 WPM, SNR −6…−14 dB, niveau compensé (crête 0,09), `--nospace`, 150 s/point (+30 s de stabilisation), 2 blocs ; les deux CER viennent du même signal.

| CER % classique / ML | −6 dB | −8 dB | −10 dB | −12 dB | −14 dB |
|---|---|---|---|---|---|
| 10 WPM | 0 / 0 | 0 / 0 | 0 / 0 | 4,1 / 0,8 | 26,0 / 14,6 |
| 15 WPM | 0 / 0 | 0 / 0 | 1,5 / 1,5 | 18,3 / 8,8 | 45,9 / 35,1 |
| 20 WPM | 0 / 0 | 0,6 / 0,6 | 6,9 / 4,3 | 28,9 / 26,4 | 55,4 / 50,6 |

- Jeux de paramètres du cohérent : ceux de chaque vitesse (`data/coh/freq_pre_best12.txt`, `data/coh15/pre_best15_m10.txt`, `data/coh20/pre_best20_m10.txt`), vérifiés dans le log. Ils ont été optimisés pour le décodeur classique.
- Lecture : ML ne dégrade jamais ; il repousse le seuil de ≈ 1–2 dB à 10 et 15 WPM (−12 dB : 4,1 → 0,8 % à 10 WPM, 18,3 → 8,8 % à 15 WPM), gain faible à 20 WPM. Il ne rattrape pas les caractères perdus dans le bruit (−14 dB reste à 35–51 %).
- Limites : 2 blocs seulement ; des écarts de 1–2 points sont dans le bruit. Les réglages de ML (`mlsigma`, `mlglitch`) n'ont PAS été optimisés sur le banc. L'affichage TFT en mode `ml 1` n'est pas vérifié visuellement (seul le mode duel, sur le log série, a été mesuré).
- État laissé : décodeur flashé avec K4ICY V3.x + ML (ml 0 au démarrage), mais `faithful -20` encore appliqué en direct (défaut du firmware : −10) ; codeur à 20 WPM, gain 0,05.

## 2026-10-08 10:05 — Optimisation de mlsigma / mlglitch à −13 dB (10 WPM), puis des paramètres cohérent avec ML (EN COURS, NON committé)

**Méthode (étape 1)** : firmware coherent + `set mlrec 1` (trace `~<ms> <0|1>` à chaque transition de `Tone`). 6 enregistrements de 150 s
à −13 dB, 10 WPM, jeu retenu 10 WPM (`data/coh/freq_pre_best12.txt`), gain compensé 0,0098 (`bench/ml_record.py` → `data/ml/rec/s13_10_*.json`).
Rejeu hors ligne dans le MÊME `ml_morse.h` (`ml/ml_replay.cpp`, `bench/ml_replay.py`) : grilles `data/ml/opt_s13_10.csv` (grossière) et
`opt_s13_10_fine.csv`. CER sans espaces, moyenne des 6 enregistrements (≈ 125 caractères chacun).

| Décodeur | CER −13 dB |
|---|---|
| classique (Otsu) | 13,5 % (9,8 à 19,5 % selon l'enregistrement) |
| ML défauts σ 30 / pénalité 8 | 4,5 % |
| ML meilleur point (20 / 8) | 3,1 % |
| ML centre de vallée (22 / 7) | 3,4 % |

Vallée large et diagonale (σ↑ ⇒ pénalité↓) ; pénalité 0 catastrophique (49–76 %). Écarts dans la vallée ≈ bruit de mesure.
**Retenu : `mlsigma 22`, `mlglitch 7`** (défauts du firmware inchangés : 30 / 8 ; à appliquer par `set` ou à changer dans `ml_morse.h`).

**Étape 2 (en cours)** : `bench/coh_optuna.py --ml 22,7 --skip-default` (mode duel, objectif = CER du flux ML, CER classique tracé dans `note`),
étude `coh_ml_13_10wpm` (`data/coh/optuna_coh_ml_13_10wpm.{db,csv,log,out}`), −13 dB, 150 s/essai + 20 s de settle, norm 0, algo 1,
premier essai = jeu 10 WPM actuel, arrêt 14:30. Firmware : `Morse_decode_coherent.ino` + `mlrec` (modif non committée dans le sous-module).

### 2026-10-08 18:00 — Résultat : Optuna cohérent + ML à −13 dB (10 WPM) TERMINÉ
Optuna `coh_ml_13_10wpm` : 91 essais (10:04–14:32), ML fixé à σ 22 / pénalité 7, objectif = CER du flux ML. Un essai (130 car.) est trop bruité
(±1 car. = 0,8 %) : 4 essais à 0,0 % ne sont que de la chance. Région convergée : seg 5000–5900, hop 450–600, fciq 5,5–8, fcpow 7–9,
fcpre 1250–1500, startref 190–200, owin 7000–11000, omargin −0,12…−0,15, osmooth 0,82–0,89.
Confirmation (`bench/coh_confirm_ml.py`, 8 jeux × 3 rép. × 165 s, `data/coh/confirm_ml_13_10wpm.{csv,json,log}`), CER ML moyen / max :
59 : 1,9 / 4,1 % ; 78 : 2,4 / 5,7 ; 39 : 2,4 / 3,2 ; 87 : 2,4 / 3,2 ; 81 : 3,3 / 7,3 ; 69 : 4,6 / 8,9 ; 47 : 4,6 / 8,1 ; **0 (jeu 10 WPM d'avant) : 6,2 / 11,4**.
Classique sur les mêmes signaux : 10–23 %. Les 4 premiers sont ex æquo (±1,5 pt).
**Retenu : essai 59** (`data/coh/freq_pre_ml13_10wpm.txt`, inclut `mlsigma 22;mlglitch 7`) ; essai 39 équivalent et plus régulier.
Réserve : optimisé et confirmé à −13 dB / 10 WPM seulement ; non revalidé à 15/20 WPM.

### 2026-10-09 — Défauts du firmware et courbe CER vs SNR (10 WPM)
**Défauts du firmware = jeu ML 10 WPM** (1.8.0-bench 2026-10-08 ML 10WPM) : `ml 1`, mlsigma 22 / mlglitch 7, algo Otsu (algo 1, dvar 1, norm 0), seg 5000, hop 450,
fciq 8,119, fcpow 7,033, fcpre 1484,9, decay 0,999549, startref 190, owin 11000, omargin −0,148, osmooth 0,810. Commit 64f8974, branches `main` et `bench-otsu`
fusionnées (avance rapide) et poussées. Flashé et vérifié par `status`.

Courbe CER vs SNR avec ce jeu (10 WPM, niveau compensé crête ADC 0,09, 150 s/point, 2 blocs, sans espaces ; `bench/ml_ab_curve.py`,
`data/ml/curve_coh_ml13_10wpm.{csv,log}`) :

| SNR (dB) | −8 | −10 | −11 | −12 | −13 | −14 | −15 | −16 | −18 |
|---|---|---|---|---|---|---|---|---|---|
| classique | 0,0 | 0,0 | 1,2 | 6,1 | 25,8 | 32,9 | 49,6 | 65,2 | 73,8 |
| **ML** | 0,0 | 0,0 | 0,0 | **2,0** | **4,9** | **9,8** | **22,0** | **43,1** | 70,7 |

(CER en %. Ancien jeu « best12 » sans ML, une passe : 4,9 % à −12, 29,3 % à −14, 58,5 % à −16.)

### Récapitulatif ML des trois décodeurs à 10 WPM (2026-10-09)
Optimisation en 2 temps : (1) mlsigma / mlglitch par rejeu hors ligne d'enregistrements de transitions (`bench/ml_record.py`, `ml_replay.py`), (2) Optuna sur les
paramètres propres au décodeur avec ML fixé, puis confirmation 3 × 165 s. Tous les défauts firmware sont maintenant ML actif avec ces réglages.

| Décodeur | SNR d'optimisation | mlsigma / mlglitch | CER ML confirmé | classique (même signal) | détail |
|---|---|---|---|---|---|
| Cohérent | −13 dB | 22 / 7 | 1,9 % (essai 59) | 10–23 % | ci-dessus |
| Goertzel V1.4 | −12 dB | 70 / 5 | 6,0 % (filter 1) | ≈ 16 % | `Morse_decode_V_1_4_FFT_1024_Tone/STATUS.md` |
| K4ICY V3.0 | −12 dB | 60 / 5 | 5,4 % (essai 44) | ≈ 17 % | `Morse_decode_V_3_0_K4ICY_Otsu/STATUS.md` |

Les SNR d'optimisation diffèrent (−13 dB pour le cohérent, −12 pour les deux autres) : comparer à SNR égal demande les courbes Goertzel / K4ICY (à faire).
Aucun des trois n'est réoptimisé avec ML à 15/20 WPM.

## 2026-10-09 — Scope : trace jaune du bas (non commité)

- Constat : avec `norm 0` (défaut ML 10 WPM), `get_last_power()` est brute (~1e-4..1e-2) ; l'affichage la plaçait sur une échelle 0..1, d'où une trace plate en bas.
- Correctif d'affichage seulement (`scopeLevel()` dans `Morse_decode_coherent.ino`) : la trace montre la grandeur vue par Otsu avant décision (√puissance si `dvar 1`), normalisée par un maximum glissant (~20 s, 0,9995 par échantillon). Sortie CSV série du scope inchangée (valeur brute). Aucun effet sur le décodage.
- Compilé et flashé sur le décodeur du banc le 2026-10-09 ; identités des deux cartes vérifiées. Vérification visuelle par l'utilisateur en attente.
- Même jour : le scope balaie maintenant en continu (relance automatique en fin de balayage, `updateOscilloscope()`). Le front montant de la broche 14 ne sert plus qu'à synchroniser une capture série demandée (`scope`). Flashé sur le banc, vérification visuelle en attente.
- Même jour : le seuil effectif de décision (`thrEff × (1 + omargin)`, ou `Marge` en algo 0) est superposé en rouge à la trace jaune du bas, à la même échelle (absent tant qu'Otsu n'a pas de seuil). Note : en mode Otsu, le réglage Marge de l'écran n'intervient pas dans la décision, et la trace magenta (détection interne du démodulateur, seuil 0,22) n'en reflète pas la décision. Flashé, vérification visuelle en attente.
- Même jour : trace magenta = décision de ton réellement prise (`scopeDecision`, Otsu ou Marge) au lieu de `get_last_detection()` (seuil interne 0,22, non pertinent). Ligne 4 du menu : affiche « Otsu » au lieu de la valeur de Marge quand `algo 1` (la valeur reste éditable, mais n'agit qu'en `algo 0`). README mis à jour. Flashé.

### Lecture de l'écran du scope (balayage continu de 3 s, 300 pixels)

De haut en bas :
- **Trace verte (broche 14, « sync »)** : entrée numérique 14, câblée sur `SYNC_PIN` du codeur (broche 6), qui monte au démarrage du message. En balayage continu elle ne sert plus qu'à synchroniser une capture série (`scope`). Câblage non revérifié sur le banc.
- **Trace cyan (broche 15, « tone »)** : entrée numérique 15, câblée sur `TONE_PIN` du codeur (broche 9), qui suit les touches enfoncées : c'est le manipulé idéal (vérité terrain). Les traces verte et cyan partagent la même bande, même hauteur haut/bas.
- **Trace magenta** : décision de ton réellement prise par le décodeur (Otsu, ou Marge en `algo 0`). Elle doit reproduire la cyan avec un léger retard (segment de 5000 échantillons) ; tout écart (ton manquant, parasite, trait coupé) est une erreur de détection avant même le décodage ML.
- **Trace jaune + ligne rouge** : la jaune est l'entrée d'Otsu (√puissance avec `dvar 1`), normalisée par un maximum glissant (~20 s) ; la rouge est le seuil effectif `thrEff × (1 + omargin)` sur la même échelle (absente avant le premier seuil Otsu). La magenta passe à 1 quand la jaune dépasse la rouge. Dans le bruit, la jaune oscille autour du niveau bas, les pics des tons la dépassent.
- **Menu, ligne 4** : affiche « Otsu » quand `algo 1` ; la valeur de Marge, toujours éditable, n'agit qu'en `algo 0`.

## 2026-10-09 — Comparatif des 3 décodeurs à 20 WPM / −10 dB, mode ML (`data/cmp20/`, `bench/cmp20_chain.sh`, `cmp20_part2.sh`, `cmp20_part3.sh`, `cmp20_tools.py`)

Méthode : pour chaque décodeur, réglages classiques optimisés à 20 WPM, puis σ/glitch ML par enregistrement de 6 × 150 s de transitions et rejeu hors ligne (même méthode qu'à 10 WPM), puis confirmation 3 × 165 s en mode duel (CER du flux ML ; le flux classique est mesuré sur le même signal). Niveau compensé (crête 0,09), `--nospace`, ≈ 285 caractères par mesure.

| Décodeur | Réglages 20 WPM | σ / glitch ML | CER ML : 3 mesures (moyenne) | CER classique (moyenne) |
|---|---|---|---|---|
| **Cohérent** | jeu #23 d'Optuna 20 WPM (`data/coh20/pre_best20_m10.txt`), Otsu, `norm 0` | 26 / 6 | 5,7 / 8,7 / 7,3 % (**7,2 %**) | 7,96 % |
| **K4ICY V3.x** | `faithful -20` (jeu 20 WPM, essai #24) | 22 / 6 | 12,2 / 8,9 / 12,5 % (**11,2 %**) | 24,0 % |
| **Goertzel V1.4** | Optuna 20 WPM de ce jour (31 essais, 90 min, ML σ35/glitch 5 pendant la recherche) : #25 `margin −0,185`, `filter 1`, `tonebw 46`, `startref 60` | 18 / 6 | 32,9 / 19,2 / 26,8 % (**26,3 %**) | 36,6 % |

Lecture :
- Classement à 20 WPM / −10 dB : cohérent (7,2 %) < K4ICY (11,2 %) < Goertzel (26,3 %). Écarts cohérent/K4ICY nets (plages 5,7–8,7 % et 8,9–12,5 % disjointes) ; Goertzel nettement derrière et dispersé (19–33 %).
- ML apporte peu au cohérent à ce SNR (7,96 → 7,2 %, le classique est déjà bon), beaucoup au K4ICY (24,0 → 11,2 %) et un gain modéré au Goertzel (36,6 → 26,3 %).
- Goertzel : le défaut du firmware (réglé à 10 WPM) donne ≈ 72 % de CER ML à 20 WPM (essai 0). `startref 60` est à la borne basse de la zone de recherche (60 … 300) et `tonebw 20` (borne basse) est souvent bon : élargir ces zones si la recherche se poursuit. Le meilleur essai de la recherche (23,6 %) est proche de sa confirmation (26,3 %).
- Limites : K4ICY et cohérent n'ont pas fait l'objet d'une seconde recherche Optuna avec ML à 20 WPM (seuls σ/glitch ML sont réoptimisés) ; les σ/glitch ML par défaut des firmwares restent ceux de 10 WPM. Un seul SNR (−10 dB), 3 mesures par décodeur.
- Incidents de campagne (sans effet sur les résultats) : un `--start-gain` ajouté par erreur à la commande de rejeu et un CSV factice mal formé pour la confirmation K4ICY ont fait relancer ces étapes ; enregistrements et mesures inchangés.
- État laissé : coherent reflashé sur le banc (identité des deux cartes vérifiée), codeur à 20 WPM.


## 2026-10-09 soir — Jeux de prereglage 10 / 15 / 20 WPM (firmware 1.9.0)

Commande série `set wpm 10|15|20` (variable interne `wpmPreset`, table `WPM_PRESETS`, fonction `applyWpmPreset()`) : applique d'un coup norm/algo/dvar, seg, hop, fciq, fcpow, fcpre, decay, startref, owin, omargin, osmooth, mlsigma, mlglitch, puis remet le décodeur à zéro. Le mode `ml` (0/1/2) n'est pas modifié (le banc garde son `set ml 2`). `status` affiche `wpm=`. **Défaut au démarrage : 20 WPM.**

| WPM | Source | σ / glitch |
|---|---|---|
| 10 | essai 59 (`data/coh/freq_pre_ml13_10wpm.txt`), A+B+C à −13 dB | 22 / 7 |
| 15 | A à −10 dB (`data/coh15/pre_best15_m10.txt`) + B (campagne 2026-10-10 : CER ML 0,8 %) ; C n'a rien amélioré, jeu A conservé | 18 / 10 |
| 20 | A #23 (`data/coh20/pre_best20_m10.txt`) + B | 26 / 6 |

Vérifié sur le banc : flash, bascule 10 → 15 → 20, rejet de `set wpm 7`, décodage du message de test à 20 WPM. Mise à jour 2026-10-10 : campagnes B et C à 15 WPM faites (σ/glitch 18/10) et C à 20 WPM faite (jeu A #23 conservé) ; voir `STATUT_COMPARATIF.md` §7.

## 2026-10-26 — 1.9.1 : préréglage WPM sur l'encodeur rotatif
- Ligne 4 du menu : `Marge` → `WPM`. En mode édition, la rotation passe de 10 à 15 à 20 WPM (bornée) et applique le
  jeu comme `set wpm` (décodeur remis à zéro, message série `wpm = N (preset applied from encoder, ...)`). Un `set wpm`
  par la liaison série redessine aussi la ligne. La Marge reste réglable par `set marge`.
- Compilé, flashé (décodeur 17752810, codeur intact) et vérifié par `status` : version 1.9.1, `set wpm 15` → `wpm=15`.
  La rotation de l'encodeur et l'affichage TFT n'ont pas été testés physiquement (téléphone photo-mcp injoignable).
- Contexte : message `human-SAQ` (manipulation humaine, ≈ 15 WPM) du dépôt parent, `STATUT_COMPARATIF.md` §9 :
  à −8 dB, le cohérent fait 6,9 % de CER en ML, contre 42,3 % en classique.


## 2026-12-25 — 1.10.0-iq : Viterbi branché sur I/Q (branche locale `viterbi-iq`, non committée)
- Origine : `viterbi_iq.patch` (`teensy_iq.zip`, conversation claude.ai « Décodeur morse neuronal »), appliqué sur 1.9.1 (`994b05b`).
  Nouveaux fichiers `soft_morse.h`, `soft_lm.h`. Défaut inchangé (`ml 1`) ; `set ml 3` = I/Q seul, `set ml 4` = duel ML / I/Q.
- Compilé (RAM2 : 257 696 octets, 266 592 libres), flashé sur 17752810, identité des deux cartes vérifiée.
- `soft` est en `DMAMEM` (non initialisée au démarrage) : sans danger, son constructeur s'exécute ; `status` affiche les bons réglages.
- Charge : `us_max` 1,2 à 1,9 ms par appel, `lost=0/0` sur les 6 points.

Conditions : 20 WPM, message long, niveau compensé (crête ADC ≈ 0,09), sans espaces, lettres A-Z seules, 165 s par point (≈ 280 lettres), **un seul
bloc par point**. Duel apparié `set ml 4` : ML et I/Q reçoivent le même signal ; les deux séries (`softlm 1` / `softlm 0`) sont des tirages différents.

| SNR | ML (avec langage actif côté I/Q) | **I/Q avec langage** | ML (série sans langage) | **I/Q sans langage** |
|---|---|---|---|---|
| −8 dB | 0,4 % | 0,8 % | 0,0 % | 0,0 % |
| −10 dB | 4,9 % | **0,4 %** | 8,1 % | **4,1 %** |
| −12 dB | 20,3 % | **9,3 %** | 24,0 % | **19,5 %** |

Données : `data/iq/duel_20wpm*.{csv,log}` du dépôt parent ; script `bench/ml_ab_curve.py --mode 4`.
- Gain net à −10 et −12 dB, mais **une bonne part vient du modèle de langage**, que le ML actuel n'a pas, et le message (français courant) l'avantage.
- Non fait : répétitions, 10 et 15 WPM, dérive de fréquence, affichage TFT avec `ml 3`.

## 2026-12-25 15:24 — human-SAQ à -8 dB, trois décodeurs
human-SAQ, -8 dB, 2 passages (956 s, ≈ 1063 lettres), gain codeur 0,0105, préréglage 15 WPM, `bench/human_saq/eval_trio.py`, données
`data/iq/saq_m8.{json,log}` (WAV local non versionné). `lost=0/0`, `us_max` 1,9 ms, aucun écrêtage. `cwsoft` : non causal, hors ligne, note et vitesse inconnues.
DeepCW en octobre, autre séance : 4,3 %. Une seule séance ; message en clair, qui avantage les modèles de langage (I/Q et `cwsoft`).

| Décodeur (même signal) | CER lettres | S/I/D |
|---|---|---|
| Otsu + ML (Teensy) | 7,1 % (6,9 % en octobre) | 49/21/6 |
| Viterbi I/Q (Teensy) | **4,7 %** | 35/8/7 |
| `cwsoft` (PC, WAV de l'entrée ligne) | **2,3 %** | 10/7/7 |

## 2026-12-27 23:16 — note tremblante : le Viterbi I/Q décroche

**Sur la vraie carte** (1.10.0-iq, duel `set ml 4`, message long, 15 WPM, -5 dB, 75 s soit ≈ 95 lettres par bras, un seul essai) : le codeur reçoit une
nouvelle fréquence toutes les 0,3 s, tirée autour de 900 Hz (non calée sur les marques) ; le témoin reçoit les mêmes commandes sans écart. `lost=0/0`.

| Écart-type de la note | Otsu + ML | Viterbi I/Q | `cwsoft` auto (entrée ligne) |
|---|---|---|---|
| 0 Hz (témoin) | 0,0 % | 0,0 % | 0,0 % (phase) |
| 2,3 Hz | **0,0 %** | **62,2 %** | **0,0 %** (enveloppe) |

**Enregistrement réel de SAQ** (`ZOOM0004.wav`, 450 lettres), Teensy **simulé sur PC**, note recalée à 900 Hz, CER avec préréglage 10 / 15 WPM :

| Chaîne | tel quel | porteuses retirées |
|---|---|---|
| Otsu + ML (actuelle) | 77 / 40 % | 80 / 37 % |
| Viterbi I/Q | 63 / 73 % | 60 / 71 % |
| Viterbi I/Q nourri par l'enveloppe préparée sur PC (essai) | **16 / 24 %** | 20 / 19 % |

- Le Viterbi I/Q suppose la phase constante pendant un trait : il décroche dès 1 Hz de tremblement (21 % en simulation). human-SAQ sur le banc ne le montrait
  pas, car sa note est stable (0,2 Hz) : ses 4,7 % ne valent pas pour la vraie émission de SAQ.
- **Ne pas passer `ml 3` par défaut** en l'état. Piste : un mode enveloppe dans le firmware, puis un choix automatique comme dans `cwlab`.
- Données : `data/iq/tremble_m5.{json,log}` ; script `bench/tremble_ab.py`.

## 2026-12-28 — 1.11.0-iq : mode enveloppe (simulation)

**Les tableaux SAQ et synthétiques ci-dessous sont simulés sur PC ; premier essai sur carte en fin de section.** RAM2 libre : 266 Ko, inchangé.
`set softenv 1` (0 par défaut, sorties identiques à 1.10.0-iq sur 26 fichiers), à utiliser avec `ml 3` ou `ml 4`. Principe : phase inconnue sur chaque
demi-point (somme de ln I0), amplitude seule suivie ; note centrée sur la bande, pas sur la raie la plus forte ; bruit mesuré aussi dans les pauses.

SAQ réel brut (450 lettres, note recalée à 900 Hz), erreur sur les lettres, préréglage 10 / 12 / 15 WPM :

| Chaîne | `ZOOM0004.wav` | MP3 |
|---|---|---|
| Otsu + ML | 70 / – / 36 % | 64 / – / 33 % |
| Viterbi I/Q, phase (`softenv 0`) | 66 / – / 81 % | 62 / – / 74 % |
| Viterbi I/Q, enveloppe (`softenv 1`) | 21 / **7** / **9** % | 19 / **9** / **9** % |

Signaux synthétiques non utilisés pour le réglage (8 fichiers de 75 s par case), Otsu + ML / phase / enveloppe :

| Signal | 12 WPM, -8 dB | 18 WPM, -7 dB |
|---|---|---|
| note stable | 3,0 / 0,0 / 0,0 % | 2,3 / 0,0 / 0,1 % |
| tremblement 2,3 Hz | 4,9 / 80,7 / **0,0** % | 2,3 / 71,0 / **0,2** % |
| 2,3 Hz, groupes aléatoires | 7,1 / >100 / **0,2** % | 3,3 / >100 / **0,5** % |
| fading 0,5 Hz, note stable | 44 / **19** / 34 % | 48 / **16** / 29 % |

- Coût de l'enveloppe quand la note est stable : 0,9 -> 5,1 % à 20 WPM -10 dB ; 0,8 -> 2,0 % à 15 WPM -10 dB ; et moins bon en fading. Garder la phase par défaut.
- Limites : `envN` (0,7) a été choisi sur ces deux enregistrements de la même émission de SAQ ; préréglage 10 WPM nettement moins bon que 12-15 sur SAQ.
- Calcul : environ 1,3 fois le mode phase sur PC, voir la charge sur carte ci-dessous. Simulateur : `bench/teensy_iq/sim.cpp`.

**Sur la vraie carte** (1.11.0-iq flashé, duel `set ml 4`, message long, 15 WPM, -5 dB, 75 s soit ≈ 95 lettres par case, un seul essai ; `bench/tremble_ab.py --env`) :

| Écart-type de la note | Otsu + ML | I/Q phase (`softenv 0`) | I/Q enveloppe (`softenv 1`) |
|---|---|---|---|
| 0 Hz | 0,0 % (deux séries) | 0,0 % | 0,0 % |
| 2,3 Hz | 0,0 % (deux séries) | 67,1 % | **0,0 %** |

Charge : `us_max` 1,65 ms en enveloppe, 1,5 ms en phase, `lost=0/0` partout. Non mesuré sur carte : 20 WPM, SNR plus faible, vrai signal de SAQ.
À -5 dB, Otsu + ML ne fait pas d'erreur non plus : ce point valide le mode, il ne montre pas de gain sur le décodeur actuel. Données : `data/iq/env{0,1}_m5.*`.
