#include "aventure_boutique.h"

namespace aventure {

int prixArticle(Article a) {
  constexpr int PRIX[NB_ARTICLES] = {10, 6, 16, 16, 8};
  return PRIX[(int)a];
}

const char* nomArticle(Article a) {
  static const char* const NOMS[NB_ARTICLES] = {"UN COEUR", "OBUS + MINES", "MEGA-OBUS", "BOUCLIER", "MYSTERE"};
  return NOMS[(int)a];
}

bool surZone(const Magasin& m, float x, float y) {
  const float dx = (x - m.xZone()) / ZONE_DEMI_L, dy = (y - m.yZone()) / ZONE_DEMI_H;
  return dx * dx + dy * dy <= 1;
}

namespace {
constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
// 15 x 13 px par icône ; . = transparent
const char* const ICONES[NB_ARTICLES + 1][13] = {
    {"...............", "...RRR...RRR...", "..RRRRR.RRRRR..", ".RRBBRRRRRRRRR.", ".RRBRRRRRRRRRR.", ".RRRRRRRRRRRRR.",
     "..RRRRRRRRRRR..", "...RRRRRRRRR...", "....RRRRRRR....", ".....RRRRR.....", "......RRR......", ".......R.......",
     "..............."},
    {"...............", "..J............", ".JJJ.......K...", ".JJJ......KO...", ".JJJ.....K.....", ".JJJ...CCCCC...",
     ".JJJ..CCCCCCC..", ".OOO..CCBCCCC..", ".JJJ..CCCCCCC..", ".OOO..CCCCCCC..", ".......CCCCC...", "...............",
     "..............."},
    {"..........J....", "........J.OJ...", ".......JOOJ....", "....OOOOOJ.....", "..OOOJJJOOO....", ".OOJJBBJJOO....",
     ".OOJBBBBJOO....", ".OOJBBBBJOO....", ".OOJJBBJJOO....", "..OOOJJJOO.....", "....OOOOO......", "...............",
     "..............."},
    {"...............", "..CCCCCCCCCCC..", "..CUUUUBUUUUC..", "..CUUUBBBUUUC..", "..CUBBBBBBBUC..", "..CUUBBBBBUUC..",
     "..CUUBBUBBUUC..", "...CUUUUUUUC...", "....CUUUUUC....", ".....CUUUC.....", "......CUC......", ".......C.......",
     "..............."},
    {"....R.....R....", ".....R.R.R.....", "..JJJJJRJJJJJ..", "..JJJJJRJJJJJ..", "..RRRRRRRRRRR..", "...VVVVRVVVV...",
     "...VBBVRVVVV...", "...VVVBRVVVV...", "...VVBVRVVVV...", "...VVVVRVVVV...", "...VVBVRVVVV...", "...VVVVRVVVV...",
     "..............."},
    {"...............", "......B........", ".....BB........", "....BBB........", "...BBBBBBBBBB..", "..BBBBBBBBBBB..",
     "...BBBBBBBBBB..", "....BBB....BB..", ".....BB....BB..", "......B....BB..", "...........BB..", "...............",
     "..............."}};
uint16_t couleur(char c) {
  switch (c) {
    case 'R': return rgb(235, 50, 60);
    case 'J': return rgb(255, 215, 50);
    case 'O': return rgb(255, 130, 30);
    case 'C': return rgb(90, 220, 255);
    case 'U': return rgb(40, 100, 220);
    case 'V': return rgb(150, 80, 220);
    case 'K': return rgb(150, 140, 130);
    default: return rgb(250, 250, 245);
  }
}
}  // namespace

void dessinerArticle(uint16_t* image, int largeur, int hauteur, int cx, int cy, int k) {
  for (int v = 0; v < 13; v++)
    for (int u = 0; ICONES[k][v][u]; u++) {
      const int x = cx - 7 + u, y = cy - 6 + v;
      if (ICONES[k][v][u] != '.' && x >= 0 && x < largeur && y >= 0 && y < hauteur) image[y * largeur + x] = couleur(ICONES[k][v][u]);
    }
}

}  // namespace aventure
