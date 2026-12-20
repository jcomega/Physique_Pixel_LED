#pragma once
// Jeu « Plateau » : course de vrais pions translucides sur une carte envahie par la lave (règles et
// carte dans lib/plateau). Grille en plastique transparent de 14 x 14 cases posée sur l'écran.
//   1. Écran d'attente : les joueurs se connectent, Valider.
//   2. Nouvelle carte au hasard ; pions sur la case blanche. Chacun son tour (joueurs connectés au
//      début, J1 -> J4) : le bord de l'écran clignote à sa couleur et sa case respire, il lance le
//      dé (dé ou Valider), le bord reste allumé et la case d'arrivée clignote (sa couleur / blanc), il y pose son pion puis Valider. Case bonus (violette) : il relance.
//      La case de chaque joueur reste toujours visible (à sa couleur, entourée de blanc).
//   3. Quand tous ont joué, la lave avance (Carte::tourDeLave()).
//   4. Le premier qui atteint ou dépasse la case dorée gagne ; Valider = nouvelle carte.
// Sans téléphone ni télécommande : un seul joueur, BOOT lance le dé puis confirme.
#include "dessin_carte.h"
#include "jeu.h"
#include "toile.h"

class JeuPlateau : public noyau::Jeu {
 public:
  JeuPlateau() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Etat : uint8_t { Attente, Lancer, Deplacer, Gagne };

  void nouvellePartie();
  void commencerTour(bool bonus = false);
  void passerA(int suivant);  // la lave avance si tous les joueurs ont joué
  void lancerDe();
  void confirmerPion();
  void centrer(int16_t y, const char* texte, uint16_t couleur);
  uint8_t joueurDuTour() const { return participants_[tour_]; }

  noyau::Contexte* c_ = nullptr;
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;  // 128 x 128, dans l'arène
  Etat etat_ = Etat::Attente;
  plateau::Carte carte_;

  uint8_t participants_[noyau::Reseau::MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  int positions_[noyau::Reseau::MAX_JOUEURS] = {};         // case du chemin de chaque participant
  int nbParticipants_ = 0, tour_ = 0;
  int valeurDe_ = 0, cible_ = 0;
  uint32_t debutEtat_ = 0;  // millis()

  noyau::Son sonVictoire_, sonDe_, sonPion_, sonBonus_;
};
