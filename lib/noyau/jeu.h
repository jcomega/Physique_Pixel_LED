#pragma once
// Interface commune des jeux (PLAN § 1). Le programme principal enchaîne :
//   menu -> arène vidée -> fabrique du jeu -> init() -> [evenement() / actualiser() /
//   dessiner()] à chaque image -> fin() -> destructeur -> arène vidée -> menu.
// Le jeu est construit DANS l'arène (pas d'allocation ailleurs) ; tout ce qu'il charge au
// démarrage (sons, niveaux, images) y va aussi et disparaît à la sortie.
// Pendant le jeu, les chemins relatifs de la SD partent de /jeux/<id>/.
// Retour au menu : bouton « Menu » des téléphones (géré par le programme principal, le jeu
// n'a rien à faire) ou quitter() quand le jeu se termine de lui-même.
#include <Arduino.h>

#include <new>

#include "arene.h"
#include "audio.h"
#include "ecran.h"
#include "entrees.h"
#include "reglages.h"
#include "reseau.h"
#include "stockage.h"

namespace noyau {

// Fourni par le noyau, valable pendant tout le jeu
struct Contexte {
  Ecran* ecran;
  Entrees* entrees;  // inclinaison() ; les événements arrivent par Jeu::evenement()
  Audio* audio;
  Stockage* stockage;
  Arene* arene;
  Reseau* reseau;    // texte(), texteTous(), deTous(), connecte()
  reglages::Reglages* reglages;  // réglages généraux (sensibilite() pour les billes…)
};

class Jeu {
 public:
  virtual ~Jeu() = default;

  virtual void init(Contexte& contexte) = 0;          // charge ce qu'il faut (SD -> arène)
  virtual void evenement(const Evenement& evenement) { (void)evenement; }  // téléphones, bouton, secousse
  virtual void actualiser(uint32_t dtMs) { (void)dtMs; }  // logique, une fois par image
  virtual void dessiner() = 0;  // l'écran est déjà effacé (sauf pleinEcran()) ; sans allocation
  virtual void fin() {}         // couper le son…
  // true : le jeu redessine tout l'écran à chaque image (Ecran::envoyerImage()) ; le programme
  // principal n'efface alors pas l'écran avant dessiner() (gain de quelques ms)
  virtual bool pleinEcran() const { return false; }

  bool veutQuitter() const { return quitter_; }

 protected:
  void quitter() { quitter_ = true; }  // retour au menu après cette image

 private:
  bool quitter_ = false;
};

// Une ligne du registre des jeux (src/jeux/registre.cpp)
using FabriqueJeu = Jeu* (*)(Arene& arene);
struct DescriptionJeu {
  const char* id;   // nom du dossier sur la SD : /jeux/<id>/ (jeu.ini, icone.raw…)
  const char* nom;  // nom affiché si jeu.ini est absent
  FabriqueJeu fabriquer;
};

// Fabrique d'un jeu : construit T dans l'arène (nullptr si l'arène est pleine)
template <typename T>
Jeu* fabriquer(Arene& arene) {
  void* place = arene.allouer(sizeof(T), alignof(T));
  return place ? new (place) T() : nullptr;
}

}  // namespace noyau
