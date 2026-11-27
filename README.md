# Swell Throw

Reverb et delay throws, en clip : **Capture → le plugin trouve le dernier mot de chaque phrase et le jette dans la reverb ou le delay → glisser le clip dans la playlist.**
Le reste de la voix reste sec. Plus besoin d'automatiser les envois.

VST3 · AU · Standalone — macOS universel (Apple Silicon + Intel) et Windows (VST3 + Standalone, via GitHub Actions). JUCE 8.

![Swell Throw](docs/ui.png)

## Utilisation
1. Mettre Swell Throw sur la piste de la voix (le son qui le traverse n'est pas modifié).
2. **Capture**, puis lecture dans le DAW : l'enregistrement démarre au premier son et s'arrête avec la lecture.
   (Ou déposer un sample de voix sur la grande zone.)
3. Le plugin découpe la voix en phrases (un silence plus long que **Gap** les sépare) et en mots, et envoie le dernier mot de chaque phrase.
   Chaque réglage refait le clip tout seul.
   Pour un autre mot : cliquer dessus dans la bande au-dessus du clip (on l'entend seul, il rejoint le throw ; un 2e clic le retire).
   Menu ••• → *Last word of each phrase* revient au choix automatique.
4. **Drag to playlist**, à la place de la voix.

| Réglage | Rôle |
|---|---|
| Reverb / Delay / Both | le mot part dans une reverb, un delay calé sur le tempo, ou le delay dans la reverb |
| Size | taille de la salle : Room, Studio, Hall, Cathedral (éteint en Delay) |
| Time | temps du delay, calé sur le tempo : 1/16, 1/8, 1/8D, 1/4, 1/4D, 1/2 (éteint en Reverb) |
| Decay / Repeats | durée de la queue (0,8 à 8 s), ou nombre d'échos (1 à 8) en Delay |
| Tone | throw plus sombre ou plus brillant |
| Mix | niveau du throw ; la voix sèche reste à 100 % |
| Delay mix / Reverb mix | en Both, à la place de Mix : le niveau des échos et celui de la reverb, chacun de son côté |
| More → Duck | le throw s'efface quand la voix reprend, et fleurit dans les silences |
| More → Gap | silence qui termine une phrase (120 ms à 1 s) |
| More → Width | mono ↔ large ; en Delay, les échos rebondissent gauche / droite |
| More → Rise | reverse : le throw monte avant le mot (*Rise*), ou monte puis repart (*Rise + tail*). Le clip démarre alors quelques temps plus tôt : la ligne d'état dit combien |
| More → Output | niveau du clip |
| Throw only | le clip ne contient que le throw, pour une piste à part sous la voix |

**Presets** (menu au centre de l'en-tête) : 9 presets d'usine (Default, Big hall, Rap echo 1/8, Dotted ping-pong, Trap 1/4, Small room,
Ghost rise, Dark cathedral, Ducked hook) et les tiens avec **Save preset…** (rangés dans `Music/Swell Throw/Presets`).
Un preset ne change que les réglages du son : jamais la voix capturée ni les mots choisis.

Menu ••• → **Settings** : couleur de l'interface, taille de la fenêtre, infobulles. Mêmes réglages et même allure que Swell Stutter et Swell Reverse.

Les clips vont dans `Music/Swell Throw` ; la voix capturée est gardée dans `Sources/` pour retrouver le clip (et les mots choisis) à la réouverture du projet.
Un clip jamais glissé est supprimé quand un nouveau le remplace.

## Le son
- **Mots** : un suiveur d'enveloppe repère la voix avec des seuils relatifs à son niveau (−22 / −27 dB sous ses crêtes récentes) ; un second, rapide, repère les petits creux entre les mots. Une syllabe de moins de 150 ms rejoint le mot qui suit.
- **Reverb** : réseau de 8 retards (matrice de Hadamard), modulé, amorti selon Tone.
- **Delay** : ping-pong calé sur le tempo de l'hôte, filtré à chaque passage (coupe-bas 160 Hz, aigus selon Tone).
- Les mots envoyés sont isolés avec des fondus de 5 ms ; le throw est rendu à leur place, et la queue sonne dans le silence qui suit.

## Compiler
```bash
scripts/build_mac.sh
scripts/install_mac.sh
```

## Banc de test hors ligne
```bash
cmake -B build-test -DCMAKE_BUILD_TYPE=Release -DSWELL_BUILD_TESTS=ON
cmake --build build-test --target SwellThrowTest
build-test/SwellThrowTest_artefacts/Release/SwellThrowTest test-out Tests/voix.wav
```
Sur une vraie voix (`Tests/voix.wav`, trois phrases dites par la voix de synthèse de macOS) : phrases et derniers mots, voix sèche intacte,
throw audible dans le silence, Throw only, delay au tempo, mots choisis, Rise, Duck, presets à 44,1 et 96 kHz, capture, re-rendu,
pré-écoute, clic sur un mot, état du projet. Écrit des WAV et des captures PNG.

Licence : module commun `Source/Licence` (slug boutique `swell-throw`).
