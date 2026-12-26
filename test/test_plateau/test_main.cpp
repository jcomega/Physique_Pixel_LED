// Tests unitaires de lib/plateau (carte, chemin, lave, dessin).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "dessin_carte.h"

using namespace plateau;

void setUp() {}
void tearDown() {}

namespace {
constexpr int GRAINES = 500;
int ecart(Case a, Case b) {
  const int dx = a.x > b.x ? a.x - b.x : b.x - a.x, dy = a.y > b.y ? a.y - b.y : b.y - a.y;
  return dx + dy;
}
}  // namespace

// Chemin d'un bord au bord opposé, de case voisine en case voisine, sans jamais se toucher
void test_chemin() {
  int bords[4] = {};
  for (uint32_t g = 0; g < GRAINES; g++) {
    Carte c;
    c.generer(g);
    const int n = c.longueur();
    TEST_ASSERT_TRUE(n >= CHEMIN_MIN && n <= CHEMIN_MAX);
    const Case a = c.etape(0), z = c.etape(n - 1);
    const bool opposes = (a.x == 0 && z.x == COTE - 1) || (a.x == COTE - 1 && z.x == 0) ||
                         (a.y == 0 && z.y == COTE - 1) || (a.y == COTE - 1 && z.y == 0);
    TEST_ASSERT_TRUE(opposes);
    if (a.y == 0) bords[0]++;
    if (a.y == COTE - 1) bords[1]++;
    if (a.x == 0) bords[2]++;
    if (a.x == COTE - 1) bords[3]++;
    int bonus = 0;
    for (int i = 0; i < n; i++) {
      const Case p = c.etape(i);
      TEST_ASSERT_TRUE(dansPlateau(p.x, p.y));
      if (i) TEST_ASSERT_EQUAL(1, ecart(p, c.etape(i - 1)));
      for (int k = 0; k < i - 1; k++) TEST_ASSERT_TRUE(ecart(p, c.etape(k)) > 1);
      TEST_ASSERT_TRUE(c.terrain(p) == Terrain::CHEMIN || c.terrain(p) == Terrain::BONUS);
      bonus += c.bonus(i);
    }
    TEST_ASSERT_EQUAL(NB_BONUS, bonus);
    TEST_ASSERT_FALSE(c.bonus(0));
    TEST_ASSERT_FALSE(c.bonus(n - 1));
  }
  for (int b : bords) TEST_ASSERT_GREATER_THAN(GRAINES / 8, b);  // les 4 bords servent de départ
}

void test_decor_et_graine() {
  Carte a, b, c;
  a.generer(1);
  b.generer(1);
  c.generer(2);
  int eau = 0, terre = 0, herbe = 0, autres = 0;
  for (int8_t y = 0; y < COTE; y++)
    for (int8_t x = 0; x < COTE; x++) {
      const Case p{x, y};
      TEST_ASSERT_TRUE(a.terrain(p) == b.terrain(p));
      autres += a.terrain(p) != c.terrain(p);
      eau += a.terrain(p) == Terrain::EAU;
      terre += a.terrain(p) == Terrain::TERRE;
      herbe += a.terrain(p) == Terrain::HERBE;
    }
  TEST_ASSERT_GREATER_THAN(20, autres);  // une autre graine : une autre carte
  TEST_ASSERT_GREATER_THAN(15, eau);
  TEST_ASSERT_GREATER_THAN(15, terre);
  TEST_ASSERT_GREATER_THAN(40, herbe);
}

void test_avancer() {
  Carte c;
  c.generer(3);
  TEST_ASSERT_EQUAL(4, c.avancer(0, 4));
  TEST_ASSERT_EQUAL(c.derniere(), c.avancer(c.derniere() - 2, 6));  // dépasser suffit
  TEST_ASSERT_TRUE(c.arrive(c.avancer(c.derniere() - 2, 6)));
  TEST_ASSERT_FALSE(c.arrive(c.derniere() - 1));
}

// Lave : toujours annoncée un tour avant, ne recule jamais, épargne le départ et l'arrivée,
// s'arrête à un tiers du plateau
void test_lave() {
  int plafond = 0;
  for (uint32_t g = 0; g < GRAINES; g++) {
    Carte c;
    c.generer(g);
    TEST_ASSERT_EQUAL(0, c.nbLave());
    c.tourDeLave();
    TEST_ASSERT_EQUAL(0, c.nbLave());  // d'abord annoncée, en deux endroits
    TEST_ASSERT_EQUAL(2, c.nbAnnoncees());
    for (int t = 0; t < 40; t++) {
      const Carte avant = c;
      c.tourDeLave();
      int lave = 0;
      for (int8_t y = 0; y < COTE; y++)
        for (int8_t x = 0; x < COTE; x++) {
          const Case p{x, y};
          const bool etait = avant.terrain(p) == Terrain::LAVE, est = c.terrain(p) == Terrain::LAVE;
          TEST_ASSERT_EQUAL(etait || avant.annoncee(p), est);
          lave += est;
        }
      TEST_ASSERT_EQUAL(lave, c.nbLave());
      TEST_ASSERT_LESS_OR_EQUAL(NB_CASES / 3, c.nbLave() + c.nbAnnoncees());
      TEST_ASSERT_TRUE(c.terrain(c.etape(0)) == Terrain::CHEMIN);
      TEST_ASSERT_TRUE(c.terrain(c.etape(c.derniere())) == Terrain::CHEMIN);
    }
    plafond += c.nbLave() == LAVE_MAX;
  }
  TEST_ASSERT_GREATER_THAN(GRAINES * 9 / 10, plafond);
}

// Jamais plus de LAVE_DE_SUITE cases de lave ou annoncées de suite sur le chemin : avec un dé à
// 6 faces, on peut toujours passer
void test_lave_franchissable() {
  int pireSuite = 0;
  for (uint32_t g = 0; g < GRAINES; g++) {
    Carte c;
    c.generer(g);
    for (int t = 0; t < 40; t++) {
      c.tourDeLave();
      int suite = 0;
      for (int k = 0; k < c.longueur(); k++) {
        const bool prise = c.brulee(k) || c.annoncee(c.etape(k));
        suite = prise ? suite + 1 : 0;
        if (suite > pireSuite) pireSuite = suite;
      }
    }
  }
  TEST_ASSERT_EQUAL(3, pireSuite);  // la limite est atteinte, jamais dépassée
}

// Pion touché : il recule jusqu'à la dernière case sans lave ; ailleurs, il ne bouge pas
void test_reculer() {
  int recules = 0;
  for (uint32_t g = 0; g < GRAINES; g++) {
    Carte c;
    c.generer(g);
    for (int t = 0; t < 15; t++) c.tourDeLave();
    TEST_ASSERT_EQUAL(0, c.reculer(0));
    for (int k = 0; k < c.longueur(); k++) {
      const bool lave = c.terrain(c.etape(k)) == Terrain::LAVE;
      TEST_ASSERT_EQUAL(lave, c.brulee(k));
      const int r = c.reculer(k);
      if (!lave) {
        TEST_ASSERT_EQUAL(k, r);
        continue;
      }
      recules++;
      TEST_ASSERT_TRUE(r >= 0 && r < k);
      TEST_ASSERT_FALSE(c.terrain(c.etape(r)) == Terrain::LAVE);
      for (int i = r + 1; i <= k; i++) TEST_ASSERT_TRUE(c.terrain(c.etape(i)) == Terrain::LAVE);
    }
  }
  TEST_ASSERT_GREATER_THAN(GRAINES, recules);
}

// Dessin : 1 px noir au bord, tout le reste couvert par les cases
void test_dessin() {
  static uint16_t image[COTE_IMAGE * COTE_IMAGE];
  memset(image, 0xAB, sizeof(image));
  Carte c;
  c.generer(4);
  for (int t = 0; t < 8; t++) c.tourDeLave();
  for (uint32_t ms : {0u, 300u, 123456u, 4294967295u}) {
    dessinerCarte(image, c, ms);
    for (int y = 0; y < COTE_IMAGE; y++)
      for (int x = 0; x < COTE_IMAGE; x++) {
        const bool bord = x == 0 || y == 0 || x == COTE_IMAGE - 1 || y == COTE_IMAGE - 1;
        TEST_ASSERT_EQUAL(bord, image[y * COTE_IMAGE + x] == 0);
      }
  }
}

// Pions : une bande par joueur, tous visibles sur la même case ; rien ne déborde
void test_dessin_pions() {
  static uint16_t image[COTE_IMAGE * COTE_IMAGE];
  const uint16_t couleurs[4] = {1, 2, 3, 4};
  for (int n = 1; n <= 4; n++) {
    memset(image, 0, sizeof(image));
    dessinerPions(image, Case{13, 13}, couleurs, n);
    int vus[5] = {}, peints = 0;
    for (uint16_t v : image) {
      peints += v != 0;
      if (v && v <= 4) vus[v]++;
    }
    TEST_ASSERT_EQUAL(TAILLE_CASE * TAILLE_CASE, peints);
    for (int k = 1; k <= 4; k++) TEST_ASSERT_EQUAL(k <= n, vus[k] >= 7);
    TEST_ASSERT_EQUAL(0, image[COTE_IMAGE * COTE_IMAGE - 1]);  // le bord reste libre
  }
  dessinerBord(image, 9);
  int bord = 0;
  for (uint16_t v : image) bord += v == 9;
  TEST_ASSERT_EQUAL(4 * (COTE_IMAGE - 1), bord);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_chemin);
  RUN_TEST(test_decor_et_graine);
  RUN_TEST(test_avancer);
  RUN_TEST(test_lave);
  RUN_TEST(test_lave_franchissable);
  RUN_TEST(test_reculer);
  RUN_TEST(test_dessin);
  RUN_TEST(test_dessin_pions);
  return UNITY_END();
}
