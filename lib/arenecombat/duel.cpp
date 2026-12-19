// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "duel.h"

#include <cmath>
#include <initializer_list>

namespace arenecombat {

using pixelroad::DEMI_LARGEUR;
using pixelroad::DEMI_LONGUEUR;
using pixelroad::PAS_S;
using pixelroad::Sol;

void Duel::commencer(const Monde& monde, const Arene& arene) {
  monde_ = &monde;
  arene_ = &arene;
  for (int k = 0; k < 2; k++) placer(k, arene.departs[k].x, arene.departs[k].y, arene.departs[k].angle);
  fuyard_ = -1;
  attente_ = reste_ = 0;
  evenements_ = eperonnees_ = 0;
}

void Duel::placer(int k, float x, float y, float angle) {
  Voiture& v = voitures_[k];
  v.x = x;
  v.y = y;
  v.angle = angle;
  v.vx = v.vy = 0;
  cachees_[k] = false;
}

bool Duel::changementDemande() const {
  return (cachees_[0] && cachees_[1]) || (fuyard_ >= 0 && attente_ >= DELAI_POURSUITE_S);
}

void Duel::changerArene(const Arene& suivante) {
  arene_ = &suivante;
  const int f = fuyard_ >= 0 ? fuyard_ : 0;
  placer(f, suivante.arrivees[0].x, suivante.arrivees[0].y, suivante.arrivees[0].angle);
  placer(1 - f, suivante.arrivees[1].x, suivante.arrivees[1].y, suivante.arrivees[1].angle);
  fuyard_ = -1;
  attente_ = reste_ = 0;
}

bool Duel::contreDecor(float x, float y, float angle) const {
  const float fx = sinf(angle), fy = -cosf(angle);  // avant
  const float rx = -fy, ry = fx;                     // droite
  for (float u : {-DEMI_LONGUEUR, 0.0f, DEMI_LONGUEUR})
    for (float w : {-DEMI_LARGEUR, 0.0f, DEMI_LARGEUR})
      if (!arene_->libre(x + u * fx + w * rx, y + u * fy + w * ry)) return true;
  return false;
}

// Deux rectangles tournés se chevauchent s'il n'existe aucun axe (les côtés de l'un ou de
// l'autre) sur lequel leurs ombres sont séparées
bool Duel::chevauchent(float x1, float y1, float a1, float x2, float y2, float a2) {
  const float dx = x2 - x1, dy = y2 - y1;
  constexpr float PORTEE = 2 * (DEMI_LONGUEUR + DEMI_LARGEUR);
  if (dx * dx + dy * dy > PORTEE * PORTEE) return false;
  const float axes[4][2] = {{sinf(a1), -cosf(a1)}, {cosf(a1), sinf(a1)}, {sinf(a2), -cosf(a2)}, {cosf(a2), sinf(a2)}};
  for (const auto& ax : axes) {
    // Demi-ombre d'un rectangle (avant f, droite r) sur l'axe
    auto ombre = [&](int k) {
      const float* f = axes[2 * k];
      const float* r = axes[2 * k + 1];
      return DEMI_LONGUEUR * fabsf(f[0] * ax[0] + f[1] * ax[1]) + DEMI_LARGEUR * fabsf(r[0] * ax[0] + r[1] * ax[1]);
    };
    if (fabsf(dx * ax[0] + dy * ax[1]) > ombre(0) + ombre(1)) return false;
  }
  return true;
}

bool Duel::contreAutre(int k, float x, float y, float angle) const {
  const int o = 1 - k;
  if (cachees_[o]) return false;
  const Voiture& v = voitures_[o];
  return chevauchent(x, y, angle, v.x, v.y, v.angle);
}

void Duel::pasVoiture(int k, const Commande& c) {
  Voiture& v = voitures_[k];
  const Sol sol = arene_->surPiste(v.x, v.y) ? Sol::TERRE : monde_->sol(v.x, v.y);
  const float angleAvant = v.angle;
  conduire(v, c, sol, PAS_S);
  // Tourner est aussi un déplacement : refusé s'il fait entrer la voiture dans un obstacle
  if (v.angle != angleAvant && (contreDecor(v.x, v.y, v.angle) || contreAutre(k, v.x, v.y, v.angle)))
    v.angle = angleAvant;
  float nx = v.x + v.vx * PAS_S, ny = v.y + v.vy * PAS_S;

  // Contre l'autre voiture : la vitesse le long de la ligne des centres se partage (chocs entre
  // masses égales), et la voiture ne bouge pas pendant ce pas
  const int o = 1 - k;
  if (contreAutre(k, nx, ny, v.angle)) {
    Voiture& w = voitures_[o];
    const bool dejaCollees = chevauchent(v.x, v.y, v.angle, w.x, w.y, w.angle);
    float ex = w.x - v.x, ey = w.y - v.y;
    const float d = sqrtf(ex * ex + ey * ey);
    if (d > 1e-3f) {
      ex /= d;
      ey /= d;
      // Vitesse de chacune vers l'autre
      const float versAutre = v.vx * ex + v.vy * ey, versMoi = -(w.vx * ex + w.vy * ey);
      const float rapprochement = versAutre + versMoi;
      if (rapprochement > 0) {
        vitesseChoc_ = fmaxf(vitesseChoc_, rapprochement);
        if (rapprochement >= VITESSE_EPERON && fabsf(versAutre - versMoi) >= ECART_EPERON)
          eperonnees_ |= 1 << (versAutre > versMoi ? o : k);
        const float j = (1 + RESTITUTION_CHOC) / 2 * rapprochement;
        v.vx -= j * ex;
        v.vy -= j * ey;
        w.vx += j * ex;
        w.vy += j * ey;
        if (rapprochement > VITESSE_CHOC_MIN) evenements_ |= EVT_CHOC;
      }
      // Déjà l'une dans l'autre (ne devrait pas arriver) : elle a le droit de s'éloigner
      const bool seloigne = (nx - v.x) * ex + (ny - v.y) * ey < 0;
      if (!(dejaCollees && seloigne)) return;
    } else if (!dejaCollees) {
      return;
    }
  }

  // Contre le décor : la voiture glisse le long (seulement en x, sinon seulement en y) ; si rien
  // ne passe, elle s'arrête et peut pivoter sur place
  if (contreDecor(nx, ny, v.angle)) {
    if (!contreDecor(nx, v.y, v.angle) && !contreAutre(k, nx, v.y, v.angle)) {
      ny = v.y;
      v.vy = 0;
    } else if (!contreDecor(v.x, ny, v.angle) && !contreAutre(k, v.x, ny, v.angle)) {
      nx = v.x;
      v.vx = 0;
    } else {
      v.vx = v.vy = 0;
      if (c.volant != 0 && c.gaz != 0) {
        const float angle = v.angle + c.volant * PIVOT_BLOQUEE * PAS_S * (c.gaz > 0 ? 1 : -1);
        if (!contreDecor(v.x, v.y, angle) && !contreAutre(k, v.x, v.y, angle)) v.angle = angle;
      }
      return;
    }
  }
  v.x = nx;
  v.y = ny;
  // Passée de l'autre côté de la sortie : cachée
  if (arene_->sorti(v.x, v.y)) {
    cachees_[k] = true;
    v.vx = v.vy = 0;
    if (fuyard_ < 0) {
      fuyard_ = k;
      attente_ = 0;
    }
    evenements_ |= EVT_SORTIE;
  }
}

void Duel::pas(const Commande commandes[2]) {
  if (changementDemande()) return;
  for (int k = 0; k < 2; k++)
    if (!cachees_[k]) pasVoiture(k, commandes[k]);
  if (fuyard_ >= 0) attente_ += PAS_S;
}

void Duel::actualiser(float dt, const Commande commandes[2]) {
  evenements_ = eperonnees_ = 0;
  vitesseChoc_ = 0;
  if (!arene_) return;
  if (dt > 0.1f) dt = 0.1f;  // image très longue : on ne rattrape pas plus de 0,1 s
  reste_ += dt;
  while (reste_ >= PAS_S) {
    pas(commandes);
    reste_ -= PAS_S;
  }
}

}  // namespace arenecombat
