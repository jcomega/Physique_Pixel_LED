// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_lieux.h"

#include <cmath>
#include <initializer_list>

#include "aventure_montagne.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr int EAU_MAX = 3;          // points d'eau tolérés sur les 16 testés autour
}  // namespace

void RechercheLieu::commencer(const Monde& monde, float x0, float y0, uint8_t voulues, float dMin, const Lieu* eviter,
                              int nbEviter, bool forteresse) {
  forteresse_ = forteresse;
  dMin_ = dMin;
  eviter_ = eviter;
  nbEviter_ = nbEviter;
  monde_ = &monde;
  x0_ = x0;
  y0_ = y0;
  anneau_ = (int32_t)(dMin / CASE / 1.42f);  // coin de cet anneau : à dMin
  rang_ = 0;
  voulues_ = manquent_ = voulues;
}

bool RechercheLieu::examiner(int32_t i, int32_t j, Axe axe) {
  Route r;
  if (!monde_->route(i, j, axe, r) || r.type == TypeRoute::GRANDE) return false;
  float x, y;
  Monde::point(r, 0.5f, x, y);
  if (hypotf(x - x0_, y - y0_) < dMin_) return false;
  for (int k = 0; k < nbEviter_; k++)
    if (hypotf(x - eviter_[k].x, y - eviter_[k].y) < ENTRE_CRISTAUX) return false;
  const Region region = monde_->region(x, y);
  if (!(manquent_ >> (int)region & 1)) return false;
  for (int k = 0; k < NB_REGIONS; k++)
    if (((voulues_ & ~manquent_) >> k & 1) && hypotf(x - lieux_[k].x, y - lieux_[k].y) < ENTRE_CRISTAUX) return false;
  int eau = 0;
  for (int k = 0; k < 8; k++) {
    const float ux = cosf(k * 0.7853982f), uy = sinf(k * 0.7853982f);
    for (float d : {16.0f, 32.0f}) eau += monde_->sol(x + ux * d, y + uy * d) == Sol::EAU;
  }
  if (eau > EAU_MAX) return false;
  int hors = 0;
  for (int k = 0; k < 16; k++)
    for (float d : {100.0f, 68.0f, 36.0f})
      if (monde_->region(x + cosf(k * 0.3926991f) * d, y + sinf(k * 0.3926991f) * d) != region && ++hors > HORS_REGION)
        return false;
  float ax, ay, bx, by;
  for (float u = 0; u <= 1; u += 0.125f) {  // pas de pont sur toute la longueur
    Monde::point(r, u, ax, ay);
    if (monde_->sol(ax, ay) == Sol::PONT) return false;
  }
  if (!forteresse_ && !placeMontagne(*monde_, x, y)) return false;
  Lieu& lieu = lieux_[(int)region];
  if (!preparerParcours(*monde_, x, y, lieu.parcours, atelier_, forteresse_)) return false;
  Monde::point(r, 0.47f, ax, ay);
  Monde::point(r, 0.53f, bx, by);
  lieu.region = region;
  lieu.x = x;
  lieu.y = y;
  lieu.angle = atan2f(bx - ax, ay - by);
  manquent_ &= ~(1 << (int)region);
  return true;
}

bool RechercheLieu::avancer() {
  if (!monde_ || manquent_ == 0 || anneau_ > ANNEAU_MAX) return false;
  const int32_t r = anneau_, cote = 2 * r, total = 8 * r;
  // Première case de l'anneau tirée de la graine : pas toujours du même côté du départ
  const int32_t k = (int32_t)((monde_->graine() * 2654435769u >> 8) % (uint32_t)total + rang_) % total;
  const int32_t bord = k / cote, le = k % cote - r;
  int32_t i = bord == 0 ? le : bord == 1 ? r : bord == 2 ? -le : -r;
  int32_t j = bord == 0 ? -r : bord == 1 ? le : bord == 2 ? r : -le;
  i += (int32_t)floorf(x0_ / CASE);
  j += (int32_t)floorf(y0_ / CASE);
  if (!examiner(i, j, HORIZONTALE)) examiner(i, j, VERTICALE);
  if (++rang_ == total) {
    rang_ = 0;
    anneau_++;
  }
  return manquent_ != 0;
}

}  // namespace aventure
