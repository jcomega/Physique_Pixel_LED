// Tests unitaires de lib/reglages (bornes, pas, valeurs par défaut, affichage).
// Sur le Mac : pio test -e native
#include <unity.h>

#include "reglages.h"

using namespace reglages;

void setUp() {}
void tearDown() {}

void test_valeurs_par_defaut() {
  Reglages r;
  TEST_ASSERT_EQUAL(200, r.luminosite());
  TEST_ASSERT_EQUAL(70, r.volume());
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, r.sensibilite());
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.30f, r.seuilSecousse());
}

void test_ajuster_sur_les_multiples_du_pas() {
  Reglages r;
  r.ajuster(LUMINOSITE, +1);
  TEST_ASSERT_EQUAL(208, r.valeur(LUMINOSITE));  // 200 n'est pas un multiple de 16
  r.fixer(LUMINOSITE, 200);
  r.ajuster(LUMINOSITE, -1);
  TEST_ASSERT_EQUAL(192, r.valeur(LUMINOSITE));
  for (int i = 0; i < 20; i++) r.ajuster(LUMINOSITE, +1);
  TEST_ASSERT_EQUAL(255, r.valeur(LUMINOSITE));  // maximum atteint
  r.ajuster(LUMINOSITE, -1);
  TEST_ASSERT_EQUAL(240, r.valeur(LUMINOSITE));
  for (int i = 0; i < 20; i++) r.ajuster(LUMINOSITE, -1);
  TEST_ASSERT_EQUAL(16, r.valeur(LUMINOSITE));   // minimum : écran jamais éteint
}

void test_bornes_de_chaque_reglage() {
  Reglages r;
  for (int c = 0; c < NB_CHAMPS; c++) {
    const Champ champ = (Champ)c;
    for (int i = 0; i < 50; i++) r.ajuster(champ, +1);
    TEST_ASSERT_EQUAL(bornes(champ).maxi, r.valeur(champ));
    for (int i = 0; i < 50; i++) r.ajuster(champ, -1);
    TEST_ASSERT_EQUAL(bornes(champ).mini, r.valeur(champ));
  }
  TEST_ASSERT_EQUAL(40, r.volume());  // volume de 40 à 90 %
  for (int i = 0; i < 50; i++) r.ajuster(VOLUME, +1);
  TEST_ASSERT_EQUAL(90, r.volume());
}

void test_valeur_hors_bornes_remplacee_par_defaut() {
  Reglages r;
  r.fixer(VOLUME, 20);  // ancienne plage 0-100 : remis au défaut
  TEST_ASSERT_EQUAL(70, r.volume());
  r.fixer(SECOUSSE, 5);
  TEST_ASSERT_EQUAL(30, r.valeur(SECOUSSE));
  r.fixer(SENSIBILITE, 150);
  TEST_ASSERT_EQUAL(150, r.valeur(SENSIBILITE));
}

void test_formater() {
  Reglages r;
  char texte[16];
  r.formater(LUMINOSITE, texte, sizeof(texte));
  TEST_ASSERT_EQUAL_STRING("78 %", texte);
  r.fixer(LUMINOSITE, 255);
  r.formater(LUMINOSITE, texte, sizeof(texte));
  TEST_ASSERT_EQUAL_STRING("100 %", texte);
  r.formater(SECOUSSE, texte, sizeof(texte));
  TEST_ASSERT_EQUAL_STRING("0,30 G", texte);
  r.formater(SENSIBILITE, texte, sizeof(texte));
  TEST_ASSERT_EQUAL_STRING("100 %", texte);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_valeurs_par_defaut);
  RUN_TEST(test_ajuster_sur_les_multiples_du_pas);
  RUN_TEST(test_bornes_de_chaque_reglage);
  RUN_TEST(test_valeur_hors_bornes_remplacee_par_defaut);
  RUN_TEST(test_formater);
  return UNITY_END();
}
