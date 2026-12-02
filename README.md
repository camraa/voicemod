# Camra Voice

Modificateur de voix pour Windows, façon Voicemod : transforme ta voix en direct dans tes jeux et sur Discord, diffuse le son d'un programme (Spotify…) dans ton micro et joue tes sons avec des raccourcis. Interface façon macOS 27 (Liquid Glass).

**Télécharger** : **[Camra-Voice-Setup.exe](https://github.com/camraa/voicemod/releases/latest/download/Camra-Voice-Setup.exe)** · **[Camra-Voice.exe](https://github.com/camraa/voicemod/releases/latest/download/Camra-Voice.exe)** (installateur conseillé : il installe aussi VB-Cable ; ou l'exe seul, sans installation).

## Fonctions

- **38 voix** prêtes et réglables : Normal, Grave, Géant, Démon, Aigu, Hélium, Robot, Alien, Talkie-walkie, Téléphone, Cave, Écho, Saturé ; personnages (Bébé, Enfant, Voix féminine, Voix masculine, Colosse, Gobelin, Vieillard, Possédé, Fantôme, Chuchotement) ; musique (Chanteur autotune, Chorale, Vocodeur) ; appareils (Mégaphone, Radio ancienne, Haut-parleur, Astronaute, Machine) ; lieux (Cathédrale, Donjon, Sous l'eau, Dans la tempête, Sous la pluie) ; Avion à réaction, Extraterrestre ondulant. Création de tes propres voix, raccourci par voix. **Export / import** des voix (fichier `.cfvoix`) pour les garder ou les partager.
- **Effets** : hauteur (vocodeur de phase, ±12 demi-tons), saturation, robot (modulation en anneau), bitcrusher, coupe-graves / coupe-aigus, écho, réverbération, suppression du bruit de fond, **réduction de bruit IA** (RNNoise : ventilateur, clavier, souffle ; 10 ms de retard), volume. **Personnage** : timbre naturel (formants : changer la hauteur sans effet « hélium »), chuchotement, vibrato. **Musique** : autotune (tonalité et gamme au choix), harmonies (accords, octaves), vocodeur. **Égaliseur** graves / médiums / aigus et compresseur. **Modulation** : chorus, flanger, phaser, tremolo. **Ambiances** de fond fabriquées par l'app (vent, pluie, grésillement radio, vaisseau spatial, bulles) : aucun fichier son, tout est libre de droits.
- **Musique dans le micro** : capture le son d'un seul programme (Spotify, Chrome…) et l'envoie dans la vocale. Volume, mode saturé, effet de voix sur la musique, coupure du micro pendant la diffusion.
- **Soundboard** : mp3, wav, m4a, ogg, flac… avec volume et raccourci par son (3 min max par son ; un son retiré de la liste libère sa mémoire). Bouton **Écouter** : aperçu dans ton casque seulement, personne ne l'entend dans la vocale.
- **BLAST** : touche à maintenir qui sature tout au maximum.
- **M'entendre** (retour casque), **micro coupé**, raccourcis globaux qui marchent en jeu : une touche, un bouton de souris ou une combinaison (Ctrl / Maj / Alt + touche).
- **Micro et casque automatiques** : en mode « Automatique », Camra Voice suit le micro et la sortie par défaut de Windows quand ils changent.
- **Zone de notification**, lancement au démarrage, réglages sauvegardés dans `%APPDATA%\Camra Voice\config.ini`.

## Installation (utilisateurs)

Lance `Camra Voice Setup.exe`. L'installateur :
1. installe Camra Voice dans Program Files (raccourcis, désinstallation dans « Applications installées ») ;
2. télécharge la dernière version de **VB-Cable** depuis le site officiel (vb-audio.com), vérifie sa signature numérique VB-Audio (un fichier non signé ou modifié n'est jamais lancé), puis l'installe ;
3. remet la sortie et le micro par défaut d'avant, que VB-Cable remplace à son installation.

Ensuite, dans le jeu ou sur Discord : micro (périphérique d'entrée) = **CABLE Output (VB-Audio Virtual Cable)**.

VB-Cable n'est pas inclus dans le dépôt ni dans l'installateur : sa licence (VB-Audio, donationware) demande un accord pour toute redistribution. Il est téléchargé depuis la source officielle chez l'utilisateur.

## Compiler

L'exe est autonome (lié en statique). Il nécessite Windows 10 64 bits ou plus récent ; la capture d'un seul programme demande Windows 10 2004+ ou Windows 11.

**Sous Windows** (MinGW-w64) : double-clique sur `BUILD.bat`. S'il manque g++ ou git, il les installe tout seul avec winget (quelques minutes la première fois). Pour le faire à la main :
```
winget install BrechtSanders.WinLibs.POSIX.UCRT
winget install Git.Git
winget install NSIS.NSIS        (seulement pour l'installateur)
BUILD.bat                       -> out\Camra Voice.exe
BUILD.bat installer             -> + out\Camra Voice Setup.exe
```

**Sous Linux / WSL** :
```
sudo apt install g++-mingw-w64-x86-64-posix git nsis wine
./build.sh all                  -> exe + tests + installateur
```
(`NO_WINE=1 ./build.sh all` pour ne pas lancer les tests du mélangeur sous Wine.)

**Automatiquement sur GitHub** (`.github/workflows/build.yml`) : à chaque envoi, l'exe et l'installateur sont compilés, les tests des effets tournent sous Linux et les tests du mélangeur sur un vrai Windows. L'exe et l'installateur sont téléchargeables dans l'onglet *Actions* (artefact `camra-voice`).

Dear ImGui et RNNoise sont téléchargés automatiquement à une version figée (`third_party/`, ignoré par git).

## Structure

| Fichier | Rôle |
|---|---|
| `src/dsp.h` | Effets audio (48 kHz) : vocodeur de phase, filtres, écho, réverbération, voix par défaut |
| `src/engine.h` | Moteur WASAPI : micro, mélangeur, sortie VB-Cable, retour casque, capture d'un programme, soundboard (Media Foundation), raccourcis, sauvegarde/restauration des périphériques par défaut |
| `src/main.cpp` | Interface, sauvegarde des réglages, zone de notification, démarrage auto |
| `src/macui.h` | Habillage macOS 27 : fenêtre sans cadre, pastilles, verre, interrupteurs |
| `test/dsp_test.cpp` | Tests des effets (hauteur mesurée, écho, saturation, stabilité de chaque voix) |
| `test/mixer_test.cpp` | Tests du mélangeur (micro, musique, BLAST, soundboard, sauvegarde) |
| `test/mixer_test.cpp` | (suite) raccourcis et combinaisons, libération des sons, fichier introuvable, aperçu dans le casque, export / import des voix |
| `installer/CamraVoice.nsi` | Installateur NSIS (64 bits, français, VB-Cable depuis vb-audio.com) |
| `installer/vbcable.ps1` | Téléchargement de la dernière version de VB-Cable + vérification de sa signature |
| `.github/workflows/build.yml` | Compilation et tests automatiques à chaque envoi |
| `LICENSE`, `THIRD_PARTY_LICENSES.txt` | Licence de Camra Voice et des composants tiers (Dear ImGui, VB-Cable), installées avec l'app |

## Ligne de commande

- `--silent` : démarre caché dans la zone de notification (utilisé au démarrage de Windows).
- `--save-audio-defaults <fichier>` / `--restore-audio-defaults <fichier>` : sauvegarde / restaure la sortie et le micro par défaut de Windows (utilisé par l'installateur autour de l'installation de VB-Cable).

## À savoir

- Windows **N** (sans lecteur multimédia) : installe le « Media Feature Pack » de Microsoft pour la soundboard. Le reste de Camra Voice marche sans.
- L'exe et l'installateur ne sont pas signés : Windows SmartScreen affiche un avertissement (« Informations complémentaires » → « Exécuter quand même »).
- Discord met Spotify en pause si ton compte Spotify est relié à Discord et que tu parles plus de 30 s : c'est la liaison de comptes, pas Camra Voice.
