#pragma once
// Arène Combat : les 2 voitures dans l'arène (C++ pur, sans allocation, testé en native).
// Conduite de Pixel Road (conduire() à pas fixe, adhérence selon le sol ; la piste roule comme la
// terre). Les voitures glissent le long des murs, de l'eau et des objets (comme dans Pixel Road),
// pivotent sur place si elles sont bloquées, et rebondissent l'une sur l'autre (la vitesse le
// long du choc se partage).
// Éperonnage : la voiture percutée assez vite est signalée (eperonnees()) ; celle qui fonce n'a
// rien, et dans un choc frontal à vitesses proches, personne.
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
constexpr float VITESSE_EPERON = 32;        // px/s : rapprochement minimal (maxi : herbe 28, terre 40, route 62)
constexpr float ECART_EPERON = 8;           // px/s : de plus que l'autre, l'un vers l'autre
constexpr float PIVOT_BLOQUEE = 1.2f;       // rad/s : voiture bloquée qui braque (comme Pixel Road)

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
  bool changementDemande() const;
  // Arène suivante (doit rester valable) : le fuyard à arrivees[0], l'autre à arrivees[1], à l'arrêt
  void changerArene(const Arene& suivante);

  const Voiture& voiture(int k) const { return voitures_[k]; }
  bool cachee(int k) const { return cachees_[k]; }
  int fuyard() const { return fuyard_; }         // -1 : personne n'est sorti
  float attente() const { return attente_; }     // secondes depuis la sortie du fuyard
  uint8_t evenements() const { return evenements_; }
  float vitesseChoc() const { return vitesseChoc_; }  // dernier actualiser() : rapprochement du choc (px/s)
  uint8_t eperonnees() const { return eperonnees_; }  // dernier actualiser() : bit k = voiture k percutée
  const Arene& arene() const { return *arene_; }

  // Tests : voiture k à l'arrêt en (x, y, angle)
  void placer(int k, float x, float y, float angle);
  void lancer(int k, float vx, float vy) { voitures_[k].vx = vx, voitures_[k].vy = vy; }
  // La voiture k posée en (x, y, angle) toucherait-elle le décor (mur, eau, objet, barrière) ?
  bool contreDecor(float x, float y, float angle) const;
  // Les voitures en (x1, y1, a1) et (x2, y2, a2) se chevauchent-elles ?
  static bool chevauchent(float x1, float y1, float a1, float x2, float y2, float a2);

 private:
  void pas(const Commande commandes[2]);
  void pasVoiture(int k, const Commande& c);
  bool contreAutre(int k, float x, float y, float angle) const;

  const Monde* monde_ = nullptr;
  const Arene* arene_ = nullptr;
  Voiture voitures_[2];
  bool cachees_[2] = {};
  int fuyard_ = -1;
  float attente_ = 0, reste_ = 0, vitesseChoc_ = 0;
  uint8_t evenements_ = 0, eperonnees_ = 0;
};

}  // namespace arenecombat
