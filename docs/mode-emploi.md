# PrismEQ : mode d'emploi

## Bien démarrer

PrismEQ est un égaliseur : il renforce ou adoucit certaines fréquences d'un son. Posez-le sur une piste et lancez la lecture.

- Attrapez la ligne et tirez vers le haut pour renforcer, vers le bas pour adoucir. Une **bande** se crée sous la souris.
- Déplacez le point : gauche-droite pour choisir la fréquence, haut-bas pour le volume.
- Tournez la molette sur le point pour élargir ou resserrer la zone touchée.
- Tirez la courbe ailleurs pour ajouter une autre bande. Il y en a 24 au maximum.

Les réglages de la bande choisie s'affichent en bas. Si vous vous trompez, Ctrl+Z annule.

### Lire les couleurs

La couleur indique la fréquence : rouge pour les graves, jaune et vert pour les médiums, bleu et violet pour les aigus. Un point jaune agit donc dans les bas-médiums, où qu'il soit affiché.

### Trois conseils

- Coupez avant de renforcer : enlever ce qui gêne sonne souvent plus naturel.
- Comparez à volume égal avec **Gain auto**, sinon le son le plus fort paraît toujours meilleur.
- Vérifiez avec **Bypass** que le son est vraiment mieux avec l'égaliseur.

## Le graphique

De gauche à droite : les fréquences, des graves aux aigus. De bas en haut : le volume en décibels (dB). La ligne du milieu, à 0 dB, ne change rien.

- La **courbe lumineuse** est le résultat de toutes les bandes ensemble.
- Le **spectre coloré** est le son après l'égaliseur. Le gris est le son avant.
- Les **points numérotés** sont les bandes. Leur halo grossit quand le son est fort à cet endroit.
- Les **zones** en haut (Sub, Basses, Présence…) s'allument sous la souris, et leur rôle s'affiche.

### Les zones du son

| Sub, 20 à 60 Hz | Se ressent plus qu'il ne s'entend |
|---|---|
| Basses, 60 à 250 Hz | Corps, rondeur, punch |
| Bas-médiums, 250 à 500 Hz | Chaleur ; vite étouffé si trop chargé |
| Médiums, 500 Hz à 2 kHz | Présence des notes ; nasal si trop fort |
| Présence, 2 à 6 kHz | Attaque et clarté ; agressif si trop fort |
| Brillance, 6 à 20 kHz | Air et éclat ; sifflantes |

### Zoom et affichage

- Ctrl+molette : zoomer sur les fréquences. Alt+molette : faire défiler.
- Clic droit dans le vide : réinitialiser le zoom, afficher un clavier de piano, aimanter les bandes aux notes, coller des bandes.
- Le menu **± 12 dB** en haut à droite change l'échelle verticale, pas le son.

## Créer et régler les bandes

### Créer

- Attrapez la courbe et tirez.
- Ou double-cliquez dans le vide, et gardez le bouton enfoncé pour régler tout de suite.
- Ou attrapez un petit triangle au sommet d'un pic du spectre, et tirez vers le bas : idéal contre une résonance.

### Régler

- Glissez le point. Gardez Maj enfoncé pour un réglage fin.
- Largeur : molette, ou les deux poignées de chaque côté du point (Cloche, Notch et Passe-bande).
- Pente : Maj+molette.
- Sur un coupe-bas, un coupe-haut ou un filtre sans gain, glisser en hauteur règle le Q.

### Les potards du bas

| Fréquence | L'endroit où la bande agit |
|---|---|
| Gain | Combien elle renforce ou adoucit |
| Q | Sa largeur : petit Q = large, grand Q = étroit |
| dB/oct | Sa pente, c'est-à-dire la raideur de ses bords |

Double-cliquez sur un potard pour revenir à sa valeur de départ. Cliquez sur le chiffre pour taper une valeur, par exemple « 1,2k ».

### Plusieurs bandes à la fois

- Glissez dans le vide pour entourer plusieurs points, ou Ctrl+clic sur chacun. Ctrl+A les prend tous.
- Glissez-en un : tous suivent.
- Ctrl+C puis Ctrl+V copie les bandes, même vers un PrismEQ d'une autre piste.

### Écouter, couper, supprimer

- **Solo** fait entendre seulement la zone de la bande.
- Double-clic sur un point, ou l'interrupteur **On** : activer ou couper la bande.
- Alt+clic, touche Suppr ou bouton **Supprimer** : l'effacer.

## Les formes de filtre

Les dix boutons en bas à gauche changent la forme de la bande.

| Cloche | Renforce ou creuse autour d'une fréquence. La plus utile |
|---|---|
| Shelf grave | Monte ou baisse tout ce qui est en dessous |
| Shelf aigu | Monte ou baisse tout ce qui est au-dessus |
| Coupe-bas | Supprime les graves sous la fréquence : souffle, chocs de micro |
| Coupe-haut | Supprime les aigus au-dessus de la fréquence |
| Notch | Supprime une fréquence précise : ronflette, larsen |
| Passe-bande | Ne garde que la zone choisie : effet téléphone |
| Tilt | Bascule tout le son, plus clair ou plus sombre |
| Tilt plat | Le même basculement, en ligne droite sur toutes les fréquences |
| Passe-tout (phase) | Ne change pas le volume, seulement la phase. Usage avancé |

### Les pentes

Plus la pente est raide, plus le filtre coupe net.

- De 6 à 96 dB par octave, toutes les valeurs. La Cloche, le Notch et le Passe-bande commencent à 12.
- Pour nettoyer des graves, 12 à 24 dB/oct suffit presque toujours.
- Une Cloche raide a un sommet plat et des bords nets. Les filtres très raides résonnent un peu autour de leurs bords.
- **Brickwall**, tout au bout, est un mur presque vertical, pour les coupe-bas et coupe-haut. Il n'est vraiment vertical qu'en phase Naturelle ou Linéaire.

## Stéréo : gauche, droite, milieu, côtés

Le menu **Stéréo** choisit la partie du son que la bande touche.

| Stéréo | Les deux côtés à l'identique |
|---|---|
| Gauche, Droite | Un seul côté |
| Mid | Ce qui est au centre : voix, kick, basse |
| Side | Ce qui est sur les côtés : ambiances, largeur |

- Pour resserrer les graves au centre : un coupe-bas vers 120 Hz placé sur **Side**.
- Pour élargir un mix : un léger Shelf aigu placé sur **Side**.

## EQ dynamique

Une bande normale agit tout le temps. Une bande **dynamique** n'agit que lorsque le son dépasse un niveau. Elle peut par exemple adoucir une voix seulement quand elle devient agressive.

- Choisissez une bande (Cloche, Shelf ou Tilt) et cliquez sur **Dynamique**.
- Laissez jouer environ trois secondes : le seuil se règle tout seul.
- La courbe bouge en direct, et le cadre **Correction dynamique** garde les cinq dernières secondes.

### Les réglages

| Plage | Jusqu'où la bande bouge. Négative : elle baisse. Positive : elle monte |
|---|---|
| Seuil | Le niveau à partir duquel elle réagit. L'anneau blanc montre le niveau du son en direct |
| Attaque | La vitesse de réaction. Courte pour suivre les coups |
| Relâchement | La vitesse de retour à la normale |
| Caler | Règle le seuil tout seul, d'après le son des secondes suivantes |

### Le type de détection

| Crête | Réagit aux pointes : percussions |
|---|---|
| RMS | Réagit au niveau moyen, plus doux : voix, nappes |
| Spectral | Corrige seulement les fréquences qui dépassent, et laisse leurs voisines intactes. Ajoute environ 43 ms de retard |

### Rien ne bouge ?

Un message sur le graphique en donne la raison : Plage à 0 dB, son sous le Seuil, sidechain muet ou non branché.

## Sidechain : creuser à chaque kick

Le sidechain laisse une autre piste déclencher la bande. L'usage classique : la basse s'efface un instant à chaque coup de kick, et les deux restent lisibles.

- Posez PrismEQ sur la piste à creuser, la **basse** par exemple.
- Dans Ableton, choisissez la piste du **kick** dans la section Sidechain du plugin.
- Lancez la lecture. Le son du kick apparaît en orange sur le graphique.
- Créez une bande là où la basse gêne le kick, souvent entre 50 et 120 Hz.
- Cliquez sur **Dynamique**. Si la source affiche encore « Piste », choisissez **Sidechain**.
- Laissez jouer environ trois secondes. La courbe plonge à chaque kick.

### Ajuster

- Plus fort : baissez la **Plage** vers −9 ou −12 dB, puis cliquez sur **Caler**.
- Plus court ou plus long : réglez le **Relâchement**. Environ 80 ms suit un kick, 200 ms fait « pomper » le son.
- **Filtre…** choisit ce que la bande écoute. Avec un sidechain, elle écoute presque tout le son. Avec la piste, elle écoute sa propre zone.

## Plusieurs pistes et collisions

Le bouton **Pistes**, en bas à droite du graphique, réunit les PrismEQ du projet.

- **Régler** ouvre l'égaliseur d'une autre piste dans cette fenêtre. Le bandeau blanc permet de revenir.
- Un clic sur une piste compare votre son à elle seule. Son spectre s'affiche en trait blanc.
- Un double-clic sur son nom la renomme. L'interrupteur la coupe ou l'active.

### Les collisions

Les marqueurs blancs signalent les fréquences où deux pistes sont fortes en même temps. Chacun porte le nom de la piste qui gêne. Tirez un marqueur vers le bas pour lui laisser la place.

C'est une aide pour l'oreille, pas un verdict : deux sons peuvent être faits pour se mélanger.

### À savoir

- Seules les pistes qui ont PrismEQ apparaissent.
- Les niveaux sont pris à la sortie de PrismEQ, avant les effets suivants et le volume de la piste.
- Si la fenêtre d'une piste est déjà ouverte, réglez-la dans cette fenêtre.
- La croix cache la liste et garde les marqueurs. Le bouton Pistes arrête tout.

## Dessiner et EQ Match

### Dessiner

Cliquez sur **Dessiner**, tracez la courbe voulue, puis relâchez. PrismEQ crée les bandes correspondantes, que vous pouvez ensuite régler une par une.

Le dessin remplace les bandes actuelles. Ctrl+Z les rétablit, Échap quitte sans rien faire.

### EQ Match

EQ Match rapproche l'équilibre de votre son de celui d'une référence, par exemple un morceau que vous aimez.

- Cliquez sur **Match**.
- Choisissez la référence : une autre piste branchée en sidechain, ou cette piste si vous y jouez d'abord la référence.
- Cliquez sur **Écouter** à côté de Référence et laissez jouer le morceau, puis arrêtez.
- Faites de même à côté de Votre son.
- Cliquez sur **Proposer**. La proposition s'affiche en pointillés verts.
- Réglez l'**Intensité** et le nombre de bandes, puis **Appliquer** ou **Annuler**.

Appliquer remplace les bandes actuelles. EQ Match copie l'équilibre des fréquences, pas le timbre ni la dynamique.

## Caractère

Le menu **Caractère** ajoute une couleur de type analogique.

| Propre | Aucune coloration |
|---|---|
| Doux | Une couleur légère et discrète |
| Chaud | Un son plus rond et plus dense |

Seul ce que l'égaliseur change est coloré. Sans bande, le menu n'a donc aucun effet, et la couleur augmente avec la correction et le niveau du son. Aucun retard n'est ajouté.

## Modes de phase et latence

Ce menu, à droite en bas, choisit la façon de calculer les filtres. En cas de doute, gardez **Zéro latence**.

| Zéro latence | Aucun retard et très peu de processeur. Convient presque partout |
|---|---|
| Naturelle | Plus proche d'un égaliseur analogique dans les aigus. Aucun retard, plus de processeur |
| Linéaire | Ne décale aucune fréquence. Pour le mastering ou les pistes parallèles. Ajoute un retard |

- Le retard en Linéaire dépend de la résolution : environ 43 ms en Basse, 85 en Moyenne, 170 en Haute, à 48 kHz. Une résolution plus haute est plus précise dans les graves.
- Ableton compense ce retard à la lecture. Il gêne seulement pour jouer en direct.
- En Linéaire, les sons très percussifs peuvent avoir un léger écho avant l'attaque. Revenez alors à Zéro latence.
- Changer de mode coupe le son un court instant.

## Volumes et options de sortie

| Entrée | Le volume avant l'égaliseur |
|---|---|
| Sortie | Le volume après |
| Échelle gain | Multiplie le gain de toutes les bandes : 50 % adoucit tout de moitié, 0 % annule |
| Gain auto | Compense le changement de volume des bandes, pour comparer à volume égal |
| Ø | Inverse la polarité du son. Utile si deux micros s'annulent |
| Bypass | Fait entendre le son d'origine |

Le vumètre à droite montre le niveau de sortie. Le chiffre au-dessus garde le niveau le plus haut : rouge, il a dépassé 0 dB. Cliquez sur le vumètre pour le remettre à zéro.

## L'analyseur de spectre

- **Pre** montre le son avant l'égaliseur, **Post** après, **Pre + Post** les deux, **Off** aucun.
- **Geler** fige l'image pour l'étudier. Le son continue normalement.
- **Réglages** ouvre les options d'affichage.

### Les options

| Résolution | Plus elle est haute, plus les graves sont détaillés, et plus l'image est lente |
|---|---|
| Vitesse | Rapide pour voir les attaques, lente pour l'équilibre général |
| Lissage | Simplifie le tracé |
| Inclinaison | Compense la baisse naturelle des aigus. 4,5 dB/oct convient à la plupart des musiques |
| Échelle verticale, plancher | La plage de niveaux affichée |

Les mêmes options permettent de cacher les pics, le spectre du sidechain et la courbe de correction dynamique.

## Presets, A/B et annulation

- Le bouton **Presets** propose des réglages de départ : Voix, Basse, Kick, Synthé, Bus, Mastering. « Initialiser » remet tout à zéro.
- **Enregistrer sous…** garde vos propres réglages dans Documents, dossier PrismEQ, puis Presets.
- Les flèches, ou Ctrl+Z et Ctrl+Y, annulent et rétablissent.
- **A** et **B** gardent deux réglages complets : cliquez pour passer de l'un à l'autre. **A→B** copie le réglage actuel dans l'autre.
- **Taille** agrandit la fenêtre ou l'interface, de 75 à 150 %. Le coin en bas à droite se tire aussi.

Tout est enregistré avec votre projet. Les réglages sont automatisables dans Ableton.

## Raccourcis

Cliquez d'abord sur le graphique : selon les logiciels, les touches peuvent sinon partir vers Ableton. Sur Mac, Ctrl devient Cmd.

### À la souris

| Tirer la courbe | Créer une bande |
|---|---|
| Double-clic dans le vide | Créer une bande |
| Glisser un point | Fréquence et gain |
| Maj+glisser | Réglage fin |
| Molette | Largeur (Q) |
| Maj+molette | Pente |
| Double-clic sur un point | Activer ou couper |
| Alt+clic sur un point | Supprimer |
| Clic droit sur un point | Toutes les options de la bande |
| Ctrl+clic, ou entourer | Choisir plusieurs bandes |
| Ctrl+molette | Zoomer |
| Alt+molette | Défiler |

### Au clavier

| Ctrl+Z, Ctrl+Y | Annuler, rétablir |
|---|---|
| Ctrl+A | Choisir toutes les bandes |
| Ctrl+C, Ctrl+V | Copier, coller des bandes |
| Suppr | Supprimer les bandes choisies |
| Échap | Ne rien choisir, ou fermer cette aide |
| F1 | Ouvrir ou fermer cette aide |

## Recettes

Des points de départ, à ajuster à l'oreille.

### Voix

- Coupe-bas vers 90 Hz pour enlever les chocs et le souffle.
- Cloche de −2 à −3 dB vers 300 Hz si elle est étouffée.
- Cloche de +2 dB vers 3 kHz pour la clarté.
- Si les « s » sifflent : Cloche dynamique vers 6 à 8 kHz, Plage à −6 dB.

### Kick et basse

- Donnez une zone à chacun : par exemple le kick vers 60 Hz et la basse vers 100 Hz.
- Creusez chez l'un ce que vous renforcez chez l'autre.
- Ou utilisez le sidechain pour que la basse s'efface à chaque coup.

### Trouver une fréquence qui gêne

- Créez une Cloche étroite (Q vers 6) avec +10 dB, et baissez le volume de sortie par précaution.
- Promenez-la lentement : là où le son devient vraiment désagréable, vous avez trouvé.
- Passez alors son gain à −3 ou −6 dB.

### Nettoyer un mix

- Coupe-bas sur les pistes qui n'ont pas besoin de graves : voix, guitares, synthés aigus.
- Ouvrez **Pistes** pour voir quels sons se disputent la même place.

## Dépannage

### Je n'entends aucune différence

- Vérifiez que **Bypass** est éteint et que la bande est sur **On**.
- Vérifiez que l'**Échelle gain** n'est pas à 0 %.
- Vérifiez que le son contient quelque chose à cette fréquence, en regardant le spectre.

### Je n'entends qu'une partie du son

Le **Solo** d'une bande est sans doute allumé. Un bandeau jaune l'indique en haut du graphique.

### Le sidechain ne fait rien

- Lisez le message affiché sur le graphique.
- Vérifiez la piste choisie dans la section Sidechain d'Ableton, et que la lecture est lancée.
- Vérifiez que la source de la bande est **Sidechain**, puis cliquez sur **Caler**.

### Le son est en retard quand je joue

Repassez en **Zéro latence**, et évitez la détection **Spectral**. La latence totale est affichée en bas à droite.

### L'ordinateur peine

Les modes Naturelle et Linéaire demandent nettement plus de calcul. Gardez Zéro latence sur la plupart des pistes.

### Une autre piste n'apparaît pas dans Pistes

Il lui faut aussi un PrismEQ, dans le même format : les versions VST3 et AU ne se voient pas entre elles.
