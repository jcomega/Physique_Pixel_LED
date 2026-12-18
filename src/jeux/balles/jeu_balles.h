#pragma once
// Jeu d'essai « Balles » (étape 6 : valider le cycle menu -> jeu -> menu).
// Des balles roulent selon l'inclinaison de la table et rebondissent sur les bords.
//   - Valider : ajoute une balle (24 au plus) ;
//   - dé : remet 5 balles ;
//   - secousse : donne un coup à toutes les balles.
#include "calculs.h"
#include "jeu.h"

class JeuBalles : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  static constexpr int MAX_BALLES = 24;
  static constexpr int BALLES_DEPART = 5;

  void ajouterBalle();
  void annoncer();

  noyau::Contexte* c_ = nullptr;
  calculs::Balle balles_[MAX_BALLES];
  uint16_t couleurs_[MAX_BALLES];
  int nombre_ = 0;
  uint16_t cadre_ = 0;
  noyau::Son sonBord_;
  uint32_t dernierSon_ = 0;
};
