#pragma once
// Court-Circuit : petit robot joueur, pour essayer le jeu sans personne (tests, aperçus). Il pose
// chaque pièce là où elle prolonge le mieux une suite de sa couleur (bugs de préférence).
#include "partie.h"

namespace courtcircuit {

class Robot {
 public:
  // À appeler à chaque image ; joue une action toutes les `periode` secondes
  void jouer(Partie& partie, float dt, float periode = 0.12f);

 private:
  void choisir(const Partie& partie);
  uint32_t piece_ = 0;  // numéro de la pièce déjà réfléchie
  int colonne_ = 0, orientation_ = 0;
  int essais_ = 0;
  float temps_ = 0;
};

}  // namespace courtcircuit
