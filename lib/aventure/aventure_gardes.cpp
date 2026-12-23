#include "aventure_gardes.h"

#include <cstring>

#include "aventure_forteresse.h"

namespace aventure {

using namespace pixelroad;

void garder(LieuxGardes& g, uint32_t graine, const RechercheLieu& recherche, const Postes& postes) {
  g.version = VERSION_LIEUX;
  g.graine = graine;
  g.nbPostes = postes.nb();
  for (int k = 0; k < NB_REGIONS; k++) {
    const Lieu& l = recherche.lieux()[k];
    const Parcours& p = l.parcours;
    LieuGarde& s = g.lieux[k];
    s = {l.x, l.y, l.angle, p.i0, p.j0, p.longueur, l.region, p.plan, p.quart, p.region, {}};
    memcpy(s.couloir, p.couloir, sizeof(s.couloir));
  }
  for (int k = 0; k < MAX_POSTES; k++) g.postes[k] = k < postes.nb() ? postes.poste(k) : Poste();
}

bool reprendre(const LieuxGardes& g, const Monde& monde, RechercheLieu& recherche, Postes& postes) {
  if (g.version != VERSION_LIEUX || g.graine != monde.graine() || g.nbPostes < 0 || g.nbPostes > MAX_POSTES) return false;
  for (int k = 0; k < NB_REGIONS; k++) {
    const LieuGarde& l = g.lieux[k];
    if ((int)l.region != k || monde.region(l.x, l.y) != l.region || !estRoute(monde.sol(l.x, l.y))) return false;
  }
  for (int k = 0; k < g.nbPostes; k++)
    if (monde.sol(g.postes[k].x, g.postes[k].y) != Sol::GRANDE_ROUTE) return false;
  recherche.reprendre(monde, [&g](int k, Lieu& l) {
    const LieuGarde& s = g.lieux[k];
    l.x = s.x;
    l.y = s.y;
    l.angle = s.angle;
    l.region = s.region;
    Parcours& p = l.parcours;
    p.i0 = s.i0;
    p.j0 = s.j0;
    p.longueur = s.longueur;
    poserPlan(s.plan % NB_PLANS, s.quart & 3, s.couleurs % NB_REGIONS, p);
    memcpy(p.couloir, s.couloir, sizeof(s.couloir));
  });
  postes.reprendre(monde, g.postes, g.nbPostes);
  return true;
}

}  // namespace aventure
