#pragma once
// AVENTURE : les magasins au bord des routes (C++ pur, sans allocation, testé en native).
// Un au plus par bloc de BLOC_MAGASIN px, au bord d'une route : au-dessus d'elle, ou à côté d'une route qui monte.
// La façade, puis devant sa porte la zone d'activation, à la route ou tout près. Placés à partir du monde seul (même graine = mêmes magasins, rien à
// sauvegarder), loin de la base, des cristaux (ou du volcan) et des postes de contrôle. Cherchés par petits
// bouts autour du joueur, avant d'arriver à l'écran : un appel à suivre() par image.
// Étape 1 : on les voit et ils arrêtent tanks et obus ; on ne peut pas encore acheter.
#include "aventure_lieux.h"
#include "aventure_postes.h"

namespace aventure {

constexpr float BLOC_MAGASIN = 256;                        // px
constexpr float MAGASIN_DEMI_L = 19, MAGASIN_DEMI_H = 17;  // px : façade
constexpr float ZONE_DEMI_L = 13, ZONE_DEMI_H = 9;         // px : zone d'activation (ellipse)
constexpr float MAGASIN_LOIN_BASE = 150, MAGASIN_LOIN_LIEU = 250, MAGASIN_LOIN_POSTE = 60;  // px au moins
constexpr int MAGASINS_PROCHES = 4;                        // 4 blocs au plus se touchent autour d'un point

struct Magasin {
  float x = 0, y = 0;    // centre de la façade
  uint8_t couleurs = 0;  // jeu de couleurs
  float xZone() const { return x; }
  float yZone() const { return y + MAGASIN_DEMI_H + ZONE_DEMI_H; }
};

// Le tank (disque) mord sur la façade
bool sousLeTank(const Magasin& m, float x, float y, float rayon);

class Magasins {
 public:
  // Oublie tout. Le monde, les lieux et les postes (nullptr : aucun) doivent rester valables
  void commencer(const pixelroad::Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux,
                 const Postes* postes = nullptr);
  // Un petit bout de la recherche dans les 3 x 3 blocs autour de (x, y) ; false : tous sont cherchés
  bool suivre(float x, float y);
  // Magasins trouvés à moins de rayon px de (x, y), max au plus : nombre écrit
  int proches(float x, float y, float rayon, Magasin* sortie, int max) const;
  // Façades, zones et ombres, l'image étant au point (ox, oy) du monde
  void dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;

 private:
  static constexpr int CACHE = 16;  // 4 x 4 : les 3 x 3 blocs voisins ne se chassent jamais
  struct Bloc {
    int32_t i = 0, j = 0;
    bool valide = false, fini = false, trouve = false;
    Magasin magasin;
  };
  static int place(int32_t i, int32_t j) { return (i & 3) * 4 + (j & 3); }
  bool avancer(Bloc& b);
  bool loinDeTout(float x, float y) const;
  bool solLibre(float x, float y) const;

  const pixelroad::Monde* monde_ = nullptr;
  float xBase_ = 0, yBase_ = 0;
  const Lieu* lieux_ = nullptr;
  int nbLieux_ = 0;
  const Postes* postes_ = nullptr;
  Bloc blocs_[CACHE];
  // Recherche en cours (un seul bloc à la fois)
  Bloc* enCours_ = nullptr;
  int candidat_ = 0, case_ = -1;  // case_ >= 0 : le sol convient, on regarde les objets case par case
  Magasin essai_;
};

}  // namespace aventure
