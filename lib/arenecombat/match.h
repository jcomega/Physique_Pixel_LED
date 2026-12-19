#pragma once
// Arène Combat : points de vie, manches et score (C++ pur, sans allocation, testé en native).
// VIES_MAX points par manche ; une voiture touchée est intouchable pendant DUREE_INTOUCHABLE_S ;
// un bouclier arrête un coup ; à 0, l'adversaire gagne la manche ; le premier à MANCHES_POUR_GAGNER gagne le match.
#include <cstdint>

namespace arenecombat {

constexpr int VIES_MAX = 3;
constexpr int MANCHES_POUR_GAGNER = 3;
constexpr float DUREE_INTOUCHABLE_S = 4;
constexpr float DUREE_BOUCLIER_S = 10;  // ou jusqu'au premier coup
constexpr float FIN_BOUCLIER_S = 3;     // la bulle clignote pendant les dernières secondes

class Match {
 public:
  void commencer();       // nouveau match : score à zéro, première manche
  void nouvelleManche();  // vie pleine
  void actualiser(float dt);
  // La voiture k (0 ou 1) est touchée ; false si elle ne perd rien : intouchable, manche finie, ou
  // bouclier (perdu)
  bool toucher(int k);
  // Bonus : une vie de plus (VIES_MAX au plus), bouclier pendant DUREE_BOUCLIER_S, perdu au
  // premier coup (en reprendre un remet la durée au départ)
  void reparer(int k);
  void proteger(int k) { boucliers_[k] = DUREE_BOUCLIER_S; }

  int vies(int k) const { return vies_[k]; }
  int manches(int k) const { return manches_[k]; }
  bool bouclier(int k) const { return boucliers_[k] > 0; }
  bool bouclierFaiblit(int k) const { return bouclier(k) && boucliers_[k] <= FIN_BOUCLIER_S; }
  bool intouchable(int k) const { return repit_[k] > 0; }
  int gagnantManche() const { return vies_[0] == 0 ? 1 : vies_[1] == 0 ? 0 : -1; }  // -1 : en cours
  int gagnantMatch() const;                                                         // -1 : en cours

 private:
  int vies_[2] = {VIES_MAX, VIES_MAX};
  int manches_[2] = {};
  float repit_[2] = {};
  float boucliers_[2] = {};  // secondes restantes
};

// Vies (carrés) et manches gagnées (points jaunes) des deux joueurs dans les coins du haut d'une
// image (largeur x hauteur) : joueur 0 à gauche, 1 à droite
void dessinerScore(const Match& match, const uint16_t couleurs[2], uint16_t* image, int largeur, int hauteur);

}  // namespace arenecombat
