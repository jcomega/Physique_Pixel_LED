// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_parcours.h"

#include <cmath>
#include <cstring>

#include "aventure_decor.h"
#include "aventure_forteresse.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr int N = PARCOURS_N, T = TAILLE_LAVE, M = Atelier::M, PAS = T / 2, MILIEU = 2 * PARCOURS_R + 1;
constexpr float PI_F = 3.14159265f;
constexpr float INTERIEUR = 38, EXTERIEUR = 88, EPAISSEUR = 14;  // px : début et épaisseur des deux murs
constexpr float OUVERTURE_INT = 15, OUVERTURE_EXT = 17;          // px de chaque côté du milieu d'une ouverture
constexpr float MARGE_DECOR = 1.0f;  // px en plus du tank
constexpr int RETOUCHES = 12;
constexpr int DEVANT_PONT = 44, DEMI_PONT = 20;  // px
constexpr int COTES = 3;
constexpr int ESSAIS = 48;
constexpr int LONGUEUR_MIN = 144, LONGUEUR_VOULUE = 208;  // px : la première forme assez longue, sinon la plus longue
const float RONDES[MAX_GARDIENS] = {0.35f, 0.65f, 0.5f, 0.8f, 0.25f, 0.95f};  // place sur le chemin (0 : cristal)

struct Melange {
  uint32_t e;
  float operator()() {  // 0 à 1
    e ^= e << 13;
    e ^= e >> 17;
    e ^= e << 5;
    return (e >> 8) / 16777216.0f;
  }
};

// Le chemin est cherché de 4 en 4 px (les arbres d'une forêt laissent des passages étroits)
bool libreEn(const Atelier& t, int i, int j) { return t.libre[j] >> i & 1; }
// Un point sur le bord d'une case touche aussi la case voisine : aucune ne doit être un mur
bool murEn(const uint32_t* murs, int i, int j) {
  for (int b = (j - 1) >> 1; b <= j >> 1; b++)
    for (int a = (i - 1) >> 1; a <= i >> 1; a++)
      if (a >= 0 && b >= 0 && a < N && b < N && (murs[b] >> a & 1)) return true;
  return false;
}

// Chemin le plus court du cristal au bord de la grille : sa longueur, et ses points dans file, de la sortie au cristal.
// 0 : il n'y en a pas, ou dehors on n'atteint pas au moins COTES côtés de la grille (enfermé par l'eau un peu plus loin)
int chemin(Atelier& t, const uint32_t* murs) {
  memset(t.cote, 0, sizeof(t.cote));  // d'où on vient : 1 à 4, 5 = cristal, 0 = pas vu
  int debut = 0, fin = 0, arrivee = -1;
  uint8_t cotes = 0;
  t.file[fin++] = MILIEU * M + MILIEU;
  t.cote[MILIEU][MILIEU] = 5;
  while (debut < fin) {
    const int p = t.file[debut++], i = p % M, j = p / M;
    if ((i == 0 || j == 0 || i == M - 1 || j == M - 1) && arrivee < 0) arrivee = p;
    cotes |= (i == 0) | (j == 0) << 1 | (i == M - 1) << 2 | (j == M - 1) << 3;
    for (int k = 0; k < 4; k++) {
      const int a = i + (k == 0) - (k == 1), b = j + (k == 2) - (k == 3);
      if (a < 0 || b < 0 || a >= M || b >= M || t.cote[b][a] || !libreEn(t, a, b) || murEn(murs, a, b)) continue;
      t.cote[b][a] = k + 1;
      t.file[fin++] = b * M + a;
    }
  }
  if (__builtin_popcount(cotes) < COTES) return 0;
  for (int n = 0, p = arrivee;; n++) {
    const int a = p % M, b = p / M, k = t.cote[b][a] - 1;
    t.file[n] = p;
    if (k == 4) return n;
    p = (b - (k == 2) + (k == 3)) * M + a - (k == 0) + (k == 1);
  }
}

// Premier point du chemin où le tank toucherait l'eau, tous les 2 px (un filet d'eau peut être plus fin que la maille) ;
// -1 : aucun
int coupure(const Monde& monde, int32_t i0, int32_t j0, const uint16_t* file, int longueur, bool forteresse) {
  for (int n = 0; n < longueur; n++) {
    const float x = i0 * T + (file[n] % M + file[n + 1] % M) * PAS / 2.0f, y = j0 * T + (file[n] / M + file[n + 1] / M) * PAS / 2.0f;
    if (forteresse && x - i0 * T >= T && y - j0 * T >= T && x - i0 * T < (N - 1) * T && y - j0 * T < (N - 1) * T) continue;
    for (int k = 0; k < 9; k++)
      if (monde.sol(x + (k % 3 - 1) * RAYON_TANK, y + (k / 3 - 1) * RAYON_TANK) == Sol::EAU) return file[n + (n + 1 < longueur)];
  }
  return -1;
}
// De l'eau devant le pont-levis : sur toute sa largeur, jusqu'à DEVANT_PONT px au-delà des douves
bool eauDevantPont(const Monde& monde, int32_t i0, int32_t j0, int quart) {
  const float cx = (i0 + N / 2.0f) * T, cy = (j0 + N / 2.0f) * T;
  const int ux = quart == 1 ? -1 : quart == 3 ? 1 : 0, uy = quart == 0 ? 1 : quart == 2 ? -1 : 0;  // vers l'extérieur
  for (int d = (N / 2 - 1) * T; d <= (N / 2) * T + DEVANT_PONT; d += 2)
    for (int s = -DEMI_PONT; s <= DEMI_PONT; s += 4)
      if (monde.sol(cx + ux * d - uy * s, cy + uy * d + ux * s) == Sol::EAU) return true;
  return false;
}

// La forteresse : les quatre quarts de tour, à partir d'un tiré de la graine, jusqu'à un sans eau devant le pont et d'où l'on sort.
// t : points libres selon le terrain.
bool preparerForteresse(const Monde& monde, int32_t i0, int32_t j0, Parcours& sortie, Atelier& t) {
  // Deux régions par plan ; lesquelles : selon la graine
  const int region = (int)monde.region((i0 + PARCOURS_R) * T, (j0 + PARCOURS_R) * T);
  const int plan = (int)((region + (monde.graine() * 2654435769u >> 16) % NB_PLANS) % NB_PLANS);
  constexpr int DEDANS = (T + T / 2) / PAS, FIN = ((N - 1) * T - T / 2) / PAS;  // points loin du bord de l'enceinte
  uint64_t terrain[M];
  memcpy(terrain, t.libre, sizeof(terrain));
  const int premier = (int)((monde.graine() * 2654435769u ^ (uint32_t)(i0 * 73856093) ^ (uint32_t)(j0 * 19349663)) >> 8 & 3);
  for (int essai = 0; essai < 4; essai++) {
    const int quart = (premier + essai) % 4;
    if (eauDevantPont(monde, i0, j0, quart)) continue;
    sortie.i0 = i0;
    sortie.j0 = j0;
    poserPlan(plan, quart, region, sortie);
    memcpy(t.libre, terrain, sizeof(terrain));
    for (int b = 0; b < M; b++)
      for (int a = 0; a < M; a++) {
        const uint64_t point = 1ull << a;
        if (a >= DEDANS && b >= DEDANS && a <= FIN && b <= FIN) t.libre[b] |= point;
        if (sortie.touchePierre(i0 * T + a * PAS, j0 * T + b * PAS, RAYON_TANK)) t.libre[b] &= ~point;
      }
    int longueur = 0;
    for (int k = 0; k < RETOUCHES; k++) {
      longueur = chemin(t, sortie.murs);  // la pierre : déjà dans libre
      if (longueur == 0) break;
      const int coupe = coupure(monde, i0, j0, t.file, longueur, true);
      if (coupe < 0) break;
      t.libre[coupe / M] &= ~(1ull << coupe % M);
      longueur = 0;
    }
    if (longueur == 0) continue;
    sortie.longueur = longueur * PAS;
    // Le couloir : la largeur du tank tout le long du chemin, la porte et le pont
    for (int n = 0; n <= longueur; n++) {
      const int a = t.file[n] % M * PAS, b = t.file[n] / M * PAS;
      for (int j = b < 5 ? 0 : (b - 5) / T; j <= (b + 5) / T && j < N; j++)
        for (int i = a < 5 ? 0 : (a - 5) / T; i <= (a + 5) / T && i < N; i++) sortie.couloir[j] |= 1u << i;
    }
    for (int j = 0; j < N; j++) sortie.couloir[j] = (sortie.couloir[j] | sortie.porte[j] | sortie.pont[j]) & ~sortie.pierre[j] & ~sortie.murs[j];
    return true;
  }
  sortie.forteresse = false;
  return false;
}
}  // namespace

bool preparerParcours(const Monde& monde, float x, float y, Parcours& sortie, Atelier& t, bool forteresse) {
  const int32_t i0 = Lave::caseDe(x) - PARCOURS_R, j0 = Lave::caseDe(y) - PARCOURS_R;
  // Sol tous les 4 px (coins, milieux et centres des cases) : un bit par point d'eau
  for (int b = 0; b < M; b++) {
    t.eau[b] = 0;
    for (int a = 0; a < M; a++)
      if (monde.sol(i0 * T + a * PAS, j0 * T + b * PAS) == Sol::EAU) t.eau[b] |= 1ull << a;
  }
  // Points où un tank tient, et cases qui peuvent brûler (pas toutes en eau)
  uint32_t terre[N];
  constexpr uint64_t PLEIN = M == 64 ? ~0ull : (1ull << M) - 1;
  for (int b = 0; b < M; b++) {
    uint64_t e = 0;
    for (int k = b > 0 ? b - 1 : 0; k <= b + 1 && k < M; k++) e |= t.eau[k] | t.eau[k] << 1 | t.eau[k] >> 1;
    t.libre[b] = ~e & PLEIN;
  }
  for (int j = 0; j < N; j++) {
    const uint64_t e = t.eau[2 * j] & t.eau[2 * j + 1] & t.eau[2 * j + 2];
    terre[j] = 0;
    for (int i = 0; i < N; i++)
      if ((e >> 2 * i & 7) != 7) terre[j] |= 1u << i;
  }
  Objet o[MAX_OBJETS];
  const auto caseMonde = [](float v) { return (int32_t)floorf(v / CASE); };
  for (int32_t b = caseMonde(j0 * T); b <= caseMonde((j0 + N) * T); b++)
    for (int32_t a = caseMonde(i0 * T); a <= caseMonde((i0 + N) * T); a++) {
      const int n = monde.objets(a, b, o);
      for (int k = 0; k < n; k++) {
        if (!o[k].bloquant || o[k].type == TypeObjet::CACTUS) continue;
        const float r = RAYON_TANK + MARGE_DECOR, rx = o[k].demiL + r, ry = (o[k].rond ? o[k].demiL : o[k].demiH) + r;
        const float cx = o[k].x - i0 * T, cy = o[k].y - j0 * T;  // depuis le coin de la grille
        for (int j = (int)ceilf((cy - ry) / PAS); j <= (int)floorf((cy + ry) / PAS); j++)
          for (int i = (int)ceilf((cx - rx) / PAS); i <= (int)floorf((cx + rx) / PAS); i++) {
            if (i < 0 || j < 0 || i >= M || j >= M) continue;
            const float dx = i * PAS - cx, dy = j * PAS - cy;
            if (!o[k].rond || dx * dx + dy * dy < rx * rx) t.libre[j] &= ~(1ull << i);
          }
      }
    }
  if (forteresse) return preparerForteresse(monde, i0, j0, sortie, t);
  if (!libreEn(t, MILIEU, MILIEU)) return false;
  sortie.forteresse = false;

  Melange h{monde.graine() * 2654435769u ^ (uint32_t)(i0 * 73856093) ^ (uint32_t)(j0 * 19349663) ^ 0x5bd1e995u};
  if (h.e == 0) h.e = 1;
  sortie.longueur = 0;
  uint32_t murs[N];
  static_assert(N <= 32 && M <= 64, "une ligne = un entier");
  for (int essai = 0; essai < ESSAIS && sortie.longueur < LONGUEUR_VOULUE; essai++) {
    const bool carreInt = h() < 0.5f, carreExt = h() < 0.5f;
    const float aExt = h() * 2 * PI_F, sens = h() < 0.5f ? -1 : 1;
    const float aInt = aExt + sens * (PI_F - 0.7f * h());              // presque à l'opposé
    const float aCloison = aExt + (aInt - aExt > 0 ? 1 : -1) * 0.65f;  // dans le côté le plus court
    struct Direction {
      float ux, uy;
    };
    const auto vers = [](float a) { return Direction{cosf(a), sinf(a)}; };
    const Direction versInt = vers(aInt), versExt = vers(aExt), versCloison = vers(aCloison);
    for (int j = 0; j < N; j++) {
      murs[j] = 0;
      for (int i = 0; i < N; i++) {
        const float dx = (i0 + i + 0.5f) * T - x, dy = (j0 + j + 0.5f) * T - y, rond = hypotf(dx, dy),
                    carre = fmaxf(fabsf(dx), fabsf(dy));
        const float dI = carreInt ? carre : rond, dE = carreExt ? carre : rond;
        const auto pres = [dx, dy](const Direction& a, float demi) {  // à moins de demi px de cette demi-droite
          return dx * a.ux + dy * a.uy > 0 && fabsf(dy * a.ux - dx * a.uy) < demi;
        };
        const bool interieur = dI >= INTERIEUR && dI < INTERIEUR + EPAISSEUR && !pres(versInt, OUVERTURE_INT);
        const bool exterieur = dE >= EXTERIEUR && dE < EXTERIEUR + EPAISSEUR && !pres(versExt, OUVERTURE_EXT);
        const bool cloison = dI >= INTERIEUR && dE < EXTERIEUR + EPAISSEUR && pres(versCloison, 7);
        if (interieur || exterieur || cloison) murs[j] |= 1u << i;
      }
      murs[j] &= terre[j];
    }
    int longueur = 0;
    for (int k = 0; k < RETOUCHES && longueur == 0; k++) {
      longueur = chemin(t, murs);
      if (longueur == 0) break;
      const int coupe = coupure(monde, i0, j0, t.file, longueur, false);
      if (coupe < 0) break;
      t.libre[coupe / M] &= ~(1ull << coupe % M);  // recommencé sans ce point
      longueur = 0;
    }
    if (longueur * PAS < LONGUEUR_MIN || longueur * PAS <= sortie.longueur) continue;
    sortie.i0 = i0;
    sortie.j0 = j0;
    sortie.longueur = longueur * PAS;
    memcpy(sortie.murs, murs, sizeof(murs));
    for (int g = 0; g < MAX_GARDIENS; g++)
      for (int e = 0; e < 2; e++) {
        int k = longueur - (int)(RONDES[g] * longueur) + (e ? 4 : -4);
        k = k < 0 ? 0 : k > longueur - 8 ? longueur - 8 : k;  // jamais sur le cristal
        sortie.postes[g][e] = {(float)(i0 * T + t.file[k] % M * PAS), (float)(j0 * T + t.file[k] / M * PAS)};
      }
  }
  return sortie.longueur > 0;
}

}  // namespace aventure
