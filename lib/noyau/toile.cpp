#include "toile.h"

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

int16_t Toile::largeurTexte(const char* texte) const { return (int16_t)(strlen(texte) * 6 * textsize_x); }

}  // namespace noyau
