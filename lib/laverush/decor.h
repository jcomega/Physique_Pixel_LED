#pragma once
// LAVE RUSH : obstacles du monde autour du joueur, pour les tanks et les obus (C++ pur, sans
// allocation). Le décor d'une case du monde est long à calculer (~5 ms sur l'ESP32) : on garde les
// 5 x 5 cases autour du joueur, complétées d'une case au plus par image.
#include "lave.h"

namespace laverush {

constexpr float RAYON_TANK = 4.5f;  // px : la collision d'un tank est un disque

class Decor {
 public:
  static constexpr int RAYON = 2;  // cases autour de celle du joueur

  void commencer(const pixelroad::Monde& monde, float x, float y);  // calcule les 3 x 3 cases proches
  void suivre(float x, float y);  // une image : au plus une nouvelle case, les plus proches d'abord

  bool connu(float x, float y) const;  // décor de cet endroit déjà calculé (avec la place d'un tank)
  // Un tank tient en (x, y) : ni eau, ni objet (sauf ceux que la lave a brûlés). roule : un tank qui roule
  // là écrase les cactus et les arbres (ils ne le gênent pas) ; sinon (place d'une caisse, d'un ennemi...) un cactus
  // ou un arbre debout gêne
  bool libre(float x, float y, const Lave& lave, bool roule = false);
  // Obus arrêté en (x, y) (l'eau le laisse passer, un cactus ou un arbre écrasé aussi ; décor inconnu : rien)
  bool arreteObus(float x, float y, const Lave& lave) const;
  // Obstacles qu'un tank qui roule écrase (les buissons aussi, mais ils ne gênent jamais)
  static bool ecrasable(pixelroad::TypeObjet t) {
    return t == pixelroad::TypeObjet::CACTUS || t == pixelroad::TypeObjet::ARBRE || t == pixelroad::TypeObjet::SAPIN;
  }
  // Un tank en (x, y) écrase les cactus, les arbres et les buissons debout qu'il touche : ecrase(cx, cy, type) pour chacun
  template <class Ecrase>
  void ecraser(float x, float y, Ecrase ecrase) {
    const float m = RAYON_TANK + 4;  // un arbre fait 3,5 px de rayon
    for (int32_t j = caseMonde(y - m); j <= caseMonde(y + m); j++)
      for (int32_t i = caseMonde(x - m); i <= caseMonde(x + m); i++) {
        const CaseDecor* c = trouver(i, j);
        if (!c) continue;
        for (int k = 0; k < c->nb; k++) {
          const pixelroad::Objet& o = c->objets[k];
          if ((o.type != pixelroad::TypeObjet::BUISSON && !ecrasable(o.type)) || estEcrase(o.x, o.y)) continue;
          const float dx = x - o.x, dy = y - o.y, r = RAYON_TANK + o.demiL;
          if (dx * dx + dy * dy >= r * r) continue;
          ecrasesX_[prochainEcrase_] = o.x;
          ecrasesY_[prochainEcrase_] = o.y;
          prochainEcrase_ = (prochainEcrase_ + 1) % MAX_ECRASES;
          if (nbEcrases_ < MAX_ECRASES) nbEcrases_++;
          ecrase(o.x, o.y, o.type);
        }
      }
  }
  // Maisons, fermes et immeubles : TIRS_MAISON tirs en font des ruines, qu'on traverse (tanks et obus), comme AVENTURE
  static constexpr int TIRS_MAISON = 2, MAX_RUINES = 96, MAX_ABIMEES = 32, MAX_CHUTES = 8;
  static bool batiment(pixelroad::TypeObjet t) {
    return t == pixelroad::TypeObjet::MAISON || t == pixelroad::TypeObjet::FERME || t == pixelroad::TypeObjet::IMMEUBLE;
  }
  int toucherMaison(float x, float y, int tirs);  // obus en (x, y) : 0 rien, 1 abîmée, 2 elle s'écroule
  int demolir(float x, float y, float rayon);     // explosion : celles à moins de rayon px s'écroulent
  bool estRuine(float x, float y) const;          // la maison de centre (x, y)
  void reconstruire();                             // nouveau tour
  // Maisons écroulées depuis viderChutes() : chute(objet) pour chacune
  template <class Chute>
  void chutes(Chute chute) const {
    for (int k = 0; k < nbChutes_; k++) chute(chutes_[k]);
  }
  void viderChutes() { nbChutes_ = 0; }
  bool estEcrase(float x, float y) const;  // l'objet de centre (x, y) est écrasé
  static constexpr int MAX_ECRASES = 192;  // les plus anciens se relèvent (bien loin, en principe)

 private:
  struct CaseDecor {
    int32_t i = 0, j = 0;
    bool valide = false;
    int nb = 0;
    pixelroad::Objet objets[pixelroad::MAX_OBJETS];
  };
  static constexpr int NB = (2 * RAYON + 1) * (2 * RAYON + 1);
  static int32_t caseMonde(float v);
  const CaseDecor* trouver(int32_t i, int32_t j) const;
  const CaseDecor& exiger(int32_t i, int32_t j);
  void ecrouler(const pixelroad::Objet& o);

  const pixelroad::Monde* monde_ = nullptr;
  int32_t ci_ = 0, cj_ = 0;
  CaseDecor cases_[NB];
  float ecrasesX_[MAX_ECRASES] = {}, ecrasesY_[MAX_ECRASES] = {};
  int nbEcrases_ = 0, prochainEcrase_ = 0;
  float ruinesX_[MAX_RUINES] = {}, ruinesY_[MAX_RUINES] = {}, abimeesX_[MAX_ABIMEES] = {}, abimeesY_[MAX_ABIMEES] = {};
  uint8_t tirs_[MAX_ABIMEES] = {};
  int nbRuines_ = 0, prochaineRuine_ = 0, nbAbimees_ = 0, prochaineAbimee_ = 0;
  pixelroad::Objet chutes_[MAX_CHUTES];
  int nbChutes_ = 0;
};

}  // namespace laverush
