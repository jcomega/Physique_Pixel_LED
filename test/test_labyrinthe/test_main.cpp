// Tests unitaires de lib/labyrinthe (génération, géométrie, bille).
// Sur le Mac : pio test -e native   |   Sur la carte : pio test -e diag_capteurs
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "labyrinthe.h"

using namespace labyrinthe;

void setUp() {}
void tearDown() {}

namespace {
const int TAILLES_PX[] = {8, 9, 10};

// Nombre de cases atteintes depuis le départ en passant par les murs ouverts
int casesAtteintes(const Labyrinthe& l) {
  const int n = l.cases();
  bool vu[TAILLE_MAX][TAILLE_MAX] = {};
  int file[TAILLE_MAX * TAILLE_MAX][2];
  int debut = 0, fin = 0;
  file[fin][0] = l.departX();
  file[fin++][1] = l.departY();
  vu[l.departY()][l.departX()] = true;
  while (debut < fin) {
    const int x = file[debut][0], y = file[debut++][1];
    const struct { Direction d; int dx, dy; } voisins[] = {{HAUT, 0, -1}, {DROITE, 1, 0}, {BAS, 0, 1}, {GAUCHE, -1, 0}};
    for (const auto& v : voisins) {
      const int nx = x + v.dx, ny = y + v.dy;
      if (nx < 0 || ny < 0 || nx >= n || ny >= n || vu[ny][nx] || l.mur(x, y, v.d)) continue;
      vu[ny][nx] = true;
      file[fin][0] = nx;
      file[fin++][1] = ny;
    }
  }
  return fin;
}

// Pixels de murs à l'écran (murs présents + tous les poteaux), comme le jeu les dessine
void pixelsMurs(const Labyrinthe& l, const Geometrie& g, bool murs[PIXELS_ECRAN][PIXELS_ECRAN]) {
  memset(murs, 0, PIXELS_ECRAN * PIXELS_ECRAN);
  const int n = l.cases();
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      const int x0 = g.bord(x), x1 = g.bord(x + 1), y0 = g.bord(y), y1 = g.bord(y + 1);
      for (int i = x0; i <= x1; i++) {
        if (l.mur(x, y, HAUT)) murs[y0][i] = true;
        if (l.mur(x, y, BAS)) murs[y1][i] = true;
      }
      for (int j = y0; j <= y1; j++) {
        if (l.mur(x, y, GAUCHE)) murs[j][x0] = true;
        if (l.mur(x, y, DROITE)) murs[j][x1] = true;
      }
    }
  }
  for (int j = 0; j <= n; j++)
    for (int i = 0; i <= n; i++) murs[g.bord(j)][g.bord(i)] = true;
}

// La bille (carré de demi-côté R) touche-t-elle un pixel de mur ?
bool billeDansUnMur(const Bille& b, const Geometrie& g, bool murs[PIXELS_ECRAN][PIXELS_ECRAN]) {
  const float R = g.rayonBille() + 0.5f, e = 1e-3f;
  for (int j = (int)std::floor(b.y - R + e); j < (int)std::ceil(b.y + R - e); j++)
    for (int i = (int)std::floor(b.x - R + e); i < (int)std::ceil(b.x + R - e); i++)
      if (i >= 0 && j >= 0 && i < PIXELS_ECRAN && j < PIXELS_ECRAN && murs[j][i]) return true;
  return false;
}
}  // namespace

// ---------- Géométrie ----------
void test_geometrie() {
  Geometrie g8 = Geometrie::pour(8), g9 = Geometrie::pour(9), g10 = Geometrie::pour(10);
  TEST_ASSERT_EQUAL(16, g8.cases);
  TEST_ASSERT_EQUAL(14, g9.cases);
  TEST_ASSERT_EQUAL(12, g10.cases);
  TEST_ASSERT_EQUAL(127, g8.bord(16));  // 129 px nécessaires : dernier mur ramené à 127
  TEST_ASSERT_EQUAL(126, g9.bord(14));
  TEST_ASSERT_EQUAL(3, g10.origine);    // 121 px centrés
  TEST_ASSERT_EQUAL(123, g10.bord(12));
  TEST_ASSERT_EQUAL(2, g8.rayonBille());
  TEST_ASSERT_EQUAL(2, g9.rayonBille());
  TEST_ASSERT_EQUAL(3, g10.rayonBille());
}

// ---------- Génération ----------
void test_labyrinthe_parfait() {
  for (int px : TAILLES_PX) {
    const int n = Geometrie::pour(px).cases;
    for (uint32_t graine = 1; graine <= 50; graine++) {
      Labyrinthe l;
      TEST_ASSERT_TRUE(l.generer(n, graine));
      TEST_ASSERT_EQUAL(n * n, casesAtteintes(l));  // toutes les cases reliées au départ
      // Parfait : exactement n² - 1 passages intérieurs (un seul chemin entre deux cases)
      int passages = 0;
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
          if (x + 1 < n && !l.mur(x, y, DROITE)) passages++;
          if (y + 1 < n && !l.mur(x, y, BAS)) passages++;
          // Murs cohérents entre voisines
          if (x + 1 < n) TEST_ASSERT_EQUAL(l.mur(x, y, DROITE), l.mur(x + 1, y, GAUCHE));
          if (y + 1 < n) TEST_ASSERT_EQUAL(l.mur(x, y, BAS), l.mur(x, y + 1, HAUT));
        }
      TEST_ASSERT_EQUAL(n * n - 1, passages);
    }
  }
}

void test_depart_et_sortie() {
  const int n = 14;
  for (uint32_t graine = 1; graine <= 100; graine++) {
    Labyrinthe l;
    l.generer(n, graine);
    // Départ parmi les 4 cases du centre
    TEST_ASSERT_TRUE(l.departX() == 6 || l.departX() == 7);
    TEST_ASSERT_TRUE(l.departY() == 6 || l.departY() == 7);
    // Une seule ouverture sur le bord : celle de la sortie
    int ouvertures = 0;
    for (int i = 0; i < n; i++) {
      ouvertures += !l.mur(i, 0, HAUT) + !l.mur(i, n - 1, BAS) + !l.mur(0, i, GAUCHE) + !l.mur(n - 1, i, DROITE);
    }
    TEST_ASSERT_EQUAL(1, ouvertures);
    TEST_ASSERT_FALSE(l.mur(l.sortieX(), l.sortieY(), l.sortieCote()));
  }
}

void test_meme_graine_meme_labyrinthe() {
  Labyrinthe a, b, c;
  a.generer(16, 1234);
  b.generer(16, 1234);
  c.generer(16, 1235);
  bool identiques = true, differents = false;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++)
      for (Direction d : {HAUT, DROITE, BAS, GAUCHE}) {
        identiques &= a.mur(x, y, d) == b.mur(x, y, d);
        differents |= a.mur(x, y, d) != c.mur(x, y, d);
      }
  TEST_ASSERT_TRUE(identiques);
  TEST_ASSERT_TRUE(differents);
}

// ---------- Bille ----------
void test_bille_ne_traverse_jamais_un_mur() {
  static bool murs[PIXELS_ECRAN][PIXELS_ECRAN];
  for (int px : TAILLES_PX) {
    const Geometrie g = Geometrie::pour(px);
    for (uint32_t graine = 1; graine <= 5; graine++) {
      Labyrinthe l;
      l.generer(g.cases, graine);
      pixelsMurs(l, g, murs);
      Bille b;
      placerBille(b, l, g);
      TEST_ASSERT_FALSE(billeDansUnMur(b, g, murs));
      uint32_t hasard = graine * 7919;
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
        avancerBille(b, l, g, 1.0f + (i % 3) * 0.5f);  // images de durées variées
        if (!b.sortie && billeDansUnMur(b, g, murs)) {
          char message[96];
          snprintf(message, sizeof(message), "px %d graine %u pas %d : bille en (%.2f, %.2f)", px, graine, i, b.x, b.y);
          TEST_FAIL_MESSAGE(message);
        }
      }
    }
  }
}

void test_bille_arrete_par_un_mur() {
  // 2 x 2 cases fermées : la bille poussée vers la droite reste dans sa case
  const Geometrie g = Geometrie::pour(10);
  Labyrinthe l;
  l.fermer(2);
  l.placer(0, 0, 1, 1, BAS);
  Bille b;
  placerBille(b, l, g);
  for (int i = 0; i < 200; i++) {
    b.vx = 2;
    avancerBille(b, l, g);
  }
  const float R = g.rayonBille() + 0.5f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, g.bord(1) - R, b.x);  // collée au mur
  TEST_ASSERT_FALSE(b.sortie);
}

void test_bille_trouve_la_sortie() {
  // 2 x 2 : départ (0, 0), passage vers (1, 0), sortie à droite de (1, 0)
  const Geometrie g = Geometrie::pour(10);
  Labyrinthe l;
  l.fermer(2);
  l.ouvrir(0, 0, DROITE);
  l.placer(0, 0, 1, 0, DROITE);
  Bille b;
  placerBille(b, l, g);
  for (int i = 0; i < 200 && !b.sortie; i++) {
    b.vx = 1.5f;
    avancerBille(b, l, g);
  }
  TEST_ASSERT_TRUE(b.sortie);
}

void test_coup_de_pouce_dans_un_virage() {
  // Bille décalée de 1 px vers le haut : elle doit quand même passer dans la case de droite
  const Geometrie g = Geometrie::pour(9);
  Labyrinthe l;
  l.fermer(2);
  l.ouvrir(0, 0, DROITE);
  l.placer(0, 0, 1, 1, BAS);
  Bille b;
  placerBille(b, l, g);
  b.y -= 1.0f;
  for (int i = 0; i < 100; i++) {
    b.vx = 1.0f;
    avancerBille(b, l, g);
  }
  TEST_ASSERT_TRUE(b.x > g.bord(1));  // passée dans la case (1, 0)
}

int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_geometrie);
  RUN_TEST(test_labyrinthe_parfait);
  RUN_TEST(test_depart_et_sortie);
  RUN_TEST(test_meme_graine_meme_labyrinthe);
  RUN_TEST(test_bille_ne_traverse_jamais_un_mur);
  RUN_TEST(test_bille_arrete_par_un_mur);
  RUN_TEST(test_bille_trouve_la_sortie);
  RUN_TEST(test_coup_de_pouce_dans_un_virage);
  return UNITY_END();
}

#ifdef ARDUINO
#include <Arduino.h>
void setup() {
  delay(2000);
  lancerTests();
}
void loop() {}
#else
int main() { return lancerTests(); }
#endif
