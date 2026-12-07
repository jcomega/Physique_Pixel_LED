#include "evasion.h"

#include <cmath>

namespace evasion {

namespace {
constexpr int CASES = PIXELS / TAILLE_CASE;  // 8
constexpr float REBOND = 0.5f;               // comme le labyrinthe
constexpr float PAS_MAX = 0.5f;              // déplacement maximal par petit pas (pixels)
constexpr float COUP_DE_POUCE = 1.5f;        // décalage rattrapé pour passer au bout d'un mur
constexpr float CHEVAUCHEMENT = 1.0f;        // attrapée un peu avant le contact exact
const int POURCENTS[NB_DENSITES] = {20, 35, 50};
const char* const NOMS[NB_DENSITES] = {"PEU", "MOYEN", "BEAUCOUP"};

float borner(float v, float mini, float maxi) { return v < mini ? mini : (v > maxi ? maxi : v); }

uint32_t suivant(uint32_t& etat) {  // xorshift32
  etat ^= etat << 13;
  etat ^= etat >> 17;
  etat ^= etat << 5;
  return etat;
}

// Déplacement d'un carré de demi-côté r sur un axe, de s pixels (|s| <= PAS_MAX).
// Bloqué par un mur : collé contre lui, vitesse va inversée et amortie (si va), et petit
// coup de pouce sur l'autre axe s'il ne dépasse le bout du mur que de peu.
void deplacer(const Terrain& T, float& x, float& y, float* vx, float* vy, float r, float s, bool horizontal) {
  if (s == 0) return;
  float& a = horizontal ? x : y;
  float& t = horizontal ? y : x;
  float* va = horizontal ? vx : vy;
  const float na = a + s;
  const bool libre = horizontal ? !T.touche(na, t, r) : !T.touche(t, na, r);
  if (libre) {
    a = na;
    return;
  }
  // Contact : position la plus avancée sans chevaucher (murs alignés sur les pixels)
  const bool versPlus = s > 0;
  float limite = versPlus ? 1e9f : -1e9f;
  for (int i = 0; i < T.nbMurs; i++) {
    const Mur& m = T.murs[i];
    const float a0 = horizontal ? m.x0 : m.y0, a1 = (horizontal ? m.x1 : m.y1) + 1;
    const float t0 = horizontal ? m.y0 : m.x0, t1 = (horizontal ? m.y1 : m.x1) + 1;
    if (!(t - r < t1 && t + r > t0)) continue;       // pas en face sur l'autre axe
    if (!(na - r < a1 && na + r > a0)) continue;     // pas touché à la nouvelle position
    if (versPlus) {
      if (a0 - r < limite) limite = a0 - r;
    } else {
      if (a1 + r > limite) limite = a1 + r;
    }
  }
  if (versPlus ? limite < a : limite > a) limite = a;  // ne recule jamais
  a = limite;
  if (va && (versPlus ? *va > 0 : *va < 0)) *va = -*va * REBOND;  // une seule fois par choc
  // Coup de pouce : un petit décalage sur l'autre axe dégage-t-il le passage ?
  for (float d = PAS_MAX; d <= COUP_DE_POUCE; d += PAS_MAX) {
    for (int signe = -1; signe <= 1; signe += 2) {
      const float nt = t + signe * d;
      const bool passe = horizontal ? !T.touche(na, nt, r) : !T.touche(nt, na, r);
      const float pas = t + signe * PAS_MAX;
      const bool pasLibre = horizontal ? !T.touche(a, pas, r) : !T.touche(pas, a, r);
      if (passe && pasLibre) {
        t = pas;
        return;
      }
    }
  }
}

// Déplacement de (dx, dy) en petits pas, axe par axe
void avancerCorps(const Terrain& T, float& x, float& y, float* vx, float* vy, float r, float dx, float dy) {
  const float plusGrand = std::fabs(dx) > std::fabs(dy) ? std::fabs(dx) : std::fabs(dy);
  int pas = (int)std::ceil(plusGrand / PAS_MAX);
  if (pas < 1) pas = 1;
  if (pas > 64) pas = 64;
  for (int i = 0; i < pas; i++) {
    deplacer(T, x, y, vx, vy, r, dx / pas, true);
    deplacer(T, x, y, vx, vy, r, dy / pas, false);
  }
}
}  // namespace

int pourcentMurs(Densite d) { return POURCENTS[d < NB_DENSITES ? d : 0]; }
const char* nomDensite(Densite d) { return NOMS[d < NB_DENSITES ? d : 0]; }

// ---------- Terrain ----------
void Terrain::creer(uint32_t graine, Densite densite) {
  geo = labyrinthe::Geometrie::pour(TAILLE_CASE);
  lab.generer(CASES, graine);
  // On ne garde qu'une partie des murs intérieurs
  uint32_t etat = graine * 2246822519u + 0x85EBCA6Bu;
  if (etat == 0) etat = 1;
  const uint32_t garder = (uint32_t)pourcentMurs(densite);
  for (int y = 0; y < CASES; y++) {
    for (int x = 0; x < CASES; x++) {
      if (x + 1 < CASES && lab.mur(x, y, labyrinthe::DROITE) && suivant(etat) % 100 >= garder)
        lab.ouvrir(x, y, labyrinthe::DROITE);
      if (y + 1 < CASES && lab.mur(x, y, labyrinthe::BAS) && suivant(etat) % 100 >= garder)
        lab.ouvrir(x, y, labyrinthe::BAS);
    }
  }
  // Centre dégagé : aucun mur ne touche le croisement du milieu (départ de la bille)
  const int m = CASES / 2;
  lab.ouvrir(m - 1, m - 1, labyrinthe::DROITE);
  lab.ouvrir(m - 1, m - 1, labyrinthe::BAS);
  lab.ouvrir(m, m, labyrinthe::HAUT);
  lab.ouvrir(m, m, labyrinthe::GAUCHE);

  // Rectangles des murs restants (cadre compris), bouts compris
  nbMurs = 0;
  for (int y = 0; y < CASES; y++) {
    for (int x = 0; x < CASES; x++) {
      const int16_t x0 = geo.bord(x), x1 = geo.bord(x + 1), y0 = geo.bord(y), y1 = geo.bord(y + 1);
      if (lab.mur(x, y, labyrinthe::DROITE)) murs[nbMurs++] = {x1, y0, x1, y1};
      if (lab.mur(x, y, labyrinthe::BAS)) murs[nbMurs++] = {x0, y1, x1, y1};
      if (x == 0 && lab.mur(x, y, labyrinthe::GAUCHE)) murs[nbMurs++] = {x0, y0, x0, y1};
      if (y == 0 && lab.mur(x, y, labyrinthe::HAUT)) murs[nbMurs++] = {x0, y0, x1, y0};
    }
  }
  // Ouverture de sortie (entre les bouts des murs voisins)
  cote = lab.sortieCote();
  const int k = (cote == labyrinthe::HAUT || cote == labyrinthe::BAS) ? lab.sortieX() : lab.sortieY();
  debut = geo.bord(k) + 1;
  fin = geo.bord(k + 1) - 1;
}

bool Terrain::touche(float x, float y, float r) const {
  for (int i = 0; i < nbMurs; i++) {
    const Mur& m = murs[i];
    if (x - r < m.x1 + 1 && x + r > m.x0 && y - r < m.y1 + 1 && y + r > m.y0) return true;
  }
  return false;
}

int Terrain::caseDe(float c) const {
  int k = (int)std::floor(c / TAILLE_CASE);
  return k < 0 ? 0 : (k > CASES - 1 ? CASES - 1 : k);
}

// ---------- Bille ----------
void placerBille(Bille& b) {
  b = Bille{};
  b.x = PIXELS / 2.0f;
  b.y = PIXELS / 2.0f;
}

void avancerBille(Bille& b, const Terrain& t, float k) {
  if (b.sortie) return;
  avancerCorps(t, b.x, b.y, &b.vx, &b.vy, RAYON_BILLE, b.vx * k, b.vy * k);
  // Sortie : le centre a franchi le cadre (seule l'ouverture le permet)
  if (b.x < 0 || b.x > PIXELS || b.y < 0 || b.y > PIXELS) b.sortie = true;
}

// ---------- Ennemi ----------
void placerEnnemi(Ennemi& e, const Terrain& t, int rang) {
  e = Ennemi{};
  const int sx = t.lab.sortieX(), sy = t.lab.sortieY();
  const bool horizontal = t.cote == labyrinthe::HAUT || t.cote == labyrinthe::BAS;
  // Pas « le long du bord » et « vers l'intérieur » selon le côté de la sortie
  const int lx = horizontal ? 1 : 0, ly = horizontal ? 0 : 1;
  const int ix = t.cote == labyrinthe::GAUCHE ? 1 : (t.cote == labyrinthe::DROITE ? -1 : 0);
  const int iy = t.cote == labyrinthe::HAUT ? 1 : (t.cote == labyrinthe::BAS ? -1 : 0);
  // Places candidates, dans l'ordre : (pas le long du bord, pas vers l'intérieur)
  static const int PLACES[][2] = {{1, 0}, {-1, 0}, {0, 1}, {2, 0}, {-2, 0}, {1, 1}, {-1, 1}};
  int restant = rang < 0 ? 0 : rang;
  for (const auto& p : PLACES) {
    const int x = sx + p[0] * lx + p[1] * ix, y = sy + p[0] * ly + p[1] * iy;
    if (x < 0 || y < 0 || x >= CASES || y >= CASES) continue;  // hors de la grille (coin)
    if (restant-- > 0) continue;
    e.x = t.geo.centre(x);
    e.y = t.geo.centre(y);
    return;
  }
}

float vitesseEnnemi(float niveauDb, float seuilDb) {
  if (niveauDb <= seuilDb) return 0;
  const float part = (niveauDb - seuilDb) / PLAGE_BRUIT_DB;
  return VITESSE_MAX_ENNEMI * (part > 1 ? 1 : part);
}

void avancerEnnemi(Ennemi& e, const Terrain& t, const Bille& b, float vitesse, float k) {
  // Distances (en cases) depuis la case de la bille, par les passages ouverts
  int8_t distance[CASES][CASES];
  for (auto& ligne : distance)
    for (int8_t& d : ligne) d = -1;
  int file[CASES * CASES][2];
  int debut = 0, finFile = 0;
  const int bx = t.caseDe(b.x), by = t.caseDe(b.y);
  distance[by][bx] = 0;
  file[finFile][0] = bx;
  file[finFile++][1] = by;
  static const Direction directions[4] = {labyrinthe::HAUT, labyrinthe::DROITE, labyrinthe::BAS, labyrinthe::GAUCHE};
  while (debut < finFile) {
    const int x = file[debut][0], y = file[debut++][1];
    for (Direction d : directions) {
      const int nx = x + (d == labyrinthe::DROITE) - (d == labyrinthe::GAUCHE);
      const int ny = y + (d == labyrinthe::BAS) - (d == labyrinthe::HAUT);
      if (nx < 0 || ny < 0 || nx >= CASES || ny >= CASES || distance[ny][nx] >= 0 || t.lab.mur(x, y, d)) continue;
      distance[ny][nx] = (int8_t)(distance[y][x] + 1);
      file[finFile][0] = nx;
      file[finFile++][1] = ny;
    }
  }

  // Cible : la bille si elle est dans la même case, sinon le centre de la case suivante
  const int ex = t.caseDe(e.x), ey = t.caseDe(e.y);
  float cx = b.x, cy = b.y;
  if ((ex != bx || ey != by) && distance[ey][ex] > 0) {
    for (Direction d : directions) {
      const int nx = ex + (d == labyrinthe::DROITE) - (d == labyrinthe::GAUCHE);
      const int ny = ey + (d == labyrinthe::BAS) - (d == labyrinthe::HAUT);
      if (nx < 0 || ny < 0 || nx >= CASES || ny >= CASES || t.lab.mur(ex, ey, d)) continue;
      if (distance[ny][nx] == distance[ey][ex] - 1) {
        cx = t.geo.centre(nx);
        cy = t.geo.centre(ny);
        // D'abord bien dans l'axe du passage (sinon il accroche le bout des murs)
        if (d == labyrinthe::HAUT || d == labyrinthe::BAS) {
          if (std::fabs(e.x - cx) > 1.0f) cy = e.y;
        } else {
          if (std::fabs(e.y - cy) > 1.0f) cx = e.x;
        }
        break;
      }
    }
  }
  const float dx = cx - e.x, dy = cy - e.y;
  const float d = std::sqrt(dx * dx + dy * dy);
  if (d < 1e-3f) return;
  e.dirX = dx / d;
  e.dirY = dy / d;
  if (vitesse <= 0) return;
  float pas = vitesse * k;
  if (pas > d) pas = d;
  avancerCorps(t, e.x, e.y, nullptr, nullptr, RAYON_ENNEMI, e.dirX * pas, e.dirY * pas);
  // Jamais dehors (l'ouverture de sortie est pour la bille)
  e.x = borner(e.x, 1 + RAYON_ENNEMI, PIXELS - 1 - RAYON_ENNEMI);
  e.y = borner(e.y, 1 + RAYON_ENNEMI, PIXELS - 1 - RAYON_ENNEMI);
}

bool attrape(const Bille& b, const Ennemi& e) {
  const float dx = b.x - e.x, dy = b.y - e.y;
  const float contact = RAYON_BILLE + RAYON_ENNEMI - CHEVAUCHEMENT;
  return dx * dx + dy * dy <= contact * contact;
}

}  // namespace evasion
