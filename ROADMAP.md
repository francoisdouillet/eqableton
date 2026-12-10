# PrismEQ — ROADMAP

Suivi du cahier des charges (v1.0, 30/11/2026). Mis à jour à chaque étape.

Légende : ✅ fait et vérifié par le banc de test · 🟡 partiel · ❌ absent · 🧪 vérifié par calcul seulement · 👂 à vérifier par l'utilisateur dans Ableton

## Plan de développement

| # | Étape | Priorité | État | Notes |
|---|---|---|---|---|
| 1 | Audit | P0 | ✅ | 30/11/2026 — Windows 11, MSVC 14.44, CMake 3.31, JUCE 8.0.4, VST3 SDK 3.7.12, Ableton Live 11.3.43 Suite |
| 2 | Squelette VST3 chargé dans Ableton | P0 | ✅ | Journal Ableton du 29/11 : « plugin processor successfully loaded » |
| 2 bis | Outils de test (banc automatique, scripts, roadmap) | P0 | ✅ | `Tests/PluginTests.cpp`, `build.ps1`, `install.ps1` |
| 3 | EQ statique solide | P0 | ✅ 👂 | 91/91 tests ; reste la validation d'écoute et de projet dans Ableton |
| 4 | Interface | P0 | ✅ 👂 | 108/108 tests ; gestes et rendu à valider à l'écran dans Ableton |
| 5 | Analyseur | P0 | ✅ 👂 | 121/121 tests ; rendu et Spectrum Grab à valider à l'écran |
| 6 | Stéréo (Stereo, L/R, M/S) | P1 | ✅ | Mesuré par le banc de test |
| 7 | EQ dynamique | P1 | ✅ 👂 | 137/137 tests ; écoute et branchement sidechain dans Ableton à valider |
| 8 | Workflow (presets, A/B, Undo/Redo, MIDI Learn) | P1 | ✅ 👂 | 163/163 tests ; MIDI : via le mapping d'Ableton (voir détail) |
| 9 | Natural Phase / Linear Phase | P2 | ✅ 👂 | 189/189 tests ; écoute et compensation de latence dans Ableton à valider |
| 10 | EQ Sketch, Spectral Dynamics, EQ Match, coloration | P2/P3 | 🟡 | EQ Sketch, EQ Match faits ; Spectral Dynamics et coloration (Caractère) faits, 👂 écoute à valider |
| 11 | Multi-instances | P3 | 🟡 | Liste, réglage à distance et collisions faits (👂 à valider dans Ableton) ; EQ Match avec une autre instance à venir |
| 12 | Livraison (Release, installateur, docs, tests) | P0 | 🟡 | Installateur Mac .pkg + zips GitHub v1.1.1, liens directs en haut du README ; pas d'installateur Windows |

## Architecture (section 2.2 du cahier des charges)

| Module | Fichier(s) |
|---|---|
| PluginProcessor | `Source/PluginProcessor.*` — blocs audio, gain entrée/sortie, bypass, état versionné |
| Paramètres | `Source/Parameters.*` — IDs stables, plages, conversions texte ↔ valeur |
| EQBand / FilterDSP | `Source/dsp/EQBand.*`, `Source/dsp/FilterDesign.h` |
| DynamicEQ | `Source/dsp/DynamicDetector.h` |
| StereoRouter | `Source/dsp/StereoRouter.h` |
| SpectrumAnalyzer | `Source/dsp/AnalyzerFifo.h` (audio → GUI) + `Source/dsp/SpectrumAnalyzer.*` (FFT, pics) |
| PluginEditor | `Source/PluginEditor.*` + `Source/gui/` (EQDisplay, BandPanel, LevelMeter, PrismLookAndFeel, IconButton, Theme, DevSnapshot) |
| PresetManager | `Source/PresetManager.*` (presets utilisateur + d'usine), `Source/UndoHistory.h`, `Source/BandClipboard.h` |
| Tests | `Tests/PluginTests.cpp` (banc sur le VST3 compilé), `Tests/FilterTest.cpp` (calcul pur) |

## Détail par fonction

### EQ statique (étape 3)
- ✅ Bell +6 dB exact à 100 Hz / 1 kHz / 10 kHz ; ~0 dB trois octaves plus bas
- ✅ Courbe affichée = moteur audio (écart < 0,1 dB) : Bell Q 0,5 et Q 8, shelves, tilt, notch, passe-bande, somme de 3 bandes
- ✅ Coupe-bas / coupe-haut 6 à 48 dB/oct : −3,01 dB à la coupure, pente conforme, bande passante intacte
- ✅ Passe-tout (All Pass) : magnitude plate (0,00 dB), phase −180° à la fréquence centrale
- ✅ 44,1 / 48 / 88,2 / 96 kHz × buffers 64 / 333 / 1024 / 8192
- ✅ Neutralité : sans bande, sortie identique bit à bit ; bande à 0 dB transparente
- ✅ Sans clic (indice 1,00, seuil 1,5) : gain, fréquence, type, pente, routage, activation, désactivation, 3 changements en 6 ms (le dernier est appliqué)
- ✅ NaN / Inf en entrée : le son revient immédiatement ; filet de sécurité sur l'état des filtres
- ✅ Gain d'entrée (lissé, sans clic)
- ✅ Bypass global : fondu 20 ms sans clic, sortie identique bit à bit une fois bypassé ; c'est aussi le bypass de l'hôte (bouton d'activation)
- ✅ État versionné (`stateVersion` = 2) ; un état de la v1.0.0 se charge, Entrée et Bypass reprennent leur valeur par défaut
  (dans le chemin VST3, JUCE le garantit déjà ; le code de `setStateInformation` est un filet de sécurité pour les autres formats)
- ✅ Sauvegarde / restauration des 246 paramètres (via le VST3 compilé)
- 👂 Sauvegarde / réouverture d'un projet Ableton, automation, écoute
- ✅ Pentes continues : voir plus bas

### Interface (étape 4)
- 👂 Graphique 10 Hz – 30 kHz, grille, courbe globale, nœuds colorés (creux = bande désactivée)
- 👂 Double-clic dans le vide = bande Cloche (conforme 3.2) ; double-clic sur un point = activer/désactiver
- 👂 Glisser (fréquence/gain, ou Q pour coupe/notch/passe), Maj = réglage fin, molette = Q
- 👂 Survol : valeurs de la bande (fréquence, note, gain, Q, dynamique) + ligne d'aide des gestes disponibles
- 👂 Curseur : fréquence, note ± cents, gain et niveau du spectre sous la souris
- 👂 Sélection multiple : Ctrl+clic, lasso, Ctrl+A, Échap ; déplacement, molette Q et suppression groupés
- ✅ Solo de bande (écoute isolée) : bande-passe / zone coupée / zone haute selon le type ; sans clic ; jamais sauvegardé, arrêté à la fermeture de la fenêtre
- 👂 Vumètre de sortie L/R avec crête maintenue (clic = remise à zéro), rouge au-dessus de 0 dBFS
- ✅ Zoom horizontal (Ctrl+molette, garde la fréquence sous la souris, ≥ 1 octave) + défilement (Alt+molette) ; 👂 à l'écran
- ✅ Clavier piano sous le graphique + aimantation des fréquences aux notes (calculs testés : A4 = 440 Hz, C4, cents)
- 👂 Bouton « Agrandir » (taille de l'écran) / « Réduire » ; fenêtre redimensionnable
- ✅ Saisie au clavier : « 1.2 kHz », « 1.2k », « 1,5 kHz », « 250 Hz », « -4.5 dB »
- ✅ Stabilité : 20 ouvertures/fermetures de la vraie fenêtre pendant l'audio, sans crash ni solo résident
  (lancé sur GitHub uniquement : il ouvre des fenêtres qui volent le premier plan ; en local avec `PRISMEQ_GUI_TESTS=1`)
- 🟡 Zoom vertical : plages 3/6/12/30 dB (pas de zoom libre)
- ✅ A/B, Undo/Redo : voir étape 8
- ℹ️ Préférences d'affichage (clavier, aimantation) enregistrées avec le projet (propriétés de l'état, pas des paramètres)

### Stéréo (étape 6)
- ✅ Bandes Left / Right indépendantes ; Mid / Side corrects (signal centré : Side sans effet ; signal Side pur : seule la bande Side agit)
- ✅ Configuration mono acceptée, pas de crash, bandes Right/Side ignorées

### Analyseur (étape 5) — module `Source/dsp/SpectrumAnalyzer.*`
- ✅ Taille FFT réglable 2048 / 4096 / 8192 / 16384 : sinus −6,02 dBFS lu exactement (±0,1 dB) à chaque taille
- ✅ Fenêtre de Hann, fenêtres glissantes qui se chevauchent (~60 % à 4096 points / 48 kHz) ; erreur < 1,5 dB entre deux points FFT
- ✅ Pré / Post / Pré+Post (paramètre « Analyseur »)
- ✅ Inclinaison 0 / 3 / 4,5 / 6 dB/oct autour de 1 kHz (mesurée : +9 dB à 4 kHz pour 4,5 dB/oct)
- ✅ Vitesse (lissage temporel / moyennage) rapide / moyenne / lente
- ✅ Lissage fréquentiel 1/12, 1/6, 1/3 d'octave (bruit blanc : écart-type 3,4 → 0,4 dB)
- ✅ Gel (Freeze) : bouton « Geler » + menu ; le spectre ne bouge plus, reprend au dégel
- ✅ Détection des pics dominants (8 max) : précision < 1 %, aucun faux pic sur bruit blanc, lobes secondaires écartés
- 👂 Spectrum Grab : survol d'un pic = marqueur + fréquence/note ; cliquer-glisser crée une Cloche étroite (Q 4) et la déplace
- 👂 Échelle verticale 60 / 90 / 120 dB, plancher visuel (aucun / −90 / −72 / −60 dB)
- ✅ Curseur : fréquence, note ± cents, niveau (depuis l'étape 4)
- ✅ Transfert audio → interface sans blocage (file pleine : pas de débordement)
- ℹ️ Réglages enregistrés avec le projet (propriétés de l'état) ; le gel ne l'est pas
- ❌ Spectre externe (sidechain) et détection de collisions entre pistes : étapes 7 et 11

### EQ dynamique (étape 7)
- ✅ Interrupteur « Dynamique » par bande (Cloche, shelves, tilt) ; off = aucune action même au-dessus du seuil
- ✅ Seuil / plage : sous le seuil 0,00 dB ; 2 dB au-dessus → −1,97 dB (progressif) ; au-dessus → −12,00 dB (plage) — test d'acceptation
- ✅ Plage positive = augmentation (+6,00 dB mesuré)
- ✅ Attaque réglable 0,1 ms – 500 ms (1 ms → −6 dB en 2 ms ; 100 ms → 34 ms, théorie 32 ms)
- ✅ Relâchement réglable 5 ms – 5 s (20 ms → 40 ms ; 500 ms → 812 ms, théorie 800 ms)
- ✅ Détection Crête / RMS (sinus crête −18 dBFS : crête −1,97 dB, RMS 0 dB car 3 dB plus bas)
- ✅ Sidechain externe : entrée auxiliaire stéréo ; source « Sidechain » → la piste calme est réduite de 12 dB par le sidechain fort ; source « Piste » l'ignore ; sans sidechain branché : bande statique + avertissement dans le panneau
- ✅ Détecteur filtré sur la bande (« side-chain filtering » automatique)
- 👂 Zone de plage dynamique dessinée sur la courbe (pointillés = position extrême) + barre de correction en cours sur le point
- ✅ Projets v2 : une bande dynamique (plage ≠ 0) garde la dynamique active (interrupteur activé automatiquement)
- ❌ Réglage manuel du filtre de détection (fréquence / largeur indépendantes) — non prévu pour l'instant

### Workflow (étape 8)
- ✅ 7 presets d'usine originaux (Initialiser, Voix, Basse, Kick, Synthé, Bus, Mastering), exposés à Ableton comme programmes du plugin
- ✅ Changement de preset pendant la lecture sans clic (indice 1,12) ; « Initialiser » rend la sortie identique à l'entrée
- ✅ Presets utilisateur dans `Documents\PrismEQ\Presets\*.prismeq` : enregistrer, charger, renommer, supprimer (vers la corbeille), noms nettoyés
- ℹ️ Charger un preset ne change ni le bypass, ni l'analyseur, ni l'échelle, ni les préférences d'affichage
- ✅ Undo / Redo (Ctrl+Z, Ctrl+Y / Ctrl+Maj+Z, boutons ↶ ↷) : 100 étapes, une action souris = une étape ; l'automation de l'hôte n'entre pas dans l'historique
- 👂 A/B : bouton « A / B » pour basculer, « A→B » pour copier le réglage courant dans l'autre emplacement (non sauvegardé dans le projet)
- ✅ Gain auto : volume global constant à 0,1 dB près sur bruit rose (Cloche +6 dB : −0,01 dB ; shelf −6 : −0,08 ; coupe-bas : +0,10)
- ✅ Inversion de phase (« Phase Ø ») : sortie = −entrée exactement, bascule sans clic
- ✅ Copier / coller de bandes entre instances (Ctrl+C / Ctrl+V, menus) via le presse-papiers ; collées dans les emplacements libres
- ✅ Tous les paramètres automatisables, noms et unités en clair (Hz, dB, ms, %)
- ℹ️ MIDI Learn : non intégré au plugin. Dans Ableton, un effet audio ne reçoit pas le MIDI directement ; le mapping MIDI d'Ableton
  (bouton MIDI en haut à droite ou Ctrl+M, puis cliquer un paramètre de PrismEQ affiché via « Configure ») fait la même chose proprement.
- ✅ État versionné (v4) ; migrations v1 → v4 testées

### Modes de phase (étape 9) — `Source/dsp/PhaseFIR.*`, convolution JUCE
- ✅ Trois algorithmes réellement différents (pas un renommage) :
  - Zéro latence : filtres IIR numériques (bilinéaires) ;
  - Naturelle : FIR à phase minimale construit sur l'amplitude **analogique** (cepstre) : courbe analogique exacte jusqu'à Nyquist
    (bell 15 kHz à 44,1 kHz : 4,84 dB mesuré = 4,84 dB analogique, là où le zéro latence donne 1,17 dB), 0 latence, pas de pré-écho ;
  - Linéaire : FIR symétrique (asymétrie mesurée 3·10⁻⁸), amplitude analogique (écart < 0,2 dB mesuré), aucune rotation de phase.
- ✅ Latence annoncée à l'hôte : 2048 / 4096 / 8192 échantillons (résolutions Basse / Moyenne / Haute) ; 0 en Naturel et Zéro latence
- ✅ Bypass en linéaire : signal direct retardé de la même latence (aligné, exact) ; sidechain retardé aussi
- ✅ Bandes Mid/Side et L/R exactes en FIR (matrice stéréo 2×2 par fréquence, termes croisés traités par une 2e convolution)
- ✅ Bandes dynamiques toujours actives (partie dynamique en IIR par-dessus le FIR) ; passe-tout toujours IIR
- ✅ Changement de mode pendant la lecture sans clic (4 transitions testées) : fondu, attente de la latence, remontée
- ✅ Modifier une bande en mode FIR : nouveau filtre calculé (20 fois/s max) et fondu enchaîné par JUCE
- 👂 Interface : choix du mode et de la résolution (en bas à droite), latence affichée, courbe = celle du mode actif
- ℹ️ Limites : en FIR, l'automation des bandes est appliquée à ~20 Hz (pas à l'échantillon) ; résolution Basse = graves moins précis
  (coupe-bas très raides sous ~50 Hz) ; changer de mode crée un court creux (~80 ms + latence) le temps que l'hôte se recale

### Mode d'emploi dans le plugin — `docs/mode-emploi.md`, `Source/gui/HelpPanel.*`
- ✅ Bouton « ? » ou F1 : 17 chapitres (démarrage, toutes les fonctions, raccourcis, recettes, dépannage), avec recherche sans tenir compte des accents
- ✅ Un seul texte, intégré au plugin à la compilation et lisible sur GitHub
- ✅ Vérifié hors écran : chaque forme, mode, bouton et preset de l'interface est expliqué. Le test échoue si on ajoute un choix sans le documenter
- ℹ️ À chaque nouvelle fonction : compléter `docs/mode-emploi.md`

### Dynamique et sidechain dès le premier clic — `Source/DynamicHelper.cpp`
- ✅ Corrigé (signalé par l'utilisateur) : « Dynamique » puis « Sidechain » ne faisait rien. La Plage restait à 0 dB, la bande écoutait la piste, et
  elle n'écoutait que sa propre fréquence. Reproduit avec les mêmes clics : 0,0 dB à chaque kick ; après correction : −6 dB puis retour à 0
- ✅ À l'activation d'une bande jamais réglée : Plage −6 dB, Sidechain choisi s'il joue déjà, écoute de presque tout le son, seuil calé en 2,5 s
- ✅ Une bande déjà réglée n'est pas modifiée ; un seuil touché à la main est respecté ; un seul Ctrl+Z annule le tout
- ✅ Bouton « Caler » ; niveau en direct autour du Seuil ; le graphique dit pourquoi rien ne bouge (Plage à 0, sidechain absent ou muet, sous le seuil)
- ✅ Corrigé : une bande « Spectral » en Sidechain sans sidechain branché réagissait à la piste ; elle reste maintenant immobile
- ✅ Vérifié avec les vrais boutons et un faux kick, hors écran (14 vérifications, aussi sur GitHub) ; 👂 à confirmer dans Ableton

### Plusieurs pistes (02/12/2026) — `Source/InstanceHub.h`, `dsp/CollisionMeter.h`, `gui/InstancePanel.*`, `gui/EQDisplayTracks.cpp`
- ✅ Bouton « Pistes » : liste des PrismEQ du projet (nom, courbe, bypass) ; clic : comparer avec une seule piste ; double-clic : renommer
- ✅ « Régler » : l'interface complète d'une autre piste dans la même fenêtre, avec son propre historique Annuler / Rétablir
- ✅ Collisions : zones où deux pistes sont fortes **en même temps** ; marqueurs au nom de la piste gênante, à tirer pour créer une bande
- ✅ Un spectre n'est partagé que pendant qu'une fenêtre compare les pistes (sinon coût nul)
- ✅ Vérifié hors écran avec 3 pistes réelles : collision trouvée au bon endroit, piste sans rapport ignorée, sons alternés ignorés ; piste supprimée
  pendant qu'on la règle, y compris depuis un autre fil ; deux fenêtres pour la même piste ; 36 pistes créées puis supprimées
- 🧪 Dans Ableton : à valider (liste remplie, noms de pistes). Le nom vient de l'hôte s'il le donne, sinon « PrismEQ 3 », sinon celui que l'on tape
- 👂 Seuils des collisions : une aide pour l'oreille, pas un verdict (deux sons peuvent vouloir se mélanger)
- ℹ️ Seules les pistes qui ont PrismEQ sont vues. VST3 et AU ne se voient pas entre eux, ni les hôtes qui isolent chaque plugin dans un processus
- ℹ️ Les niveaux sont ceux à la sortie de PrismEQ : les effets placés après et le fader de la piste ne sont pas pris en compte

### Pentes continues (02/12/2026) — `Source/dsp/FilterSlope.h`
- ✅ De 6 à 96 dB/oct, toute valeur : coupe-bas, coupe-haut, Shelves, Tilt. De 12 à 96 : Cloche, Notch, Passe-bande. Brickwall au bout (coupes seulement)
- ✅ Les pentes entières des coupes et le 12 dB/oct des autres formes gardent les formules d'avant : même son
- ✅ Entre deux ordres : les pôles glissent d'un ordre à l'autre ; −3 dB exact à la coupure, bosse < 0,2 dB, écart à la courbe idéale < 1,7 dB
  jusqu'à −100 dB ; Shelves et Cloches : gain et largeur exacts ; 0,1 dB/oct de plus ne déplace jamais la courbe de plus de 0,6 dB
- ✅ Stable sur 11 520 réglages extrêmes ; son = courbe affichée en zéro latence et en phase linéaire ; balayage 12 → 96 en 1 s sans clic
- ✅ Anciens projets, presets et bandes copiées convertis (état v9) ; l'automation garde ses positions ; une Cloche d'un ancien projet reste à 12 dB/oct
- ✅ Réglage : barre « dB/oct » de la bande (double-clic : 12), Maj+molette sur un point, menu du clic droit
- 👂 À écouter : Cloches et Shelves très raides (elles résonnent davantage autour de leurs bords, comme tout filtre raide)
- ℹ️ En détection « Spectral », la zone traitée par la dynamique ne dépend pas de la pente

### Nouvelle interface « prisme » (02/12/2026) — `Source/gui/*`
- 👂 Principe : **la couleur indique la fréquence** (rouge = graves, violet = aigus) : points, courbe, spectre, réglages de la bande choisie.
  Le reste de l'interface est neutre, éclairé en blanc. Identité propre à PrismEQ (`Theme.h`)
- ✅ Tirer la courbe crée une bande sous la souris ; la courbe suit la main ; un simple clic ne crée rien
- ✅ Poignées de largeur (Q) de chaque côté du point choisi (Cloche, Notch, Passe-bande)
- ✅ Double-clic puis glisser : la bande créée se règle dans le même geste
- ✅ Formes de filtre en boutons dessinés (vraies réponses des filtres) à la place du menu Type
- 👂 Zones nommées au-dessus du graphique (Sub … Brillance), avec leur rôle quand la souris y passe
- 👂 Halo des points qui réagit au niveau du son à leur fréquence ; anneau à la création
- ✅ Gestes vérifiés avec une souris simulée, hors écran : `PrismEQSnapshot gestures` (11 vérifications, aussi sur GitHub)
- ✅ Dessin d'une image complète (rendu logiciel) : 20 ms, contre 19 ms avant
- ✅ Corrigé : la barre du haut débordait sous ~1170 px de large depuis l'ajout du menu Caractère
- ℹ️ Le spectre du sidechain reste orange, proche de la couleur des basses

### Caractère — coloration analogique (01/12/2026) — `Source/dsp/Character.*`
- 👂 **Écoute à valider.** Menu « Caractère » dans la barre du haut : Propre (défaut) / Doux / Chaud ; réglage global, automatisable
- ✅ Principe (conception propre à PrismEQ) : seule la **correction** de l'EQ (son traité − son d'origine, alignés dans le temps) passe
  dans une saturation douce ; seule l'erreur de saturation (harmoniques) est ajoutée, après suréchantillonnage ×2 et filtre anti-continu.
  Une bande à 0 dB ou un EQ vide reste donc parfaitement propre ; la couleur grandit avec la correction et le niveau. Aucune latence.
- ✅ Mesuré (module) : Propre = inchangé au bit près ; Chaud sur EQ neutre : écart 0 ; Doux (−6 dBFS, +6 dB) : H3 −44 dB, pas de H2 ;
  Chaud : H2 −35 dB, H3 −34 dB, pas de continu ; 24 dB plus bas → H2 −56 dB et correction intacte ; repliement à 10 kHz : −93 dB ;
  bascule sans clic. À 0 dBFS crête, Chaud comprime la correction de 0,5 dB (effet voulu, comme en analogique)
- ✅ Mesuré (VST3) : Cloche +6 dB à −12 dBFS → Chaud H2 −39 dB, gain 5,85 dB ; Doux : H3 −56 dB ; identique en phase linéaire
  (référence bien alignée, latence inchangée) ; passage en Chaud pendant la lecture sans clic
- ℹ️ Limites : une bande Passe-tout en zéro latence est aussi colorée (son déphasage compte comme une correction) ;
  coût CPU du suréchantillonnage non mesuré séparément (faible attendu)

### Spectral dynamics (01/12/2026) — `Source/dsp/SpectralDynamics.*` (section 9.2 du cahier des charges)
- 👂 **Non déclaré prêt : test d'écoute à faire.** Activation : bande dynamique → menu Détection → « Spectral » ;
  « Filtre détecteur… » règle la zone traitée (Auto = la bande elle-même) et l'« Intensité spectrale » (0–100 %)
- ✅ Principe : STFT 2048 points (fenêtres racine de Hann, saut 512, reconstruction parfaite) ; dans la zone de la bande, chaque fréquence
  a son propre détecteur (attaque / relâchement / seuil / plage de la bande) : seules les fréquences qui dépassent le seuil bougent
- ✅ Mesuré (module) : sous le seuil → sortie = entrée retardée (écart 1,5·10⁻⁸) ; 1 kHz fort réduit de 11,8 dB (cible 12), 1,3 kHz faible
  de la même bande intact (0,0 dB) ; hors bande intact ; sidechain : −12,0 dB ; plage positive +6,0 dB ; intensité 100 % / 50 % respectée
- ✅ Mesuré (VST3 dans un hôte) : latence 2048 annoncée (+ FIR en Naturelle / Linéaire : 6144) ; dynamique classique comparée (tout baisse) ;
  bypass aligné à l'échantillon ; activation en lecture sans clic (indice 1,03)
- ✅ Affichage : réduction en cours par fréquence en corail sur le graphique (vérifié hors écran avec `PRISMEQ_SNAPSHOT_SPECTRAL=1`)
- ℹ️ Limites : latence ~43 ms à 48 kHz (compensée par Ableton, mais gênante en direct) ; résolution ~23 Hz (moins sélectif dans le grave) ;
  correction identique sur L et R (le routage M/S / L / R de la bande n'est pas appliqué en spectral)

### EQ Match (01/12/2026) — `Source/dsp/SpectrumMatch.*`, `Source/gui/MatchPanel.*` (section 9.3)
- 👂 Bouton « Match » (en bas à droite du graphique) → panneau : référence = sidechain (autre piste) ou capture sur cette piste,
  « Écouter » la référence puis votre son (pendant la lecture), « Proposer », puis « Appliquer » (remplace les bandes, Ctrl+Z) ou « Annuler »
- ✅ Spectres moyens à long terme (FFT 8192, Hann, 50 % de recouvrement), lissés au 1/3 d'octave
- ✅ Correction : différence lissée, niveau global retiré (équilibre, pas volume), zones de bruit ignorées, extrêmes < 40 Hz / > 16 kHz atténués,
  plafond ± 12 dB, intensité 0–100 % ; convertie en bandes par le moteur d'EQ Sketch (nombre max réglable)
- ✅ Mesuré : même son des deux côtés → correction < 1 dB, aucune bande ; référence passée par Cloche +6 dB / 1 kHz + Shelf −4 dB / 5 kHz
  → correction retrouvée à 1 dB près, bandes proposées au bon endroit ; intensité 50 % → moitié ; écart de −30 dB plafonné à 12 dB
- 👂 La proposition s'affiche en pointillés verts avant d'être appliquée ; la référence capturée est enregistrée avec le projet
- ℹ️ Ne reproduit pas le timbre : seulement l'équilibre moyen des fréquences (comme demandé par le cahier des charges)
- ❌ Référence = une autre instance de PrismEQ : avec l'étape 11 (multi-instances)

### EQ Sketch (01/12/2026) — `Source/dsp/EQSketch.*` (section 9.1 du cahier des charges)
- 👂 Bouton « ✎ Dessiner » (en bas à droite du graphique) : on dessine la courbe voulue, les bandes sont créées au relâchement ;
  le dessin remplace les bandes actuelles (une seule étape d'annulation : Ctrl+Z), Échap ou clic droit pour quitter
- ✅ Conversion en bandes réelles, modifiables ensuite une par une (≤ 24 ; limitée à 12 par dessin)
- ✅ Pas d'oscillation ni de surcorrection : tracé lissé, Q ≤ 6, gains bornés à la plage dessinée ± 3 dB, arrêt à 1 dB d'écart,
  une bande n'est ajoutée que si elle améliore l'ajustement d'au moins 5 %
- ✅ Mesuré : bosse → 1 cloche (0,7 dB) ; graves → 1 shelf (0,2 dB) ; pente 2 dB/oct → 6 bandes (0,65 dB) ;
  combinaison bosse + creux + aigus → exactement 3 bandes (0,67 dB) ; dessin tremblé ± 1 dB → 2 bandes ; dessin plat → 0 bande
- ℹ️ Le zéro dB est pris hors de la partie dessinée ; les trous du tracé sont interpolés

### Visualisation du sidechain (30/11/2026)
- 👂 Spectre du sidechain en orange dans l'analyseur (Pro-Q 4 : « external spectrum ») ; désactivable dans Réglages
- 👂 « Correction dynamique (5 s) » : tracé défilant de la correction de chaque bande dynamique, dans sa couleur, avec la valeur actuelle
  (les crêtes entre deux images sont conservées : chaque coup de sidechain apparaît)
- ✅ Vérifié hors écran (outil `PrismEQSnapshot 0 sc`) avec un sidechain simulé : creux de −6 dB à chaque impulsion

## Comparaison avec la liste officielle de Pro-Q 4 (fabfilter.com, lue le 30/11/2026)

| Fonction Pro-Q 4 | PrismEQ | Remarque |
|---|---|---|
| 24 bandes | ✅ | |
| EQ dynamique (Cloche et Shelf), attaque / relâchement | ✅ | aussi Tilt |
| Filtrage du sidechain (side-chain filtering) réglable | ✅ | Auto ou manuel (fréquence, Q) par bande, courbe affichée ; testé |
| Déclenchement externe (sidechain) | ✅ | + spectre et tracé de correction |
| Spectral dynamics | 🟡 | 👂 fait et testé synthétiquement, écoute à valider ; ~43 ms de latence, L/R liés |
| Surround / Dolby Atmos 9.1.6 | ⛔ | hors périmètre (Ableton = stéréo) |
| EQ Sketch | ✅ | bouton « ✎ Dessiner » ; dessin → 1 à quelques bandes (≤ 1 dB d'écart, tremblements ignorés) ; Ctrl+Z annule |
| Pente continue jusqu'à 96 dB/oct pour tous les types | ✅ | 6–96 dB/oct en continu (12–96 pour Cloche, Notch, Passe-bande) ; sans objet pour Passe-tout et Tilt plat |
| Pente « Brickwall » (coupe-bas / coupe-haut) | 🟡 | vrai mur en Naturelle / Linéaire (−120 dB à 1/6 d'octave) ; 96 dB/oct en zéro latence |
| Instance list (voir / régler les autres instances) | ✅ | bouton « Pistes » ; interface complète à distance ; à valider dans Ableton |
| Grand affichage interactif, sélection multiple | ✅ | |
| M/S et L/R par bande | ✅ | |
| Zéro latence / Naturelle / Linéaire (latence réglable) | ✅ | étape 9 |
| Modes Character (Gentle, Warm) | 🟡 | 👂 « Caractère » Propre / Doux / Chaud, fait et mesuré, écoute à valider ; conception différente (seule la correction est colorée) |
| Spectrum Grab | ✅ | |
| Interface redimensionnable, plein écran, échelle réglable | ✅ | menu « Taille » : écran entier, 75 à 150 % |
| Formes : Bell, Notch, Shelves, Cuts, Band Pass, Tilt, All Pass | ✅ | |
| Forme Flat Tilt | ✅ | « Tilt plat » : droite en dB/octave à 0,16 dB près (testé, tous modes) |
| EQ Match (autre instance ou signal externe) | 🟡 | signal externe (sidechain) ou capture sur la piste ✅ ; autre instance : étape 11 |
| Analyseur pré / post / externe, échelle, vitesse, résolution, inclinaison, gel | ✅ | |
| Détection de collisions | 🟡 | 👂 faite et testée sur des signaux ; niveaux avant le fader de la piste ; écoute à valider |
| Gain auto et échelle de gain | ✅ | |
| Clavier piano, aimantation aux notes | ✅ | |
| Échelles 3 / 6 / 12 / 30 dB | ✅ | |
| Solo intelligent | ✅ | |
| Inversion de phase | ✅ | |
| Optimisation CPU | 🟡 | mesurée : 1,4 % d'un cœur en zéro latence (24 bandes) ; ~13 % en Naturelle / Linéaire (à optimiser) |
| Copier / coller de bandes et de presets entre instances | ✅ | bandes (presse-papiers), presets (fichiers) |
| Surfaces de contrôle Pro Tools | ⛔ | hors périmètre (Ableton) |
| Saisie au clavier par double-clic | ✅ | |
| MIDI Learn (avec contrôle de la bande active) | 🟡 | via le mapping MIDI d'Ableton |
| Graphismes accélérés GPU | ❌ | rendu logiciel JUCE |
| Grand vumètre de sortie avec crête | ✅ | |
| Undo / Redo, A/B | ✅ | |
| Interpolation des paramètres (sans clics) | ✅ | |
| Automation à l'échantillon près | 🟡 | tous les 32 échantillons (0,7 ms) ; ~20 Hz en modes FIR |
| Aide intégrée avec bulles | ✅ | bulles, lignes d'aide et mode d'emploi complet avec recherche |
| Formats VST / VST3 / AU / CLAP / AAX | 🟡 | VST3 + AU + Standalone ; CLAP possible ; VST2 et AAX nécessitent des SDK sous licence |

## Bugs connus
Aucun bug connu ouvert.
Corrigé le 02/12/2026 : fréquences et niveaux affichés avec toutes leurs décimales (« 304.7192 Hz »).
Corrigé le 02/12/2026 : clic rare au passage en phase linéaire (ou naturelle) quand le nouveau filtre, préparé en arrière-plan, arrivait en retard
(vu sur le Mac de GitHub, reproduit en retardant le filtre exprès) : le son ne remonte plus avant son arrivée. (Corrigés à l'étape 3 : saisie kHz, clics de type / pente / désactivation, NaN.)

## À noter
- Paramètres : 11 globaux + 24 × 19 = 467 (+ 1 « programme ») ; état version 9. Le type « Passe-tout » a été ajouté en fin de liste pour ne pas changer les types des projets existants.
- Tests dans Ableton (sauvegarde du projet, automation, écoute) : manuels, procédure donnée à chaque étape.

## Commandes
- Compiler + tester : `powershell -ExecutionPolicy Bypass -File D:\Plugins\build.ps1`
- Installer dans Ableton (Ableton fermé) : `powershell -ExecutionPolicy Bypass -File D:\Plugins\install.ps1`

## Historique
- 29/11/2026 — v1.0.0 publiée (avant le cahier des charges).
- 30/11/2026 — Audit validé ; étape 2 bis (banc de test) ; étape 3 (modules, 4 bugs corrigés, All Pass, entrée, bypass, état versionné) — 91/91 tests (Windows + Mac).
- 30/11/2026 — Étape 4 : gestes conformes, sélection multiple, solo, vumètre, clavier/aimantation, zoom horizontal, agrandir — 108/108 tests (Windows + Mac).
- 30/11/2026 — Étape 5 : analyseur réglable (FFT, vitesse, lissage, inclinaison, échelle, plancher), gel, pics, Spectrum Grab — 121/121 tests.
- 30/11/2026 — Étape 7 : EQ dynamique complet (on/off, attaque, relâchement, crête/RMS, sidechain externe), état v3 complet et migration — 137/137 tests.
  Corrigés en route : détecteur crête lisant 1 dB trop bas, « RMS » qui suivait les crêtes ; état sauvegardé incomplet (valeurs par défaut non écrites).
- 30/11/2026 — Étape 8 : presets (usine + utilisateur), Undo/Redo, A/B, gain auto, inversion de phase, copier/coller de bandes, état v4 — 163/163 tests.
  Le test d'ouverture de fenêtres ne tourne plus sur le PC (il volait le premier plan aux jeux) : GitHub uniquement.
- 30/11/2026 — Étape 9 : modes de phase Naturelle et Linéaire (FIR + convolution), latence annoncée, alignements, état v5 — 189/189 tests.
  Corrigés en route : phase analogique brute impossible à Nyquist (→ phase minimale par cepstre) ; clic au passage en linéaire (→ attente de la latence avant la remontée).

## Outils de développement
- `PrismEQSnapshot.exe [mode de phase]` avec `PRISMEQ_SNAPSHOT=<fichier.png>` : dessine l'interface **hors écran** (aucune fenêtre,
  ne vole pas le premier plan) avec 4 bandes de démonstration et enregistre l'image. Sert à vérifier la mise en page sans DAW.
- 30/11/2026 — Fonctions rapides Pro-Q 4 : Tilt plat, Brickwall, filtre du détecteur réglable, mesure CPU, échelle de l'interface 75–150 %, état v6 — 199/199 tests.
  Restent (gros chantiers) : EQ Sketch, EQ Match, Spectral dynamics, modes Character, pentes continues, instance list / collisions.
- 01/12/2026 — EQ Sketch : dessin à la souris → bandes réelles (ajustement prudent, testé sur 6 cas) — 205/205 tests.
- 01/12/2026 — EQ Match : référence (sidechain ou capture) vs son de la piste, correction lissée et plafonnée, proposition validée par l'utilisateur — 210/210 tests.
- 01/12/2026 — Spectral dynamics : 3ᵉ mode de détection « Spectral » (correction fréquence par fréquence), intensité, affichage corail, état v7 — 224/224 tests.
  Corrigés en route : réduction à 65 % de la cible (lobe de la fenêtre → niveau pris sur ±2 cases) ; clic à l'activation (la correction classique retombe en douceur).
- 01/12/2026 — Caractère (modes Character) : Propre / Doux / Chaud, coloration de la seule correction, suréchantillonnée, état v8 — 245/245 tests.
- 02/12/2026 — Nouvelle interface « prisme » : couleur = fréquence, courbe à tirer, poignées de largeur, formes en boutons, zones nommées — 245/245 tests + 11/11 gestes.
- 02/12/2026 — Pentes continues sur toutes les formes, état v9 ; clic rare au changement de mode de phase corrigé — 275/275 tests + 15/15 gestes.
- 02/12/2026 — Étape 11 : liste des pistes, réglage à distance, collisions — 283/283 tests, 15 gestes, 24 vérifications multi-pistes.
- 02/12/2026 — Version 1.1.0 : notices et page de téléchargement mises à jour.
- Sidechain utilisable en deux clics (défaut signalé par l'utilisateur), inclus dans la 1.1.0.
- Mode d'emploi complet dans le plugin (après la 1.1.0).
- Version 1.1.1 : mode d'emploi intégré ; liens de téléchargement directs en haut de la page GitHub (un ami ne trouvait pas l'installateur Mac).
