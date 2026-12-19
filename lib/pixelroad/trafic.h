#pragma once
// Pixel Road : trafic (C++ pur, sans allocation, testé en native).
// Quelques voitures (MAX_TRAFIC) roulent autour du joueur, à droite dans leur voie, sur toutes les
// routes : vitesse selon la route (plus lente que le joueur), ralentissement aux carrefours et
// dans les virages serrés, freinage derrière le joueur ou une autre voiture. À chaque carrefour,
// une route au hasard (pas de demi-tour, sauf au bout d'un cul-de-sac ; routes menant à un
// cul-de-sac évitées s'il y a un autre choix) ; aux ronds-points, elles font le tour de l'anneau.
// Les voitures qui viennent en face ne font pas freiner (sur un chemin, l'autre voie est tout
// près) ; arrêtée par le joueur pendant DEMI_TOUR_S : demi-tour (sinon, une de chaque côté, elles le
// coinçaient) ; arrêtée ou presque (< 1 px/s) par le trafic pendant BLOQUEE_S : elle passe à travers. Elles apparaissent hors de l'écran (entre APPARITION_MIN et APPARITION_MAX px du
// joueur) et disparaissent au-delà de DISPARITION px. La recherche d'une route où apparaître est
// étalée sur RAYON_RECHERCHE_TRAFIC * 2 + 1 images (une rangée de cases par image : d'un coup, ~15 ms sur l'ESP32). Même graine et mêmes mouvements du joueur =
// même trafic (chaque tour commence avec le même trafic au départ).
#include <cstdint>

#include "monde.h"
#include "routes.h"
#include "voiture.h"

namespace pixelroad {

constexpr int MAX_TRAFIC = 6;
constexpr float TRAFIC_DEMI_L = 4.5f;  // collision : 9 x 4 px (dessin : 10 x 5)
constexpr float TRAFIC_DEMI_W = 2;
constexpr float APPARITION_MIN = 76;   // px du joueur (dans les deux axes : hors de l'écran)
constexpr float APPARITION_MAX = 139;
constexpr float DISPARITION = 165;
constexpr float PERIODE_APPARITION_S = 0.85f;
constexpr int RAYON_RECHERCHE_TRAFIC = 3;     // cases autour du joueur où chercher une route
constexpr float ARRET_CHOC_S = 1;      // voiture heurtée par le joueur : arrêtée 1 s
constexpr float DEMI_TOUR_S = 2;       // arrêtée à cause du joueur : elle repart dans l'autre sens (pas dans un carrefour)
constexpr float DEGAGEMENT_TRAFIC = 30;  // px : voitures retirées autour du joueur dépanné
constexpr float BLOQUEE_S = 3;         // bloquée par une autre voiture du trafic : elle passe

// Voiture du trafic : position sur le réseau (SurRoute, routes.h) et état
struct VoitureTrafic : SurRoute {
  bool active = false;
  float x = 0, y = 0, angle = 0;  // angle : 0 = vers le haut, pi/2 = vers la droite
  float v = 0;                    // px/s
  uint8_t couleur = 0;            // 0 à NB_COULEURS_TRAFIC - 1
  float arret = 0;       // s : arrêtée après un choc
  float bloquee = 0;     // s : bloquée par une autre voiture du trafic
  float attente = 0;     // s : arrêtée à cause du joueur
  uint16_t id = 0;       // hasard des choix aux carrefours
};

// Couleurs des voitures du trafic (r, g, b), distinctes de celles des joueurs (rouge, bleu, vert, jaune)
constexpr int NB_COULEURS_TRAFIC = 5;
constexpr uint8_t COULEURS_TRAFIC[NB_COULEURS_TRAFIC][3] = {
    {95, 196, 211}, {227, 163, 75}, {172, 149, 223}, {219, 231, 173}, {175, 178, 190}};  // turquoise, orange, violet, crème, gris

// Deux rectangles orientés (centre, angle, demi-longueur, demi-largeur) se chevauchent-ils ?
bool chevauchent(float x1, float y1, float a1, float l1, float w1, float x2, float y2, float a2, float l2,
                 float w2, float marge = 0);

class Trafic {
 public:
  // Nouveau tour : voitures de départ autour de la position (x, y) du joueur, tirées de la graine
  // du monde (le même trafic au départ de chaque tour)
  void commencer(const Monde& monde, float x, float y);

  // Avance de dt secondes ; joueur : voiture du joueur (freinage derrière lui, pas de chevauchement)
  void actualiser(float dt, const Voiture& joueur);

  // Voiture du trafic qui chevauche la voiture du joueur posée en (x, y, angle) : indice, sinon -1
  int touche(float x, float y, float angle, float demiL, float demiW) const;
  // Voiture k heurtée par le joueur : elle s'arrête ARRET_CHOC_S
  void heurtee(int k);

  // Retire les voitures à moins de rayon px de (x, y) : joueur dépanné
  void degager(float x, float y, float rayon);

  const VoitureTrafic& voiture(int k) const { return voitures_[k]; }
  int nombre() const;

 private:
  // Route au hasard à chaque nœud, en évitant les culs-de-sac s'il y a un autre choix
  class AuHasard : public Aiguillage {
   public:
    const Monde* monde = nullptr;
    int choisir(const SurRoute& v, int32_t ni, int32_t nj, const Route* routes, const int8_t* sens, int n) override;
  };

  bool ajouter(const Route& r, float u, int8_t sens, float jx, float jy);
  float vitesseVisee(const VoitureTrafic& v) const;

  const Monde* monde_ = nullptr;
  AuHasard auHasard_;
  VoitureTrafic voitures_[MAX_TRAFIC];
  float horloge_ = 0;     // prochaine apparition
  uint32_t compteur_ = 0;  // apparitions (hasard des suivantes)
  // Recherche en cours (rangee_ >= 0) : case du joueur au début, routes candidates trouvées
  int rangee_ = -1;
  int32_t ci_ = 0, cj_ = 0;
  int nbCandidates_ = 0;
  Route candidates_[64];
};

}  // namespace pixelroad
