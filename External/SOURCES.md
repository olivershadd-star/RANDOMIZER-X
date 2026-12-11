# Moteurs importés dans RANDOMIZER

Ces dossiers sont des copies des autres instruments ANKS Labs, utilisés comme moteurs sonores :

| Dossier | Origine | Version |
|---|---|---|
| `ms1/` | https://github.com/olivershadd-star/MS1 (`Source/`) | c27fd72 |
| `rmc7/` | https://github.com/olivershadd-star/RMC7 (`Source/Core`, `Source/Engine`, `Source/DSP`) | dceb31b |
| `modular/` | https://github.com/olivershadd-star/MODULAR (`src/`, `third_party/surge/`, `Excitations/`) | 56fced0 |
| `fragment/FragmentEngine.h` | https://github.com/olivershadd-star/FRAGMENT-ENGINE (`Source/Engine.h`) | b298003 |
| `plaits/plaits`, `plaits/stmlib` | https://github.com/pichenettes/eurorack (`plaits/dsp`, `plaits/resources.*`) et https://github.com/pichenettes/stmlib | f4cfa76 / d18def8 |
| `surge/include/sst/basic-blocks` | https://github.com/surge-synthesizer/sst-basic-blocks | 1d8ea22 |
| `surge/include/sst/filters*` | https://github.com/surge-synthesizer/sst-filters | 67fcbae |
| `surge/include/sst/waveshapers*` | https://github.com/surge-synthesizer/sst-waveshapers | dd12f31 |
| `surge/include/sst/effects*`, `voice-effects` | https://github.com/surge-synthesizer/sst-effects | 00ac1da |

`modular/third_party/surge` contient des traitements de Surge XT (Surge Synth Team), sous licence GPL-3.0 ou ultérieure :
voir `modular/THIRD_PARTY_NOTICES.md` et `modular/third_party/surge/licenses/`.

Les bibliothèques de Surge (Surge Synth Team) sont sous GPL-3.0 : voir `surge/licenses/`. Depuis la 0.6.0 c'est ce dossier
`surge/include` qui sert à tout le plugin (MODULAR compris).

Plaits et stmlib (Émilie Gillet, Mutable Instruments) sont sous licence MIT : voir `plaits/LICENSE-plaits` et `plaits/LICENSE-stmlib`.

Modifications :
- `plaits/plaits/user_data.h` : remplacé par une version sans mémoire flash (les moteurs FM 6 op. utilisent leurs banques d'usine).
- `plaits/plaits/resources.cc` : la table vide `lookup_table_i32_table` reçoit un élément `NULL` (tableau vide refusé par MSVC).
- `plaits/stmlib/stmlib.h` : `__attribute__` neutralisé sous MSVC.
- `fragment/FragmentEngine.h` : espace de noms `anks_fragment`, mémoire de capture ramenée de 12 à 4,5 secondes.
- `modular/src/SurgeEffects.h` : retrait de l'appel à `Rotary::sharedSincTable()`, absent de la version récente de sst-effects.
- `modular/src/Engine.h`, le nombre de voix du moteur est fixé par `ANKS_MAX_VOICES` (16 dans MODULAR,
4 dans RANDOMIZER) : chaque voix occupe environ 8,6 Mo, un moteur à 16 voix pesait 134 Mo. Les autres adaptations vivent dans `Source/Engines/`.
