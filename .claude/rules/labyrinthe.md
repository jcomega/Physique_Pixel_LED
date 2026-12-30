---
paths:
  - "src/jeux/labyrinthe/**"
  - "lib/labyrinthe/**"
  - "test/test_labyrinthe/**"
---
# Labyrinthe
- Labyrinthe : logique pure dans lib/labyrinthe (namespace labyrinthe, testée en native) : génération (parcours en
  profondeur, graine), géométrie (cases de 8/9/10 px -> 16/14/12 cases, murs fins de 1 px aux positions bord(k)), bille
  (petits pas de 0,5 px, ne traverse jamais un mur ni un poteau, coup de pouce de 1,5 px dans les virages, rebond 0,5).
  Jeu dans src/jeux/labyrinthe/ : course chacun son tour (joueurs connectés au début de la manche), chrono, classement
