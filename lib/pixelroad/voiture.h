#pragma once
// Pixel Road : conduite de la voiture selon le sol (C++ pur, sans allocation, testé en native).
// La voiture a une direction (angle) et une vitesse propre (vx, vy) qui peut s'en écarter :
// le sol décide de l'adhérence (la route colle, la glace dérape), de la vitesse maximale et de
// l'accélération. Avance par pas fixes (PAS_S), comme le jeu d'origine.
#include "monde.h"

namespace pixelroad {

constexpr float PAS_S = 1.0f / 120;   // pas de calcul (s)
constexpr float DEMI_LONGUEUR = 5;    // voiture : 10 x 5 px (collisions en 9 points)
constexpr float DEMI_LARGEUR = 2.5f;

// Commandes, chacune dans [-1, 1] : flèches du téléphone (-1, 0, 1) ou inclinaison (entre deux)
struct Commande {
  float gaz = 0;     // > 0 accélérer, < 0 freiner puis reculer
  float volant = 0;  // > 0 tourner à droite
  float turbo = 0;   // 0 à 1 : en marche avant, vitesse maxi et accélération x (1 + TURBO_MAX x turbo)
};
constexpr float TURBO_MAX = 0.4f;  // +40 % avec le turbo à fond (levier de la télécommande)

// Comportement d'un sol
struct Adherence {
  float vitesseMax;   // px/s
  float acceleration; // facteur de l'accélération de base
  float accroche;     // amortissement du dérapage (par seconde) : grand = colle, petit = glisse
};
const Adherence& adherence(Sol sol);

struct Voiture {
  float x = 0, y = 0;
  float angle = 0;     // 0 = vers le haut, pi/2 = vers la droite
  float vx = 0, vy = 0;

  float vitesseAvant() const;      // composante dans la direction de la voiture (px/s, < 0 en marche arrière)
  float vitesseTravers() const;    // dérapage (px/s, > 0 vers la droite de la voiture)
};

// Nouvelle vitesse et direction après un pas sur ce sol (sans déplacer ni tester les collisions)
void conduire(Voiture& v, const Commande& c, Sol sol, float dt);
// Pareil avec une autre adhérence que celle du sol (Arène Combat)
void conduire(Voiture& v, const Commande& c, const Adherence& a, float dt);

}  // namespace pixelroad
