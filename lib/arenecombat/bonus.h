#pragma once
// Arène Combat : bonus à ramasser (C++ pur, sans allocation, testé en native).
// NB_BONUS par arène, sur des places que les voitures peuvent toujours atteindre (Arene::bonus) ;
// la voiture qui passe dessus le prend, même s'il ne lui sert à rien (l'adversaire ne l'aura pas) ;
// il est remplacé ailleurs DELAI_BONUS_S plus tard. Quand plus personne n'a de munitions, un bonus
// munitions apparaît tout de suite s'il n'y en a pas déjà un (sinon la manche ne finirait pas).
#include <cstdint>

#include "duel.h"

namespace arenecombat {

constexpr int NB_BONUS = 2;
constexpr float DELAI_BONUS_S = 10;
constexpr int BONUS_OBUS = 3, BONUS_MINES = 1;  // contenu d'un bonus munitions

enum class TypeBonus : uint8_t { MUNITIONS, REPARATION, BOUCLIER, NB };

class Bonus {
 public:
  // Nouvelle arène : NB_BONUS bonus de types différents
  void placer(const Duel& duel, uint32_t graine);
  // Avance de dt secondes. aSec : plus personne n'a de munitions
  void actualiser(float dt, const Duel& duel, bool aSec);
  // Bonus pris par la voiture k pendant le dernier actualiser() ? (une seule prise par image)
  bool pris(int k, TypeBonus& type) const {
    type = pris_[k];
    return type != TypeBonus::NB;
  }

  // Dans une image (largeur x hauteur) dont le coin haut gauche est au point (ox, oy) du monde ;
  // temps : secondes (le cadre clignote)
  void dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, float temps) const;

  // Tests
  static constexpr int EMPLACEMENTS = NB_BONUS + 1;  // le dernier : munitions de secours
  bool present(int n) const { return emplacements_[n].present; }
  TypeBonus type(int n) const { return emplacements_[n].type; }
  float x(int n) const { return emplacements_[n].x; }
  float y(int n) const { return emplacements_[n].y; }

 private:
  struct Emplacement {
    float x, y, attente;  // attente : secondes avant de réapparaître
    TypeBonus type;
    int8_t place;  // dans Arene::bonus ; garde la dernière quand il est pris
    bool present;
  };
  uint32_t hasard(uint32_t n);
  bool apparaitre(Emplacement& e, TypeBonus type, const Duel& duel);
  TypeBonus tirerType();
  bool munitionsPresentes() const;

  Emplacement emplacements_[EMPLACEMENTS] = {};
  TypeBonus pris_[2] = {TypeBonus::NB, TypeBonus::NB};
  uint32_t alea_ = 1;
};

// Bulle du bouclier autour d'une voiture centrée en (cx, cy) dans l'image
void dessinerBouclier(uint16_t* image, int largeur, int hauteur, int cx, int cy, float temps);

}  // namespace arenecombat
