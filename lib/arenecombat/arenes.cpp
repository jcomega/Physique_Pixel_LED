// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "arenes.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "bruit.h"
#include "tuiles.h"
#include "voiture.h"

namespace arenecombat {

using pixelroad::hacher;
using pixelroad::Objet;
using pixelroad::rgb565;
using pixelroad::Sol;

namespace {
constexpr uint32_t SEL_SORTIE = 0xA7E, SEL_BONUS = 0xB05;
constexpr int N = COTE_GRILLE;
constexpr float DEMI_CELLULE = PAS_GRILLE / 2.0f;

Bord oppose(Bord b) { return (Bord)((b + 2) & 3); }

// Direction vers l'intérieur de l'arène depuis le bord b, et direction le long du bord
void directions(Bord b, float& dx, float& dy, float& tx, float& ty) {
  switch (b) {
    case HAUT: dx = 0; dy = 1; break;
    case DROITE: dx = -1; dy = 0; break;
    case BAS: dx = 0; dy = -1; break;
    default: dx = 1; dy = 0; break;
  }
  tx = -dy;
  ty = dx;
}

// Point (local à l'arène, px) au milieu de l'ouverture, sur le bord
void pointOuverture(const Ouverture& o, float& x, float& y) {
  switch (o.bord) {
    case HAUT: x = (float)o.centre; y = 0; break;
    case DROITE: x = COTE_ARENE; y = (float)o.centre; break;
    case BAS: x = (float)o.centre; y = COTE_ARENE; break;
    default: x = 0; y = (float)o.centre; break;
  }
}

bool dansOuverture(const Ouverture& o, float le) { return fabsf(le - o.centre) <= LARGEUR_OUVERTURE / 2.0f; }

// Cellule où passe une voiture pendant la recherche du passage (hors grille : l'arène voisine ;
// la barrière de l'entrée compte comme ouverte : c'est par là qu'on arrive)
bool passable(uint8_t c) { return c == LIBRE || c == PISTE || c == BARRIERE; }
bool passableEn(const uint8_t* g, int x, int y) {
  return x < 0 || y < 0 || x >= N || y >= N || passable(g[y * N + x]);
}
// Cellule où une voiture peut être posée
bool posable(const uint8_t* g, int x, int y) {
  return x >= 0 && y >= 0 && x < N && y < N && (g[y * N + x] == LIBRE || g[y * N + x] == PISTE);
}

// Cellules du bord dans l'ouverture o (sur la première rangée intérieure)
int cellulesOuverture(const Ouverture& o, int* xs, int* ys) {
  int n = 0;
  for (int k = 0; k < N; k++) {
    if (!dansOuverture(o, k * PAS_GRILLE + DEMI_CELLULE)) continue;
    switch (o.bord) {
      case HAUT: xs[n] = k; ys[n] = 0; break;
      case DROITE: xs[n] = N - 1; ys[n] = k; break;
      case BAS: xs[n] = k; ys[n] = N - 1; break;
      default: xs[n] = 0; ys[n] = k; break;
    }
    n++;
  }
  return n;
}

// Eau de la rangée gy de cellules
void rangeeSol(const Monde& m, const Arene& a, int gy, uint8_t* sol) {
  const float x0 = a.x0(), y = a.y0() + gy * PAS_GRILLE + DEMI_CELLULE;
  for (int gx = 0; gx < N; gx++)
    sol[gy * N + gx] = m.sol(x0 + gx * PAS_GRILLE + DEMI_CELLULE, y) == Sol::EAU ? EAU : LIBRE;
}

// La cellule (gx, gy) de l'arène est-elle couverte par l'objet ?
bool couvre(const Arene& a, const Chose& o, int gx, int gy) {
  const float dx = a.x0() + gx * PAS_GRILLE + DEMI_CELLULE - o.x, dy = a.y0() + gy * PAS_GRILLE + DEMI_CELLULE - o.y;
  return o.rond ? dx * dx + dy * dy < o.demiL * o.demiL : fabsf(dx) < o.demiL && fabsf(dy) < o.demiH;
}

// Cellules de la grille autour de l'objet : f(gx, gy)
template <class F>
void cellulesDe(const Arene& a, const Chose& o, F f) {
  const float r = fmaxf(o.demiL, o.demiH);
  const int gx0 = (int)floorf((o.x - a.x0() - r) / PAS_GRILLE), gx1 = (int)floorf((o.x - a.x0() + r) / PAS_GRILLE);
  const int gy0 = (int)floorf((o.y - a.y0() - r) / PAS_GRILLE), gy1 = (int)floorf((o.y - a.y0() + r) / PAS_GRILLE);
  for (int gy = gy0 < 0 ? 0 : gy0; gy <= gy1 && gy < N; gy++)
    for (int gx = gx0 < 0 ? 0 : gx0; gx <= gx1 && gx < N; gx++)
      if (couvre(a, o, gx, gy)) f(gx, gy);
}

// Objets de la case (i, j) (celles de l'arène et leurs voisines : ils peuvent déborder)
void objetsCase(const Monde& m, Arene& a, int32_t i, int32_t j, uint8_t* sol) {
  Objet objets[pixelroad::MAX_OBJETS];
  const int n = m.objets(i, j, objets);
  for (int k = 0; k < n; k++) {
    const Objet& o = objets[k];
    if (!o.bloquant && !ecrasable(o.type) && o.type != pixelroad::TypeObjet::BUISSON) continue;
    Chose c;
    c.x = o.x;
    c.y = o.y;
    c.demiL = o.demiL;
    c.demiH = o.demiH;
    c.type = o.type;
    c.rond = o.rond;
    c.bloquant = o.bloquant;
    const float marge = fmaxf(o.demiL, o.demiH);
    if (a.nbChoses < MAX_CHOSES && o.x + marge > a.x0() && o.x - marge < a.x0() + COTE_ARENE && o.y + marge > a.y0() &&
        o.y - marge < a.y0() + COTE_ARENE)
      a.choses[a.nbChoses++] = c;
    if (!o.bloquant) continue;
    const uint8_t cellule = ecrasable(o.type) ? ECRASABLE : OBJET;
    cellulesDe(a, c, [&](int gx, int gy) {
      if (cellule == OBJET || sol[gy * N + gx] != OBJET) sol[gy * N + gx] = cellule;
    });
  }
}

// Murs : à moins de EPAISSEUR_MUR px d'un bord, sauf dans la sortie ; barrière dans l'entrée
void poserMurs(Arene& a) {
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++) {
      const float lx = gx * PAS_GRILLE + DEMI_CELLULE, ly = gy * PAS_GRILLE + DEMI_CELLULE;
      Bord b;
      float le;
      if (lx < EPAISSEUR_MUR) b = GAUCHE, le = ly;
      else if (lx > COTE_ARENE - EPAISSEUR_MUR) b = DROITE, le = ly;
      else if (ly < EPAISSEUR_MUR) b = HAUT, le = lx;
      else if (ly > COTE_ARENE - EPAISSEUR_MUR) b = BAS, le = lx;
      else continue;
      uint8_t& c = a.grille[gy * N + gx];
      // Coins : deux bords à la fois, toujours du mur
      const bool coin = (lx < EPAISSEUR_MUR || lx > COTE_ARENE - EPAISSEUR_MUR) &&
                        (ly < EPAISSEUR_MUR || ly > COTE_ARENE - EPAISSEUR_MUR);
      if (!coin && a.sortie.bord == b && dansOuverture(a.sortie, le)) continue;
      c = (!coin && a.entree.bord == b && dansOuverture(a.entree, le)) ? BARRIERE : MUR;
    }
}

// Piste de terre de l'entrée à la sortie en passant par le centre (ni sur les murs)
void tracerPiste(Arene& a) {
  float ex, ey, sx, sy;
  pointOuverture(a.entree, ex, ey);
  pointOuverture(a.sortie, sx, sy);
  const float cx = COTE_ARENE / 2.0f, cy = COTE_ARENE / 2.0f;
  const float segments[2][4] = {{ex, ey, cx, cy}, {cx, cy, sx, sy}};
  const float r = LARGEUR_PISTE / 2.0f;
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++) {
      uint8_t& c = a.grille[gy * N + gx];
      if (c == MUR || c == BARRIERE) continue;
      const float px = gx * PAS_GRILLE + DEMI_CELLULE, py = gy * PAS_GRILLE + DEMI_CELLULE;
      for (const auto& s : segments) {
        const float vx = s[2] - s[0], vy = s[3] - s[1], l2 = vx * vx + vy * vy;
        float t = l2 > 0 ? ((px - s[0]) * vx + (py - s[1]) * vy) / l2 : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float dx = px - (s[0] + t * vx), dy = py - (s[1] + t * vy);
        if (dx * dx + dy * dy <= r * r) {
          c = PISTE;
          break;
        }
      }
    }
  a.piste = true;
}

// Cellules où une voiture tient (elle et DEGAGEMENT cellules autour passables) : érosion
// séparable (rangées puis colonnes), bien plus rapide que de tout regarder pour chaque cellule
uint8_t large[N * N];
void calculerLarge(const uint8_t* g) {
  static uint8_t rangees[N * N];
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      bool ok = true;
      for (int a = -DEGAGEMENT; a <= DEGAGEMENT && ok; a++) ok = passableEn(g, x + a, y);
      rangees[y * N + x] = ok;
    }
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      bool ok = true;
      for (int b = -DEGAGEMENT; b <= DEGAGEMENT && ok; b++) {
        const int v = y + b;
        ok = v < 0 || v >= N || rangees[v * N + x];
      }
      large[y * N + x] = ok;
    }
}

// Cellules atteintes depuis l'entrée par une voiture (parcours en largeur sur les cellules
// assez larges) ; true si la sortie est atteinte
uint8_t atteint[N * N];
bool parcourirDepuisEntree(const Arene& a) {
  static int16_t file[N * N];
  static uint8_t vu[N * N];
  calculerLarge(a.grille);
  memset(vu, 0, sizeof(vu));
  memset(atteint, 0, sizeof(atteint));
  int xs[N], ys[N];
  int debut = 0, fin = 0;
  const int ne = cellulesOuverture(a.entree, xs, ys);
  for (int k = 0; k < ne; k++) {
    const int c = ys[k] * N + xs[k];
    vu[c] = 1;
    if (large[c]) file[fin++] = (int16_t)c;
  }
  int sx[N], sy[N];
  const int ns = cellulesOuverture(a.sortie, sx, sy);
  bool sortie = false;
  while (debut < fin) {
    const int k = file[debut++];
    const int x = k % N, y = k / N;
    atteint[k] = 1;
    for (int s = 0; s < ns && !sortie; s++)
      if (sx[s] == x && sy[s] == y) sortie = true;
    const int voisins[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& v : voisins) {
      const int nx = x + v[0], ny = y + v[1];
      if (nx < 0 || ny < 0 || nx >= N || ny >= N || vu[ny * N + nx]) continue;
      vu[ny * N + nx] = 1;
      if (large[ny * N + nx]) file[fin++] = (int16_t)(ny * N + nx);
    }
  }
  return sortie;
}

// Une voiture tournée vers (dx, dy) tient-elle en (lx, ly) (px locaux) ? Cellules libres sur
// 6 px devant et derrière, 4 px de chaque côté, et centre atteint depuis l'entrée
bool placeLibre(const Arene& a, float lx, float ly, float dx, float dy, float tx, float ty) {
  const int gx = (int)floorf(lx / PAS_GRILLE), gy = (int)floorf(ly / PAS_GRILLE);
  if (gx < 0 || gy < 0 || gx >= N || gy >= N || !atteint[gy * N + gx]) return false;
  for (int l = -6; l <= 6; l += 2)
    for (int t = -4; t <= 4; t += 2) {
      const float x = lx + dx * l + tx * t, y = ly + dy * l + ty * t;
      if (!posable(a.grille, (int)floorf(x / PAS_GRILLE), (int)floorf(y / PAS_GRILLE))) return false;
    }
  return true;
}

void poser(const Arene& a, Place& p, float lx, float ly, float dx, float dy) {
  p.x = a.x0() + lx;
  p.y = a.y0() + ly;
  p.angle = atan2f(dx, -dy);
}

// Places de départ : devant l'entrée, côte à côte à ECART px, tournées vers l'intérieur ;
// cherchées de plus en plus loin et de plus en plus sur le côté ; false si aucune n'est libre
// (à appeler après parcourirDepuisEntree)
constexpr float ECART_DEPARTS = 12;
bool placerDeparts(Arene& a) {
  float ex, ey, dx, dy, tx, ty;
  pointOuverture(a.entree, ex, ey);
  directions(a.entree.bord, dx, dy, tx, ty);
  const int decalages[5] = {0, -6, 6, -12, 12};
  for (int p = 14; p <= 44; p += 2)
    for (int d : decalages) {
      float lx[2], ly[2];
      bool libres = true;
      for (int k = 0; k < 2 && libres; k++) {
        const float lat = d + (k == 0 ? -ECART_DEPARTS / 2 : ECART_DEPARTS / 2);
        lx[k] = ex + dx * p + tx * lat;
        ly[k] = ey + dy * p + ty * lat;
        libres = placeLibre(a, lx[k], ly[k], dx, dy, tx, ty);
      }
      if (!libres) continue;
      for (int k = 0; k < 2; k++) poser(a, a.departs[k], lx[k], ly[k], dx, dy);
      return true;
    }
  return false;
}

// Places d'arrivée : le fuyard à ~AVANCE_FUYARD px de l'entrée, le poursuivant ECART_POURSUIVANT
// px derrière lui, l'un derrière l'autre ; sinon les places de départ
void placerArrivees(Arene& a) {
  float ex, ey, dx, dy, tx, ty;
  pointOuverture(a.entree, ex, ey);
  directions(a.entree.bord, dx, dy, tx, ty);
  const int decalages[7] = {0, -4, 4, -8, 8, -12, 12};
  for (int p = (int)AVANCE_FUYARD; p <= (int)AVANCE_FUYARD + 20; p += 2)
    for (int d : decalages) {
      const float fx = ex + dx * p + tx * d, fy = ey + dy * p + ty * d;
      const float px = fx - dx * ECART_POURSUIVANT, py = fy - dy * ECART_POURSUIVANT;
      if (!placeLibre(a, fx, fy, dx, dy, tx, ty) || !placeLibre(a, px, py, dx, dy, tx, ty)) continue;
      poser(a, a.arrivees[0], fx, fy, dx, dy);
      poser(a, a.arrivees[1], px, py, dx, dy);
      return;
    }
  a.arrivees[0] = a.departs[0];
  a.arrivees[1] = a.departs[1];
}

// Places des bonus : cellules atteintes par une voiture (10 px libres autour), prises dans un ordre
// mélangé, espacées, loin des bords et de l'entrée, pas sous le score et les munitions (coins du
// haut) ; arène étroite : plus rapprochées, jusqu'à en avoir PLACES_BONUS_MIN. À appeler après
// parcourirDepuisEntree
void placerBonus(Arene& a, uint32_t graine) {
  constexpr float BORD = 12, SCORE_L = 25, SCORE_H = 27;
  constexpr float ECARTS[3] = {18, 12, 10}, LOIN_ENTREE[3] = {34, 24, 14};
  float ex, ey;
  pointOuverture(a.entree, ex, ey);
  const uint32_t debut = hacher(graine, a.numero, 0, SEL_BONUS);
  a.nbBonus = 0;
  for (int essai = 0; essai < 3 && a.nbBonus < PLACES_BONUS_MIN; essai++)
    for (uint32_t n = 0; n < N * N && a.nbBonus < MAX_PLACES_BONUS; n++) {
      const uint32_t c = (debut + n * 1597u) % (N * N);  // pas impair : passe une fois par chaque cellule
      if (!atteint[c] || !passable(a.grille[c]) || a.grille[c] == BARRIERE) continue;
      const float lx = (c % N) * PAS_GRILLE + DEMI_CELLULE, ly = (c / N) * PAS_GRILLE + DEMI_CELLULE;
      if (lx < BORD || ly < BORD || lx > COTE_ARENE - BORD || ly > COTE_ARENE - BORD) continue;
      if (ly < SCORE_H && (lx < SCORE_L || lx > COTE_ARENE - SCORE_L)) continue;
      if (hypotf(lx - ex, ly - ey) < LOIN_ENTREE[essai]) continue;
      bool libre = true;
      for (int k = 0; k < a.nbBonus && libre; k++)
        libre = hypotf(a.bonus[k].x - a.x0() - lx, a.bonus[k].y - a.y0() - ly) >= ECARTS[essai];
      if (!libre) continue;
      a.bonus[a.nbBonus].x = a.x0() + lx;
      a.bonus[a.nbBonus++].y = a.y0() + ly;
    }
}

// Clairière de terre devant l'entrée (quand aucune place de départ n'est libre)
void degagerEntree(Arene& a) {
  float ex, ey, dx, dy, tx, ty;
  pointOuverture(a.entree, ex, ey);
  directions(a.entree.bord, dx, dy, tx, ty);
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++) {
      uint8_t& c = a.grille[gy * N + gx];
      if (c == MUR || c == BARRIERE) continue;
      const float px = gx * PAS_GRILLE + DEMI_CELLULE - ex, py = gy * PAS_GRILLE + DEMI_CELLULE - ey;
      const float l = px * dx + py * dy, t = px * tx + py * ty;
      if (l >= 0 && l <= 30 && fabsf(t) <= 14) c = PISTE;
    }
  a.piste = true;
}
}  // namespace

Cellule Arene::cellule(float x, float y) const {
  const int gx = (int)floorf((x - x0()) / PAS_GRILLE), gy = (int)floorf((y - y0()) / PAS_GRILLE);
  if (gx < 0 || gy < 0 || gx >= N || gy >= N) return MUR;
  return (Cellule)grille[gy * N + gx];
}

bool Arene::accessible(float x, float y) const {
  const int gx = (int)floorf((x - x0()) / PAS_GRILLE), gy = (int)floorf((y - y0()) / PAS_GRILLE);
  if (gx < 0 || gy < 0 || gx >= N || gy >= N) return false;
  const int c = gy * N + gx;
  return acces[c / 8] >> (c % 8) & 1;
}

bool Arene::sorti(float x, float y) const {
  const float lx = x - x0(), ly = y - y0();
  switch (sortie.bord) {
    case HAUT: return ly < 0;
    case DROITE: return lx >= COTE_ARENE;
    case BAS: return ly >= COTE_ARENE;
    default: return lx < 0;
  }
}

bool Arene::libre(float x, float y) const {
  const float lx = x - x0(), ly = y - y0();
  if (lx >= 0 && ly >= 0 && lx < COTE_ARENE && ly < COTE_ARENE) {
    const uint8_t c = grille[(int)(ly / PAS_GRILLE) * N + (int)(lx / PAS_GRILLE)];
    return c == LIBRE || c == PISTE || c == ECRASABLE;
  }
  // Dehors : seulement dans le prolongement de la sortie
  float profondeur, le;
  switch (sortie.bord) {
    case HAUT: profondeur = -ly, le = lx; break;
    case DROITE: profondeur = lx - COTE_ARENE, le = ly; break;
    case BAS: profondeur = ly - COTE_ARENE, le = lx; break;
    default: profondeur = -lx, le = ly; break;
  }
  return profondeur >= -1 && profondeur < PROFONDEUR_SORTIE && dansOuverture(sortie, le);
}

bool passage(const Arene& a) { return parcourirDepuisEntree(a); }

bool ecrasable(pixelroad::TypeObjet t) {
  using pixelroad::TypeObjet;
  return t == TypeObjet::ARBRE || t == TypeObjet::SAPIN || t == TypeObjet::CACTUS;
}

int Arene::sousLeTank(float x, float y, float angle) const {
  const float fx = sinf(angle), fy = -cosf(angle);
  for (int k = 0; k < nbChoses; k++) {
    const Chose& o = choses[k];
    const bool buisson = o.type == pixelroad::TypeObjet::BUISSON;
    if (o.ecrasee || !(buisson || ecrasable(o.type))) continue;
    // Distance du centre de l'objet au rectangle du tank
    const float dx = o.x - x, dy = o.y - y;
    const float u = fmaxf(0, fabsf(dx * fx + dy * fy) - pixelroad::DEMI_LONGUEUR);
    const float w = fmaxf(0, fabsf(-dx * fy + dy * fx) - pixelroad::DEMI_LARGEUR);
    if (u * u + w * w >= o.demiL * o.demiL) continue;
    // Seulement s'il est visible : ni sous le mur ni sous la piste
    bool visible = false;
    if (buisson) visible = cellule(o.x, o.y) == LIBRE;
    else cellulesDe(*this, o, [&](int gx, int gy) { visible |= grille[gy * N + gx] == ECRASABLE; });
    if (visible) return k;
  }
  return -1;
}

void Arene::ecraser(int k, const Monde& monde) {
  Chose& o = choses[k];
  o.ecrasee = true;
  if (!o.bloquant) return;
  cellulesDe(*this, o, [&](int gx, int gy) {
    uint8_t& c = grille[gy * N + gx];
    if (c != ECRASABLE) return;
    for (int n = 0; n < nbChoses; n++)  // un autre encore debout la couvre
      if (!choses[n].ecrasee && choses[n].bloquant && couvre(*this, choses[n], gx, gy)) return;
    c = monde.sol(x0() + gx * PAS_GRILLE + DEMI_CELLULE, y0() + gy * PAS_GRILLE + DEMI_CELLULE) == Sol::EAU ? EAU : LIBRE;
  });
}

void PreparationArene::commencer(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a) {
  monde_ = &monde;
  graine_ = graine;
  a_ = &a;
  // Position et entrée : collée à la sortie de la précédente
  Bord marche = DROITE;  // sens du déplacement d'une arène à la suivante
  if (!precedente) {
    a.numero = 0;
    a.ci = 0;
    a.cj = -1;
    a.entree.bord = GAUCHE;
    a.entree.centre = COTE_ARENE / 2;
  } else {
    marche = precedente->sortie.bord;
    a.numero = precedente->numero + 1;
    a.ci = precedente->ci + (marche == DROITE ? CASES_ARENE : 0);
    a.cj = precedente->cj + (marche == BAS ? CASES_ARENE : marche == HAUT ? -CASES_ARENE : 0);
    a.entree.bord = oppose(marche);
    a.entree.centre = precedente->sortie.centre;
  }
  a.piste = false;
  a.nbChoses = 0;
  // Sorties permises : à droite, ou dans le même sens vertical (après une marche à droite : en
  // haut ou en bas) ; jamais à gauche : on ne repasse jamais par une arène déjà traversée.
  // Ordre au hasard des bords, puis 3 positions par bord
  Bord permis[3];
  int nb = 0;
  permis[nb++] = DROITE;
  if (marche == DROITE || marche == HAUT) permis[nb++] = HAUT;
  if (marche == DROITE || marche == BAS) permis[nb++] = BAS;
  const uint32_t h = hacher(graine ^ SEL_SORTIE, a.numero, 0, 1);
  const int decalage = (int)(h % (uint32_t)nb);
  const int base = 28 + (int)((h >> 8) % 73u);  // 28 à 100
  const int positions[3] = {base, COTE_ARENE / 2, COTE_ARENE - base};
  nbCandidats_ = 0;
  for (int b = 0; b < nb; b++)
    for (int p = 0; p < 3; p++) {
      candidats_[nbCandidats_].bord = permis[(b + decalage) % nb];
      candidats_[nbCandidats_++].centre = positions[p];
    }
  etape_ = Etape::SOL;
  rang_ = 0;
}

bool PreparationArene::avancer() {
  Arene& a = *a_;
  switch (etape_) {
    case Etape::SOL:
      rangeeSol(*monde_, a, rang_, sol_);
      if (++rang_ == N) etape_ = Etape::OBJETS, rang_ = 0;
      return false;
    case Etape::OBJETS: {
      constexpr int COTE = CASES_ARENE + 2;  // cases de l'arène et leurs voisines
      objetsCase(*monde_, a, a.ci - 1 + rang_ % COTE, a.cj - 1 + rang_ / COTE, sol_);
      if (++rang_ == COTE * COTE) etape_ = Etape::SORTIES, rang_ = 0;
      return false;
    }
    case Etape::SORTIES:
      // Une sortie essayée par appel ; aucune : piste de terre vers la première
      a.sortie = candidats_[rang_ < nbCandidats_ ? rang_ : 0];
      memcpy(a.grille, sol_, sizeof(sol_));
      poserMurs(a);
      if (rang_ >= nbCandidats_) {
        tracerPiste(a);
        etape_ = Etape::PLACES;
      } else if (parcourirDepuisEntree(a)) {
        etape_ = Etape::PLACES;
      } else {
        rang_++;
      }
      return false;
    case Etape::PLACES:
      // Places de départ (ne dépendent que de l'entrée) ; sinon clairière devant l'entrée
      parcourirDepuisEntree(a);
      if (!placerDeparts(a)) {
        degagerEntree(a);
        parcourirDepuisEntree(a);
        placerDeparts(a);
      }
      placerArrivees(a);
      placerBonus(a, graine_);
      memset(a.acces, 0, sizeof(a.acces));
      for (int c = 0; c < N * N; c++)
        if (atteint[c]) a.acces[c / 8] |= 1 << (c % 8);
      etape_ = Etape::FINI;
      return true;
    default:
      return true;
  }
}

void preparerArene(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a) {
  static PreparationArene p;
  p.commencer(monde, graine, precedente, a);
  p.finir();
}

namespace {
// Mur de béton : de l'extérieur vers l'intérieur (4 px), joints tous les 8 px
constexpr uint16_t MUR_TEINTES[EPAISSEUR_MUR] = {rgb565(70, 70, 78), rgb565(120, 120, 128), rgb565(150, 150, 158),
                                                 rgb565(190, 190, 196)};
constexpr uint16_t MUR_JOINT = rgb565(90, 90, 98), MUR_BOUT = rgb565(50, 50, 58);
constexpr uint16_t BARRIERE_JAUNE = rgb565(240, 200, 30), BARRIERE_NOIRE = rgb565(30, 30, 34);
constexpr uint16_t TERRE[3] = {rgb565(120, 95, 60), rgb565(106, 84, 53), rgb565(134, 107, 68)};
constexpr uint16_t PLANCHE = rgb565(150, 118, 84), PLANCHE_JOINT = rgb565(110, 84, 58), GARDE_CORPS = rgb565(70, 55, 40);
constexpr uint16_t CHEVRON_VIF = rgb565(255, 220, 40), CHEVRON_SOMBRE = rgb565(130, 100, 20);
}  // namespace

void peindreArene(const Arene& a, int32_t i, int32_t j, uint16_t* pixels) {
  const int ox = (int)(i - a.ci) * CASE, oy = (int)(j - a.cj) * CASE;  // coin de la tuile dans l'arène
  for (int y = 0; y < CASE; y++)
    for (int x = 0; x < CASE; x++) {
      const int lx = ox + x, ly = oy + y;
      if (lx < 0 || ly < 0 || lx >= COTE_ARENE || ly >= COTE_ARENE) continue;
      uint16_t& p = pixels[y * CASE + x];
      const uint8_t c = a.grille[(ly / PAS_GRILLE) * N + lx / PAS_GRILLE];
      if (c == BARRIERE) {
        p = ((lx + ly) / 3) & 1 ? BARRIERE_NOIRE : BARRIERE_JAUNE;  // rayures en biais
      } else if (c == MUR) {
        // Distance au bord extérieur et position le long du mur (du mur le plus proche)
        const int d[4] = {ly, COTE_ARENE - 1 - lx, COTE_ARENE - 1 - ly, lx};
        int b = 0;
        for (int k = 1; k < 4; k++)
          if (d[k] < d[b]) b = k;
        const int le = (b == HAUT || b == BAS) ? lx : ly;
        const bool bout = a.sortie.bord == b && std::abs(2 * le + 1 - 2 * a.sortie.centre) <=
                                                    LARGEUR_OUVERTURE + 2 * PAS_GRILLE;
        p = bout ? MUR_BOUT : (le % 8 == 0 && d[b] > 0) ? MUR_JOINT : MUR_TEINTES[d[b] < EPAISSEUR_MUR ? d[b] : EPAISSEUR_MUR - 1];
      } else if (c == PISTE) {
        if (pixelroad::estEau(p)) {
          // Pont de planches, garde-corps du côté de l'eau
          auto eau = [&](int u, int v) {
            return u >= 0 && v >= 0 && u < COTE_ARENE && v < COTE_ARENE && a.grille[(v / PAS_GRILLE) * N + u / PAS_GRILLE] == EAU;
          };
          const bool bord = eau(lx - 1, ly) || eau(lx + 1, ly) || eau(lx, ly - 1) || eau(lx, ly + 1);
          p = bord ? GARDE_CORPS : ((lx + ly) & 3) == 0 ? PLANCHE_JOINT : PLANCHE;
        } else {
          p = TERRE[hacher(0x7E77E, i * CASE + x, j * CASE + y, 3) % 3];
        }
      }
    }
}

void marquerTrace(const Arene& a, const Monde& monde, uint16_t* fond, float x, float y, pixelroad::GenreTrace genre) {
  const Cellule c = a.cellule(x, y);  // MUR hors de l'arène
  if (c != LIBRE && c != PISTE) return;
  const int lx = (int)floorf(x - a.x0()), ly = (int)floorf(y - a.y0());
  pixelroad::marquerSol(fond[ly * COTE_ARENE + lx], c == PISTE ? Sol::TERRE : monde.sol(x, y), genre);
}

void dessinerSortie(const Arene& a, uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, int phase) {
  // 3 chevrons pointés vers la sortie, à 8, 16 et 24 px du bord ; celui qui est vif avance vers la sortie
  float sx, sy, dx, dy, tx, ty;
  pointOuverture(a.sortie, sx, sy);
  directions(a.sortie.bord, dx, dy, tx, ty);  // (dx, dy) : vers l'intérieur
  constexpr int RANGS = 3, DEMI = 6;
  for (int k = 0; k < RANGS; k++) {
    const uint16_t couleur = (RANGS - 1 - k) == phase % RANGS ? CHEVRON_VIF : CHEVRON_SOMBRE;
    const float u0 = 8.0f * (k + 1);  // profondeur de la pointe
    for (int t = -DEMI; t <= DEMI; t++)
      for (int e = 0; e < 2; e++) {
        const float u = u0 + fabsf((float)t) * 0.7f + e;
        const int px = (int)floorf(a.x0() + sx + dx * u + tx * t) - ox;
        const int py = (int)floorf(a.y0() + sy + dy * u + ty * t) - oy;
        if (px >= 0 && py >= 0 && px < largeur && py < hauteur) image[py * largeur + px] = couleur;
      }
  }
}

}  // namespace arenecombat
