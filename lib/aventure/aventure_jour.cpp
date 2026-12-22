// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_jour.h"

#include <cmath>

namespace aventure {

float partDeNuit(float t) {
  t = fmodf(t, JOUR_S + NUIT_S + 2 * FONDU_S);
  if (t < JOUR_S) return 0;
  t -= JOUR_S;
  if (t < FONDU_S) return t / FONDU_S;
  t -= FONDU_S;
  return t < NUIT_S ? 1 : 1 - (t - NUIT_S) / FONDU_S;
}

void Obscurite::regler(float nuit) {
  const int n = (int)lroundf(fmaxf(0, fminf(1, nuit)) * 64);
  if (n == niveau_) return;
  niveau_ = n;
  // En pleine nuit : r x 19/64, v x 22/64, b x 31/64 + 1, comme enNuit()
  for (int c = 0; c < 32; c++) {
    rouge_[c] = (uint16_t)((c * (4096 - n * 45) / 4096) << 11);
    const int b = (c * (4096 - n * 33) + n * 64) / 4096;
    bleu_[c] = (uint16_t)(b > 31 ? 31 : b);
  }
  for (int c = 0; c < 64; c++) vert_[c] = (uint16_t)((c * (4096 - n * 42) / 4096) << 5);
}

void Obscurite::appliquer(uint16_t* p, int n) const {
  if (jour()) return;
  for (const uint16_t* fin = p + n; p < fin; p++) *p = vu(*p);
}

void eclairerHalo(uint16_t* image, int L, int H, int x, int y, int rayon, float force) {
  const int r2 = rayon * rayon;
  const uint32_t gain = (uint32_t)(force * 760);
  if (gain == 0) return;
  for (int py = y - rayon < 0 ? 0 : y - rayon; py <= y + rayon && py < H; py++)
    for (int px = x - rayon < 0 ? 0 : x - rayon; px <= x + rayon && px < L; px++) {
      const int d2 = (px - x) * (px - x) + (py - y) * (py - y);
      if (d2 >= r2) continue;
      const uint32_t g = gain * (uint32_t)(r2 - d2) / (uint32_t)r2;  // en 1/256, comme eclairerPhares()
      uint16_t& c = image[py * L + px];
      const uint32_t r = (((c >> 11) & 31) * (256 + g)) >> 8, v = (((c >> 5) & 63) * (256 + g * 59 / 64)) >> 8,
                     b = ((c & 31) * (256 + g * 44 / 64)) >> 8;
      c = (uint16_t)(((r > 31 ? 31 : r) << 11) | ((v > 63 ? 63 : v) << 5) | (b > 31 ? 31 : b));
    }
}

}  // namespace aventure
