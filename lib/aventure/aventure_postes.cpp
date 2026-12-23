// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_postes.h"

#include <cmath>
#include <initializer_list>

#include "aventure_decor.h"
#include "dessin_armes.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr int32_t ANNEAU_POSTES = 36;  // cases autour de la base : jusqu'aux cristaux les plus lointains

// Un tank tient là pour de bon : ni eau, ni route, ni objet (cactus compris), 1 px de marge
bool placeLibre(const Monde& monde, float x, float y) {
  const float r = RAYON_TANK + 1;
  for (int k = 0; k < 8; k++) {
    const Sol s = monde.sol(x + r * cosf(k * 0.7853982f), y + r * sinf(k * 0.7853982f));
    if (s == Sol::EAU || estRoute(s)) return false;
  }
  Objet objets[MAX_OBJETS];
  for (int32_t j = (int32_t)floorf((y - r) / CASE); j <= (int32_t)floorf((y + r) / CASE); j++)
    for (int32_t i = (int32_t)floorf((x - r) / CASE); i <= (int32_t)floorf((x + r) / CASE); i++) {
      const int n = monde.objets(i, j, objets);
      for (int k = 0; k < n; k++) {
        const Objet& o = objets[k];
        if (o.bloquant && fabsf(x - o.x) < r + o.demiL && fabsf(y - o.y) < r + (o.rond ? o.demiL : o.demiH)) return false;
      }
    }
  return true;
}
}  // namespace

void Postes::vider() {
  monde_ = nullptr;
  nb_ = 0;
}

void Postes::commencer(const Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux) {
  monde_ = &monde;
  xBase_ = xBase;
  yBase_ = yBase;
  lieux_ = lieux;
  nbLieux_ = nbLieux;
  nb_ = 0;
  anneau_ = 1;
  rang_ = 0;
}

void Postes::reprendre(const Monde& monde, const Poste* postes, int nb) {
  monde_ = &monde;
  lieux_ = nullptr;
  nbLieux_ = 0;
  nb_ = nb;
  anneau_ = ANNEAU_POSTES + 1;
  for (int k = 0; k < nb; k++) {
    postes_[k] = postes[k];
    postes_[k].ouvert = false;
  }
}

bool Postes::placer(const Route& r, float u) {
  Poste p;
  p.horizontale = r.axe == HORIZONTALE;
  Monde::point(r, u, p.x, p.y);
  for (float d : {-6.0f, 0.0f, 6.0f})
    if (monde_->sol(p.x + (p.horizontale ? d : 0), p.y + (p.horizontale ? 0 : d)) != Sol::GRANDE_ROUTE) return false;
  for (float cote : {ECART_SENTINELLE, -ECART_SENTINELLE}) {
    p.tx = p.x + (p.horizontale ? 0 : cote);
    p.ty = p.y + (p.horizontale ? cote : 0);
    if (!placeLibre(*monde_, p.tx, p.ty)) continue;
    postes_[nb_++] = p;
    return true;
  }
  return false;
}

void Postes::examiner(int32_t i, int32_t j, Axe axe) {
  Route r;
  if (nb_ == MAX_POSTES || !monde_->route(i, j, axe, r) || r.type != TypeRoute::GRANDE) return;
  float x, y;
  Monde::point(r, 0.5f, x, y);
  if (hypotf(x - xBase_, y - yBase_) < POSTE_LOIN_BASE) return;
  for (int k = 0; k < nbLieux_; k++)
    if (hypotf(x - lieux_[k].x, y - lieux_[k].y) < POSTE_LOIN_CRISTAL) return;
  for (int k = 0; k < nb_; k++)
    if (hypotf(x - postes_[k].x, y - postes_[k].y) < ENTRE_POSTES + CASE / 2) return;
  float ax, ay, bx, by;
  Monde::point(r, 0, ax, ay);
  Monde::point(r, 1, bx, by);
  if (monde_->region(ax, ay) == monde_->region(bx, by)) return;
  for (float u : {0.5f, 0.35f, 0.65f})
    if (placer(r, u)) return;
}

bool Postes::avancer() {
  if (!monde_ || anneau_ > ANNEAU_POSTES) return false;
  const int32_t r = anneau_, cote = 2 * r, bord = rang_ / cote, le = rang_ % cote - r;
  const int32_t i = (int32_t)floorf(xBase_ / CASE) + (bord == 0 ? le : bord == 1 ? r : bord == 2 ? -le : -r);
  const int32_t j = (int32_t)floorf(yBase_ / CASE) + (bord == 0 ? -r : bord == 1 ? le : bord == 2 ? r : -le);
  examiner(i, j, HORIZONTALE);
  examiner(i, j, VERTICALE);
  if (++rang_ == 8 * r) {
    rang_ = 0;
    anneau_++;
  }
  return anneau_ <= ANNEAU_POSTES;
}

int Postes::proche(float x, float y, float rayon) const {
  int k = -1;
  for (int n = 0; n < nb_; n++) {
    if (postes_[n].ouvert) continue;
    const float d = hypotf(x - postes_[n].x, y - postes_[n].y);
    if (d >= rayon) continue;
    rayon = d;
    k = n;
  }
  return k;
}

void Postes::dessiner(uint16_t* image, int L, int H, int32_t ox, int32_t oy) const {
  constexpr uint16_t ROUGE = 0xE104, BLANC = 0xFFFF, POTEAU = 0x4208;
  constexpr int DEMI = (int)BARRIERE_DEMI_L, E = (int)BARRIERE_DEMI_E;
  for (int n = 0; n < nb_; n++) {
    const Poste& p = postes_[n];
    const int x = (int)floorf(p.x) - ox, y = (int)floorf(p.y) - oy;
    if (x < -DEMI - 2 || x > L + DEMI + 2 || y < -DEMI - 2 || y > H + DEMI + 2) continue;
    // De a à b en travers de la route
    auto bande = [&](int a, int b, int epais, uint16_t couleur) {
      if (p.horizontale) arenecombat::remplirRect(image, L, H, x - epais, y + a, 2 * epais, b - a, couleur);
      else arenecombat::remplirRect(image, L, H, x + a, y - epais, b - a, 2 * epais, couleur);
    };
    if (!p.ouvert)
      for (int k = 0; k < 6; k++) bande(-DEMI + 3 * k, -DEMI + 3 * k + 3, E, k % 2 ? BLANC : ROUGE);
    bande(-DEMI - 1, -DEMI + 1, E + 1, POTEAU);
    bande(DEMI - 1, DEMI + 1, E + 1, POTEAU);
  }
}

}  // namespace aventure
