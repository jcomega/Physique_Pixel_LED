#pragma once
// AVENTURE : le cratère du boss final (C++ pur, sans allocation, testé en native).
// Une carte à part, toujours la même : COTE_CRATERE px de côté, de (0, 0) à (COTE_CRATERE, COTE_CRATERE), fermée par des
// parois. Désert, une rivière de lave en anneau avec trois passages, deux coulées jusqu'aux parois, des mares, des rochers
// qui arrêtent les tanks et les obus. Le centre est dégagé : c'est la place du boss.
// La lave est posée dans la grille d'aventure_lave.h (Lave::remplir()) : brûlures, son et dessin y sont communs.
#include <cstdint>

namespace aventure {

constexpr int COTE_CRATERE = 384, CASES_CRATERE = 48;  // px ; cases de lave de 8 px
constexpr float CENTRE_CRATERE = 192, RAYON_CRATERE = 174;  // px, à 8 px près : les parois ondulent
constexpr float ENTREE_CRATERE_X = 192, ENTREE_CRATERE_Y = 344;  // le tank y arrive, tourné vers le centre
constexpr float PLACE_BOSS = 70;                        // px autour du centre : ni lave ni rocher

struct Rocher {
  float x, y, r;
  bool debout;
};

class Cratere {
 public:
  static constexpr int NB_ROCHERS = 15;

  // pixels : COTE_CRATERE x COTE_CRATERE, à garder valable ; à peindre ensuite avec peindre()
  void commencer(uint16_t* pixels);
  bool peindre();  // une ligne de plus ; false : finie
  bool pret() const { return ligne_ >= COTE_CRATERE; }

  bool lave(int i, int j) const { return i >= 0 && j >= 0 && i < CASES_CRATERE && j < CASES_CRATERE && (lave_[j] >> i & 1); }
  const Rocher& rocher(int k) const { return rochers_[k]; }
  void ecraser(int k);  // le boss a roulé dessus : le sol est repeint, avec des débris
  void relever();       // tous de nouveau debout
  bool dur(float x, float y) const;             // paroi ou rocher : arrête un obus
  bool libre(float x, float y, float r) const;  // un disque de rayon r ne touche ni paroi ni rocher

  // Coin du morceau visible, l'écran restant dans la carte ; (x, y) : son centre voulu
  static void cadrer(float x, float y, int largeur, int hauteur, int32_t& ox, int32_t& oy);
  void copier(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;  // ox, oy donnés par cadrer()
  // Traces dans le fond : chenilles et explosions (rayon r)
  void marquer(float x, float y);
  void noircir(float x, float y, int r);

 private:
  void peindre(int x0, int y0, int x1, int y1);  // x1, y1 exclus
  uint16_t* pixels_ = nullptr;
  int ligne_ = 0;
  uint64_t lave_[CASES_CRATERE] = {};
  Rocher rochers_[NB_ROCHERS] = {};
};

// Image de plus en plus sombre : part de 0 (noir) à 1 (inchangée)
void assombrir(uint16_t* image, int n, float part);

}  // namespace aventure
