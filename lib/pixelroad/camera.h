#pragma once
// Pixel Road : caméra (C++ pur, sans allocation, testée en native).
// Elle regarde devant la voiture : le centre de l'écran est décalé dans le sens de la vitesse
// (AVANCE_CAMERA_S secondes de route, au plus AVANCE_MAX px), et ce décalage suit en douceur
// (pas d'à-coup en tournant ou en freinant). Aux chocs, l'image tremble quelques pixels, de
// moins en moins, pendant SECOUSSE_S.
#include <cstdint>

#include "voiture.h"

namespace pixelroad {

constexpr float AVANCE_CAMERA_S = 0.25f;  // décalage visé = vitesse x 0,25 s
constexpr float AVANCE_MAX = 16;          // px : un huitième d'écran
constexpr float SUIVI_CAMERA = 1.5f;      // par seconde : le décalage rattrape le visé en ~1,5 s
constexpr float SECOUSSE_PX = 1;          // amplitude au choc
constexpr float SECOUSSE_S = 0.2f;        // durée
constexpr float SECOUSSE_PAS_S = 0.05f;   // nouvelle direction toutes les 50 ms

class Camera {
 public:
  void centrer(const Voiture& v);           // sur la voiture, d'un coup (nouveau tour, dépannage)
  void suivre(const Voiture& v, float dt);  // une image
  void secouer() {
    secousse_ = SECOUSSE_S;
    pas_ = 0;
  }

  // Centre de l'écran (px du monde), secousse comprise
  float x() const { return x_; }
  float y() const { return y_; }
  float decalageX() const { return dx_; }  // avance seule (tests)
  float decalageY() const { return dy_; }

 private:
  float dx_ = 0, dy_ = 0;  // avance actuelle
  float x_ = 0, y_ = 0;
  float secousse_ = 0;     // temps restant
  float pas_ = 0;          // temps avant la prochaine direction
  float sx_ = 0, sy_ = 0;  // direction de la secousse (cercle unité)
  uint32_t hasard_ = 1;
};

}  // namespace pixelroad
