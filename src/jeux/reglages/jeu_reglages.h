#pragma once
// Écran « Réglages » (étape 9), rangé dans le menu comme un jeu.
//   ▲ ▼ : choisir la ligne ; ◀ ▶ : changer la valeur (effet immédiat) ;
//   Valider sur « Recalibrer » : nouvelle position à plat.
//   Luminosité : l'écran change tout de suite ; Volume : le laser des flèches fait entendre le niveau ;
//   Secousse : « SECOUSSE ! » s'affiche quand une secousse est détectée, pour essayer le seuil.
// Les réglages sont enregistrés dans la NVS en quittant (« ⌂ Retour au menu »).
#include "jeu.h"

class JeuReglages : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t) override {}
  void dessiner() override;
  void fin() override;

 private:
  static constexpr int NB_LIGNES = reglages::NB_CHAMPS + 1;  // + « Recalibrer »
  static constexpr int LIGNE_RECALIBRER = reglages::NB_CHAMPS;

  void annoncer();  // ligne choisie et valeur vers les téléphones
  void appliquer(reglages::Champ champ);

  noyau::Contexte* c_ = nullptr;
  int ligne_ = 0;
  bool modifie_ = false;
  uint32_t finSecousse_ = 0;
  noyau::Son sonFleche_;
  uint16_t blanc_ = 0, gris_ = 0, jaune_ = 0, barre_ = 0, rouge_ = 0;
};
