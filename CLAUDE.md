# Projet Pixel LED — jeu de société numérique + physique

Projet amateur personnel de **jeu de table** : une matrice LED 128×128 posée à plat sert de plateau.
Le joueur pose des **pièces imprimées en 3D transparentes** sur la matrice (la lumière passe à travers).
L'utilisateur (Jean-Christophe) parle **français** : réponses, commentaires de code utiles, docs et commits en français.

## Matériel
- 2 panneaux LED HUB75 **128×64** (scan 1/32) chaînés → écran logique **128×128** (un au-dessus de l'autre).
- Carte **Waveshare ESP32-S3-RGB-Matrix** : IMU QMI8658, SHTC3 (temp./humidité), double micro via ES7210, codec ES8311, RTC PCF85063, boutons RST/BOOT, I2C sur GPIO 47/48.
- Alimentation Mean Well LRS-100-5 (5 V). Boîtier conçu sous Fusion 360.
- Détails et points à vérifier : `docs/hardware.md`.

## Environnement de dev
macOS, VS Code + PlatformIO + Claude Code. Pas d'Arduino IDE.
- Firmware : `pio run` (compiler), `pio run -t upload`, `pio device monitor`.
- Simulateur PC : `cd sim && cmake -S . -B build && cmake --build build && ./build/pixel_sim` (SDL2 : `brew install sdl2`) ; sans fenêtre : `./build/pixel_sim --headless 200`.

## Architecture (voir `docs/architecture.md`)
- `lib/PixelCore/` : interfaces **indépendantes du matériel** (`IDisplay`, `InputState`/`IInputs`, `IGame`, `Gfx`). C++17, aucun `#include <Arduino.h>`.
- `lib/Games/` : les mini-jeux, uniquement dépendants de PixelCore. **Tout jeu doit compiler et tourner dans le simulateur.**
- `lib/HalEsp32/` : implémentations matérielles (HUB75, IMU, boutons, micro). Seul endroit où l'on touche aux broches/registres.
- `src/main.cpp` : boucle principale ESP32. `sim/` : simulateur PC (même code de jeu).

## Conventions
- Un jeu = une classe `IGame` dans `lib/Games/` + une fiche de règles `docs/games/<nom>.md` (modèle : `docs/games/_MODELE.md`). Écrire/mettre à jour la fiche **avant** le code.
- `update()` ne dessine pas, `draw()` ne modifie pas l'état. Le temps passe par `dtMs`, jamais `delay()`.
- Pas d'allocation dynamique dans la boucle de jeu (RAM limitée, DMA HUB75 gourmand).
- Coordonnées : origine en haut à gauche, 128×128. Inclinaison : `ax` (droite +), `ay` (bas +).
- Luminosité : garder `setBrightness` modérée (≈90/255) : consommation et chaleur. L'alim 100 W suffit, mais ne pas tout mettre en blanc plein.
- Tout code matériel non vérifié sur la carte est marqué ⚠ dans le commentaire ; l'enlever une fois testé.

## Pièges connus
- Panneaux HUB75 : pilote parfois FM6126A (`cfg.driver`), ordre de chaînage à valider ; écran noir = commencer par là.
- Broches I2S du micro/codec non relevées (TODO dans `Pins.h`).
- Les pièces transparentes diffusent la lumière : éviter les détails de 1 px, privilégier des formes ≥ 3 px et des couleurs saturées.

## Travailler avec Claude (Code ou claude.ai)
Les docs sont du Markdown simple, pensé pour être collé tel quel dans une conversation Claude normale : voir `docs/utiliser-avec-claude.md`.
