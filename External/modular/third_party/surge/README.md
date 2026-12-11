# Sources Surge intégrées dans Modular

Les révisions exactes figurent dans SOURCES.json. Les en-têtes nécessaires de sst-effects, sst-waveshapers, sst-basic-blocks et sst-filters sont intégrés sous GPL-3.0-or-later. fmt est intégré sous sa licence permissive, conservée dans licenses/fmt.txt. Chaque fichier conserve son avis d’origine. Aucun téléchargement de ces bibliothèques n’est nécessaire pour compiler.

Le Waveshaper utilise directement les algorithmes SIMD de SST, entourés de filtres, lissage, mix et niveau propres à Modular. Treemonster et Rotary Speaker utilisent les implémentations SST avec une adaptation en blocs de 16 échantillons. Aucun code d’interface graphique de Surge n’est intégré.

Modifications locales des fichiers tiers :

- RotarySpeaker.h : mémoire de délai ramenée de 262144 à 16384 échantillons, suffisante pour ses délais Doppler aux fréquences audio usuelles ; table sinc devenue immuable et partagée, construite hors rendu ; remise à zéro des oscillateurs, interpolateurs et état de distorsion pour rendre les nouvelles notes déterministes.
- TreemonsterCore.h : remise à zéro des derniers échantillons du détecteur ; enveloppe du canal droit corrigée pour utiliser son propre suiveur.

Le Combulator de Modular est une adaptation réduite du principe et du routage de Surge, avec trois peignes en parallèle, loi de feedback en racine, bruit suivi et répartition stéréo. Il ne constitue PAS une reproduction numérique exacte : les peignes SIMD suréchantillonnés et leur interpolation sinc sont remplacés par des lectures fractionnaires linéaires. Les gains de panoramique sont calculés hors de la boucle échantillon ; les historiques sont invalidés sans effacer de grands tableaux à chaque note. La référence originale est conservée dans reference/ et ne fait pas partie de la compilation.

Les remises à zéro, le bypass aligné, le rendu par blocs de Treemonster/Rotary et l’absence d’allocation audio sont vérifiés dans tests/test_surge.cpp. Le nom Surge identifie l’origine du DSP, sans affiliation ni validation par Surge Synth Team.
