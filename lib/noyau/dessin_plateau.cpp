#include "dessin_plateau.h"

namespace noyau {

void dessinerGrille(Ecran& ecran, const plateau::Geometrie& g, uint16_t couleur) {
  auto& gfx = ecran.gfx();
  const int debut = g.bord(0), fin = g.bord(g.cases), longueur = fin - debut + 1;
  for (int k = 0; k <= g.cases; k++) {
    gfx.drawFastHLine(debut, g.bord(k), longueur, couleur);
    gfx.drawFastVLine(g.bord(k), debut, longueur, couleur);
  }
}

void remplirCase(Ecran& ecran, const plateau::Geometrie& g, plateau::Case c, uint16_t couleur) {
  const int x0 = g.bord(c.x) + 1, y0 = g.bord(c.y) + 1;
  ecran.gfx().fillRect(x0, y0, g.bord(c.x + 1) - x0, g.bord(c.y + 1) - y0, couleur);
}

}  // namespace noyau
