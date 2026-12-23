// Calculs lourds (sol pixel par pixel) : optimisés pour la vitesse sur l'ESP32 (le projet
// est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "monde.h"

#include <cmath>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr float PI_F = 3.14159265f;

// Numéros d'usage du hasard (un par décision : elles restent indépendantes)
enum : uint32_t {
  SEL_TEMPERATURE = 1, SEL_HUMIDITE, SEL_URBAIN, SEL_DEFORME_X, SEL_DEFORME_Y,
  SEL_GRANDE_LIGNE, SEL_GRANDE_COLONNE, SEL_PRESENCE, SEL_TYPE, SEL_FORME, SEL_SENS,
  SEL_ROND_POINT, SEL_RIVIERE, SEL_RIVIERE_DETAIL, SEL_LAC, SEL_CHAMP, SEL_TERRE,
  SEL_OBJET, SEL_PIECE, SEL_TYPE_PIECE, SEL_PLACE_PIECE,
  SEL_REGION_X = 900, SEL_REGION_Y, SEL_ORDRE_REGIONS
};

constexpr float LARGEUR_GRANDE = 15, LARGEUR_ROUTE = 11, LARGEUR_CHEMIN = 8;
constexpr float LARGEUR_TROTTOIR = 5;  // béton le long des routes en ville
constexpr float LARGEUR_PONT_MIN = 14;  // px : sur l'eau, une route plus étroite est élargie (la voiture y fait demi-tour)
constexpr float LARGEUR_PONT_GRANDES = 18;  // px : la même chose dans AVENTURE (24 : trop large, l'eau disparaissait)
constexpr float DEPART_X = 32;         // milieu du bord (0, 0) -> (1, 0)
constexpr float ZONE_DEPART = 24;      // pas de décor si près du départ

// sin(pi u) et cos(pi u) pour u autour de [0, 1], par polynômes (sinf est lent sur l'ESP32) :
// écart < 0,001 avec les vraies valeurs
inline void sinCosPi(float u, float& s, float& c) {
  const float a = PI_F * (u - 0.5f), a2 = a * a;
  s = 1 - a2 * (0.5f - a2 * (1.0f / 24 - a2 * (1.0f / 720 - a2 * (1.0f / 40320))));  // cos(a)
  c = -a * (1 - a2 * (1.0f / 6 - a2 * (1.0f / 120 - a2 * (1.0f / 5040))));       // -sin(a)
}

// Profil de la route entre ses deux nœuds (0 aux deux bouts)
float profil(Forme forme, float u) {
  float s, c;
  sinCosPi(u, s, c);
  switch (forme) {
    case Forme::DOUCE: return s * s;
    case Forme::EN_S: return s * s * (2 * s * c) * 1.5f;  // sin(2 pi u) = 2 sin cos
    case Forme::SERREE: { const float s2 = s * s; return s2 * s2 * s2; }
    default: return 0;
  }
}

// Coupe d'une route courbe à la fraction u (0 < u < 1)
Coupe coupe(const Route& r, float u) {
  Coupe c;
  c.decalage = r.courbure * profil(r.forme, u);
  const float e = 0.01f;
  const float pente = r.courbure * (profil(r.forme, u + e) - profil(r.forme, u - e)) / (2 * e) / CASE;
  c.facteur = sqrtf(1 + pente * pente);
  return c;
}

// Coupe utile en le (position le long de la route) : seulement à l'intérieur d'une route courbe
bool coupeUtile(const Route& r, float le) {
  const float u = le / CASE;
  return u > 0 && u < 1 && r.forme != Forme::DROITE;
}

// Distance d'un point à une route (approchée : écart au profil corrigé par la pente), le et tr
// comptés depuis le nœud de départ (le long, en travers) ; c : coupe en le si coupeUtile()
float distanceDepuis(const Route& r, float le, float tr, const Coupe& c) {
  const float u = le / CASE;
  if (u <= 0) return sqrtf(le * le + tr * tr);                // bout arrondi (nœud de départ)
  if (u >= 1) { const float d = le - CASE; return sqrtf(d * d + tr * tr); }
  if (r.forme == Forme::DROITE) return fabsf(tr);
  return fabsf(tr - c.decalage) / c.facteur;
}

// Rejets : trop loin en travers pour toute route, puis pour cette route (ni sur elle ni sur son
// trottoir ; 1,6 : la distance réelle est au moins l'écart en travers divisé par 1,6 dans les
// virages les plus serrés)
constexpr float TRAVERS_MAX = 16 + LARGEUR_GRANDE / 2 + LARGEUR_TROTTOIR;
inline bool loinDeTouteRoute(float travers) { return fabsf(travers) > TRAVERS_MAX; }
inline bool loinDeLaRoute(const Route& r, float travers) {
  return fabsf(travers) > 1.6f * (fabsf(r.courbure) + r.largeur / 2 + LARGEUR_TROTTOIR);
}

int priorite(TypeRoute t) { return t == TypeRoute::GRANDE ? 3 : t == TypeRoute::ROUTE ? 2 : 1; }
Sol solRoute(TypeRoute t) {
  return t == TypeRoute::GRANDE ? Sol::GRANDE_ROUTE : t == TypeRoute::ROUTE ? Sol::ROUTE : Sol::CHEMIN;
}

int32_t caseDe(float v) { return (int32_t)floorf(v / CASE); }
}  // namespace

void Monde::initialiser(uint32_t graine, bool allege, bool grandes) {
  graine_ = graine;
  allege_ = allege;
  grandes_ = grandes;
  largeurPont_ = grandes ? LARGEUR_PONT_GRANDES : LARGEUR_PONT_MIN;
  for (auto& e : cache_) e.valide = false;
  for (auto& e : cacheChamps_) e.valide = false;
}

// Monde allégé : les lacs commencent plus haut dans le bruit (bien plus petits)
constexpr float RETRAIT_LACS = 0.10f;

// Grandes régions : une par cellule de COTE_REGION px (autour d'un centre tiré dans la cellule), bords ondulés
constexpr float COTE_REGION = 700, ONDULATION_REGION = 90, PERIODE_ONDULATION = 230;

// Champs exacts en un nœud de la maille (12 calculs de bruit)
Monde::Champs Monde::champsCalcules(int32_t gx, int32_t gy) const {
  const float x = gx * (float)MAILLE, y = gy * (float)MAILLE;
  Champs c;
  // Frontières des régions déformées (±12 px) : les régions s'emboîtent au lieu de se couper net
  const float wx = x + 24 * (bruitValeur(graine_, x, y, 60, SEL_DEFORME_X) - 0.5f);
  const float wy = y + 24 * (bruitValeur(graine_, x, y, 60, SEL_DEFORME_Y) - 0.5f);
  c.region = -1;
  if (grandes_) {
    c.urbain = wx + ONDULATION_REGION * (bruitValeur(graine_, x, y, PERIODE_ONDULATION, SEL_DEFORME_X) - 0.5f);
    c.temperature = wy + ONDULATION_REGION * (bruitValeur(graine_, x, y, PERIODE_ONDULATION, SEL_DEFORME_Y) - 0.5f);
    c.humidite = 0;
    c.region = (int8_t)grandeRegion(c.urbain, c.temperature);
  } else {
    c.urbain = bruitDouble(graine_, wx, wy, 380, SEL_URBAIN);
    c.temperature = bruitDouble(graine_, wx, wy, 520, SEL_TEMPERATURE);
    c.humidite = bruitDouble(graine_, wx, wy, 440, SEL_HUMIDITE);
  }
  c.riviere = (bruitValeur(graine_, x, y, 260, SEL_RIVIERE) * 3 + bruitValeur(graine_, x, y, 70, SEL_RIVIERE_DETAIL)) / 4;
  c.lac = bruitDouble(graine_, x, y, 150, SEL_LAC);
  if (allege_) c.lac -= RETRAIT_LACS;
  c.champ = bruitValeur(graine_, x, y, 90, SEL_CHAMP);
  c.terreForet = bruitValeur(graine_, x, y, 40, SEL_TERRE);
  c.terreDesert = bruitValeur(graine_, x, y, 50, SEL_TERRE);
  return c;
}

const Monde::Champs& Monde::champsMaille(int32_t gx, int32_t gy) const {
  const uint32_t h = (uint32_t)(gx * 73856093) ^ (uint32_t)(gy * 19349663);
  EntreeChamps& e = cacheChamps_[(h ^ (h >> 11)) % TAILLE_CACHE_CHAMPS];
  if (!e.valide || e.gx != gx || e.gy != gy) {
    e.gx = gx;
    e.gy = gy;
    e.c = champsCalcules(gx, gy);
    e.valide = true;
  }
  return e.c;
}

// Champs en (x, y) : interpolés entre les 4 nœuds de la maille qui l'entourent. Les champs
// varient sur 50 à 500 px : la différence avec le calcul exact ne se voit pas, et c'est
// bien plus rapide (les nœuds sont gardés en cache)
Monde::Champs Monde::champs(float x, float y) const {
  const float fx = x / MAILLE, fy = y / MAILLE;
  const float x0 = floorf(fx), y0 = floorf(fy);
  const int32_t gx = (int32_t)x0, gy = (int32_t)y0;
  const Champs n[4] = {champsMaille(gx, gy), champsMaille(gx + 1, gy), champsMaille(gx, gy + 1),
                       champsMaille(gx + 1, gy + 1)};
  return interpoler(n, fx - x0, fy - y0);
}

Monde::Champs Monde::interpoler(const Champs* n, float tx, float ty) {
  auto melange = [&](float va, float vb, float vc, float vd) {
    const float haut = va + (vb - va) * tx, bas = vc + (vd - vc) * tx;
    return haut + (bas - haut) * ty;
  };
  Champs r;
#define PIXELROAD_MELANGE(champ) r.champ = melange(n[0].champ, n[1].champ, n[2].champ, n[3].champ)
  PIXELROAD_MELANGE(urbain);
  PIXELROAD_MELANGE(temperature);
  PIXELROAD_MELANGE(humidite);
  PIXELROAD_MELANGE(riviere);
  PIXELROAD_MELANGE(lac);
  PIXELROAD_MELANGE(champ);
  PIXELROAD_MELANGE(terreForet);
  PIXELROAD_MELANGE(terreDesert);
#undef PIXELROAD_MELANGE
  const int8_t reg = n[0].region;
  r.region = reg == n[1].region && reg == n[2].region && reg == n[3].region ? reg : -1;
  return r;
}

// Région dont le centre est le plus proche. Les cellules vont par blocs de 3 x 2, qui ont chacun les six régions dans
// un ordre tiré au hasard : aucune n'est jamais loin
Region Monde::grandeRegion(float x, float y) const {
  const int32_t ci = (int32_t)floorf(x / COTE_REGION), cj = (int32_t)floorf(y / COTE_REGION);
  float mieux = 1e30f;
  int32_t mi = ci, mj = cj;
  for (int32_t j = cj - 1; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) {
      const float dx = (i + 0.25f + 0.5f * hasard01(graine_, i, j, SEL_REGION_X)) * COTE_REGION - x;
      const float dy = (j + 0.25f + 0.5f * hasard01(graine_, i, j, SEL_REGION_Y)) * COTE_REGION - y;
      const float d = dx * dx + dy * dy;
      if (d >= mieux) continue;
      mieux = d;
      mi = i;
      mj = j;
    }
  const int32_t bi = (int32_t)floorf(mi / 3.0f), bj = (int32_t)floorf(mj / 2.0f);
  uint8_t ordre[6] = {0, 1, 2, 3, 4, 5};
  for (int k = 5; k > 0; k--) {
    const int a = (int)(hasard01(graine_, bi, bj, SEL_ORDRE_REGIONS + k) * (k + 1));
    const uint8_t t = ordre[k];
    ordre[k] = ordre[a];
    ordre[a] = t;
  }
  return (Region)ordre[(mj - 2 * bj) * 3 + mi - 3 * bi];
}

Region Monde::regionDe(const Champs& c) const {
  if (grandes_) return c.region >= 0 ? (Region)c.region : grandeRegion(c.urbain, c.temperature);
  if (c.urbain > 0.64f) return Region::VILLE;
  if (c.temperature > 0.62f && c.humidite < 0.48f) return Region::DESERT;
  if (c.temperature < 0.36f) return Region::NEIGE;
  if (c.humidite > 0.62f) return Region::LACS;
  if (c.humidite > 0.52f) return Region::FORET;
  return Region::CAMPAGNE;
}

Region Monde::region(float x, float y) const { return regionDe(champs(x, y)); }

bool Monde::routeCalculee(int32_t i, int32_t j, Axe axe, Route& r) const {
  r.i = i;
  r.j = j;
  r.axe = axe;
  // Grandes routes : lignes (horizontales) et colonnes (verticales) entières ; j = 0 en est une
  const bool grande = axe == HORIZONTALE ? (j == 0 || hasard01(graine_, j, 0, SEL_GRANDE_LIGNE) < 0.16f)
                                         : hasard01(graine_, 0, i, SEL_GRANDE_COLONNE) < 0.14f;
  const uint32_t selAxe = axe * 1000;
  if (grande) {
    r.type = TypeRoute::GRANDE;
    r.largeur = LARGEUR_GRANDE;
    const bool pres = axe == HORIZONTALE && j == 0 && i >= -1 && i <= 1;  // départ en ligne droite
    r.forme = pres ? Forme::DROITE : Forme::DOUCE;
    r.courbure = (hasard01(graine_, i, j, SEL_SENS + selAxe) < 0.5f ? -1 : 1) * 6.0f;
    return true;
  }

  float mx, my;  // milieu du bord : sa région décide
  if (axe == HORIZONTALE) { mx = (i + 0.5f) * CASE; my = j * (float)CASE; }
  else { mx = i * (float)CASE; my = (j + 0.5f) * CASE; }
  const Region reg = region(mx, my);
  static const float PRESENCE[] = {0.55f, 0.38f, 0.92f, 0.45f, 0.28f, 0.40f};  // ordre de Region
  if (hasard01(graine_, i, j, SEL_PRESENCE + selAxe) >= PRESENCE[(int)reg]) return false;

  const float t = hasard01(graine_, i, j, SEL_TYPE + selAxe);
  switch (reg) {
    case Region::VILLE: r.type = TypeRoute::ROUTE; break;
    case Region::FORET: r.type = t < 0.7f ? TypeRoute::CHEMIN : TypeRoute::ROUTE; break;
    case Region::DESERT: r.type = t < 0.8f ? TypeRoute::CHEMIN : TypeRoute::ROUTE; break;
    case Region::LACS: r.type = t < 0.4f ? TypeRoute::CHEMIN : TypeRoute::ROUTE; break;
    default: r.type = t < 0.5f ? TypeRoute::CHEMIN : TypeRoute::ROUTE; break;
  }
  r.largeur = r.type == TypeRoute::ROUTE ? LARGEUR_ROUTE : LARGEUR_CHEMIN;
  if (reg == Region::VILLE) {
    r.forme = Forme::DROITE;  // rues droites
    r.courbure = 0;
    return true;
  }
  const float f = hasard01(graine_, i, j, SEL_FORME + selAxe);
  r.forme = f < 0.25f ? Forme::DROITE : f < 0.6f ? Forme::DOUCE : f < 0.8f ? Forme::EN_S : Forme::SERREE;
  float amplitude = r.forme == Forme::SERREE ? 14 : 9;
  if (r.type == TypeRoute::CHEMIN) amplitude *= 1.15f;  // chemins plus sinueux
  r.courbure = (hasard01(graine_, i, j, SEL_SENS + selAxe) < 0.5f ? -1 : 1) * amplitude;
  return true;
}

bool Monde::route(int32_t i, int32_t j, Axe axe, Route& r) const {
  const uint32_t h = (uint32_t)(i * 73856093) ^ (uint32_t)(j * 19349663) ^ (axe * 83492791u);
  EntreeCache& e = cache_[h % TAILLE_CACHE];
  if (!e.valide || e.i != i || e.j != j || e.axe != axe) {
    e.i = i;
    e.j = j;
    e.axe = axe;
    e.existe = routeCalculee(i, j, axe, e.r);
    e.valide = true;
  }
  if (e.existe) r = e.r;
  return e.existe;
}

void Monde::point(const Route& r, float u, float& x, float& y) {
  const float decalage = r.courbure * profil(r.forme, u);
  if (r.axe == HORIZONTALE) {
    x = (r.i + u) * CASE;
    y = r.j * (float)CASE + decalage;
  } else {
    x = r.i * (float)CASE + decalage;
    y = (r.j + u) * CASE;
  }
}

bool Monde::rondPoint(int32_t i, int32_t j) const {
  Route r;
  const int degre = route(i, j, HORIZONTALE, r) + route(i - 1, j, HORIZONTALE, r) + route(i, j, VERTICALE, r) +
                    route(i, j - 1, VERTICALE, r);
  if (degre < 3) return false;
  if (j == 0 && i >= 0 && i <= 1) return false;  // pas au départ
  return hasard01(graine_, i, j, SEL_ROND_POINT) < 0.3f && region(i * (float)CASE, j * (float)CASE) != Region::DESERT;
}

namespace {
// Prise en compte d'une route (bord : distance au bord, négative dessus)
// distance = du point au milieu de la route (px) ; largeurPont : celle d'un pont, au moins
inline void examiner(float distance, const Route& r, float largeurPont, bool& surRoute, TypeRoute& type, float& bordMin,
                     float& bordPont) {
  const float bord = distance - r.largeur / 2;
  const float pont = distance - (r.largeur > largeurPont ? r.largeur : largeurPont) / 2;
  if (pont < bordPont) bordPont = pont;
  if (bord < bordMin) bordMin = bord;
  if (bord <= 0 && (!surRoute || priorite(r.type) > priorite(type))) {
    surRoute = true;
    type = r.type;
  }
}
// Nœud le plus proche du point et distance à ce nœud
inline float noeudProche(float x, float y, int32_t& ni, int32_t& nj) {
  ni = (int32_t)lroundf(x / CASE);
  nj = (int32_t)lroundf(y / CASE);
  const float dnx = x - ni * (float)CASE, dny = y - nj * (float)CASE;
  return sqrtf(dnx * dnx + dny * dny);
}
}  // namespace

Sol Monde::sol(float x, float y) const {
  const Champs ch = champs(x, y);
  const Region reg = regionDe(ch);

  // 1) Routes : la plus importante sous le point, et la distance au bord le plus proche
  Examen ex;
  int32_t ni, nj;
  const float dNoeud = noeudProche(x, y, ni, nj);
  if (dNoeud < RAYON_ROND_POINT && rondPoint(ni, nj)) {
    if (dNoeud < RAYON_ILOT) return reg == Region::NEIGE ? Sol::NEIGE : Sol::HERBE;  // îlot central
    ex.surRoute = true;
    ex.type = TypeRoute::ROUTE;
    ex.bordMin = 0;
  }
  const int32_t ci = caseDe(x), cj = caseDe(y);
  for (int axe = 0; axe < 2; axe++) {
    for (int a = 0; a < 2; a++) {       // les 2 lignes (ou colonnes) de nœuds voisines
      for (int b = -1; b <= 1; b++) {   // les 3 bords le long
        const int32_t i = axe == HORIZONTALE ? ci + b : ci + a;
        const int32_t j = axe == HORIZONTALE ? cj + a : cj + b;
        const float travers = axe == HORIZONTALE ? y - j * (float)CASE : x - i * (float)CASE;
        if (loinDeTouteRoute(travers)) continue;
        Route r;
        if (!route(i, j, (Axe)axe, r) || loinDeLaRoute(r, travers)) continue;
        const float le = axe == HORIZONTALE ? x - i * (float)CASE : y - j * (float)CASE;
        const Coupe c = coupeUtile(r, le) ? coupe(r, le / CASE) : Coupe();
        examiner(distanceDepuis(r, le, travers, c), r, largeurPont_, ex.surRoute, ex.type, ex.bordMin, ex.bordPont);
      }
    }
  }
  return solFinal(ch, reg, ex);
}

Sol Monde::solFinal(const Champs& ch, Region reg, const Examen& ex) {
  const bool froid = reg == Region::NEIGE;
  // 2) Eau : rivières et lacs (gelés au froid, à sec dans le désert)
  bool eau = false, berge = false, litSec = false;
  {
    const float ecart = fabsf(ch.riviere - 0.5f);
    if (ecart < 0.012f) eau = true;
    else if (ecart < 0.018f) berge = true;
    static const float SEUIL_LAC[] = {0.70f, 0.70f, 0.74f, 0.60f, 0.78f, 0.66f};  // ordre de Region
    const float lac = ch.lac;
    const float seuil = SEUIL_LAC[(int)reg];
    if (lac > seuil) eau = true;
    else if (lac > seuil - 0.025f) berge = true;
    if (reg == Region::DESERT && eau) {  // désert : lits à sec, sauf les grandes oasis
      litSec = lac <= seuil;
      if (litSec) eau = false;
    }
  }

  if (eau && (ex.surRoute || ex.bordPont <= 0)) return Sol::PONT;  // pont élargi au besoin
  if (ex.surRoute) return solRoute(ex.type);
  if (eau) return froid ? Sol::GLACE : Sol::EAU;
  if (litSec) return Sol::TERRE;
  if (berge) return froid ? Sol::NEIGE : reg == Region::VILLE ? Sol::BETON : Sol::SABLE;

  // 3) Sol de la région
  switch (reg) {
    case Region::VILLE: return ex.bordMin < LARGEUR_TROTTOIR ? Sol::BETON : Sol::HERBE;
    case Region::CAMPAGNE: return ch.champ > 0.55f ? Sol::CHAMP : Sol::HERBE;
    case Region::FORET: return ch.terreForet > 0.7f ? Sol::TERRE : Sol::HERBE;
    case Region::DESERT: return ch.terreDesert > 0.68f ? Sol::TERRE : Sol::SABLE;
    case Region::NEIGE: return Sol::NEIGE;
    default: return Sol::HERBE;
  }
}

// ---------- ZoneSol ----------
void ZoneSol::preparer(const Monde& monde, float x0, float y0, int largeur, int hauteur) {
  monde_ = &monde;
  graine_ = monde.graine();
  x0_ = x0;
  y0_ = y0;
  largeur_ = largeur < LARGEUR_MAX ? largeur : LARGEUR_MAX;
  hauteur_ = hauteur;
  const float x1 = x0 + largeur_ - 1, y1 = y0 + hauteur_ - 1;
  // Routes qui peuvent compter pour un point de la zone : pas rejetées en travers
  // (loinDeTouteRoute) pour au moins un point, et à moins de 32 px le long (plus loin, le
  // bout arrondi est à plus de 32 px : ni dessus ni sur le trottoir). Les autres routes que
  // regarde sol() sont rejetées ou trop loin : même résultat.
  nbRoutes_ = 0;
  for (int axe = 0; axe < 2; axe++) {
    const float tMin = axe == HORIZONTALE ? y0 : x0, tMax = axe == HORIZONTALE ? y1 : x1;  // en travers
    const float lMin = axe == HORIZONTALE ? x0 : y0, lMax = axe == HORIZONTALE ? x1 : y1;  // le long
    const int32_t t0 = (int32_t)ceilf((tMin - TRAVERS_MAX) / CASE), t1 = (int32_t)floorf((tMax + TRAVERS_MAX) / CASE);
    const int32_t l0 = (int32_t)ceilf((lMin - 32) / CASE) - 1, l1 = (int32_t)floorf((lMax + 32) / CASE);
    for (int32_t t = t0; t <= t1; t++)
      for (int32_t l = l0; l <= l1; l++) {
        const int32_t i = axe == HORIZONTALE ? l : t, j = axe == HORIZONTALE ? t : l;
        Route r;
        if (nbRoutes_ < MAX_ROUTES && monde.route(i, j, (Axe)axe, r)) routes_[nbRoutes_++] = r;
      }
  }
  // Routes horizontales : coupe à chaque colonne (mêmes calculs que sol())
  for (int k = 0; k < nbRoutes_; k++) {
    const Route& r = routes_[k];
    if (r.axe != HORIZONTALE) continue;
    for (int c = 0; c < largeur_; c++) {
      const float le = (x0_ + c) - r.i * (float)CASE;
      colonnes_[k][c] = coupeUtile(r, le) ? coupe(r, le / CASE) : Coupe();
    }
  }
  // Ronds-points des nœuds proches de la zone
  ni0_ = (int32_t)lroundf(x0 / CASE);
  nj0_ = (int32_t)lroundf(y0 / CASE);
  for (int b = 0; b < 4; b++)
    for (int a = 0; a < 4; a++) rond_[b][a] = monde.rondPoint(ni0_ + a, nj0_ + b);
}

void ZoneSol::lignes(int debut, int fin, uint8_t* sortie) const {
  const Monde& m = *monde_;
  for (int l = debut; l < fin; l++) {
    const float y = y0_ + l;
    // Routes verticales : coupe de la ligne
    Coupe coupesLigne[MAX_ROUTES];
    for (int k = 0; k < nbRoutes_; k++) {
      const Route& r = routes_[k];
      if (r.axe != VERTICALE) continue;
      const float le = y - r.j * (float)CASE;
      coupesLigne[k] = coupeUtile(r, le) ? coupe(r, le / CASE) : Coupe();
    }
    const float fy = y / Monde::MAILLE;
    const float my0 = floorf(fy);
    const int32_t gy = (int32_t)my0;
    int32_t gx = INT32_MIN;
    Monde::Champs n[4];
    for (int c = 0; c < largeur_; c++) {
      const float x = x0_ + c;
      // Champs : mêmes calculs que Monde::champs(), nœuds repris tant qu'on reste dans la maille
      const float fx = x / Monde::MAILLE;
      const float mx0 = floorf(fx);
      if ((int32_t)mx0 != gx) {
        gx = (int32_t)mx0;
        n[0] = m.champsMaille(gx, gy);
        n[1] = m.champsMaille(gx + 1, gy);
        n[2] = m.champsMaille(gx, gy + 1);
        n[3] = m.champsMaille(gx + 1, gy + 1);
      }
      const Monde::Champs ch = Monde::interpoler(n, fx - mx0, fy - my0);
      const Region reg = m.regionDe(ch);
      uint8_t& s = sortie[(l - debut) * largeur_ + c];

      Monde::Examen ex;
      int32_t ni, nj;
      const float dNoeud = noeudProche(x, y, ni, nj);
      if (dNoeud < RAYON_ROND_POINT) {
        const int32_t a = ni - ni0_, b = nj - nj0_;
        const bool rond = a >= 0 && a < 4 && b >= 0 && b < 4 ? rond_[b][a] : m.rondPoint(ni, nj);
        if (rond) {
          if (dNoeud < RAYON_ILOT) {
            s = (uint8_t)(reg == Region::NEIGE ? Sol::NEIGE : Sol::HERBE);
            continue;
          }
          ex.surRoute = true;
          ex.type = TypeRoute::ROUTE;
          ex.bordMin = 0;
        }
      }
      for (int k = 0; k < nbRoutes_; k++) {
        const Route& r = routes_[k];
        const bool h = r.axe == HORIZONTALE;
        const float travers = h ? y - r.j * (float)CASE : x - r.i * (float)CASE;
        if (loinDeTouteRoute(travers) || loinDeLaRoute(r, travers)) continue;
        const float le = h ? x - r.i * (float)CASE : y - r.j * (float)CASE;
        const Coupe& cp = h ? colonnes_[k][c] : coupesLigne[k];
        examiner(distanceDepuis(r, le, travers, cp), r, m.largeurPont_, ex.surRoute, ex.type, ex.bordMin, ex.bordPont);
      }
      s = (uint8_t)Monde::solFinal(ch, reg, ex);
    }
  }
}

// Emplacement libre de route et d'eau (béton et glace exclus aussi) : grille de points espacés
// de 2,5 px au plus sur l'emprise, marge 2 px (même une flaque ne passe pas entre deux points)
bool Monde::placeLibre(float x, float y, float demiL, float demiH) const {
  const float l = demiL + 2, h = demiH + 2;
  const int nx = (int)ceilf(2 * l / 2.5f), ny = (int)ceilf(2 * h / 2.5f);
  for (int b = 0; b <= ny; b++) {
    for (int a = 0; a <= nx; a++) {
      const Sol s = sol(x - l + 2 * l * a / nx, y - h + 2 * h * b / ny);
      if (estRoute(s) || s == Sol::EAU || s == Sol::GLACE || s == Sol::BETON) return false;
    }
  }
  return true;
}

int Monde::objets(int32_t i, int32_t j, Objet* sortie) const {
  // Essais de placement selon la région du point tiré : (type, probabilité)
  struct Choix {
    TypeObjet type;
    float part;
  };
  struct Recette {
    int essais;
    Choix choix[4];
  };
  static const Recette RECETTES[] = {
      // CAMPAGNE
      {7, {{TypeObjet::FERME, 0.10f}, {TypeObjet::MEULE, 0.30f}, {TypeObjet::ARBRE, 0.35f}, {TypeObjet::BUISSON, 0.25f}}},
      // FORET
      {12, {{TypeObjet::ARBRE, 0.55f}, {TypeObjet::SAPIN, 0.30f}, {TypeObjet::ROCHER, 0.08f}, {TypeObjet::BUISSON, 0.07f}}},
      // VILLE
      {9, {{TypeObjet::MAISON, 0.45f}, {TypeObjet::IMMEUBLE, 0.35f}, {TypeObjet::ARBRE, 0.15f}, {TypeObjet::BUISSON, 0.05f}}},
      // LACS
      {7, {{TypeObjet::ARBRE, 0.45f}, {TypeObjet::BUISSON, 0.30f}, {TypeObjet::ROCHER, 0.15f}, {TypeObjet::MAISON, 0.10f}}},
      // DESERT
      {6, {{TypeObjet::CACTUS, 0.60f}, {TypeObjet::ROCHER, 0.35f}, {TypeObjet::BUISSON, 0.05f}, {TypeObjet::MAISON, 0.0f}}},
      // NEIGE
      {9, {{TypeObjet::SAPIN, 0.75f}, {TypeObjet::ROCHER, 0.15f}, {TypeObjet::MAISON, 0.10f}, {TypeObjet::ARBRE, 0.0f}}},
  };

  int n = 0;
  const float x0 = i * (float)CASE, y0 = j * (float)CASE;
  // Recette de la région du centre de la case ; chaque objet prend aussi la région de son point
  const Region regionCase = region(x0 + CASE / 2, y0 + CASE / 2);
  int essais = RECETTES[(int)regionCase].essais;
  if (allege_) essais = (essais + 1) / 2;
  // En ville, on vise l'intérieur du pâté de maisons (hors rues et trottoirs)
  const float bordure = regionCase == Region::VILLE ? 14 : 0;
  for (int k = 0; k < essais && n < MAX_OBJETS; k++) {
    const uint32_t sel = SEL_OBJET * 64 + k * 4;
    const float px = x0 + bordure + hasard01(graine_, i, j, sel) * (CASE - 2 * bordure);
    const float py = y0 + bordure + hasard01(graine_, i, j, sel + 1) * (CASE - 2 * bordure);
    const Recette& rec = RECETTES[(int)region(px, py)];
    float t = hasard01(graine_, i, j, sel + 2);
    TypeObjet type = TypeObjet::NB;
    for (const Choix& c : rec.choix) {
      if (t < c.part) { type = c.type; break; }
      t -= c.part;
    }
    if (type == TypeObjet::NB) continue;

    Objet o;
    o.type = type;
    o.variante = hacher(graine_, i, j, sel + 3) % 4;
    switch (type) {
      case TypeObjet::ARBRE: o.demiL = o.demiH = 3; o.hauteur = 3; break;
      case TypeObjet::SAPIN: o.demiL = o.demiH = 3; o.hauteur = 4; break;
      case TypeObjet::CACTUS: o.demiL = o.demiH = 2; o.hauteur = 2; break;
      case TypeObjet::ROCHER: o.demiL = o.demiH = 3.5f; o.hauteur = 1; break;
      case TypeObjet::BUISSON: o.demiL = o.demiH = 2.5f; o.bloquant = false; break;
      case TypeObjet::MEULE: o.demiL = o.demiH = 3.5f; o.hauteur = 2; break;
      case TypeObjet::MAISON: o.rond = false; o.demiL = 7; o.demiH = 6; o.hauteur = 4; break;
      case TypeObjet::FERME: o.rond = false; o.demiL = 10; o.demiH = 7; o.hauteur = 5; break;
      case TypeObjet::IMMEUBLE:
        o.rond = false;
        o.demiL = 8;
        o.demiH = 9;
        o.hauteur = 8 + o.variante * 2;
        break;
      default: break;
    }
    // Entièrement dans la case (marge 1 px)
    const float mx = o.demiL + 1, my = o.demiH + 1;
    o.x = px < x0 + mx ? x0 + mx : px > x0 + CASE - mx ? x0 + CASE - mx : px;
    o.y = py < y0 + my ? y0 + my : py > y0 + CASE - my ? y0 + CASE - my : py;
    // Loin du départ, sans chevaucher un autre objet, hors des routes et de l'eau
    const float ddx = o.x - DEPART_X, ddy = o.y;
    if (ddx * ddx + ddy * ddy < ZONE_DEPART * ZONE_DEPART) continue;
    bool chevauche = false;
    for (int m = 0; m < n && !chevauche; m++) {
      chevauche = fabsf(sortie[m].x - o.x) < sortie[m].demiL + o.demiL + 2 &&
                  fabsf(sortie[m].y - o.y) < sortie[m].demiH + o.demiH + 2;
    }
    if (chevauche || !placeLibre(o.x, o.y, o.demiL, o.demiH)) continue;
    sortie[n++] = o;
  }
  return n;
}

int Monde::pieces(int32_t i, int32_t j, Piece* sortie) const {
  int n = 0;
  for (int axe = 0; axe < 2; axe++) {
    Route r;
    if (!route(i, j, (Axe)axe, r)) continue;
    if (axe == HORIZONTALE && i == 0 && j == 0) continue;  // pas sur la route du départ
    const uint32_t selAxe = axe * 1000;
    // Plus de pièces loin du départ : on est poussé à explorer
    const float cx = (i + 0.5f) * CASE, cy = j * (float)CASE;
    float p = 0.22f + sqrtf(cx * cx + cy * cy) / 3000;
    if (p > 0.55f) p = 0.55f;
    if (hasard01(graine_, i, j, SEL_PIECE + selAxe) >= p) continue;
    Piece& pc = sortie[n++];
    const float t = hasard01(graine_, i, j, SEL_TYPE_PIECE + selAxe);
    pc.type = t < 0.04f ? TypePiece::CHRONO : t < 0.12f ? TypePiece::TRIPLE : TypePiece::NORMALE;
    point(r, 0.3f + 0.4f * hasard01(graine_, i, j, SEL_PLACE_PIECE + selAxe), pc.x, pc.y);
    pc.cle = ((uint32_t)(i & 0x7FFF) << 17) | ((uint32_t)(j & 0x7FFF) << 2) | (uint32_t)axe;
  }
  return n;
}

Depart Monde::depart() const { return {DEPART_X, 0, PI_F / 2}; }

}  // namespace pixelroad
