#pragma once
// Dessin d'un plateau à cases (logique dans lib/plateau), pour tous les jeux de plateau.
// Le jeu ne voit pas les pions : il fait clignoter la case où poser le pion (2 fois par
// seconde) puis attend la confirmation du joueur.
#include <Arduino.h>

#include "ecran.h"
#include "plateau.h"

namespace noyau {

// Traits de la grille (tous les murs, bords compris)
void dessinerGrille(Ecran& ecran, const plateau::Geometrie& g, uint16_t couleur);

// Intérieur d'une case (sans les traits)
void remplirCase(Ecran& ecran, const plateau::Geometrie& g, plateau::Case c, uint16_t couleur);

// Phase du clignotement : vrai la moitié du temps, 2 fois par seconde
inline bool clignoteAllume(uint32_t ms = millis()) { return (ms / 250) % 2 == 0; }

}  // namespace noyau
