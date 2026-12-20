// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "dessin_armes.h"

#include <cmath>

namespace arenecombat {

namespace {
constexpr uint16_t JAUNE = 0xFE85, BLANC = 0xFFFF, ORANGE = 0xFC40, ROUGE = 0xF904, SOMBRE = 0x2104, GRIS = 0x8410;
}

void remplirRect(uint16_t* image, int largeur, int hauteur, int x, int y, int l, int h, uint16_t couleur) {
  for (int j = y < 0 ? 0 : y; j < y + h && j < hauteur; j++)
    for (int i = x < 0 ? 0 : x; i < x + l && i < largeur; i++) image[j * largeur + i] = couleur;
}

void dessinerMine(uint16_t* image, int largeur, int hauteur, int cx, int cy, float age, bool armee, uint16_t vif,
                  uint16_t sombre) {
  const int x = cx - 2, y = cy - 2;
  remplirRect(image, largeur, hauteur, x + 1, y, 3, 5, SOMBRE);  // disque de 5 px
  remplirRect(image, largeur, hauteur, x, y + 1, 5, 3, SOMBRE);
  const bool allume = (int)(age * 4) % 2 == 0;
  remplirRect(image, largeur, hauteur, x + 1, y + 1, 3, 3, !armee ? GRIS : allume ? vif : sombre);
}

void dessinerObus(uint16_t* image, int largeur, int hauteur, int cx, int cy, int tx, int ty, uint16_t couleur) {
  remplirRect(image, largeur, hauteur, tx, ty, 1, 1, ORANGE);
  const int x = cx - 1, y = cy - 1;
  remplirRect(image, largeur, hauteur, x - 1, y - 1, 4, 4, 0);
  remplirRect(image, largeur, hauteur, x, y, 2, 2, couleur);
}

void dessinerExplosion(uint16_t* image, int largeur, int hauteur, int cx, int cy, float t) {
  const float r = 2 + 6 * sqrtf(t), creux = t > 0.5f ? r * (t - 0.5f) * 1.8f : 0;
  for (int dy = -8; dy <= 8; dy++)
    for (int dx = -8; dx <= 8; dx++) {
      const float d2 = (float)(dx * dx + dy * dy);
      if (d2 > r * r || d2 < creux * creux) continue;
      const uint16_t couleur = d2 < r * r * 0.2f ? BLANC : d2 < r * r * 0.55f ? JAUNE : t < 0.6f ? ORANGE : ROUGE;
      remplirRect(image, largeur, hauteur, cx + dx, cy + dy, 1, 1, couleur);
    }
}

}  // namespace arenecombat
