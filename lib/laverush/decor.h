#pragma once
// LAVE RUSH : obstacles du monde autour du joueur, pour les tanks et les obus (C++ pur, sans
// allocation). Le décor d'une case du monde est long à calculer (~5 ms sur l'ESP32) : on garde les
// 5 x 5 cases autour du joueur, complétées d'une case au plus par image.
#include "lave.h"

namespace laverush {

constexpr float RAYON_TANK = 4.5f;  // px : la collision d'un tank est un disque

class Decor {
 public:
  static constexpr int RAYON = 2;  // cases autour de celle du joueur

  void commencer(const pixelroad::Monde& monde, float x, float y);  // calcule les 3 x 3 cases proches
  void suivre(float x, float y);  // une image : au plus une nouvelle case, les plus proches d'abord

  bool connu(float x, float y) const;  // décor de cet endroit déjà calculé (avec la place d'un tank)
  // Un tank tient en (x, y) : ni eau, ni objet (sauf ceux que la lave a brûlés)
  bool libre(float x, float y, const Lave& lave);
  // Obus arrêté en (x, y) (l'eau le laisse passer ; décor inconnu : rien)
  bool arreteObus(float x, float y, const Lave& lave) const;

 private:
  struct CaseDecor {
    int32_t i = 0, j = 0;
    bool valide = false;
    int nb = 0;
    pixelroad::Objet objets[pixelroad::MAX_OBJETS];
  };
  static constexpr int NB = (2 * RAYON + 1) * (2 * RAYON + 1);
  const CaseDecor* trouver(int32_t i, int32_t j) const;
  const CaseDecor& exiger(int32_t i, int32_t j);

  const pixelroad::Monde* monde_ = nullptr;
  int32_t ci_ = 0, cj_ = 0;
  CaseDecor cases_[NB];
};

}  // namespace laverush
