#include "toile.h"

#include <cmath>

#include <string.h>

namespace noyau {

void Toile::texteContour(int16_t x, int16_t y, const char* texte, uint16_t couleur, uint16_t contour) {
  setTextColor(contour);
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++) {
      if (dx == 0 && dy == 0) continue;
      setCursor(x + dx, y + dy);
      print(texte);
    }
  setTextColor(couleur);
  setCursor(x, y);
  print(texte);
}

void Toile::flecheBord(float dx, float dy, uint16_t couleur) {
  const float cx = _width / 2.0f, cy = _height / 2.0f;
  const float n = sqrtf(dx * dx + dy * dy);
  if (n < 1) return;
  dx /= n;
  dy /= n;
  constexpr float MARGE = 7;  // px du bord
  const float tx = fabsf(dx) > 0.001f ? (cx - MARGE) / fabsf(dx) : 1e6f;
  const float ty = fabsf(dy) > 0.001f ? (cy - MARGE) / fabsf(dy) : 1e6f;
  const float t = tx < ty ? tx : ty;
  const float px = cx + dx * t, py = cy + dy * t;
  const float nx = -dy, ny = dx;  // perpendiculaire
  auto triangle = [&](float pointe, float arriere, float demi, uint16_t c) {
    fillTriangle((int16_t)lroundf(px + dx * pointe), (int16_t)lroundf(py + dy * pointe),
                 (int16_t)lroundf(px - dx * arriere + nx * demi), (int16_t)lroundf(py - dy * arriere + ny * demi),
                 (int16_t)lroundf(px - dx * arriere - nx * demi), (int16_t)lroundf(py - dy * arriere - ny * demi), c);
  };
  triangle(5.5f, 4.5f, 5, 0);  // contour
  triangle(4, 3, 3.5f, couleur);
}

int16_t Toile::largeurTexte(const char* texte) const { return (int16_t)(strlen(texte) * 6 * textsize_x); }

}  // namespace noyau
