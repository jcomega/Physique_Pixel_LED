// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_decor.h"

#include <cmath>

#include "aventure_boss.h"

namespace aventure {

using namespace pixelroad;

namespace {
// 8 points du bord du disque
constexpr float R = RAYON_TANK, D = RAYON_TANK * 0.7071f;
const float POINTS[8][2] = {{R, 0}, {D, D}, {0, R}, {-D, D}, {-R, 0}, {-D, -D}, {0, -R}, {D, -D}};
}  // namespace

int32_t Decor::caseMonde(float v) { return (int32_t)floorf(v / CASE); }

bool Decor::estEcrase(float x, float y) const {
  for (int k = 0; k < nbEcrases_; k++)
    if (ecrasesX_[k] == x && ecrasesY_[k] == y) return true;
  return false;
}

bool Decor::estRuine(float x, float y) const {
  for (int k = 0; k < nbRuines_; k++)
    if (ruinesX_[k] == x && ruinesY_[k] == y) return true;
  return false;
}

void Decor::reconstruire() {
  nbRuines_ = prochaineRuine_ = nbAbimees_ = prochaineAbimee_ = nbChutes_ = 0;
}

void Decor::ecrouler(const Objet& o) {
  ruinesX_[prochaineRuine_] = o.x;
  ruinesY_[prochaineRuine_] = o.y;
  prochaineRuine_ = (prochaineRuine_ + 1) % MAX_RUINES;
  if (nbRuines_ < MAX_RUINES) nbRuines_++;
  if (nbChutes_ < MAX_CHUTES) chutes_[nbChutes_++] = o;
}

int Decor::toucherMaison(float x, float y, int tirs) {
  const CaseDecor* c = trouver(caseMonde(x), caseMonde(y));  // un objet est toujours dans sa case
  if (!c) return 0;
  for (int k = 0; k < c->nb; k++) {
    const Objet& o = c->objets[k];
    if (!batiment(o.type) || fabsf(x - o.x) >= o.demiL || fabsf(y - o.y) >= o.demiH || estRuine(o.x, o.y)) continue;
    if (cache(o.x, o.y)) continue;
    int n = 0;
    while (n < nbAbimees_ && (abimeesX_[n] != o.x || abimeesY_[n] != o.y)) n++;
    if (n == nbAbimees_) {  // premier tir sur elle
      if (nbAbimees_ < MAX_ABIMEES) nbAbimees_++;
      else {
        n = prochaineAbimee_;
        prochaineAbimee_ = (prochaineAbimee_ + 1) % MAX_ABIMEES;
      }
      abimeesX_[n] = o.x;
      abimeesY_[n] = o.y;
      tirs_[n] = 0;
    }
    tirs_[n] = (uint8_t)(tirs_[n] + tirs > TIRS_MAISON ? TIRS_MAISON : tirs_[n] + tirs);
    if (tirs_[n] < TIRS_MAISON) return 1;
    ecrouler(o);
    return 2;
  }
  return 0;
}

int Decor::demolir(float x, float y, float rayon) {
  int nb = 0;
  for (const auto& c : cases_) {
    if (!c.valide) continue;
    for (int k = 0; k < c.nb; k++) {
      const Objet& o = c.objets[k];
      if (!batiment(o.type) || estRuine(o.x, o.y) || cache(o.x, o.y)) continue;
      const float dx = fmaxf(0, fabsf(x - o.x) - o.demiL), dy = fmaxf(0, fabsf(y - o.y) - o.demiH);
      if (dx * dx + dy * dy >= rayon * rayon) continue;
      ecrouler(o);
      nb++;
    }
  }
  return nb;
}

void Decor::commencer(const Monde& monde, float x, float y) {
  monde_ = &monde;
  for (auto& c : cases_) c.valide = false;
  nbEcrases_ = prochainEcrase_ = 0;
  ci_ = caseMonde(x);
  cj_ = caseMonde(y);
  if (cratere_) return;
  for (int32_t j = -1; j <= 1; j++)
    for (int32_t i = -1; i <= 1; i++) exiger(ci_ + i, cj_ + j);
}

const Decor::CaseDecor* Decor::trouver(int32_t i, int32_t j) const {
  for (const auto& c : cases_)
    if (c.valide && c.i == i && c.j == j) return &c;
  return nullptr;
}

const Decor::CaseDecor& Decor::exiger(int32_t i, int32_t j) {
  if (const CaseDecor* c = trouver(i, j)) return *c;
  CaseDecor* place = &cases_[0];
  for (auto& c : cases_)
    if (!c.valide || c.i < ci_ - RAYON || c.i > ci_ + RAYON || c.j < cj_ - RAYON || c.j > cj_ + RAYON) place = &c;
  place->i = i;
  place->j = j;
  place->nb = monde_->objets(i, j, place->objets);
  place->valide = true;
  return *place;
}

void Decor::suivre(float x, float y) {
  if (cratere_) return;
  ci_ = caseMonde(x);
  cj_ = caseMonde(y);
  for (int32_t r = 0; r <= RAYON; r++)
    for (int32_t j = -r; j <= r; j++)
      for (int32_t i = -r; i <= r; i++)
        if (!trouver(ci_ + i, cj_ + j)) {
          exiger(ci_ + i, cj_ + j);
          return;
        }
}

bool Decor::connu(float x, float y) const {
  if (cratere_) return true;
  for (int32_t j = caseMonde(y - R); j <= caseMonde(y + R); j++)
    for (int32_t i = caseMonde(x - R); i <= caseMonde(x + R); i++)
      if (!trouver(i, j)) return false;
  return true;
}

bool Decor::libre(float x, float y, const Lave& lave, bool roule) {
  if (cratere_) return cratere_->libre(x, y, R) && !(boss_ && boss_->contact(x, y, R));
  if (lMur_ > 0) {
    const float dx = fmaxf(0, fabsf(x - xMur_) - lMur_), dy = fmaxf(0, fabsf(y - yMur_) - hMur_);
    if (dx * dx + dy * dy < R * R) return false;
  }
  if (lBar_ > 0) {
    const float dx = fmaxf(0, fabsf(x - xBar_) - lBar_), dy = fmaxf(0, fabsf(y - yBar_) - hBar_);
    if (dx * dx + dy * dy < R * R) return false;
  }
  if (fort_ && fort_->touchePierre(x, y, R, pontLeve_)) return false;
  if (montagne_ && toucheMontagne(x - xMont_, y - yMont_, R, grotte_)) return false;
  for (int k = 0; k < nbBat_; k++) {
    const float dx = fmaxf(0, fabsf(x - xBat_[k]) - lBat_), dy = fmaxf(0, fabsf(y - yBat_[k]) - hBat_);
    if (dx * dx + dy * dy < R * R) return false;
  }
  for (const auto& p : POINTS)
    if (sol(x + p[0], y + p[1]) == Sol::EAU && !(fort_ && fort_->enceinteEn(x + p[0], y + p[1]))) return false;
  for (int32_t j = caseMonde(y - R); j <= caseMonde(y + R); j++)
    for (int32_t i = caseMonde(x - R); i <= caseMonde(x + R); i++) {
      const CaseDecor& c = exiger(i, j);
      for (int k = 0; k < c.nb; k++) {
        const Objet& o = c.objets[k];
        if (!o.bloquant || (ecrasable(o.type) && (roule || estEcrase(o.x, o.y)))) continue;
        if (batiment(o.type) && estRuine(o.x, o.y)) continue;
        if (cache(o.x, o.y)) continue;
        float dx = fabsf(x - o.x), dy = fabsf(y - o.y), r = R;
        if (o.rond) r += o.demiL;
        else {
          dx = fmaxf(0, dx - o.demiL);
          dy = fmaxf(0, dy - o.demiH);
        }
        if (dx * dx + dy * dy < r * r && !lave.brule(o.x, o.y)) return false;
      }
    }
  return true;
}

bool Decor::arreteObus(float x, float y, const Lave& lave) const {
  if (cratere_) return cratere_->dur(x, y);
  if (fabsf(x - xMur_) < lMur_ && fabsf(y - yMur_) < hMur_) return true;
  if (surBarriere(x, y)) return true;
  if (montagne_ && surMontagne(x - xMont_, y - yMont_, grotte_)) return true;
  for (int k = 0; k < nbBat_; k++)
    if (fabsf(x - xBat_[k]) < lBat_ && fabsf(y - yBat_[k]) < hBat_) return true;
  if (fort_ && fort_->dureEn(x, y, pontLeve_)) return true;
  const CaseDecor* c = trouver(caseMonde(x), caseMonde(y));  // un objet est toujours dans sa case
  if (!c) return false;
  for (int k = 0; k < c->nb; k++) {
    const Objet& o = c->objets[k];
    if (!o.bloquant || (ecrasable(o.type) && estEcrase(o.x, o.y))) continue;
    if (batiment(o.type) && estRuine(o.x, o.y)) continue;
    if (cache(o.x, o.y)) continue;
    const float dx = x - o.x, dy = y - o.y;
    const bool dedans = o.rond ? dx * dx + dy * dy < o.demiL * o.demiL : fabsf(dx) < o.demiL && fabsf(dy) < o.demiH;
    if (dedans && !lave.brule(o.x, o.y)) return true;
  }
  return false;
}

}  // namespace aventure
