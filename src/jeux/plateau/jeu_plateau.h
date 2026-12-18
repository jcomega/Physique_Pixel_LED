#pragma once
// Jeu « Plateau » (étape 7) : démonstration des jeux de plateau avec de vrais pions.
//   1. Choix de la taille des cases (8, 9 ou 10 px -> 16, 14 ou 12 cases) : ◀ ▶ puis Valider.
//   2. Parcours en serpentin du coin bas gauche (vert) à la dernière case (or).
//   3. Chacun son tour (téléphones connectés au début, J1 -> J4 ; grille à la couleur du
//      joueur) : il lance le dé sur son téléphone, la case d'arrivée clignote, il y pose
//      son pion puis Valider.
//   4. Le premier qui atteint ou dépasse la dernière case gagne ; Valider = nouvelle
//      partie, dé = rechoisir la taille.
// Sans téléphone : un seul joueur, BOOT lance le dé puis confirme.
#include "jeu.h"
#include "plateau.h"

class JeuPlateau : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  enum class Etat : uint8_t { ChoixTaille, Lancer, Deplacer, Gagne };

  void annoncerTaille();
  void nouvellePartie();
  void commencerTour();
  void lancerDe();
  void confirmerPion();
  uint8_t joueurDuTour() const { return participants_[tour_]; }
  uint16_t couleurJoueur(uint8_t joueur) const;

  noyau::Contexte* c_ = nullptr;
  Etat etat_ = Etat::ChoixTaille;
  int indiceTaille_ = 1;  // 0 = 8 px, 1 = 9 px, 2 = 10 px
  plateau::Geometrie geometrie_;

  uint8_t participants_[noyau::Reseau::MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  int positions_[noyau::Reseau::MAX_JOUEURS] = {};         // case du parcours de chaque participant
  int nbParticipants_ = 0, tour_ = 0;
  int valeurDe_ = 0, cible_ = 0;

  noyau::Son sonVictoire_, sonFleche_, sonDe_, sonPion_;
  uint16_t depart_ = 0, arrivee_ = 0, blanc_ = 0, gris_ = 0, jaune_ = 0;
};
