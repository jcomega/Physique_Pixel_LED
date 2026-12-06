// Tests unitaires de lib/formats (WAV : en-tête et conversion de fréquence).
// Sur le Mac : pio test -e native   |   Sur la carte : pio test -e diag_capteurs
#include <unity.h>
#include <cstring>
#include <vector>
#include "wav.h"

using namespace formats;

void setUp() {}
void tearDown() {}

// ---------- Fabrication d'en-têtes de test ----------
namespace {
void ecrire16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back(x & 0xFF);
  v.push_back(x >> 8);
}
void ecrire32(std::vector<uint8_t>& v, uint32_t x) {
  for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 0xFF);
}
void ecrireTexte(std::vector<uint8_t>& v, const char* t) { v.insert(v.end(), t, t + 4); }

void blocFmt(std::vector<uint8_t>& v, uint16_t format, uint16_t canaux, uint32_t freq, uint16_t bits) {
  ecrireTexte(v, "fmt ");
  ecrire32(v, 16);
  ecrire16(v, format);
  ecrire16(v, canaux);
  ecrire32(v, freq);
  ecrire32(v, freq * canaux * bits / 8);  // octets par seconde
  ecrire16(v, canaux * bits / 8);         // octets par trame
  ecrire16(v, bits);
}
void blocData(std::vector<uint8_t>& v, uint32_t taille) {
  ecrireTexte(v, "data");
  ecrire32(v, taille);
}
std::vector<uint8_t> entete() {
  std::vector<uint8_t> v;
  ecrireTexte(v, "RIFF");
  ecrire32(v, 0);  // taille totale : non vérifiée
  ecrireTexte(v, "WAVE");
  return v;
}
}  // namespace

// ---------- En-tête ----------
void test_wav_mono_valide() {
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  blocData(v, 44100);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT32(22050, info.frequence);
  TEST_ASSERT_EQUAL_UINT16(1, info.canaux);
  TEST_ASSERT_EQUAL_UINT16(16, info.bits);
  TEST_ASSERT_EQUAL_UINT32(44, info.debutDonnees);  // en-tête classique : 44 octets
  TEST_ASSERT_EQUAL_UINT32(44100, info.tailleDonnees);
  TEST_ASSERT_EQUAL_UINT32(22050, info.trames());
}

void test_wav_stereo_avec_bloc_list() {
  auto v = entete();
  blocFmt(v, 1, 2, 44100, 16);
  ecrireTexte(v, "LIST");  // bloc d'informations (titre…) ajouté par certains logiciels
  ecrire32(v, 5);          // taille impaire : un octet de remplissage suit
  for (int i = 0; i < 6; i++) v.push_back('x');
  blocData(v, 4000);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT16(2, info.canaux);
  TEST_ASSERT_EQUAL_UINT32(44 + 14, info.debutDonnees);
  TEST_ASSERT_EQUAL_UINT32(1000, info.trames());
}

void test_wav_gros_bloc_de_remplissage() {
  // Cas des fichiers exportés sur Mac : bloc FLLR qui place les échantillons à 4096 octets
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  const uint32_t remplissage = 4096 - (uint32_t)v.size() - 8 - 8;
  ecrireTexte(v, "FLLR");
  ecrire32(v, remplissage);
  v.resize(v.size() + remplissage, 0);
  blocData(v, 18478);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT32(4096, info.debutDonnees);
  TEST_ASSERT_EQUAL_UINT32(9239, info.trames());
}

void test_wav_taille_de_bloc_aberrante() {
  // Taille de bloc énorme : refus propre, sans boucle infinie
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  ecrireTexte(v, "JUNK");
  ecrire32(v, 0xFFFFFFF0u);
  InfoWav info;
  TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
}

void test_wav_refuses() {
  InfoWav info;
  {
    auto v = entete();
    blocFmt(v, 3, 1, 22050, 32);  // flottant
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 22050, 8);  // 8 bits
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 96000, 16);  // fréquence trop haute
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 3, 22050, 16);  // 3 canaux
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 22050, 16);  // pas de bloc data
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocData(v, 100);  // data avant fmt
    blocFmt(v, 1, 1, 22050, 16);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    const uint8_t mp3[16] = {'I', 'D', '3', 3, 0};  // autre format
    TEST_ASSERT_FALSE(analyserWav(mp3, sizeof(mp3), info));
  }
}

// ---------- Conversion de fréquence ----------
void test_48k_stereo_identique() {
  Reechantillonneur r;
  r.configurer(48000, 2);
  int16_t entree[2 * 10], sortie[2 * 20];
  for (int i = 0; i < 20; i++) entree[i] = (int16_t)(i * 100 - 900);
  const size_t n = r.convertir(entree, 10, sortie, 20);
  TEST_ASSERT_EQUAL(9, n);  // la dernière trame attend le bloc suivant
  TEST_ASSERT_EQUAL_INT16_ARRAY(entree, sortie, 2 * 9);
}

void test_16k_vers_48k() {
  Reechantillonneur r;
  r.configurer(16000, 1);
  int16_t entree[300];
  for (int i = 0; i < 300; i++) entree[i] = 1234;  // signal constant
  std::vector<int16_t> sortie(2 * r.tramesSortieMax(300));
  const size_t n = r.convertir(entree, 300, sortie.data(), sortie.size() / 2);
  TEST_ASSERT_INT_WITHIN(3, 3 * 299, (int)n);  // trois fois plus de trames
  for (size_t i = 0; i < 2 * n; i++) TEST_ASSERT_EQUAL_INT16(1234, sortie[i]);
}

void test_44k1_vers_48k_nombre_de_trames() {
  Reechantillonneur r;
  r.configurer(44100, 2);
  std::vector<int16_t> entree(2 * 4410, 0);
  std::vector<int16_t> sortie(2 * r.tramesSortieMax(4410));
  size_t total = 0;
  for (int bloc = 0; bloc < 10; bloc++)  // 1 seconde en 10 blocs
    total += r.convertir(entree.data(), 441, sortie.data(), sortie.size() / 2);
  TEST_ASSERT_INT_WITHIN(2, 48000 / 10, (int)total);
}

void test_mono_copie_sur_les_deux_voies() {
  Reechantillonneur r;
  r.configurer(48000, 1);
  const int16_t entree[5] = {100, -200, 300, -400, 500};
  int16_t sortie[2 * 8];
  const size_t n = r.convertir(entree, 5, sortie, 8);
  TEST_ASSERT_EQUAL(4, n);
  for (size_t i = 0; i < n; i++) {
    TEST_ASSERT_EQUAL_INT16(entree[i], sortie[2 * i]);
    TEST_ASSERT_EQUAL_INT16(entree[i], sortie[2 * i + 1]);
  }
}

void test_decoupage_en_blocs_sans_effet() {
  // Une rampe convertie d'un coup ou par blocs de tailles variées donne le même résultat
  std::vector<int16_t> entree(1000);
  for (int i = 0; i < 1000; i++) entree[i] = (int16_t)(i * 30 - 15000);

  Reechantillonneur r1;
  r1.configurer(22050, 1);
  std::vector<int16_t> d1(2 * r1.tramesSortieMax(1000));
  const size_t n1 = r1.convertir(entree.data(), 1000, d1.data(), d1.size() / 2);

  Reechantillonneur r2;
  r2.configurer(22050, 1);
  std::vector<int16_t> d2(2 * r2.tramesSortieMax(1000));
  std::vector<int16_t> tampon(2 * r2.tramesSortieMax(400));
  const size_t tailles[] = {1, 7, 400, 92, 250, 250};  // total 1000
  size_t pos = 0, n2 = 0;
  for (size_t t : tailles) {
    const size_t n = r2.convertir(entree.data() + pos, t, tampon.data(), tampon.size() / 2);
    memcpy(d2.data() + 2 * n2, tampon.data(), n * 4);
    n2 += n;
    pos += t;
  }
  TEST_ASSERT_EQUAL(n1, n2);
  TEST_ASSERT_EQUAL_INT16_ARRAY(d1.data(), d2.data(), 2 * n1);
}

void test_sortie_jamais_debordee() {
  Reechantillonneur r;
  r.configurer(8000, 1);
  int16_t entree[100] = {0};
  int16_t sortie[2 * 10 + 2] = {0};
  sortie[20] = 77;  // sentinelle juste après la place autorisée
  sortie[21] = 77;
  const size_t n = r.convertir(entree, 100, sortie, 10);
  TEST_ASSERT_EQUAL(10, n);
  TEST_ASSERT_EQUAL_INT16(77, sortie[20]);
  TEST_ASSERT_EQUAL_INT16(77, sortie[21]);
}

// ---------- Lancement ----------
int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_wav_mono_valide);
  RUN_TEST(test_wav_stereo_avec_bloc_list);
  RUN_TEST(test_wav_gros_bloc_de_remplissage);
  RUN_TEST(test_wav_taille_de_bloc_aberrante);
  RUN_TEST(test_wav_refuses);
  RUN_TEST(test_48k_stereo_identique);
  RUN_TEST(test_16k_vers_48k);
  RUN_TEST(test_44k1_vers_48k_nombre_de_trames);
  RUN_TEST(test_mono_copie_sur_les_deux_voies);
  RUN_TEST(test_decoupage_en_blocs_sans_effet);
  RUN_TEST(test_sortie_jamais_debordee);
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
