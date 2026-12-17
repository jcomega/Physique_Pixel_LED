#pragma once
// Pixel Road : conduite sur les routes (C++ pur, sans allocation, testé en native), partagée par
// le trafic et la police. Une voiture roule à droite dans sa voie (décalée de max(largeur / 4 ;
// 2,2) px) ; elle quitte sa route un peu avant chaque nœud et rejoint la suivante par une liaison :
// courbe de Bézier dans un carrefour, tour de l'anneau à droite dans un rond-point. La route
// suivante est choisie à chaque nœud par un Aiguillage (au hasard pour le trafic, vers le joueur
// pour la police).
#include <cstdint>

#include "monde.h"

namespace pixelroad {

// Position sur le réseau : sur une route (u de 0 à 1, sens +1 = du nœud de départ vers celui
// d'arrivée), ou dans une liaison entre deux routes (avancement t de 0 à 1)
struct SurRoute {
  Route route;
  float u = 0;
  int8_t sens = 1;
  bool carrefour = false;
  float t = 0;
  // Liaison en cours ou à venir : route suivante, point de sortie et forme du chemin
  Route suivante;
  int8_t sensSuivant = 1;
  bool anneau = false;   // rond-point : tour de l'anneau (sinon courbe de Bézier)
  float ax = 0, ay = 0, cx = 0, cy = 0, bx = 0, by = 0;  // Bézier : départ, contrôle, arrivée
  float a0 = 0, a1 = 0, r0 = 0, r1 = 0;                   // anneau : angles et rayons (centre cx, cy)
  float longueur = 1;    // de la liaison (px)
  float uFin = 1;        // fin de la route (avant le carrefour : plus tôt devant un rond-point)
  uint16_t sauts = 0;    // carrefours passés
};

// Choix de la route suivante au nœud (ni, nj) : routes[k] parcourue dans le sens sens[k] (n >= 1 ;
// la route d'où l'on vient n'y est pas, sauf demiTourPermis() ou cul-de-sac) ; renvoie k
class Aiguillage {
 public:
  virtual int choisir(const SurRoute& v, int32_t ni, int32_t nj, const Route* routes, const int8_t* sens, int n) = 0;
  virtual bool demiTourPermis() const { return false; }  // la route d'où l'on vient parmi les choix

 protected:
  ~Aiguillage() = default;
};

// Nœud vers lequel roule la voiture sur la route r
void noeudVise(const Route& r, int8_t sens, int32_t& ni, int32_t& nj);
bool memeRoute(const Route& a, const Route& b);
// Point de la voie de r en u (à droite dans le sens de la marche) et direction de la marche
void pointVoie(const Route& r, float u, int8_t sens, float& x, float& y, float& fx, float& fy);
float angleDe(float fx, float fy);  // angle (0 = vers le haut) de la direction (fx, fy)

// Pose la voiture sur la route r en u, dans le sens sens (hors carrefour)
void placerSurRoute(const Monde& monde, SurRoute& v, const Route& r, float u, int8_t sens);
// Demi-tour sur place (hors carrefour) : l'autre voie de la même route
void demiTour(const Monde& monde, SurRoute& v);
// Avance de d px le long du chemin (carrefours compris)
void avancerSurRoute(const Monde& monde, SurRoute& v, float d, Aiguillage& aiguillage);
// Position et angle de la voiture
void poserSurRoute(const SurRoute& v, float& x, float& y, float& angle);

}  // namespace pixelroad
