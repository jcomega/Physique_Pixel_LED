#pragma once
// Pixel Road : trafic (C++ pur, sans allocation, testé en native).
// Quelques voitures (MAX_TRAFIC) roulent autour du joueur, à droite dans leur voie, sur toutes les
// routes : vitesse selon la route (plus lente que le joueur), ralentissement aux carrefours et
// dans les virages serrés, freinage derrière le joueur ou une autre voiture. À chaque carrefour,
// une route au hasard (pas de demi-tour, sauf au bout d'un cul-de-sac ; routes menant à un
// cul-de-sac évitées s'il y a un autre choix) ; aux ronds-points, elles font le tour de l'anneau.
// Les voitures qui viennent en face ne font pas freiner (sur un chemin, l'autre voie est tout
// près) ; arrêtée ou presque (< 1 px/s) par le trafic pendant BLOQUEE_S : elle passe à travers. Elles apparaissent hors de l'écran (entre APPARITION_MIN et APPARITION_MAX px du
// joueur) et disparaissent au-delà de DISPARITION px. La recherche d'une route où apparaître est
// étalée sur RAYON_RECHERCHE_TRAFIC * 2 + 1 images (une rangée de cases par image : d'un coup, ~15 ms sur l'ESP32). Même graine et mêmes mouvements du joueur =
// même trafic (chaque tour commence avec le même trafic au départ).
#include <cstdint>

#include "monde.h"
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
constexpr float BLOQUEE_S = 3;         // bloquée par une autre voiture du trafic : elle passe

struct VoitureTrafic {
  bool active = false;
  float x = 0, y = 0, angle = 0;  // angle : 0 = vers le haut, pi/2 = vers la droite
  float v = 0;                    // px/s
  uint8_t couleur = 0;            // 0 à NB_COULEURS_TRAFIC - 1
  // Position : sur une route (u de 0 à 1, sens +1 = du nœud de départ vers celui d'arrivée), ou
  // dans un carrefour (liaison entre deux routes, avancement t de 0 à 1)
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
  float arret = 0;       // s : arrêtée après un choc
  float bloquee = 0;     // s : bloquée par une autre voiture du trafic
  uint16_t id = 0;       // hasard des choix aux carrefours
  uint16_t sauts = 0;    // carrefours passés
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

  const VoitureTrafic& voiture(int k) const { return voitures_[k]; }
  int nombre() const;

 private:
  bool ajouter(const Route& r, float u, int8_t sens, float jx, float jy);
  void preparerLiaison(VoitureTrafic& v);
  void poser(const VoitureTrafic& v, float& x, float& y, float& angle) const;  // pose à sa position
  void avancer(VoitureTrafic& v, float d);  // d px le long du chemin (carrefours compris)
  float vitesseVisee(const VoitureTrafic& v) const;

  const Monde* monde_ = nullptr;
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
