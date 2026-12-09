#pragma once
// Jeu temporaire « Fluidite » (préparation du jeu Aventure) : mesure le rafraîchissement de
// tout l'écran. Un paysage de 256 x 256 px (herbe, routes, lac, maisons, arbres), préparé une
// fois dans l'arène, défile en plein écran selon l'inclinaison de la table (jusqu'à 70 px/s,
// comme la voiture de Pixel Road) ; il se répète à l'infini.
// Chaque image : copie de la vue dans une image 128 x 128 (préparation), puis envoi à l'écran,
// au choix pixel par pixel (ancienne méthode, « PIX ») ou ligne par ligne (Ecran::envoyerImage(),
// « LIG », au départ) ; bouton Valider des téléphones : changer de méthode. Pas d'effacement de
// l'écran (pleinEcran()). Images/s et temps affichés dans un coin et sur le port série toutes
// les 2 s. À retirer quand le choix de la méthode d'affichage est fait.
#include "jeu.h"

class JeuFluidite : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  bool pleinEcran() const override { return true; }

 private:
  static constexpr int MONDE = 256;  // côté du paysage (puissance de 2 : répétition par masque)
  static constexpr int VUE = 128;    // côté de l'écran

  void preparerMonde();

  noyau::Contexte* c_ = nullptr;
  uint16_t* monde_ = nullptr;  // MONDE x MONDE, RGB565, dans l'arène
  uint16_t* image_ = nullptr;  // VUE x VUE, image de l'écran, dans l'arène
  float cx_ = 0, cy_ = 0;      // coin haut gauche de la vue dans le paysage (px)
  bool parLigne_ = true;       // méthode d'envoi : ligne par ligne (true) ou pixel par pixel

  // Mesures (moyennes sur 2 s)
  uint32_t debutMesure_ = 0, nbImages_ = 0, tPrep_ = 0, tEnvoi_ = 0;
  float ips_ = 0, prepMs_ = 0, envoiMs_ = 0;
};
