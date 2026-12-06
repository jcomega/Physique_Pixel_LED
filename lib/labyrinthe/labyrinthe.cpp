#include "labyrinthe.h"

#include <cmath>

namespace labyrinthe {

namespace {
constexpr float REBOND = 0.5f;    // part de la vitesse gardée (et inversée) contre un mur
constexpr float PAS_MAX = 0.5f;     // déplacement maximal par petit pas (pixels)
constexpr float COUP_DE_POUCE = 1.5f;  // décalage rattrapé pour entrer dans un couloir

Direction opposee(Direction d) {
  switch (d) {
    case HAUT: return BAS;
    case BAS: return HAUT;
    case GAUCHE: return DROITE;
    default: return GAUCHE;
  }
}

// Générateur pseudo-aléatoire (xorshift32) : même graine = même suite
uint32_t suivant(uint32_t& etat) {
  etat ^= etat << 13;
  etat ^= etat >> 17;
  etat ^= etat << 5;
  return etat;
}

float borner(float v, float mini, float maxi) { return v < mini ? mini : (v > maxi ? maxi : v); }

// Case contenant la coordonnée c (la colonne d'un mur appartient à la case de droite / du
// dessous) : -1 avant la grille, n après
int cellule(const Geometrie& g, float c) {
  if (c < g.bord(0)) return -1;
  int k = (int)std::floor((c - g.origine) / g.taille);
  if (k > g.cases - 1) k = g.cases - 1;
  if (k < 0) k = 0;
  while (k < g.cases && c >= g.bord(k + 1)) k++;
  return k;
}
}  // namespace

// ---------- Géométrie ----------
Geometrie Geometrie::pour(int taillePixels) {
  Geometrie g;
  g.taille = taillePixels < 4 ? 4 : taillePixels;
  g.cases = PIXELS_ECRAN / g.taille;
  if (g.cases > TAILLE_MAX) g.cases = TAILLE_MAX;
  const int largeur = g.cases * g.taille + 1;  // murs compris
  g.origine = largeur < PIXELS_ECRAN ? (PIXELS_ECRAN - largeur) / 2 : 0;
  return g;
}

// ---------- Labyrinthe ----------
void Labyrinthe::fermer(int n) {
  n_ = n < 1 ? 1 : (n > TAILLE_MAX ? TAILLE_MAX : n);
  for (int y = 0; y < TAILLE_MAX; y++)
    for (int x = 0; x < TAILLE_MAX; x++) murs_[y][x] = HAUT | DROITE | BAS | GAUCHE;
}

void Labyrinthe::ouvrir(int x, int y, Direction d) {
  if (x < 0 || y < 0 || x >= n_ || y >= n_) return;
  murs_[y][x] &= ~d;
  const int vx = x + (d == DROITE) - (d == GAUCHE);
  const int vy = y + (d == BAS) - (d == HAUT);
  if (vx >= 0 && vy >= 0 && vx < n_ && vy < n_) murs_[vy][vx] &= ~opposee(d);
}

void Labyrinthe::placer(int departX, int departY, int sortieX, int sortieY, Direction sortieCote) {
  departX_ = departX;
  departY_ = departY;
  sortieX_ = sortieX;
  sortieY_ = sortieY;
  sortieCote_ = sortieCote;
  ouvrir(sortieX, sortieY, sortieCote);  // ouverture sur le bord
}

bool Labyrinthe::mur(int x, int y, Direction d) const {
  if (x < 0 || y < 0 || x >= n_ || y >= n_) return true;
  return (murs_[y][x] & d) != 0;
}

bool Labyrinthe::generer(int n, uint32_t graine) {
  if (n < 2 || n > TAILLE_MAX) return false;
  fermer(n);
  uint32_t etat = graine * 2654435761u + 0x9E3779B9u;
  if (etat == 0) etat = 1;
  for (int i = 0; i < 4; i++) suivant(etat);  // mélange la graine

  // Départ : une des 4 cases du centre (la case centrale si n est impair)
  const int centre = n / 2 - (n % 2 == 0 ? 1 : 0);
  const int dx = n % 2 == 0 ? (int)(suivant(etat) % 2) : 0;
  const int dy = n % 2 == 0 ? (int)(suivant(etat) % 2) : 0;
  const int departX = centre + dx, departY = centre + dy;

  // Parcours en profondeur depuis le départ, pile fixe (une entrée par case au plus)
  bool visite[TAILLE_MAX][TAILLE_MAX] = {};
  uint8_t pile[TAILLE_MAX * TAILLE_MAX];
  int hauteur = 0;
  pile[hauteur++] = (uint8_t)(departY * TAILLE_MAX + departX);
  visite[departY][departX] = true;
  static const Direction directions[4] = {HAUT, DROITE, BAS, GAUCHE};
  while (hauteur > 0) {
    const int x = pile[hauteur - 1] % TAILLE_MAX, y = pile[hauteur - 1] / TAILLE_MAX;
    Direction possibles[4];
    int nb = 0;
    for (Direction d : directions) {
      const int vx = x + (d == DROITE) - (d == GAUCHE);
      const int vy = y + (d == BAS) - (d == HAUT);
      if (vx >= 0 && vy >= 0 && vx < n && vy < n && !visite[vy][vx]) possibles[nb++] = d;
    }
    if (nb == 0) {
      hauteur--;  // impasse : on revient en arrière
      continue;
    }
    const Direction d = possibles[suivant(etat) % nb];
    ouvrir(x, y, d);
    const int vx = x + (d == DROITE) - (d == GAUCHE);
    const int vy = y + (d == BAS) - (d == HAUT);
    visite[vy][vx] = true;
    pile[hauteur++] = (uint8_t)(vy * TAILLE_MAX + vx);
  }

  // Sortie : une case du bord, au hasard, ouverte vers l'extérieur
  const Direction cote = directions[suivant(etat) % 4];
  const int position = (int)(suivant(etat) % n);
  int sx = position, sy = position;
  if (cote == HAUT) sy = 0;
  if (cote == BAS) sy = n - 1;
  if (cote == GAUCHE) sx = 0;
  if (cote == DROITE) sx = n - 1;
  placer(departX, departY, sx, sy, cote);
  return true;
}

// ---------- Bille ----------
void placerBille(Bille& b, const Labyrinthe& l, const Geometrie& g) {
  b = Bille{};
  b.x = g.centre(l.departX());
  b.y = g.centre(l.departY());
}

namespace {
// Déplacement sur un axe. « a » = coordonnée qui bouge, « t » = l'autre (alignement).
// horizontal : a = x (murs GAUCHE / DROITE), sinon a = y (murs HAUT / BAS).
void deplacer(Bille& b, const Labyrinthe& l, const Geometrie& g, float s, bool horizontal) {
  if (s == 0) return;
  float& a = horizontal ? b.x : b.y;
  float& t = horizontal ? b.y : b.x;
  float& va = horizontal ? b.vx : b.vy;
  const float R = g.rayonBille() + 0.5f;
  const int ca = cellule(g, a), ct = cellule(g, t);
  const int cx = horizontal ? ca : ct, cy = horizontal ? ct : ca;
  const float na = a + s;

  // Mur visé et limite à ne pas dépasser
  const bool versPlus = s > 0;
  const Direction d = horizontal ? (versPlus ? DROITE : GAUCHE) : (versPlus ? BAS : HAUT);
  const int ligne = versPlus ? g.bord(ca + 1) : g.bord(ca);  // colonne (ou ligne) du mur
  const bool touche = versPlus ? (na + R > ligne) : (na - R < ligne + 1);
  if (!touche) {
    a = na;
  } else {
    // Passage possible : pas de mur, et bille dans l'axe du couloir (sinon poteau)
    const float bas = g.bord(ct) + 1, haut = g.bord(ct + 1);  // couloir perpendiculaire
    float decalage = 0;
    if (t - R < bas) decalage = bas - (t - R);
    if (t + R > haut) decalage = haut - (t + R);
    const bool ouvert = !l.mur(cx, cy, d);
    if (ouvert && decalage == 0) {
      a = na;
    } else {
      a = versPlus ? ligne - R : ligne + 1 + R;
      if (versPlus ? va > 0 : va < 0) va = -va * REBOND;  // une seule fois par choc
      if (ouvert && std::fabs(decalage) <= COUP_DE_POUCE) t += borner(decalage, -PAS_MAX, PAS_MAX);
    }
  }
  // Sortie : le centre a quitté la grille (seule l'ouverture de sortie le permet)
  if (a < g.bord(0) || a > g.bord(l.cases())) b.sortie = true;
}
}  // namespace

void avancerBille(Bille& b, const Labyrinthe& l, const Geometrie& g, float k) {
  if (b.sortie) return;
  const float dx = b.vx * k, dy = b.vy * k;
  const float plusGrand = std::fabs(dx) > std::fabs(dy) ? std::fabs(dx) : std::fabs(dy);
  int pas = (int)std::ceil(plusGrand / PAS_MAX);
  if (pas < 1) pas = 1;
  if (pas > 64) pas = 64;
  for (int i = 0; i < pas && !b.sortie; i++) {
    deplacer(b, l, g, dx / pas, true);
    if (!b.sortie) deplacer(b, l, g, dy / pas, false);
  }
}

}  // namespace labyrinthe
