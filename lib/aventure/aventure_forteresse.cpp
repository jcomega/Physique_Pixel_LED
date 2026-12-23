// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_forteresse.h"

#include <cstring>

#include "aventure_lave.h"

namespace aventure {

namespace {
constexpr int N = PARCOURS_N, T = TAILLE_LAVE;

// ' ' terrain, '~' douves, '#' rempart, 'B' bâtiment, '.' cour, '=' pont, 'P' porte ; le cristal est au milieu
struct Plan {
  const char* cases[N];
  // Rondes des gardiens, d'un bout à l'autre (cases), dans l'ordre où ils arrivent avec les cristaux gagnés
  float rondes[MAX_GARDIENS][2][2];
  // Portes des bâtiments d'où sortent les renforts ; la première : entre le cristal et le pont
  float sorties[MAX_RENFORTS][2];
};
const Plan PLANS[NB_PLANS] = {
    // Donjon : une seule entrée, à l'opposé de la porte
    {{
         "                               ",
         " ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ ",
         " ~###~~~~~~~~~~~~~~~~~~~~~###~ ",
         " ~###########################~ ",
         " ~###BBBBBB.........BBBBBB###~ ",
         " ~~#.BBBBBB.........BBBBBB.#~~ ",
         " ~~#.BBBBBB.........BBBBBB.#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#BBB....................#~~ ",
         " ~~#BBB....##.....##....BBB#~~ ",
         " ~~#BBB....#.......#....BBB#~~ ",
         " ~~#BBB....#.......#....BBB#~~ ",
         " ~~#BBB....#.......#....BBB#~~ ",
         " ~~#BBB....#.......#....BBB#~~ ",
         " ~~#.......#.......#....BBB#~~ ",
         " ~~#.......#.......#....BBB#~~ ",
         " ~~#.......#.......#....BBB#~~ ",
         " ~~#################.......#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.BBBB.............BBBB.#~~ ",
         " ~~#.BBBB.............BBBB.#~~ ",
         " ~###BBBB.###.....###.BBBB###~ ",
         " ~###########PPPPP###########~ ",
         " ~###~~~~~###=====###~~~~~###~ ",
         " ~~~~~~~~~~~~=====~~~~~~~~~~~~ ",
         "                               ",
     },
     {{{13, 8.5f}, {18, 8.5f}}, {{10.5f, 22}, {14, 22}}, {{21.5f, 12}, {21.5f, 17}}, {{17, 22}, {20.5f, 22}}, {{21, 8.5f}, {24.5f, 8.5f}}, {{8.5f, 11}, {8.5f, 16}}},
     {{22, 22}, {10, 22}, {22, 8.5f}}},
    // Serpentin : le plus long, à droite, en haut, puis la salle du cristal
    {{
         "                               ",
         " ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ ",
         " ~###~~~~~~~~~~~~~~~~~~~~~###~ ",
         " ~###########################~ ",
         " ~###BBBBB................###~ ",
         " ~~#BBBBBB.................#~~ ",
         " ~~#BBBBBB.................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#######.....#######.....#~~ ",
         " ~~#.................#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#BBB..............#.....#~~ ",
         " ~~#.................#.....#~~ ",
         " ~~###################.....#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#BBBBB.............BBBBB#~~ ",
         " ~###BBBB.###.....###.BBBB###~ ",
         " ~###########PPPPP###########~ ",
         " ~###~~~~~###=====###~~~~~###~ ",
         " ~~~~~~~~~~~~=====~~~~~~~~~~~~ ",
         "                               ",
     },
     {{{11, 8.5f}, {15, 8.5f}}, {{11, 23}, {14.5f, 23}}, {{24.5f, 13}, {24.5f, 18}}, {{17, 23}, {20.5f, 23}}, {{20, 8.5f}, {24, 8.5f}}, {{9, 14}, {9, 18}}},
     {{24, 23.5f}, {8, 23.5f}, {6.5f, 8.5f}}},
    // Village : une place au milieu, ouverte à gauche, à droite et en haut
    {{
         "                               ",
         " ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ ",
         " ~###~~~~~~~~~~~~~~~~~~~~~###~ ",
         " ~###########################~ ",
         " ~###.....................###~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#....BBBB.......BBBB....#~~ ",
         " ~~#....BBBB.......BBBB....#~~ ",
         " ~~#....BBBB.......BBBB....#~~ ",
         " ~~#....BBBB.......BBBB....#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#....BBBBBB###BBBBBB....#~~ ",
         " ~~#....BBBBBB###BBBBBB....#~~ ",
         " ~~#....BBBBBB###BBBBBB....#~~ ",
         " ~~#....BBBBBB###BBBBBB....#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~~#.......................#~~ ",
         " ~###.....###.....###.....###~ ",
         " ~###########PPPPP###########~ ",
         " ~###~~~~~###=====###~~~~~###~ ",
         " ~~~~~~~~~~~~=====~~~~~~~~~~~~ ",
         "                               ",
     },
     {{{6, 13}, {6, 17}}, {{11, 24.5f}, {14.5f, 24.5f}}, {{25, 13}, {25, 17}}, {{16.5f, 24.5f}, {20, 24.5f}}, {{13.5f, 9.5f}, {17.5f, 9.5f}}, {{13, 6}, {18, 6}}},
     {{25, 21}, {6, 21}, {15.5f, 6}}},
};
// Toits ronds des tours (case du centre, porte en bas) : les quatre angles et les deux de la porte, qui tirent
// (Parcours::tours). Les mêmes pour tous les plans, comme la porte et le pont
const float TOURS[6][2] = {{3.5f, 3.5f}, {27.5f, 3.5f}, {3.5f, 27.5f}, {27.5f, 27.5f}, {11.5f, 27.5f}, {19.5f, 27.5f}};
// Tourné comme le plan : (a, b) -> (N - b, a)
void tourner(int quart, float& u, float& v) {
  for (int k = 0; k < quart; k++) {
    const float a = u;
    u = N - v;
    v = a;
  }
}

constexpr uint16_t rgb(int r, int v, int b) { return (uint16_t)((r >> 3) << 11 | (v >> 2) << 5 | b >> 3); }
constexpr uint16_t CONTOUR = rgb(30, 28, 28), FOSSE = rgb(44, 26, 20), BOIS = rgb(150, 98, 48),
                   BOIS_SOMBRE = rgb(88, 54, 26), CLOU = rgb(210, 204, 190);

// Pierre, cour et toits de chaque région (ordre de pixelroad::Region). La cour reste assez sombre pour voir les tanks
struct Teintes {
  uint8_t pierre[3], cour[3], toit[3];
};
const Teintes TEINTES[] = {{{168, 162, 150}, {128, 118, 100}, {176, 72, 44}},   // campagne : pierre et tuiles
                           {{122, 140, 108}, {92, 100, 72}, {52, 104, 52}},     // forêt : pierre moussue
                           {{150, 146, 160}, {98, 98, 108}, {78, 74, 128}},     // ville : béton et ardoise
                           {{130, 156, 178}, {92, 112, 124}, {40, 100, 176}},   // lacs : pierre bleue
                           {{214, 178, 112}, {160, 124, 76}, {196, 120, 40}},   // désert : grès
                           {{196, 214, 230}, {136, 152, 172}, {236, 244, 252}}};  // neige : glace et toits blancs
uint16_t nuance(const uint8_t* c, float k) {
  const auto n = [k](uint8_t v) { return v * k > 255 ? 255 : (int)(v * k); };
  return rgb(n(c[0]), n(c[1]), n(c[2]));
}

// Case (i, j) du plan tourné -> case du plan d'origine
void origine(int quart, int i, int j, int& a, int& b) {
  a = i;
  b = j;
  for (int k = 0; k < quart; k++) {
    const int t = a;
    a = b;
    b = N - 1 - t;
  }
}
}  // namespace

void poserPlan(int plan, int quart, int region, Parcours& p) {
  const Plan& modele = PLANS[plan];
  p.forteresse = true;
  p.plan = (uint8_t)plan;
  p.region = (uint8_t)region;
  p.quart = (uint8_t)quart;
  memset(p.murs, 0, sizeof(p.murs));
  memset(p.pierre, 0, sizeof(p.pierre));
  memset(p.bati, 0, sizeof(p.bati));
  memset(p.pont, 0, sizeof(p.pont));
  memset(p.porte, 0, sizeof(p.porte));
  memset(p.couloir, 0, sizeof(p.couloir));
  for (int k = 0; k < MAX_TOURS; k++) {
    float u = TOURS[4 + k][0], v = TOURS[4 + k][1];
    tourner(quart, u, v);
    p.tours[k] = {(p.i0 + u) * T, (p.j0 + v) * T};
  }
  for (int g = 0; g < MAX_GARDIENS; g++)
    for (int e = 0; e < 2; e++) {
      float u = modele.rondes[g][e][0], v = modele.rondes[g][e][1];
      tourner(quart, u, v);
      p.postes[g][e] = {(p.i0 + u) * T, (p.j0 + v) * T};
    }
  for (int k = 0; k < MAX_RENFORTS; k++) {
    float u = modele.sorties[k][0], v = modele.sorties[k][1];
    tourner(quart, u, v);
    p.sorties[k] = {(p.i0 + u) * T, (p.j0 + v) * T};
  }
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      int a, b;
      origine(quart, i, j, a, b);
      const char c = modele.cases[b][a];
      if (c == '~') p.murs[j] |= 1u << i;
      if (c == '#' || c == 'B') p.pierre[j] |= 1u << i;
      if (c == 'B') p.bati[j] |= 1u << i;
      if (c == '=') p.pont[j] |= 1u << i;
      if (c == 'P') p.porte[j] |= 1u << i;
    }
}

void dessinerForteresse(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Parcours& p) {
  if (!p.forteresse) return;
  const int x0 = (int)(p.i0 * T - ox), y0 = (int)(p.j0 * T - oy);  // coin du plan dans l'image
  if (x0 >= L || y0 >= H || x0 + N * T <= 0 || y0 + N * T <= 0) return;
  const Teintes& c0 = TEINTES[p.region];
  const uint16_t PIERRE = nuance(c0.pierre, 1), CLAIRE = nuance(c0.pierre, 1.25f), SOMBRE = nuance(c0.pierre, 0.66f),
                 JOINT = nuance(c0.pierre, 0.5f), DALLE = nuance(c0.cour, 1), DALLE_SOMBRE = nuance(c0.cour, 0.84f),
                 TUILE = nuance(c0.toit, 1), TUILE_SOMBRE = nuance(c0.toit, 0.72f), FAITE = nuance(c0.toit, 1.4f);
  const auto bit = [](const uint32_t* m, int i, int j) { return i >= 0 && j >= 0 && i < N && j < N && (m[j] >> i & 1); };
  const auto poser = [&](int x, int y, uint16_t c) {
    if (x >= 0 && x < L && y >= 0 && y < H) image[y * L + x] = c;
  };
  for (int j = 1; j < N - 1; j++) {
    const int y = y0 + j * T;
    if (y >= H || y + T <= 0) continue;
    for (int i = 1; i < N - 1; i++) {
      const int x = x0 + i * T;
      if (x >= L || x + T <= 0) continue;
      const bool pierre = bit(p.pierre, i, j), bati = bit(p.bati, i, j), pont = bit(p.pont, i, j),
                 douve = bit(p.murs, i, j);
      for (int v = 0; v < T; v++)
        for (int u = 0; u < T; u++) {
          uint16_t c;
          if (bati) {  // toit de tuiles, faîte au milieu du bâtiment, façade en bas
            const bool haut = !bit(p.bati, i, j - 1), bas = !bit(p.bati, i, j + 1), gauche = !bit(p.bati, i - 1, j),
                       droite = !bit(p.bati, i + 1, j);
            c = (v % 4 == 3 || (u + (v / 4) * 2) % 4 == 0) ? TUILE_SOMBRE : TUILE;
            if (haut && v == 1) c = FAITE;
            if (bas && v >= 4) c = v == 4 ? CONTOUR : (u == 3 || u == 4) && v >= 5 ? BOIS_SOMBRE : CLAIRE;
            if ((gauche && u == 0) || (droite && u == 7) || (haut && v == 0) || (bas && v == 7)) c = CONTOUR;
          } else if (pierre) {  // chemin de ronde à créneaux, façade vers le bas
            const bool haut = !bit(p.pierre, i, j - 1), bas = !bit(p.pierre, i, j + 1), gauche = !bit(p.pierre, i - 1, j),
                       droite = !bit(p.pierre, i + 1, j);
            c = PIERRE;
            if ((haut && v < 2) || (gauche && u < 2) || (droite && u > 5)) c = (u + v) / 2 % 2 ? CLAIRE : JOINT;
            if (bas && v >= 3) c = v == 3 ? CLAIRE : v == 7 ? CONTOUR : v == 5 || (u + (v > 5 ? 2 : 0)) % 4 == 0 ? JOINT : SOMBRE;
          } else if (pont) {  // planches, garde-corps sur les bords ; sens selon la porte
            const bool vertical = !(p.quart & 1);
            const int w = vertical ? v : u, bord = vertical ? u : v;
            c = w % 4 == 3 ? BOIS_SOMBRE : BOIS;
            const bool premier = vertical ? !bit(p.pont, i - 1, j) : !bit(p.pont, i, j - 1);
            const bool dernier = vertical ? !bit(p.pont, i + 1, j) : !bit(p.pont, i, j + 1);
            if ((premier && bord < 2) || (dernier && bord > 5)) c = CONTOUR;
          } else if (douve) {
            c = FOSSE;
          } else {  // cour dallée, ombre au pied des murs
            c = (u == 0 || v == 0) ? DALLE_SOMBRE : DALLE;
            if ((v < 3 && bit(p.pierre, i, j - 1)) || (u < 2 && bit(p.pierre, i - 1, j))) c = JOINT;
          }
          poser(x + u, y + v, c);
        }
    }
  }
  // Toits des tours
  for (const auto& t : TOURS) {
    float u = t[0], v = t[1];
    tourner(p.quart, u, v);
    const int cx = x0 + (int)(u * T), cy = y0 + (int)(v * T);
    if (cx < -10 || cy < -10 || cx > L + 10 || cy > H + 10) continue;
    for (int dy = -8; dy <= 8; dy++)
      for (int dx = -8; dx <= 8; dx++) {
        const int d = dx * dx + dy * dy;
        if (d > 72) continue;
        poser(cx + dx, cy + dy, d > 56 ? CONTOUR : d < 3 ? CLAIRE : dx + dy < -3 ? FAITE : dx + dy < 4 ? TUILE : TUILE_SOMBRE);
      }
  }
}

void copierForteresse(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Parcours& p, const uint16_t* source) {
  const int x0 = (int)(p.i0 * T - ox), y0 = (int)(p.j0 * T - oy);
  const int g = x0 + T > 0 ? x0 + T : 0, d = x0 + COTE_FORTERESSE - T < L ? x0 + COTE_FORTERESSE - T : L;
  if (g >= d) return;
  for (int y = y0 + T > 0 ? y0 + T : 0; y < H && y < y0 + COTE_FORTERESSE - T; y++)
    memcpy(image + y * L + g, source + (y - y0) * COTE_FORTERESSE + g - x0, (d - g) * sizeof(uint16_t));
}

// Le pont relevé ferme la porte : un panneau de bois cerclé de fer
void dessinerPontLeve(uint16_t* image, int L, int H, int32_t ox, int32_t oy, const Parcours& p) {
  constexpr uint16_t FER = rgb(196, 200, 208);
  const bool vertical = !(p.quart & 1);  // la porte s'étend en largeur
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      if (!(p.porte[j] >> i & 1)) continue;
      const int x = (int)((p.i0 + i) * T - ox), y = (int)((p.j0 + j) * T - oy);
      for (int v = 0; v < T; v++)
        for (int u = 0; u < T; u++) {
          if (x + u < 0 || y + v < 0 || x + u >= L || y + v >= H) continue;
          const int long_ = vertical ? u : v, travers = vertical ? v : u;
          image[(y + v) * L + x + u] = travers == 0 || travers == 7 ? CONTOUR
                                       : travers == 2 || travers == 5 ? (long_ == 4 ? CLOU : FER)
                                       : long_ % 4 == 3 ? BOIS_SOMBRE : BOIS;
        }
    }
}

}  // namespace aventure
