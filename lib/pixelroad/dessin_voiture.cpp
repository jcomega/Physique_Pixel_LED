// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "dessin_voiture.h"

#include <cmath>
#include <initializer_list>

#include "tuiles.h"

namespace pixelroad {

uint16_t teinte(const uint8_t* c, float facteur, float blanc) {
  auto canal = [&](uint8_t v) { return (uint8_t)((v * facteur) * (1 - blanc) + 255 * blanc); };
  return rgb565(canal(c[0]), canal(c[1]), canal(c[2]));
}

void dessinerVoiture(uint16_t* image, int L, int H, float cx, float cy, float angle, float e, const uint8_t* couleur,
                     const uint8_t* toitCouleur, bool nuit) {
  constexpr float CONTOUR = 0.8f, OMBRE = 1.5f;
  const float DEMI_L = 6 * e, DEMI_LARG = 3 * e;
  const float fx = sinf(angle), fy = -cosf(angle);  // vers l'avant
  const float rx = cosf(angle), ry = sinf(angle);   // vers la droite
  const float f = nuit ? 0.6f : 1;
  const uint16_t carrosserie = teinte(couleur, 0.9f * f), cote = teinte(couleur, 0.55f * f),
                 toit = toitCouleur ? teinte(toitCouleur, 0.9f * f) : teinte(couleur, f, 0.3f * f);
  const uint16_t vitre = nuit ? rgb565(60, 84, 110) : rgb565(150, 210, 255),
                 reflet = nuit ? rgb565(90, 110, 130) : rgb565(220, 240, 255),
                 lunette = nuit ? rgb565(44, 68, 90) : rgb565(110, 170, 225), phare = rgb565(255, 250, 200),
                 feu = nuit ? rgb565(255, 40, 40) : rgb565(200, 20, 20), contour = rgb565(20, 20, 28);
  const int x0 = (int)floorf(cx - DEMI_L - CONTOUR), x1 = (int)ceilf(cx + DEMI_L + CONTOUR + OMBRE);
  const int y0 = (int)floorf(cy - DEMI_L - CONTOUR), y1 = (int)ceilf(cy + DEMI_L + CONTOUR + OMBRE);
  // Ombre : le sol assombri sous la voiture décalée
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const float dx = px + 0.5f - cx - OMBRE, dy = py + 0.5f - cy - OMBRE;
      const float u = dx * fx + dy * fy, s = dx * rx + dy * ry;
      if (fabsf(u) > DEMI_L + 0.3f || fabsf(s) > DEMI_LARG + 0.3f) continue;
      const uint16_t c = image[py * L + px];  // r, g, b x 0,45
      image[py * L + px] = (uint16_t)(((((c >> 11) & 31) * 29 / 64) << 11) | ((((c >> 5) & 63) * 29 / 64) << 5) |
                                      ((c & 31) * 29 / 64));
    }
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
      const float u = dx * fx + dy * fy, s = dx * rx + dy * ry;  // u : avant/arrière, s : côté (> 0 à droite)
      if (fabsf(u) > DEMI_L + CONTOUR || fabsf(s) > DEMI_LARG + CONTOUR) continue;
      uint16_t c;
      if (fabsf(u) > DEMI_L || fabsf(s) > DEMI_LARG) c = contour;
      else if (u > 5.0f * e) c = fabsf(s) > 1.4f * e ? phare : carrosserie;
      else if (u < -5.0f * e) c = fabsf(s) > 1.4f * e ? feu : cote;
      else if (u > 1.0f * e && u < 2.8f * e) c = fabsf(s) > 2.2f * e ? cote : (s < -0.5f * e ? reflet : vitre);  // pare-brise
      else if (u < -2.6f * e && u > -4.2f * e) c = fabsf(s) > 2.2f * e ? cote : lunette;  // lunette arrière
      else if (u >= -2.6f * e && u <= 1.0f * e) c = fabsf(s) > 2.0f * e ? cote : toit;
      else c = fabsf(s) > 2.2f * e ? cote : carrosserie;
      image[py * L + px] = c;
    }
}

void dessinerPatrouille(uint16_t* image, int L, int H, float cx, float cy, float angle, float temps, bool nuit) {
  static const uint8_t COULEUR_POLICE[3] = {30, 46, 120}, TOIT_POLICE[3] = {235, 235, 240};
  const bool rougeAGauche = (int)(temps * 8) & 1;
  if (nuit) {
    // Halo : la couleur allumée ajoutée au sol, plus forte près de la voiture (en entiers)
    constexpr int R = 5;
    const int px = (int)floorf(cx), py = (int)floorf(cy);
    for (int y = py - R; y <= py + R; y++)
      for (int x = px - R; x <= px + R; x++) {
        if (x < 0 || y < 0 || x >= L || y >= H) continue;
        const int d2 = (x - px) * (x - px) + (y - py) * (y - py);
        if (d2 >= R * R) continue;
        const uint32_t f = (uint32_t)(16 * (R * R - d2) / (R * R));  // jusqu'à +16 (sur 31)
        uint16_t& c = image[y * L + x];
        uint32_t r = (c >> 11) & 31, b = c & 31;
        if (rougeAGauche) r = r + f > 31 ? 31 : r + f;
        else b = b + f > 31 ? 31 : b + f;
        c = (uint16_t)((r << 11) | (c & 0x07E0) | b);
      }
  }
  dessinerVoiture(image, L, H, cx, cy, angle, 1, COULEUR_POLICE, TOIT_POLICE, nuit);
  // Gyrophare : au milieu du toit, un feu de 2 pixels (dans la longueur) de chaque côté, rouge à
  // gauche et bleu à droite ; le feu allumé très vif, l'autre sombre (il clignote)
  const float fx = sinf(angle), fy = -cosf(angle), rx = cosf(angle), ry = sinf(angle);
  const uint16_t rougeVif = rgb565(255, 90, 80), rougeEteint = rgb565(120, 0, 0);
  const uint16_t bleuVif = rgb565(110, 170, 255), bleuEteint = rgb565(0, 20, 120);
  for (int cote = -1; cote <= 1; cote += 2)
    for (float u : {-1.0f, 0.0f}) {
      const int x = (int)floorf(cx + cote * rx + u * fx), y = (int)floorf(cy + cote * ry + u * fy);
      if (x < 0 || y < 0 || x >= L || y >= H) continue;
      const bool rouge = cote < 0;
      const bool allume = rouge == rougeAGauche;
      image[y * L + x] = rouge ? (allume ? rougeVif : rougeEteint) : (allume ? bleuVif : bleuEteint);
    }
}

}  // namespace pixelroad
