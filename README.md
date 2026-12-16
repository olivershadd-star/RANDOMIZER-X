# RANDOMIZER X 0.2.1

Édition expérimentale indépendante qui reprend le moteur et les outils d’édition de Randomizer 1.3. L’arrangement automatique propose plusieurs formes selon la famille du style.

**0.2.1 : rangement du code**, sans changement de son : les mêmes graines donnent exactement les mêmes racks qu'en 0.2.0.

**Nouveau en 0.2.0 : un seul livre de recettes.** Comme MODURAND, chaque style est une recette riche avec un **socle** qui ne bouge jamais, quelques **variantes** complètes, une **ouverture** qui élargit les choix et des **surprises comptées**. Les fragments et les cartes X ne sont plus tirés en vrac à côté : ils arrivent comme surprises, deux au maximum par morceau. Un tirage sonne faux ? Le bouton **Mauvais tirage** le note, et ce mélange sortira moins souvent. Détails plus bas, dans « Le livre de recettes ».

Depuis la 0.1.2, les kicks générés des styles Techno, Techno indus comprise, jouent les quatre temps avec le même son dans toutes les variantes. Tu peux toujours modifier la piste à la main.

**Un rack modulaire qui se câble tout seul, pour Ableton Live.** Gratuit, par ANKS Labs.

Le bouton **Boucle / Arrangement** reste accessible dans toutes les vues. **Boucle** met en pause la lecture de la grille et sa courbe MOUVEMENT. **Vider la grille** efface l’arrangement et peut être annulé. Clique sur le BPM pour saisir le tempo de la lecture locale. Quand le transport d’Ableton joue, il fournit son tempo.

Sur un potard modulé, l’aiguille blanche indique la valeur de base et le repère violet suit la valeur jouée. Tourner le potard recale le mouvement autour de la nouvelle valeur.

Tu choisis un style, tu appuies sur **RANDOM** : RANDOMIZER X choisit les parties (kick, basse, hats, acid…), place les modules, tire les câbles, règle les boutons et écrit les motifs. Ça joue tout de suite. Ensuite tu gardes, tu jettes, tu retouches, et tu fais le morceau dans Ableton.

[![Télécharger](https://img.shields.io/badge/T%C3%A9l%C3%A9charger-derni%C3%A8re%20version-f0a030?style=for-the-badge)](../../releases/latest)

---

## Installer (Windows)

1. Clique sur **Télécharger** ci-dessus, puis sur le fichier `RANDOMIZER-X-Windows-x64-X.Y.Z.zip` (rubrique *Assets*). Le numéro le plus haut est la dernière version.
2. Clic droit sur le zip, **Extraire tout**.
3. Copie le dossier `VST3\RANDOMIZER X.vst3` dans `C:\Program Files\Common Files\VST3`.
4. Dans Ableton : **Préférences → Plug-ins → Dossier système VST3 = On**, puis **Relancer l'analyse**.
5. RANDOMIZER X apparaît dans **Plug-ins → ANKS Labs**. Glisse-le sur une piste MIDI.

Sans Ableton : lance `Application\RANDOMIZER X.exe` et clique sur le bouton **lecture** rond en haut à droite.

> Windows peut afficher « Windows a protégé votre ordinateur » : *Informations complémentaires* → *Exécuter quand même* (programme gratuit, non signé).

---

## Prise en main

> Dans RANDOMIZER X, le bouton **?** affiche ce mode d'emploi. Survole un bouton pour voir ce qu'il fait.
> La fenêtre s'adapte à ton écran et s'agrandit en tirant le coin en bas à droite.

En haut, cinq onglets : **Pistes** (tes pistes et leurs modules), **Rack** (le patch d'une piste, à câbler à la main), **Mixeur** (la table de mixage), **Arrange** (le morceau en blocs de variantes) et **Notes** (écrire les notes d'une piste à la main).

1. **Choisis un style** dans la liste en haut à gauche (Techno, Electro, Indus, Hardcore, IDM / Ambient).
2. Appuie sur **RANDOM**. Lance la lecture dans Ableton, ou clique sur le bouton **lecture** rond en haut à droite.
   - Le **tempo** du rack s'affiche en gros sous la barre du haut (Acidcore vers 160, Hardcore indus 170-185, Techno suédoise 138, IDM 90-100…). **Dans Ableton, règle le tempo du projet dessus** : un plugin ne peut pas changer le tempo d'Ableton lui-même. Le tempo passe en **orange** quand Ableton n'est pas dans la plage du style. Dans l'application seule, le rack joue à ce tempo (double-clic dessus pour le changer).
3. Chaque ligne de l'onglet **Pistes** est une **piste** (16 au maximum) :
   - les **16 pas** du motif qui joue, avec le pas en cours qui avance ;
   - **A à H** : les 8 variantes de la piste. Clique pour écouter ;
   - **dé** : refait cette piste (même rôle, même place) ;
   - **cadenas** : RANDOM, VARIATION et Random knobs ne touchent plus à cette piste ;
   - **S** : solo (plusieurs possibles, rien n'est effacé) · **M** : muet · **vague** : glissé, transition douce entre variantes ;
   - **clic droit** sur la ligne : Nouvelles notes, Changer le son, Refaire B-H, pistes liées, éditer les notes, notes figées, jouée par Ableton, monter, descendre, retirer ;
   - **double-clic** sur la ligne : ouvre ses notes dans l'onglet **Notes**.

### Notes : écrire et changer les notes à la main (1.3.0)

Le hasard fait le squelette ; ensuite tu reprends la main. Double-clic sur une piste (ou onglet **Notes**) :

- **Batteries** : une barre par pas, sa hauteur est la **force** du coup. Clic pour ajouter un coup, glisser pour en peindre plusieurs, clic sur un coup pour l'enlever, glisser vers le haut ou le bas pour changer sa force. **Clic droit** : force, **condition** (un tour sur deux, un sur quatre, seulement dans les roulements, une fois sur deux au hasard) et **roulement** (2 à 4 coups sur le pas).
- **Basse, lead** : une grille de notes comme le piano roll d'Ableton. Clic pour poser une note, glisser à droite pour la **prolonger**, glisser en haut ou en bas pour changer sa **hauteur**, clic sur une note pour l'enlever. **Clic droit** : accent, glissé depuis la note d'avant, durée. **Gamme** n'affiche que les notes de la gamme du morceau (on ne peut pas faire faux), **Chromatique** les 12.
- **Accords, nappes** : tu écris le rythme ; les notes viennent de l'harmonie.
- En haut : la **variante** écrite (A à H ; **Suit la lecture** montre celle qui joue), la **longueur** (de 4 pas à 4 mesures ; en l'allongeant, le motif est recopié dans les nouvelles mesures), **Copier sur A à H**, **Effacer**.
- **Notes figées** : dès que tu écris une note, la piste se fige. RANDOM ne change plus que son **son** (les notes restent), VARIATION et LIBERTÉ ne touchent plus à ses notes. Décoche pour la rendre au hasard.
- **Convertir en notes** : pour les séquenceurs qui écrivent tout seuls (TURING, ARP, euclidien, aléatoire), ce qu'ils jouent devient une ligne de notes que tu peux changer.
- **Jouée par Ableton** : la piste ne joue plus son séquenceur mais les notes MIDI qu'Ableton lui envoie, sur le **canal de son numéro** (piste 3 = canal 3). Dans Ableton : crée une piste MIDI, dans **MIDI To** choisis la piste où est RANDOMIZER X, puis **RANDOMIZER X**, puis le canal. Tu écris ta ligne dans le piano roll d'Ableton (ou avec MLG), RANDOMIZER X fait le son.

### Choisir ses pistes

- **+ Piste** : ajoute la piste de ton choix (Kick, Perc, Lead…), générée pour aller avec le reste. Deux leads, trois percs : c'est possible.
- **Noyaux** : charge une liste de pistes toute faite (Techno 6 pistes, Indus 8 pistes…) et la tire dans le style choisi. **Enregistrer mes pistes comme noyau** garde ta liste pour plus tard (dossier `Documents\ANKS Labs\RANDOMIZER X\Noyaux`). **Tout vider** repart de zéro.
- **RANDOM tire : Mes pistes** : RANDOM refait les pistes que tu as, dans le même ordre (les pistes verrouillées restent). **Le style choisit** : RANDOM laisse le style décider combien de pistes et lesquelles.

Méthode : construis un noyau (ex. Kick, Snare, Perc, Basse, Atmos, Perc), RANDOM jusqu'à ce qu'il te plaise, verrouille ce qui est bon, puis ajoute les pistes suivantes une par une avec **+ Piste**.

4. **VARIATION** (Léger / Moyen / Fort) garde le patch et change le rythme et une partie des réglages. **Random knobs** change tous les réglages sans toucher aux câbles. **Annuler** revient en arrière.
5. Clique sur une **piste** pour voir à droite **sa chaîne de modules**, ses **4 boutons clés** (l'anneau violet montre la modulation de ce réglage), ses modulations et tous ses modules. Tout se règle, y compris les sons MS1, RMC7, Plaits et MODULAR :
   - **Changer le son** : garde le rythme et les notes, change ce qui joue (synthèse d'origine, son RMC7 de telle catégorie, modules MODULAR, Plaits, kit…).
   - **Nouvelles notes** : l'inverse, garde le son et tire un nouveau motif (dans les 8 variantes).
   - **+ Effet** : ajoute un effet à la fin de la partie, rangé par origine (Surge, MODULAR, FRAGMENT ENGINE, RMC7, origine).
   - **MODULATIONS** : voir plus bas.
   - **Retirer** (sur la carte d'un effet ou d'un filtre) : l'enlève, le son passe au module suivant.
   - Sur un module MS1 : **Preset**, **Filtre**, **Résonance**, **Env. filtre**, **Table d'onde**, **Distorsion**, **Attaque**, **Déclin**, **Relâche**. Changer de preset recharge le synthé quand tu lâches le bouton.
   - Boutons **en couleur** : différents selon la variante A-H. Boutons **blancs** : les mêmes dans les 8 variantes. Tous se tournent.
   - Le bouton **Câbles** affiche le câblage.

### Le Rack : le patch d'une piste, à la main

L'onglet **Rack** montre une piste (choisie en haut à gauche) comme un vrai modulaire : chaque module avec ses boutons, son écran ou son motif, et ses prises. Les modulations (LFO, macros) sont sur la rangée du haut, le son va de gauche à droite jusqu'à la **SORTIE**.

- **Ajouter un module** : glisse-le depuis la liste de gauche (Séquenceurs, Sources, Batteries, Filtres, Modulation, Effets ; Plaits, Surge, MODULAR, RMC7, FRAGMENT…) dans le rack, ou double-clique dessus. **Chercher un module** filtre la liste.
- **Câbler** : tire un câble d'une **sortie** (à droite en bas d'un module) vers une **entrée** (à gauche). Attrape un câble par son entrée pour le déplacer, ou lâche-le dans le vide pour le débrancher. Clic droit sur une prise : débrancher.
- **Moduler** : glisse la sortie d'un LFO, d'une macro, d'une enveloppe ou d'un séquenceur sur **n'importe quel bouton**. L'anneau violet du bouton montre la modulation ; la profondeur se règle dans l'onglet Pistes. Clic droit sur un bouton : retirer la modulation. **+ source de modulation** ajoute un LFO, une macro, une enveloppe ou un suiveur.
- **Clic droit sur un module** : **Remplacer par…** (les câbles et réglages de même nom sont gardés), **Aller à la source**, débrancher ses câbles, retirer ses modulations, **retirer le module**.
- **Câbles : Aucun / Sélection / Tous** : sans câbles, avec seulement ceux du module choisi, ou tous. Les prises gardent la couleur de ce qui y est branché : **orange** audio, **bleu** note / porte, **violet** modulation. Un câble qui vient d'ailleurs (horloge, harmonie, autre piste) est un bout de câble avec son nom.
- Glisse un module par son titre pour le déplacer. **Ranger** remet tout en ordre. **− / +** (ou Ctrl + molette) pour zoomer.

Tout se rattrape avec **Annuler**. La place des modules est enregistrée avec le projet Ableton.

### Le Mixeur

L'onglet **Mixeur** est une vraie table de mixage, une tranche par piste :

- **Fader** en dB, de -∞ à +6 dB. **Double-clic** = 0 dB. **Clic sur la valeur** pour taper un chiffre (ex. -4.5).
- **Vumètre** stéréo, **M** (muet) et **S** (solo).
- **EQ 3 bandes** (GRA, MED, AIG), **BAS** = coupe-bas, **POM** = pompe sous le kick, **PAN** = panoramique.
- **REV** et **DLY** : envois vers les deux bus partagés.

Deux **bus** à droite : **Bus A** (réverbe) et **Bus B** (delay calé sur le tempo), avec leurs réglages et leur fader. Toutes les pistes y envoient : un seul espace commun, comme sur une vraie table.

Le **Master** : **Colle** (compression de bus), **Plafond** (limiteur, rien ne dépasse), la **réduction** de gain en cours et le niveau **LUFS** (volume perçu, -14 LUFS = niveau streaming, -8 = techno très fort).

**Mise à niveau auto** (allumée par défaut) : à chaque RANDOM, à chaque nouvelle piste et à chaque **Changer le son**, RANDOMIZER X écoute la piste en coulisse et la cale sur le niveau de son rôle (kick devant, hats et atmos derrière). Tes faders ne bougent pas : tu pars d'un mix équilibré et tu retouches à l'oreille.

Dans Ableton, les 16 faders sont automatisables : **« Piste 1 - volume »** à **« Piste 16 - volume »**.

### L'Arrange : faire le morceau dans le plugin

L'onglet **Arrange** construit le morceau, piste par piste, en **blocs** : un bloc = une variante A-H qui joue pendant quelques mesures, et là où il n'y a pas de bloc, la piste se tait.

- **Structure auto** écrit un morceau complet en un clic : **intro · montée · break · drop · sortie**. Chaque piste entre et sort selon son rôle (pas de kick dans le break, la basse arrive dans la montée, l'atmos tient l'intro…), avec des variantes allégées, variées et des transitions. Plus une courbe d'**automation de MOUVEMENT** (calme en intro, monte dans la montée, retombe au break, s'ouvre dans le drop). À retoucher ensuite.
- **Suit la lecture d'Ableton** (allumé par Structure auto) : quand Ableton joue, l'arrange décide de la variante et des silences de chaque piste, mesure par mesure, depuis la mesure 1 d'Ableton. Éteint, RANDOMIZER X joue comme avant (variantes à la main, Évolution). Sans Ableton, le bouton **lecture** du plugin joue le morceau en boucle.
- **Sélection** : glisse un bloc pour le déplacer (**Alt** pour le copier), tire un bord pour l'allonger. Touches **A à H** : changer la variante du bloc choisi, **T** : transition, **Suppr** : silence. Double-clic dans le vide : nouveau bloc de 4 mesures.
- **Dessin** : peins des blocs de la variante choisie, et trace l'automation de MOUVEMENT à main levée.
- **Ciseaux** : coupe un bloc en deux.
- **Clic droit sur un bloc** : Variante, **Varier** (léger, moyen, fort : une nouvelle variante tirée de celle-ci), **Transition** (les boutons glissent depuis le bloc d'avant pendant tout le bloc), Couper, Dupliquer, Silence. Clic droit dans le vide : remplir la section, tout le morceau, écrire la piste selon les sections, vider.
- **Règle** : clic = écouter à partir d'ici, glisser = boucle d'écoute, clic droit = longueur du morceau (16 à 128 mesures). Clic droit sur les sections pour les renommer, en ajouter, en supprimer.
- **Exporter le morceau** : tout l'arrange en WAV + MIDI par piste, les bus A et B et le mix, dans `Documents\ANKS Labs\RANDOMIZER X\Exports`.

RANDOM (en mode **Mes pistes**), Nouveau et Changer le son gardent l'arrange : seul le son change. Une nouvelle piste est écrite selon les sections. Tout se rattrape avec **Annuler**, et l'arrange est enregistré avec le projet Ableton.

### Les 8 variantes (A à H), à automatiser dans Ableton

Chaque piste a 8 versions : **A** = l'original, **B-C** = changement léger, **D-E** = moyen, **F-G** = fort, **H** = version allégée (moins de coups, moins de notes).

Dans Ableton, chaque piste a un bouton automatisable **« Piste 1 - variante »** à **« Piste 16 - variante »** (le numéro de la ligne dans RANDOMIZER X). Dessine une courbe en escalier dans l'arrangement (A pendant 16 mesures, puis C, puis H…) : c'est l'autre façon de séquencer le morceau, quand l'Arrange du plugin est éteint.

Les boutons **A à H** de chaque ligne servent aussi à choisir la variante à la main (et ils sont enregistrés si Ableton enregistre l'automation).

**Gliss.** sur une piste : quand la variante change, les réglages glissent sur une mesure au lieu de changer d'un coup.

**Evolution** (bouton en haut) : RANDOMIZER X change tout seul de variante pendant la lecture, pour que la boucle ne tourne pas en rond. Les batteries changent toutes les 4 mesures, le reste toutes les 8, et les pistes ne changent pas toutes en même temps. Coupe-le quand tu veux piloter les variantes toi-même par automation.

### 16 sorties : une piste Ableton par piste RANDOMIZER X

RANDOMIZER X a une sortie principale et 16 sorties, **Piste 1** à **Piste 16** (le numéro de la ligne).

1. Active **Multi-sorties** dans RANDOMIZER X (sinon tout sort aussi par la sortie principale). Les retours des bus A et B (réverbe, delay) restent sur la sortie principale.
2. Crée une piste audio dans Ableton. Dans **Audio depuis**, choisis la piste où est RANDOMIZER X, puis juste en dessous la sortie (ex. **Piste 3**). Mets **Monitor** sur **In**.

> Depuis la 0.5.0, les sorties et les boutons de variante sont numérotés par piste (avant : par rôle). Un projet Ableton fait avec une version plus ancienne doit être rebranché.

### Exporter des boucles

Choisis **4, 8 ou 16 mesures** et clique **Exporter** : un WAV et un MIDI par piste (`01_Kick`, `02_Perc`…), les retours des bus (`99_Bus_A_reverbe`, `99_Bus_B_delay`) et le mix, dans `Documents\ANKS Labs\RANDOMIZER X\Exports`. Les pistes sortent sèches (fader, EQ et pano compris), la réverbe et le delay sont dans les fichiers des bus. La boucle se raccorde sans trou (les queues sont incluses).

---

## Les styles

| Famille | Styles |
|---|---|
| TECHNO | Techno suédoise, Techno percussive, Techno carrée, Acid, Dub techno, **Minimal** (1.3.0) |
| ELECTRO | Electro, Electro mélodique |
| INDUS | EBM, Techno indus, Electro-indus (façon Orphx, Ancient Methods, Adam X), Indus rituel, Noise rythmique |
| HARDCORE | Acidcore, Hardcore industriel |
| IDM / AMBIENT | IDM, Ambient |

Depuis la 1.3.0, chaque style a son **tempo** (Ambient 60-88, IDM 88-104, Minimal 118-126, Techno suédoise 136-140, Electro-indus 136-144, Acidcore 155-170, Hardcore industriel 168-185) et ses **beats** : l'électro, l'électro-indus, l'IDM et l'ambient tirent des **beats complets** (kick, caisse claire et charleston écrits ensemble sur 2 mesures, façon 808, breakbeat, électro-indus cassé, demi-temps, lent et éthéré, gabber qui roule, minimal), avec de petites différences à chaque tirage. Le beat tiré s'affiche à côté du tempo.

Un style est une **recette** (un fichier texte `.json`) : quelles parties, avec quelle probabilité, quels sons, quels rythmes, quelles plages de réglages. Tu peux en écrire : mets ton fichier dans `Documents\ANKS Labs\RANDOMIZER X\Styles` et clique **Styles perso**. Les styles intégrés sont copiés dans `Styles\Exemples (styles integres)` pour servir de modèle. Le mode d'emploi complet est dans [STYLES.md](STYLES.md).

---

## Les sons

Depuis la 0.6.0, RANDOMIZER X ne fait plus tourner des instruments entiers : il va chercher **les modules** de Surge, de MODULAR, de RMC7 et de FRAGMENT ENGINE, et les câble dans son propre rack, comme les modules d'origine.

| Famille | Modules | Vient de |
|---|---|---|
| Séquenceurs | CLOCK, TRIGSEQ (conditions et roulements par pas), STEPSEQ (accents, slides), EUCLID, HARMONY (progression d'accords), RANDOM, **TURING** (registre qui mute), **ARP** (arpégiateur) | RANDOMIZER X |
| Sources | VCO, SUPER (7 scies), ACID (voix 303), FMVOICE, NOISE, DRIFT (nappe 4 voix), **FORMANT** (voix sombre à formants), **REESE** (basse sombre qui bat) | RANDOMIZER X (briques de MS1 et MODULAR) |
| | **OSC** : oscillateur sans repliement, unison 7 voix, synchro | Surge XT |
| | **TONE** : la ligne de son de RMC7 (128 sons), choisie dans la catégorie qui va avec le rôle (BASS, LEAD, PAD, KEYS, PLUCK, SEQ, BELL, STRINGS, FX), avec ses réglages (filtre, enveloppe, LFO, unison, glissé) | RMC7 |
| | **EXCITER** (36 sons d'attaque), **WTABLE** (table d'onde) | MODULAR |
| | **PLAITS** : 24 moteurs (analogique + filtre, distorsion de phase, FM 6 opérateurs, terrain d'onde, string machine, chiptune, waveshaping, FM, formants, additif, table d'onde, accords, voix parlée, essaim, bruit, particules, corde, modal, grosse caisse, caisse claire, charleston). HARMO, TIMBRE et MORPH changent tout le caractère et bougent d'une variante à l'autre | [Plaits](https://pichenettes.github.io/mutable-instruments-documentation/modules/plaits/) (Mutable Instruments) |
| Batteries | KICK, SNARE, CLAP, HATS, FMPERC | RANDOMIZER X |
| Filtres | VCF, LPG (vactrol), FOLD | RANDOMIZER X |
| | **FILTER** : 15 modèles (Ladder, OB-Xd, K35, Diode, Vintage, Warp, Tri-pole, SVF, Comb…) | Surge XT |
| | **RESONATOR** (deux corps accordés), **SEMI** (voix semi-modulaire : filtre, enveloppe, LFO) | MODULAR |
| Modulation | ADSR, LFO, VCA, **LFO en pas**, **Macro lente** (4 à 32 mesures), **Suiveur** (suit le kick) | RANDOMIZER X |
| Effets | DIST, CRUSH, DELAY, REVERB, CHORUS, PHASER, **DUBDELAY** (écho à bande qui s'emballe), **SPRING** (réverbe à ressort) | RANDOMIZER X |
| | Chorus, Flanger, Phaser, Shepard, Trémolo, Décaleur de fréquence, Anneau, Treemonster, Bitcrusher, Slewer, Filtre FM, Auto-wah, EQ morphing, Compresseur, Microgate, Élargisseur, Résonateur à cordes, Résonateur 4 voix, Delays, Réverbes, 18 distorsions | Surge XT |
| | **GRANULAR**, **FREEZE** (gel spectral), **COMBULATOR** | MODULAR |
| | **FRAGMENT** : capture un fragment calé sur le tempo et le répète | FRAGMENT ENGINE |
| | MFX, SCATTER | RMC7 |
| Sortie | OUT (niveau, pano, sidechain sous le kick, coupe-bas) | |

Depuis la 0.7.0, Plaits peut jouer toutes les pistes, des batteries aux drones, choisi par RANDOM ou dans **Changer le son** (Plaits : accords, string machine, particules, voix parlée...).

MS1, les kits de RMC7 et l'ancien moteur complet de MODULAR ne sont plus tirés par RANDOM. Ils restent dans **Changer le son** (kits) et les racks enregistrés avec les anciennes versions se rechargent.

### Le livre de recettes (0.2.0)

Un style est une recette. Depuis la 0.2.0, elle se lit en quatre couches :

| Couche | Ce que c'est | Exemple |
|---|---|---|
| **Socle** | ce qui ne se tire jamais autrement : tempo du style, gamme du morceau, mix, et le kick pour la techno | le kick techno joue toujours les pas 1, 5, 9, 13, à fond |
| **Variante** | une version complète de la recette, tirée **une seule fois pour tout le morceau** ; elle change plusieurs choses ensemble | Techno carrée : *Roulante*, *Bunker*, *Stabs Detroit* (ou la recette de base) |
| **Ouverture** | un réglage tiré par morceau (0 à 30 % en techno) : il élargit un peu les plages des boutons et rend les choix rares plus probables, sans jamais toucher au socle | 0 % = la recette telle qu'écrite |
| **Surprises** | de 0 à 2 par morceau, sur des pistes tirées au hasard : un fragment de recette (« basse FM sale »...), une carte son X ou une carte de jeu X | jamais sur le kick techno ni sur une piste verrouillée |

La variante et les surprises du rack s'affichent à côté du beat (survole la ligne pour le détail). Une piste refaite avec le dé garde la variante du morceau.

**Mauvais tirage** : quand un tirage sonne vraiment faux, clique dessus. RANDOMIZER X note le mélange (style, variante, surprises) dans `Documents\ANKS Labs\RANDOMIZER X\MauvaisTirages.json`. Ce mélange sortira de moins en moins souvent, sans jamais être interdit. Le fichier garde aussi la date et la graine de chaque signalement.

Les fragments restent des fichiers : tu peux écrire les tiens dans `Documents\ANKS Labs\RANDOMIZER X\Styles\Fragments` (le mode d'emploi est dans [STYLES.md](STYLES.md)). Ils servent maintenant de réserve de surprises.

### Les modulations : plus rien n'est figé

Chaque piste reçoit des **sources de modulation** (LFO en pas, LFO, macro lente, suiveur du kick) reliées à n'importe lequel de ses réglages : coupure d'un filtre, position d'un granulaire, déclin d'un résonateur, pano, mix d'un effet… Chaque liaison a **sa profondeur dans chaque variante A-H** : une modulation peut dormir en A et s'ouvrir en F. Une macro lente peut même moduler la profondeur d'une autre liaison.

- En haut du détail d'une piste, le cadre **MODULATIONS** liste les liaisons. Le curseur règle la profondeur de la variante qui joue (double-clic : coupée). **X** supprime la liaison.
- **+ Modulation** : choisis une source (déjà dans la piste ou nouvelle), puis le module et le réglage à moduler.
- **MOUVEMENT** (en haut à droite) : la profondeur de toutes les modulations du rack, de 0 (tout figé) à 2 (double). Il est automatisable dans Ableton.

### LIBERTÉ : des motifs qui vivent, des phrases qui surprennent

Le bouton **LIBERTÉ** (en haut à droite, à côté de MOUVEMENT, automatisable dans Ableton) règle combien les motifs s'autorisent à bouger :

- **Motifs vivants** : à chaque tour, un séquenceur peut faire une petite retouche (un coup en moins, une note fantôme, un roulement, un accent déplacé ; pour les notes, un saut d'octave, une note voisine dans la gamme, une note en plus ou en moins). Le motif d'origine ne change pas : la boucle ne tourne jamais deux fois tout à fait pareil. Chaque séquenceur a son réglage **Vivant**, réglé selon le rôle (peu sur le kick, beaucoup sur les percussions).
- **Surprises** : certaines phrases de 8 mesures finissent par un **roulement** des batteries, un **trou** d'une croche juste avant le premier temps, ou un **écho jeté** dans le delay (une piste part dans le bus B sur le dernier temps).
- **LIBERTÉ à 0** : tout se répète à l'identique (pratique pour enregistrer une boucle propre). L'export des boucles ne met jamais de surprise, pour qu'elles se raccordent.

Les batteries suivent aussi des **grammaires** : un motif d'une mesure devient une phrase de 2 mesures dont la deuxième répond à la première (relance avant le premier temps, trou, roulement, doubles croches, réponse décalée), et les percussions se placent dans les trous du kick et de la caisse claire par cellules (3-3-2, clave, rumba, galop, contretemps…). Les lignes de motif des pistes affichent la mesure qui joue (1/2, 2/2).

### Pistes liées, séquenceurs vivants, voix sombres, dub (1.2.0)

**Pistes liées** : une piste peut réagir à une autre, comme dans un vrai mix.

- **Pompe sur…** : la piste baisse à chaque coup de l'autre (la nappe qui respire sur le kick).
- **Hachée par…** : la piste ne passe que pendant les notes de l'autre (un drone découpé par les hats).
- **Répond à…** : la piste se tait quand l'autre joue et reprend dans les trous (question-réponse entre deux percussions, ou entre la basse et le lead).
- **Laisser la place à…** : retire les notes de la piste qui tombent sur les coups de l'autre (la basse qui évite le kick). Ça change les notes, pas le son, et ça s'annule avec Annuler.

RANDOM en pose tout seul selon le style. Clic droit sur une piste > **Pistes liées** pour en ajouter ou en retirer. Une piste liée affiche deux anneaux à côté de son nom, avec qui agit sur elle (survole pour le détail). Un lien suit la piste quand tu la déplaces, part quand tu retires une des deux pistes, et se sauvegarde avec le projet.

**Séquenceurs plus riches**

- **TURING** : un registre de bits qui tourne en boucle, avec une chance de changer un bit à chaque tour (façon Turing Machine). **LOCK** à fond : la boucle est figée ; plus bas, elle mute petit à petit. Joue des basses et des leads qui se transforment lentement.
- **ARP** : arpège les notes de l'harmonie (haut, bas, haut-bas, hasard, convergent, ordre joué) sur 1 à 4 octaves.
- **Conditions par pas** sur les batteries (comme sur les machines Elektron) : des coups qui ne jouent qu'un tour sur deux ou sur quatre, seulement pendant les roulements surprises, ou une fois sur deux au hasard, et des **roulements** de 2 à 4 coups sur un pas.

**Voix sombres** : **FORMANT** (une voix qui chante des voyelles U-O-A-E-I, sombre, soufflée, en chœur), **REESE** (deux scies désaccordées qui battent sous un filtre, la basse de la drum'n'bass et de la techno sombre). Dans **Changer le son** : « Reese : basse sombre qui bat », « Voix sombre (formants) », « Choeur sombre (formants) ». Les styles indus et sombres les tirent plus souvent.

**Dub** : **DUBDELAY**, un écho à bande calé sur le tempo (du 1/16 à la mesure, pointé, triolet) avec pleurage, saturation et filtre dans la boucle ; au-delà de 100 % de retour, il s'emballe et monte en auto-oscillation sans jamais exploser. **SPRING**, une réverbe à ressort qui gargouille sur les caisses claires. Dans **Ajouter un effet** : rubrique **Dub**. Le style **Dub techno** les met partout : accords dub noyés dans l'écho, bus B en delay dub, tout qui pompe sur le kick.

Un rack utilise en moyenne 10 à 30 % d'un cœur de processeur (Ambient et Indus rituel sont les plus gourmands).

---

## Crédits

L'idée vient de **MODURAND** (modurand.com), un DAW modulaire payant qui se câble tout seul. RANDOMIZER X reprend le principe (styles en recettes de probabilités, Random, Variation, boutons par partie, verrous, variantes) en version libre et gratuite, réécrite de zéro, sans aucun son ni code de MODURAND. Le séquencement est laissé à Ableton.

Modules repris de MODULAR, RMC7, MS1 et FRAGMENT ENGINE (ANKS Labs). Plaits : Émilie Gillet, [Mutable Instruments](https://github.com/pichenettes/eurorack) (licence MIT). Filtres, oscillateurs, distorsions et effets : [Surge XT](https://surge-synthesizer.github.io) par la Surge Synth Team (bibliothèques sst-basic-blocks, sst-filters, sst-waveshapers, sst-effects, GPL-3.0). Polices Inter (Rasmus Andersson) et Space Grotesk (Florian Karsten), licence SIL Open Font License (`Assets/Fonts`). Fait avec [JUCE](https://juce.com). Gratuit, à partager.

**Licence :** GPL-3.0 (voir [LICENSE](LICENSE)). Les moteurs repris de RMC7 sont sous AGPL-3.0 ; le détail des sources est dans [External/SOURCES.md](External/SOURCES.md).

## Pour les développeurs

```
cmake -S . -B build
cmake --build build --config Release --target RANDOMIZER X_VST3 RANDOMIZER X_Standalone
ctest --test-dir build -C Release
```

Le moteur (`Source/Core`) n'a pas besoin de JUCE : `randomizer_tests` génère chaque style des dizaines de fois et vérifie le son, les niveaux et la sauvegarde.

Où trouver quoi (0.2.1) :

| Dossier | Contenu |
|---|---|
| `Source/Core/Recipe.h` | la recette : lecture des clés, ouverture, fragments, mauvais tirages |
| `Source/Core/Generator.h` | le générateur : toutes les déclarations, dans l'ordre du tirage |
| `Source/Core/Gen/` | les corps du générateur, un fichier par tiroir : Actions, Recette, Parties, Moteurs, Batterie, Melodie, Textures, Effets, Sortie, Vivant |
| `Source/Processor/` | le processeur : actions, notes, arrange, rack, mixeur, export (le cœur audio reste dans `PluginProcessor.cpp`) |
| `Source/Editor/` | l'interface, une vue par fichier : look, pistes, mixeur, modules, rack, arrange, notes (la fenêtre et la barre du haut restent dans `PluginEditor.cpp`) |

## Attribution / Paternité

**Aniki Shad / ANKS Labs — RANDOMIZER X.** Si vous réutilisez les contributions originales d'ANKS Labs lorsque la licence le permet, merci de citer leur auteur et le projet source Randomizer. Respectez les licences et crédits des tiers. Cette mention ne change pas la licence du dépôt.

If you reuse original ANKS Labs contributions where permitted, please credit **Aniki Shad / ANKS Labs** and link to the original project. Preserve third-party notices and applicable licences. This notice does not grant additional rights or change the project's licence.
