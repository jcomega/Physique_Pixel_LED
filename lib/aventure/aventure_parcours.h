#pragma once
// AVENTURE : le parcours autour d'un cristal (C++ pur, sans allocation, testé en native).
// Zone de 200 px et un peu plus : deux murs de lave autour du cristal, ronds ou carrés, avec une ouverture chacun,
// presque à l'opposé l'une de l'autre, et une cloison qui ferme un des deux côtés du couloir : il faut faire le tour.
// Les murs suivent la grille de la lave (cases de 8 px, aventure_lave.h) et recouvrent les routes.
// Plusieurs formes sont essayées ; seule une forme dont on peut atteindre le cristal est gardée (eau et décor compris).
// Même monde, même lieu = même parcours.
// Les cristaux ont maintenant une forteresse (aventure_forteresse.h) à la place des deux murs, gardés pour le volcan.
#include "monde.h"

namespace aventure {

constexpr int PARCOURS_R = 15;                 // cases de lave de chaque côté de celle du cristal
constexpr int PARCOURS_N = 2 * PARCOURS_R + 1;
constexpr int MAX_GARDIENS = 6;
constexpr int MAX_RENFORTS = 3;  // à la prise du cristal
constexpr int MAX_TOURS = 2;  // qui tirent ; plus nombreuses, les obus manqueraient

struct Point {
  float x = 0, y = 0;
};

struct Parcours {
  int32_t i0 = 0, j0 = 0;           // case de lave du coin
  uint32_t murs[PARCOURS_N] = {};   // un bit par case, une ligne par entier ; tout à 0 : pas de parcours
  int longueur = 0;                 // px, du cristal à la sortie
  // Forteresse : murs = la lave des douves ; pierre arrête tanks et obus ; la lave ne monte ni sur la pierre ni sur le pont
  bool forteresse = false;
  uint8_t plan = 0, quart = 0, region = 0;
  uint32_t pierre[PARCOURS_N] = {}, bati[PARCOURS_N] = {}, pont[PARCOURS_N] = {};
  uint32_t porte[PARCOURS_N] = {};    // fermée tant que le pont est levé
  uint32_t couloir[PARCOURS_N] = {};  // du cristal au pont : la lave réveillée n'y va jamais, on peut toujours sortir
  Point tours[MAX_TOURS];             // leur centre
  Point sorties[MAX_RENFORTS];        // portes des bâtiments
  Point postes[MAX_GARDIENS][2];    // ronde de chaque gardien, entre deux points du chemin ; les plus importants d'abord
  bool mur(int32_t i, int32_t j) const {
    i -= i0;
    j -= j0;
    return i >= 0 && j >= 0 && i < PARCOURS_N && j < PARCOURS_N && (murs[j] >> i & 1);
  }
  // Case de lave (i, j) dans l'enceinte d'une forteresse : le terrain n'y compte plus
  bool enceinte(int32_t i, int32_t j) const {
    i -= i0;
    j -= j0;
    return forteresse && i >= 1 && j >= 1 && i < PARCOURS_N - 1 && j < PARCOURS_N - 1;
  }
  bool enceinteEn(float x, float y) const {
    const float u = x - i0 * 8, v = y - j0 * 8;
    return forteresse && u >= 8 && v >= 8 && u < (PARCOURS_N - 1) * 8 && v < (PARCOURS_N - 1) * 8;
  }
  bool caseDans(const uint32_t* cases, int32_t i, int32_t j) const {
    i -= i0;
    j -= j0;
    return forteresse && i >= 0 && j >= 0 && i < PARCOURS_N && j < PARCOURS_N && (cases[j] >> i & 1);
  }
  bool pierreCase(int32_t i, int32_t j) const { return caseDans(pierre, i, j); }
  bool pontCase(int32_t i, int32_t j) const { return caseDans(pont, i, j); }
  // Ce qui arrête un tank et un obus ; leve : la porte aussi
  bool dureCase(int32_t i, int32_t j, bool leve) const { return caseDans(pierre, i, j) || (leve && caseDans(porte, i, j)); }
  bool dureEn(float x, float y, bool leve) const {
    return dureCase((int32_t)__builtin_floorf(x / 8), (int32_t)__builtin_floorf(y / 8), leve);
  }
  // Un disque de rayon r en (x, y) touche la pierre
  bool touchePierre(float x, float y, float r, bool leve = false) const {
    if (!forteresse) return false;
    for (int32_t j = (int32_t)__builtin_floorf((y - r) / 8); j <= (int32_t)__builtin_floorf((y + r) / 8); j++)
      for (int32_t i = (int32_t)__builtin_floorf((x - r) / 8); i <= (int32_t)__builtin_floorf((x + r) / 8); i++) {
        if (!dureCase(i, j, leve)) continue;
        const float dx = x - __builtin_fmaxf(i * 8, __builtin_fminf(x, i * 8 + 8)),
                    dy = y - __builtin_fmaxf(j * 8, __builtin_fminf(y, j * 8 + 8));
        if (dx * dx + dy * dy < r * r) return true;
      }
    return false;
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
// forteresse = false : les deux murs de lave (volcan)
bool preparerParcours(const pixelroad::Monde& monde, float x, float y, Parcours& parcours, Atelier& atelier,
                      bool forteresse = true);

}  // namespace aventure
