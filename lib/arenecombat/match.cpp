#include "match.h"

namespace arenecombat {

void Match::commencer() {
  manches_[0] = manches_[1] = 0;
  nouvelleManche();
}

void Match::nouvelleManche() {
  for (int k = 0; k < 2; k++) {
    vies_[k] = VIES_MAX;
    repit_[k] = 0;
    boucliers_[k] = 0;
  }
}

void Match::actualiser(float dt) {
  for (float& r : repit_) r = r > dt ? r - dt : 0;
  for (float& b : boucliers_) b = b > dt ? b - dt : 0;
}

bool Match::toucher(int k) {
  if (intouchable(k) || gagnantManche() >= 0) return false;
  if (bouclier(k)) {
    boucliers_[k] = 0;
    return false;
  }
  vies_[k]--;
  repit_[k] = DUREE_INTOUCHABLE_S;
  if (vies_[k] == 0) manches_[1 - k]++;
  return true;
}

void Match::reparer(int k) {
  if (gagnantManche() < 0 && vies_[k] < VIES_MAX) vies_[k]++;
}

int Match::gagnantMatch() const {
  return manches_[0] >= MANCHES_POUR_GAGNER ? 0 : manches_[1] >= MANCHES_POUR_GAGNER ? 1 : -1;
}

void dessinerScore(const Match& match, const uint16_t couleurs[2], uint16_t* image, int largeur, int hauteur) {
  constexpr uint16_t FOND = 0x10A3, VIDE = 0x4208, MANCHE = 0xFE85;  // gris sombre, gris, jaune
  constexpr int COTE = 4, PAS = 5, CADRE_L = VIES_MAX * PAS + 3, CADRE_H = 11;
  auto rect = [&](int x, int y, int l, int h, uint16_t couleur) {
    for (int j = y; j < y + h && j < hauteur; j++)
      for (int i = x; i < x + l && i < largeur; i++) image[j * largeur + i] = couleur;
  };
  for (int k = 0; k < 2; k++) {
    const int x0 = k == 0 ? 0 : largeur - CADRE_L;
    rect(x0, 0, CADRE_L, CADRE_H, FOND);
    for (int n = 0; n < VIES_MAX; n++) {
      // Depuis le bord de l'écran : les vies perdues s'éteignent du côté du centre
      const int x = k == 0 ? x0 + 2 + n * PAS : x0 + CADRE_L - 2 - COTE - n * PAS;
      rect(x, 2, COTE, COTE, n < match.vies(k) ? couleurs[k] : VIDE);
      static_assert(MANCHES_POUR_GAGNER == VIES_MAX, "un point de manche sous chaque vie");
      rect(x + 1, 8, 2, 2, n < match.manches(k) ? MANCHE : VIDE);
    }
  }
}

}  // namespace arenecombat
