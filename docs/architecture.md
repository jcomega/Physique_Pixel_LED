# Architecture

```
src/main.cpp ──► lib/Games (IGame) ──► lib/PixelCore (IDisplay, InputState, Gfx)
                     ▲                         ▲
   lib/HalEsp32 ─────┴── implémente ───────────┘        sim/ implémente aussi (SDL2/PPM)
```

- Le jeu reçoit un `InputState` (accéléromètre en g, gyro en °/s, `micLevel` 0..1, boutons) et dessine sur un `IDisplay` 128×128.
- Le même code de jeu tourne sur l'ESP32 et dans le simulateur PC : on itère sur la logique sans flasher.
- Ajouter un jeu : (1) fiche `docs/games/<nom>.md`, (2) classe dans `lib/Games/`, (3) l'instancier dans `src/main.cpp` et `sim/sim_main.cpp`.
- Le simulateur : flèches = inclinaison, Espace = BOOT, M = bruit. Mode `--headless N` écrit `frame_last.ppm` (utile pour vérifier un rendu sans fenêtre).

## Idées de suites
Sélecteur de jeux (menu avec BOOT), son via ES8311, Wi-Fi/BLE pour tableau de score, détection de pièces posées (capteur ou caméra, à étudier).
