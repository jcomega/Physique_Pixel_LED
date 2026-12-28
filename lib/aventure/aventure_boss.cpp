// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_boss.h"

#include <cmath>
#include <cstdlib>

#include "aventure_bruit.h"
#include "aventure_decor.h"

namespace aventure {

using pixelroad::rgb565;

namespace {
constexpr float PI_F = 3.14159265f;
constexpr float CANON_A = 27, CANON_V = 12, TOURELLE_V = -2;  // px : places sur la coque
constexpr float R_CANON = 10.5f, R_TOURELLE = 17, R_COEUR = 12;
constexpr float ARRET = 1.5f;  // px laissés entre lui et le tank
int zoneDe(int partie) { return partie < 4 ? partie / 2 : partie - 2; }
}  // namespace

void Boss::commencer() {
  *this = Boss();
  actif_ = true;
  angle_ = PI_F;  // vers l'entrée
  echelle_ = 0.3f;
  avantTir_ = 2;
  for (int k = 0; k < NB_PARTIES; k++) vies_[k] = VIES_BOSS[zoneDe(k)];
}

int Boss::viesZone(ZoneBoss z) const {
  int n = 0;
  for (int k = 0; k < NB_PARTIES; k++)
    if (zoneDe(k) == (int)z) n += vies_[k];
  return n;
}

bool Boss::vulnerable(int k) const {
  return actif_ && echelle_ >= 1 && repit_ <= 0 && zoneDe(k) == (int)zone_ && vies_[k] > 0 && (k != 5 || coeurOuvert());
}

void Boss::versLui(float x, float y, float& a, float& v) const {
  const float dx = (x - x_) / echelle_, dy = (y - y_) / echelle_, s = sinf(angle_), c = cosf(angle_);
  a = dx * c + dy * s;
  v = dx * s - dy * c;
}

bool Boss::contact(float x, float y, float r) const {
  if (!actif_ || zone_ == ZoneBoss::DETRUIT) return false;
  float a, v;
  versLui(x, y, a, v);
  const float da = fmaxf(0, fabsf(a) - BOSS_DEMI_L), dv = fmaxf(0, fabsf(v) - BOSS_DEMI_V);
  return da * da + dv * dv < r * r / (echelle_ * echelle_);
}

// Un peu plus que l'écart où il s'arrête : il avance ou tourne d'un pas à la fois
bool Boss::heurte(float x, float y) const { return echelle_ >= 1 && contact(x, y, RAYON_TANK + ARRET + 1); }

// 0 : dedans
float Boss::distance(int k, float a, float v) {
  if (k < 2) {
    a = k ? a : -a;
    return hypotf(fmaxf(0, fabsf(a - 39.5f) - 7.5f), fmaxf(0, fabsf(v) - 42));
  }
  if (k < 4) {
    a -= k == 3 ? CANON_A : -CANON_A;
    const float tube = hypotf(fmaxf(0, fabsf(a) - 3.5f), fmaxf(0, fabsf(v - 30) - 17));
    return fminf(tube, fmaxf(0, hypotf(a, v - CANON_V) - R_CANON));
  }
  const float d = hypotf(a, v - TOURELLE_V);
  if (k == 5) return fmaxf(0, d - R_COEUR);
  return fminf(fmaxf(0, d - R_TOURELLE), hypotf(fmaxf(0, fabsf(a) - 5), fmaxf(0, fabsf(v - 32) - 20)));
}

void Boss::blesser(int k, int coups) {
  vies_[k] = vies_[k] > coups ? vies_[k] - coups : 0;
  touche_[k] = 0.15f;
  if (viesZone(zone_) > 0) return;
  zone_ = (ZoneBoss)((int)zone_ + 1);
  repit_ = REPIT_BOSS_S;
  coeur_ = visee_ = 0;
  avantTir_ = 0.8f;
  evenements_ |= BOSS_ZONE;
}

Impact Boss::toucher(float x, float y) {
  if (!actif_ || zone_ == ZoneBoss::DETRUIT) return Impact::RIEN;
  if (echelle_ < 1) return contact(x, y, 0) ? Impact::RICOCHET : Impact::RIEN;
  float a, v;
  versLui(x, y, a, v);
  if (fabsf(a) > 60 || fabsf(v) > 60) return Impact::RIEN;
  bool dure = zone_ == ZoneBoss::CHENILLES && fabsf(a) < 32 && fabsf(v) < 38;  // le bord de la coque, entre les chenilles
  for (int k = 0; k < NB_PARTIES; k++) {
    if (vies_[k] <= 0 || (k == 5 && zone_ != ZoneBoss::COEUR) || distance(k, a, v) > 0) continue;
    if (vulnerable(k)) {
      blesser(k, 1);
      return Impact::TOUCHE;
    }
    dure = true;
  }
  return dure ? Impact::RICOCHET : Impact::RIEN;
}

bool Boss::exploser(float x, float y, float rayon) {
  float a, v, meilleure = rayon;
  versLui(x, y, a, v);
  int partie = -1;
  for (int k = 0; k < NB_PARTIES; k++)
    if (vulnerable(k) && distance(k, a, v) < meilleure) {
      meilleure = distance(k, a, v);
      partie = k;
    }
  if (partie < 0) return false;
  blesser(partie, COUPS_EXPLOSION);
  return true;
}

void Boss::actualiser(float dt, Cratere& cratere, float xj, float yj) {
  nbTirs_ = 0;
  if (!actif_) return;
  // Les zones détruites depuis la dernière image (obus, mines) restent annoncées une fois
  evenements_ &= BOSS_ZONE;
  if (annoncee_) evenements_ = 0;
  annoncee_ = evenements_ & BOSS_ZONE;
  for (auto& t : touche_) t = fmaxf(0, t - dt);
  if (zone_ == ZoneBoss::DETRUIT) {
    if ((chute_ += dt) < CHUTE_BOSS_S) return;
    actif_ = false;
    evenements_ |= BOSS_VAINCU;
    return;
  }
  if (echelle_ < 1) {
    const float avant = echelle_;
    echelle_ = fminf(1, echelle_ + 0.7f * dt / SORTIE_BOSS_S);
    if (contact(xj, yj, RAYON_TANK + ARRET)) echelle_ = avant;
    if (echelle_ >= 1) evenements_ |= BOSS_SORTI;
    return;
  }
  repit_ = fmaxf(0, repit_ - dt);
  if (zone_ == ZoneBoss::COEUR && repit_ <= 0) coeur_ = fmodf(coeur_ + dt, COEUR_OUVERT_S + COEUR_FERME_S);

  if (repit_ <= 0) attaquer(dt, xj, yj);

  // Vers le joueur, sans jamais lui rouler dessus
  const int chenilles = (vies_[0] > 0) + (vies_[1] > 0);
  const float ecart = remainderf(atan2f(xj - x_, y_ - yj) - angle_, 2 * PI_F);
  const float tour = (chenilles ? ROTATION_BOSS : ROTATION_BOSS_FIXE) * dt, angle = angle_;
  angle_ = remainderf(angle_ + fmaxf(-tour, fminf(tour, ecart)), 2 * PI_F);
  if (contact(xj, yj, RAYON_TANK + ARRET)) angle_ = angle;
  if (!chenilles || fabsf(ecart) > 0.6f) return;
  const float pas = (chenilles == 2 ? VITESSE_BOSS : VITESSE_BOSS_ABIME) * dt, x = x_, y = y_;
  x_ += pas * sinf(angle_);
  y_ -= pas * cosf(angle_);
  const float dx = x_ - CENTRE_CRATERE, dy = y_ - CENTRE_CRATERE, d = hypotf(dx, dy);
  if (d > BOSS_LOIN) {  // glisse le long de son cercle
    x_ = CENTRE_CRATERE + dx * BOSS_LOIN / d;
    y_ = CENTRE_CRATERE + dy * BOSS_LOIN / d;
  }
  if (contact(xj, yj, RAYON_TANK + ARRET)) {
    x_ = x;
    y_ = y;
  }
  for (int k = 0; k < Cratere::NB_ROCHERS; k++) {
    const Rocher& o = cratere.rocher(k);
    if (!o.debout || !contact(o.x, o.y, o.r - 2)) continue;
    cratere.ecraser(k);
    evenements_ |= BOSS_ROCHER;
    break;  // un par image : le sol est repeint
  }
}

void Boss::place(float a, float v, float& x, float& y) const {
  const float s = sinf(angle_), c = cosf(angle_);
  x = x_ + a * c + v * s;
  y = y_ + a * s - v * c;
}

void Boss::tirer(float a, float v, float angle, float vitesse) {
  if (nbTirs_ == OBUS_COURONNE) return;
  TirBoss& t = tirs_[nbTirs_++];
  place(a, v, t.x, t.y);
  t.angle = angle;
  t.vitesse = vitesse;
}

bool Boss::visee(float& x, float& y, float& angle, float& portee, bool& figee) const {
  if (visee_ <= 0) return false;
  place(canon_ ? CANON_A : -CANON_A, 47, x, y);
  angle = angleVisee_;
  portee = portee_;
  figee = visee_ < VISEE_BOSS_FIGEE_S;
  return true;
}

void Boss::attaquer(float dt, float xj, float yj) {
  if (zone_ == ZoneBoss::COEUR) {
    if (rayonLave_ == LAVE_BORD) evenements_ |= BOSS_LAVE;
    rayonLave_ = fmaxf(LAVE_FIN, rayonLave_ - VITESSE_LAVE * dt);
    return;
  }
  if (visee_ > 0) {
    if (vies_[2 + canon_] <= 0) {  // détruit pendant qu'il visait
      visee_ = 0;
      return;
    }
    if (visee_ >= VISEE_BOSS_FIGEE_S) {
      float x, y;
      place(canon_ ? CANON_A : -CANON_A, 47, x, y);
      angleVisee_ = atan2f(xj - x, y - yj);
      portee_ = hypotf(xj - x, yj - y);
    }
    if ((visee_ -= dt) > 0) return;
    visee_ = 0;
    tirer(canon_ ? CANON_A : -CANON_A, 47, angleVisee_, VITESSE_VISEE);
    avantTir_ = ENTRE_VISEES_S;
    return;
  }
  if ((avantTir_ -= dt) > 0) return;
  if (zone_ == ZoneBoss::TOURELLE) {  // une couronne sur deux passe dans les trous de l'autre
    canon_ ^= 1;
    for (int k = 0; k < OBUS_COURONNE; k++) {
      const float a = (k + canon_ * 0.5f) * 2 * PI_F / OBUS_COURONNE;
      tirer(18 * sinf(a), TOURELLE_V + 18 * cosf(a), angle_ + a, VITESSE_COURONNE);
    }
    avantTir_ = ENTRE_COURONNES_S;
    return;
  }
  // Devant lui, et pas trop loin
  const float ecart = fabsf(remainderf(atan2f(xj - x_, y_ - yj) - angle_, 2 * PI_F));
  if (hypotf(xj - x_, yj - y_) > (zone_ == ZoneBoss::CHENILLES ? PORTEE_EVENTAIL : PORTEE_VISEE)) return;
  if (zone_ == ZoneBoss::CHENILLES) {
    if (ecart > 0.6f) return;
    for (int k = -1; k <= 1; k++) tirer(0, 48, angle_ + k * ECART_EVENTAIL, VITESSE_EVENTAIL);
    avantTir_ = ENTRE_EVENTAILS_S;
  } else {
    if (ecart > 1.2f) return;
    if (vies_[2 + (canon_ ^ 1)] > 0) canon_ ^= 1;
    visee_ = VISEE_BOSS_S;
  }
}

// ---------- Dessin ----------
namespace {
constexpr int CA = BOSS_IMAGE_L / 2, CV = 43;  // le centre de la coque dans l'image préparée
constexpr uint16_t VIDE = 0xF81F, COEUR = 0xF800;  // COEUR + 0 à 12 : distance au milieu du cœur
constexpr bool estCoeur(uint16_t c) { return (c & 0xFFE0) == COEUR; }
constexpr uint8_t COQUE = 7;

struct Pinceau {
  float a, v;
  uint16_t cl(float l, float r, float g, float b) const {
    const float k = l * (1 - 0.0035f * (a + v)) + ((int)(melange((int)floorf(a) + 200, (int)floorf(v) + 200) % 5) - 2) * 0.01f;
    return teinteBornee(r * k, g * k, b * k);
  }
};

// Le dessin montré le 2026-12-28 ; false : transparent
bool peindreBoss(float a, float v, bool epave, uint16_t& c, uint8_t& partie) {
  const Pinceau p{a, v};
  const float s = fabsf(a), d = hypotf(a, v - TOURELLE_V);
  const uint16_t noir = rgb565(18, 16, 20);
  const float e = hypotf(s - CANON_A, v - CANON_V), as = s - CANON_A;
  const uint32_t h = melange((int)floorf(a / 3) + 90, (int)floorf(v / 3) + 50);
  if (!epave) {
    partie = a < 0 ? 2 : 3;
    if (fabsf(as) <= 3.2f && v > 16 && v <= 47) {  // tubes des canons latéraux
      c = fabsf(as) > 2.4f || v > 46 ? noir : v > 41 ? p.cl(1, 150, 150, 160) : p.cl(as < 0 ? 1.15f : 0.8f, 112, 116, 128);
      return true;
    }
    partie = 4;
    if (s <= 5 && v > 12 && v <= 52) {  // gros canon
      c = s > 4.2f || v > 51 ? noir : v > 44 ? p.cl(a < 0 ? 1.15f : 0.85f, 200, 70, 40) : p.cl(a < 0 ? 1.2f : 0.8f, 96, 98, 112);
      return true;
    }
    if (d <= 17) {
      c = d > 15.8f ? noir : d > 12.5f ? p.cl(1, 104, 32, 34) : d < 4 ? p.cl(1.1f, 240, 170, 50) : p.cl(1.05f, 168, 42, 40);
      if (d > 13 && d < 15 && fabsf(remainderf(atan2f(v - TOURELLE_V, a) * 8 / 6.2832f, 1)) < 0.14f) c = rgb565(220, 190, 120);
      return true;
    }
  } else if (d <= 17) {
    partie = 5;
    c = d > 15 ? noir : d > 11 ? p.cl(1, 60, 54, 62) : (uint16_t)(COEUR + (int)d);
    return true;
  }
  if (e <= 9.5f) {
    partie = a < 0 ? 2 : 3;
    if (epave) {  // un trou où ça brûle encore
      const float q = hypotf(s - CANON_A + 1, v - CANON_V + 1);
      c = q < 2 ? rgb565(255, 220, 100) : q < 4 ? rgb565(255, 120, 30) : e > 8 ? p.cl(1, 78, 84, 100) : rgb565(34, 28, 30);
    } else c = e > 8.4f ? noir : e < 2.5f ? p.cl(1, 235, 200, 70) : p.cl(1, 96, 104, 124);
    return true;
  }
  if (s >= 33 && s <= 46 && fabsf(v) <= 41) {  // chenilles
    partie = a < 0 ? 0 : 1;
    const int m = ((int)floorf(v + 80)) % 6;
    if (s > 45 || s < 34 || fabsf(v) > 40) c = rgb565(14, 14, 16);
    else if (epave && h % 5 < 3) c = h % 5 ? rgb565(30, 24, 24) : rgb565(58, 34, 30);
    else c = s < 36 || s > 43 ? p.cl(1, 70, 70, 76) : m < 2 ? p.cl(1, 132, 132, 140) : p.cl(1, 52, 52, 58);
    return true;
  }
  partie = COQUE;
  const float av = v > 22 ? 36 - (v - 22) * 0.7f : 36;
  if (s > av || v < -38 || v > 36) return false;
  if (s > av - 1 || v > 35 || v < -37) c = noir;
  else if (v > 30) c = ((int)floorf((a + v + 100) / 5) & 1) ? rgb565(230, 180, 40) : rgb565(30, 28, 30);
  else if (v < -28 && s < 24 && ((int)floorf(a + 60) % 8) < 5 && v > -35) c = rgb565(255, 110 + (int)(a + 60) % 3 * 30, 20);
  else if (fabsf(remainderf(a - 9, 18)) < 0.9f && fabsf(remainderf(v + 12, 16)) < 0.9f && v < 28) c = rgb565(150, 140, 150);
  else c = p.cl(fabsf(remainderf(a, 18)) < 0.55f || fabsf(remainderf(v + 4, 16)) < 0.55f ? 0.62f : 1, 92, 84, 96);
  return true;
}
}  // namespace

void preparerBoss(ImagesBoss& im) {
  for (int k = 0; k < BOSS_IMAGE_L * BOSS_IMAGE_H; k++) {
    const float a = k % BOSS_IMAGE_L - CA + 0.5f, v = k / BOSS_IMAGE_L - CV + 0.5f;
    uint8_t p = COQUE;
    uint16_t c = VIDE;
    im.epave[k] = peindreBoss(a, v, true, c, p) ? c : VIDE;
    im.partie[k] = COQUE;
    im.intact[k] = peindreBoss(a, v, false, c, im.partie[k]) ? c : VIDE;
  }
}

void dessinerBoss(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Boss& b, const ImagesBoss& im, float temps) {
  if (!b.actif()) return;
  const float z = b.echelle(), cx = b.x() - ox, cy = b.y() - oy, R = 72 * z;
  if (cx < -R || cy < -R || cx > L + R || cy > H + R) return;
  // Partie détruite : son épave ; vulnérable : clignote ; touchée : blanche
  bool detruite[8] = {}, blanche[8] = {}, clignote[8] = {};
  const bool allume = (int)(temps * 6) % 2;
  for (int k = 0; k < Boss::NB_PARTIES; k++) {
    detruite[k] = b.vies(k) <= 0;
    blanche[k] = b.blanchi(k);
    clignote[k] = allume && b.vulnerable(k);
  }
  uint16_t coeur[13];
  for (int k = 0; k < 13; k++) {
    const float g = (1 - k / 11.0f) * (0.85f + 0.15f * sinf(temps * 9));
    coeur[k] = b.zone() == ZoneBoss::DETRUIT ? rgb565(30, 22, 24)
               : blanche[5]                 ? 0xFFFF
               : b.coeurOuvert()            ? teinteBornee(255, 90 + 165 * g, 20 + 190 * g * g)
               : k == 0 || k == 6           ? rgb565(20, 18, 22)  // volets fermés
                                            : rgb565(104, 100, 116);
  }
  // Sinus et cosinus en 1/65536 : le calcul est entier d'un pixel au suivant
  const int32_t s = (int32_t)(sinf(b.angle()) * 65536 / z), c = (int32_t)(cosf(b.angle()) * 65536 / z);
  const int g = (int)fmaxf(0, cx - R), d = (int)fminf(L, cx + R + 5), h = (int)fmaxf(0, cy - R), bas = (int)fminf(H, cy + R + 5);
  for (int passe = 0; passe < 2; passe++) {  // son ombre, puis lui
    const float decal = passe ? 0 : 4 * z;
    for (int y = h; y < bas; y++) {
      const float dx = g + 0.5f - cx - decal, dy = y + 0.5f - cy - decal;
      int32_t a = (int32_t)(dx * c + dy * s) + (CA << 16), v = (int32_t)(dx * s - dy * c) + (CV << 16);
      uint16_t* p = image + y * L + g;
      for (int x = g; x < d; x++, p++, a += c, v += s) {
        const uint32_t i = (uint32_t)(a >> 16), j = (uint32_t)(v >> 16);
        if (i >= (uint32_t)BOSS_IMAGE_L || j >= (uint32_t)BOSS_IMAGE_H) continue;
        const int k = (int)(j * BOSS_IMAGE_L + i);
        const uint8_t partie = im.partie[k];
        const uint16_t q = detruite[partie] ? im.epave[k] : im.intact[k];
        if (q == VIDE) continue;
        if (!passe) *p = *p >> 1 & 0x7BEF;
        else if (estCoeur(q)) *p = coeur[q & 31];
        else if (blanche[partie] && !detruite[partie]) *p = 0xFFFF;
        else if (clignote[partie]) *p = (uint16_t)((q >> 1 & 0x7BEF) + (rgb565(255, 220, 90) >> 1 & 0x7BEF));
        else *p = q;
      }
    }
  }
}

// Comme celui du tireur : pointillé, puis plein quand il ne suit plus le joueur
void dessinerVisee(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Boss& b) {
  float x, y, angle, portee;
  bool figee;
  if (!b.visee(x, y, angle, portee, figee)) return;
  const float ux = sinf(angle), uy = -cosf(angle);
  for (int d = 2; d < portee; d++) {
    if (!figee && d % 4 > 1) continue;
    const int px = (int)floorf(x + ux * d) - ox, py = (int)floorf(y + uy * d) - oy;
    if (px >= 0 && py >= 0 && px < L && py < H) image[py * L + px] = 0xF904;
  }
}

void dessinerBarreBoss(uint16_t* image, int L, int H, int x0, int y0, const Boss& b) {
  const uint16_t couleurs[NB_ZONES_BOSS] = {rgb565(150, 155, 170), rgb565(80, 150, 255), rgb565(230, 50, 45), rgb565(255, 190, 60)};
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 97; x++) {
      const int zone = (x - 1) / 24, u = (x - 1) % 24;
      const bool dedans = y > 0 && y < 5 && x > 0 && u < 23;
      const int total = VIES_BOSS[zone < 4 ? zone : 3] * (zone < 2 ? 2 : 1);
      const int px = x0 + x, py = y0 + y;
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const int reste = zone < 4 ? (b.viesZone((ZoneBoss)zone) * 23 + total - 1) / total : 0;
      image[py * L + px] = !dedans ? 0 : u < reste ? couleurs[zone] : rgb565(40, 36, 40);
    }
}

}  // namespace aventure
