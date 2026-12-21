// Tests unitaires de lib/telecommande (lecture des trames, flèches, bouton, levier, silence).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <initializer_list>

#include "telecommande.h"

using namespace telecommande;

void setUp() {}
void tearDown() {}

// Trame comme l'envoie telecommande/pixelled.py (struct "<2sBB5hHB")
static void fabriquer(uint8_t* d, uint8_t numero, const int16_t axes[5], uint16_t inter, uint8_t boutons) {
  d[0] = 'P';
  d[1] = 'X';
  d[2] = 1;
  d[3] = numero;
  for (int i = 0; i < 5; i++) {
    d[4 + 2 * i] = (uint8_t)(axes[i] & 0xFF);
    d[5 + 2 * i] = (uint8_t)((uint16_t)axes[i] >> 8);
  }
  d[14] = (uint8_t)(inter & 0xFF);
  d[15] = (uint8_t)(inter >> 8);
  d[16] = boutons;
}

// Trame au repos, avec le joystick gauche en (x, y), le levier et le bouton donnés
static Trame trame(uint8_t numero, int16_t x = 0, int16_t y = 0, int16_t levier = 0, bool bouton = false) {
  Trame t;
  t.numero = numero;
  t.axes[JOY_G_X] = x;
  t.axes[JOY_G_Y] = y;
  t.axes[LEVIER] = levier;
  t.boutons = bouton ? 1 : 0;
  return t;
}

void test_lire_une_trame() {
  const int16_t axes[5] = {-1975, 2115, 1, -2048, 300};
  uint8_t d[TAILLE_TRAME];
  fabriquer(d, 42, axes, 2290, 1);
  Trame t;
  TEST_ASSERT_TRUE(lire(d, sizeof(d), t));
  TEST_ASSERT_EQUAL(42, t.numero);
  for (int i = 0; i < 5; i++) TEST_ASSERT_EQUAL(axes[i], t.axes[i]);
  TEST_ASSERT_EQUAL(2290, t.interrupteur);
  TEST_ASSERT_EQUAL(1, t.boutons);
}

void test_refuser_les_trames_etrangeres() {
  const int16_t axes[5] = {};
  uint8_t d[TAILLE_TRAME];
  Trame t;
  fabriquer(d, 0, axes, 0, 0);
  TEST_ASSERT_FALSE(lire(d, sizeof(d) - 1, t));  // taille
  d[2] = 2;
  TEST_ASSERT_FALSE(lire(d, sizeof(d), t));  // version
  d[2] = 1;
  d[0] = 'Q';
  TEST_ASSERT_FALSE(lire(d, sizeof(d), t));  // signature
  TEST_ASSERT_FALSE(lire(nullptr, sizeof(d), t));
}

void test_sens_des_fleches() {
  Interprete it;
  // Gauche = X positif, droite = X négatif, haut = Y négatif, bas = Y positif
  TEST_ASSERT_EQUAL(FLECHE_GAUCHE, it.recevoir(trame(0, 2000, 0), 0).appuyees);
  TEST_ASSERT_EQUAL(FLECHE_GAUCHE, it.recevoir(trame(1, 0, 0), 20).relachees);
  TEST_ASSERT_EQUAL(FLECHE_DROITE, it.recevoir(trame(2, -2000, 0), 40).appuyees);
  it.recevoir(trame(3), 60);
  TEST_ASSERT_EQUAL(FLECHE_HAUT, it.recevoir(trame(4, 0, -2000), 80).appuyees);
  it.recevoir(trame(5), 100);
  TEST_ASSERT_EQUAL(FLECHE_BAS, it.recevoir(trame(6, 0, 2000), 120).appuyees);
}

void test_hysteresis_des_fleches() {
  Interprete it;
  TEST_ASSERT_EQUAL(0, it.recevoir(trame(0, 0, 1100), 0).appuyees);  // sous le seuil d'appui
  Sortie s = it.recevoir(trame(1, 0, 1300), 20);
  TEST_ASSERT_EQUAL(FLECHE_BAS, s.appuyees);
  TEST_ASSERT_EQUAL(FLECHE_BAS, s.maintenues);
  s = it.recevoir(trame(2, 0, 800), 40);  // entre les deux seuils : reste enfoncée, pas de nouvel appui
  TEST_ASSERT_EQUAL(0, s.appuyees);
  TEST_ASSERT_EQUAL(0, s.relachees);
  TEST_ASSERT_EQUAL(FLECHE_BAS, s.maintenues);
  s = it.recevoir(trame(3, 0, 1500), 60);
  TEST_ASSERT_EQUAL(0, s.appuyees);  // toujours le même appui
  s = it.recevoir(trame(4, 0, 500), 80);
  TEST_ASSERT_EQUAL(FLECHE_BAS, s.relachees);
  TEST_ASSERT_EQUAL(0, s.maintenues);
  TEST_ASSERT_EQUAL(0, it.recevoir(trame(5, 0, 1000), 100).appuyees);  // il faut repasser le seuil d'appui
}

void test_diagonale_deux_fleches() {
  Interprete it;
  const Sortie s = it.recevoir(trame(0, -1500, -1500), 0);
  TEST_ASSERT_EQUAL(FLECHE_DROITE | FLECHE_HAUT, s.appuyees);
}

void test_bouton_court_valider_au_relachement() {
  Interprete it;
  Sortie s = it.recevoir(trame(0, 0, 0, 0, true), 0);
  TEST_ASSERT_FALSE(s.valider);
  s = it.recevoir(trame(1, 0, 0, 0, true), 500);
  TEST_ASSERT_FALSE(s.valider);
  s = it.recevoir(trame(2), 520);
  TEST_ASSERT_TRUE(s.valider);
  TEST_ASSERT_FALSE(s.menu);
  TEST_ASSERT_FALSE(it.recevoir(trame(3), 540).valider);  // une seule fois
}

void test_bouton_long_menu_sans_valider() {
  Interprete it;
  it.recevoir(trame(0, 0, 0, 0, true), 1000);
  TEST_ASSERT_FALSE(it.recevoir(trame(1, 0, 0, 0, true), 2980).menu);
  TEST_ASSERT_TRUE(it.recevoir(trame(2, 0, 0, 0, true), 3000).menu);  // 2 s : tout de suite
  TEST_ASSERT_FALSE(it.recevoir(trame(3, 0, 0, 0, true), 5000).menu);  // une seule fois
  const Sortie s = it.recevoir(trame(4), 5020);
  TEST_ASSERT_FALSE(s.valider);  // relâché après Menu : pas de Valider
  TEST_ASSERT_FALSE(s.menu);
}

void test_levier_de_une_fois_par_poussee() {
  Interprete it;
  TEST_ASSERT_FALSE(it.recevoir(trame(0, 0, 0, 1400), 0).de);
  TEST_ASSERT_TRUE(it.recevoir(trame(1, 0, 0, 2100), 20).de);
  TEST_ASSERT_FALSE(it.recevoir(trame(2, 0, 0, 2100), 40).de);
  TEST_ASSERT_FALSE(it.recevoir(trame(3, 0, 0, 1000), 60).de);  // pas encore réarmé
  TEST_ASSERT_FALSE(it.recevoir(trame(4, 0, 0, 2100), 80).de);
  it.recevoir(trame(5, 0, 0, 0), 100);                           // réarmé
  TEST_ASSERT_TRUE(it.recevoir(trame(6, 0, 0, 2100), 120).de);
  TEST_ASSERT_FALSE(it.recevoir(trame(7, 0, 0, -1890), 140).de);  // vers le bas : rien
}

void test_silence_relache_tout() {
  Interprete it;
  it.recevoir(trame(0, 2000, 2000, 0, true), 0);
  TEST_ASSERT_TRUE(it.active());
  Sortie s = it.silence(400);  // pas encore
  TEST_ASSERT_EQUAL(0, s.relachees);
  TEST_ASSERT_TRUE(it.active());
  s = it.silence(500);
  TEST_ASSERT_EQUAL(FLECHE_GAUCHE | FLECHE_BAS, s.relachees);
  TEST_ASSERT_FALSE(s.valider);  // bouton tenu pendant la coupure : rien
  TEST_ASSERT_FALSE(it.active());
  TEST_ASSERT_EQUAL(0, it.silence(1000).relachees);  // une seule fois
  // Retour des trames, tout au repos : rien
  s = it.recevoir(trame(50), 1200);
  TEST_ASSERT_EQUAL(0, s.appuyees | s.relachees);
  TEST_ASSERT_FALSE(s.valider);
}

void test_trames_perdues() {
  Interprete it;
  it.recevoir(trame(254), 0);
  it.recevoir(trame(255), 20);
  it.recevoir(trame(2), 40);  // 0 et 1 perdues (passage par 255)
  TEST_ASSERT_EQUAL(2, it.perdues());
  TEST_ASSERT_EQUAL(3, it.recues());
  it.silence(1000);
  it.recevoir(trame(100), 1100);  // après un silence : pas compté comme pertes
  TEST_ASSERT_EQUAL(2, it.perdues());
}

void test_doublon_ignore() {
  Interprete it;
  it.recevoir(trame(10), 0);
  const Sortie s = it.recevoir(trame(10, 2000, 0, 2100, true), 20);  // même numéro : ignorée
  TEST_ASSERT_EQUAL(0, s.appuyees);
  TEST_ASSERT_FALSE(s.de);
  TEST_ASSERT_EQUAL(0, it.perdues());  // et pas 255
  TEST_ASSERT_EQUAL(1, it.recues());
  it.recevoir(trame(11), 40);
  TEST_ASSERT_EQUAL(0, it.perdues());
}

void test_normaliser() {
  TEST_ASSERT_EQUAL_FLOAT(0, normaliser(0));
  TEST_ASSERT_EQUAL_FLOAT(0, normaliser(150));   // zone morte
  TEST_ASSERT_EQUAL_FLOAT(0, normaliser(-60));   // dérive au repos
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, normaliser(1025));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.5f, normaliser(-1025));
  TEST_ASSERT_EQUAL_FLOAT(1, normaliser(1900));
  TEST_ASSERT_EQUAL_FLOAT(1, normaliser(2115));  // au-delà : 1
  TEST_ASSERT_EQUAL_FLOAT(-1, normaliser(-2048));
}

void test_sens_des_axes_analogiques() {
  Trame t;
  t.axes[JOY_G_X] = 2000;   // joystick gauche vers la gauche
  t.axes[JOY_G_Y] = -2000;  // vers le haut
  t.axes[LEVIER] = 2200;    // levier vers le haut
  t.axes[JOY_D_X] = -2000;  // joystick droit vers la droite
  t.axes[JOY_D_Y] = 2000;   // vers le bas
  const Analogique a = analogique(t);
  TEST_ASSERT_EQUAL_FLOAT(-1, a.gx);
  TEST_ASSERT_EQUAL_FLOAT(-1, a.gy);
  TEST_ASSERT_EQUAL_FLOAT(1, a.levier);
  TEST_ASSERT_EQUAL_FLOAT(1, a.dx);
  TEST_ASSERT_EQUAL_FLOAT(1, a.dy);
}

void test_trame_plus_recente_que_la_verification() {
  Interprete it;
  it.recevoir(trame(0), 1000);
  const Sortie s = it.silence(990);  // heure lue juste avant l'arrivée de la trame
  TEST_ASSERT_TRUE(it.active());     // pas de faux silence
  TEST_ASSERT_EQUAL(0, s.relachees);
}

// Levier des jeux : une action par poussée, même quand le levier s'arrête loin du milieu
namespace {
int compter(Poussees& p, std::initializer_list<float> valeurs, int& haut, int& bas) {
  int n = 0;
  for (float v : valeurs) {
    const int r = p.lire(v);
    haut += r > 0;
    bas += r < 0;
    n += r != 0;
  }
  return n;
}
}  // namespace

void test_poussees_du_levier() {
  int haut = 0, bas = 0;
  Poussees p;
  // Levier qui revient au milieu : une action par poussée, tenu = une seule
  TEST_ASSERT_EQUAL(2, compter(p, {0, 0.5f, 0.9f, 1, 0.95f, 1, 0.1f, 0, 0.8f, 1, 0}, haut, bas));
  TEST_ASSERT_EQUAL(2, haut);
  // Levier qui reste vers le bas entre deux poussées (cas relevé sur la table) : chaque poussée compte
  haut = bas = 0;
  p.oublier();
  TEST_ASSERT_EQUAL(4, compter(p, {-1, -0.45f, -1, -0.5f, -0.67f, -1, -0.4f, -0.35f, -0.82f, -0.5f}, haut, bas));
  TEST_ASSERT_EQUAL(4, bas);
  // Tenu avec de petites secousses : une seule action
  haut = bas = 0;
  p.oublier();
  TEST_ASSERT_EQUAL(1, compter(p, {-1, -0.9f, -1, -0.85f, -1, -0.92f}, haut, bas));
  // Petit relâchement sans repousser assez : rien de plus
  TEST_ASSERT_EQUAL(0, compter(p, {-0.7f, -0.75f, -0.62f}, haut, bas));
  // Vers le haut juste après : compte
  haut = bas = 0;
  TEST_ASSERT_EQUAL(1, compter(p, {0, 0.7f}, haut, bas));
  TEST_ASSERT_EQUAL(1, haut);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_lire_une_trame);
  RUN_TEST(test_refuser_les_trames_etrangeres);
  RUN_TEST(test_sens_des_fleches);
  RUN_TEST(test_hysteresis_des_fleches);
  RUN_TEST(test_diagonale_deux_fleches);
  RUN_TEST(test_bouton_court_valider_au_relachement);
  RUN_TEST(test_bouton_long_menu_sans_valider);
  RUN_TEST(test_levier_de_une_fois_par_poussee);
  RUN_TEST(test_silence_relache_tout);
  RUN_TEST(test_trames_perdues);
  RUN_TEST(test_doublon_ignore);
  RUN_TEST(test_normaliser);
  RUN_TEST(test_sens_des_axes_analogiques);
  RUN_TEST(test_trame_plus_recente_que_la_verification);
  RUN_TEST(test_poussees_du_levier);
  return UNITY_END();
}
