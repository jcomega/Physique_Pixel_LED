// Tests unitaires de lib/evasion (terrain, bille, ennemi sensible au bruit).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cmath>
#include <cstdio>

#include "evasion.h"

using namespace evasion;

void setUp() {}
void tearDown() {}

void test_sortie_loin_des_coins() {
  bool cotes[16] = {};
  for (uint32_t graine = 0; graine < 200; graine++) {
    const Terrain t = creerTerrain(graine);
    TEST_ASSERT_EQUAL(LARGEUR_SORTIE - 1, t.fin - t.debut);
    TEST_ASSERT_TRUE(t.debut >= 16);
    TEST_ASSERT_TRUE(t.fin <= PIXELS - 1 - 16);
    cotes[t.cote] = true;
  }
  // Les 4 bords sont tirés
  TEST_ASSERT_TRUE(cotes[labyrinthe::HAUT] && cotes[labyrinthe::DROITE] && cotes[labyrinthe::BAS] &&
                   cotes[labyrinthe::GAUCHE]);
}

void test_bille_reste_dans_le_cadre() {
  // Sortie en haut : poussée vers la gauche, la droite et le bas, la bille ne sort jamais
  Terrain t;
  t.cote = labyrinthe::HAUT;
  t.debut = 58;
  t.fin = 69;
  const float vitesses[3][2] = {{-2.5f, 0}, {2.5f, 0}, {0, 2.5f}};
  for (const auto& v : vitesses) {
    Bille b;
    placerBille(b);
    for (int i = 0; i < 300; i++) {
      b.vx = v[0];
      b.vy = v[1];
      avancerBille(b, t);
      TEST_ASSERT_FALSE(b.sortie);
      TEST_ASSERT_TRUE(b.x - RAYON_BILLE >= 1 - 1e-3f && b.x + RAYON_BILLE <= 127 + 1e-3f);
      TEST_ASSERT_TRUE(b.y - RAYON_BILLE >= 1 - 1e-3f && b.y + RAYON_BILLE <= 127 + 1e-3f);
    }
  }
}

void test_bille_sort_par_l_ouverture() {
  Terrain t;
  t.cote = labyrinthe::HAUT;
  t.debut = 58;
  t.fin = 69;
  Bille b;
  placerBille(b);  // x = 64 : en face de l'ouverture
  for (int i = 0; i < 300 && !b.sortie; i++) {
    b.vy = -2.0f;
    avancerBille(b, t);
  }
  TEST_ASSERT_TRUE(b.sortie);
}

void test_bille_pas_en_face_ne_sort_pas() {
  Terrain t;
  t.cote = labyrinthe::GAUCHE;
  t.debut = 20;
  t.fin = 31;
  Bille b;
  placerBille(b);  // y = 64 : loin de l'ouverture
  for (int i = 0; i < 300; i++) {
    b.vx = -2.0f;
    avancerBille(b, t);
  }
  TEST_ASSERT_FALSE(b.sortie);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1 + RAYON_BILLE, b.x);  // collée au bord gauche
}

void test_bille_glisse_le_long_du_bord_jusqu_a_la_sortie() {
  // Collée en haut, elle roule vers la droite puis remonte dans l'ouverture et sort
  Terrain t;
  t.cote = labyrinthe::HAUT;
  t.debut = 90;
  t.fin = 101;
  Bille b;
  placerBille(b);
  for (int i = 0; i < 400 && !b.sortie; i++) {
    b.vy = -1.0f;
    b.vx = b.x < 95.5f ? 0.5f : 0.0f;
    avancerBille(b, t);
  }
  TEST_ASSERT_TRUE(b.sortie);
}

void test_vitesse_selon_le_bruit() {
  TEST_ASSERT_EQUAL_FLOAT(0, vitesseEnnemi(-60, -50));  // sous le seuil : immobile
  TEST_ASSERT_EQUAL_FLOAT(0, vitesseEnnemi(-50, -50));
  const float v1 = vitesseEnnemi(-45, -50), v2 = vitesseEnnemi(-35, -50);
  TEST_ASSERT_TRUE(v1 > 0 && v2 > v1);                   // plus de bruit, plus vite
  TEST_ASSERT_EQUAL_FLOAT(VITESSE_MAX_ENNEMI, vitesseEnnemi(-20, -50));
  TEST_ASSERT_EQUAL_FLOAT(VITESSE_MAX_ENNEMI, vitesseEnnemi(0, -50));
}

void test_ennemi_immobile_sans_bruit_puis_attrape() {
  const Terrain t = creerTerrain(7);
  Ennemi e;
  placerEnnemi(e, t);
  Bille b;
  placerBille(b);
  const float x0 = e.x, y0 = e.y;
  for (int i = 0; i < 200; i++) avancerEnnemi(e, b.x, b.y, vitesseEnnemi(-70, -50));
  TEST_ASSERT_EQUAL_FLOAT(x0, e.x);
  TEST_ASSERT_EQUAL_FLOAT(y0, e.y);
  TEST_ASSERT_FALSE(attrape(b, e));
  int images = 0;
  while (!attrape(b, e) && images < 1000) {
    avancerEnnemi(e, b.x, b.y, vitesseEnnemi(-20, -50));
    images++;
  }
  TEST_ASSERT_TRUE(attrape(b, e));
  TEST_ASSERT_TRUE(images < 60);  // ~60 px à 1,6 px par image
}

void test_ennemi_a_cote_de_la_sortie() {
  for (uint32_t graine = 0; graine < 100; graine++) {
    const Terrain t = creerTerrain(graine);
    Ennemi e;
    placerEnnemi(e, t);
    // Dans le cadre, contre le bord de la sortie, à moins de 2 rayons de l'ouverture
    TEST_ASSERT_TRUE(e.x >= 1 + RAYON_ENNEMI - 1e-3f && e.x <= 127 - RAYON_ENNEMI + 1e-3f);
    TEST_ASSERT_TRUE(e.y >= 1 + RAYON_ENNEMI - 1e-3f && e.y <= 127 - RAYON_ENNEMI + 1e-3f);
    const bool horizontal = t.cote == labyrinthe::HAUT || t.cote == labyrinthe::BAS;
    const float le_long = horizontal ? e.x : e.y;
    const float distance = le_long < t.debut ? t.debut - le_long : le_long - t.fin;
    TEST_ASSERT_TRUE(distance > 0 && distance <= 2 * RAYON_ENNEMI + 2);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sortie_loin_des_coins);
  RUN_TEST(test_bille_reste_dans_le_cadre);
  RUN_TEST(test_bille_sort_par_l_ouverture);
  RUN_TEST(test_bille_pas_en_face_ne_sort_pas);
  RUN_TEST(test_bille_glisse_le_long_du_bord_jusqu_a_la_sortie);
  RUN_TEST(test_vitesse_selon_le_bruit);
  RUN_TEST(test_ennemi_immobile_sans_bruit_puis_attrape);
  RUN_TEST(test_ennemi_a_cote_de_la_sortie);
  return UNITY_END();
}
