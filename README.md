# Swell Throw

**Reverb et delay throws automatiques.** Le plugin repère la fin de chaque phrase et n'envoie que le **dernier mot** dans une grosse reverb, un delay calé sur le tempo, ou les deux. Le reste de la voix reste sec. Pas d'automation.

VST3 · AU · Standalone. macOS universel (Apple Silicon + Intel) et Windows (VST3 + Standalone, via GitHub Actions). JUCE 8. Aucune latence.

![Swell Throw](docs/ui-les-deux.png)

## Réglages

| Réglage | Rôle |
|---|---|
| Mode | **Reverb**, **Delay** ou **Les deux** (le delay part dans la reverb) |
| Sensibilité | silence attendu après la phrase avant le throw : 120 à 520 ms |
| Ton | throw plus sombre ou plus brillant (±10) |
| **Taille / Temps** | taille de la salle (Pièce → Cathédrale), ou division du tempo en delay (1/16 → 1/2) |
| Durée / Répétitions | longueur de la queue (0,8 à 8 s), ou nombre d'échos (1 à 8) |
| Mix | niveau du throw ; la voix sèche reste toujours à 100 % |
| Plus → Déclenche | chaque phrase, une phrase sur deux, ou seulement les phrases longues (≥ 1,5 s) |
| Plus → Reverse | le dernier mot part à l'envers dans la reverb |
| Plus → Stéréo | delay en ping-pong ou centré |
| Plus → Sortie | ±12 dB |

8 presets d'usine : Fin de couplet, Écho rap 1/8, Grande salle, Afro ping-pong, Trap 1/4, Petite pièce, Fantôme, Cathédrale sombre.

## Comment ça marche

1. Le plugin garde en mémoire les 4 dernières secondes de voix.
2. Un suiveur d'enveloppe repère la voix avec des seuils relatifs à son niveau (−22 / −27 dB sous ses crêtes récentes) : ça marche aussi bien sur une voix calme que forte.
3. Un second suiveur, rapide, repère les petits creux entre les mots. Chaque remontée après un creux marque un début de mot.
4. Quand le silence dure plus que la Sensibilité, la phrase est finie : on reprend dans la mémoire le dernier début de mot qui laisse au moins 250 ms de son, jusqu'à la fin de la phrase.
5. Ce mot est rejoué une fois dans les effets : reverb à réseau de 8 retards (matrice de Hadamard, modulée, amortie), delay synchronisé au tempo de l'hôte, filtré à chaque passage.

## Compiler

```bash
scripts/build_mac.sh
scripts/install_mac.sh
```

Banc de test (sur une vraie voix : un throw par phrase, délai, dernier mot, delay au tempo, presets, captures de l'interface) :

```bash
cmake -B build-test -DSWELL_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-test --target SwellThrowTest
build-test/SwellThrowTest_artefacts/Release/SwellThrowTest test-out Tests/voix.wav
```

`Tests/voix.wav` : trois phrases dites par la voix de synthèse de macOS (`say`).

## Licence

Système de licences Swell commun (`Source/Licence`), produit `swell-throw` sur swell-audio.fr.
