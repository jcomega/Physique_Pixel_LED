// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_partie.h"

#include <cmath>
#include <initializer_list>

namespace aventure {

using namespace pixelroad;

float vitesseTank(Sol sol) {
  switch (sol) {
    case Sol::GRANDE_ROUTE: return 54;
    case Sol::ROUTE:
    case Sol::PONT: return 52;
    case Sol::CHEMIN:
    case Sol::BETON: return 50;
    case Sol::SABLE:
    case Sol::NEIGE: return 43;
    default: return 46;
  }
}

void Partie::commencer(const Monde& monde, uint32_t graine, const Lieu& cristal, const Base& base, int nbGardiens) {
  nbGardiens_ = nbGardiens > MAX_GARDIENS ? MAX_GARDIENS : nbGardiens;
  monde_ = &monde;
  base_ = base;
  cristal_ = place_ = cristal;
  etatCristal_ = EtatCristal::EN_PLACE;
  decor_.murs(base.x, base.y, BASE_DEMI_L, BASE_DEMI_H);
  graine_ = graine;
  duree_ = 0;
  retours_ = -1;
  sorti_ = false;
  repartir();
}

float Partie::distanceCristal() const { return hypotf(tank_.x - cristal_.x, tank_.y - cristal_.y); }
float Partie::distanceBase() const { return hypotf(tank_.x - base_.dx, tank_.y - base_.dy); }

void Partie::repartir() {
  retours_++;
  if (cristalPorte()) {
    etatCristal_ = dansZone() ? EtatCristal::EN_PLACE : EtatCristal::TOMBE;
    if (!dansZone()) {
      cristal_.x = tank_.x;
      cristal_.y = tank_.y;
    }
  }
  etat_ = Etat::ATTENTE;
  vies_ = VIES;
  reste_ = depuisDepart_ = 0;
  depuisBrulure_ = depuisCoup_ = 100;
  depuisDepannage_ = 100;
  depannages_ = 0;
  contactConnu_ = false;
  dansLaLave_ = false;
  evenements_ = 0;
  placer(base_.dx, base_.dy, 3.14159265f);  // dos au château
  lave_.commencer(graine_ + retours_, tank_.x, tank_.y);
  combat_.commencer(graine_ + retours_);
  combat_.paix(base_.dx, base_.dy, RAYON_PAIX);
  if (etatCristal_ == EtatCristal::EN_PLACE) {
    sorti_ = false;
    lave_.garder(place_.x, place_.y, place_.parcours);
    combat_.zone(place_.x, place_.y, RAYON_GARDE);
    for (int g = 0; g < nbGardiens_; g++) {
      const Point* p = place_.parcours.postes[g];
      combat_.ajouterGardien(p[0].x, p[0].y, p[1].x, p[1].y);
    }
  } else {  // tombé en route : autour de son lieu d'origine, la lave reste réveillée
    lave_.garder(place_.x, place_.y, place_.parcours);
    lave_.eveiller();
  }
}

bool Partie::dansZone() const { return hypotf(tank_.x - place_.x, tank_.y - place_.y) <= RAYON_ZONE; }

void Partie::placer(float x, float y, float angle) {
  tank_ = Voiture();
  tank_.x = x;
  tank_.y = y;
  tank_.angle = angle;
  vitesse_ = 0;
  sol_ = monde_->sol(x, y);
  decor_.commencer(*monde_, x, y);
}

void Partie::perdreVie() {
  if (--vies_ > 0) return;
  etat_ = Etat::FINI;
  evenements_ |= EVT_FIN;
  tank_.vx = tank_.vy = vitesse_ = 0;
}

bool Partie::tirer() { return etat_ == Etat::COURSE && combat_.tirer(tank_); }
bool Partie::poserMine() { return etat_ == Etat::COURSE && combat_.poser(tank_, decor_, lave_); }

bool Partie::memeCote(float x, float y) const {
  const float dx = x - tank_.x, dy = y - tank_.y, d = hypotf(dx, dy);
  for (float r = 8; r < d; r += 4)  // le tank peut être au bord de la lave
    if (lave_.brule(tank_.x + dx * r / d, tank_.y + dy * r / d)) return false;
  return true;
}

bool Partie::sur(float x, float y, int marge) {
  // Dans un parcours : ne fait pas passer un mur
  if (lave_.mode() == ModeLave::GARDE && dansZone() && !memeCote(x, y)) return false;
  if (enFuite() && hypotf(x - place_.x, y - place_.y) > RAYON_ZONE - 16) return false;  // pas pour s'enfuir
  const int32_t ci = Lave::caseDe(x), cj = Lave::caseDe(y);
  for (int32_t j = -marge; j <= marge; j++)
    for (int32_t i = -marge; i <= marge; i++)
      if (lave_.etat(ci + i, cj + j) >= Lave::ANNONCEE) return false;
  if (!combat_.degage(x, y)) return false;
  constexpr float D = 4;  // la place de repartir
  return libre(x, y) && libre(x + D, y) && libre(x - D, y) && libre(x, y + D) && libre(x, y - D);
}

bool Partie::depanner() {
  if (etat_ != Etat::COURSE || !contactConnu_ || depuisDepannage_ < DELAI_DEPANNAGE_S) return false;
  if (depuisContact_ > DEPANNAGE_APRES_CONTACT_S &&
      hypotf(tank_.x - xContact_, tank_.y - yContact_) >= DEPANNAGE_PRES_DU_CHOC)
    return false;
  // Redemandé peu après : plus loin du point précédent à chaque fois
  const bool encore = depannages_ > 0 && depuisDepannage_ < DEPANNAGE_REPETE_S;
  const float ecart = encore ? fminf(depannages_ * ECART_DEPANNAGES, ECART_DEPANNAGES_MAX) : 0;
  auto tropPres = [&](float x, float y) { return ecart > 0 && hypotf(x - xDepannage_, y - yDepannage_) < ecart; };
  auto poser = [this, encore](float x, float y, float angle) {
    const float ecart = remainderf(angle - tank_.angle, 2 * 3.14159265f);  // sens de la route le plus proche du sien
    if (fabsf(ecart) > 1.5707963f) angle += 3.14159265f;
    placer(x, y, angle);
    xDepannage_ = x;
    yDepannage_ = y;
    depannages_ = encore ? depannages_ + 1 : 1;
    depuisDepannage_ = 0;
    contactConnu_ = false;
  };
  const int32_t ci = (int32_t)floorf(tank_.x / CASE), cj = (int32_t)floorf(tank_.y / CASE);
  constexpr int POINTS = 8;  // par route : environ tous les 8 px
  // Du plus proche au plus loin, par anneaux de 8 px : d'abord le milieu d'une route (pas un pont)
  auto surRoute = [&](float debut, float fin) {
    const int32_t rayon = (int32_t)ceilf(fin / CASE);
    for (float r = debut; r < fin; r += 8)
      for (int32_t j = cj - rayon; j <= cj + rayon; j++)
        for (int32_t i = ci - rayon; i <= ci + rayon; i++)
          for (Axe axe : {HORIZONTALE, VERTICALE}) {
            Route route;
            if (!monde_->route(i, j, axe, route)) continue;
            for (int n = 0; n <= POINTS; n++) {
              const float u = (float)n / POINTS;
              float x, y, ax, ay, bx, by;
              Monde::point(route, u, x, y);
              const float d = hypotf(x - tank_.x, y - tank_.y);
              if (d < r || d >= r + 8 || tropPres(x, y)) continue;
              const Sol s = monde_->sol(x, y);
              if (!estRoute(s) || s == Sol::PONT || !sur(x, y, MARGE_LAVE_DEPANNAGE)) continue;
              Monde::point(route, fmaxf(0, u - 0.03f), ax, ay);
              Monde::point(route, fminf(1, u + 0.03f), bx, by);
              poser(x, y, atan2f(bx - ax, ay - by));
              return true;
            }
          }
    return false;
  };
  auto partout = [&](float debut, float fin, int marge) {  // n'importe quel endroit sûr
    for (float r = debut; r < fin; r += 8)
      for (int k = 0; k < 16; k++) {
        const float a = k * 3.14159265f / 8, x = tank_.x + r * sinf(a), y = tank_.y - r * cosf(a);
        if (tropPres(x, y) || !sur(x, y, marge)) continue;
        poser(x, y, a);
        return true;
      }
    return false;
  };
  return surRoute(DEPANNAGE_MIN, DEPANNAGE_MAX) || partout(DEPANNAGE_MIN, DEPANNAGE_MAX, MARGE_LAVE_DEPANNAGE) ||
         surRoute(DEPANNAGE_MAX, DEPANNAGE_LOIN) || partout(DEPANNAGE_MAX, DEPANNAGE_LOIN, MARGE_LAVE_DEPANNAGE) ||
         partout(DEPANNAGE_MIN, DEPANNAGE_LOIN, 1);
}

void Partie::pas(const Commande& c) {
  if (etat_ == Etat::FINI || etat_ == Etat::GAGNEE) return;
  if (etat_ == Etat::ATTENTE) {
    if (fabsf(c.gaz) <= 0.1f && fabsf(c.volant) <= 0.1f) return;
    etat_ = Etat::COURSE;
    evenements_ |= EVT_DEPART;
  }
  duree_ += PAS_S;
  depuisDepart_ += PAS_S;
  depuisBrulure_ += PAS_S;
  depuisCoup_ += PAS_S;
  depuisContact_ += PAS_S;
  depuisDepannage_ += PAS_S;
  sol_ = monde_->sol(tank_.x, tank_.y);
  dansLaLave_ = lave_.brule(tank_.x, tank_.y);
  if (dansLaLave_ && depuisBrulure_ >= BRULURE_S) {
    depuisBrulure_ = 0;
    evenements_ |= EVT_BRULE;
    perdreVie();
    if (etat_ == Etat::FINI) return;
  }
  tank_.angle = fmodf(tank_.angle + c.volant * ROTATION_TANK * PAS_S, 2 * 3.14159265f);
  const float voulue = c.gaz * vitesseTank(sol_) * (dansLaLave_ ? LAVE_RALENTIT : 1) * (c.gaz < 0 ? RECUL_TANK : 1);
  const float dv = ACCELERATION_TANK * PAS_S;
  vitesse_ += fmaxf(-dv, fminf(dv, voulue - vitesse_));
  tank_.vx = vitesse_ * sinf(tank_.angle);
  tank_.vy = -vitesse_ * cosf(tank_.angle);
  if (fabsf(vitesse_) < 0.5f) return;
  float nx = tank_.x + tank_.vx * PAS_S, ny = tank_.y + tank_.vy * PAS_S;
  auto passe = [this](float x, float y) { return !combat_.gene(tank_.x, tank_.y, x, y) && decor_.libre(x, y, lave_, true); };
  if (!passe(nx, ny)) {  // glisse le long de l'obstacle, en x ou en y
    xContact_ = tank_.x;
    yContact_ = tank_.y;
    depuisContact_ = 0;
    contactConnu_ = true;
    if (passe(nx, tank_.y)) {
      ny = tank_.y;
      tank_.vy = 0;
    } else if (passe(tank_.x, ny)) {
      nx = tank_.x;
      tank_.vx = 0;
    } else {
      tank_.vx = tank_.vy = vitesse_ = 0;
      return;
    }
  }
  tank_.x = nx;
  tank_.y = ny;
}

// Cactus sous le tank (x, y) : écrasés, gardés pour le dessin (ecrases())
void Partie::ecraser(float x, float y) {
  decor_.ecraser(x, y, [this](float cx, float cy) {
    if (nbEcrases_ == MAX_ECRASES_IMAGE) return;
    ecrasesX_[nbEcrases_] = cx;
    ecrasesY_[nbEcrases_++] = cy;
  });
}

void Partie::actualiser(float dt, const Commande& commande) {
  evenements_ = 0;
  nbEcrases_ = 0;
  if (!monde_) return;
  if (dt > 0.1f) dt = 0.1f;
  reste_ += dt;
  while (reste_ >= PAS_S) {
    pas(commande);
    reste_ -= PAS_S;
  }
  decor_.suivre(tank_.x, tank_.y);
  ecraser(tank_.x, tank_.y);
  if (etat_ == Etat::GAGNEE) lave_.actualiser(dt, *monde_, tank_.x, tank_.y, 0, 0);
  if (etat_ != Etat::COURSE) return;
  lave_.actualiser(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy);
  const float d = distanceCristal(), dBase = distanceBase();
  const bool aPrendre = etatCristal_ == EtatCristal::EN_PLACE || etatCristal_ == EtatCristal::TOMBE;
  if (aPrendre && d < RAYON_TANK + TOUCHE_CRISTAL) {
    if (etatCristal_ == EtatCristal::EN_PLACE) {
      lave_.eveiller();
      combat_.poursuite();
    }
    etatCristal_ = EtatCristal::PORTE;
    cristal_ = place_;
    evenements_ |= EVT_CRISTAL_PRIS;
  } else if (cristalPorte() && !sorti_ && !dansZone()) {  // la lave reste réveillée derrière lui
    sorti_ = true;
    evenements_ |= EVT_SORTI;
  }
  if (dBase < RAYON_DEPOT) {
    if (cristalPorte()) {
      etatCristal_ = EtatCristal::DEPOSE;
      etat_ = Etat::GAGNEE;
      lave_.eteindre();
      tank_.vx = tank_.vy = vitesse_ = 0;
      evenements_ |= EVT_CRISTAL_GAGNE;
    }
    if (vies_ < VIES || combat_.manque()) {
      vies_ = VIES;
      combat_.recharger();
      evenements_ |= EVT_RECHARGE;
    }
    if (etat_ == Etat::GAGNEE) return;
  }
  const bool paix = dBase < RAYON_PAIX;
  const int ennemis = paix || dansZone() || depuisDepart_ < PREMIER_ENNEMI_S ? 0
                      : cristalPorte() ? 2 : 1;  // on veut le lui reprendre
  combat_.actualiser(dt, *monde_, decor_, lave_, tank_, vies_, ennemis, 0, paix || depuisCoup_ < INTOUCHABLE_S);
  for (int k = 0; k < MAX_ENNEMIS; k++)
    if (combat_.ennemi(k).actif) ecraser(combat_.ennemi(k).tank.x, combat_.ennemi(k).tank.y);
  if ((combat_.evenements() & EVT_COEUR) && vies_ < VIES) vies_++;
  if (combat_.evenements() & EVT_COUP) {
    depuisCoup_ = 0;
    perdreVie();
  }
}

}  // namespace aventure
