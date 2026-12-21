// Tests unitaires de lib/wifimaison (suivi de la connexion au Wi-Fi de la maison).
// Sur le Mac : pio test -e native
#include <unity.h>

#include "wifi_maison.h"

using namespace wifimaison;

void setUp() {}
void tearDown() {}

void test_sans_reseau_aucun_essai() {
  Suivi s;
  s.configurer(false, 0);
  TEST_ASSERT_EQUAL((int)Etat::AUCUN, (int)s.etat());
  TEST_ASSERT_FALSE(s.aTenter(0));
  TEST_ASSERT_FALSE(s.aTenter(1000000));
}

void test_premier_essai_tout_de_suite_puis_relie() {
  Suivi s;
  s.configurer(true, 1000);
  TEST_ASSERT_TRUE(s.aTenter(1000));
  TEST_ASSERT_EQUAL((int)Etat::CONNEXION, (int)s.etat());
  TEST_ASSERT_FALSE(s.aTenter(1500));  // une seule tentative à la fois
  TEST_ASSERT_TRUE(s.relie(1, 1, 1000));
  TEST_ASSERT_EQUAL((int)Etat::RELIE, (int)s.etat());
  TEST_ASSERT_FALSE(s.aTenter(100000));
}

void test_essais_de_plus_en_plus_espaces() {
  Suivi s;
  s.configurer(true, 0);
  uint32_t t = 0;
  const uint32_t attendus[] = {5000, 15000, 30000, 60000, 120000, 120000};
  for (uint32_t delai : attendus) {
    TEST_ASSERT_TRUE(s.aTenter(t));
    s.coupe(Raison::INTROUVABLE, t);
    TEST_ASSERT_EQUAL((int)Etat::ATTENTE, (int)s.etat());
    TEST_ASSERT_FALSE(s.aTenter(t + delai - 1));
    t += delai;
  }
  TEST_ASSERT_EQUAL((int)Raison::INTROUVABLE, (int)s.raison());
}

void test_tentative_sans_reponse_ratee() {
  Suivi s;
  s.configurer(true, 0);
  TEST_ASSERT_TRUE(s.aTenter(0));
  TEST_ASSERT_FALSE(s.aTenter(Suivi::DELAI_CONNEXION_MS - 1));
  TEST_ASSERT_FALSE(s.aTenter(Suivi::DELAI_CONNEXION_MS));  // ratée, nouvel essai dans 5 s
  TEST_ASSERT_EQUAL((int)Raison::DELAI, (int)s.raison());
  TEST_ASSERT_TRUE(s.aTenter(Suivi::DELAI_CONNEXION_MS + 5000));
}

void test_mauvais_canal_plus_d_essai() {
  Suivi s;
  s.configurer(true, 0);
  TEST_ASSERT_TRUE(s.aTenter(0));
  TEST_ASSERT_FALSE(s.relie(6, 1, 0));
  TEST_ASSERT_EQUAL((int)Etat::MAUVAIS_CANAL, (int)s.etat());
  TEST_ASSERT_EQUAL(6, s.canalBox());
  s.coupe(Raison::AUTRE, 10);  // la déconnexion voulue qui suit : sans effet
  TEST_ASSERT_EQUAL((int)Etat::MAUVAIS_CANAL, (int)s.etat());
  TEST_ASSERT_FALSE(s.aTenter(10000000));
  s.configurer(true, 20);  // nouvelle configuration : on réessaie
  TEST_ASSERT_TRUE(s.aTenter(20));
}

void test_liaison_perdue_premier_delai() {
  Suivi s;
  s.configurer(true, 0);
  uint32_t t = 0;
  for (int i = 0; i < 3; i++) {  // 3 échecs : le délai suivant serait 60 s
    TEST_ASSERT_TRUE(s.aTenter(t));
    s.coupe(Raison::AUTRE, t);
    t = s.prochainEssai();
  }
  TEST_ASSERT_TRUE(s.aTenter(t));
  TEST_ASSERT_TRUE(s.relie(1, 1, t));
  const uint32_t fin = t + Suivi::DUREE_TENUE_MS;
  s.coupe(Raison::AUTRE, fin);
  TEST_ASSERT_EQUAL((int)Raison::PERDU, (int)s.raison());
  TEST_ASSERT_EQUAL(fin + 5000, s.prochainEssai());
}

// Box qui accepte puis coupe aussitôt (vu le 2026-12-21) : les essais s'espacent quand même
void test_liaison_trop_courte_compte_comme_echec() {
  Suivi s;
  s.configurer(true, 0);
  uint32_t t = 0;
  const uint32_t attendus[] = {5000, 15000, 30000, 60000, 120000};
  for (uint32_t delai : attendus) {
    TEST_ASSERT_TRUE(s.aTenter(t));
    TEST_ASSERT_TRUE(s.relie(1, 1, t + 500));
    s.coupe(Raison::AUTRE, t + 2000);
    TEST_ASSERT_EQUAL((int)Raison::AUTRE, (int)s.raison());
    TEST_ASSERT_EQUAL(t + 2000 + delai, s.prochainEssai());
    t = s.prochainEssai();
  }
}

void test_coupure_hors_tentative_ignoree() {
  Suivi s;
  s.configurer(true, 0);
  s.coupe(Raison::AUTRE, 0);  // WiFi.disconnect() du démarrage
  TEST_ASSERT_TRUE(s.aTenter(0));
}

// Vu le 2026-12-21 : la box refuse une première fois (coupure), la puce réessaie seule et
// s'associe 35 ms plus tard ; les deux événements arrivent au même entretien
void test_coupure_avant_association_ignoree() {
  Suivi s;
  s.configurer(true, 0);
  TEST_ASSERT_TRUE(s.aTenter(0));
  Suivi::Evenements e;
  e.relie = true;
  e.canal = 1;
  e.tRelie = 2035;
  e.coupe = true;
  e.raison = Raison::AUTRE;
  e.tCoupe = 2000;
  bool comptee = true;
  TEST_ASSERT_TRUE(s.traiter(e, 1, 2100, comptee));
  TEST_ASSERT_FALSE(comptee);
  TEST_ASSERT_EQUAL((int)Etat::RELIE, (int)s.etat());
}

void test_coupure_apres_association_comptee() {
  Suivi s;
  s.configurer(true, 0);
  TEST_ASSERT_TRUE(s.aTenter(0));
  Suivi::Evenements e;
  e.relie = true;
  e.canal = 1;
  e.tRelie = 2000;
  e.coupe = true;
  e.raison = Raison::AUTRE;
  e.tCoupe = 2500;
  bool comptee = false;
  TEST_ASSERT_TRUE(s.traiter(e, 1, 3000, comptee));
  TEST_ASSERT_TRUE(comptee);
  TEST_ASSERT_EQUAL((int)Etat::ATTENTE, (int)s.etat());
}

void test_raisons() {
  TEST_ASSERT_EQUAL((int)Raison::INTROUVABLE, (int)Suivi::raisonDuCode(201));
  TEST_ASSERT_EQUAL((int)Raison::MOT_DE_PASSE, (int)Suivi::raisonDuCode(15));
  TEST_ASSERT_EQUAL((int)Raison::MOT_DE_PASSE, (int)Suivi::raisonDuCode(202));
  TEST_ASSERT_EQUAL((int)Raison::AUTRE, (int)Suivi::raisonDuCode(8));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sans_reseau_aucun_essai);
  RUN_TEST(test_premier_essai_tout_de_suite_puis_relie);
  RUN_TEST(test_essais_de_plus_en_plus_espaces);
  RUN_TEST(test_tentative_sans_reponse_ratee);
  RUN_TEST(test_mauvais_canal_plus_d_essai);
  RUN_TEST(test_liaison_perdue_premier_delai);
  RUN_TEST(test_liaison_trop_courte_compte_comme_echec);
  RUN_TEST(test_coupure_hors_tentative_ignoree);
  RUN_TEST(test_coupure_avant_association_ignoree);
  RUN_TEST(test_coupure_apres_association_comptee);
  RUN_TEST(test_raisons);
  return UNITY_END();
}
