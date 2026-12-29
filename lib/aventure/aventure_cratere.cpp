// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_cratere.h"

#include <cmath>
#include <cstring>

#include "aventure_bruit.h"
#include "aventure_lave.h"

namespace aventure {

using pixelroad::rgb565;

namespace {
constexpr float C = CENTRE_CRATERE;
constexpr float ANNEAU = 112, DEMI_LAVE = 8, DEMI_PASSAGE = 24;  // px : rayon de la rivière, demi-largeurs
constexpr float PASSAGES[] = {1.571f, -0.35f, -2.5f};            // rad (y vers le bas) : le premier face à l'entrée
constexpr float COULEES[] = {0.62f, 2.42f}, FIN_COULEE = 142;    // de l'anneau vers les parois : on passe au bout
constexpr float MARES[][3] = {{-1.15f, 150, 11}, {-1.95f, 146, 10}, {3.0f, 150, 9}};  // angle, distance au centre, rayon
// Angle, distance au centre, rayon : d'abord ceux de l'intérieur, pour s'abriter du boss
constexpr float ROCHERS[Cratere::NB_ROCHERS][3] = {
    {0.85f, 84, 7},   {2.3f, 86, 8},    {-0.95f, 85, 8},   {-1.9f, 84, 6},   {-3.1f, 87, 7},
    {1.15f, 148, 8},  {1.98f, 146, 7},  {0.98f, 158, 5},   {0.12f, 150, 9},  {-0.3f, 154, 6},
    {-0.75f, 150, 8}, {-1.55f, 152, 9}, {-2.32f, 152, 7},  {-2.85f, 150, 8}, {2.72f, 152, 6}};

float bord(float a) { return RAYON_CRATERE + 5 * sinf(5 * a + 1) + 3 * sinf(9 * a + 2); }
float ecart(float a, float b) { return fabsf(remainderf(a - b, 6.2831853f)); }

bool enLave(float dx, float dy) {
  const float d = hypotf(dx, dy), a = atan2f(dy, dx), anneau = ANNEAU + 7 * sinf(3 * a + 0.5f);
  if (fabsf(d - anneau) < DEMI_LAVE) {
    bool passage = false;
    for (float p : PASSAGES) passage |= ecart(a, p) * d < DEMI_PASSAGE;
    if (!passage) return true;
  }
  for (float c : COULEES)
    if (d > anneau && d < FIN_COULEE && ecart(a, c) * d < DEMI_LAVE) return true;
  for (const auto& m : MARES)
    if (hypotf(dx - m[1] * cosf(m[0]), dy - m[1] * sinf(m[0])) < m[2]) return true;
  return false;
}
}  // namespace

void Cratere::commencer(uint16_t* pixels) {
  pixels_ = pixels;
  ligne_ = 0;
  for (int j = 0; j < CASES_CRATERE; j++) {
    lave_[j] = 0;
    for (int i = 0; i < CASES_CRATERE; i++)
      if (enLave((i + 0.5f) * TAILLE_LAVE - C, (j + 0.5f) * TAILLE_LAVE - C)) lave_[j] |= 1ull << i;
  }
  for (int k = 0; k < NB_ROCHERS; k++)
    rochers_[k] = {C + ROCHERS[k][1] * cosf(ROCHERS[k][0]), C + ROCHERS[k][1] * sinf(ROCHERS[k][0]), ROCHERS[k][2], true};
}

bool Cratere::libre(float x, float y, float r) const {
  const float dx = x - C, dy = y - C, d = hypotf(dx, dy);
  if (d + r > RAYON_CRATERE - 8 && d + r > bord(atan2f(dy, dx))) return false;
  for (const auto& o : rochers_)
    if (o.debout && hypotf(x - o.x, y - o.y) < o.r + r) return false;
  return true;
}

bool Cratere::dur(float x, float y) const { return !libre(x, y, 0); }

// ---------- Dessin ----------
bool Cratere::peindre() {
  if (!pixels_ || pret()) return false;
  peindre(0, ligne_, COTE_CRATERE, ligne_ + 1);
  ligne_++;
  return !pret();
}

void Cratere::ecraser(int k) {
  Rocher& o = rochers_[k];
  o.debout = false;
  if (!pret()) return;
  peindre((int)(o.x - o.r) - 2, (int)(o.y - o.r) - 2, (int)(o.x + o.r) + 6, (int)(o.y + o.r) + 6);
  for (int n = 0; n < 9; n++) {  // débris
    const uint32_t h = melange(k * 31 + 7, n);
    const int x = (int)(o.x + (o.r + 1) * ((int)(h & 255) - 128) / 128.0f), y = (int)(o.y + (o.r + 1) * ((int)(h >> 8 & 255) - 128) / 128.0f);
    for (int i = 0; i < 4; i++) pixels_[(y + i / 2) * COTE_CRATERE + x + i % 2] = i == 3 ? rgb565(48, 32, 28) : rgb565(118, 90, 80);
  }
}

void Cratere::relever() {
  for (auto& o : rochers_) {
    if (o.debout) continue;
    o.debout = true;
    if (pret()) peindre((int)(o.x - o.r) - 2, (int)(o.y - o.r) - 2, (int)(o.x + o.r) + 6, (int)(o.y + o.r) + 6);
  }
}

void Cratere::peindre(int x0, int y0, int x1, int y1) {
  for (int y = y0; y < y1; y++) {
    uint16_t* p = pixels_ + y * COTE_CRATERE + x0;
    const float dy = y + 0.5f - C;
    for (int x = x0; x < x1; x++, p++) {
      const float dx = x + 0.5f - C, d = hypotf(dx, dy);
      const uint32_t h = melange(x, y);
      const float grain = ((int)(h % 9) - 4) * 0.012f;
      const float rebord = d < RAYON_CRATERE - 16 ? 1000 : bord(atan2f(dy, dx));
      const float jour = d > 0 ? (dx + dy) / d * 0.7071f : 0;  // la paroi tournée vers le haut à gauche est éclairée
      if (d >= rebord) {
        const float t = d - rebord;
        if (fabsf(dx) < 24 && dy > 0 && t < 20) {  // l'entrée effondrée : un éboulis
          const float g = bruit(x * 0.22f, y * 0.22f), l = 0.55f + 0.7f * g + grain;
          *p = g < 0.3f ? rgb565(30, 20, 20) : teinteBornee(128 * l, 104 * l, 92 * l);
          continue;
        }
        // Couches de roche de plus en plus sombres vers le haut de la paroi
        const float couche = t + 5 * bruit(x * 0.1f, y * 0.1f);
        const float l = (0.78f + 0.26f * jour - 0.007f * t) * ((int)(couche / 5) & 1 ? 0.84f : 1) + grain;
        *p = t < 1.5f ? rgb565(38, 22, 20) : teinteBornee(138 * l, 78 * l, 56 * l);
        continue;
      }
      // Sable ocre, plaques plus sombres, fissures
      const float n = bruit(x * 0.045f + 7, y * 0.045f + 3), f = bruit(x * 0.09f + 31, y * 0.09f + 17);
      float l = 0.78f + 0.34f * n + grain;
      if (fabsf(f - 0.5f) < 0.022f) l *= 0.68f;
      const int ci = x / TAILLE_LAVE, cj = y / TAILLE_LAVE;
      if (!lave(ci, cj)) {  // sol brûlé au bord de la lave
        if (lave((x + 3) / TAILLE_LAVE, cj) || lave((x - 3) / TAILLE_LAVE, cj) || lave(ci, (y + 3) / TAILLE_LAVE) || lave(ci, (y - 3) / TAILLE_LAVE)) l *= 0.48f;
        else if (lave((x + 7) / TAILLE_LAVE, cj) || lave((x - 7) / TAILLE_LAVE, cj) || lave(ci, (y + 7) / TAILLE_LAVE) || lave(ci, (y - 7) / TAILLE_LAVE)) l *= 0.74f;
      }
      if (jour < 0 && rebord - d < 9) l *= 1 + 0.45f * jour;  // ombre au pied de la paroi
      *p = h % 251 == 0 ? rgb565(96, 58, 40) : teinteBornee(202 * l, 132 * l, 74 * l);
      for (const auto& o : rochers_) {
        if (!o.debout) continue;
        const float u = x + 0.5f - o.x, v = y + 0.5f - o.y;
        if (fabsf(u) > o.r + 5 || fabsf(v) > o.r + 5) continue;
        const float r = o.r * (0.94f + 0.12f * bruit(u * 0.5f + 60, v * 0.5f + 60)), q = hypotf(u, v);
        if (q < r) {
          const float e = 0.86f - 0.42f * (u + v) / o.r * 0.7071f + grain;
          *p = q > r - 1 ? rgb565(44, 28, 26) : fabsf(bruit(u * 0.3f + 9, v * 0.3f + 9) - 0.5f) < 0.03f ? rgb565(70, 48, 44) : teinteBornee(132 * e, 100 * e, 88 * e);
        } else if (hypotf(u - 2.5f, v - 2.5f) < r) *p = *p >> 1 & 0x7BEF;  // son ombre
      }
    }
  }
}

void Cratere::cadrer(float x, float y, int L, int H, int32_t& ox, int32_t& oy) {
  ox = (int32_t)floorf(x) - L / 2;
  oy = (int32_t)floorf(y) - H / 2;
  ox = ox < 0 ? 0 : ox > COTE_CRATERE - L ? COTE_CRATERE - L : ox;
  oy = oy < 0 ? 0 : oy > COTE_CRATERE - H ? COTE_CRATERE - H : oy;
}

void Cratere::copier(uint16_t* image, int L, int H, int32_t ox, int32_t oy) const {
  for (int y = 0; y < H; y++) memcpy(image + y * L, pixels_ + (oy + y) * COTE_CRATERE + ox, L * sizeof(uint16_t));
}

void Cratere::marquer(float x, float y) {
  const int i = (int)floorf(x), j = (int)floorf(y);
  if (i < 0 || j < 0 || i >= COTE_CRATERE || j >= COTE_CRATERE) return;
  uint16_t& p = pixels_[j * COTE_CRATERE + i];
  if ((p >> 11) > 17) p = (uint16_t)(p - (p >> 2 & 0x39E7));  // un quart plus sombre, pas deux fois
}

void Cratere::noircir(float x, float y, int r) {
  const int cx = (int)floorf(x), cy = (int)floorf(y);
  for (int j = cy - r < 0 ? 0 : cy - r; j <= cy + r && j < COTE_CRATERE; j++)
    for (int i = cx - r < 0 ? 0 : cx - r; i <= cx + r && i < COTE_CRATERE; i++)
      pixelroad::noircirPixel(pixels_[j * COTE_CRATERE + i], i, j, i - cx, j - cy, r);
}

void assombrir(uint16_t* p, int n, float part) {
  const uint32_t f = (uint32_t)(32 * fmaxf(0, fminf(1, part)));
  if (f >= 32) return;
  for (const uint16_t* fin = p + n; p < fin; p++) {
    const uint32_t c = *p;
    *p = (uint16_t)(((c & 0xF81F) * f >> 5 & 0xF81F) | ((c & 0x07E0) * f >> 5 & 0x07E0));
  }
}

}  // namespace aventure
