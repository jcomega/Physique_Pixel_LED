// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "nuit.h"

#include <cmath>

#include "bruit.h"
#include "tuiles.h"

namespace pixelroad {

namespace {
constexpr uint32_t SEL_FENETRE = 902;
}

uint16_t enNuit(uint16_t c) {
  // r x 0,30, g x 0,34, b x 0,48 (+ un peu de bleu) : la carte reste lisible, en bleu nuit
  const uint32_t r = ((c >> 11) & 31) * 19 / 64, g = ((c >> 5) & 63) * 22 / 64, b = (c & 31) * 31 / 64 + 1;
  uint16_t n = (uint16_t)((r << 11) | (g << 5) | (b > 31 ? 31 : b));
  if (estEau(n)) n ^= 1 << 5;  // une nuance à côté : sinon pris pour de l'eau animée
  return n;
}

uint16_t fenetreDeNuit(int32_t x, int32_t y, uint32_t graine) {
  const bool allumee = hacher(graine, x, y, SEL_FENETRE) % 100 < PART_FENETRES_ALLUMEES;
  return allumee ? FENETRE_ALLUMEE : FENETRE_ETEINTE;
}

void eclairerPhares(uint16_t* image, int largeur, int hauteur, float x, float y, float angle, float portee,
                    float intensite) {
  const float fx = sinf(angle), fy = -cosf(angle);  // vers l'avant
  const float pente = tanf(OUVERTURE_PHARES);
  const float demiFin = 2 + portee * pente;  // demi-largeur du faisceau au bout
  // Rectangle qui contient le cône
  const float bx = x + fx * portee, by = y + fy * portee, rx = -fy * demiFin, ry = fx * demiFin;
  const float xs[4] = {x - fy * 2, x + fy * 2, bx + rx, bx - rx}, ys[4] = {y + fx * 2, y - fx * 2, by + ry, by - ry};
  float x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
  for (int k = 1; k < 4; k++) {
    x0 = fminf(x0, xs[k]);
    x1 = fmaxf(x1, xs[k]);
    y0 = fminf(y0, ys[k]);
    y1 = fmaxf(y1, ys[k]);
  }
  const int ix0 = x0 < 0 ? 0 : (int)x0, iy0 = y0 < 0 ? 0 : (int)y0;
  const int ix1 = x1 >= largeur ? largeur - 1 : (int)x1, iy1 = y1 >= hauteur ? hauteur - 1 : (int)y1;
  for (int py = iy0; py <= iy1; py++)
    for (int px = ix0; px <= ix1; px++) {
      const float dx = px + 0.5f - x, dy = py + 0.5f - y;
      const float l = dx * fx + dy * fy;  // le long du faisceau
      if (l <= 0 || l >= portee) continue;
      const float s = fabsf(dx * fy - dy * fx), demi = 2 + l * pente;  // de côté
      if (s >= demi) continue;
      const float bord = s / demi;
      // Forte jusqu'au milieu de la portée, puis baisse vers le bout
      const float reste = 1 - l / portee;
      const float force = (reste > 0.5f ? 1 : 2 * reste) * (1 - bord * bord) * intensite;
      // Gains en 1/256 : jusqu'à x3,8 environ (couleurs du jour ou un peu plus), lumière un peu chaude
      const uint32_t gr = 256 + (uint32_t)(force * 760), gg = 256 + (uint32_t)(force * 700),
                     gb = 256 + (uint32_t)(force * 520);
      uint16_t& c = image[py * largeur + px];
      uint32_t r = (((c >> 11) & 31) * gr) >> 8, g = (((c >> 5) & 63) * gg) >> 8, b = ((c & 31) * gb) >> 8;
      c = (uint16_t)(((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b));
    }
}

}  // namespace pixelroad
