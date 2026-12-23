#pragma once
// Arène Combat : les 2 tanks (« voitures » dans le code) dans l'arène (C++ pur, sans allocation, testé en native).
// Le tank pivote sur place ; vitesse, accélération et dérapage comme la conduite de Pixel Road
// (conduire() sans volant, à pas fixe, adhérence selon le sol ; la piste roule comme la terre). S'il ne peut pas
// tourner contre le décor, il s'en écarte de quelques pixels. Les tanks glissent le long des murs, de l'eau et des objets (comme dans Pixel Road),
// pivotent sur place si elles sont bloquées, et rebondissent l'une sur l'autre (la vitesse le
// long du choc se partage).
// Remise sur la route : une voiture bloquée contre le décor repart à l'arrêt à l'endroit dégagé le
// plus proche (depanner()), jamais sur un pont.
// Sortie : la voiture qui franchit la sortie disparaît (cachée, intouchable). Quand l'autre la
// suit, ou DELAI_POURSUITE_S après, le jeu passe à l'arène suivante (changerArene()) : le fuyard
// réapparaît devant l'entrée, le poursuivant juste derrière.
#include <cstdint>

#include "arenes.h"
#include "voiture.h"

namespace arenecombat {

using pixelroad::Commande;
using pixelroad::Voiture;

constexpr float DELAI_POURSUITE_S = 10;     // le poursuivant a 10 s pour suivre le fuyard
constexpr float RESTITUTION_CHOC = 0.6f;    // rebond entre les voitures (0 : collées, 1 : billard)
constexpr float VITESSE_CHOC_MIN = 20;      // px/s : choc plus lent = pas d'événement (on se pousse)
constexpr float DEPANNAGE_APRES_CONTACT_S = 3;  // accepté 3 s après avoir touché le décor...
constexpr float DEPANNAGE_PRES_DU_CHOC = 12;    // ... ou à moins de 12 px de cet endroit
constexpr float DELAI_DEPANNAGE_S = 3;          // entre deux remises sur la route du même joueur
constexpr float MARGE_DEPANNAGE = 5;            // px : place pour tourner autour du point choisi
constexpr float ECART_DEPANNAGE = 16;           // px : loin de l'autre voiture et des mines
// Adhérence d'Arène Combat : les sols hors route ralentissent bien moins que dans Pixel Road
const pixelroad::Adherence& adherenceCombat(pixelroad::Sol sol);

constexpr float RALENTI_ARBRE_S = 0.6f, ARBRE_RALENTIT = 0.3f;  // un arbre écrasé freine, comme dans AVENTURE
constexpr float ROTATION_TANK = 2.8f;       // rad/s (comme AVENTURE)
constexpr float ECART_PIVOT_MAX = 3.5f;     // px : ce dont un tank peut s'écarter du décor pour tourner

// Ce qui s'est passé pendant le dernier actualiser()
constexpr uint8_t EVT_SORTIE = 1;  // une voiture est sortie de l'arène
constexpr uint8_t EVT_CHOC = 2;    // les deux voitures se sont heurtées

class Duel {
 public:
  // Les deux voitures à l'arrêt aux places de départ de l'arène (doivent rester valables)
  void commencer(const Monde& monde, const Arene& arene);
  // Avance de dt secondes (par pas fixes de PAS_S) ; rien pendant un changement d'arène demandé
  void actualiser(float dt, const Commande commandes[2]);

  // Changement d'arène à faire : les deux sont sortis, ou le fuyard attend depuis DELAI_POURSUITE_S
  pixelroad::Sol sol(int k) const { return sols_[k]; }  // sous la voiture k (piste = terre)
  bool changementDemande() const;
  // Remet la voiture k sur la route ; eviter : points à éviter (mines). false : pas bloquée, trop
  // tôt après la précédente, ou aucune place
  bool depanner(int k, const Place* eviter, int nbEviter);
  // Arène suivante (doit rester valable) : le fuyard à arrivees[0], l'autre à arrivees[1], à l'arrêt
  void changerArene(const Arene& suivante);
  void freiner(int k);  // le tank k vient d'écraser un arbre

  const Voiture& voiture(int k) const { return voitures_[k]; }
  bool cachee(int k) const { return cachees_[k]; }
  int fuyard() const { return fuyard_; }         // -1 : personne n'est sorti
  float attente() const { return attente_; }     // secondes depuis la sortie du fuyard
  uint8_t evenements() const { return evenements_; }
  float vitesseChoc() const { return vitesseChoc_; }  // dernier actualiser() : rapprochement du choc (px/s)
  const Arene& arene() const { return *arene_; }

  // Tests : voiture k à l'arrêt en (x, y, angle)
  void placer(int k, float x, float y, float angle);
  // La voiture k posée en (x, y, angle) toucherait-elle le décor (mur, eau, objet, barrière) ?
  bool contreDecor(float x, float y, float angle) const;
  // Les voitures en (x1, y1, a1) et (x2, y2, a2) se chevauchent-elles ?
  static bool chevauchent(float x1, float y1, float a1, float x2, float y2, float a2);

 private:
  void pas(const Commande commandes[2]);
  void pasVoiture(int k, const Commande& c);
  void pivoter(int k, float volant);
  bool contreAutre(int k, float x, float y, float angle) const;

  const Monde* monde_ = nullptr;
  const Arene* arene_ = nullptr;
  Voiture voitures_[2];
  bool cachees_[2] = {};
  int fuyard_ = -1;
  float attente_ = 0, reste_ = 0, vitesseChoc_ = 0;
  // Dernier contact avec le décor (depuis : secondes, < 0 = aucun), attente avant un dépannage
  struct Contact {
    float x = 0, y = 0, depuis = -1;
  };
  Contact contacts_[2];
  pixelroad::Sol sols_[2] = {pixelroad::Sol::ROUTE, pixelroad::Sol::ROUTE};
  float delaiDepannage_[2] = {}, ralenti_[2] = {};
  uint8_t evenements_ = 0;
};

}  // namespace arenecombat
