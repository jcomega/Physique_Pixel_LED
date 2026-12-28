// Tests unitaires de la boutique d'AVENTURE (lib/aventure/aventure_boutique.h).
// Sur le Mac : pio test -e native -f test_boutique
#include <unity.h>

#include <cstring>

#include "aventure_base.h"
#include "aventure_partie.h"

using namespace aventure;
using namespace pixelroad;

void setUp() {}
void tearDown() {}

namespace {
static Monde monde;
static Partie partie;
static Base base;
static Lieu lieu;

void preparer() {
  monde.initialiser(3, false, true);
  placerBase(monde, base);
  lieu.x = base.x + 3000;
  lieu.y = base.y;
  partie.commencer(monde, 3, &lieu, 1, 0, base);
}
}  // namespace

void test_zone_et_entree() {
  Magasin m;
  m.x = 100;
  m.y = 200;
  TEST_ASSERT_TRUE(surZone(m, m.xZone(), m.yZone()));
  TEST_ASSERT_FALSE(surZone(m, m.xZone() + ZONE_DEMI_L + 3, m.yZone()));
  TEST_ASSERT_FALSE(surZone(m, m.x, m.y));
  EntreeBoutique e;
  TEST_ASSERT_FALSE(e.entre(false));
  TEST_ASSERT_TRUE(e.entre(true));
  TEST_ASSERT_FALSE(e.entre(true));  // encore dessus : reste fermée
  TEST_ASSERT_FALSE(e.entre(false));
  TEST_ASSERT_TRUE(e.entre(true));
}

void test_prix_et_refus() {
  TEST_ASSERT_EQUAL(10, prixArticle(Article::COEUR));
  TEST_ASSERT_EQUAL(6, prixArticle(Article::MUNITIONS));
  TEST_ASSERT_EQUAL(16, prixArticle(Article::MEGA));
  TEST_ASSERT_EQUAL(16, prixArticle(Article::BOUCLIER));
  TEST_ASSERT_EQUAL(8, prixArticle(Article::MYSTERE));
  preparer();
  TEST_ASSERT_TRUE(partie.acheter(Article::BOUCLIER) == Achat::PAS_ASSEZ);
  partie.crediter(40);
  TEST_ASSERT_TRUE(partie.acheter(Article::COEUR) == Achat::INUTILE);      // toutes ses vies
  TEST_ASSERT_TRUE(partie.acheter(Article::MUNITIONS) == Achat::INUTILE);  // déjà plein
  TEST_ASSERT_EQUAL(40, partie.pieces());
}

void test_achats() {
  preparer();
  partie.crediter(80);
  const int vies = partie.vies();
  partie.encaisser();
  TEST_ASSERT_EQUAL(vies - 1, partie.vies());
  TEST_ASSERT_TRUE(partie.acheter(Article::COEUR) == Achat::OK);
  TEST_ASSERT_EQUAL(vies, partie.vies());
  TEST_ASSERT_EQUAL(70, partie.pieces());
  TEST_ASSERT_TRUE(partie.acheter(Article::MEGA) == Achat::OK);
  TEST_ASSERT_TRUE(partie.combat().mega());
  TEST_ASSERT_TRUE(partie.acheter(Article::MEGA) == Achat::INUTILE);
  TEST_ASSERT_EQUAL(54, partie.pieces());
}

// Le bouclier arrête un coup puis éclate ; gardé au retour à la base, perdu à une nouvelle partie
void test_bouclier() {
  preparer();
  partie.crediter(32);
  TEST_ASSERT_TRUE(partie.acheter(Article::BOUCLIER) == Achat::OK);
  TEST_ASSERT_TRUE(partie.acheter(Article::BOUCLIER) == Achat::INUTILE);
  partie.repartir();
  TEST_ASSERT_TRUE(partie.bouclier());
  const int vies = partie.vies();
  partie.encaisser();
  TEST_ASSERT_EQUAL(vies, partie.vies());
  TEST_ASSERT_FALSE(partie.bouclier());
  partie.acheter(Article::BOUCLIER);
  preparer();
  TEST_ASSERT_FALSE(partie.bouclier());
}

// La boîte mystère donne toujours quelque chose d'utile, et pas toujours la même chose
void test_mystere() {
  int vues = 0;
  preparer();
  for (int k = 0; k < 40; k++) {
    partie.crediter(8);
    const int pieces = partie.pieces();
    TEST_ASSERT_TRUE(partie.acheter(Article::MYSTERE) == Achat::OK);
    const Surprise s = partie.surprise();
    vues |= 1 << (int)s;
    if (s == Surprise::PIECES) TEST_ASSERT_TRUE(partie.pieces() > pieces - 8);
    else TEST_ASSERT_EQUAL(pieces - 8, partie.pieces());
  }
  TEST_ASSERT_TRUE((vues & (1 << (int)Surprise::PIECES)) && (vues & (1 << (int)Surprise::MEGA)) &&
                   (vues & (1 << (int)Surprise::BOUCLIER)));
}

void test_icones() {
  static uint16_t image[64 * 64];
  for (int k = 0; k <= NB_ARTICLES; k++) {
    memset(image, 0, sizeof(image));
    dessinerArticle(image, 64, 64, 32, 32, k);
    int n = 0;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++)
        if (image[y * 64 + x]) {
          n++;
          TEST_ASSERT_TRUE(x >= 25 && x <= 39 && y >= 26 && y <= 38);
        }
    TEST_ASSERT_TRUE(n > 15);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_zone_et_entree);
  RUN_TEST(test_prix_et_refus);
  RUN_TEST(test_achats);
  RUN_TEST(test_bouclier);
  RUN_TEST(test_mystere);
  RUN_TEST(test_icones);
  return UNITY_END();
}
