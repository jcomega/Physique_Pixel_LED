// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "survie.h"

#include <cmath>
#include <initializer_list>

namespace laverush {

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

void Survie::commencer(const Monde& monde, uint32_t graineLave) {
  monde_ = &monde;
  const Depart d = monde.depart();
  etat_ = Etat::ATTENTE;
  vies_ = VIES;
  duree_ = reste_ = 0;
  depuisBrulure_ = depuisCoup_ = 100;
  depuisDepannage_ = 100;
  depannages_ = 0;
  contactConnu_ = false;
  dansLaLave_ = false;
  evenements_ = 0;
  decor_.reconstruire();
  placer(d.x, d.y, d.angle);
  lave_.commencer(graineLave, d.x, d.y);
  combat_.commencer(graineLave);
}

void Survie::placer(float x, float y, float angle) {
  tank_ = Voiture();
  tank_.x = x;
  tank_.y = y;
  tank_.angle = angle;
  vitesse_ = 0;
  sol_ = monde_->sol(x, y);
  decor_.commencer(*monde_, x, y);
}

void Survie::perdreVie() {
  if (--vies_ > 0) return;
  etat_ = Etat::FINI;
  evenements_ |= EVT_FIN;
  tank_.vx = tank_.vy = vitesse_ = 0;
}

bool Survie::tirer() { return etat_ == Etat::COURSE && combat_.tirer(tank_); }
bool Survie::poserMine() { return etat_ == Etat::COURSE && combat_.poser(tank_, decor_, lave_); }

bool Survie::sur(float x, float y, int marge) {
  const int32_t ci = Lave::caseDe(x), cj = Lave::caseDe(y);
  for (int32_t j = -marge; j <= marge; j++)
    for (int32_t i = -marge; i <= marge; i++)
      if (lave_.etat(ci + i, cj + j) >= Lave::ANNONCEE) return false;
  if (!combat_.degage(x, y)) return false;
  constexpr float D = 4;  // la place de repartir
  return libre(x, y) && libre(x + D, y) && libre(x - D, y) && libre(x, y + D) && libre(x, y - D);
}

bool Survie::depanner() {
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

void Survie::pas(const Commande& c) {
  if (etat_ == Etat::FINI) return;
  if (etat_ == Etat::ATTENTE) {
    if (fabsf(c.gaz) <= 0.1f && fabsf(c.volant) <= 0.1f) return;
    etat_ = Etat::COURSE;
    evenements_ |= EVT_DEPART;
  }
  duree_ += PAS_S;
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
  ralenti_ = fmaxf(0, ralenti_ - PAS_S);
  tank_.angle = fmodf(tank_.angle + c.volant * ROTATION_TANK * PAS_S, 2 * 3.14159265f);
  const float voulue = c.gaz * vitesseTank(sol_) * (dansLaLave_ ? LAVE_RALENTIT : 1) * (ralenti_ > 0 ? ARBRE_RALENTIT : 1) * (c.gaz < 0 ? RECUL_TANK : 1);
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

// Cactus, arbres et buissons sous le tank (x, y) : écrasés, gardés pour le dessin (ecrases())
bool Survie::ecraser(float x, float y) {
  bool arbre = false;
  decor_.ecraser(x, y, [this, &arbre](float cx, float cy, pixelroad::TypeObjet type) {
    arbre |= type == pixelroad::TypeObjet::ARBRE || type == pixelroad::TypeObjet::SAPIN;
    if (nbEcrases_ == MAX_ECRASES_IMAGE) return;
    ecrasesType_[nbEcrases_] = type;
    ecrasesX_[nbEcrases_] = cx;
    ecrasesY_[nbEcrases_++] = cy;
  });
  return arbre;
}

void Survie::actualiser(float dt, const Commande& commande) {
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
  if (etat_ != Etat::COURSE) ralenti_ = 0;
  if (ecraser(tank_.x, tank_.y)) {
    if (ralenti_ <= 0) {
      vitesse_ *= ARBRE_RALENTIT;
      tank_.vx *= ARBRE_RALENTIT;
      tank_.vy *= ARBRE_RALENTIT;
    }
    ralenti_ = RALENTI_ARBRE_S;
    evenements_ |= EVT_ARBRE;
  }
  if (etat_ != Etat::COURSE) return;
  lave_.actualiser(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy, duree_);
  combat_.actualiser(dt, *monde_, decor_, lave_, tank_, vies_, duree_, depuisCoup_ < INTOUCHABLE_S);
  for (int k = 0; k < MAX_ENNEMIS; k++)
    if (combat_.ennemi(k).actif && ecraser(combat_.ennemi(k).tank.x, combat_.ennemi(k).tank.y)) combat_.freiner(k);
  if ((combat_.evenements() & EVT_COEUR) && vies_ < VIES) vies_++;
  if (combat_.evenements() & EVT_COUP) {
    depuisCoup_ = 0;
    perdreVie();
  }
}

}  // namespace laverush
