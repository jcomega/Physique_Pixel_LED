#pragma once
// Arène Combat : points de vie, manches et score (C++ pur, sans allocation, testé en native).
// VIES_MAX points par manche ; une voiture touchée est intouchable pendant DUREE_INTOUCHABLE_S ;
// à 0, l'adversaire gagne la manche ; le premier à MANCHES_POUR_GAGNER gagne le match.
#include <cstdint>

namespace arenecombat {

constexpr int VIES_MAX = 3;
constexpr int MANCHES_POUR_GAGNER = 3;
constexpr float DUREE_INTOUCHABLE_S = 4;

class Match {
 public:
  void commencer();       // nouveau match : score à zéro, première manche
  void nouvelleManche();  // vie pleine
  void actualiser(float dt);
  // La voiture k (0 ou 1) est touchée ; false si elle est intouchable ou si la manche est finie
  bool toucher(int k);

  int vies(int k) const { return vies_[k]; }
  int manches(int k) const { return manches_[k]; }
  bool intouchable(int k) const { return repit_[k] > 0; }
  int gagnantManche() const { return vies_[0] == 0 ? 1 : vies_[1] == 0 ? 0 : -1; }  // -1 : en cours
  int gagnantMatch() const;                                                         // -1 : en cours

 private:
  int vies_[2] = {VIES_MAX, VIES_MAX};
  int manches_[2] = {};
  float repit_[2] = {};
};

// Vies (carrés) et manches gagnées (points jaunes) des deux joueurs dans les coins du haut d'une
// image (largeur x hauteur) : joueur 0 à gauche, 1 à droite
void dessinerScore(const Match& match, const uint16_t couleurs[2], uint16_t* image, int largeur, int hauteur);

}  // namespace arenecombat
