// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_dessin_lave.h"

#include <cmath>
#include <cstdlib>

#include "dessin_carte.h"
#include "dessin_voiture.h"
#include "tuiles.h"

namespace aventure {

using pixelroad::rgb565;
using pixelroad::teinte;

void dessinerLave(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Lave& lave, const uint16_t eau[4],
                  uint32_t ms) {
  constexpr int T = TAILLE_LAVE;
  constexpr uint16_t ANNONCE = rgb565(255, 90, 0);
  const bool allume = (ms / 125) % 2 == 0;
  uint16_t ligne[T];
  for (int32_t j = Lave::caseDe(oy); j <= Lave::caseDe(oy + H - 1); j++)
    for (int32_t i = Lave::caseDe(ox); i <= Lave::caseDe(ox + L - 1); i++) {
      const Lave::Etat e = lave.etat(i, j);
      if (e != Lave::BRULANTE && !(e == Lave::ANNONCEE && allume)) continue;
      // Coins arrondis là où la lave s'arrête
      auto vide = [&](int32_t a, int32_t b) { return lave.etat(a, b) != Lave::BRULANTE; };
      const bool haut = vide(i, j - 1), bas = vide(i, j + 1), gauche = vide(i - 1, j), droite = vide(i + 1, j);
      for (int y = 0; y < T; y++) {
        const int py = j * T + y - oy;
        if (py < 0 || py >= H) continue;
        const bool enHaut = y < T / 2;
        const int bord = enHaut ? y : T - 1 - y;                 // distance au bord du haut ou du bas
        const int retrait = bord == 0 ? 3 : bord <= 2 ? 1 : 0;  // pixels enlevés dans un coin libre
        const int a = (enHaut ? haut : bas) && gauche ? retrait : 0;
        const int z = T - ((enHaut ? haut : bas) && droite ? retrait : 0);
        if (e == Lave::BRULANTE) plateau::ligneLave(ligne, i * T, j * T + y, T, ms);
        for (int x = a; x < z; x++) {
          const int px = i * T + x - ox;
          if (px < 0 || px >= L) continue;
          uint16_t& p = image[py * L + px];
          if (p == eau[0] || p == eau[1] || p == eau[2] || p == eau[3]) continue;
          p = e == Lave::BRULANTE ? ligne[x] : ANNONCE;
        }
      }
    }
}

void dessinerVolcan(uint16_t* image, int L, int H, int cx, int cy, float temps, bool eteint) {
  constexpr int R = 19, CRATERE = 7;
  if (cx < -R - 4 || cy < -R - 4 || cx > L + R + 4 || cy > H + R + 40) return;
  const float bat = 0.5f + 0.5f * sinf(temps * 4);
  for (int y = cy - R - 2; y <= cy + R + 2; y++)
    for (int x = cx - R - 2; x <= cx + R + 2; x++) {
      if (x < 0 || y < 0 || x >= L || y >= H) continue;
      const int dx = x - cx, dy = y - cy;
      const float d = sqrtf((float)(dx * dx + dy * dy));
      const int grain = ((dx * 7 + dy * 13) ^ (dx * dy)) & 7;  // bord déchiqueté, roches
      if (d > R + (grain & 3) - 1) continue;
      uint16_t c;
      if (d < CRATERE - 2) c = eteint ? rgb565(70, 70, 76) : rgb565(255, 140 + (int)(90 * bat), 30);
      else if (d < CRATERE) c = eteint ? rgb565(96, 96, 100) : rgb565(220, 60, 20);
      else if (d < CRATERE + 2) c = rgb565(150, 120, 110);  // lèvre du cratère
      else {  // pentes : plus claires en haut à gauche, coulées depuis le cratère
        const int lumiere = dx + dy < 0 ? 22 : 0;
        c = rgb565(62 + lumiere + grain * 3, 46 + lumiere + grain * 2, 42 + lumiere + grain * 2);
        if (!eteint && (abs(dx - 2 * dy) < 2 || abs(2 * dx + dy) < 2) && d < R - 4) c = rgb565(230, 80 + grain * 8, 20);
      }
      image[y * L + x] = c;
    }
  if (eteint) return;
  for (int k = 0; k < 4; k++) {  // fumée qui monte, de plus en plus claire et large
    const float t = fmodf(temps * 0.35f + k * 0.25f, 1);
    const int fx = cx + (int)(8 * t + 2 * sinf(temps * 2 + k)), fy = cy - 4 - (int)(30 * t), r = 2 + (int)(4 * t);
    for (int y = fy - r; y <= fy + r; y++)
      for (int x = fx - r; x <= fx + r; x++)
        if (x >= 0 && y >= 0 && x < L && y < H && (x - fx) * (x - fx) + (y - fy) * (y - fy) <= r * r && ((x + y) & 1))
          image[y * L + x] = rgb565(80 + (int)(90 * t), 76 + (int)(90 * t), 80 + (int)(90 * t));
  }
}

void dessinerTank(uint16_t* image, int L, int H, float cx, float cy, float angle, float distance, const uint8_t* couleur,
                  float echelle) {
  constexpr float DL = 6, DW = 4.5f, CONTOUR = 0.7f, OMBRE = 1.6f;  // 12 x 9 px (à l'échelle 1)
  const float fx = sinf(angle), fy = -cosf(angle), rx = -fy, ry = fx;
  const uint16_t contour = rgb565(16, 16, 20), chenille = rgb565(60, 60, 64), maillon = rgb565(120, 120, 124),
                 caisse = teinte(couleur, 0.6f), tourelle = teinte(couleur), reflet = teinte(couleur, 1, 0.45f),
                 canon = rgb565(210, 210, 215);
  const int x0 = (int)floorf(cx - 10 * echelle), x1 = (int)ceilf(cx + 10 * echelle), y0 = (int)floorf(cy - 10 * echelle),
            y1 = (int)ceilf(cy + 10 * echelle);
  for (int passe = 0; passe < 2; passe++)  // ombre, puis tank
    for (int py = y0; py <= y1; py++)
      for (int px = x0; px <= x1; px++) {
        if (px < 0 || py < 0 || px >= L || py >= H) continue;
        const float decal = passe == 0 ? OMBRE : 0;
        const float dx = px + 0.5f - cx - decal, dy = py + 0.5f - cy - decal;
        const float u = (dx * fx + dy * fy) / echelle, s = (dx * rx + dy * ry) / echelle, as = fabsf(s);
        const bool corps = fabsf(u) <= DL + CONTOUR && as <= DW + CONTOUR;
        const bool tube = u > 0 && u <= 8.5f && as <= 0.9f;
        if (!corps && !tube) continue;
        uint16_t& p = image[py * L + px];
        if (passe == 0) {
          p = (p >> 1) & 0x7BEF;  // sol deux fois plus sombre
          continue;
        }
        const float t2 = u * u + s * s;
        if (tube && t2 > 5) p = canon;
        else if (t2 <= 8.5f) p = t2 > 5.5f ? contour : (dx < -0.3f && dy < -0.3f) ? reflet : tourelle;
        else if (fabsf(u) > DL || as > DW) p = contour;
        else if (as > 2.7f) p = ((int)floorf((u - distance) * 0.5f) & 1) ? maillon : chenille;
        else p = caisse;
      }
}

void dessinerCoeur(uint16_t* image, int L, int H, int x0, int y0, bool plein) {
  static const uint8_t FORME[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};
  const uint16_t c = plein ? rgb565(255, 40, 60) : rgb565(50, 50, 56);
  for (int y = -1; y <= 6; y++)
    for (int x = -1; x <= 7; x++) {
      auto dans = [&](int a, int b) { return a >= 0 && b >= 0 && a < 7 && b < 6 && (FORME[b] >> a & 1); };
      const int px = x0 + x, py = y0 + y;
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      if (dans(x, y)) image[py * L + px] = c;
      else if (dans(x - 1, y) || dans(x + 1, y) || dans(x, y - 1) || dans(x, y + 1)) image[py * L + px] = 0;
    }
}

namespace {
// « ? » de 5 x 7 centré en (0, 0)
bool dansPoint(int x, int y) {
  static const uint8_t POINT[7] = {0x0E, 0x11, 0x10, 0x0C, 0x04, 0x00, 0x04};
  return abs(x) <= 2 && abs(y) <= 3 && (POINT[y + 3] >> (x + 2) & 1);
}
}  // namespace

void dessinerPointInterrogation(uint16_t* image, int L, int H, int cx, int cy) {
  for (int y = -4; y <= 4; y++)
    for (int x = -3; x <= 3; x++) {
      const int px = cx + x, py = cy + y;
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      if (dansPoint(x, y)) image[py * L + px] = rgb565(255, 220, 60);
      else if (dansPoint(x - 1, y) || dansPoint(x + 1, y) || dansPoint(x, y - 1) || dansPoint(x, y + 1)) image[py * L + px] = 0;
    }
}

void dessinerBouleDeFeu(uint16_t* image, int L, int H, int cx, int cy, float age) {
  const int coeur = (int)(age * 20) % 2 ? 6 : 3;
  for (int y = -5; y <= 5; y++)
    for (int x = -5; x <= 5; x++) {
      const int px = cx + x, py = cy + y, d = x * x + y * y;
      if (d > 26 || px < 0 || py < 0 || px >= L || py >= H) continue;
      image[py * L + px] = d > 19 ? rgb565(90, 0, 0) : d > 11 ? rgb565(255, 50, 0) : d > coeur ? rgb565(255, 170, 0) : 0xFFFF;
    }
}

void dessinerCaisse(uint16_t* image, int L, int H, int cx, int cy, float age, bool doree) {
  const bool brille = fmodf(age, doree ? 0.4f : 1.2f) < (doree ? 0.2f : 0.25f);
  const uint16_t bord = brille ? rgb565(255, 250, 190) : rgb565(255, 190, 40), bois = doree ? rgb565(255, 190, 0) : rgb565(130, 72, 22);
  const uint16_t point = doree ? rgb565(150, 0, 0) : 0xFFFF;
  for (int y = -5; y <= 5; y++)
    for (int x = -5; x <= 5; x++) {
      const int px = cx + x, py = cy + y, m = abs(x) > abs(y) ? abs(x) : abs(y);
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const bool signe = dansPoint(x, y);
      image[py * L + px] = m == 5 ? 0 : m == 4 ? bord : signe ? point : bois;
    }
}

void dessinerCristal(uint16_t* image, int L, int H, int cx, int cy, uint16_t couleur, float temps) {
  // . rien, # contour, c clair, m couleur, s sombre
  static const char* const MOTIF[11] = {"....#....", "...#c#...", "..#cms#..", ".#ccmms#.", "#cccmmss#", "#ccmmmss#",
                                        "#ccmmsss#", ".#cmmss#.", "..#mms#..", "...#s#...", "....#...."};
  const int r = couleur >> 11, v = couleur >> 5 & 63, b = couleur & 31;
  const uint16_t clair = (uint16_t)((r + 31) / 2 << 11 | (v + 63) / 2 << 5 | (b + 31) / 2),
                 sombre = (uint16_t)(r / 2 << 11 | v / 2 << 5 | b / 2);
  auto poser = [&](int x, int y, uint16_t c) {
    if (x >= 0 && x < L && y >= 0 && y < H) image[y * L + x] = c;
  };
  const int reflet = (int)(temps * 14) % 40;  // diagonale blanche
  for (int y = 0; y < 11; y++)
    for (int x = 0; x < 9; x++) {
      const char m = MOTIF[y][x];
      if (m == '.') continue;
      const uint16_t c = m == '#' ? 0 : m == 'c' ? clair : m == 'm' ? couleur : sombre;
      poser(cx - 4 + x, cy - 5 + y, m != '#' && x + y == reflet ? 0xFFFF : c);
    }
  if (temps > 0 && reflet > 22 && reflet < 27) poser(cx + 5, cy - 5, 0xFFFF);
  if (temps > 0 && reflet > 30 && reflet < 35) poser(cx - 5, cy + 4, 0xFFFF);
}

}  // namespace aventure
