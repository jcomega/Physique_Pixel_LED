#pragma once
// LAVE RUSH : la lave (C++ pur, sans allocation, testé en native).
// Grille de cases de 8 px posée sur le monde de Pixel Road : on ne garde que la fenêtre de
// N x N cases autour du tank (tableau circulaire), ce qui en sort est oublié.
// Des foyers naissent autour du tank (jamais tout près), puis la lave gagne ses voisines. Chaque
// case est annoncée (elle clignote) avant de brûler. Elle recouvre tout, ponts compris, sauf l'eau
// (elle n'est dessinée que sur la terre ferme : une case au bord de l'eau peut brûler).
// Coulées (désactivées pour l'instant, voir lave.cpp) : hors de l'écran, surtout du côté où va le tank, des zones déjà en feu apparaissent dès qu'il
// y a peu de lave devant lui (sinon, il suffisait de rouler pour ne plus en voir).
// Plus la partie dure, plus les foyers sont nombreux et plus la lave avance vite.
#include <cstdint>

#include "monde.h"

namespace laverush {

constexpr int TAILLE_LAVE = 8;        // px par case
constexpr float PAS_LAVE_S = 0.1f;
constexpr float DUREE_MONTEE_S = 150;  // difficulté maximale après ce temps de course
constexpr float FOYER_MIN = 48, FOYER_MAX = 88;  // px : distance d'un nouveau foyer au tank

constexpr float COULEE_MIN = 108, COULEE_MAX = 180;  // px : hors de l'écran (64 px + avance de la caméra + zone)
constexpr float PERIODE_COULEES_S = 0.5f;

class Lave {
 public:
  static constexpr int N = 64;  // cases de côté : 512 px
  enum Etat : uint8_t { RIEN, EAU, ANNONCEE, BRULANTE };

  void commencer(uint32_t graine, float x, float y);
  // (x, y) : tank, (vx, vy) : sa vitesse (les foyers naissent plutôt devant) ; ecoule : durée de course
  void actualiser(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy, float ecoule);

  static int32_t caseDe(float v);         // case de lave contenant la coordonnée v
  Etat etat(int32_t i, int32_t j) const;  // RIEN hors de la fenêtre
  bool brule(float x, float y) const { return etat(caseDe(x), caseDe(y)) == BRULANTE; }
  int nbBrulantes() const;
  // Distance (px) de (x, y) au bord de la case la plus proche dans l'état e (0 : dessus), en cherchant
  // à rayon cases au plus ; -1 : aucune
  float distance(float x, float y, Etat e, int rayon) const;

  void poser(int32_t i, int32_t j, Etat e);  // tests

 private:
  uint32_t hasard(uint32_t n);
  bool dedans(int32_t i, int32_t j) const { return i >= i0_ && j >= j0_ && i < i0_ + N && j < j0_ + N; }
  int place(int32_t i, int32_t j) const { return (int)(j & (N - 1)) * N + (int)(i & (N - 1)); }
  void deplacer(int32_t i0, int32_t j0);
  bool annoncer(const pixelroad::Monde& monde, int32_t i, int32_t j, int pas);
  void foyer(const pixelroad::Monde& monde, float x, float y, float vx, float vy);
  bool terreFerme(const pixelroad::Monde& monde, int32_t i, int32_t j);
  void coulee(const pixelroad::Monde& monde, float x, float y, float vx, float vy, float difficulte);
  void pas(const pixelroad::Monde& monde, float difficulte);

  uint8_t cases_[N * N] = {};
  uint8_t delais_[N * N] = {};  // pas restants avant de brûler (ANNONCEE)
  int32_t i0_ = 0, j0_ = 0;     // coin de la fenêtre
  float reste_ = 0, avantFoyer_ = 0, avantCoulee_ = 0;
  uint32_t etat_ = 1;
};

}  // namespace laverush
