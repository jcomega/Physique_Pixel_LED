#pragma once
// Arène Combat : suite des arènes (C++ pur, sans allocation, testé en native).
// Une arène = l'écran (128 x 128 px) = 2 x 2 cases d'un monde de Pixel Road (sol, eau, décor),
// entourée d'un mur avec une ouverture d'entrée et une de sortie. L'arène suivante est collée à
// la sortie (son entrée est la même ouverture) : on traverse une suite de salles du même monde.
// Sens unique : on ne revient jamais vers une arène déjà traversée (jamais vers la gauche, et pas
// de demi-tour vertical sans être passé à droite entre deux).
// Chaque arène a une grille d'obstacles de COTE_GRILLE x COTE_GRILLE cellules de PAS_GRILLE px
// (eau, objets bloquants, mur) et toujours un passage de l'entrée à la sortie assez large pour une
// voiture : sinon une piste de terre (pont sur l'eau) est tracée de l'entrée à la sortie par le
// centre, et ce qu'elle recouvre n'est plus un obstacle. Même graine = mêmes arènes.
#include <cstdint>

#include "monde.h"

namespace arenecombat {

using pixelroad::CASE;
using pixelroad::Monde;

constexpr int COTE_ARENE = 128;                    // px (l'écran)
constexpr int CASES_ARENE = COTE_ARENE / CASE;     // 2 cases de côté
constexpr int PAS_GRILLE = 2;                      // px par cellule
constexpr int COTE_GRILLE = COTE_ARENE / PAS_GRILLE;
constexpr int EPAISSEUR_MUR = 4;                   // px (2 cellules)
constexpr int LARGEUR_OUVERTURE = 20;              // px
constexpr int LARGEUR_PISTE = 14;                  // px
constexpr int DEGAGEMENT = 2;                      // cellules libres autour du passage (voiture de 10 x 5)

enum Bord : uint8_t { HAUT, DROITE, BAS, GAUCHE };

struct Ouverture {
  Bord bord = GAUCHE;
  int centre = COTE_ARENE / 2;  // px le long du bord (depuis la gauche ou le haut)
};

struct Place {
  float x = 0, y = 0, angle = 0;  // px du monde ; angle : 0 = vers le haut
};

// Contenu d'une cellule de la grille
enum Cellule : uint8_t { LIBRE = 0, EAU = 1, OBJET = 2, MUR = 3, PISTE = 4 };

struct Arene {
  int numero = 0;
  int32_t ci = 0, cj = 0;  // case du coin haut gauche dans le monde
  Ouverture entree, sortie;
  bool piste = false;      // une piste a été tracée (pas de passage naturel)
  Place departs[2];
  uint8_t grille[COTE_GRILLE * COTE_GRILLE];  // Cellule

  float x0() const { return ci * (float)CASE; }  // coin haut gauche (px du monde)
  float y0() const { return cj * (float)CASE; }
  // Cellule sous le point (x, y) du monde (MUR hors de l'arène)
  Cellule cellule(float x, float y) const;
  bool libre(float x, float y) const {
    const Cellule c = cellule(x, y);
    return c == LIBRE || c == PISTE;
  }
};

// Arène suivante, collée à la sortie de la précédente (première : precedente = nullptr)
// graine : choix des sorties (indépendant du monde) ; renvoie a
void preparerArene(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a);

// Un passage (assez large pour une voiture) existe-t-il de l'entrée à la sortie ? (tests)
bool passage(const Arene& a);

// Peint le mur et la piste (terre, ou planches sur l'eau) par-dessus la tuile déjà peinte de
// la case (i, j) de l'arène (pixels : CASE x CASE, RGB565, comme Tuiles)
void peindreArene(const Arene& a, int32_t i, int32_t j, uint16_t* pixels);

}  // namespace arenecombat
