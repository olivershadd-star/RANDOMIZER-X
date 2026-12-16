# Écrire un style RANDOMIZER X

Un style est un fichier texte `.json` qui dit à **RANDOM** quoi construire. Ce n'est pas de l'IA : c'est du hasard encadré. Chaque réglage est une probabilité, une plage ou une liste où l'on pioche.

**Où le mettre :** `Documents\ANKS Labs\RANDOMIZER X\Styles\mon-style.json`, puis bouton **Styles perso**. Les styles intégrés sont copiés dans `Styles\Exemples (styles integres)` : copie-en un, renomme-le, change l'`id` et modifie-le.

**Boucle de travail :** modifie le fichier → **Styles perso** → choisis ton style → **RANDOM** 10 à 20 fois → écoute → recommence.

Les lignes qui commencent par `//` sont des commentaires. Une clé absente prend la valeur par défaut. Une clé inconnue est ignorée. Si le fichier est cassé, RANDOMIZER X affiche la ligne de l'erreur en bas de la fenêtre.

## Les 4 sortes de valeurs

| Sorte | Exemple | Effet |
|---|---|---|
| Probabilité | `"rumble": 0.6` | 60 % des racks l'ont |
| Plage | `"DECAY": [0.2, 0.4]` | tirage entre les deux bornes à chaque rack (et c'est la plage utilisée par Variation et Random knobs) |
| Liste | `"oct": [-1, -1, -2]` | on en pioche un ; répéter = plus probable |
| Poids | `"pattern": { "four": 3, "broken": 1 }` | « four » 3 fois plus probable que « broken » |

Un nom simple (`"phrase": "acid"`) force le choix.

## En-tête

```json
"id": "MON_STYLE",            // lettres, chiffres, _ ; un id identique à un style intégré le remplace
"name": "Mon style",
"family": "TECHNO",           // TECHNO, ELECTRO, INDUS, HARDCORE, IDM / AMBIENT ou ta propre famille
"description": "Ce qu'on entend",
"traits": ["industrial"],     // industrial (plus de disto), soft (moins de disto et de résonance), harmonic (accords), dark (voix sombres plus souvent), dub (échos et ressorts)
"tempo": [[128, 132, 0.6], [132, 136, 0.4]],   // zones [min, max, poids] : tempo conseillé
"key": { "roots": [0, 2, 9], "scales": { "minor": 3, "phrygian": 1 } }
```

Gammes : `minor`, `phrygian`, `dorian`, `major`, `harmonic`, `penta`, `lydian`, `insen`. Toniques : 0 = Do … 11 = Si.

## Les parties

```json
"parts": [
  ["KICK", 1], ["HAT", 1], ["HAT", 0.5],            // un hat toujours, parfois deux
  { "either": ["CLAP", "SNARE"], "first": 0.7, "p": 0.8 },   // 80 % : clap (70 %) ou snare (30 %)
  ["BASS", 0.9], ["LEAD", 0.3]
]
```

Rôles : `KICK SNARE CLAP HAT CYMBAL PERC BASS LEAD CHORD PAD ATMOS DRONE FX` (un style en tire au plus 16 pistes ; « parts » ne sert que quand RANDOM est sur « Le style choisit »).

## Beats complets (depuis 1.3.0)

```json
"beat": { "electro": 5, "breaks": 2, "free": 1 },   // familles de beats (ou un beat précis : "electro_indus.rituel")
"beat.vary": 0.6                                     // petites différences d'un tirage à l'autre (0 = le beat tel quel)
```

Un beat écrit ensemble le kick, la caisse claire (ou le clap) et le premier charleston, sur 2 mesures. `free` garde les motifs tirés séparément (`kick.pattern`, `snare.pattern`, `hat.pattern`). Familles : `electro` (planete, abysse, boogie, cybernetique, froid, robot), `breaks` (amen, pense, funky, nuskool, deuxpas), `electro_indus` (martele, machine, lourd, rituel, acier, ebm), `idm` (demi, boite, derape, glitch, break_lent), `ambient` (souffle, demi, pouls, dub), `hardcore` (gabber, roule, indus, rebond, casse), `minimal` (sec, glisse, clic, creux). Une seconde caisse claire ou un clap double seulement les coups forts du beat ; un second charleston garde ses propres motifs.

## Les blocs par partie

| Clé | Choix possibles |
|---|---|
| `kick.pattern` | `four` `broken` `half` `electro` `industrial` `sparse` `idm` |
| `kick.ghost`, `kick.rumble` | probabilités (petit coup fantôme, grondement réverbe + disto) |
| `kick.tuned`, `kick.sub808` | probabilités (kick accordé sur la tonique ; kick 808 long du kit) |
| `kick.params.PITCH / SWEEP / PTIME / DECAY / CLICK / DRIVE / TONE` | plages |
| `snare.pattern`, `clap.pattern` | `backbeat` `ghost` `broken` `offbeat` `industrial` `roll` `sparse` `idm` |
| `hat.pattern` | `offbeat` `sixteenths` `eighths` `random` `euclid` ; `hat.open` (proba de hat ouvert), `hat.density` (plage) |
| `cymbal.pattern` | `ride` `crash` `offbeat` |
| `perc.seq` | `euclid` `random` `tomloop` ; `perc.voice` : `fm` `lpg` `noise` `kit` `reso` ; `perc.reso` : `metal` `bois` `choc` `peigne` ; `perc.odd` (longueurs impaires), `perc.melodic` (hauteur qui change à chaque coup) |
| `bass.phrase` | `techno` `rolling` `acid` `electro` `ebm` `dub` `melodic` `onenote` |
| `bass.phrase` (1.2.0) | aussi `turing` (registre qui mute, module TURING) |
| `bass.voice` | `vco` `acid` `fm` `sub` `reese` (1.2.0) ; `bass.oct` (liste), `bass.follow` (suit l'harmonie), `bass.sub` (2e oscillateur -12), `bass.avoidKick` (proba que la basse laisse la place au kick) |
| `lead.phrase` | `stab` `arp` `berlin` `acid` `melodic` `random`, `turing`, `arpharm` (ARP sur les notes de l'harmonie) ; `lead.voice` : `vco` `super` `fm` `acid` `formant` |
| `chord.rhythm` | `offbeat` `stab` `dub` `sustain` ; `chord.voice` / `pad.voice` : `drift` `triad` `super` `choir` (chœur à formants) |
| `atmos.kind` | `noise` `dust` `crush` |
| `drone.kind` | `fold` `fm` `pulse` |
| `fx.kind` | `riser` `zap` `sweep` |
| `harmony.p` | probabilité d'une progression d'accords ; `harmony.progressions` : `[[0,5,3,4], ...]` (degrés), `harmony.bars` : `[2, 4]` |

## Les moteurs

Chaque rôle peut choisir son moteur avec `<rôle>.engine` (des poids) :

| Moteur | Rôles | Ce que c'est |
|---|---|---|
| `classic` | tous | les modules d'origine (VCO, ACID, KICK…) |
| `choir` | atmos, drone | chœur sombre à formants (FORMANT tenu, voyelle qui glisse) |
| `tone` | bass, lead, chord, pad, atmos, drone, fx | la ligne de son (TONE) de RMC7, preset choisi dans la bonne catégorie |
| `modular` | perc, atmos, drone, fx | les modules éclatés de MODULAR (excitation + résonateur, grains, gel, table d'onde, peignes) |
| `plaits` | tous (y compris kick, snare, clap, hat, cymbal : `<rôle>.engine` ; perc : `perc.voice`) | Plaits de Mutable Instruments, moteur choisi par `<rôle>.plaits` |

Depuis la 0.6.0, MS1, les kits de RMC7 et l'ancien moteur complet de MODULAR (`reso`) ne sont plus tirés au hasard (les kits restent dans **Changer le son**, et les anciens racks se rechargent). Les recettes qui les demandent sont redirigées : `ms1` → `tone` (ou `modular` pour atmos, drone, fx), `reso` → `modular`, `kit` → `classic`.

```json
"bass":  { "engine": { "tone": 2, "classic": 1 }, "tone": ["BASS", "SEQ"] },
"perc":  { "voice": { "modular": 3, "fm": 1 }, "reso": { "metal": 2, "bois": 1 }, "excitations": ["Metaux"] },
"atmos": { "engine": { "modular": 3 }, "modular": { "grain": 2, "gel": 1, "souffle": 1, "table": 1, "peigne": 1 } },
"budget": 5                                        // au plus 5 modules lourds de MODULAR par rack
```

- `<rôle>.tone` : catégories de RMC7 où piocher : `BASS`, `LEAD`, `PAD`, `KEYS`, `FX`, `PLUCK`, `SEQ`, `BELL`, `STRINGS`.
- `perc.reso` / `fx.reso` : `metal`, `bois`, `choc`, `peigne`. `<rôle>.excitations` : catégories des sons d'attaque de MODULAR (`Metaux`, `Bois et cordes`, `Classiques`, `Textures organiques`, `Textures`, `Souffles`).
- `atmos.modular` / `drone.modular` : `grain` (granulaire), `souffle` (bruit dans un résonateur), `gel` (résonateur relancé + gel spectral), `table` (table d'onde + voix semi-modulaire), `peigne` (Combulator de Surge).

### Plaits (depuis 0.7.0)

```json
"bass":   { "engine": "plaits", "plaits": { "0": 3, "9": 1 } },   // moteurs de Plaits (numéros ci-dessous)
"plaits": { "share": { "PAD": 0.5 } }                             // part de Plaits par rôle quand la recette ne le cite pas
```

Moteurs : 0 analogique + filtre, 1 distorsion de phase, 2 3 4 FM 6 opérateurs (banques A B C), 5 terrain d'onde, 6 string machine, 7 chiptune, 8 analogique, 9 waveshaping, 10 FM 2 op., 11 formants, 12 additif, 13 table d'onde, 14 accords, 15 voix parlée, 16 essaim, 17 bruit filtré, 18 particules, 19 corde inharmonique, 20 modal, 21 grosse caisse, 22 caisse claire, 23 charleston.

Par défaut, Plaits a une part dans toutes les recettes (environ 10 % pour les batteries, 20 à 30 % pour le reste). `"plaits": { "share": 0 }` l'enlève d'un style ; `"plaits": { "share": { "PERC": 0.5 } }` règle un rôle.

## Fragments de recettes (depuis 0.7.0)

Un fragment est un petit fichier qui décrit une façon de faire une piste. Depuis la 0.2.0, il arrive comme **surprise comptée** (voir plus bas) : quand une piste reçoit une surprise, RANDOMIZER X peut piocher un fragment compatible avec son rôle et la famille du style, et l'ajoute à la recette pour cette piste seulement. Un fragment ne touche jamais au socle. Les fragments intégrés sont dans `Styles/Fragments` ; les tiens vont dans `Documents\ANKS Labs\RANDOMIZER X\Styles\Fragments`.

```json
{
  "fragment": "BASS_FM_SALE",            // nom unique (un fragment perso de même nom remplace l'intégré)
  "name": "basse FM sale",               // affiché entre crochets dans la description de la piste
  "roles": ["BASS"],                     // rôles concernés
  "families": ["INDUS", "HARDCORE"],     // familles de styles (facultatif : toutes)
  "traits": ["industrial"],              // traits exigés du style (facultatif)
  "avoid": ["soft"],                     // traits qui l'excluent (facultatif)
  "weight": 1,                           // poids dans le tirage
  "recipe": {                            // n'importe quelles clés de recette, ajoutées pour cette piste
    "bass": { "engine": "plaits", "plaits": { "10": 2, "9": 2 } },
    "fx": { "pool": { "BASS": { "FMFILTER": 2, "BITCRUSH": 1 } } }
  }
}
```

Dans un style : `"fragments": { "chance": 0.7, "weights": { "BASS_FM_SALE": 3, "LEAD_SYNC": 0 } }` (chance qu'une piste prenne un fragment, 0.5 par défaut ; poids par fragment, 0 pour l'interdire).

## Le livre de recettes (depuis 0.2.0) : socle, variantes, ouverture, surprises

Toutes ces clés sont facultatives : une recette qui ne les a pas tire comme avant, avec au plus 2 surprises par morceau.

```json
"socle": ["tempo", "key", "mix", "kick"],    // ce qui ne se tire jamais autrement (par défaut : tempo, key, mix, plus kick pour la famille TECHNO et INDUS_TECHNO)
"variante_base": 1,                           // poids de la recette telle qu'écrite
"variantes": [                                // une seule variante est tirée par morceau, elle change plusieurs choses ensemble
  { "nom": "Roulante", "poids": 1,  "merge": { "bass": { "phrase": { "rolling": 5, "techno": 1 } }, "hat": { "pattern": { "sixteenths": 3 } } } },
  { "nom": "Bunker",   "poids": 1,  "merge": { "bass": { "cutoff": [100, 350] }, "space": 1.2 } }
],
"ouverture": [0, 0.3],                        // tirée par morceau : élargit les plages et rapproche les poids rares des fréquents (jamais le socle)
"surprises": { "max": 2, "chance": 0.6,       // de 0 à max surprises par morceau, chacune tirée avec cette chance
               "fragment": 2, "son": 1, "jeu": 1 }   // poids des trois sortes : fragment de recette, carte son X, carte de jeu X
```

- **Socle** : une variante, une surprise ou un fragment qui écrit dans une clé du socle est ignoré sur ce point. Les surprises ne tombent jamais sur le kick quand il est dans le socle.
- **Variantes** : `merge` se pose sur la recette comme un fragment (les objets se mêlent clé par clé, les listes et les nombres sont remplacés). La variante tirée est gardée avec le rack : une piste refaite, ajoutée, une VARIATION ou un Changer le son la suivent.
- **Ouverture** : une plage `[a, b]` s'élargit de `ouverture × moitié de sa largeur` de chaque côté (sans passer sous 0, ni au-dessus de 1 pour une plage 0-1) ; dans un choix pondéré, chaque poids se rapproche de la moyenne. Les réglages globaux (master, mix, tempo, gamme, réverbe, delay, harmonie) ne s'ouvrent pas.
- **Surprises** : `"son": 0` ou `"extras": { "sound": 0 }` retire les cartes son ; `"jeu": 0` ou `"extras": { "play": 0 }` retire les cartes de jeu. Une carte de jeu qui ne peut pas jouer sur la piste rend sa surprise.
- **Mauvais tirage** : chaque signalement divise par deux les chances de la variante signalée dans ce style, et réduit celles des surprises qui étaient dans le rack. Les signalements sont dans `Documents\ANKS Labs\RANDOMIZER X\MauvaisTirages.json` (efface le fichier pour repartir de zéro).

## Modulations (depuis 0.6.0)

Chaque partie reçoit des sources (LFO en pas, LFO, macro lente sur 4 à 32 mesures, suiveur du kick) reliées à 1 à 6 de ses réglages, avec une profondeur par variante.

```json
"mod": {
  "amount": 1.0,                              // multiplie le nombre de liaisons
  "count": { "PAD": [3, 5], "KICK": [0, 1] }, // nombre de liaisons par rôle
  "depth": [0.1, 0.4],                        // profondeur de départ
  "meta": 0.35,                               // chance qu'une macro module la profondeur d'une autre liaison
  "sources": { "BASS": { "STEPLFO": 3, "FOLLOW": 2 } },
  "steplfo": { "rates": { "1": 2, "2": 3 }, "steps": { "8": 3, "16": 1 } }   // 0 1/32 ... 5 1 mesure
}
```

## Caractère des modules d'origine (depuis 0.3.0)

```json
"filter": { "types": { "echelle": 3, "diode": 2, "sale": 1, "cascade": 1, "propre": 0 } },  // filtres VCF (MS1)
"osc":    { "warp": 0.4, "warpModes": { "3": 2, "7": 1 } },   // chance de déformer les VCO ; modes 1 Bend+ 2 Bend- 3 Sync 4 Miroir 5 Asym 6 Flip 7 Quant 8 PWM 9 Wobble
"super":  { "modes": { "2": 3, "4": 1 } },                     // unison : 0 Linéaire 1 Expo 2 Super 3 Octaves 4 Quintes 5 Mineur 6 Majeur 7 Cluster
"treat":  { "chorus": { "LEAD": 0.6 }, "phaser": { "PAD": 0.3 } }
```

Depuis 0.6.0, une partie des VCF devient un filtre de Surge (`FILTER`, 15 modèles) et une partie des VCO un oscillateur de Surge (`OSC` : unison, synchro) :

```json
"filter": { "surge": 0.6, "models": { "5": 3, "6": 2 } },   // 0 Classique 1 Ladder 2 OB-Xd 24 3 OB-Xd 12 4 Xpander 5 K35 6 Diode 7 Vintage 8 Cutoff Warp 9 Res Warp 10 Tri-pole 11 SVF 12 Cascade 13 Comb 14 S&H
"osc":    { "surge": 0.45, "sync": 0.3, "unison": { "LEAD": 0.6 } }
```

## Groove, mix et effets

```json
"groove": { "swing": [0.6, 0.04, 0.12] },     // [proba, min, max] sur hats et percs
"treat":  { "dist": { "BASS": 0.4 }, "crush": { "PERC": 0.2 },
            "surge": { "KICK": 0.8 },           // distorsion Surge (SHAPER)
            "mfx": { "LEAD": 0.3 }, "fxr": { "PAD": 0.4 },   // effets RMC7 / rack d'effets MS1
            "scatter": 0.3 },                     // découpage façon RMC7, actif dans les variantes D à G
"surge":  { "shapes": { "11": 3, "10": 1 }, "drive": { "KICK": [18, 30] } },   // formes 0 à 17 et drive par rôle
"send":   { "delay": { "LEAD": 0.7 }, "reverb": { "PAD": 1 } },
"space": 1.2,                                 // multiplie toutes les chances d'effets d'espace
"mix":    { "db": { "BASS": 2, "PAD": -3 }, "sidechain": 0.6, "highpass": 0.5,
            "busA": -3, "busB": -6 },          // niveau des bus réverbe (A) et delay (B), en dB
"master": { "glue": [0.3, 0.5] },
"variation": { "rhythm": 1.0, "knobs": 1.0 }  // force de VARIATION sur les rythmes / les réglages
```

Depuis la 0.8.0, le delay et la réverbe sont deux **bus partagés** (Bus A = réverbe, Bus B = delay) : `send.delay` et `send.reverb` donnent la chance qu'une partie y envoie, `send.delayAmount` et `send.reverbAmount` (`[proba, min, max]`) la quantité envoyée. `"send": { "perPart": 1 }` revient à l'ancien fonctionnement (un delay / une réverbe dans chaque partie). `mix.db` règle le fader de départ par rôle ; la **mise à niveau auto** cale ensuite chaque piste sur le niveau de son rôle.

Effets de Surge, de MODULAR et FRAGMENT ENGINE (depuis 0.6.0) : 0 à 2 par partie, tirés dans une liste par rôle.

```json
"treat": { "more": { "LEAD": 0.8, "KICK": 0 }, "moreSecond": 0.5 },   // chance d'un effet, puis d'un second
"fx":    { "pool": { "PERC": { "FRAGMENT": 3, "RES4": 2, "COMBULATOR": 1 } } }
```

Effets dub (1.2.0) : `DUBDELAY` (écho à bande calé sur le tempo, qui s'emballe) et `SPRING` (réverbe à ressort) se mettent aussi dans `fx.pool`. `"dub": 3` multiplie leur chance (par défaut 2 avec le trait `dub`, 0.5 sinon). `"bus": { "delay": { "DUBDELAY": 6, "DELAY": 1 } }` choisit le module du bus B.

Types possibles : `DUBDELAY`, `SPRING`, `SCHORUS`, `FLANGER`, `SPHASER`, `SHEPARD`, `TREMOLO`, `FREQSHIFT`, `RINGMOD`, `PHASEMOD`, `TREEMONSTER`, `NOISEAM`, `BITCRUSH`, `SLEWER`, `FMFILTER`, `AUTOWAH`, `MORPHEQ`, `TILTEQ`, `COMP`, `MICROGATE`, `WIDENER`, `STRINGRES`, `RES4`, `SHORTDELAY`, `SDELAY`, `REVERB1`, `REVERB2`, `GRANULAR`, `FREEZE`, `COMBULATOR`, `FRAGMENT`. FRAGMENT et FREEZE ne s'allument que dans certaines variantes.

## Motifs vivants et grammaires de batterie (depuis 1.1.0)

```json
"alive": { "PERC": [0.4, 0.8], "KICK": 0 },          // réglage « Vivant » des séquenceurs, par rôle
"grammar": {
  "on": 0.85,                                        // chance qu'une batterie devienne une phrase de 2 mesures
  "cells": 0.6,                                      // chance que la perc soit écrite en cellules
  "percCells": { "3-3-2": 2, "clave": 1, "rumba": 1, "galop": 1, "contretemps": 1, "3-3-3-3-4": 1, "5-5-6": 1, "doubles": 1 },
  "kick":  { "turn": { "same": 4, "pickup": 2, "gap": 1 } },   // 2e mesure : pareille, relance, trou
  "snare": { "turn": { "roll": 2, "pickup": 2 } },              // aussi : roll (roulement), double (hats), answer (réponse décalée)
  "perc":  { "turn": { "answer": 3 } }
}
```

Conditions par pas (1.2.0) : `"grammar": { "conditions": 0.6 }` est la chance qu'une batterie reçoive des coups conditionnels (un tour sur deux ou sur quatre, seulement dans les roulements, une fois sur deux) et des roulements de 2 à 4 coups.

Le bouton LIBERTÉ du plugin multiplie le réglage Vivant de tous les séquenceurs (0.3 = tel quel) et décide des surprises de fin de phrase.

## Pistes liées (depuis 1.2.0)

```json
"links": {
  "duck": 0.85,     // chance qu'une nappe, un accord, un drone ou le lead pompe sur le kick
  "gate": 0.3,      // chance qu'une nappe ou un drone soit haché par les hats ou une perc
  "answer": 0.3     // chance qu'une perc réponde à une autre, ou le lead à la basse
},
"bass": { "avoidKick": 0.5 }   // chance que la basse retire ses notes sur les coups du kick
```

## Variantes aléatoires d'un style

```json
"alternates": [
  { "p": 0.3, "merge": { "kick": { "pattern": "broken" }, "bass": { "phrase": "electro" } } }
]
```

Dans 30 % des racks, ces réglages remplacent ceux du style.
