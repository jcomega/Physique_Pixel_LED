// Tests unitaires de lib/arene (framework Unity, fourni par PlatformIO).
// Sur le Mac : pio test -e native   |   Sur la carte : pio test -e diag_capteurs
#include <unity.h>

#include "arene.h"

using noyau::Arene;

// Bloc de test aligné sur 64 octets : les adresses attendues sont prévisibles
alignas(64) static uint8_t bloc[1024];

void setUp() {}
void tearDown() {}

void test_arene_vide_refuse_tout() {
  Arene a;
  TEST_ASSERT_FALSE(a.estPrete());
  TEST_ASSERT_NULL(a.allouer(16));
  Arene b(nullptr, 1024);
  TEST_ASSERT_NULL(b.allouer(16));
  TEST_ASSERT_EQUAL_UINT32(0, b.capacite());
}

void test_allocations_a_la_suite() {
  Arene a(bloc, sizeof(bloc));
  uint8_t* p1 = static_cast<uint8_t*>(a.allouer(10, 1));
  uint8_t* p2 = static_cast<uint8_t*>(a.allouer(20, 1));
  TEST_ASSERT_EQUAL_PTR(bloc, p1);
  TEST_ASSERT_EQUAL_PTR(bloc + 10, p2);
  TEST_ASSERT_EQUAL_UINT32(30, a.utilise());
  TEST_ASSERT_EQUAL_UINT32(sizeof(bloc) - 30, a.libre());
}

void test_alignement() {
  Arene a(bloc, sizeof(bloc));
  a.allouer(3, 1);                 // position 3
  void* p = a.allouer(8, 16);      // doit sauter à 16
  TEST_ASSERT_EQUAL_PTR(bloc + 16, p);
  TEST_ASSERT_EQUAL_UINT32(24, a.utilise());
  uint32_t* t = a.allouer<uint32_t>(4);  // alignof(uint32_t) = 4 : 24 est déjà aligné
  TEST_ASSERT_EQUAL_PTR(bloc + 24, t);
  TEST_ASSERT_EQUAL_UINT32(40, a.utilise());
}

void test_alignement_sur_bloc_mal_aligne() {
  Arene a(bloc + 1, sizeof(bloc) - 1);  // début du bloc à une adresse impaire
  void* p = a.allouer(4, 8);
  TEST_ASSERT_EQUAL_UINT32(0, reinterpret_cast<uintptr_t>(p) % 8);
  TEST_ASSERT_EQUAL_PTR(bloc + 8, p);
}

void test_parametres_invalides() {
  Arene a(bloc, sizeof(bloc));
  TEST_ASSERT_NULL(a.allouer(0));      // taille nulle
  TEST_ASSERT_NULL(a.allouer(8, 0));   // alignement nul
  TEST_ASSERT_NULL(a.allouer(8, 12));  // pas une puissance de 2
  TEST_ASSERT_NULL(a.allouer<uint32_t>(0));
  TEST_ASSERT_NULL(a.allouer<uint32_t>(SIZE_MAX / 2));  // nombre * taille déborderait
  TEST_ASSERT_EQUAL_UINT32(0, a.utilise());
}

void test_arene_pleine() {
  Arene a(bloc, 100);
  TEST_ASSERT_NOT_NULL(a.allouer(60, 1));
  TEST_ASSERT_NULL(a.allouer(41, 1));          // 60 + 41 > 100
  TEST_ASSERT_EQUAL_UINT32(60, a.utilise());   // l'échec ne consomme rien
  TEST_ASSERT_NOT_NULL(a.allouer(40, 1));      // exactement plein
  TEST_ASSERT_EQUAL_UINT32(0, a.libre());
  TEST_ASSERT_NULL(a.allouer(1, 1));
}

void test_plus_grand_que_l_arene() {
  Arene a(bloc, 100);
  TEST_ASSERT_NULL(a.allouer(101, 1));
  TEST_ASSERT_NULL(a.allouer(SIZE_MAX, 1));
  TEST_ASSERT_EQUAL_UINT32(0, a.utilise());
}

void test_alignement_qui_deborde() {
  Arene a(bloc, 20);
  a.allouer(17, 1);
  TEST_ASSERT_NULL(a.allouer(1, 32));  // l'alignement sortirait de l'arène
  TEST_ASSERT_EQUAL_UINT32(17, a.utilise());
}

void test_vider_et_pic() {
  Arene a(bloc, sizeof(bloc));
  a.allouer(300, 1);
  a.allouer(200, 1);
  TEST_ASSERT_EQUAL_UINT32(500, a.pic());
  a.vider();
  TEST_ASSERT_EQUAL_UINT32(0, a.utilise());
  TEST_ASSERT_EQUAL_UINT32(500, a.pic());       // le pic est conservé
  TEST_ASSERT_EQUAL_PTR(bloc, a.allouer(100, 1));  // on repart du début
  TEST_ASSERT_EQUAL_UINT32(500, a.pic());
}

int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_arene_vide_refuse_tout);
  RUN_TEST(test_allocations_a_la_suite);
  RUN_TEST(test_alignement);
  RUN_TEST(test_alignement_sur_bloc_mal_aligne);
  RUN_TEST(test_parametres_invalides);
  RUN_TEST(test_arene_pleine);
  RUN_TEST(test_plus_grand_que_l_arene);
  RUN_TEST(test_alignement_qui_deborde);
  RUN_TEST(test_vider_et_pic);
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
