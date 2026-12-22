#pragma once
// AVENTURE : la lave (C++ pur, sans allocation, testé en native).
// Grille de cases de 8 px posée sur le monde de Pixel Road : on ne garde que la fenêtre de
// N x N cases autour du tank (tableau circulaire), ce qui en sort est oublié.
// Elle reste autour d'un lieu (celui du cristal) :
//   CALME    : pas de lave.
//   GARDE    : un anneau de lave immobile autour du cristal. Il épargne les routes : toujours un passage.
//              Posé quand le tank approche (hors de l'écran), oublié quand il s'éloigne.
//   EVEILLEE : le cristal est pris. La lave gagne ses voisines et jaillit autour du tank, de plus en plus vite,
//              sans jamais dépasser RAYON_ZONE px autour du lieu. Chaque case est annoncée (elle clignote).
//   ETEINTE  : le cristal est gagné. Elle disparaît peu à peu, puis CALME.
// Elle recouvre tout, ponts compris, sauf l'eau (une case au bord de l'eau peut brûler).
#include <cstdint>

#include "monde.h"

namespace aventure {

constexpr int TAILLE_LAVE = 8;        // px par case
constexpr float PAS_LAVE_S = 0.1f;
constexpr float DUREE_MONTEE_S = 6;   // force maximale après ce temps de réveil
constexpr float FOYER_MIN = 48, FOYER_MAX = 88;  // px : distance d'un nouveau foyer au tank
constexpr float ANNEAU_MIN = 18, ANNEAU_MAX_PX = 35;  // px : distance au cristal du milieu des cases de l'anneau
constexpr float RAYON_ZONE = 200;                     // px : la lave réveillée ne va pas plus loin

enum class ModeLave : uint8_t { CALME, GARDE, EVEILLEE, ETEINTE };

class Lave {
 public:
  static constexpr int N = 64;  // cases de côté : 512 px
  enum Etat : uint8_t { RIEN, EAU, ANNONCEE, BRULANTE };

  void commencer(uint32_t graine, float x, float y);
  void garder(float sx, float sy);  // anneau autour de (sx, sy) ; plus d'autre lave
  void eveiller();
  void eteindre();
  ModeLave mode() const { return mode_; }
  // (x, y) : tank, (vx, vy) : sa vitesse (les foyers naissent plutôt devant)
  void actualiser(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy);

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
  void poserAnneau(const pixelroad::Monde& monde);
  bool dansZone(int32_t i, int32_t j) const;
  void refroidir();
  void pas(const pixelroad::Monde& monde, float difficulte);

  uint8_t cases_[N * N] = {};
  uint8_t delais_[N * N] = {};  // pas restants avant de brûler (ANNONCEE)
  int32_t i0_ = 0, j0_ = 0;     // coin de la fenêtre
  ModeLave mode_ = ModeLave::CALME;
  float sx_ = 0, sy_ = 0;       // le lieu gardé
  bool anneauPose_ = false;
  float reste_ = 0, avantFoyer_ = 0, eveil_ = 0;  // eveil_ : secondes depuis le réveil
  uint32_t etat_ = 1;
};

}  // namespace aventure
