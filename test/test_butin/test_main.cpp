// Tests unitaires des pièces et coffres d'AVENTURE (lib/aventure/aventure_butin.h).
// Sur le Mac : pio test -e native -f test_butin
#include <unity.h>

#include <cmath>
#include <cstring>

#include "aventure_base.h"
#include "aventure_butin.h"
#include "aventure_partie.h"

using namespace aventure;
using namespace pixelroad;

void setUp() {}
void tearDown() {}

namespace {
static Monde monde;
static Butin butin;
static Base base;

void preparer(uint32_t graine) {
  monde.initialiser(graine, false, true);
  placerBase(monde, base);
  butin.commencer(monde, base.x, base.y, nullptr, 0);
}
int chercher(float x, float y, Tas* t, int max) {
  int appels = 0;
  while (butin.suivre(x, y)) TEST_ASSERT_TRUE(++appels < 5000);
  return butin.proches(x, y, 600, t, max);
}
}  // namespace

// Aucune pièce sur les routes : seulement des coffres, loin des routes et hors de l'eau
void test_places() {
  int coffres = 0;
  for (uint32_t g = 1; g <= 10; g++) {
    preparer(g);
    Tas t[64];
    const int n = chercher(base.x + 300, base.y + 300, t, 64);
    for (int k = 0; k < n; k++) {
      TEST_ASSERT_TRUE(t[k].genre == GenreButin::COFFRE);
      TEST_ASSERT_FALSE(monde.sol(t[k].x, t[k].y) == Sol::EAU);
      coffres++;
      for (float a = 0; a < 6.28f; a += 0.4f)
        TEST_ASSERT_FALSE(estRoute(monde.sol(t[k].x + 24 * cosf(a), t[k].y + 24 * sinf(a))));
    }
  }
  TEST_ASSERT_TRUE(coffres >= 10);  // au moins un par monde en moyenne
}

// Ce qui est pris le reste, même après être parti loin ; un coffre vidé reste dessiné ouvert
void test_ramasser() {
  preparer(3);
  Tas t[64];
  const float x = base.x + 300, y = base.y + 300;
  const int n = chercher(x, y, t, 64);
  TEST_ASSERT_TRUE(n > 0);
  const Tas coffre = t[0];
  bool vide = false;
  TEST_ASSERT_EQUAL(PIECES_COFFRE, butin.ramasser(coffre.x, coffre.y, &vide));
  TEST_ASSERT_TRUE(vide);
  Tas loin[64];
  chercher(x + 4000, y, loin, 64);
  Tas encore[64];
  const int m = chercher(x, y, encore, 64);
  TEST_ASSERT_EQUAL(0, butin.ramasser(coffre.x, coffre.y));
  bool ouvert = false;
  for (int k = 0; k < m; k++) ouvert |= encore[k].genre == GenreButin::COFFRE && encore[k].ouvert;
  TEST_ASSERT_TRUE(ouvert);
}

void test_tank_detruit() {
  preparer(3);
  butin.lacher(-9000, -9000);
  TEST_ASSERT_EQUAL(1, butin.ramasser(-9002, -9001));
  TEST_ASSERT_EQUAL(0, butin.ramasser(-9002, -9001));
}

void test_dessin() {
  preparer(3);
  static uint16_t image[128 * 128];
  memset(image, 0, sizeof(image));
  butin.lacher(64, 64);
  butin.dessiner(image, 128, 128, 0, 0, 0);
  TEST_ASSERT_TRUE(image[64 * 128 + 64] != 0);
}

// Dans la partie : le tank prend une pièce lâchée ; gardées au retour à la base, perdues à une nouvelle partie
void test_dans_la_partie() {
  static Partie partie;
  monde.initialiser(3, false, true);
  placerBase(monde, base);
  Lieu lieu;
  lieu.x = base.x + 3000;
  lieu.y = base.y;
  partie.commencer(monde, 3, &lieu, 1, 0, base);
  TEST_ASSERT_EQUAL(0, partie.pieces());
  partie.butin().lacher(base.dx, base.dy);
  Commande avance;
  avance.gaz = 1;
  partie.actualiser(0.02f, avance);
  TEST_ASSERT_EQUAL(1, partie.pieces());
  TEST_ASSERT_EQUAL(1, partie.gainPieces());
  partie.repartir();
  TEST_ASSERT_EQUAL(1, partie.pieces());
  partie.commencer(monde, 3, &lieu, 1, 0, base);
  TEST_ASSERT_EQUAL(0, partie.pieces());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_places);
  RUN_TEST(test_ramasser);
  RUN_TEST(test_tank_detruit);
  RUN_TEST(test_dessin);
  RUN_TEST(test_dans_la_partie);
  return UNITY_END();
}
