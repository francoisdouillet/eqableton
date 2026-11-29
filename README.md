# PrismEQ

Égaliseur paramétrique 24 bandes : EQ dynamique, placement stéréo par bande (L/R/Mid/Side),
pentes jusqu'à 96 dB/oct, analyseur de spectre.
Formats : **VST3** (Windows/Mac), **AU** (Mac : Logic, GarageBand), **Standalone**.

## Installation

### Windows
Copiez `PrismEQ.vst3` dans `C:\Program Files\Common Files\VST3`, puis relancez le scan des plugins de votre DAW.

### macOS (Apple Silicon et Intel)
Double-cliquez sur **Installer PrismEQ.pkg** : il installe l'AU et le VST3 dans `/Library/Audio/Plug-Ins`.
Si macOS bloque l'installateur (il n'est pas signé par Apple) : Réglages Système > Confidentialité et sécurité >
« Ouvrir quand même ». Le guide pas à pas est dans `LISEZ-MOI.txt`, livré avec l'installateur.

## Utilisation
| Action | Effet |
|---|---|
| Double-clic dans la courbe | Créer une bande |
| Glisser un point | Fréquence / gain (Q pour les coupe-bas, coupe-haut et notch) |
| Maj + glisser | Réglage fin |
| Molette | Q |
| Clic droit sur un point | Type, pente, stéréo, bypass, supprimer |
| Alt+clic, double-clic sur un point, Suppr | Supprimer la bande |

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
Pour publier une version téléchargeable, créez un tag : `git tag v1.0.0` puis `git push origin v1.0.0`.
L'onglet **Releases** contiendra alors `PrismEQ-Windows.zip` et `PrismEQ-macOS.zip`.

## Licence
Construit avec [JUCE](https://juce.com) (AGPLv3 ou licence commerciale JUCE).
Distribuer PrismEQ gratuitement avec son code source public est compatible avec l'AGPLv3.
