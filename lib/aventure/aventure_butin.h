// Pièces et coffres au trésor d'AVENTURE : une pièce laissée par chaque tank détruit, et des coffres dorés
// cachés loin des routes (rien sur les routes). Mêmes places à chaque visite (graine du monde) ; ce qui est pris le reste.
#pragma once

#include <cstdint>

#include "aventure_lieux.h"
#include "monde.h"

namespace aventure {

constexpr int PIECES_COFFRE = 5;
constexpr float RAYON_BUTIN = 10;     // px : le tank le prend
constexpr float COFFRE_LOIN_ROUTE = 30;

enum class GenreButin : uint8_t { PIECE, COFFRE };

struct Tas {
  float x = 0, y = 0;
  GenreButin genre = GenreButin::PIECE;
  bool ouvert = false;  // coffre déjà vidé
};

// Coffre doré centré en (x, y) de l'image ; aussi ceux du cratère du boss
void dessinerCoffre(uint16_t* image, int largeur, int hauteur, int x, int y, bool ouvert, float temps);

class Butin {
 public:
  // Nouvelle partie : rien n'est pris
  void commencer(const pixelroad::Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux);
  void eviter(const Lieu* lieux, int nbLieux) {  // d'autres lieux dont rester loin (le volcan) : coffres recherchés
    lieux_ = lieux;
    nbLieux_ = nbLieux;
    for (auto& b : blocs_) b.valide = false;
  }
  // Un petit pas de recherche autour de (x, y) : false = tout est trouvé
  bool suivre(float x, float y);
  void lacher(float x, float y);  // pièce d'un tank détruit
  // Pièces gagnées en (x, y) ; coffre = true s'il vient d'en vider un
  int ramasser(float x, float y, bool* coffre = nullptr);
  int proches(float x, float y, float rayon, Tas* sortie, int max) const;
  void dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, float temps) const;

 private:
  static constexpr int BLOCS = 9, TOMBEES = 24, OUVERTS = 128;
  struct BlocCoffre {
    int32_t i = 0, j = 0;
    bool valide = false, fini = false, coffre = false;
    int essai = 0;
    float x = 0, y = 0;
  };
  bool ouvert(int32_t i, int32_t j) const;
  bool chercherCoffre(BlocCoffre& b);

  const pixelroad::Monde* monde_ = nullptr;
  const Lieu* lieux_ = nullptr;
  int nbLieux_ = 0;
  float xBase_ = 0, yBase_ = 0;
  BlocCoffre blocs_[BLOCS];
  float xTombee_[TOMBEES] = {}, yTombee_[TOMBEES] = {};
  bool tombee_[TOMBEES] = {};
  int prochaineTombee_ = 0;
  int32_t iOuvert_[OUVERTS] = {}, jOuvert_[OUVERTS] = {};
  int nbOuverts_ = 0, prochainOuvert_ = 0;
};

}  // namespace aventure
