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

void test_reference_capteur_a_l_endroit() {
  const ReferenceInclinaison r = referenceInclinaison(0, 0, 1);
  TEST_ASSERT_FALSE(r.retourne);
  float ro, ta;
  inclinaisonRelative(r, 0, 0, 1, ro, ta);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ro);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ta);
}

void test_reference_capteur_retourne() {
  // Cas mesuré sur la carte : au repos la pesanteur est vers -Z (roulis brut ≈ ±180°)
  const ReferenceInclinaison r = referenceInclinaison(0, 0, -1);
  TEST_ASSERT_TRUE(r.retourne);
  float ro, ta;
  inclinaisonRelative(r, 0, 0, -1, ro, ta);  // toujours au repos : 0°, pas ±180°
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ro);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ta);
  // Petites oscillations autour du repos : de petits angles, jamais de saut vers ±180°
  inclinaisonRelative(r, 0, 0.1f, -0.995f, ro, ta);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 5.7f, fabsf(ro));
  inclinaisonRelative(r, 0, -0.1f, -0.995f, ro, ta);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 5.7f, fabsf(ro));
}

void test_reference_corrige_le_decalage() {
  // Carte posée un peu penchée (6° de roulis) : cette position devient le zéro
  const float s = 0.1045f, c = 0.9945f;  // sin / cos 6°
  const ReferenceInclinaison r = referenceInclinaison(0, -s, -c);
  float ro, ta;
  inclinaisonRelative(r, 0, -s, -c, ro, ta);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ro);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, ta);
  // Inclinée de 45° de plus en tangage : ~45° (au signe près, fixé par le montage)
  inclinaisonRelative(r, 0.7071f, -s * 0.7071f, -c * 0.7071f, ro, ta);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 45.0f, fabsf(ta));
}

// ---------- Moyenne stable (position de référence) ----------
void test_moyenne_stable_carte_immobile() {
  MoyenneStable m;
  for (int i = 0; i < 24; i++) TEST_ASSERT_FALSE(m.ajouter(0.003f, -0.018f + (i % 2) * 0.01f, -1.017f));
  TEST_ASSERT_TRUE(m.ajouter(0.003f, -0.018f, -1.017f));  // 25e mesure
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.003f, m.x());
  TEST_ASSERT_FLOAT_WITHIN(0.006f, -0.013f, m.y());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.017f, m.z());
}

void test_moyenne_stable_ignore_l_oscillation_du_demarrage() {
  // Mesures réelles du démarrage (2026-12-06) : la moyenne ne doit pas les prendre
  MoyenneStable m;
  const float oscillation[][3] = {{-0.402f, -0.399f, -0.429f}, {-1.266f, -1.259f, -1.711f}, {-0.608f, -0.619f, -1.605f},
                                  {0.115f, 0.091f, -1.011f},   {0.225f, 0.199f, -0.861f},   {-0.058f, -0.077f, -1.057f}};
  for (auto& v : oscillation) TEST_ASSERT_FALSE(m.ajouter(v[0], v[1], v[2]));
  for (int i = 0; i < 24; i++) TEST_ASSERT_FALSE(m.ajouter(0.003f, -0.018f, -1.017f));
  TEST_ASSERT_TRUE(m.ajouter(0.003f, -0.018f, -1.017f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.018f, m.y());  // et pas -0,18 comme avant la correction
}

void test_moyenne_stable_recommence_si_la_carte_bouge() {
  MoyenneStable m;
  for (int i = 0; i < 20; i++) m.ajouter(0, 0, 1.0f);
  TEST_ASSERT_FALSE(m.ajouter(0.2f, 0, 0.98f));  // la carte bouge : on repart de cette mesure
  TEST_ASSERT_EQUAL(1, m.n);
  for (int i = 0; i < 23; i++) TEST_ASSERT_FALSE(m.ajouter(0.2f, 0, 0.98f));
  TEST_ASSERT_TRUE(m.ajouter(0.2f, 0, 0.98f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.2f, m.x());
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

void test_voix_depuis_micros() {
  // 7 trames stéréo : 2 échantillons (moyenne des 2 micros sur 3 trames), la 7e ignorée
  const int16_t ech[14] = {300, 100, 300, 100, 300, 100, 32767, 32767, 32767, 32767, 32767, 32767, 5, 5};
  int16_t voix[3] = {0, 0, 77};
  TEST_ASSERT_EQUAL(2, voixDepuisMicros(ech, 7, voix));
  TEST_ASSERT_EQUAL_INT16(200, voix[0]);
  TEST_ASSERT_EQUAL_INT16(32767, voix[1]);  // pas de dépassement
  TEST_ASSERT_EQUAL_INT16(77, voix[2]);
}

static int blocsDonnes(DetecteurParole& d, float db, int n, DetecteurParole::Etat& etat) {
  int i = 0;
  while (i < n && etat == DetecteurParole::Etat::Continue) etat = d.ajouter(db), i++;
  return i;
}

void test_parole_puis_silence() {
  DetecteurParole d;
  auto e = DetecteurParole::Etat::Continue;
  blocsDonnes(d, -68, 5, e);   // fond
  blocsDonnes(d, -40, 20, e);  // voix
  blocsDonnes(d, -68, 10, e);  // pause d'une seconde : on attend
  blocsDonnes(d, -45, 5, e);
  TEST_ASSERT_TRUE(e == DetecteurParole::Etat::Continue);
  TEST_ASSERT_EQUAL(15, blocsDonnes(d, -68, 30, e));
  TEST_ASSERT_TRUE(e == DetecteurParole::Etat::Fini);
}

void test_parole_personne_et_maximum() {
  DetecteurParole d;
  auto e = DetecteurParole::Etat::Continue;
  d.ajouter(-30);  // un seul choc (bouton) : pas de la voix
  TEST_ASSERT_EQUAL(49, blocsDonnes(d, -68, 200, e));
  TEST_ASSERT_TRUE(e == DetecteurParole::Etat::Rien);

  DetecteurParole bruit;  // on parle dès le début et ça ne se tait jamais : coupé à 10 s
  e = DetecteurParole::Etat::Continue;
  TEST_ASSERT_EQUAL(100, blocsDonnes(bruit, -42, 200, e));
  TEST_ASSERT_TRUE(e == DetecteurParole::Etat::Fini);
}

// ---------- Bouche de l'assistant ----------
void test_bouche_volume_autour() {
  static int16_t voix[2400];  // 24 kHz : 0,1 s, silence puis son fort à partir de 1200
  for (int i = 0; i < 2400; i++) voix[i] = i < 1200 ? 0 : (i % 2 ? 16384 : -16384);
  TEST_ASSERT_EQUAL_FLOAT(DBFS_MIN, volumeAutour(voix, 2400, 300, 24000));     // silence
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -6.0f, volumeAutour(voix, 2400, 2000, 24000));  // moitié de la pleine échelle
  // à la limite : la fenêtre de 40 ms (960 échantillons) est à moitié dans le son fort
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -9.0f, volumeAutour(voix, 2400, 1200, 24000));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -6.0f, volumeAutour(voix, 2400, 2399, 24000));  // bout du son : fenêtre coupée
  TEST_ASSERT_EQUAL_FLOAT(DBFS_MIN, volumeAutour(voix, 2400, 2400, 24000));    // pas encore arrivé
  TEST_ASSERT_EQUAL_FLOAT(DBFS_MIN, volumeAutour(voix, 0, 0, 24000));
}

void test_bouche_ouverture() {
  Bouche b;
  TEST_ASSERT_EQUAL(0, b.avancer(-50));
  TEST_ASSERT_EQUAL(1, b.avancer(-35));  // seuils -35, -26, -19 dBFS
  TEST_ASSERT_EQUAL(2, b.avancer(-26));
  TEST_ASSERT_EQUAL(3, b.avancer(-10));  // s'ouvre d'un coup
  TEST_ASSERT_EQUAL(2, b.avancer(-96));  // se referme d'un cran par image
  TEST_ASSERT_EQUAL(1, b.avancer(-96));
  TEST_ASSERT_EQUAL(1, b.avancer(-30));  // ce qu'il faut : reste
  TEST_ASSERT_EQUAL(0, b.avancer(-96));
  TEST_ASSERT_EQUAL(0, b.avancer(-96));
  b.avancer(-10);
  b.fermer();  // fin de la voix
  TEST_ASSERT_EQUAL(0, b.ouverture);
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

// ---------- Secousse ----------
void test_secousse_repos_ignore() {
  DetecteurSecousse d;
  // Carte à plat ou inclinée, immobile : 1 g au total, jamais de secousse
  TEST_ASSERT_FALSE(detecterSecousse(d, 0, 0, 1.0f, 100));
  TEST_ASSERT_FALSE(detecterSecousse(d, 0.707f, 0, 0.707f, 120));
  TEST_ASSERT_FALSE(detecterSecousse(d, 0, 0, 1.5f, 140));  // écart 0,5 g < seuil 0,6
}

void test_secousse_detectee() {
  DetecteurSecousse d;
  TEST_ASSERT_TRUE(detecterSecousse(d, 0, 0, 1.8f, 1000));   // choc vers le bas
  DetecteurSecousse d2;
  TEST_ASSERT_TRUE(detecterSecousse(d2, 0, 0, 0.2f, 1000));  // chute libre partielle
}

void test_secousse_une_seule_par_pause() {
  DetecteurSecousse d;  // pause de 500 ms
  TEST_ASSERT_TRUE(detecterSecousse(d, 1.5f, 0, 1.0f, 1000));
  TEST_ASSERT_FALSE(detecterSecousse(d, 1.5f, 0, 1.0f, 1020));  // même secousse
  TEST_ASSERT_FALSE(detecterSecousse(d, 1.5f, 0, 1.0f, 1499));
  TEST_ASSERT_TRUE(detecterSecousse(d, 1.5f, 0, 1.0f, 1500));   // pause écoulée
}

void test_secousse_des_le_demarrage() {
  DetecteurSecousse d;  // aucune secousse avant : pas de pause à respecter, même à t = 0
  TEST_ASSERT_TRUE(detecterSecousse(d, 0, 0, 2.0f, 0));
}

// ---------- Lancement ----------
int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_bcd2dec);
  RUN_TEST(test_bcd_aller_retour);
  RUN_TEST(test_carte_a_plat);
  RUN_TEST(test_carte_sur_le_cote);
  RUN_TEST(test_inclinaison_45);
  RUN_TEST(test_reference_capteur_a_l_endroit);
  RUN_TEST(test_reference_capteur_retourne);
  RUN_TEST(test_reference_corrige_le_decalage);
  RUN_TEST(test_moyenne_stable_carte_immobile);
  RUN_TEST(test_moyenne_stable_ignore_l_oscillation_du_demarrage);
  RUN_TEST(test_moyenne_stable_recommence_si_la_carte_bouge);
  RUN_TEST(test_rms_silence);
  RUN_TEST(test_rms_separe_les_canaux);
  RUN_TEST(test_voix_depuis_micros);
  RUN_TEST(test_parole_puis_silence);
  RUN_TEST(test_parole_personne_et_maximum);
  RUN_TEST(test_bouche_volume_autour);
  RUN_TEST(test_bouche_ouverture);
  RUN_TEST(test_dbfs);
  RUN_TEST(test_jour_semaine);
  RUN_TEST(test_analyser_date_valide);
  RUN_TEST(test_analyser_date_refusee);
  RUN_TEST(test_balle_rebondit_a_gauche);
  RUN_TEST(test_balle_rebondit_dans_un_coin);
  RUN_TEST(test_balle_ne_sort_jamais);
  RUN_TEST(test_secousse_repos_ignore);
  RUN_TEST(test_secousse_detectee);
  RUN_TEST(test_secousse_une_seule_par_pause);
  RUN_TEST(test_secousse_des_le_demarrage);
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
