#pragma once
// AVENTURE : où sont cachés les cristaux (C++ pur, sans allocation, testé en native).
// Un cristal par région, à ENTRE_CRISTAUX px au moins les uns des autres. Il est au milieu d'une petite route (jamais une grande route ni un pont), dans une zone de 200 px de sa
// région (HORS_REGION points d'une autre tolérés au bord), sans beaucoup d'eau tout près, à DISTANCE_MIN px au moins
// de la base, avec un parcours qui permet de l'atteindre (aventure_parcours.h). Même graine = même lieu : rien à
// sauvegarder.
// La recherche regarde les cases du monde par anneaux de plus en plus grands autour de la base, une case par avancer() (long sur l'ESP32).
#include "aventure_parcours.h"
#include "monde.h"

namespace aventure {

constexpr float DISTANCE_MIN = 500;  // px : une dizaine de secondes de route au moins
constexpr float ENTRE_CRISTAUX = 500;  // px : deux parcours ne sont jamais visibles ensemble
constexpr int NB_REGIONS = 6;
constexpr uint8_t TOUTES_LES_REGIONS = 0x3F;
constexpr int32_t ANNEAU_MAX = 36;   // cases (2300 px, 3250 en diagonale) : au-delà, trop loin pour jouer
constexpr int HORS_REGION = 6;       // points sur 48

struct Lieu {
  float x = 0, y = 0, angle = 0;  // angle : sens de la route
  pixelroad::Region region = pixelroad::Region::CAMPAGNE;
  Parcours parcours;
};

class RechercheLieu {
 public:
  // voulues : un bit par région, dans l'ordre de pixelroad::Region
  // forteresse = false : le volcan, avec la place de sa montagne (aventure_montagne.h), sans eau ni pont
  // dMin : distance au moins à (x0, y0) ; eviter : lieux dont rester à ENTRE_CRISTAUX px (le volcan)
  void commencer(const pixelroad::Monde& monde, float x0, float y0, uint8_t voulues = TOUTES_LES_REGIONS,
                 float dMin = DISTANCE_MIN, const Lieu* eviter = nullptr, int nbEviter = 0, bool forteresse = true);
  bool avancer();  // true : il reste à chercher
  bool terminer() {  // cherche jusqu'au bout ; false : il manque un lieu
    while (avancer()) {
    }
    return trouve();
  }
  // Lieux déjà trouvés (gardés avec la sauvegarde) : plus rien à chercher ; remplir(k, lieu) pour chacun
  template <class Remplir>
  void reprendre(const pixelroad::Monde& monde, Remplir remplir) {
    monde_ = &monde;
    voulues_ = TOUTES_LES_REGIONS;
    manquent_ = 0;
    for (int k = 0; k < NB_REGIONS; k++) remplir(k, lieux_[k]);
  }
  bool trouve() const { return monde_ && manquent_ == 0; }  // tous
  // Le premier lieu trouvé, quelle que soit sa région (le volcan) ; nullptr : aucun encore
  const Lieu* premier() const {
    for (int k = 0; k < NB_REGIONS; k++)
      if ((voulues_ & ~manquent_) >> k & 1) return &lieux_[k];
    return nullptr;
  }
  uint8_t manquent() const { return manquent_; }
  const Lieu& lieu(pixelroad::Region r = pixelroad::Region::CAMPAGNE) const { return lieux_[(int)r]; }
  const Lieu* lieux() const { return lieux_; }  // un par région, dans l'ordre

 private:
  bool examiner(int32_t i, int32_t j, pixelroad::Axe axe);

  const pixelroad::Monde* monde_ = nullptr;
  float x0_ = 0, y0_ = 0, dMin_ = DISTANCE_MIN;
  const Lieu* eviter_ = nullptr;
  int nbEviter_ = 0;
  bool forteresse_ = true;  // false : le volcan
  int32_t anneau_ = 0, rang_ = 0;  // rang_ : case de l'anneau
  uint8_t voulues_ = 0, manquent_ = 0;
  Lieu lieux_[NB_REGIONS];
  Atelier atelier_;
};

}  // namespace aventure
