// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_base.h"

#include <cmath>

#include "dessin_voiture.h"
#include "tuiles.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr float PARVIS = 34, PARVIS_DEMI_L = 24;  // px libres devant l'entrée : le tank en sort sans passage étroit
constexpr float RECHERCHE = 1100;  // px autour du départ : une ville ou une forêt entière peut n'avoir aucune place

// Rectangle [x0, x1] x [y0, y1] sans eau. Murs : ni route ni bâtiment (le château recouvre les petits objets) ;
// parvis : aucun objet bloquant, les routes sont bienvenues
bool degage(const Monde& m, float x0, float y0, float x1, float y1, bool parvis) {
  for (float y = y0; y <= y1; y += 6)
    for (float x = x0; x <= x1; x += 6) {
      const Sol s = m.sol(x, y);
      if (s == Sol::EAU || s == Sol::PONT || (!parvis && estRoute(s))) return false;
    }
  Objet o[MAX_OBJETS];
  for (int32_t j = (int32_t)floorf(y0 / CASE); j <= (int32_t)floorf(y1 / CASE); j++)
    for (int32_t i = (int32_t)floorf(x0 / CASE); i <= (int32_t)floorf(x1 / CASE); i++) {
      const int n = m.objets(i, j, o);
      for (int k = 0; k < n; k++) {
        const bool batiment = o[k].type == TypeObjet::MAISON || o[k].type == TypeObjet::FERME || o[k].type == TypeObjet::IMMEUBLE;
        if (parvis ? !o[k].bloquant : !batiment) continue;
        if (o[k].x + o[k].demiL > x0 && o[k].x - o[k].demiL < x1 && o[k].y + o[k].demiH > y0 && o[k].y - o[k].demiH < y1)
          return false;
      }
    }
  return true;
}
}  // namespace

bool placerBase(const Monde& monde, Base& b) {
  const Depart d = monde.depart();
  auto fixer = [&b](float x, float y) {
    b.x = x;
    b.y = y;
    b.dx = x;
    b.dy = y + BASE_DEMI_H + 11;
  };
  for (float r = 32; r <= RECHERCHE; r += 16) {
    const int n = 8 + (int)(r / 16);
    for (int k = 0; k < n; k++) {
      const float a = k * 6.2831853f / n, x = floorf(d.x + r * sinf(a)), y = floorf(d.y - r * cosf(a));
      if (!degage(monde, x - BASE_DEMI_L - 3, y - BASE_DEMI_H - 8, x + BASE_DEMI_L + 3, y + BASE_DEMI_H, false)) continue;
      if (!degage(monde, x - PARVIS_DEMI_L, y + BASE_DEMI_H, x + PARVIS_DEMI_L, y + BASE_DEMI_H + PARVIS, true)) continue;
      fixer(x, y);
      return true;
    }
  }
  fixer(d.x, d.y - BASE_DEMI_H - 11);
  return false;
}

// Dessin de 44 x 38 px : (u, v) = (0, 0) en haut à gauche ; murs de v = 2 à 36
void dessinerBase(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Base& b, const uint8_t* joueur,
                  const uint16_t cristaux[6], float temps, bool attendu) {
  const int x0 = (int)floorf(b.x) - 22 - ox, y0 = (int)floorf(b.y) - 19 - oy;
  if (x0 > L + 4 || y0 > H + 8 || x0 < -52 || y0 < -64) return;
  auto poser = [&](int u, int v, uint16_t c) {
    const int x = x0 + u, y = y0 + v;
    if (x >= 0 && x < L && y >= 0 && y < H) image[y * L + x] = c;
  };
  constexpr uint16_t PIERRE = rgb565(168, 162, 150), CLAIRE = rgb565(204, 198, 184), SOMBRE = rgb565(118, 112, 104),
                     JOINT = rgb565(92, 88, 82), COUR = rgb565(96, 88, 74), CONTOUR = rgb565(28, 26, 26),
                     BOIS = rgb565(110, 66, 30), BOIS_SOMBRE = rgb565(66, 38, 18), DALLE = rgb565(190, 180, 150),
                     DALLE_SOMBRE = rgb565(158, 148, 120), OR = rgb565(255, 220, 80);
  // Parvis dallé
  const bool allume = attendu && (int)(temps * 5) % 2;
  for (int v = 37; v < 58; v++)
    for (int u = 9; u < 35; u++) {
      const float ex = (u - 21.5f) / 12.5f, ey = (v - 47) / 10.5f, d = ex * ex + ey * ey;
      if (d > 1) continue;
      poser(u, v, d > 0.72f ? (allume ? OR : DALLE_SOMBRE) : (u / 4 + v / 4) % 2 ? DALLE : DALLE_SOMBRE);
    }
  // Ombre portée, vers le bas à droite comme le décor
  for (int v = 8; v < 40; v++)
    for (int u = 43; u < 48; u++) {
      const int x = x0 + u, y = y0 + v;
      if (x >= 0 && x < L && y >= 0 && y < H) image[y * L + x] = (image[y * L + x] >> 1) & 0x7BEF;
    }
  // Remparts et cour
  for (int v = 2; v < 37; v++)
    for (int u = 2; u < 42; u++) {
      uint16_t c;
      if (v >= 27) {  // façade
        c = v == 27 ? CLAIRE : (v - 28) % 3 == 2 ? JOINT : (u + ((v - 28) / 3 % 2) * 3) % 6 == 0 ? JOINT : SOMBRE;
        if (v == 36) c = CONTOUR;
        const int porte = u - 22 < 0 ? 21 - u : u - 22;  // porte en arc, centrée
        if (porte < 5 && v >= (porte < 2 ? 28 : porte < 4 ? 29 : 31)) c = porte == 4 || v == 28 ? CONTOUR : u % 3 ? BOIS : BOIS_SOMBRE;
      } else if (u < 7 || u >= 37 || v < 7 || v >= 22) {  // chemin de ronde, créneaux au bord
        const bool bord = u == 2 || u == 41 || v == 2;
        c = bord || ((v == 25 || v == 26) && (u / 2) % 2) ? ((u + v) / 2 % 2 ? CLAIRE : JOINT) : PIERRE;
        if (u == 6 || u == 37 || v == 6 || v == 22) c = SOMBRE;
      } else {
        c = COUR;
      }
      poser(u, v, c);
    }
  // Emplacements des cristaux dans la cour : 2 rangées de 3
  for (int k = 0; k < 6; k++) {
    const int cx = 13 + (k % 3) * 9, cy = 11 + (k / 3) * 7;
    const uint16_t c = cristaux[k];
    const bool eclat = c && (int)(temps * 3 + k * 1.7f) % 6 == 0;
    for (int v = -3; v <= 3; v++)
      for (int u = -3; u <= 3; u++) {
        const int d = (u < 0 ? -u : u) + (v < 0 ? -v : v);
        if (d > 3) continue;
        poser(cx + u, cy + v, d == 3 ? CONTOUR : !c ? rgb565(56, 52, 46) : eclat && d == 0 ? 0xFFFF : u + v < -1 ? 0xFFFF : c);
      }
  }
  // Tours d'angle : fût pour les deux de devant, puis toit rond à la couleur du joueur
  for (int t = 0; t < 4; t++) {
    const int cx = t % 2 ? 38 : 5, cy = t < 2 ? 5 : 26;
    if (t >= 2)
      for (int v = cy; v < 38; v++)
        for (int u = -5; u <= 5; u++) poser(cx + u, v, u == -5 || u == 5 || v == 37 ? CONTOUR : u < -1 ? CLAIRE : u < 2 ? PIERRE : SOMBRE);
    for (int v = -5; v <= 5; v++)
      for (int u = -5; u <= 5; u++) {
        const int d = u * u + v * v;
        if (d > 29) continue;
        poser(cx + u, cy + v, d > 20 ? CONTOUR : d < 2 ? 0xFFFF : u + v < 0 ? teinte(joueur, 1, 0.25f) : teinte(joueur, 0.6f));
      }
  }
  // Drapeau qui ondule, au fond de la cour
  for (int v = -9; v < 5; v++) poser(21, v, v == -9 ? OR : CONTOUR);
  for (int u = 0; u < 9; u++) {
    const int onde = (int)lroundf(sinf(temps * 6 - u * 0.8f));
    for (int v = 0; v < 5; v++) poser(22 + u, -8 + v + (u > 1 ? onde : 0), v == 0 || u > 6 ? teinte(joueur, 0.65f) : teinte(joueur));
  }
}

}  // namespace aventure
