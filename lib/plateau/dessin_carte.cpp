#include "dessin_carte.h"

#include <initializer_list>

namespace plateau {

namespace {
// Sinus sur 64 pas, de -32 à 32
const int8_t SINUS[64] = {0,   3,   6,   9,   12,  15,  18,  20,  23,  25,  27,  28,  30,  31,  31,  32,
                          32,  32,  31,  31,  30,  28,  27,  25,  23,  20,  18,  15,  12,  9,   6,   3,
                          0,   -3,  -6,  -9,  -12, -15, -18, -20, -23, -25, -27, -28, -30, -31, -31, -32,
                          -32, -32, -31, -31, -30, -28, -27, -25, -23, -20, -18, -15, -12, -9,  -6,  -3};
inline int sinus(uint32_t a) { return SINUS[a & 63]; }

// Grain fixe du sol : 0 à 3
inline int grain(int x, int y) {
  uint32_t h = (uint32_t)(x * 374761393 + y * 668265263);
  h = (h ^ (h >> 13)) * 1274126177u;
  return (h >> 16) & 3;
}

const uint16_t HERBE[4] = {couleur565(0, 90, 0), couleur565(0, 110, 8), couleur565(0, 100, 0), couleur565(16, 125, 0)};
const uint16_t TERRE[4] = {couleur565(80, 40, 10), couleur565(95, 50, 16), couleur565(72, 36, 8), couleur565(88, 48, 20)};
const uint16_t EAU[8] = {couleur565(0, 16, 110), couleur565(0, 24, 130), couleur565(0, 36, 150), couleur565(0, 50, 170),
                         couleur565(0, 70, 190), couleur565(0, 95, 210), couleur565(16, 130, 230), couleur565(70, 180, 255)};
const uint16_t LAVE[8] = {couleur565(90, 0, 0),   couleur565(130, 0, 0),  couleur565(170, 8, 0),  couleur565(205, 20, 0),
                          couleur565(235, 40, 0), couleur565(255, 70, 0), couleur565(255, 110, 0), couleur565(255, 170, 16)};
constexpr uint16_t CHEMIN = couleur565(170, 150, 110);
constexpr uint16_t BONUS = couleur565(170, 0, 220);
constexpr uint16_t DEPART = couleur565(255, 255, 255);
constexpr uint16_t ARRIVEE = couleur565(255, 190, 0);
constexpr uint16_t ANNONCE = couleur565(255, 70, 0);

// Somme de deux sinus (-64 à 64) -> 0 à 7
inline int niveau(int s) {
  const int n = (s + 64) >> 4;
  return n > 7 ? 7 : n;
}
}  // namespace

void ligneLave(uint16_t* dest, int x, int y, int n, uint32_t ms) {
  const uint32_t t = ms / 70;
  const int onde = sinus(y * 2 + t) / 2;
  for (const uint16_t* fin = dest + n; dest < fin; dest++, x++)
    *dest = LAVE[niveau(sinus(x * 3 + onde + t) + sinus(y * 4 - x - t))];
}

void remplirCase(uint16_t* image, Case c, uint16_t couleur) {
  const int x0 = MARGE + c.x * TAILLE_CASE, y0 = MARGE + c.y * TAILLE_CASE;
  for (int y = y0; y < y0 + TAILLE_CASE; y++)
    for (int x = x0; x < x0 + TAILLE_CASE; x++) image[y * COTE_IMAGE + x] = couleur;
}

void dessinerBord(uint16_t* image, uint16_t couleur) {
  for (int k = 0; k < COTE_IMAGE; k++)
    for (int b : {0, COTE_IMAGE - 1}) image[k * COTE_IMAGE + b] = image[b * COTE_IMAGE + k] = couleur;
}

void dessinerPions(uint16_t* image, Case c, const uint16_t* couleurs, int n) {
  remplirCase(image, c, 0xFFFF);
  const int x0 = MARGE + c.x * TAILLE_CASE, y0 = MARGE + c.y * TAILLE_CASE, interieur = TAILLE_CASE - 2;
  for (int y = 0; y < interieur; y++)
    for (int x = 0; x < interieur; x++) image[(y0 + 1 + y) * COTE_IMAGE + x0 + 1 + x] = couleurs[x * n / interieur];
}

void dessinerCarte(uint16_t* image, const Carte& carte, uint32_t ms) {
  dessinerBord(image, 0);
  const uint32_t tEau = ms / 45;
  const bool allume = clignoteAllume(ms);
  for (int8_t j = 0; j < COTE; j++)
    for (int8_t i = 0; i < COTE; i++) {
      const Case c{i, j};
      if (carte.annoncee(c) && allume) {
        remplirCase(image, c, ANNONCE);
        continue;
      }
      const Terrain t = carte.terrain(c);
      if (t == Terrain::CHEMIN || t == Terrain::BONUS) {
        remplirCase(image, c, t == Terrain::BONUS ? BONUS : CHEMIN);
        continue;
      }
      const int x0 = MARGE + i * TAILLE_CASE, y0 = MARGE + j * TAILLE_CASE;
      for (int y = y0; y < y0 + TAILLE_CASE; y++) {
        uint16_t* p = image + y * COTE_IMAGE + x0;
        if (t == Terrain::LAVE) {
          ligneLave(p, x0, y, TAILLE_CASE, ms);
          continue;
        }
        for (int x = x0; x < x0 + TAILLE_CASE; x++, p++) {
          switch (t) {
            case Terrain::EAU: *p = EAU[niveau(sinus(x * 2 + y * 3 + tEau) + sinus(x * 3 - y * 2 - tEau / 2))]; break;
            case Terrain::TERRE: *p = TERRE[grain(x, y)]; break;
            default: *p = HERBE[grain(x, y)]; break;
          }
        }
      }
    }
  remplirCase(image, carte.etape(0), DEPART);
  remplirCase(image, carte.etape(carte.derniere()), ARRIVEE);
}

}  // namespace plateau
