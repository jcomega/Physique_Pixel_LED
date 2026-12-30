---
paths:
  - "src/jeux/evasion/**"
  - "lib/evasion/**"
  - "test/test_evasion/**"
---
# Evasion
- Evasion (étape 9) : logique pure dans lib/evasion (namespace evasion, testée en native), réutilise lib/labyrinthe :
  terrain = 8 x 8 cases de 16 px, labyrinthe généré dont on garde 20/35/50 % des murs intérieurs (Densite PEU, MOYEN,
  BEAUCOUP : sortie toujours atteignable), centre dégagé, sortie = ouverture d'une case du bord. Murs = rectangles de
  1 px (Terrain::murs, touche()) : physique libre (bille et ennemi glissent, coup de pouce au bout des murs), pas la
  physique « dans l'axe du couloir » du labyrinthe. Ennemi : case voisine de la sortie, plus court chemin de case en
  case (s'aligne sur le passage avant de le franchir), ne sort jamais ; vitesseEnnemi(bruit, seuil) : 0 sous le seuil,
  puis jusqu'à 1,6 px/image à seuil + 30 dB. Jeu src/jeux/evasion/ : avant chaque partie seuil -70 à -20 dBFS
  (vu-mètre) et murs ; bruit = le plus fort des 2 micros, lissé ; ecouter(true) à l'init, ecouter(false) en quittant.
  Même déroulement que le labyrinthe (attrapé = perdu), même terrain pour tous les joueurs d'une manche.
  Bouton dé (tout joueur, attente ou course) : un ennemi de plus, MAX_ENNEMIS = 4, placerEnnemi(e, terrain, rang)
  autour de la sortie ; 1 seul ennemi au début de chaque tour
