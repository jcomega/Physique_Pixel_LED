#pragma once
// Dessin de la LED de l'assistant (jeu ASSISTANT) dans l'image 128 x 128 RGB565 d'une Toile : fond de
// circuit imprimé animé et LED à visage, au-dessus de la bande de texte (y 107 à 127, laissée noire).
// Formes, couleurs et mouvements du prototype validé le 2026-12-21 (page HTML sur le Mac).
#include <cstdint>

#include "toile.h"

namespace assistant {

enum class Humeur : uint8_t { Attente, Ecoute, Transcrit, Reflechit, Parle, Triste };

class DessinLed {
 public:
  void preparer();  // pistes du circuit (toujours les mêmes)
  // t : secondes depuis l'ouverture ; dt : durée de l'image (s) ; bouche : 0 à 3 ; micros : 0 à 1 (ondes)
  void dessiner(noyau::Toile& toile, Humeur humeur, float t, float dt, uint8_t bouche, float micros);

 private:
  static constexpr int NB_PISTES = 18, POINTS_MAX = 40;
  struct Piste {
    int16_t x[POINTS_MAX], y[POINTS_MAX];
    uint8_t n = 0;
    float pos = 0;  // impulsion qui avance le long de la piste
  };

  void rect(float x, float y, float l, float h, uint16_t couleur);
  void ovale(float cx, float cy, float rx, float ry, uint16_t couleur);
  void fond(Humeur humeur, float dt, uint8_t bouche);
  void led(Humeur humeur, float t, uint8_t bouche, float micros);

  Piste pistes_[NB_PISTES];
  uint16_t* image_ = nullptr;
};

}  // namespace assistant
