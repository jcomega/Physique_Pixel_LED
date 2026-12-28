#pragma once
// AVENTURE : grain et bruit doux des images peintes une fois (montagne, île, cratère)
#include <cmath>
#include <cstdint>

#include "tuiles.h"

namespace aventure {

inline uint16_t teinteBornee(float r, float v, float b) {  // 0 à 255, bornés
  const auto borne = [](float c) { return (uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c); };
  return pixelroad::rgb565(borne(r), borne(v), borne(b));
}
inline uint32_t melange(int x, int y) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
  h = (h ^ h >> 13) * 1274126177u;
  return h ^ h >> 16;
}
inline float bruit(float x, float y) {  // 0 à 1, une maille d'un px
  const int i = (int)floorf(x), j = (int)floorf(y);
  float u = x - i, v = y - j;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  const auto n = [](int a, int b) { return (melange(a, b) & 1023) / 1023.0f; };
  return (n(i, j) * (1 - u) + n(i + 1, j) * u) * (1 - v) + (n(i, j + 1) * (1 - u) + n(i + 1, j + 1) * u) * v;
}

}  // namespace aventure
