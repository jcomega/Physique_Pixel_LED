// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "bonus.h"

#include <cmath>

#include "armes.h"

namespace arenecombat {

namespace {
static_assert(PLACES_BONUS_MIN > Bonus::EMPLACEMENTS, "toujours une place libre, ailleurs que la précédente");
constexpr float MARGE_PRISE = 3;          // px autour de la voiture
constexpr float DISTANCE_VOITURES = 24;   // px : apparaît de préférence loin des voitures
constexpr uint16_t BLANC = 0xFFFF, NOIR = 0, BLEU_CLAIR = 0x7E9F;

void point(uint16_t* image, int largeur, int hauteur, int x, int y, uint16_t couleur) {
  if (x >= 0 && y >= 0 && x < largeur && y < hauteur) image[y * largeur + x] = couleur;
}
}  // namespace

uint32_t Bonus::hasard(uint32_t n) {
  alea_ ^= alea_ << 13;
  alea_ ^= alea_ >> 17;
  alea_ ^= alea_ << 5;
  return alea_ % n;
}

bool Bonus::munitionsPresentes() const {
  for (const Emplacement& e : emplacements_)
    if (e.present && e.type == TypeBonus::MUNITIONS) return true;
  return false;
}

// Munitions une fois sur deux, jamais le type d'un bonus déjà là
TypeBonus Bonus::tirerType() {
  static const TypeBonus TIRAGE[4] = {TypeBonus::MUNITIONS, TypeBonus::MUNITIONS, TypeBonus::REPARATION,
                                      TypeBonus::BOUCLIER};
  const uint32_t debut = hasard(4);
  for (uint32_t k = 0; k < 4; k++) {
    const TypeBonus t = TIRAGE[(debut + k) % 4];
    bool deja = false;
    for (const Emplacement& e : emplacements_) deja |= e.present && e.type == t;
    if (!deja) return t;
  }
  return TypeBonus::MUNITIONS;
}

// Place libre au hasard : loin des voitures et ailleurs que la dernière fois si possible
bool Bonus::apparaitre(Emplacement& e, TypeBonus type, const Duel& duel) {
  const Arene& a = duel.arene();
  if (a.nbBonus == 0) return false;
  const int debut = (int)hasard(a.nbBonus);
  for (int exigence = 1; exigence >= 0; exigence--)
    for (int k = 0; k < a.nbBonus; k++) {
      const int p = (debut + k) % a.nbBonus;
      const float x = a.bonus[p].x, y = a.bonus[p].y;
      bool ok = exigence == 0 || p != e.place;
      for (const Emplacement& autre : emplacements_) ok &= !(autre.present && autre.place == p);
      for (int v = 0; v < 2 && exigence; v++)
        ok &= duel.cachee(v) || hypotf(duel.voiture(v).x - x, duel.voiture(v).y - y) >= DISTANCE_VOITURES;
      if (!ok) continue;
      e = {x, y, 0, type, (int8_t)p, true};
      return true;
    }
  return false;
}

void Bonus::placer(const Duel& duel, uint32_t graine) {
  alea_ = (graine ^ (uint32_t)(duel.arene().numero + 1) * 2654435761u) | 1;
  for (int k = 0; k < 4; k++) hasard(2);
  for (Emplacement& e : emplacements_) e = {0, 0, 0, TypeBonus::NB, -1, false};
  pris_[0] = pris_[1] = TypeBonus::NB;
  for (int n = 0; n < NB_BONUS; n++) apparaitre(emplacements_[n], tirerType(), duel);
}

void Bonus::actualiser(float dt, const Duel& duel, bool aSec) {
  pris_[0] = pris_[1] = TypeBonus::NB;
  for (int n = 0; n < EMPLACEMENTS; n++) {
    Emplacement& e = emplacements_[n];
    if (!e.present) {
      if (n >= NB_BONUS) continue;  // celui de secours ne revient pas tout seul
      e.attente -= dt;
      if (e.attente <= 0) apparaitre(e, tirerType(), duel);
      continue;
    }
    for (int k = 0; k < 2; k++) {
      if (pris_[k] != TypeBonus::NB || duel.cachee(k) || !surVoiture(duel.voiture(k), e.x, e.y, MARGE_PRISE)) continue;
      pris_[k] = e.type;
      e.present = false;
      e.attente = DELAI_BONUS_S;
      break;
    }
  }
  // Pas dans l'image où des munitions viennent d'être prises : aSec date d'avant
  const bool munitionsPrises = pris_[0] == TypeBonus::MUNITIONS || pris_[1] == TypeBonus::MUNITIONS;
  if (aSec && !munitionsPrises && !munitionsPresentes())
    apparaitre(emplacements_[NB_BONUS], TypeBonus::MUNITIONS, duel);
}

// ---------- Dessin ----------
void Bonus::dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, float temps) const {
  // 9 x 9 px : '#' cadre, '.' fond, 'o' dessin
  static const char* const DESSINS[(int)TypeBonus::NB][9] = {
      {" ####### ", "#.......#", "#.o.o.o.#", "#.o.o.o.#", "#.o.o.o.#", "#.o.o.o.#", "#.o.o.o.#", "#.......#", " ####### "},
      {" ####### ", "#.......#", "#...o...#", "#...o...#", "#.ooooo.#", "#...o...#", "#...o...#", "#.......#", " ####### "},
      {" ####### ", "#.......#", "#.ooooo.#", "#.ooooo.#", "#.ooooo.#", "#..ooo..#", "#...o...#", "#.......#", " ####### "}};
  static const uint16_t FONDS[(int)TypeBonus::NB] = {0x8A00, 0x0480, 0x0A35};   // brun, vert, bleu
  static const uint16_t TRAITS[(int)TypeBonus::NB] = {0xFE85, BLANC, BLEU_CLAIR};
  for (const Emplacement& e : emplacements_) {
    if (!e.present) continue;
    const int x0 = (int)floorf(e.x) - ox - 4, y0 = (int)floorf(e.y) - oy - 4, t = (int)e.type;
    const uint16_t cadre = (int)(temps * 3) % 2 ? BLANC : TRAITS[t];
    for (int y = 0; y < 9; y++)
      for (int x = 0; x < 9; x++) {
        const char c = DESSINS[t][y][x];
        if (c != ' ') point(image, largeur, hauteur, x0 + x, y0 + y, c == '#' ? cadre : c == 'o' ? TRAITS[t] : FONDS[t]);
      }
    for (int x = 1; x < 9; x++) point(image, largeur, hauteur, x0 + x, y0 + 9, NOIR);  // ombre
  }
}

void dessinerBouclier(uint16_t* image, int largeur, int hauteur, int cx, int cy, float temps) {
  constexpr int R = 9;
  const int phase = (int)(temps * 8);
  for (int y = -R; y <= R; y++)
    for (int x = -R; x <= R; x++) {
      const int d2 = x * x + y * y;
      if (d2 > R * R + 4 || d2 < (R - 1) * (R - 1) + 5) continue;
      // Reflet blanc qui tourne
      const int secteur = (int)((atan2f((float)y, (float)x) + 3.1416f) * 1.273f);  // 0 à 8
      point(image, largeur, hauteur, cx + x, cy + y, (secteur + phase) % 8 == 0 ? BLANC : BLEU_CLAIR);
    }
}

}  // namespace arenecombat
