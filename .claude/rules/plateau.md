---
paths:
  - "src/jeux/plateau/**"
  - "lib/plateau/**"
  - "test/test_plateau/**"
---
# Plateau
- Plateau (étape 13, remplace celui de l'étape 7) : course de vrais pions translucides sur une grille en plastique
  transparent posée sur l'écran. lib/plateau (namespace plateau, testée en native) : plateau.h (Carte : 14 x 14 cases de
  9 px sans traits, 1 px libre au bord ; chemin de 30 à 50 cases d'un bord au bord opposé qui ne se touche jamais, zones
  d'eau et de terre, 4 cases bonus = relancer ; tourDeLave() à chaque tour complet : cases annoncées -> lave, foyers (4 au
  plus), extension au hasard (AVANCE_LAVE %), au plus un tiers du plateau, jamais le départ ni l'arrivée ; pas encore
  d'effet sur les pions), dessin_carte.h (image RGB565 ; eau et lave animées ; dessinerPions, dessinerBord). Jeu
  src/jeux/plateau/ : bord à la couleur du joueur du tour (clignote = lancer le dé, fixe = poser le pion), case de chaque
  joueur toujours visible, Valider ou dé pour lancer, Valider ignoré 0,6 s après chaque action ; son du dé = fin de
  dice1.wav (le début est presque muet). Les pions ne sont pas détectés : le joueur confirme
