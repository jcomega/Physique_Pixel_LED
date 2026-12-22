#pragma once
// Pixel Road : police (C++ pur, sans allocation, testé en native), seulement la nuit.
// Des patrouilles (1 après PREMIERE_PATROUILLE_S de course, MAX_POLICE après SECONDE_PATROUILLE_S) apparaissent sur
// une route hors de l'écran et rejoignent le joueur par les routes (elles n'en sortent jamais) :
// plus court chemin en temps sur les nœuds autour du joueur (fenêtre de 2 RAYON_CHEMINS + 1
// nœuds de côté), recalculé toutes les PERIODE_CHEMINS_S sur une carte des routes de la fenêtre
// gardée par la police (le cache du Monde est trop petit : chaque route y était recalculée) et
// remplie au plus BUDGET_ROUTES_POLICE routes par image, les plus proches du joueur d'abord (une
// route coûte ~120 µs sur l'ESP32) ; à chaque nœud, la route qui rapproche
// le plus du joueur (demi-tour permis). Elles vont à ~80 % de la vitesse maximale du joueur et
// traversent le trafic. Une patrouille qui touche le joueur le capture (Tour::capturer() : -5 s),
// puis s'en va pour de bon : demi-tour, elle s'éloigne (au moins REPIT_POLICE_S, sans pouvoir le
// capturer) et disparaît une fois hors de l'écran ; la suivante n'apparaît que DELAI_RETOUR_POLICE_S
// plus tard (plus de patrouilles à chaque fois sinon : 5 captures par minute à l'essai). Trop loin
// (au-delà de POLICE_TROP_LOIN), elle disparaît et réapparaît plus près. Même graine et mêmes
// mouvements du joueur = même poursuite.
#include <cstdint>

#include "monde.h"
#include "routes.h"
#include "voiture.h"

namespace pixelroad {

constexpr int MAX_POLICE = 2;
constexpr float POLICE_DEMI_L = 5;           // comme la voiture du joueur (dessin 12 x 6)
constexpr float POLICE_DEMI_W = 2.5f;
constexpr float PREMIERE_PATROUILLE_S = 15;  // s de course : 1re patrouille
constexpr float SECONDE_PATROUILLE_S = 40;   // s de course : 2e patrouille
constexpr float DELAI_RETOUR_POLICE_S = 15;  // après une capture, avant une nouvelle patrouille
constexpr float HORS_ECRAN_POLICE = 80;      // px (dans un axe) : partie, elle disparaît au-delà
constexpr float POLICE_APPARITION_MIN = 90;  // px du joueur (dans les deux axes : hors de l'écran)
constexpr float POLICE_APPARITION_MAX = 140;
constexpr float POLICE_TROP_LOIN = 250;
constexpr float PENALITE_POLICE_S = 5;
constexpr float REPIT_POLICE_S = 3;
constexpr float MARGE_CAPTURE = 1.5f;        // px entre les deux voitures : capturé
constexpr int RAYON_CHEMINS = 7;             // nœuds autour du joueur pour le plus court chemin
constexpr float PERIODE_CHEMINS_S = 0.5f;
constexpr int RAYON_RECHERCHE_POLICE = 3;    // cases autour du joueur où chercher une route d'apparition
constexpr int BUDGET_ROUTES_POLICE = 8;      // routes ajoutées à la carte de la police par image

// Volume de la sirène à d px (au carré de la proximité : presque rien au loin, le quart du maximum vers 120 px)
float volumeSirene(float d);

struct Patrouille : SurRoute {
  bool active = false;
  float x = 0, y = 0, angle = 0;
  float v = 0;          // px/s
  float repit = 0;      // s : après une capture, elle s'éloigne au moins ce temps
  bool partie = false;  // a capturé le joueur : elle s'en va et disparaîtra hors de l'écran
  uint16_t id = 0;
};

class Police {
 public:
  // Nouveau tour : aucune patrouille (la première apparaît au premier actualiser())
  void commencer(const Monde& monde);
  // Avance de dt secondes ; course : secondes de course écoulées (nombre de patrouilles voulu)
  void actualiser(float dt, const Voiture& joueur, float course);
  // Une patrouille (hors répit) touche le joueur : elle le capture, fait demi-tour et part en
  // répit ; true une fois par capture
  bool capture(const Voiture& joueur);

  // AVENTURE : toutes s'en vont comme après une capture ; la patrouille k est détruite (la suivante attend de même)
  void abandonner();
  void detruire(int k) {
    patrouilles_[k].active = false;
    attente_ = DELAI_RETOUR_POLICE_S;
  }

  const Patrouille& patrouille(int k) const { return patrouilles_[k]; }
  int nombre() const;
  float plusProche(float x, float y) const;  // distance (px) de la patrouille la plus proche, 1e9 sinon

 private:
  static constexpr int COTE = 2 * RAYON_CHEMINS + 1;
  // Route qui rapproche le plus du joueur (en répit : qui en éloigne le plus)
  class VersJoueur : public Aiguillage {
   public:
    Police* police = nullptr;
    int choisir(const SurRoute& v, int32_t ni, int32_t nj, const Route* routes, const int8_t* sens, int n) override;
    bool demiTourPermis() const override { return true; }
  };

  void calculerChemins(const Voiture& joueur);
  void deplacerFenetre(int32_t ci, int32_t cj);  // carte décalée (routes gardées si encore dedans)
  void completerCarte();                          // quelques routes inconnues, les plus proches d'abord
  float temps(const Route& r) const;              // s pour parcourir la route r
  float cout(const Route& r, int8_t sens) const;  // s du nœud de départ au joueur par r
  bool placer(Patrouille& p, const Route& r, int8_t sens, const Voiture& joueur);
  float vitesseVisee(const Patrouille& p) const;

  const Monde* monde_ = nullptr;
  VersJoueur versJoueur_;
  Patrouille patrouilles_[MAX_POLICE];
  uint32_t compteur_ = 0;
  float attente_ = 0;  // s avant qu'une nouvelle patrouille puisse apparaître (après une capture)
  // Plus court chemin (s) de chaque nœud de la fenêtre jusqu'au joueur
  int32_t ci_ = 0, cj_ = 0;           // nœud du coin haut gauche de la fenêtre
  float temps_[COTE * COTE];
  // Carte : routes qui partent de chaque nœud vers la droite [0] et vers le bas [1] : 0 inconnue,
  // 1 absente, 2 + type présente
  uint8_t carte_[COTE * COTE][2];
  bool fenetrePlacee_ = false;
  bool cheminsValides_ = false;
  float horlogeChemins_ = 0;
  Route routeJoueur_;                 // route la plus proche du joueur, et sa position u dessus
  float uJoueur_ = 0;
  bool joueurSurRoute_ = false;
  // Recherche d'une route d'apparition (rangee_ >= 0), une rangée de cases par image
  int rangee_ = -1;
  int32_t ri_ = 0, rj_ = 0;
  int nbCandidates_ = 0;
  Route candidates_[48];
};

}  // namespace pixelroad
