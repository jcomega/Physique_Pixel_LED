// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_parcours.h"

#include <cmath>
#include <cstring>

#include "aventure_decor.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr int N = PARCOURS_N, T = TAILLE_LAVE;
constexpr float PI_F = 3.14159265f;
constexpr float INTERIEUR = 38, EXTERIEUR = 88, EPAISSEUR = 14;  // px : début et épaisseur des deux murs
constexpr float OUVERTURE_INT = 15, OUVERTURE_EXT = 17;          // px de chaque côté du milieu d'une ouverture
constexpr float MARGE_DECOR = 3.5f;  // px en plus du tank : il passe aussi entre deux centres de cases
constexpr int RETOUCHES = 12;
constexpr int COTES = 3;
constexpr int ESSAIS = 48;
constexpr int LONGUEUR_MIN = 18, LONGUEUR_VOULUE = 26;  // cases : la première forme assez longue, sinon la plus longue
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

// Chemin le plus court du cristal au bord de la grille : sa longueur, et ses cases dans file, de la sortie au cristal.
// 0 : il n'y en a pas, ou dehors on n'atteint pas au moins COTES côtés de la grille (enfermé par l'eau un peu plus loin)
int chemin(const uint32_t* libre, const uint32_t* murs, uint16_t* file) {
  uint8_t cote[N][N] = {};  // d'où on vient : 1 à 4, 5 = cristal, 0 = pas vue
  int debut = 0, fin = 0, arrivee = -1;
  uint8_t cotes = 0;
  file[fin++] = PARCOURS_R * N + PARCOURS_R;
  cote[PARCOURS_R][PARCOURS_R] = 5;
  while (debut < fin) {
    const int p = file[debut++], i = p % N, j = p / N;
    if ((i == 0 || j == 0 || i == N - 1 || j == N - 1) && arrivee < 0) arrivee = p;
    cotes |= (i == 0) | (j == 0) << 1 | (i == N - 1) << 2 | (j == N - 1) << 3;
    for (int k = 0; k < 4; k++) {
      const int a = i + (k == 0) - (k == 1), b = j + (k == 2) - (k == 3);
      if (a < 0 || b < 0 || a >= N || b >= N) continue;
      if (cote[b][a] || !(libre[b] >> a & 1) || (murs[b] >> a & 1)) continue;
      cote[b][a] = k + 1;
      file[fin++] = b * N + a;
    }
  }
  if (__builtin_popcount(cotes) < COTES) return 0;
  for (int n = 0, p = arrivee;; n++) {
    const int a = p % N, b = p / N, k = cote[b][a] - 1;
    file[n] = p;
    if (k == 4) return n;
    p = (b - (k == 2) + (k == 3)) * N + a - (k == 0) + (k == 1);
  }
}

// Première case du chemin où le tank toucherait l'eau, tous les 2 px ; -1 : aucune
int coupure(const Monde& monde, int32_t i0, int32_t j0, const uint16_t* file, int longueur) {
  for (int n = 0; n < longueur; n++) {
    const float x = (i0 + file[n] % N + 0.5f) * T, y = (j0 + file[n] / N + 0.5f) * T;
    const float dx = (file[n + 1] % N - file[n] % N) * T, dy = (file[n + 1] / N - file[n] / N) * T;
    for (int q = 0; q < 4; q++) {
      const float px = x + dx * q / 4, py = y + dy * q / 4;
      for (int k = 0; k < 9; k++)
        if (monde.sol(px + (k % 3 - 1) * RAYON_TANK, py + (k / 3 - 1) * RAYON_TANK) == Sol::EAU) return file[n + (q > 1 && n + 1 < longueur)];
    }
  }
  return -1;
}
}  // namespace

bool preparerParcours(const Monde& monde, float x, float y, Parcours& sortie) {
  const int32_t i0 = Lave::caseDe(x) - PARCOURS_R, j0 = Lave::caseDe(y) - PARCOURS_R;
  // Sol tous les 4 px (coins, milieux et centres des cases) : un bit par point d'eau
  constexpr int M = 2 * N + 1;
  uint64_t eau[M];
  static_assert(M <= 64, "une ligne = 64 bits");
  for (int b = 0; b < M; b++) {
    eau[b] = 0;
    for (int a = 0; a < M; a++)
      if (monde.sol(i0 * T + a * T / 2, j0 * T + b * T / 2) == Sol::EAU) eau[b] |= 1ull << a;
  }
  // Cases où un tank passe (pas d'eau à moins de 8 px du centre), et cases qui peuvent brûler (pas toutes en eau)
  uint32_t libre[N], terre[N];
  for (int j = 0; j < N; j++) {
    libre[j] = terre[j] = 0;
    for (int i = 0; i < N; i++) {
      const auto mouille = [&](int a, int b) { return a >= 0 && b >= 0 && a < M && b < M && (eau[b] >> a & 1); };
      const int a = 2 * i + 1, b = 2 * j + 1;  // le centre
      int n = 0;
      for (int k = 0; k < 9; k++) n += mouille(a + k % 3 - 1, b + k / 3 - 1);
      if (n < 9) terre[j] |= 1u << i;
      if (n == 0 && !mouille(a - 2, b) && !mouille(a + 2, b) && !mouille(a, b - 2) && !mouille(a, b + 2)) libre[j] |= 1u << i;
    }
  }
  Objet o[MAX_OBJETS];
  const auto caseMonde = [](float v) { return (int32_t)floorf(v / CASE); };
  for (int32_t b = caseMonde(j0 * T); b <= caseMonde((j0 + N) * T); b++)
    for (int32_t a = caseMonde(i0 * T); a <= caseMonde((i0 + N) * T); a++) {
      const int n = monde.objets(a, b, o);
      for (int k = 0; k < n; k++) {
        if (!o[k].bloquant || o[k].type == TypeObjet::CACTUS) continue;
        const float r = RAYON_TANK + MARGE_DECOR, rx = o[k].demiL + r, ry = (o[k].rond ? o[k].demiL : o[k].demiH) + r;
        for (int32_t j = Lave::caseDe(o[k].y - ry) - j0; j <= Lave::caseDe(o[k].y + ry) - j0; j++)
          for (int32_t i = Lave::caseDe(o[k].x - rx) - i0; i <= Lave::caseDe(o[k].x + rx) - i0; i++) {
            if (i < 0 || j < 0 || i >= N || j >= N) continue;
            const float dx = fabsf((i0 + i + 0.5f) * T - o[k].x), dy = fabsf((j0 + j + 0.5f) * T - o[k].y);
            const bool touche = o[k].rond ? dx * dx + dy * dy < rx * rx : dx < rx && dy < ry;
            if (touche) libre[j] &= ~(1u << i);
          }
      }
    }
  if (!(libre[PARCOURS_R] >> PARCOURS_R & 1)) return false;

  Melange h{monde.graine() * 2654435769u ^ (uint32_t)(i0 * 73856093) ^ (uint32_t)(j0 * 19349663) ^ 0x5bd1e995u};
  if (h.e == 0) h.e = 1;
  sortie.longueur = 0;
  uint32_t murs[N];
  static_assert(N <= 32, "une ligne = 32 bits");
  uint16_t file[N * N];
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
    // Recommencé sans la case où un filet d'eau, trop fin pour la maille de 4 px, coupe le chemin
    for (int k = 0; k < RETOUCHES && longueur == 0; k++) {
      longueur = chemin(libre, murs, file);
      if (longueur == 0) break;
      const int coupe = coupure(monde, i0, j0, file, longueur);
      if (coupe < 0) break;
      libre[coupe / N] &= ~(1u << coupe % N);
      longueur = 0;
    }
    if (longueur < LONGUEUR_MIN || longueur <= sortie.longueur) continue;
    sortie.i0 = i0;
    sortie.j0 = j0;
    sortie.longueur = longueur;
    memcpy(sortie.murs, murs, sizeof(murs));
    for (int g = 0; g < MAX_GARDIENS; g++)
      for (int e = 0; e < 2; e++) {
        int k = longueur - (int)(RONDES[g] * longueur) + (e ? 2 : -2);
        k = k < 0 ? 0 : k > longueur - 4 ? longueur - 4 : k;  // jamais sur le cristal
        sortie.postes[g][e] = {(i0 + file[k] % N + 0.5f) * T, (j0 + file[k] / N + 0.5f) * T};
      }
  }
  return sortie.longueur > 0;
}

}  // namespace aventure
