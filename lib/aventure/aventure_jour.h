#pragma once
// AVENTURE : cycle du jour et de la nuit (C++ pur, sans allocation, testé en native).
// JOUR_S de jour, FONDU_S de tombée du jour, NUIT_S de nuit, FONDU_S de lever du jour, et ainsi de suite. Les couleurs de
// nuit sont celles de Pixel Road (enNuit()), mais appliquées à l'image entière à chaque image : le dégradé est progressif
// et rien n'est repeint dans les tuiles.
#include <cstdint>

namespace aventure {

constexpr float JOUR_S = 120, NUIT_S = 120, FONDU_S = 30;

float partDeNuit(float t);  // t : s depuis le début ; 0 = plein jour, 1 = pleine nuit

class Obscurite {
 public:
  Obscurite() { regler(0); }  // tables prêtes dès le premier jour
  void regler(float nuit);  // 0 à 1 ; tables recalculées seulement si elle change (64 niveaux)
  bool jour() const { return niveau_ == 0; }
  uint16_t vu(uint16_t c) const { return rouge_[c >> 11] | vert_[(c >> 5) & 63] | bleu_[c & 31]; }
  void appliquer(uint16_t* pixels, int n) const;

 private:
  int niveau_ = -1;
  uint16_t rouge_[32], vert_[64], bleu_[32];
};

// Lumière ronde un peu chaude centrée en (x, y) (px de l'image) : éclaircit ce qui est déjà dessiné ; force 0 à 1
void eclairerHalo(uint16_t* image, int largeur, int hauteur, int x, int y, int rayon, float force);

}  // namespace aventure
