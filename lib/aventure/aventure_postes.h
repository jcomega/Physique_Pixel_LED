#pragma once
// AVENTURE : postes de contrôle (C++ pur, sans allocation, testé en native).
// Une barrière en travers d'une grande route, là où elle passe d'une région à une autre, et un tank immobile à côté
// (Combat : sentinelle). Placés à partir du monde seul (même graine = mêmes postes), les plus proches de la base
// d'abord, à ENTRE_POSTES px au moins les uns des autres, loin de la base et des cristaux, jamais sur un pont.
// Passer : détruire le tank (la barrière s'ouvre), détruire la barrière (le tank se met alors à poursuivre le joueur)
// ou contourner. Un poste ouvert le reste jusqu'à la fin de la partie ; ce n'est pas sauvegardé.
#include "aventure_lieux.h"

namespace aventure {

constexpr int MAX_POSTES = 64;
constexpr float ENTRE_POSTES = 400, POSTE_LOIN_BASE = 200, POSTE_LOIN_CRISTAL = 300;  // px au moins
constexpr float POSTE_ACTIF = 130, POSTE_OUBLIE = 170;  // px : le poste apparaît (hors de l'écran), disparaît
constexpr int VIES_BARRIERE = 2;                        // obus
constexpr float BARRIERE_DEMI_L = 9, BARRIERE_DEMI_E = 2;  // px : en travers de la route, épaisseur
constexpr float ECART_SENTINELLE = 14.5f;                  // px : du milieu de la route au tank

struct Poste {
  float x = 0, y = 0;    // milieu de la barrière
  float tx = 0, ty = 0;  // le tank
  bool horizontale = true;  // la route ; la barrière est en travers
  bool ouvert = false;
  float demiL() const { return horizontale ? BARRIERE_DEMI_E : BARRIERE_DEMI_L; }
  float demiH() const { return horizontale ? BARRIERE_DEMI_L : BARRIERE_DEMI_E; }
  bool memeCote(float ax, float ay, float bx, float by) const {
    return horizontale ? (ax < x) == (bx < x) : (ay < y) == (by < y);
  }
};

class Postes {
 public:
  void vider();  // rien de commencé
  bool commence() const { return monde_ != nullptr; }
  // Le monde doit rester valable pendant la recherche
  void commencer(const pixelroad::Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux);
  // Postes déjà placés (gardés avec la sauvegarde), tous refermés : plus rien à chercher
  void reprendre(const pixelroad::Monde& monde, const Poste* postes, int nb);
  bool avancer();  // un petit bout de la recherche ; false : finie
  int nb() const { return nb_; }
  const Poste& poste(int k) const { return postes_[k]; }
  int proche(float x, float y, float rayon) const;  // fermé, le plus proche ; -1 : aucun
  void ouvrir(int k) { postes_[k].ouvert = true; }
  // Barrières rouges et blanches (ouvertes : il ne reste que les deux poteaux), l'image étant au point (ox, oy) du monde
  void dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;

 private:
  void examiner(int32_t i, int32_t j, pixelroad::Axe axe);
  bool placer(const pixelroad::Route& r, float u);

  const pixelroad::Monde* monde_ = nullptr;
  float xBase_ = 0, yBase_ = 0;
  const Lieu* lieux_ = nullptr;
  int nbLieux_ = 0, nb_ = 0;
  int32_t anneau_ = 0, rang_ = 0;  // cases autour de la base, comme RechercheLieu
  Poste postes_[MAX_POSTES];
};

}  // namespace aventure
