// Tests de la suite des arènes d'Arène Combat (pio test -e native)
#include <unity.h>

#include <cstring>

#include "arenes.h"

using namespace arenecombat;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t GRAINE = 12345;
constexpr int NB_ARENES = 200;

Monde monde;
Arene arenes[2];  // précédente et courante (une arène pèse 4 Ko)

// Prépare la suite et appelle f(a, precedente) pour chaque arène
template <typename F>
void parcourir(uint32_t graine, int nb, F f) {
  monde.initialiser(graine);
  for (int n = 0; n < nb; n++) {
    Arene& a = arenes[n & 1];
    const Arene* p = n == 0 ? nullptr : &arenes[(n - 1) & 1];
    preparerArene(monde, graine, p, a);
    f(a, p);
  }
}
}  // namespace

void test_passage_toujours() {
  int pistes = 0;
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene*) {
    TEST_ASSERT_TRUE_MESSAGE(passage(a), "pas de passage");
    if (a.piste) pistes++;
  });
  // La piste reste une exception
  TEST_ASSERT_LESS_THAN(NB_ARENES / 4, pistes);
}

void test_entree_egale_sortie_precedente() {
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene* p) {
    if (!p) {
      TEST_ASSERT_EQUAL(GAUCHE, a.entree.bord);
      return;
    }
    TEST_ASSERT_EQUAL((p->sortie.bord + 2) & 3, a.entree.bord);
    TEST_ASSERT_EQUAL(p->sortie.centre, a.entree.centre);
    TEST_ASSERT_NOT_EQUAL(a.entree.bord, a.sortie.bord);
    TEST_ASSERT_NOT_EQUAL(GAUCHE, a.sortie.bord);
    // Collée à la précédente du côté de la sortie
    const int di = (int)(a.ci - p->ci), dj = (int)(a.cj - p->cj);
    if (p->sortie.bord == DROITE) TEST_ASSERT_TRUE(di == CASES_ARENE && dj == 0);
    if (p->sortie.bord == BAS) TEST_ASSERT_TRUE(di == 0 && dj == CASES_ARENE);
    if (p->sortie.bord == HAUT) TEST_ASSERT_TRUE(di == 0 && dj == -CASES_ARENE);
  });
}

void test_jamais_deux_fois_au_meme_endroit() {
  static int32_t vus[NB_ARENES][2];
  int nb = 0;
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene*) {
    for (int k = 0; k < nb; k++) TEST_ASSERT_FALSE(vus[k][0] == a.ci && vus[k][1] == a.cj);
    vus[nb][0] = a.ci;
    vus[nb][1] = a.cj;
    nb++;
  });
}

void test_departs_libres() {
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene*) {
    for (const Place& p : a.departs) {
      for (int dy = -4; dy <= 4; dy += 2)
        for (int dx = -4; dx <= 4; dx += 2) TEST_ASSERT_TRUE(a.libre(p.x + dx, p.y + dy));
    }
    // Côte à côte, pas l'une sur l'autre
    const float dx = a.departs[0].x - a.departs[1].x, dy = a.departs[0].y - a.departs[1].y;
    TEST_ASSERT_TRUE(dx * dx + dy * dy >= 9 * 9);
  });
}

void test_murs_et_ouvertures() {
  parcourir(GRAINE, 20, [&](const Arene& a, const Arene*) {
    // Coins : mur
    TEST_ASSERT_EQUAL(MUR, a.cellule(a.x0() + 1, a.y0() + 1));
    TEST_ASSERT_EQUAL(MUR, a.cellule(a.x0() + COTE_ARENE - 1, a.y0() + COTE_ARENE - 1));
    // Hors de l'arène : mur
    TEST_ASSERT_EQUAL(MUR, a.cellule(a.x0() - 1, a.y0() + 64));
    // Milieu de l'entrée : pas de mur
    float x = a.x0(), y = a.y0();
    switch (a.entree.bord) {
      case HAUT: x += a.entree.centre; y += 1; break;
      case BAS: x += a.entree.centre; y += COTE_ARENE - 1; break;
      case DROITE: x += COTE_ARENE - 1; y += a.entree.centre; break;
      default: x += 1; y += a.entree.centre; break;
    }
    TEST_ASSERT_NOT_EQUAL(MUR, a.cellule(x, y));
  });
}

void test_meme_graine_memes_arenes() {
  static Ouverture sorties[50];
  static uint32_t sommes[50];
  int n = 0;
  auto somme = [](const Arene& a) {
    uint32_t s = 0;
    for (int k = 0; k < COTE_GRILLE * COTE_GRILLE; k++) s = s * 31 + a.grille[k];
    return s;
  };
  parcourir(GRAINE, 50, [&](const Arene& a, const Arene*) {
    sorties[n] = a.sortie;
    sommes[n++] = somme(a);
  });
  n = 0;
  parcourir(GRAINE, 50, [&](const Arene& a, const Arene*) {
    TEST_ASSERT_EQUAL(sorties[n].bord, a.sortie.bord);
    TEST_ASSERT_EQUAL(sorties[n].centre, a.sortie.centre);
    TEST_ASSERT_EQUAL_UINT32(sommes[n++], somme(a));
  });
  // Une autre graine donne une autre suite
  int differences = 0;
  n = 0;
  parcourir(GRAINE + 1, 50, [&](const Arene& a, const Arene*) {
    if (a.sortie.bord != sorties[n].bord || a.sortie.centre != sorties[n].centre) differences++;
    n++;
  });
  TEST_ASSERT_GREATER_THAN(10, differences);
}

void test_autres_graines() {
  for (uint32_t g = 1; g <= 5; g++)
    parcourir(g * 7919, 60, [&](const Arene& a, const Arene*) { TEST_ASSERT_TRUE(passage(a)); });
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_passage_toujours);
  RUN_TEST(test_entree_egale_sortie_precedente);
  RUN_TEST(test_jamais_deux_fois_au_meme_endroit);
  RUN_TEST(test_departs_libres);
  RUN_TEST(test_murs_et_ouvertures);
  RUN_TEST(test_meme_graine_memes_arenes);
  RUN_TEST(test_autres_graines);
  return UNITY_END();
}
