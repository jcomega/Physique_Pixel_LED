#pragma once
// LAVE RUSH : un tour de survie en tank (C++ pur, sans allocation, testé en native).
//   ATTENTE : tank au départ ; la lave commence à la première commande.
//   COURSE  : pas de chrono, on survit. Dans la lave : un point de vie tout de suite, puis un
//             toutes les BRULURE_S, et le tank avance moins vite. Plus de vie = fini.
//             Armes, ennemis, cœurs à ramasser : combat.h ; un obus ou une mine ennemis = une vie,
//             puis intouchable INTOUCHABLE_S (pas contre la lave).
//   FINI    : score = secondes de survie + POINTS_ENNEMI par ennemi détruit (+ points des caisses).
// Le tank pivote sur place et sa collision est un disque : tourner ne le bloque jamais. Il glisse le
// long de l'eau et du décor. Hors route, il ralentit peu. Un objet pris par la lave a brûlé : on passe.
// Les tanks (joueur et ennemis) roulent sur les cactus et les écrasent : un obus passe alors dessus.
#include "combat.h"
#include "decor.h"
#include "lave.h"
#include "voiture.h"

namespace laverush {

constexpr float BRULURE_S = 0.9f;
constexpr float INTOUCHABLE_S = 2.5f;
constexpr int POINTS_ENNEMI = 10;
constexpr float ROTATION_TANK = 2.8f;      // rad/s
constexpr float ACCELERATION_TANK = 110;   // px/s²
constexpr float RECUL_TANK = 0.6f;         // vitesse en marche arrière
constexpr float LAVE_RALENTIT = 0.6f;
// Dépannage (tank coincé) : remis ailleurs, sur une route proche
constexpr float DEPANNAGE_APRES_CONTACT_S = 3, DEPANNAGE_PRES_DU_CHOC = 12;  // accepté comme dans Pixel Road
constexpr float DELAI_DEPANNAGE_S = 3;                      // entre deux
constexpr float DEPANNAGE_MIN = 24, DEPANNAGE_MAX = 112;    // px : distance du nouvel endroit...
constexpr float DEPANNAGE_LOIN = 200;                       // ... ou jusque-là si la lave est partout
constexpr float DEPANNAGE_REPETE_S = 10;  // redemandé avant ce délai : plus loin...
constexpr float ECART_DEPANNAGES = 32;    // ... du point précédent, d'autant de px à chaque fois...
constexpr float ECART_DEPANNAGES_MAX = 64;  // ... au plus
constexpr int MARGE_LAVE_DEPANNAGE = 2;                     // cases sans lave autour

float vitesseTank(pixelroad::Sol sol);  // px/s au plus

enum class Etat : uint8_t { ATTENTE, COURSE, FINI };
enum Evenement : uint8_t { EVT_DEPART = 1, EVT_BRULE = 2, EVT_FIN = 4, EVT_ARBRE = 8 };  // ARBRE : le joueur vient d'en écraser un

class Survie {
 public:
  // Le monde doit rester valable pendant tout le tour
  void commencer(const pixelroad::Monde& monde, uint32_t graineLave);
  void actualiser(float dt, const pixelroad::Commande& commande);

  Etat etat() const { return etat_; }
  const pixelroad::Voiture& tank() const { return tank_; }
  const Lave& lave() const { return lave_; }
  int vies() const { return vies_; }
  float duree() const { return duree_; }
  int score() const { return (int)duree_ + POINTS_ENNEMI * combat_.detruits() + combat_.points(); }
  const Combat& combat() const { return combat_; }
  bool tirer();  // false : pas en course, plus d'obus ou trop tôt
  bool poserMine();
  // Coincé (arrêté par le décor, l'eau ou un ennemi il y a peu, ou resté à cet endroit) : remet le tank sur la
  // route libre la plus proche à DEPANNAGE_MIN px au moins, loin de la lave et des ennemis. false : refusé
  bool depanner();
  bool clignote() const {  // vient de perdre une vie ou d'être remis sur la route
    return depuisCoup_ < INTOUCHABLE_S || depuisBrulure_ < 0.5f || depuisDepannage_ < 1;
  }
  bool dansLaLave() const { return dansLaLave_; }
  pixelroad::Sol sol() const { return sol_; }
  uint8_t evenements() const { return evenements_; }

  bool libre(float x, float y) { return decor_.libre(x, y, lave_); }  // le tank tient en (x, y)
  // Cactus, arbres et buissons écrasés pendant le dernier actualiser() : ecrase(x, y, type) pour chacun (son centre)
  template <class Ecrase>
  void ecrases(Ecrase ecrase) const {
    for (int k = 0; k < nbEcrases_; k++) ecrase(ecrasesX_[k], ecrasesY_[k], ecrasesType_[k]);
  }
  // Maisons écroulées depuis viderChutes() (à repeindre en ruines)
  template <class Chute>
  void chutes(Chute chute) const {
    decor_.chutes(chute);
  }
  void viderChutes() { decor_.viderChutes(); }
  // Tests
  Decor& decorModifiable() { return decor_; }
  void placer(float x, float y, float angle);
  Lave& laveModifiable() { return lave_; }
  Combat& combatModifiable() { return combat_; }

 private:
  void perdreVie();
  bool ecraser(float x, float y);  // true : un arbre vient de tomber
  bool sur(float x, float y, int marge);  // libre, à plus de marge cases de la lave, loin des ennemis
  void pas(const pixelroad::Commande& c);

  const pixelroad::Monde* monde_ = nullptr;
  Etat etat_ = Etat::ATTENTE;
  pixelroad::Voiture tank_;
  float vitesse_ = 0;  // dans la direction du tank
  pixelroad::Sol sol_ = pixelroad::Sol::ROUTE;
  Lave lave_;
  Decor decor_;
  Combat combat_;
  int vies_ = VIES;
  float duree_ = 0, reste_ = 0, depuisBrulure_ = 100, depuisCoup_ = 100;
  float xContact_ = 0, yContact_ = 0, depuisContact_ = 0, depuisDepannage_ = 100;
  float xDepannage_ = 0, yDepannage_ = 0;
  int depannages_ = 0;  // de suite
  bool contactConnu_ = false;
  bool dansLaLave_ = false;
  uint8_t evenements_ = 0;
  static constexpr int MAX_ECRASES_IMAGE = 8;
  float ecrasesX_[MAX_ECRASES_IMAGE] = {}, ecrasesY_[MAX_ECRASES_IMAGE] = {};
  pixelroad::TypeObjet ecrasesType_[MAX_ECRASES_IMAGE] = {};
  float ralenti_ = 0;  // s : un arbre vient de tomber sous le tank du joueur
  int nbEcrases_ = 0;
};

}  // namespace laverush
