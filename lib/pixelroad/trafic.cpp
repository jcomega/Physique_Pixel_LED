// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "trafic.h"

#include <cmath>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr float PI_F = 3.14159265f;
constexpr uint32_t SEL_TRAFIC = 0x7AF1C;
constexpr float MARGE_NOEUD = 7;        // px : la voiture quitte sa voie à 7 px du carrefour
constexpr float MARGE_ROND = 13;        // ... à 13 px du centre d'un rond-point (hors de l'anneau)
constexpr float RAYON_ANNEAU = (RAYON_ILOT + RAYON_ROND_POINT) / 2;  // milieu de l'anneau
constexpr float VITESSES[] = {34, 27, 20};  // px/s : grande route, route, chemin (ordre de TypeRoute)
constexpr float ACCELERATION = 46, FREINAGE = 165;  // px/s²
constexpr float DISTANCE_SUIVI = 17;    // px : regarde devant jusqu'à 17 px
constexpr float ECART_ARRET = 10;       // px : arrêtée à 10 px de la voiture de devant
constexpr float COULOIR = 4.65f;        // px : demi-largeur du couloir regardé devant
constexpr float VITESSE_BLOQUEE = 1;    // px/s : plus lente à cause du trafic = bloquée (compte vers BLOQUEE_S)
constexpr float ECART_APPARITION = 17;  // px : pas d'apparition si une voiture est plus près
constexpr float ECART_JOUEUR = 23;      // px : ... ou le joueur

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

// Point de la voie (à droite dans le sens de la marche) et direction de la marche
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

bool memeRoute(const Route& a, const Route& b) { return a.i == b.i && a.j == b.j && a.axe == b.axe; }

// Nœud vers lequel roule la voiture
void noeudVise(const Route& r, int8_t sens, int32_t& ni, int32_t& nj) {
  ni = r.i;
  nj = r.j;
  if (sens > 0) (r.axe == HORIZONTALE ? ni : nj)++;
}

float marge(const Monde& m, int32_t ni, int32_t nj) { return m.rondPoint(ni, nj) ? MARGE_ROND : MARGE_NOEUD; }

// u de fin sur la route r parcourue dans le sens sens (marge avant le nœud visé)
float uFin(const Monde& m, const Route& r, int8_t sens) {
  int32_t ni, nj;
  noeudVise(r, sens, ni, nj);
  const float du = marge(m, ni, nj) / CASE;
  return sens > 0 ? 1 - du : du;
}

void bezier(const VoitureTrafic& v, float t, float& x, float& y) {
  const float s = 1 - t;
  x = s * s * v.ax + 2 * s * t * v.cx + t * t * v.bx;
  y = s * s * v.ay + 2 * s * t * v.cy + t * t * v.by;
}

float lisse(float t) {
  t = fmaxf(0, fminf(1, t));
  return t * t * (3 - 2 * t);
}

void anneau(const VoitureTrafic& v, float t, float& x, float& y) {
  // D'abord vers l'anneau dans l'axe de la route (le chemin d'arrivée peut être étroit), puis le
  // tour, puis la sortie dans l'axe de la route suivante : l'angle ne tourne qu'au milieu
  const float a = v.a0 + (v.a1 - v.a0) * lisse((t - 0.1f) / 0.8f);
  float r = RAYON_ANNEAU;
  if (t < 0.5f) r += (v.r0 - RAYON_ANNEAU) * (1 - lisse(t / 0.3f));
  else r += (v.r1 - RAYON_ANNEAU) * lisse((t - 0.7f) / 0.3f);
  x = v.cx + r * cosf(a);
  y = v.cy + r * sinf(a);
}

void pointLiaison(const VoitureTrafic& v, float t, float& x, float& y) {
  if (v.anneau) anneau(v, t, x, y);
  else bezier(v, t, x, y);
}
}  // namespace

bool chevauchent(float x1, float y1, float a1, float l1, float w1, float x2, float y2, float a2, float l2,
                 float w2, float marge) {
  const float dx = x2 - x1, dy = y2 - y1;
  const float r = l1 + w1 + l2 + w2 + marge;
  if (dx * dx + dy * dy > r * r) return false;
  // Axes : avant et droite de chacun (y vers le bas, angle 0 = vers le haut)
  const float f1x = sinf(a1), f1y = -cosf(a1), f2x = sinf(a2), f2y = -cosf(a2);
  const float axes[4][2] = {{f1x, f1y}, {-f1y, f1x}, {f2x, f2y}, {-f2y, f2x}};
  for (const auto& a : axes) {
    const float d = fabsf(dx * a[0] + dy * a[1]);
    const float e1 = l1 * fabsf(f1x * a[0] + f1y * a[1]) + w1 * fabsf(-f1y * a[0] + f1x * a[1]);
    const float e2 = l2 * fabsf(f2x * a[0] + f2y * a[1]) + w2 * fabsf(-f2y * a[0] + f2x * a[1]);
    if (d >= e1 + e2 + marge) return false;
  }
  return true;
}

int Trafic::nombre() const {
  int n = 0;
  for (const VoitureTrafic& v : voitures_) n += v.active;
  return n;
}

void Trafic::poser(const VoitureTrafic& v, float& x, float& y, float& angle) const {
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

float Trafic::vitesseVisee(const VoitureTrafic& v) const {
  float vitesse = VITESSES[(int)v.route.type];
  if (v.route.forme == Forme::SERREE) vitesse *= 0.78f;
  if (v.carrefour) vitesse *= 0.62f;
  return vitesse;
}

// Nombre de routes qui partent du nœud (i, j) (1 = cul-de-sac)
static int routesDuNoeud(const Monde& m, int32_t i, int32_t j) {
  Route r;
  return (int)m.route(i, j, HORIZONTALE, r) + (int)m.route(i - 1, j, HORIZONTALE, r) + (int)m.route(i, j, VERTICALE, r) +
         (int)m.route(i, j - 1, VERTICALE, r);
}

void Trafic::preparerLiaison(VoitureTrafic& v) {
  const Monde& m = *monde_;
  int32_t ni, nj;
  noeudVise(v.route, v.sens, ni, nj);
  // Routes du carrefour (sauf celle d'où l'on vient) ; au bout d'un cul-de-sac : demi-tour
  Route choix[4];
  int8_t sens[4];
  int n = 0;
  Route r;
  if (m.route(ni, nj, HORIZONTALE, r) && !memeRoute(r, v.route)) { choix[n] = r; sens[n++] = 1; }
  if (m.route(ni - 1, nj, HORIZONTALE, r) && !memeRoute(r, v.route)) { choix[n] = r; sens[n++] = -1; }
  if (m.route(ni, nj, VERTICALE, r) && !memeRoute(r, v.route)) { choix[n] = r; sens[n++] = 1; }
  if (m.route(ni, nj - 1, VERTICALE, r) && !memeRoute(r, v.route)) { choix[n] = r; sens[n++] = -1; }
  // Routes qui mènent à un cul-de-sac évitées s'il y a un autre choix (sinon bouchons au bout)
  int sorties = 0;
  for (int k = 0; k < n; k++) {
    int32_t ai, aj;
    noeudVise(choix[k], sens[k], ai, aj);
    if (routesDuNoeud(m, ai, aj) > 1) {
      choix[sorties] = choix[k];
      sens[sorties++] = sens[k];
    }
  }
  if (sorties > 0) n = sorties;
  bool demiTour = false;
  if (n == 0) {
    choix[0] = v.route;
    sens[0] = (int8_t)-v.sens;
    n = 1;
    demiTour = true;
  }
  const int k = (int)(hacher(m.graine() ^ SEL_TRAFIC, v.id, v.sauts, 71) % (uint32_t)n);
  v.suivante = choix[k];
  v.sensSuivant = sens[k];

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
    } else if (demiTour || fax * fbx + fay * fby < 0) {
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

void Trafic::avancer(VoitureTrafic& v, float d) {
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
      v.uFin = uFin(*monde_, v.route, v.sens);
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
      preparerLiaison(v);
    }
  }
}

bool Trafic::ajouter(const Route& r, float u, int8_t sens, float jx, float jy) {
  VoitureTrafic* libre = nullptr;
  for (VoitureTrafic& v : voitures_)
    if (!v.active) { libre = &v; break; }
  if (!libre) return false;
  float x, y, fx, fy;
  pointVoie(r, u, sens, x, y, fx, fy);
  if ((x - jx) * (x - jx) + (y - jy) * (y - jy) < ECART_JOUEUR * ECART_JOUEUR) return false;
  for (const VoitureTrafic& o : voitures_)
    if (o.active && (x - o.x) * (x - o.x) + (y - o.y) * (y - o.y) < ECART_APPARITION * ECART_APPARITION) return false;
  VoitureTrafic& v = *libre;
  v = VoitureTrafic();
  v.active = true;
  v.route = r;
  v.u = u;
  v.sens = sens;
  v.uFin = uFin(*monde_, r, sens);
  v.id = (uint16_t)compteur_;
  v.couleur = (uint8_t)(compteur_ % NB_COULEURS_TRAFIC);
  v.x = x;
  v.y = y;
  v.angle = angleDe(fx, fy);
  v.v = vitesseVisee(v);
  return true;
}

void Trafic::commencer(const Monde& monde, float x, float y) {
  monde_ = &monde;
  for (VoitureTrafic& v : voitures_) v.active = false;
  horloge_ = PERIODE_APPARITION_S;
  compteur_ = 0;
  rangee_ = -1;
  // Départ : quelques voitures sur les routes autour (visibles ou non), tirées de la graine
  const int32_t ci = (int32_t)floorf(x / CASE), cj = (int32_t)floorf(y / CASE);
  int places = 0;
  for (int32_t j = cj - 2; j <= cj + 2 && places < MAX_TRAFIC / 2; j++)
    for (int32_t i = ci - 2; i <= ci + 2 && places < MAX_TRAFIC / 2; i++)
      for (int axe = 0; axe < 2 && places < MAX_TRAFIC / 2; axe++) {
        Route r;
        if (!monde.route(i, j, (Axe)axe, r)) continue;
        if (hasard01(monde.graine() ^ SEL_TRAFIC, i, j, 10 + axe) > 0.3f) continue;
        const int8_t sens = hasard01(monde.graine() ^ SEL_TRAFIC, i, j, 20 + axe) < 0.5f ? 1 : -1;
        compteur_++;
        places += ajouter(r, 0.5f, sens, x, y);
      }
}

int Trafic::touche(float x, float y, float angle, float demiL, float demiW) const {
  for (int k = 0; k < MAX_TRAFIC; k++) {
    const VoitureTrafic& v = voitures_[k];
    if (v.active && chevauchent(x, y, angle, demiL, demiW, v.x, v.y, v.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W)) return k;
  }
  return -1;
}

void Trafic::heurtee(int k) {
  if (k < 0 || k >= MAX_TRAFIC) return;
  voitures_[k].arret = ARRET_CHOC_S;
  voitures_[k].v = 0;
}

void Trafic::actualiser(float dt, const Voiture& joueur) {
  if (!monde_) return;
  const Monde& m = *monde_;
  // Disparitions, puis recherche d'une route où apparaître (une rangée de cases par image)
  horloge_ -= dt;
  if (horloge_ <= 0 && rangee_ < 0) {
    horloge_ = PERIODE_APPARITION_S;
    for (VoitureTrafic& v : voitures_) {
      const float dx = v.x - joueur.x, dy = v.y - joueur.y;
      if (v.active && dx * dx + dy * dy > DISPARITION * DISPARITION) v.active = false;
    }
    if (nombre() < MAX_TRAFIC) {
      rangee_ = 0;
      nbCandidates_ = 0;
      ci_ = (int32_t)floorf(joueur.x / CASE);
      cj_ = (int32_t)floorf(joueur.y / CASE);
    }
  }
  if (rangee_ >= 0) {
    // Routes dont le milieu est hors de l'écran mais pas trop loin
    const int32_t j = cj_ - RAYON_RECHERCHE_TRAFIC + rangee_;
    for (int32_t i = ci_ - RAYON_RECHERCHE_TRAFIC; i <= ci_ + RAYON_RECHERCHE_TRAFIC; i++)
      for (int axe = 0; axe < 2 && nbCandidates_ < 64; axe++) {
        Route r;
        if (!m.route(i, j, (Axe)axe, r)) continue;
        float mx, my;
        Monde::point(r, 0.5f, mx, my);
        const float dx = mx - joueur.x, dy = my - joueur.y;
        if (fmaxf(fabsf(dx), fabsf(dy)) <= APPARITION_MIN) continue;
        if (dx * dx + dy * dy >= APPARITION_MAX * APPARITION_MAX) continue;
        candidates_[nbCandidates_++] = r;
      }
    if (++rangee_ > 2 * RAYON_RECHERCHE_TRAFIC) {
      rangee_ = -1;
      const int n = nbCandidates_;
      if (n > 0) {
        const uint32_t h = hacher(m.graine() ^ SEL_TRAFIC, (int32_t)compteur_, 0, 69);
        for (int k = 0; k < n && k < 12; k++) {
          const Route& r = candidates_[(h + k) % n];
          compteur_++;
          const int8_t sens = hacher(m.graine() ^ SEL_TRAFIC, (int32_t)compteur_, 1, 70) & 1 ? 1 : -1;
          if (ajouter(r, 0.49f, sens, joueur.x, joueur.y)) break;
        }
      }
    }
  }

  // Déplacement
  for (VoitureTrafic& v : voitures_) {
    if (!v.active) continue;
    if (v.arret > 0) {
      v.arret -= dt;
      v.v = 0;
      continue;
    }
    // Vitesse visée, réduite derrière le joueur ou une voiture (dans un couloir devant)
    float vise = vitesseVisee(v);
    const float fx = sinf(v.angle), fy = -cosf(v.angle);
    auto devant = [&](float ox, float oy, float& ecart) {
      const float dx = ox - v.x, dy = oy - v.y;
      const float l = dx * fx + dy * fy;
      if (l > 0 && l < DISTANCE_SUIVI && fabsf(dx * fy - dy * fx) < COULOIR && l < ecart) ecart = l;
    };
    float ecartJoueur = 1e9f, ecartTrafic = 1e9f;
    devant(joueur.x, joueur.y, ecartJoueur);
    // Voitures qui viennent en face ignorées : sur un chemin, l'autre voie est dans le couloir
    for (const VoitureTrafic& o : voitures_)
      if (&o != &v && o.active && sinf(o.angle) * fx - cosf(o.angle) * fy > -0.5f) devant(o.x, o.y, ecartTrafic);
    // Bloquée depuis BLOQUEE_S par d'autres voitures du trafic (face à face, cul-de-sac) : elle ne
    // les regarde plus et passe à travers jusqu'à être dégagée
    const bool passe = v.bloquee >= BLOQUEE_S;
    const float ecart = passe ? ecartJoueur : fminf(ecartJoueur, ecartTrafic);
    if (ecart < DISTANCE_SUIVI) vise *= fmaxf(0, fminf(1, (ecart - ECART_ARRET) / (DISTANCE_SUIVI - ECART_ARRET)));
    v.v += fmaxf(-FREINAGE * dt, fminf(ACCELERATION * dt, vise - v.v));
    // Presque arrêtée à cause du trafic (elle peut s'approcher au ralenti sans fin) : compte
    const bool arreteeParTrafic = v.v < VITESSE_BLOQUEE && ecartTrafic < ecartJoueur && !passe;
    if (v.v <= 0) {
      v.v = 0;
      if (arreteeParTrafic) v.bloquee += dt;
      continue;
    }
    // Nouvelle position sur une copie : refusée si elle chevauche le joueur ou une autre voiture
    VoitureTrafic essai = v;
    avancer(essai, v.v * dt);
    float x, y, a;
    poser(essai, x, y, a);
    if (chevauchent(x, y, a, TRAFIC_DEMI_L, TRAFIC_DEMI_W, joueur.x, joueur.y, joueur.angle, DEMI_LONGUEUR,
                    DEMI_LARGEUR, 0.1f)) {
      v.v = 0;
      continue;
    }
    bool gene = false;
    for (const VoitureTrafic& o : voitures_)
      if (&o != &v && o.active &&
          chevauchent(x, y, a, TRAFIC_DEMI_L, TRAFIC_DEMI_W, o.x, o.y, o.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W, 0.35f)) {
        gene = true;
        break;
      }
    // Gênée par une autre voiture : elle attend ; au bout de BLOQUEE_S (deux voitures face à face
    // dans un carrefour), elle passe à travers jusqu'à être dégagée
    if (gene && !passe) {
      v.v = 0;
      v.bloquee += dt;
      continue;
    }
    // Dégagée (rien qui gêne ni devant) : elle regarde de nouveau les autres
    essai.bloquee = gene || (passe && ecartTrafic < DISTANCE_SUIVI) ? v.bloquee : arreteeParTrafic ? v.bloquee + dt : 0;
    essai.x = x;
    essai.y = y;
    essai.angle = a;
    v = essai;
  }
}

}  // namespace pixelroad
