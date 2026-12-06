#pragma once
// Plateau de jeu à cases (étape 7 du PLAN) : parcours des cases et repérage à l'écran.
// C++ pur, sans allocation : testé sur le Mac (pio test -e native).
//
// Le jeu ne voit pas les pions : il dessine le plateau, fait clignoter la case où poser le
// pion, puis attend que le joueur confirme. Mêmes tailles de case que le labyrinthe
// (8, 9 ou 10 px -> 16, 14 ou 12 cases de côté) : la géométrie est celle de lib/labyrinthe.
//
// Parcours en serpentin : case 0 en bas à gauche, la rangée du bas vers la droite, celle
// du dessus vers la gauche, etc. La dernière case est sur la rangée du haut.
#include "labyrinthe.h"

namespace plateau {

using Geometrie = labyrinthe::Geometrie;

struct Case {
  int x = 0, y = 0;  // colonne, rangée (0 = en haut)
};

inline int nombreCases(const Geometrie& g) { return g.cases * g.cases; }
inline int derniereCase(const Geometrie& g) { return nombreCases(g) - 1; }

// Case numéro k du parcours (k ramené entre 0 et la dernière case)
Case caseDuParcours(const Geometrie& g, int k);

// Numéro dans le parcours d'une case du plateau, -1 si elle est hors du plateau
int numeroDuParcours(const Geometrie& g, Case c);

// Avance de « pas » cases ; s'arrête sur la dernière case si on la dépasse
int avancer(const Geometrie& g, int position, int pas);
inline bool estArrive(const Geometrie& g, int position) { return position >= derniereCase(g); }

// Case sous un pixel de l'écran ; false sur un trait de la grille ou hors du plateau
bool caseSousPixel(const Geometrie& g, int px, int py, Case& c);

}  // namespace plateau
