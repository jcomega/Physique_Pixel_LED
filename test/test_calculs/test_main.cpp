// Tests unitaires de lib/calculs (framework Unity, fourni par PlatformIO).
// Sur le Mac : pio test -e native   |   Sur la carte : pio test -e diag_capteurs
#include <unity.h>
#include "calculs.h"

using namespace calculs;

// Appelées avant / après chaque test (rien à préparer ici)
void setUp() {}
void tearDown() {}

// ---------- BCD ----------
void test_bcd2dec() {
  TEST_ASSERT_EQUAL_UINT8(0, bcd2dec(0x00));
  TEST_ASSERT_EQUAL_UINT8(9, bcd2dec(0x09));
  TEST_ASSERT_EQUAL_UINT8(10, bcd2dec(0x10));
  TEST_ASSERT_EQUAL_UINT8(59, bcd2dec(0x59));
}

void test_bcd_aller_retour() {
  // Pour toutes les valeurs d'heure possibles, dec -> bcd -> dec doit redonner la valeur
  for (uint8_t v = 0; v < 60; v++) {
    TEST_ASSERT_EQUAL_UINT8(v, bcd2dec(dec2bcd(v)));
  }
}

// ---------- Inclinaison ----------
// Tolérance de 0,5° : les calculs en float ne sont jamais exacts
void test_carte_a_plat() {
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, roulis(0, 0, 1));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, tangage(0, 0, 1));
}

void test_carte_sur_le_cote() {
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 90.0f, roulis(0, 1, 0));    // gravité sur Y
  TEST_ASSERT_FLOAT_WITHIN(0.5f, -90.0f, tangage(1, 0, 0));  // gravité sur X
}

void test_inclinaison_45() {
  const float c = 0.7071f;  // cos(45°)
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 45.0f, roulis(0, c, c));
}

// ---------- Audio ----------
void test_rms_silence() {
  const int16_t ech[8] = {0};
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rmsCanal(ech, 4, 2, 0));
  TEST_ASSERT_EQUAL_FLOAT(DBFS_MIN, enDbfs(0.0f));
}

void test_rms_separe_les_canaux() {
  // Stéréo entrelacé : gauche constant à 1000, droite à -2000
  const int16_t ech[8] = {1000, -2000, 1000, -2000, 1000, -2000, 1000, -2000};
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1000.0f, rmsCanal(ech, 4, 2, 0));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 2000.0f, rmsCanal(ech, 4, 2, 1));
}

void test_dbfs() {
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.0f, enDbfs(32768.0f));    // pleine échelle
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -6.02f, enDbfs(16384.0f));  // moitié = -6 dB
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -20.0f, enDbfs(3276.8f));   // dixième = -20 dB
}

// ---------- Date et heure ----------
void test_jour_semaine() {
  TEST_ASSERT_EQUAL_UINT8(6, jourSemaine(2026, 11, 28));  // samedi
  TEST_ASSERT_EQUAL_UINT8(4, jourSemaine(2000, 1, 6));    // jeudi
  TEST_ASSERT_EQUAL_UINT8(4, jourSemaine(2024, 2, 29));   // jeudi (année bissextile)
}

void test_analyser_date_valide() {
  DateHeure d;
  TEST_ASSERT_TRUE(analyserDateHeure("2026-11-28 16:45:07", d));
  TEST_ASSERT_EQUAL_UINT16(2026, d.annee);
  TEST_ASSERT_EQUAL_UINT8(11, d.mois);
  TEST_ASSERT_EQUAL_UINT8(28, d.jour);
  TEST_ASSERT_EQUAL_UINT8(16, d.heure);
  TEST_ASSERT_EQUAL_UINT8(45, d.minute);
  TEST_ASSERT_EQUAL_UINT8(7, d.seconde);
}

void test_analyser_date_refusee() {
  DateHeure d;
  TEST_ASSERT_FALSE(analyserDateHeure("2026-11-28 16:45", d));     // trop court
  TEST_ASSERT_FALSE(analyserDateHeure("2026/11/28 16:45:00", d));  // mauvais séparateur
  TEST_ASSERT_FALSE(analyserDateHeure("2026-13-01 00:00:00", d));  // mois 13
  TEST_ASSERT_FALSE(analyserDateHeure("2026-02-29 00:00:00", d));  // 2026 pas bissextile
  TEST_ASSERT_TRUE(analyserDateHeure("2028-02-29 00:00:00", d));   // 2028 bissextile
  TEST_ASSERT_FALSE(analyserDateHeure("2026-11-28 24:00:00", d));  // 24 h
}

// ---------- Balles ----------
void test_balle_rebondit_a_gauche() {
  Balle b{3.0f, 50.0f, -2.5f, 0.0f, 2.0f};  // va vers le mur gauche (xmin = 1)
  avancerBalle(b, 1, 1, 126, 126);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.0f, b.x);  // collée au mur : 1 + rayon
  TEST_ASSERT_TRUE(b.vx > 0);                   // repart vers la droite
}

void test_balle_rebondit_dans_un_coin() {
  Balle b{124.5f, 124.5f, 2.0f, 2.0f, 2.0f};  // fonce dans le coin bas-droit
  avancerBalle(b, 1, 1, 126, 126);
  TEST_ASSERT_TRUE(b.vx < 0);
  TEST_ASSERT_TRUE(b.vy < 0);
}

void test_balle_ne_sort_jamais() {
  Balle b{64.0f, 64.0f, 3.7f, -2.9f, 3.0f};
  for (int i = 0; i < 10000; i++) {
    avancerBalle(b, 1, 1, 126, 126);
    TEST_ASSERT_TRUE(b.x - b.r >= 1 && b.x + b.r <= 126);
    TEST_ASSERT_TRUE(b.y - b.r >= 1 && b.y + b.r <= 126);
  }
}

// ---------- Lancement ----------
int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_bcd2dec);
  RUN_TEST(test_bcd_aller_retour);
  RUN_TEST(test_carte_a_plat);
  RUN_TEST(test_carte_sur_le_cote);
  RUN_TEST(test_inclinaison_45);
  RUN_TEST(test_rms_silence);
  RUN_TEST(test_rms_separe_les_canaux);
  RUN_TEST(test_dbfs);
  RUN_TEST(test_jour_semaine);
  RUN_TEST(test_analyser_date_valide);
  RUN_TEST(test_analyser_date_refusee);
  RUN_TEST(test_balle_rebondit_a_gauche);
  RUN_TEST(test_balle_rebondit_dans_un_coin);
  RUN_TEST(test_balle_ne_sort_jamais);
  return UNITY_END();
}

#ifdef ARDUINO
// Sur la carte : les tests tournent au démarrage, résultat sur le port série
#include <Arduino.h>
void setup() {
  delay(2000);  // laisse le temps au port série USB de s'ouvrir
  lancerTests();
}
void loop() {}
#else
// Sur le Mac : programme normal
int main() { return lancerTests(); }
#endif
