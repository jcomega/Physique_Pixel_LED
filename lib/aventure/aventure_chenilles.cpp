// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_chenilles.h"

#include <cmath>

namespace aventure {

using pixelroad::GenreTrace;
using pixelroad::Sol;

GenreTrace traceChenilles(const pixelroad::Voiture& v, Sol sol, float rotation) {
  if (sol == Sol::EAU || sol == Sol::PONT) return GenreTrace::AUCUNE;
  const bool pivote = fabsf(rotation) > PIVOT_TRACE;
  const bool glisse = pivote || fabsf(v.vitesseTravers()) > DERAPAGE_CHENILLE;
  const float vitesse = sqrtf(v.vx * v.vx + v.vy * v.vy);
  if (vitesse < 2 && !pivote) return GenreTrace::AUCUNE;
  switch (sol) {
    case Sol::HERBE:
    case Sol::CHAMP:
    case Sol::TERRE:
    case Sol::CHEMIN:
    case Sol::SABLE:
    case Sol::NEIGE:  // sols meubles
      return glisse ? GenreTrace::GOMME : GenreTrace::LEGERE;
    default:  // route, béton, glace
      return glisse ? GenreTrace::GOMME : GenreTrace::AUCUNE;
  }
}

PointsChenilles pointsChenilles(const pixelroad::Voiture& v) {
  const float fx = sinf(v.angle), fy = -cosf(v.angle);  // vers l'avant
  const float rx = cosf(v.angle), ry = sinf(v.angle);   // vers la droite
  const float cx = v.x - fx * ARRIERE_CHENILLE, cy = v.y - fy * ARRIERE_CHENILLE;
  const float ecarts[4] = {-ECART_CHENILLE - DEMI_LARGEUR_CHENILLE, -ECART_CHENILLE + DEMI_LARGEUR_CHENILLE,
                           ECART_CHENILLE - DEMI_LARGEUR_CHENILLE, ECART_CHENILLE + DEMI_LARGEUR_CHENILLE};
  PointsChenilles p;
  for (int k = 0; k < 4; k++) {
    p.x[k] = cx + rx * ecarts[k];
    p.y[k] = cy + ry * ecarts[k];
  }
  return p;
}

}  // namespace aventure
