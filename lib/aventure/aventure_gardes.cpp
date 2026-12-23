#include "aventure_gardes.h"

namespace aventure {

using namespace pixelroad;

void garder(LieuxGardes& g, uint32_t graine, const RechercheLieu& recherche, const Postes& postes) {
  g.version = VERSION_LIEUX;
  g.graine = graine;
  g.nbPostes = postes.nb();
  for (int k = 0; k < NB_REGIONS; k++) g.lieux[k] = recherche.lieux()[k];
  for (int k = 0; k < MAX_POSTES; k++) g.postes[k] = k < postes.nb() ? postes.poste(k) : Poste();
}

bool reprendre(const LieuxGardes& g, const Monde& monde, RechercheLieu& recherche, Postes& postes) {
  if (g.version != VERSION_LIEUX || g.graine != monde.graine() || g.nbPostes < 0 || g.nbPostes > MAX_POSTES) return false;
  for (int k = 0; k < NB_REGIONS; k++) {
    const Lieu& l = g.lieux[k];
    if ((int)l.region != k || monde.region(l.x, l.y) != l.region || !estRoute(monde.sol(l.x, l.y))) return false;
  }
  for (int k = 0; k < g.nbPostes; k++)
    if (monde.sol(g.postes[k].x, g.postes[k].y) != Sol::GRANDE_ROUTE) return false;
  recherche.reprendre(monde, g.lieux);
  postes.reprendre(monde, g.postes, g.nbPostes);
  return true;
}

}  // namespace aventure
