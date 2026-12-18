#pragma once
// Menu de démarrage : un jeu à la fois, en grand (icône 32 x 32 agrandie x 2 et nom).
// ◀ ▶ (ou ▲ ▼) changent de jeu, Valider le lance ; tous les joueurs commandent.
// Nom et icône lus sur la SD : /jeux/<id>/jeu.ini (nom=…, icone=…, par défaut icone.raw) ;
// sans SD ou sans fichier : nom du registre et carré coloré avec l'initiale.
// Le dernier jeu lancé est gardé dans la mémoire NVS et présélectionné.
#include <Arduino.h>

#include "jeu.h"
#include "raw.h"

namespace noyau {

class Menu {
 public:
  static constexpr size_t MAX_JEUX = 16;

  // À chaque retour au menu, arène vidée juste avant (noms et icônes y sont chargés)
  void preparer(const DescriptionJeu* jeux, size_t nombre, Stockage& stockage, Arene& arene, Reseau& reseau);

  // Retourne l'indice du jeu à lancer (Valider), sinon -1
  int evenement(const Evenement& evenement);

  void dessiner(Ecran& ecran);

  const char* nom(size_t indice) const { return indice < nombre_ ? noms_[indice] : ""; }
  void memoriser(size_t indice);  // dernier jeu lancé -> NVS

 private:
  void annoncer();  // nom du jeu sélectionné vers les téléphones

  const DescriptionJeu* jeux_ = nullptr;
  size_t nombre_ = 0;
  size_t selection_ = 0;
  char noms_[MAX_JEUX][24] = {};
  formats::ImageRaw icones_[MAX_JEUX];
  Reseau* reseau_ = nullptr;
};

}  // namespace noyau
