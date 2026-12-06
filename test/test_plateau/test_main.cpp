// Tests unitaires de lib/plateau (parcours en serpentin, avance, repérage à l'écran).
// Sur le Mac : pio test -e native
#include <unity.h>

#include "plateau.h"

using namespace plateau;

void setUp() {}
void tearDown() {}

namespace {
const int TAILLES_PX[] = {8, 9, 10};
}

void test_serpentin() {
  const Geometrie g = Geometrie::pour(10);  // 12 x 12
  Case c = caseDuParcours(g, 0);
  TEST_ASSERT_EQUAL(0, c.x);  // départ en bas à gauche
  TEST_ASSERT_EQUAL(11, c.y);
  c = caseDuParcours(g, 11);
  TEST_ASSERT_EQUAL(11, c.x);  // fin de la rangée du bas, à droite
  TEST_ASSERT_EQUAL(11, c.y);
  c = caseDuParcours(g, 12);
  TEST_ASSERT_EQUAL(11, c.x);  // juste au-dessus
  TEST_ASSERT_EQUAL(10, c.y);
  c = caseDuParcours(g, 143);
  TEST_ASSERT_EQUAL(0, c.x);  // arrivée en haut à gauche (nombre pair de rangées)
  TEST_ASSERT_EQUAL(0, c.y);
  c = caseDuParcours(g, 500);  // au-delà : ramené à la dernière case
  TEST_ASSERT_EQUAL(0, c.x);
  TEST_ASSERT_EQUAL(0, c.y);
}

void test_parcours_complet_et_voisin() {
  for (int px : TAILLES_PX) {
    const Geometrie g = Geometrie::pour(px);
    bool vue[16][16] = {};
    for (int k = 0; k < nombreCases(g); k++) {
      const Case c = caseDuParcours(g, k);
      TEST_ASSERT_FALSE(vue[c.y][c.x]);  // chaque case une seule fois
      vue[c.y][c.x] = true;
      TEST_ASSERT_EQUAL(k, numeroDuParcours(g, c));
      if (k > 0) {  // deux cases qui se suivent sont voisines
        const Case p = caseDuParcours(g, k - 1);
        const int ecart = (c.x - p.x) * (c.x - p.x) + (c.y - p.y) * (c.y - p.y);
        TEST_ASSERT_EQUAL(1, ecart);
      }
    }
    TEST_ASSERT_EQUAL(-1, numeroDuParcours(g, Case{g.cases, 0}));
  }
}

void test_avancer() {
  const Geometrie g = Geometrie::pour(8);  // 256 cases
  TEST_ASSERT_EQUAL(4, avancer(g, 0, 4));
  TEST_ASSERT_EQUAL(255, avancer(g, 252, 6));  // dépasser suffit : arrêt sur la dernière
  TEST_ASSERT_TRUE(estArrive(g, avancer(g, 252, 6)));
  TEST_ASSERT_FALSE(estArrive(g, 254));
}

void test_case_sous_pixel() {
  const Geometrie g = Geometrie::pour(10);  // origine 3, murs aux pixels 3, 13, 23…
  Case c;
  TEST_ASSERT_TRUE(caseSousPixel(g, 4, 12, c));
  TEST_ASSERT_EQUAL(0, c.x);
  TEST_ASSERT_EQUAL(0, c.y);
  TEST_ASSERT_TRUE(caseSousPixel(g, 14, 122, c));
  TEST_ASSERT_EQUAL(1, c.x);
  TEST_ASSERT_EQUAL(11, c.y);
  TEST_ASSERT_FALSE(caseSousPixel(g, 13, 50, c));  // sur un trait
  TEST_ASSERT_FALSE(caseSousPixel(g, 1, 50, c));   // hors du plateau
  TEST_ASSERT_FALSE(caseSousPixel(g, 50, 127, c));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_serpentin);
  RUN_TEST(test_parcours_complet_et_voisin);
  RUN_TEST(test_avancer);
  RUN_TEST(test_case_sous_pixel);
  return UNITY_END();
}
