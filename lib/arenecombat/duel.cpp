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

const pixelroad::Adherence& adherenceCombat(Sol sol) {
  static const pixelroad::Adherence TABLE[] = {
      {68, 1.0f, 30},    // GRANDE_ROUTE
      {62, 1.0f, 30},    // ROUTE
      {56, 0.95f, 12},   // CHEMIN
      {62, 1.0f, 30},    // PONT
      {56, 0.95f, 25},   // BETON
      {50, 0.9f, 10},    // HERBE (Pixel Road : 28)
      {48, 0.9f, 9},     // CHAMP (26)
      {52, 0.9f, 8},     // TERRE (40)
      {44, 0.85f, 7},    // SABLE (18)
      {48, 0.85f, 4},    // NEIGE (32)
      {50, 0.6f, 1.2f},  // GLACE
      {0, 0, 30},        // EAU (infranchissable)
  };
  static_assert(sizeof(TABLE) / sizeof(TABLE[0]) == (int)Sol::NB, "une ligne par sol");
  return TABLE[(int)sol];
}

void Duel::commencer(const Monde& monde, const Arene& arene) {
  monde_ = &monde;
  arene_ = &arene;
  for (int k = 0; k < 2; k++) placer(k, arene.departs[k].x, arene.departs[k].y, arene.departs[k].angle);
  fuyard_ = -1;
  attente_ = reste_ = 0;
  evenements_ = 0;
  delaiDepannage_[0] = delaiDepannage_[1] = 0;
}

void Duel::placer(int k, float x, float y, float angle) {
  Voiture& v = voitures_[k];
  v.x = x;
  v.y = y;
  v.angle = angle;
  v.vx = v.vy = 0;
  cachees_[k] = false;
  contacts_[k] = Contact();
  ralenti_[k] = 0;
}

void Duel::freiner(int k) {
  if (ralenti_[k] <= 0) {
    voitures_[k].vx *= ARBRE_RALENTIT;
    voitures_[k].vy *= ARBRE_RALENTIT;
  }
  ralenti_[k] = RALENTI_ARBRE_S;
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

bool Duel::depanner(int k, const Place* eviter, int nbEviter) {
  const Voiture v = voitures_[k];
  const Contact& c = contacts_[k];
  if (cachees_[k] || delaiDepannage_[k] > 0 || c.depuis < 0) return false;
  if (c.depuis > DEPANNAGE_APRES_CONTACT_S && hypotf(v.x - c.x, v.y - c.y) >= DEPANNAGE_PRES_DU_CHOC) return false;
  constexpr float HUITIEME = 3.14159265f / 4;
  // La voiture y tient dans les 8 directions et dans la sienne
  auto tient = [&](float x, float y) {
    for (int o = 0; o < 8; o++)
      if (contreDecor(x, y, o * HUITIEME)) return false;
    return !contreDecor(x, y, v.angle);
  };
  // Cercles de plus en plus grands (points espacés d'environ 2 px) : le premier endroit d'où la
  // sortie est accessible, hors des ponts, avec la place de tourner en roulant ; à défaut, le
  // premier où elle peut au moins tourner sur place
  float sx = 0, sy = 0;
  bool secours = false;
  for (float r = 0; r < COTE_ARENE; r += 2) {
    const int n = r < 1 ? 1 : (int)(3.14159265f * r);
    for (int p = 0; p < n; p++) {
      const float a = p * 2 * 3.14159265f / n, x = v.x + r * cosf(a), y = v.y + r * sinf(a);
      if (!arene_->accessible(x, y)) continue;
      const Voiture& autre = voitures_[1 - k];
      bool libre = cachees_[1 - k] || hypotf(autre.x - x, autre.y - y) >= ECART_DEPANNAGE;
      for (int m = 0; m < nbEviter && libre; m++) libre = hypotf(eviter[m].x - x, eviter[m].y - y) >= ECART_DEPANNAGE;
      if (!libre || !tient(x, y)) continue;
      const Sol sol = monde_->sol(x, y);
      if (sol == Sol::PONT || sol == Sol::EAU) continue;  // pont, ou planches de la piste sur l'eau
      constexpr float M = MARGE_DEPANNAGE;
      if (tient(x + M, y) && tient(x - M, y) && tient(x, y + M) && tient(x, y - M)) {
        placer(k, x, y, v.angle);
        delaiDepannage_[k] = DELAI_DEPANNAGE_S;
        return true;
      }
      if (!secours) {
        secours = true;
        sx = x;
        sy = y;
      }
    }
  }
  if (!secours) return false;
  placer(k, sx, sy, v.angle);
  delaiDepannage_[k] = DELAI_DEPANNAGE_S;
  return true;
}

// Tourner est aussi un déplacement : s'il fait entrer le tank dans le décor, il s'en écarte au plus près ; contre
// l'autre tank, ou sans place, il ne tourne pas
void Duel::pivoter(int k, float volant) {
  if (volant == 0) return;
  Voiture& v = voitures_[k];
  const float angle = fmodf(v.angle + volant * ROTATION_TANK * PAS_S, 2 * 3.14159265f);
  auto essayer = [&](float x, float y) {
    if (contreDecor(x, y, angle) || contreAutre(k, x, y, angle) || arene_->sorti(x, y)) return false;
    v.x = x;
    v.y = y;
    v.angle = angle;
    return true;
  };
  if (essayer(v.x, v.y)) return;
  for (float r = 0.5f; r <= ECART_PIVOT_MAX; r += 0.5f)
    for (int o = 0; o < 8; o++) {
      const float a = o * 3.14159265f / 4;
      if (essayer(v.x + r * sinf(a), v.y - r * cosf(a))) return;
    }
}

void Duel::pasVoiture(int k, const Commande& c) {
  Voiture& v = voitures_[k];
  const Sol sol = arene_->surPiste(v.x, v.y) ? Sol::TERRE : monde_->sol(v.x, v.y);
  sols_[k] = sol;
  pivoter(k, c.volant);
  Commande gaz = c;
  gaz.volant = 0;
  pixelroad::Adherence a = adherenceCombat(sol);
  if (ralenti_[k] > 0) a.vitesseMax *= ARBRE_RALENTIT;
  conduire(v, gaz, a, PAS_S);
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
      const float rapprochement = (v.vx - w.vx) * ex + (v.vy - w.vy) * ey;
      if (rapprochement > 0) {
        vitesseChoc_ = fmaxf(vitesseChoc_, rapprochement);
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
  // ne passe, elle s'arrête
  if (contreDecor(nx, ny, v.angle)) {
    contacts_[k].x = v.x;
    contacts_[k].y = v.y;
    contacts_[k].depuis = 0;
    if (!contreDecor(nx, v.y, v.angle) && !contreAutre(k, nx, v.y, v.angle)) {
      ny = v.y;
      v.vy = 0;
    } else if (!contreDecor(v.x, ny, v.angle) && !contreAutre(k, v.x, ny, v.angle)) {
      nx = v.x;
      v.vx = 0;
    } else {
      v.vx = v.vy = 0;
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
  evenements_ = 0;
  vitesseChoc_ = 0;
  if (!arene_) return;
  if (dt > 0.1f) dt = 0.1f;  // image très longue : on ne rattrape pas plus de 0,1 s
  for (int k = 0; k < 2; k++) {
    if (contacts_[k].depuis >= 0) contacts_[k].depuis += dt;
    delaiDepannage_[k] = delaiDepannage_[k] > dt ? delaiDepannage_[k] - dt : 0;
    ralenti_[k] = ralenti_[k] > dt ? ralenti_[k] - dt : 0;
  }
  reste_ += dt;
  while (reste_ >= PAS_S) {
    pas(commandes);
    reste_ -= PAS_S;
  }
}

}  // namespace arenecombat
