# PrismEQ

## ⬇️ Télécharger

| | |
|---|---|
| **Mac** | **[PrismEQ-macOS.zip](https://github.com/francoisdouillet/eqableton/releases/latest/download/PrismEQ-macOS.zip)** : double-cliquez dessus, puis sur « Installer PrismEQ.pkg » |
| **Windows** | **[PrismEQ-Windows.zip](https://github.com/francoisdouillet/eqableton/releases/latest/download/PrismEQ-Windows.zip)** : suivez le fichier LISEZ-MOI.txt |

Ces liens donnent toujours la dernière version. Le bouton vert « Code » et les fichiers « Source code » de cette page ne
contiennent **pas** l'installateur : ils servent seulement à compiler le plugin soi-même.

Égaliseur paramétrique 24 bandes : EQ dynamique et spectral, placement stéréo par bande (L/R/Mid/Side),
pentes continues jusqu'à 96 dB/oct, modes de phase, EQ Match, collisions entre pistes, analyseur de spectre.
Formats : **VST3** (Windows/Mac), **AU** (Mac : Logic, GarageBand), **Standalone**.

## Installation

### Windows
Copiez `PrismEQ.vst3` dans `C:\Program Files\Common Files\VST3`, puis relancez le scan des plugins de votre DAW.

### macOS (Apple Silicon et Intel)
Double-cliquez sur **Installer PrismEQ.pkg** : il installe l'AU et le VST3 dans `/Library/Audio/Plug-Ins`.
Si macOS bloque l'installateur (il n'est pas signé par Apple) : Réglages Système > Confidentialité et sécurité >
« Ouvrir quand même ». Le guide pas à pas est dans `LISEZ-MOI.txt`, livré avec l'installateur.

## Utilisation
Le **[mode d'emploi complet](docs/mode-emploi.md)** est aussi dans le plugin : bouton « ? » ou touche F1.

| Action | Effet |
|---|---|
| Attraper la courbe et tirer, ou double-clic dans le vide | Créer une bande |
| Glisser un point | Fréquence / gain (Q pour les coupe-bas, coupe-haut et notch) |
| Maj + glisser | Réglage fin |
| Molette, ou poignées de chaque côté du point | Q (largeur) |
| Maj + molette | Pente |
| Double-clic sur un point | Activer / couper la bande |
| Bouton « Pistes » | Voir et régler les autres PrismEQ, repérer les collisions |
| Clic droit sur un point | Type, pente, stéréo, bypass, supprimer |
| Alt+clic, Suppr | Supprimer la bande |

## Compiler soi-même
Il faut CMake 3.22+ et un compilateur C++17 (Visual Studio 2022 sur Windows, Xcode sur Mac).
JUCE est téléchargé automatiquement s'il n'est pas dans le dossier `JUCE/`.
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Les plugins se trouvent dans `build/PrismEQ_artefacts/Release/`.

## Compilation automatique (GitHub Actions)
Chaque envoi sur GitHub compile Windows et Mac (onglet **Actions**, puis le lien de la compilation, section **Artifacts**).
Pour publier une version téléchargeable, créez un tag : changez le numéro dans `CMakeLists.txt` et le texte de
`installer/NOUVEAUTES.md`, puis `git tag v1.1.0` et `git push origin v1.1.0` (même numéro).
L'onglet **Releases** contiendra alors `PrismEQ-Windows.zip` et `PrismEQ-macOS.zip`.

## Licence
Construit avec [JUCE](https://juce.com) (AGPLv3 ou licence commerciale JUCE).
Distribuer PrismEQ gratuitement avec son code source public est compatible avec l'AGPLv3.
