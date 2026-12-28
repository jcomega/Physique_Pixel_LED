// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_montagne.h"

#include <cmath>
#include <cstdlib>
#include <initializer_list>

#include "aventure_decor.h"
#include "tuiles.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr float SOMMET_DEMI_L = 13;
constexpr int MX = MONTAGNE_IMAGE_L / 2, MY = MONTAGNE_IMAGE_H - 1;  // le seuil dans l'image préparée
// Pixels animés de l'image préparée : rouge au maximum, vert nul, un numéro dans le bleu (jamais une couleur de roche)
constexpr uint16_t REPERE = 0xF800, VIDE = REPERE | 31, GROTTE = REPERE | 30;  // 0 à 15 : lave
constexpr bool estRepere(uint16_t c) { return (c & 0xFFE0) == REPERE; }

float demiLargeur(float dy) {
  const float t = (dy + MONTAGNE_H) / MONTAGNE_H;
  return SOMMET_DEMI_L + (MONTAGNE_DEMI_L - SOMMET_DEMI_L) * t * sqrtf(sqrtf(t));  // t puissance 1,25
}

uint16_t teinte(float r, float v, float b) {
  const auto borne = [](float c) { return (uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c); };
  return rgb565(borne(r), borne(v), borne(b));
}
uint32_t melange(int x, int y) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
  h = (h ^ h >> 13) * 1274126177u;
  return h ^ h >> 16;
}
float bruit(float x, float y) {  // 0 à 1, une maille d'un px
  const int i = (int)floorf(x), j = (int)floorf(y);
  float u = x - i, v = y - j;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  const auto n = [](int a, int b) { return (melange(a, b) & 1023) / 1023.0f; };
  return (n(i, j) * (1 - u) + n(i + 1, j) * u) * (1 - v) + (n(i, j + 1) * (1 - u) + n(i + 1, j + 1) * u) * v;
}

// Bords irréguliers : ondule(dx, 0) + ondule(dy, 1)
float ondule(float v, int axe) { return 2.5f * sinf(axe ? v * 0.11f : v * 0.09f + 1); }
// demi : demi-largeur de la montagne à cette hauteur (0 : pas de montagne)
SolIle solIle(float dx, float dy, float onde, float demi) {
  if (fabsf(dx) < PONT_DEMI_L && dy >= PONT_DEBUT && dy < PONT_FIN) return SolIle::PONT;
  const float r = ILE_RAYON + onde;
  if (dx * dx + dy * dy > r * r) return SolIle::DEHORS;
  const float u = dx / (78 + onde), v = (dy - 26) / (46 + onde);
  return u * u + v * v < 1 || fabsf(dx) < demi ? SolIle::TERRE : SolIle::EAU;
}
float demiRive(float dy) {  // la montagne et 5 px de rive
  if (dy > 0 || dy < -MONTAGNE_H - 5) return 0;
  return demiLargeur(dy < -MONTAGNE_H ? -MONTAGNE_H : dy) + 5;
}
}  // namespace

SolIle solIle(float dx, float dy) {
  if (fabsf(dx) >= ILE_COTE / 2 || fabsf(dy) >= ILE_COTE / 2) return SolIle::DEHORS;
  return solIle(dx, dy, ondule(dx, 0) + ondule(dy, 1), demiRive(dy));
}

bool surMontagne(float dx, float dy, bool ouverte) {
  if (dy >= 0 || dy < -MONTAGNE_H || fabsf(dx) >= MONTAGNE_DEMI_L) return false;
  if (ouverte && fabsf(dx) < GROTTE_DEMI_L && dy > -GROTTE_FOND) return false;
  return fabsf(dx) < demiLargeur(dy);
}

bool toucheMontagne(float dx, float dy, float r, bool ouverte) {
  if (dy >= r || dy < -MONTAGNE_H - r || fabsf(dx) >= MONTAGNE_DEMI_L + r) return false;
  const float d = r * 0.7071f;
  return surMontagne(dx, dy, ouverte) || surMontagne(dx + r, dy, ouverte) || surMontagne(dx - r, dy, ouverte) ||
         surMontagne(dx, dy + r, ouverte) || surMontagne(dx, dy - r, ouverte) || surMontagne(dx + d, dy + d, ouverte) ||
         surMontagne(dx - d, dy + d, ouverte) || surMontagne(dx + d, dy - d, ouverte) || surMontagne(dx - d, dy - d, ouverte);
}

bool placeIle(const Monde& monde, float x, float y) {
  constexpr int COTE = 14, HAUT = 104, BAS = 134;
  for (int dy = HAUT; dy <= BAS; dy += 2)
    for (int dx = -COTE; dx <= COTE; dx += 2) {
      if (solIle(dx, dy) != SolIle::DEHORS) continue;
      const Sol s = monde.sol(x + dx, y + dy);
      if (s == Sol::EAU || s == Sol::GLACE || s == Sol::PONT) return false;
    }
  Objet o[MAX_OBJETS];
  const auto caseMonde = [](float v) { return (int32_t)floorf(v / CASE); };
  for (int32_t j = caseMonde(y + HAUT); j <= caseMonde(y + BAS); j++)
    for (int32_t i = caseMonde(x - COTE); i <= caseMonde(x + COTE); i++) {
      const int n = monde.objets(i, j, o);
      for (int k = 0; k < n; k++) {
        const float dy = o[k].y - y, h = o[k].rond ? o[k].demiL : o[k].demiH;
        if (o[k].bloquant && !Decor::ecrasable(o[k].type) && fabsf(o[k].x - x) - o[k].demiL < COTE && dy + h > HAUT && dy - h < BAS)
          return false;
      }
    }
  return true;
}

// ---------- Dessin ----------
void preparerMontagne(uint16_t* p) {
  const auto poser = [p](int dx, int dy, uint16_t c) {
    const int x = MX + dx, y = MY + dy;
    if (x >= 0 && y >= 0 && x < MONTAGNE_IMAGE_L && y < MONTAGNE_IMAGE_H) p[y * MONTAGNE_IMAGE_L + x] = c;
  };
  for (int k = 0; k < MONTAGNE_IMAGE_L * MONTAGNE_IMAGE_H; k++) p[k] = VIDE;
  // Roche : crêtes qui descendent du sommet, éclairée par la gauche
  for (int dy = -(int)MONTAGNE_CRATERE; dy < 0; dy++) {
    const float t = (dy + MONTAGNE_H) / MONTAGNE_H, l = demiLargeur(dy);
    for (int dx = -MX; dx <= MX; dx++) {
      const float bord = l + 4 * (bruit(dy * 0.18f + (dx > 0 ? 40 : 0), 3) - 0.5f);
      if (abs(dx) > bord) continue;
      const float s = dx / bord, r = bruit(dx / (6 + 10 * t) + 20, dy * 0.05f + 9);
      float lum = 0.66f - 0.32f * s + 0.2f * sinf(s * 9 + r * 7) + ((int)(melange(dx, dy) % 7) - 3) * 0.012f;
      lum *= 0.8f + 0.3f * (1 - t);
      poser(dx, dy, abs(dx) > bord - 1 ? rgb565(36, 26, 28) : teinte(126 * lum, 95 * lum, 90 * lum));
    }
  }
  // Cratère
  for (int v = -6; v <= 6; v++)
    for (int u = -14; u <= 14; u++) {
      const float d = u * u / 196.0f + v * v / 36.0f;
      if (d <= 1)
        poser(u, v - (int)MONTAGNE_CRATERE,
              d > 0.72f ? rgb565(66, 40, 38) : (uint16_t)(REPERE | (int)(31 * bruit(u * 0.25f + 50, v * 0.3f + 9)) % 16));
    }
  // Coulées
  constexpr struct {
    float x, pente;
    int fin, demi;
  } COULEES[3] = {{-9, -0.45f, -11, 2}, {10, 0.45f, -19, 2}, {-1, 0.05f, -41, 1}};
  for (int k = 0; k < 3; k++) {
    float x = COULEES[k].x;
    for (int dy = -57; dy < COULEES[k].fin; dy++) {
      x += COULEES[k].pente + 0.5f * (bruit(dy * 0.2f + 30, k * 9) - 0.5f);
      const int w = COULEES[k].demi;
      for (int i = -w; i <= w; i++)
        poser((int)floorf(x) + i, dy,
              abs(i) == w ? rgb565(170, 35, 10) : (uint16_t)(REPERE | ((dy + 64 + (int)(5 * bruit(x + i, dy * 0.3f))) & 15)));
    }
  }
  // Grotte : arche de pierres
  for (int dy = -28; dy < 0; dy++)
    for (int dx = -17; dx <= 17; dx++) {
      const bool arc = dy < -12;
      const float d = arc ? hypotf(dx, dy + 12) : abs(dx);
      if (d > 16.5f) continue;
      if (d <= GROTTE_DEMI_L) {
        poser(dx, dy, GROTTE);
        continue;
      }
      const float a = (atan2f(dy + 12, dx) + 3.15f) * 3.4f;
      const bool joint = d > 15.5f || (arc ? fabsf(remainderf(a, 1)) < 0.09f : (dy + 60) % 6 == 0);
      const int pierre = arc ? (int)floorf(a) : (dy + 60) / 6;
      poser(dx, dy, joint ? rgb565(40, 32, 34) : pierre & 1 ? rgb565(158, 140, 126) : rgb565(134, 118, 108));
    }
  for (int cote : {-21, 20})  // manches des torches
    for (int dy = -13; dy < -3; dy++) {
      poser(cote, dy, rgb565(96, 60, 34));
      poser(cote + 1, dy, rgb565(70, 42, 24));
    }
}

void dessinerMontagne(uint16_t* image, int L, int H, int x, int y, const uint16_t* pixels, float temps, bool ouverte,
                      bool eteint, const Obscurite& nuit) {
  if (x < -MX - 20 || y < 0 || x > L + MX || y > H + MONTAGNE_IMAGE_H + 40) return;
  uint16_t lave[16];
  for (int k = 0; k < 16; k++) {  // la lumière descend le long des coulées
    const float v = 0.5f + 0.5f * sinf(k * 0.3926991f - temps * 3);
    lave[k] = eteint ? nuit.vu(teinte(74 + 14 * v, 70 + 12 * v, 74 + 12 * v)) : teinte(220 + 35 * v, 50 + 165 * v * v, 10 + 70 * v * v * v);
  }
  const float bat = 0.5f + 0.5f * sinf(temps * 4);
  for (int py = 0; py < MONTAGNE_IMAGE_H; py++) {
    const int iy = y - MY + py, dy = py - MY;
    if (iy < 0 || iy >= H) continue;
    const uint16_t* source = pixels + py * MONTAGNE_IMAGE_L;
    for (int px = 0; px < MONTAGNE_IMAGE_L; px++) {
      const int ix = x - MX + px, dx = px - MX;
      if (ix < 0 || ix >= L || source[px] == VIDE) continue;
      uint16_t c = source[px];
      if (!estRepere(c)) c = nuit.vu(c);
      else if (c != GROTTE) c = lave[c & 15];
      else if (!ouverte && ((dx + 60) % 5 == 0 || (dy + 63) % 9 == 0)) c = nuit.vu(rgb565(120, 122, 132));  // la grille
      else if (ouverte && !eteint) {  // une lueur monte du fond
        const float g = fmaxf(0, 1 + dy / 24.0f) * (0.75f + 0.25f * bat);
        c = teinte(30 + 225 * g, 12 + 110 * g, 10);
      } else c = teinte(14, 8, 10);
      image[iy * L + ix] = c;
    }
  }
  if (eteint) return;
  for (int cote : {-20, 21}) {  // flammes des torches
    const float vacille = sinf(temps * 11 + cote);
    for (int v = -4; v <= 2; v++)
      for (int u = -2; u <= 2; u++) {
        const int ix = x + cote + u, iy = y - 15 + v;
        const float d = u * u + (v < 0 ? v * v * (0.35f + 0.1f * vacille) : v * v);
        if (d > 5 || ix < 0 || iy < 0 || ix >= L || iy >= H) continue;
        image[iy * L + ix] = d > 2 ? rgb565(255, 120, 20) : rgb565(255, 230, 110);
      }
  }
  for (int k = 0; k < 4; k++) {  // fumée qui monte, de plus en plus claire et large
    const float t = fmodf(temps * 0.35f + k * 0.25f, 1);
    const int fx = x + (int)(8 * t + 2 * sinf(temps * 2 + k)), fy = y - (int)MONTAGNE_CRATERE - 4 - (int)(30 * t), r = 2 + (int)(4 * t);
    const uint16_t c = nuit.vu(teinte(80 + 90 * t, 76 + 90 * t, 80 + 90 * t));
    for (int py = fy - r; py <= fy + r; py++)
      for (int px = fx - r; px <= fx + r; px++)
        if (px >= 0 && py >= 0 && px < L && py < H && (px - fx) * (px - fx) + (py - fy) * (py - fy) <= r * r && ((px + py) & 1))
          image[py * L + px] = c;
  }
}

void preparerIle(uint16_t* p) {
  constexpr int R = ILE_COTE / 2;
  float ondeX[ILE_COTE];
  for (int k = 0; k < ILE_COTE; k++) ondeX[k] = ondule(k - R, 0);
  for (int dy = -R; dy <= R; dy++) {
    const float ondeY = ondule(dy, 1), demi = demiRive(dy);
    for (int dx = -R; dx <= R; dx++, p++) {
      const auto sol = [&](int u, int v) {  // voisin proche
        if (abs(dx + u) > R || abs(dy + v) > R) return SolIle::DEHORS;
        return solIle(dx + u, dy + v, ondeX[dx + u + R] + (v ? ondule(dy + v, 1) : ondeY), v ? demiRive(dy + v) : demi);
      };
      const uint32_t h = melange(dx, dy);
      const SolIle s = sol(0, 0);
      if (s == SolIle::DEHORS) {  // rive de sable et de cendre, de plus en plus clairsemée
        const float loin = sqrtf((float)(dx * dx + dy * dy)) - ILE_RAYON - ondeX[dx + R] - ondeY;
        const bool grain = loin < 2 || (loin < 10 && (float)(h & 255) > 255 * (loin - 2) / 8);
        *p = !grain ? VIDE : h & 256 ? rgb565(112, 98, 84) : rgb565(150, 130, 100);
      } else if (s == SolIle::PONT) {  // planches en travers, garde-corps
        const int a = abs(dx);
        const float usure = 0.88f + 0.24f * ((h >> 4 & 15) / 15.0f);
        *p = a >= 10 ? rgb565(52, 32, 18) : a == 9 ? rgb565(186, 134, 78) : (dy + R) % 4 == 3 ? rgb565(84, 54, 30)
                                                                          : teinte(148 * usure, 102 * usure, 58 * usure);
      } else if (s == SolIle::EAU) {
        const bool ecume = sol(2, 0) == SolIle::TERRE || sol(-2, 0) == SolIle::TERRE || sol(0, 2) == SolIle::TERRE || sol(0, -2) == SolIle::TERRE;
        const int vague = (int)floorf((dx + 2 * dy) / 7.0f + 3 * bruit(dx * 0.07f + 90, dy * 0.07f + 90));
        *p = ecume && h % 3 ? rgb565(150, 200, 214) : (uint16_t)(EAU_REPERE + (vague & 3));
      } else {  // sol volcanique : cendre sombre, quelques braises, rive plus claire
        const bool rive = sol(2, 0) == SolIle::EAU || sol(-2, 0) == SolIle::EAU || sol(0, 2) == SolIle::EAU || sol(0, -2) == SolIle::EAU;
        const float l = 0.72f + 0.42f * bruit(dx * 0.09f + 40, dy * 0.09f + 40) + ((int)(h % 9) - 4) * 0.018f;
        *p = rive ? teinte(134 * l, 114 * l, 92 * l) : h % 211 == 0 ? rgb565(214, 84, 24) : h % 37 == 0 ? rgb565(48, 40, 42) : teinte(98 * l, 82 * l, 78 * l);
      }
    }
  }
}

void dessinerIle(uint16_t* image, int L, int H, int x, int y, const uint16_t* pixels, const uint16_t eau[4]) {
  constexpr int R = ILE_COTE / 2;
  const int g = x - R > 0 ? x - R : 0, d = x + R + 1 < L ? x + R + 1 : L;
  for (int iy = y - R > 0 ? y - R : 0; iy <= y + R && iy < H; iy++) {
    const uint16_t* source = pixels + (iy - y + R) * ILE_COTE - (x - R);
    uint16_t* ligne = image + iy * L;
    for (int ix = g; ix < d; ix++) {
      const uint16_t c = source[ix];
      if (c != VIDE) ligne[ix] = estEau(c) ? eau[c & 3] : c;
    }
  }
}

}  // namespace aventure
