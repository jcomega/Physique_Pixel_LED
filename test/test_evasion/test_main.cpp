// Tests unitaires de lib/evasion (terrain avec quelques murs, bille, ennemi sensible au bruit).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cmath>
#include <cstdio>

#include "evasion.h"

using namespace evasion;

void setUp() {}
void tearDown() {}

namespace {
// Nombre de cases atteintes depuis une case, par les passages ouverts
int casesAtteintes(const Terrain& t, int x0, int y0) {
  bool vu[8][8] = {};
  int file[64][2], debut = 0, fin = 0;
  file[fin][0] = x0;
  file[fin++][1] = y0;
  vu[y0][x0] = true;
  const struct { Direction d; int dx, dy; } voisins[] = {
      {labyrinthe::HAUT, 0, -1}, {labyrinthe::DROITE, 1, 0}, {labyrinthe::BAS, 0, 1}, {labyrinthe::GAUCHE, -1, 0}};
  while (debut < fin) {
    const int x = file[debut][0], y = file[debut++][1];
    for (const auto& v : voisins) {
      const int nx = x + v.dx, ny = y + v.dy;
      if (nx < 0 || ny < 0 || nx >= 8 || ny >= 8 || vu[ny][nx] || t.lab.mur(x, y, v.d)) continue;
      vu[ny][nx] = true;
      file[fin][0] = nx;
      file[fin++][1] = ny;
    }
  }
  return fin;
}

int mursInterieurs(const Terrain& t) {
  int n = 0;
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++) {
      if (x < 7 && t.lab.mur(x, y, labyrinthe::DROITE)) n++;
      if (y < 7 && t.lab.mur(x, y, labyrinthe::BAS)) n++;
    }
  return n;
}
}  // namespace

void test_terrain_ouvert_et_sortie_atteignable() {
  for (int dens = 0; dens < NB_DENSITES; dens++) {
    for (uint32_t graine = 1; graine <= 50; graine++) {
      static Terrain t;
      t.creer(graine, (Densite)dens);
      TEST_ASSERT_EQUAL(64, casesAtteintes(t, 4, 4));  // tout est relié, la sortie aussi
      TEST_ASSERT_FALSE(t.lab.mur(t.lab.sortieX(), t.lab.sortieY(), t.cote));
      TEST_ASSERT_TRUE(t.fin - t.debut >= 13);          // ouverture de 15 px (14 dans la dernière case)
      TEST_ASSERT_TRUE(t.nbMurs <= MAX_MURS);
      // Centre dégagé : la bille au départ ne touche rien
      Bille b;
      placerBille(b);
      TEST_ASSERT_FALSE(t.touche(b.x, b.y, RAYON_BILLE));
    }
  }
}

void test_densite() {
  // Un labyrinthe parfait de 8 x 8 a 49 murs intérieurs ; on en garde beaucoup moins
  int total[NB_DENSITES] = {};
  for (int dens = 0; dens < NB_DENSITES; dens++) {
    for (uint32_t graine = 1; graine <= 50; graine++) {
      static Terrain t;
      t.creer(graine, (Densite)dens);
      total[dens] += mursInterieurs(t);
    }
  }
  TEST_ASSERT_TRUE(total[PEU] < total[MOYEN] && total[MOYEN] < total[BEAUCOUP]);
  TEST_ASSERT_TRUE(total[BEAUCOUP] / 50 <= 30);
  TEST_ASSERT_TRUE(total[PEU] / 50 >= 5);
}

void test_meme_graine_meme_terrain() {
  static Terrain a, b;
  a.creer(1234, MOYEN);
  b.creer(1234, MOYEN);
  TEST_ASSERT_EQUAL(a.nbMurs, b.nbMurs);
  for (int i = 0; i < a.nbMurs; i++) TEST_ASSERT_EQUAL(a.murs[i].x0 + a.murs[i].y1 * 256, b.murs[i].x0 + b.murs[i].y1 * 256);
}

void test_bille_ne_traverse_jamais_un_mur() {
  for (int dens = 0; dens < NB_DENSITES; dens++) {
    for (uint32_t graine = 1; graine <= 5; graine++) {
      static Terrain t;
      t.creer(graine, (Densite)dens);
      Bille b;
      placerBille(b);
      uint32_t hasard = graine * 7919 + dens;
      float ax = 0, ay = 0;
      for (int i = 0; i < 20000 && !b.sortie; i++) {
        if (i % 40 == 0) {  // nouvelle inclinaison au hasard
          hasard = hasard * 1103515245u + 12345u;
          ax = ((int)(hasard >> 16) % 200 - 100) / 250.0f;
          hasard = hasard * 1103515245u + 12345u;
          ay = ((int)(hasard >> 16) % 200 - 100) / 250.0f;
        }
        b.vx = std::fmax(-3.0f, std::fmin(3.0f, b.vx + ax));
        b.vy = std::fmax(-3.0f, std::fmin(3.0f, b.vy + ay));
        avancerBille(b, t, 1.0f + (i % 3) * 0.5f);
        if (!b.sortie && t.touche(b.x, b.y, RAYON_BILLE - 1e-3f)) {
          char message[96];
          snprintf(message, sizeof(message), "densite %d graine %u pas %d : bille en (%.2f, %.2f)", dens, graine, i,
                   b.x, b.y);
          TEST_FAIL_MESSAGE(message);
        }
      }
    }
  }
}

void test_bille_arretee_par_le_cadre() {
  static Terrain t;
  t.creer(3, PEU);
  Bille b;
  placerBille(b);
  // Poussée vers chacun des 3 bords sans sortie : elle ne sort pas
  const Direction cotes[4] = {labyrinthe::HAUT, labyrinthe::DROITE, labyrinthe::BAS, labyrinthe::GAUCHE};
  for (Direction c : cotes) {
    if (c == t.cote) continue;
    placerBille(b);
    for (int i = 0; i < 400; i++) {
      b.vx = (c == labyrinthe::DROITE) ? 2.0f : (c == labyrinthe::GAUCHE ? -2.0f : 0);
      b.vy = (c == labyrinthe::BAS) ? 2.0f : (c == labyrinthe::HAUT ? -2.0f : 0);
      avancerBille(b, t);
    }
    TEST_ASSERT_FALSE(b.sortie);
  }
}

void test_bille_sort_par_l_ouverture() {
  static Terrain t;
  t.creer(11, PEU);
  // Bille posée dans la case de sortie, poussée vers l'extérieur
  Bille b;
  placerBille(b);
  b.x = t.geo.centre(t.lab.sortieX());
  b.y = t.geo.centre(t.lab.sortieY());
  for (int i = 0; i < 200 && !b.sortie; i++) {
    b.vx = (t.cote == labyrinthe::DROITE) ? 2.0f : (t.cote == labyrinthe::GAUCHE ? -2.0f : 0);
    b.vy = (t.cote == labyrinthe::BAS) ? 2.0f : (t.cote == labyrinthe::HAUT ? -2.0f : 0);
    avancerBille(b, t);
  }
  TEST_ASSERT_TRUE(b.sortie);
}

void test_vitesse_selon_le_bruit() {
  TEST_ASSERT_EQUAL_FLOAT(0, vitesseEnnemi(-60, -50));  // sous le seuil : immobile
  TEST_ASSERT_EQUAL_FLOAT(0, vitesseEnnemi(-50, -50));
  const float v1 = vitesseEnnemi(-45, -50), v2 = vitesseEnnemi(-35, -50);
  TEST_ASSERT_TRUE(v1 > 0 && v2 > v1);  // plus de bruit, plus vite
  TEST_ASSERT_EQUAL_FLOAT(VITESSE_MAX_ENNEMI, vitesseEnnemi(-20, -50));
}

void test_ennemi_immobile_sans_bruit() {
  static Terrain t;
  t.creer(7, MOYEN);
  Ennemi e;
  placerEnnemi(e, t);
  Bille b;
  placerBille(b);
  const float x0 = e.x, y0 = e.y;
  for (int i = 0; i < 200; i++) avancerEnnemi(e, t, b, vitesseEnnemi(-70, -50));
  TEST_ASSERT_EQUAL_FLOAT(x0, e.x);
  TEST_ASSERT_EQUAL_FLOAT(y0, e.y);
}

void test_ennemi_contourne_les_murs_et_attrape() {
  // Bille immobile au centre : l'ennemi la rejoint par le chemin, sans jamais toucher un mur
  for (int dens = 0; dens < NB_DENSITES; dens++) {
    for (uint32_t graine = 1; graine <= 30; graine++) {
      static Terrain t;
      t.creer(graine, (Densite)dens);
      Ennemi e;
      placerEnnemi(e, t);
      TEST_ASSERT_FALSE(t.touche(e.x, e.y, RAYON_ENNEMI));
      Bille b;
      placerBille(b);
      int images = 0;
      while (!attrape(b, e) && images < 2000) {
        avancerEnnemi(e, t, b, VITESSE_MAX_ENNEMI);
        TEST_ASSERT_FALSE(t.touche(e.x, e.y, RAYON_ENNEMI - 1e-3f));
        images++;
      }
      if (!attrape(b, e)) {
        char message[96];
        snprintf(message, sizeof(message), "densite %d graine %u : ennemi bloque en (%.1f, %.1f)", dens, graine, e.x,
                 e.y);
        TEST_FAIL_MESSAGE(message);
      }
    }
  }
}

void test_ennemi_a_cote_de_la_sortie() {
  for (uint32_t graine = 1; graine <= 100; graine++) {
    static Terrain t;
    t.creer(graine, BEAUCOUP);
    Ennemi e;
    placerEnnemi(e, t);
    // Dans une case du bord, voisine de la case de sortie
    const int ex = t.caseDe(e.x), ey = t.caseDe(e.y);
    const int ecart = std::abs(ex - t.lab.sortieX()) + std::abs(ey - t.lab.sortieY());
    TEST_ASSERT_EQUAL(1, ecart);
    TEST_ASSERT_TRUE(ex == 0 || ey == 0 || ex == 7 || ey == 7);
  }
}

void test_plusieurs_ennemis_pres_de_la_sortie() {
  for (uint32_t graine = 1; graine <= 100; graine++) {
    static Terrain t;
    t.creer(graine, BEAUCOUP);
    Ennemi e[MAX_ENNEMIS];
    for (int r = 0; r < MAX_ENNEMIS; r++) {
      placerEnnemi(e[r], t, r);
      TEST_ASSERT_FALSE(t.touche(e[r].x, e[r].y, RAYON_ENNEMI));  // centre d'une case : jamais dans un mur
      const int ex = t.caseDe(e[r].x), ey = t.caseDe(e[r].y);
      const int ecart = std::abs(ex - t.lab.sortieX()) + std::abs(ey - t.lab.sortieY());
      TEST_ASSERT_TRUE(ecart >= 1 && ecart <= 2);  // près de la sortie, jamais dessus
      for (int a = 0; a < r; a++) TEST_ASSERT_FALSE(e[a].x == e[r].x && e[a].y == e[r].y);  // places différentes
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_terrain_ouvert_et_sortie_atteignable);
  RUN_TEST(test_densite);
  RUN_TEST(test_meme_graine_meme_terrain);
  RUN_TEST(test_bille_ne_traverse_jamais_un_mur);
  RUN_TEST(test_bille_arretee_par_le_cadre);
  RUN_TEST(test_bille_sort_par_l_ouverture);
  RUN_TEST(test_vitesse_selon_le_bruit);
  RUN_TEST(test_ennemi_immobile_sans_bruit);
  RUN_TEST(test_ennemi_contourne_les_murs_et_attrape);
  RUN_TEST(test_ennemi_a_cote_de_la_sortie);
  RUN_TEST(test_plusieurs_ennemis_pres_de_la_sortie);
  return UNITY_END();
}
