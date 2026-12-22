#pragma once
// AVENTURE : où sont cachés les cristaux (C++ pur, sans allocation, testé en native).
// Un cristal est au milieu d'une petite route (jamais une grande route ni un pont), dans une zone de 200 px de sa
// région (HORS_REGION points d'une autre tolérés au bord), sans beaucoup d'eau tout près, à DISTANCE_MIN px au moins
// de la base, avec un parcours qui permet de l'atteindre (aventure_parcours.h). Même graine = même lieu : rien à
// sauvegarder.
// La recherche regarde les cases du monde par anneaux de plus en plus grands, une case par avancer() (long sur l'ESP32).
#include "aventure_parcours.h"
#include "monde.h"

namespace aventure {

constexpr float DISTANCE_MIN = 500;  // px : une dizaine de secondes de route au moins
constexpr int32_t ANNEAU_MAX = 60;   // cases (3840 px)
constexpr int HORS_REGION = 6;       // points sur 48

struct Lieu {
  float x = 0, y = 0, angle = 0;  // angle : sens de la route
  pixelroad::Region region = pixelroad::Region::CAMPAGNE;
  Parcours parcours;
};

class RechercheLieu {
 public:
  void commencer(const pixelroad::Monde& monde, pixelroad::Region region, float x0, float y0);
  bool avancer();  // true : il reste à chercher
  bool terminer() {  // cherche jusqu'au bout ; false : aucun lieu
    while (avancer()) {
    }
    return trouve_;
  }
  bool trouve() const { return trouve_; }
  const Lieu& lieu() const { return lieu_; }

 private:
  bool examiner(int32_t i, int32_t j, pixelroad::Axe axe);

  const pixelroad::Monde* monde_ = nullptr;
  float x0_ = 0, y0_ = 0;
  int32_t anneau_ = 0, rang_ = 0;  // rang_ : case de l'anneau
  bool trouve_ = false;
  Lieu lieu_;
};

}  // namespace aventure
