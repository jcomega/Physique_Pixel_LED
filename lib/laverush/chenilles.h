#pragma once
// LAVE RUSH : traces des chenilles du tank, peintes dans les tuiles du sol comme les traces de pneus de
// Pixel Road (Tuiles::marquer : seulement le sol nu, jamais le décor, l'eau ni les ponts). C++ pur.
// Deux bandes d'environ 2 px, à l'écartement des chenilles du dessin (dessinerTank).
//   Sols meubles (herbe, champ, terre, chemin, sable, neige) : toujours, plus marquées en pivotant ou en dérapant
//   Route, béton, glace : seulement en pivotant ou en dérapant (gomme)
#include <cmath>

#include "tuiles.h"
#include "voiture.h"

namespace laverush {

constexpr float ARRIERE_CHENILLE = 5.0f;        // px derrière le centre (bout des chenilles du dessin : 6)
constexpr float ECART_CHENILLE = 3.6f;          // px de l'axe au milieu d'une chenille (dessin : de 2,7 à 4,5)
constexpr float DEMI_LARGEUR_CHENILLE = 0.55f;  // 2 traits par chenille, ~2 px de large en tout
constexpr float PIVOT_TRACE = 1.5f;             // rad/s : pivoter plus vite marque aussi la route
constexpr float DERAPAGE_CHENILLE = 3;          // px/s de travers

// Genre de trace laissé par le tank sur ce sol (rotation = vitesse de rotation en rad/s)
pixelroad::GenreTrace traceChenilles(const pixelroad::Voiture& v, pixelroad::Sol sol, float rotation);

// 4 traits : chenille gauche (extérieur, intérieur), puis droite (intérieur, extérieur)
struct PointsChenilles {
  float x[4], y[4];
};
PointsChenilles pointsChenilles(const pixelroad::Voiture& v);

class TracesChenilles {
 public:
  void oublier() { valide_ = false; }  // dépannage, nouveau tour : pas de trait depuis l'ancienne place
  // Une image : marquer(x, y, genre) pour chaque point des traits depuis l'image précédente
  template <class Marquer>
  void avancer(const pixelroad::Voiture& v, pixelroad::Sol sol, float dt, Marquer marquer) {
    const PointsChenilles p = pointsChenilles(v);
    if (valide_ && dt > 0) {
      float da = v.angle - angle_;
      while (da > 3.14159265f) da -= 6.2831853f;
      while (da < -3.14159265f) da += 6.2831853f;
      const pixelroad::GenreTrace g = traceChenilles(v, sol, da / dt);
      if (g != pixelroad::GenreTrace::AUCUNE) {
        for (int k = 0; k < 4; k++) {
          // Trait depuis la position précédente, par pas d'un demi-pixel (au plus 8 px : saut = rien)
          const float ex = p.x[k] - avant_.x[k], ey = p.y[k] - avant_.y[k];
          const float d = sqrtf(ex * ex + ey * ey);
          if (d >= 8) continue;
          const int pas = 1 + (int)(d * 2);
          for (int s = 1; s <= pas; s++) {
            const float t = (float)s / pas;
            marquer(avant_.x[k] + ex * t, avant_.y[k] + ey * t, g);
          }
        }
      }
    }
    avant_ = p;
    angle_ = v.angle;
    valide_ = true;
  }

 private:
  PointsChenilles avant_{};
  float angle_ = 0;
  bool valide_ = false;
};

}  // namespace laverush
