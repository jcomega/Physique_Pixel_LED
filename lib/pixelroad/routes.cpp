// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "routes.h"

#include <cmath>

namespace pixelroad {

namespace {
constexpr float PI_F = 3.14159265f;
constexpr float MARGE_NOEUD = 7;        // px : la voiture quitte sa voie à 7 px du carrefour
constexpr float MARGE_ROND = 13;        // ... à 13 px du centre d'un rond-point (hors de l'anneau)
constexpr float RAYON_ANNEAU = (RAYON_ILOT + RAYON_ROND_POINT) / 2;  // milieu de l'anneau

float decalageVoie(const Route& r) { return fmaxf(r.largeur / 4, 2.2f); }

// Direction de la route en u (vers les u croissants), normalisée ; dérivée |dP/du| dans longueurDu
void tangente(const Route& r, float u, float& fx, float& fy, float& longueurDu) {
  const float u0 = fmaxf(0, u - 0.01f), u1 = fminf(1, u + 0.01f);
  float x0, y0, x1, y1;
  Monde::point(r, u0, x0, y0);
  Monde::point(r, u1, x1, y1);
  const float dx = x1 - x0, dy = y1 - y0, d = sqrtf(dx * dx + dy * dy);
  fx = dx / d;
  fy = dy / d;
  longueurDu = d / (u1 - u0);
}

float marge(const Monde& m, int32_t ni, int32_t nj) { return m.rondPoint(ni, nj) ? MARGE_ROND : MARGE_NOEUD; }

// u de fin sur la route r parcourue dans le sens sens (marge avant le nœud visé)
float uFin(const Monde& m, const Route& r, int8_t sens) {
  int32_t ni, nj;
  noeudVise(r, sens, ni, nj);
  const float du = marge(m, ni, nj) / CASE;
  return sens > 0 ? 1 - du : du;
}

void bezier(const SurRoute& v, float t, float& x, float& y) {
  const float s = 1 - t;
  x = s * s * v.ax + 2 * s * t * v.cx + t * t * v.bx;
  y = s * s * v.ay + 2 * s * t * v.cy + t * t * v.by;
}

float lisse(float t) {
  t = fmaxf(0, fminf(1, t));
  return t * t * (3 - 2 * t);
}

void anneau(const SurRoute& v, float t, float& x, float& y) {
  // D'abord vers l'anneau dans l'axe de la route (le chemin d'arrivée peut être étroit), puis le
  // tour, puis la sortie dans l'axe de la route suivante : l'angle ne tourne qu'au milieu
  const float a = v.a0 + (v.a1 - v.a0) * lisse((t - 0.1f) / 0.8f);
  float r = RAYON_ANNEAU;
  if (t < 0.5f) r += (v.r0 - RAYON_ANNEAU) * (1 - lisse(t / 0.3f));
  else r += (v.r1 - RAYON_ANNEAU) * lisse((t - 0.7f) / 0.3f);
  x = v.cx + r * cosf(a);
  y = v.cy + r * sinf(a);
}

void pointLiaison(const SurRoute& v, float t, float& x, float& y) {
  if (v.anneau) anneau(v, t, x, y);
  else bezier(v, t, x, y);
}

void preparerLiaison(const Monde& m, SurRoute& v, Aiguillage& aiguillage) {
  int32_t ni, nj;
  noeudVise(v.route, v.sens, ni, nj);
  // Routes du nœud (sauf celle d'où l'on vient, si le demi-tour n'est pas permis) ; au bout d'un
  // cul-de-sac : demi-tour
  Route choix[4];
  int8_t sens[4];
  int n = 0;
  const bool tous = aiguillage.demiTourPermis();
  Route r;
  if (m.route(ni, nj, HORIZONTALE, r) && (tous || !memeRoute(r, v.route))) { choix[n] = r; sens[n++] = 1; }
  if (m.route(ni - 1, nj, HORIZONTALE, r) && (tous || !memeRoute(r, v.route))) { choix[n] = r; sens[n++] = -1; }
  if (m.route(ni, nj, VERTICALE, r) && (tous || !memeRoute(r, v.route))) { choix[n] = r; sens[n++] = 1; }
  if (m.route(ni, nj - 1, VERTICALE, r) && (tous || !memeRoute(r, v.route))) { choix[n] = r; sens[n++] = -1; }
  int k = 0;
  if (n == 0) {
    choix[0] = v.route;
    sens[0] = (int8_t)-v.sens;
  } else {
    k = aiguillage.choisir(v, ni, nj, choix, sens, n);
    if (k < 0 || k >= n) k = 0;
  }
  v.suivante = choix[k];
  v.sensSuivant = sens[k];
  const bool retour = memeRoute(v.suivante, v.route);  // demi-tour

  // Départ : la voiture où elle est ; arrivée : la voie de la route suivante, à la même marge
  float fax, fay, fbx, fby;
  pointVoie(v.route, v.u, v.sens, v.ax, v.ay, fax, fay);
  const bool rond = m.rondPoint(ni, nj);
  const float du = (rond ? MARGE_ROND : MARGE_NOEUD) / CASE;
  const float uDepart = v.sensSuivant > 0 ? du : 1 - du;
  pointVoie(v.suivante, uDepart, v.sensSuivant, v.bx, v.by, fbx, fby);
  v.anneau = rond;
  if (rond) {
    // Tour de l'anneau à droite (sens inverse des aiguilles d'une montre vu de dessus : angle
    // décroissant, y vers le bas) ; demi-tour = un tour complet
    v.cx = ni * (float)CASE;
    v.cy = nj * (float)CASE;
    v.a0 = atan2f(v.ay - v.cy, v.ax - v.cx);
    v.a1 = atan2f(v.by - v.cy, v.bx - v.cx);
    v.r0 = sqrtf((v.ax - v.cx) * (v.ax - v.cx) + (v.ay - v.cy) * (v.ay - v.cy));
    v.r1 = sqrtf((v.bx - v.cx) * (v.bx - v.cx) + (v.by - v.cy) * (v.by - v.cy));
    float delta = v.a0 - v.a1;
    while (delta <= 0.05f) delta += 2 * PI_F;
    while (delta > 2 * PI_F + 0.05f) delta -= 2 * PI_F;
    v.a1 = v.a0 - delta;
  } else {
    // Bézier : contrôle à la rencontre des deux directions (droites parallèles : au milieu)
    const float cr = fax * fby - fay * fbx;
    const float mx = (v.ax + v.bx) / 2, my = (v.ay + v.by) / 2;
    v.cx = mx;
    v.cy = my;
    if (fabsf(cr) > 0.2f) {
      // A + s fa = B - q fb
      const float ex = v.bx - v.ax, ey = v.by - v.ay;
      const float s = (ex * fby - ey * fbx) / cr;
      if (s > 0 && s < 30) {
        v.cx = v.ax + s * fax;
        v.cy = v.ay + s * fay;
      }
    } else if (retour || fax * fbx + fay * fby < 0) {
      v.cx = mx + fax * 8;  // demi-tour : boucle au-delà du nœud
      v.cy = my + fay * 8;
    }
  }
  // Longueur : 8 segments
  float l = 0, px = v.ax, py = v.ay;
  for (int s = 1; s <= 8; s++) {
    float x, y;
    pointLiaison(v, s / 8.0f, x, y);
    l += sqrtf((x - px) * (x - px) + (y - py) * (y - py));
    px = x;
    py = y;
  }
  v.longueur = fmaxf(l, 1);
  v.carrefour = true;
  v.t = 0;
  v.sauts++;
}
}  // namespace

void noeudVise(const Route& r, int8_t sens, int32_t& ni, int32_t& nj) {
  ni = r.i;
  nj = r.j;
  if (sens > 0) (r.axe == HORIZONTALE ? ni : nj)++;
}

bool memeRoute(const Route& a, const Route& b) { return a.i == b.i && a.j == b.j && a.axe == b.axe; }

void pointVoie(const Route& r, float u, int8_t sens, float& x, float& y, float& fx, float& fy) {
  float l;
  Monde::point(r, u, x, y);
  tangente(r, u, fx, fy, l);
  fx *= sens;
  fy *= sens;
  const float d = decalageVoie(r);
  x += -fy * d;  // droite de la direction (fx, fy) : (-fy, fx), y vers le bas
  y += fx * d;
}

float angleDe(float fx, float fy) { return atan2f(fx, -fy); }

void placerSurRoute(const Monde& monde, SurRoute& v, const Route& r, float u, int8_t sens) {
  v.route = r;
  v.u = u;
  v.sens = sens;
  v.carrefour = false;
  v.t = 0;
  v.uFin = uFin(monde, r, sens);
}

void demiTour(const Monde& monde, SurRoute& v) {
  if (v.carrefour) return;
  v.sens = (int8_t)-v.sens;
  v.uFin = uFin(monde, v.route, v.sens);
  // Déjà au-delà de la nouvelle fin (tout près du nœud de départ) : la liaison partira de là
  if ((v.sens > 0 && v.u > v.uFin) || (v.sens < 0 && v.u < v.uFin)) v.u = v.uFin;
}

void avancerSurRoute(const Monde& monde, SurRoute& v, float d, Aiguillage& aiguillage) {
  for (int garde = 0; garde < 4 && d > 0; garde++) {
    if (v.carrefour) {
      const float reste = (1 - v.t) * v.longueur;
      if (d < reste) {
        v.t += d / v.longueur;
        return;
      }
      d -= reste;
      v.carrefour = false;
      v.route = v.suivante;
      v.sens = v.sensSuivant;
      const float du = (v.anneau ? MARGE_ROND : MARGE_NOEUD) / CASE;
      v.u = v.sens > 0 ? du : 1 - du;
      v.uFin = uFin(monde, v.route, v.sens);
    } else {
      float fx, fy, l;
      tangente(v.route, v.u, fx, fy, l);
      const float reste = (v.sens > 0 ? v.uFin - v.u : v.u - v.uFin) * l;
      if (d < reste) {
        v.u += v.sens * d / l;
        return;
      }
      d -= fmaxf(reste, 0);
      v.u = v.uFin;
      preparerLiaison(monde, v, aiguillage);
    }
  }
}

void poserSurRoute(const SurRoute& v, float& x, float& y, float& angle) {
  float fx, fy;
  if (!v.carrefour) {
    pointVoie(v.route, v.u, v.sens, x, y, fx, fy);
  } else {
    pointLiaison(v, v.t, x, y);
    float x0, y0, x1, y1;
    pointLiaison(v, fmaxf(0, v.t - 0.05f), x0, y0);
    pointLiaison(v, fminf(1, v.t + 0.05f), x1, y1);
    fx = x1 - x0;
    fy = y1 - y0;
  }
  angle = angleDe(fx, fy);
}

}  // namespace pixelroad
