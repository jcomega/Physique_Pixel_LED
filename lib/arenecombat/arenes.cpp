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

namespace arenecombat {

using pixelroad::hacher;
using pixelroad::Objet;
using pixelroad::Sol;

namespace {
constexpr uint32_t SEL_SORTIE = 0xA7E;
constexpr float PI_F = 3.14159265f;
constexpr int N = COTE_GRILLE;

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

// Cellule libre (hors grille : libre, c'est l'arène voisine)
bool libreCellule(const uint8_t* g, int x, int y) {
  if (x < 0 || y < 0 || x >= N || y >= N) return true;
  return g[y * N + x] == LIBRE || g[y * N + x] == PISTE;
}

// Assez de place pour une voiture : la cellule et celles à DEGAGEMENT autour
bool large(const uint8_t* g, int x, int y) {
  for (int b = -DEGAGEMENT; b <= DEGAGEMENT; b++)
    for (int a = -DEGAGEMENT; a <= DEGAGEMENT; a++)
      if (!libreCellule(g, x + a, y + b)) return false;
  return true;
}

// Cellules du bord b dans l'ouverture o (sur la première rangée intérieure)
int cellulesOuverture(const Ouverture& o, int* xs, int* ys) {
  int n = 0;
  for (int k = 0; k < N; k++) {
    const float le = k * PAS_GRILLE + PAS_GRILLE / 2.0f;
    if (!dansOuverture(o, le)) continue;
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

// Eau et objets bloquants (ne dépendent pas des ouvertures : calculés une fois par arène)
void remplirSol(const Monde& m, Arene& a) {
  const float x0 = a.x0(), y0 = a.y0();
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++)
      a.grille[gy * N + gx] =
          m.sol(x0 + gx * PAS_GRILLE + PAS_GRILLE / 2.0f, y0 + gy * PAS_GRILLE + PAS_GRILLE / 2.0f) == Sol::EAU ? EAU : LIBRE;
  // Objets bloquants des cases de l'arène et de leurs voisines (ils peuvent déborder)
  Objet objets[pixelroad::MAX_OBJETS];
  for (int32_t j = a.cj - 1; j <= a.cj + CASES_ARENE; j++)
    for (int32_t i = a.ci - 1; i <= a.ci + CASES_ARENE; i++) {
      const int n = m.objets(i, j, objets);
      for (int k = 0; k < n; k++) {
        const Objet& o = objets[k];
        if (!o.bloquant) continue;
        const float r = fmaxf(o.demiL, o.demiH);
        const int gx0 = (int)floorf((o.x - x0 - r) / PAS_GRILLE), gx1 = (int)floorf((o.x - x0 + r) / PAS_GRILLE);
        const int gy0 = (int)floorf((o.y - y0 - r) / PAS_GRILLE), gy1 = (int)floorf((o.y - y0 + r) / PAS_GRILLE);
        for (int gy = gy0 < 0 ? 0 : gy0; gy <= gy1 && gy < N; gy++)
          for (int gx = gx0 < 0 ? 0 : gx0; gx <= gx1 && gx < N; gx++) {
            const float dx = x0 + gx * PAS_GRILLE + PAS_GRILLE / 2.0f - o.x, dy = y0 + gy * PAS_GRILLE + PAS_GRILLE / 2.0f - o.y;
            const bool dedans = o.rond ? dx * dx + dy * dy < o.demiL * o.demiL : fabsf(dx) < o.demiL && fabsf(dy) < o.demiH;
            if (dedans) a.grille[gy * N + gx] = OBJET;
          }
      }
    }
}

// Murs : à moins de EPAISSEUR_MUR px d'un bord, sauf dans l'entrée et la sortie
void poserMurs(Arene& a) {
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++) {
      const float lx = gx * PAS_GRILLE + PAS_GRILLE / 2.0f, ly = gy * PAS_GRILLE + PAS_GRILLE / 2.0f;
      const bool murG = lx < EPAISSEUR_MUR, murD = lx > COTE_ARENE - EPAISSEUR_MUR;
      const bool murH = ly < EPAISSEUR_MUR, murB = ly > COTE_ARENE - EPAISSEUR_MUR;
      auto ouvert = [&](Bord b, float le) {
        return (a.entree.bord == b && dansOuverture(a.entree, le)) || (a.sortie.bord == b && dansOuverture(a.sortie, le));
      };
      if ((murG && !ouvert(GAUCHE, ly)) || (murD && !ouvert(DROITE, ly)) || (murH && !ouvert(HAUT, lx)) ||
          (murB && !ouvert(BAS, lx)))
        a.grille[gy * N + gx] = MUR;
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
      if (c == MUR) continue;
      const float px = gx * PAS_GRILLE + PAS_GRILLE / 2.0f, py = gy * PAS_GRILLE + PAS_GRILLE / 2.0f;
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

// Cellules atteintes depuis l'entrée par une voiture (parcours en largeur sur les cellules
// assez larges) ; true si la sortie est atteinte
uint8_t atteint[N * N];
bool parcourirDepuisEntree(const Arene& a) {
  static int16_t file[N * N];
  static uint8_t vu[N * N];
  memset(vu, 0, sizeof(vu));
  memset(atteint, 0, sizeof(atteint));
  int xs[N], ys[N];
  int debut = 0, fin = 0;
  const int ne = cellulesOuverture(a.entree, xs, ys);
  for (int k = 0; k < ne; k++) {
    const int c = ys[k] * N + xs[k];
    vu[c] = 1;
    if (large(a.grille, xs[k], ys[k])) file[fin++] = (int16_t)c;
  }
  int sx[N], sy[N];
  const int ns = cellulesOuverture(a.sortie, sx, sy);
  bool sortie = false;
  while (debut < fin) {
    const int k = file[debut++];
    const int x = k % N, y = k / N;
    atteint[k] = 1;
    for (int s = 0; s < ns; s++)
      if (sx[s] == x && sy[s] == y) sortie = true;
    const int voisins[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& v : voisins) {
      const int nx = x + v[0], ny = y + v[1];
      if (nx < 0 || ny < 0 || nx >= N || ny >= N || vu[ny * N + nx]) continue;
      vu[ny * N + nx] = 1;
      if (large(a.grille, nx, ny)) file[fin++] = (int16_t)(ny * N + nx);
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
      if (!libreCellule(a.grille, (int)floorf(x / PAS_GRILLE), (int)floorf(y / PAS_GRILLE))) return false;
    }
  return true;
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
      for (int k = 0; k < 2; k++) {
        a.departs[k].x = a.x0() + lx[k];
        a.departs[k].y = a.y0() + ly[k];
        a.departs[k].angle = atan2f(dx, -dy);
      }
      return true;
    }
  return false;
}

// Clairière de terre devant l'entrée (quand aucune place de départ n'est libre)
void degagerEntree(Arene& a) {
  float ex, ey, dx, dy, tx, ty;
  pointOuverture(a.entree, ex, ey);
  directions(a.entree.bord, dx, dy, tx, ty);
  for (int gy = 0; gy < N; gy++)
    for (int gx = 0; gx < N; gx++) {
      uint8_t& c = a.grille[gy * N + gx];
      if (c == MUR) continue;
      const float px = gx * PAS_GRILLE + PAS_GRILLE / 2.0f - ex, py = gy * PAS_GRILLE + PAS_GRILLE / 2.0f - ey;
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

bool passage(const Arene& a) { return parcourirDepuisEntree(a); }

void preparerArene(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a) {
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
  // Sorties permises : à droite, ou dans le même sens vertical (après une marche à droite : en
  // haut ou en bas) ; jamais à gauche : on ne repasse jamais par une arène déjà traversée
  Bord permis[3];
  int nb = 0;
  permis[nb++] = DROITE;
  if (marche == DROITE || marche == HAUT) permis[nb++] = HAUT;
  if (marche == DROITE || marche == BAS) permis[nb++] = BAS;
  // Ordre au hasard des bords, puis 3 positions par bord
  const uint32_t h = hacher(graine ^ SEL_SORTIE, a.numero, 0, 1);
  const int decalage = (int)(h % (uint32_t)nb);
  const int base = 28 + (int)((h >> 8) % 73u);  // 28 à 100
  const int positions[3] = {base, COTE_ARENE / 2, COTE_ARENE - base};
  static uint8_t sol[COTE_GRILLE * COTE_GRILLE];
  remplirSol(monde, a);
  memcpy(sol, a.grille, sizeof(sol));
  bool trouve = false;
  Ouverture premiere;
  for (int b = 0; b < nb && !trouve; b++)
    for (int p = 0; p < 3 && !trouve; p++) {
      a.sortie.bord = permis[(b + decalage) % nb];
      a.sortie.centre = positions[p];
      if (b == 0 && p == 0) premiere = a.sortie;
      a.piste = false;
      memcpy(a.grille, sol, sizeof(sol));
      poserMurs(a);
      trouve = parcourirDepuisEntree(a);
    }
  if (!trouve) {
    // Pas de passage naturel : piste de terre vers la première sortie tirée
    a.sortie = premiere;
    memcpy(a.grille, sol, sizeof(sol));
    poserMurs(a);
    tracerPiste(a);
    parcourirDepuisEntree(a);
  }
  // Places de départ (ne dépendent que de l'entrée) ; sinon clairière devant l'entrée
  if (!placerDeparts(a)) {
    degagerEntree(a);
    parcourirDepuisEntree(a);
    placerDeparts(a);
  }
}

namespace {
using pixelroad::rgb565;
// Mur de béton : de l'extérieur vers l'intérieur (4 px), joints tous les 8 px
constexpr uint16_t MUR_TEINTES[EPAISSEUR_MUR] = {rgb565(70, 70, 78), rgb565(120, 120, 128), rgb565(150, 150, 158),
                                                 rgb565(190, 190, 196)};
constexpr uint16_t MUR_JOINT = rgb565(90, 90, 98), MUR_BOUT = rgb565(50, 50, 58);
constexpr uint16_t TERRE[3] = {rgb565(120, 95, 60), rgb565(106, 84, 53), rgb565(134, 107, 68)};
constexpr uint16_t PLANCHE = rgb565(150, 118, 84), PLANCHE_JOINT = rgb565(110, 84, 58), GARDE_CORPS = rgb565(70, 55, 40);
}  // namespace

void peindreArene(const Arene& a, int32_t i, int32_t j, uint16_t* pixels) {
  const int ox = (int)(i - a.ci) * CASE, oy = (int)(j - a.cj) * CASE;  // coin de la tuile dans l'arène
  for (int y = 0; y < CASE; y++)
    for (int x = 0; x < CASE; x++) {
      const int lx = ox + x, ly = oy + y;
      if (lx < 0 || ly < 0 || lx >= COTE_ARENE || ly >= COTE_ARENE) continue;
      uint16_t& p = pixels[y * CASE + x];
      const uint8_t c = a.grille[(ly / PAS_GRILLE) * N + lx / PAS_GRILLE];
      if (c == MUR) {
        // Distance au bord extérieur et position le long du mur (du mur le plus proche)
        const int d[4] = {ly, COTE_ARENE - 1 - lx, COTE_ARENE - 1 - ly, lx};
        int b = 0;
        for (int k = 1; k < 4; k++)
          if (d[k] < d[b]) b = k;
        const int le = (b == HAUT || b == BAS) ? lx : ly;
        const Ouverture* o = nullptr;
        if (a.entree.bord == b) o = &a.entree;
        if (a.sortie.bord == b && (!o || std::abs(le - a.sortie.centre) < std::abs(le - o->centre))) o = &a.sortie;
        const bool bout = o && fabsf(le + 0.5f - o->centre) <= LARGEUR_OUVERTURE / 2.0f + PAS_GRILLE;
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

}  // namespace arenecombat
