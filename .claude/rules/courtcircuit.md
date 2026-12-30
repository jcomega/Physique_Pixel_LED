---
paths:
  - "src/jeux/courtcircuit/**"
  - "lib/courtcircuit/**"
  - "test/test_courtcircuit/**"
---
# COURT-CIRCUIT
- COURT-CIRCUIT (étape 12 ; règles dans PLAN.md) : pièces bicolores, 1 ou 2 joueurs. lib/courtcircuit (namespace
  courtcircuit, testée en native) : partie.h (Partie : grille 9 x 17, alignements, chutes, éclair, résistances, bits
  EVT_*), robot.h (joueur automatique pour les tests et les essais sur la carte, pas utilisé par le jeu), synthese.h
  (effets calculés en 16 kHz dans l'arène au lancement), musique.h (PreparationMusique : 3 morceaux originaux calculés
  par petits bouts, 4 ms par image (~28 s par morceau sur la carte : joué dès 2 mesures prêtes, pendant le calcul),
  6 Mo de l'arène ; Deroulement : RETRO ou NEON au hasard, en boucle, puis COURSE à la
  mesure suivante quand Partie::finProche()), dessin.h (circuit, cadres, cases, bugs ;
  assombrir() = circuit atténué derrière les grilles et les textes). Jeu src/jeux/courtcircuit/ : fond peint une fois par
  écran, voix 0 annonces, 1 pièce, 2 grillades, 3 musique
