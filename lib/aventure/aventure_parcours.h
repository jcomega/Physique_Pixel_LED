#pragma once
// AVENTURE : le parcours autour d'un cristal (C++ pur, sans allocation, testé en native).
// Zone de 200 px et un peu plus : deux murs de lave autour du cristal, ronds ou carrés, avec une ouverture chacun,
// presque à l'opposé l'une de l'autre, et une cloison qui ferme un des deux côtés du couloir : il faut faire le tour.
// Les murs suivent la grille de la lave (cases de 8 px, aventure_lave.h) et recouvrent les routes.
// Plusieurs formes sont essayées ; seule une forme dont on peut atteindre le cristal est gardée (eau et décor compris).
// Même monde, même lieu = même parcours.
#include "monde.h"

namespace aventure {

constexpr int PARCOURS_R = 15;                 // cases de lave de chaque côté de celle du cristal
constexpr int PARCOURS_N = 2 * PARCOURS_R + 1;
constexpr int MAX_GARDIENS = 6;

struct Point {
  float x = 0, y = 0;
};

struct Parcours {
  int32_t i0 = 0, j0 = 0;           // case de lave du coin
  uint32_t murs[PARCOURS_N] = {};   // un bit par case, une ligne par entier ; tout à 0 : pas de parcours
  int longueur = 0;                 // px, du cristal à la sortie
  Point postes[MAX_GARDIENS][2];    // ronde de chaque gardien, entre deux points du chemin ; les plus importants d'abord
  bool mur(int32_t i, int32_t j) const {
    i -= i0;
    j -= j0;
    return i >= 0 && j >= 0 && i < PARCOURS_N && j < PARCOURS_N && (murs[j] >> i & 1);
  }
};

// Mémoire de travail (~13 Ko : trop pour la pile)
struct Atelier {
  static constexpr int M = 2 * PARCOURS_N + 1;  // points tous les 4 px
  uint64_t eau[M], libre[M];
  uint8_t cote[M][M];
  uint16_t file[M * M];
};

// Autour du cristal en (x, y). Quelques centaines de ms sur l'ESP32. false : aucune forme ne convient ici
bool preparerParcours(const pixelroad::Monde& monde, float x, float y, Parcours& parcours, Atelier& atelier);

}  // namespace aventure
