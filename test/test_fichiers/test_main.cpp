// Tests unitaires de lib/fichiers (chemins acceptés, cache d'empreintes).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cstring>

#include "fichiers.h"

using namespace fichiers;

void setUp() {}
void tearDown() {}

void test_chemins_acceptes() {
  TEST_ASSERT_TRUE(cheminValide("/index.html"));
  TEST_ASSERT_TRUE(cheminValide("/sons/coin01.wav"));
  TEST_ASSERT_TRUE(cheminValide("/jeux/laverush/jeu.ini"));
  TEST_ASSERT_TRUE(cheminValide("/sons/fichier.avec.points.wav"));
}

void test_chemins_refuses() {
  TEST_ASSERT_FALSE(cheminValide(nullptr));
  TEST_ASSERT_FALSE(cheminValide(""));
  TEST_ASSERT_FALSE(cheminValide("/"));
  TEST_ASSERT_FALSE(cheminValide("sons/a.wav"));       // relatif
  TEST_ASSERT_FALSE(cheminValide("/sons/../a.wav"));   // remonte
  TEST_ASSERT_FALSE(cheminValide("/../a"));
  TEST_ASSERT_FALSE(cheminValide("/.empreintes"));     // cache
  TEST_ASSERT_FALSE(cheminValide("/sons/.cache"));     // nom caché
  TEST_ASSERT_FALSE(cheminValide("/sons//a.wav"));
  TEST_ASSERT_FALSE(cheminValide("/sons/"));
  TEST_ASSERT_FALSE(cheminValide("/sons\\a.wav"));
  TEST_ASSERT_FALSE(cheminValide("/a\nb"));
  char long_[LONGUEUR_CHEMIN + 2];
  memset(long_, 'a', sizeof(long_));
  long_[0] = '/';
  long_[sizeof(long_) - 1] = '\0';
  TEST_ASSERT_FALSE(cheminValide(long_));
}

void test_noms_ignores() {
  TEST_ASSERT_TRUE(ignorer(".empreintes"));
  TEST_ASSERT_TRUE(ignorer(".DS_Store"));
  TEST_ASSERT_TRUE(ignorer("System Volume Information"));
  TEST_ASSERT_TRUE(ignorer("coin01.wav.tmp"));
  TEST_ASSERT_FALSE(ignorer("coin01.wav"));
  TEST_ASSERT_FALSE(ignorer("tmp"));
}

void test_ligne_aller_retour() {
  Empreinte e;
  strcpy(e.chemin, "/sons/coin01.wav");
  e.taille = 12345;
  e.date = 1734770000;
  strcpy(e.md5, "0123456789abcdef0123456789abcdef");
  char ligne[256];
  const size_t n = ecrireLigne(e, ligne, sizeof(ligne));
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_EQUAL('\n', ligne[n - 1]);
  ligne[n - 1] = '\0';
  Empreinte lue;
  TEST_ASSERT_TRUE(lireLigne(ligne, lue));
  TEST_ASSERT_EQUAL_STRING(e.chemin, lue.chemin);
  TEST_ASSERT_EQUAL_UINT32(e.taille, lue.taille);
  TEST_ASSERT_EQUAL_UINT32(e.date, lue.date);
  TEST_ASSERT_EQUAL_STRING(e.md5, lue.md5);
}

void test_lignes_invalides() {
  Empreinte e;
  TEST_ASSERT_FALSE(lireLigne("", e));
  TEST_ASSERT_FALSE(lireLigne("12\t0\tpasunmd5\t/a", e));
  TEST_ASSERT_FALSE(lireLigne("12\t0\t0123456789abcdef0123456789abcdef\t../a", e));
  TEST_ASSERT_FALSE(lireLigne("x\t0\t0123456789abcdef0123456789abcdef\t/a", e));
  TEST_ASSERT_FALSE(lireLigne("12\t0\t0123456789ABCDEF0123456789abcdef\t/a", e));  // majuscules
}

void test_place_insuffisante() {
  Empreinte e;
  strcpy(e.chemin, "/a");
  strcpy(e.md5, "0123456789abcdef0123456789abcdef");
  char petit[10];
  TEST_ASSERT_EQUAL(0, ecrireLigne(e, petit, sizeof(petit)));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_chemins_acceptes);
  RUN_TEST(test_chemins_refuses);
  RUN_TEST(test_noms_ignores);
  RUN_TEST(test_ligne_aller_retour);
  RUN_TEST(test_lignes_invalides);
  RUN_TEST(test_place_insuffisante);
  return UNITY_END();
}
