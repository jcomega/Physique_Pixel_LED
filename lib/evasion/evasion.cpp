#include "evasion.h"

#include <cmath>

namespace evasion {

namespace {
constexpr float REBOND = 0.5f;         // comme le labyrinthe
constexpr float PAS_MAX = 0.5f;        // déplacement maximal par petit pas (pixels)
constexpr float COUP_DE_POUCE = 1.5f;  // décalage rattrapé pour passer la sortie
constexpr int MARGE_COIN = 16;         // sortie loin des coins
constexpr float CHEVAUCHEMENT = 1.0f;  // attrapée un peu avant le contact exact (plus juste à l'œil)

float borner(float v, float mini, float maxi) { return v < mini ? mini : (v > maxi ? maxi : v); }

// Déplacement sur un axe. « a » = coordonnée qui bouge, « t » = l'autre.
// horizontal : a = x (bords GAUCHE / DROITE), sinon a = y (bords HAUT / BAS).
void deplacer(Bille& b, const Terrain& T, float s, bool horizontal) {
  if (s == 0) return;
  float& a = horizontal ? b.x : b.y;
  float& t = horizontal ? b.y : b.x;
  float& va = horizontal ? b.vx : b.vy;
  const float R = RAYON_BILLE;
  const Direction coteMoins = horizontal ? labyrinthe::GAUCHE : labyrinthe::HAUT;
  const Direction cotePlus = horizontal ? labyrinthe::DROITE : labyrinthe::BAS;
  const Direction coteMoinsT = horizontal ? labyrinthe::HAUT : labyrinthe::GAUCHE;
  const Direction cotePlusT = horizontal ? labyrinthe::BAS : labyrinthe::DROITE;

  // Bille engagée dans l'ouverture d'un bord perpendiculaire : elle reste entre ses bords
  const bool dansCouloir = (T.cote == coteMoinsT && t - R < 1) || (T.cote == cotePlusT && t + R > PIXELS - 1);
  const float ouvertBas = T.debut + R, ouvertHaut = T.fin + 1 - R;  // centre aligné avec la sortie
  float mini = 1 + R, maxi = PIXELS - 1 - R;
  if (dansCouloir) {
    mini = ouvertBas;
    maxi = ouvertHaut;
  }
  const bool aligne = t >= ouvertBas && t <= ouvertHaut;
  if (!dansCouloir && aligne) {  // en face de la sortie : ce bord ne retient plus la bille
    if (T.cote == coteMoins) mini = -1000;
    if (T.cote == cotePlus) maxi = 1000;
  }

  const float na = a + s;
  if (na < mini || na > maxi) {
    const bool versPlus = na > maxi;
    a = versPlus ? maxi : mini;
    if (versPlus ? va > 0 : va < 0) va = -va * REBOND;  // une seule fois par choc
    // Presque en face de la sortie : petit coup de pouce pour s'y engager
    if (!dansCouloir && T.cote == (versPlus ? cotePlus : coteMoins)) {
      const float decalage = t < ouvertBas ? ouvertBas - t : (t > ouvertHaut ? ouvertHaut - t : 0);
      if (std::fabs(decalage) <= COUP_DE_POUCE) t += borner(decalage, -PAS_MAX, PAS_MAX);
    }
  } else {
    a = na;
  }
  // Sortie : le centre a franchi le cadre (seule l'ouverture le permet)
  if (a < 0 || a > PIXELS) b.sortie = true;
}
}  // namespace

Terrain creerTerrain(uint32_t hasard) {
  // Mélange simple (xorshift) pour que des graines voisines donnent des sorties différentes
  hasard = hasard * 2654435761u + 0x9E3779B9u;
  hasard ^= hasard << 13;
  hasard ^= hasard >> 17;
  hasard ^= hasard << 5;
  static const Direction cotes[4] = {labyrinthe::HAUT, labyrinthe::DROITE, labyrinthe::BAS, labyrinthe::GAUCHE};
  Terrain t;
  t.cote = cotes[hasard % 4];
  const int positions = PIXELS - 2 * MARGE_COIN - LARGEUR_SORTIE;
  t.debut = MARGE_COIN + (int)((hasard / 4) % (uint32_t)positions);
  t.fin = t.debut + LARGEUR_SORTIE - 1;
  return t;
}

void placerBille(Bille& b) {
  b = Bille{};
  b.x = PIXELS / 2.0f;
  b.y = PIXELS / 2.0f;
}

void avancerBille(Bille& b, const Terrain& t, float k) {
  if (b.sortie) return;
  const float dx = b.vx * k, dy = b.vy * k;
  const float plusGrand = std::fabs(dx) > std::fabs(dy) ? std::fabs(dx) : std::fabs(dy);
  int pas = (int)std::ceil(plusGrand / PAS_MAX);
  if (pas < 1) pas = 1;
  if (pas > 64) pas = 64;
  for (int i = 0; i < pas && !b.sortie; i++) {
    deplacer(b, t, dx / pas, true);
    if (!b.sortie) deplacer(b, t, dy / pas, false);
  }
}

void placerEnnemi(Ennemi& e, const Terrain& t) {
  e = Ennemi{};
  const float R = RAYON_ENNEMI;
  // Le long du bord : juste après l'ouverture (ou juste avant, si pas la place)
  float le_long = t.fin + 1 + R + 1;
  if (le_long > PIXELS - 1 - R) le_long = t.debut - R - 1;
  switch (t.cote) {
    case labyrinthe::HAUT: e.x = le_long; e.y = 1 + R; break;
    case labyrinthe::BAS: e.x = le_long; e.y = PIXELS - 1 - R; break;
    case labyrinthe::GAUCHE: e.x = 1 + R; e.y = le_long; break;
    default: e.x = PIXELS - 1 - R; e.y = le_long; break;
  }
}

float vitesseEnnemi(float niveauDb, float seuilDb) {
  if (niveauDb <= seuilDb) return 0;
  const float part = (niveauDb - seuilDb) / PLAGE_BRUIT_DB;
  return VITESSE_MAX_ENNEMI * (part > 1 ? 1 : part);
}

void avancerEnnemi(Ennemi& e, float cibleX, float cibleY, float vitesse, float k) {
  const float dx = cibleX - e.x, dy = cibleY - e.y;
  const float d = std::sqrt(dx * dx + dy * dy);
  if (d < 1e-3f) return;
  e.dirX = dx / d;
  e.dirY = dy / d;
  if (vitesse <= 0) return;
  float pas = vitesse * k;
  if (pas > d) pas = d;
  e.x = borner(e.x + e.dirX * pas, 1 + RAYON_ENNEMI, PIXELS - 1 - RAYON_ENNEMI);
  e.y = borner(e.y + e.dirY * pas, 1 + RAYON_ENNEMI, PIXELS - 1 - RAYON_ENNEMI);
}

bool attrape(const Bille& b, const Ennemi& e) {
  const float dx = b.x - e.x, dy = b.y - e.y;
  const float contact = RAYON_BILLE + RAYON_ENNEMI - CHEVAUCHEMENT;
  return dx * dx + dy * dy <= contact * contact;
}

}  // namespace evasion
