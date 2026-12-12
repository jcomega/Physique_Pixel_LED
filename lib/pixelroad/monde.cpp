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
  SEL_OBJET, SEL_PIECE, SEL_TYPE_PIECE, SEL_PLACE_PIECE
};

constexpr float LARGEUR_GRANDE = 15, LARGEUR_ROUTE = 11, LARGEUR_CHEMIN = 8;
constexpr float LARGEUR_TROTTOIR = 5;  // béton le long des routes en ville
constexpr float DEPART_X = 32;         // milieu du bord (0, 0) -> (1, 0)
constexpr float ZONE_DEPART = 24;      // pas de décor si près du départ

// Profil de la route entre ses deux nœuds (0 aux deux bouts)
float profil(Forme forme, float u) {
  const float s = sinf(PI_F * u);
  switch (forme) {
    case Forme::DOUCE: return s * s;
    case Forme::EN_S: return s * s * sinf(2 * PI_F * u) * 1.5f;
    case Forme::SERREE: { const float s2 = s * s; return s2 * s2 * s2; }
    default: return 0;
  }
}

// Distance d'un point à une route (approchée : écart au profil corrigé par la pente)
float distanceRoute(const Route& r, float x, float y) {
  const float ox = r.i * (float)CASE, oy = r.j * (float)CASE;
  const float le = r.axe == HORIZONTALE ? x - ox : y - oy;   // le long de la route
  const float tr = r.axe == HORIZONTALE ? y - oy : x - ox;   // en travers
  const float u = le / CASE;
  if (u <= 0) return sqrtf(le * le + tr * tr);                // bout arrondi (nœud de départ)
  if (u >= 1) { const float d = le - CASE; return sqrtf(d * d + tr * tr); }
  if (r.forme == Forme::DROITE) return fabsf(tr);
  const float decalage = r.courbure * profil(r.forme, u);
  const float e = 0.01f;
  const float pente = r.courbure * (profil(r.forme, u + e) - profil(r.forme, u - e)) / (2 * e) / CASE;
  return fabsf(tr - decalage) / sqrtf(1 + pente * pente);
}

int priorite(TypeRoute t) { return t == TypeRoute::GRANDE ? 3 : t == TypeRoute::ROUTE ? 2 : 1; }
Sol solRoute(TypeRoute t) {
  return t == TypeRoute::GRANDE ? Sol::GRANDE_ROUTE : t == TypeRoute::ROUTE ? Sol::ROUTE : Sol::CHEMIN;
}

int32_t caseDe(float v) { return (int32_t)floorf(v / CASE); }
}  // namespace

void Monde::initialiser(uint32_t graine) {
  graine_ = graine;
  for (auto& e : cache_) e.valide = false;
}

Region Monde::region(float x, float y) const {
  // Frontières déformées (±12 px) : les régions s'emboîtent au lieu de se couper net
  const float wx = x + 24 * (bruitValeur(graine_, x, y, 60, SEL_DEFORME_X) - 0.5f);
  const float wy = y + 24 * (bruitValeur(graine_, x, y, 60, SEL_DEFORME_Y) - 0.5f);
  const float urbain = bruitDouble(graine_, wx, wy, 380, SEL_URBAIN);
  const float temperature = bruitDouble(graine_, wx, wy, 520, SEL_TEMPERATURE);
  const float humidite = bruitDouble(graine_, wx, wy, 440, SEL_HUMIDITE);
  if (urbain > 0.64f) return Region::VILLE;
  if (temperature > 0.62f && humidite < 0.48f) return Region::DESERT;
  if (temperature < 0.36f) return Region::NEIGE;
  if (humidite > 0.62f) return Region::LACS;
  if (humidite > 0.52f) return Region::FORET;
  return Region::CAMPAGNE;
}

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

Sol Monde::sol(float x, float y) const {
  const Region reg = region(x, y);
  const bool froid = reg == Region::NEIGE;

  // 1) Routes : la plus importante sous le point, et la distance au bord le plus proche
  bool surRoute = false;
  TypeRoute typeRoute = TypeRoute::CHEMIN;
  float bordMin = 1e9f;
  const int32_t ci = caseDe(x), cj = caseDe(y);
  const int32_t ni = (int32_t)lroundf(x / CASE), nj = (int32_t)lroundf(y / CASE);
  const float dnx = x - ni * (float)CASE, dny = y - nj * (float)CASE;
  const float dNoeud = sqrtf(dnx * dnx + dny * dny);
  if (dNoeud < RAYON_ROND_POINT && rondPoint(ni, nj)) {
    if (dNoeud < RAYON_ILOT) return froid ? Sol::NEIGE : Sol::HERBE;  // îlot central
    surRoute = true;
    typeRoute = TypeRoute::ROUTE;
    bordMin = 0;
  }
  for (int axe = 0; axe < 2; axe++) {
    for (int a = 0; a < 2; a++) {       // les 2 lignes (ou colonnes) de nœuds voisines
      for (int b = -1; b <= 1; b++) {   // les 3 bords le long
        const int32_t i = axe == HORIZONTALE ? ci + b : ci + a;
        const int32_t j = axe == HORIZONTALE ? cj + a : cj + b;
        // Rejet rapide : trop loin en travers pour toute route
        const float travers = axe == HORIZONTALE ? y - j * (float)CASE : x - i * (float)CASE;
        if (fabsf(travers) > 16 + LARGEUR_GRANDE / 2 + LARGEUR_TROTTOIR) continue;
        Route r;
        if (!route(i, j, (Axe)axe, r)) continue;
        const float bord = distanceRoute(r, x, y) - r.largeur / 2;
        if (bord < bordMin) bordMin = bord;
        if (bord <= 0 && (!surRoute || priorite(r.type) > priorite(typeRoute))) {
          surRoute = true;
          typeRoute = r.type;
        }
      }
    }
  }

  // 2) Eau : rivières et lacs (gelés au froid, à sec dans le désert)
  bool eau = false, berge = false, litSec = false;
  {
    const float riviere = (bruitValeur(graine_, x, y, 260, SEL_RIVIERE) * 3 +
                           bruitValeur(graine_, x, y, 70, SEL_RIVIERE_DETAIL)) / 4;
    const float ecart = fabsf(riviere - 0.5f);
    if (ecart < 0.012f) eau = true;
    else if (ecart < 0.018f) berge = true;
    static const float SEUIL_LAC[] = {0.70f, 0.70f, 0.74f, 0.60f, 0.78f, 0.66f};  // ordre de Region
    const float lac = bruitDouble(graine_, x, y, 150, SEL_LAC);
    const float seuil = SEUIL_LAC[(int)reg];
    if (lac > seuil) eau = true;
    else if (lac > seuil - 0.025f) berge = true;
    if (reg == Region::DESERT && eau) {  // désert : lits à sec, sauf les grandes oasis
      litSec = lac <= seuil;
      if (litSec) eau = false;
    }
  }

  if (surRoute) return eau ? Sol::PONT : solRoute(typeRoute);
  if (eau) return froid ? Sol::GLACE : Sol::EAU;
  if (litSec) return Sol::TERRE;
  if (berge) return froid ? Sol::NEIGE : reg == Region::VILLE ? Sol::BETON : Sol::SABLE;

  // 3) Sol de la région
  switch (reg) {
    case Region::VILLE: return bordMin < LARGEUR_TROTTOIR ? Sol::BETON : Sol::HERBE;
    case Region::CAMPAGNE: return bruitValeur(graine_, x, y, 90, SEL_CHAMP) > 0.55f ? Sol::CHAMP : Sol::HERBE;
    case Region::FORET: return bruitValeur(graine_, x, y, 40, SEL_TERRE) > 0.7f ? Sol::TERRE : Sol::HERBE;
    case Region::DESERT: return bruitValeur(graine_, x, y, 50, SEL_TERRE) > 0.68f ? Sol::TERRE : Sol::SABLE;
    case Region::NEIGE: return Sol::NEIGE;
    default: return Sol::HERBE;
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
  const int essais = RECETTES[(int)regionCase].essais;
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
