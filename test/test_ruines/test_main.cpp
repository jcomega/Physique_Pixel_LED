// Tests des maisons en ruines d'AVENTURE. Sur le Mac : pio test -e native -f test_ruines
#include <unity.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "aventure_partie.h"
#include "tuiles.h"

using namespace aventure;
using namespace pixelroad;

void setUp() {}
void tearDown() {}

namespace {
static Monde monde;
static Decor decor;
static Lave lave;

// Une maison du monde dont le centre n'est pas sous un autre obstacle : la n-ième
bool maison(int n, Objet& sortie) {
  Objet o[MAX_OBJETS];
  for (int32_t j = -12; j <= 12; j++)
    for (int32_t i = -12; i <= 12; i++) {
      const int nb = monde.objets(i, j, o);
      for (int k = 0; k < nb; k++)
        if (Decor::batiment(o[k].type) && n-- == 0) {
          sortie = o[k];
          return true;
        }
    }
  return false;
}
}  // namespace

void test_deux_tirs() {
  monde.initialiser(7, false, true);
  Objet m;
  TEST_ASSERT_TRUE(maison(0, m));
  decor.commencer(monde, m.x, m.y);
  decor.reconstruire();
  TEST_ASSERT_TRUE(decor.arreteObus(m.x, m.y, lave));
  TEST_ASSERT_EQUAL(1, decor.toucherMaison(m.x, m.y, 1));
  TEST_ASSERT_TRUE(decor.arreteObus(m.x, m.y, lave));
  TEST_ASSERT_EQUAL(2, decor.toucherMaison(m.x, m.y, 1));
  TEST_ASSERT_TRUE(decor.estRuine(m.x, m.y));
  TEST_ASSERT_FALSE(decor.arreteObus(m.x, m.y, lave));
  TEST_ASSERT_EQUAL(0, decor.toucherMaison(m.x, m.y, 1));
  int chutes = 0;
  decor.chutes([&](const Objet& o) { chutes += o.x == m.x && o.y == m.y; });
  TEST_ASSERT_EQUAL(1, chutes);
  decor.commencer(monde, m.x, m.y);  // après un dépannage, toujours en ruines
  TEST_ASSERT_TRUE(decor.estRuine(m.x, m.y));
  decor.reconstruire();
  TEST_ASSERT_FALSE(decor.estRuine(m.x, m.y));
}

void test_explosion() {
  monde.initialiser(7, false, true);
  Objet m;
  TEST_ASSERT_TRUE(maison(1, m));
  decor.commencer(monde, m.x, m.y);
  decor.reconstruire();
  TEST_ASSERT_EQUAL(0, decor.demolir(m.x + 60, m.y, 8));
  TEST_ASSERT_GREATER_THAN(0, decor.demolir(m.x + m.demiL + 4, m.y, 8));
  TEST_ASSERT_TRUE(decor.estRuine(m.x, m.y));
}

// Dans la partie : le tank tire deux fois sur une maison, elle tombe et il peut rouler dessus
void test_dans_la_partie() {
  monde.initialiser(7, false, true);
  static Partie partie;
  Base base;
  base.x = base.dx = 1e6f;  // loin : pas de zone de paix ici
  base.y = base.dy = 1e6f;
  int tombees = 0, essais = 0;
  Objet m;
  for (int n = 0; n < 40 && tombees < 3; n++) {
    if (!maison(n, m)) break;
    partie.commencer(monde, 7, nullptr, 0, 0, base);
    const float y = m.y + (m.rond ? m.demiL : m.demiH) + 7;
    partie.placer(m.x, y, 0);
    if (!partie.libre(m.x, y)) continue;
    essais++;
    Commande avance;
    avance.gaz = 0.11f;  // départ
    partie.actualiser(0.02f, avance);  // un pas au moins : en course
    avance.gaz = 0;
    bool chute = false;
    for (int tir = 0; tir < 2; tir++) {
      partie.tirer();
      for (int k = 0; k < 40; k++) {
        partie.actualiser(0.02f, avance);
        partie.maisonsTombees([&](const Objet& o) { chute |= o.x == m.x && o.y == m.y; });
      }
    }
    if (!chute) continue;
    tombees++;
  }
  TEST_ASSERT_GREATER_THAN(2, essais);
  TEST_ASSERT_GREATER_OR_EQUAL(3, tombees);
}

// Un obus du joueur couche un arbre, comme si le tank l'avait écrasé
void test_arbre_abattu() {
  monde.initialiser(7, false, true);
  static Partie partie;
  Base base;
  base.x = base.dx = 1e6f;
  base.y = base.dy = 1e6f;
  int essais = 0, abattus = 0;
  for (int32_t i = 0; i < 40 && essais < 8; i++)
    for (int32_t j = 0; j < 40 && essais < 8; j++) {
      Objet o[MAX_OBJETS];
      const int nb = monde.objets(i, j, o);
      for (int k = 0; k < nb; k++) {
        if (o[k].type != TypeObjet::ARBRE && o[k].type != TypeObjet::SAPIN) continue;
        partie.commencer(monde, 7, nullptr, 0, 0, base);
        partie.placer(o[k].x, o[k].y + 24, 0);
        if (!partie.libre(o[k].x, o[k].y + 24)) continue;
        essais++;
        Commande avance;
        avance.gaz = 0.11f;
        partie.actualiser(0.02f, avance);
        avance.gaz = 0;
        partie.tirer();
        bool tombe = false;
        for (int n = 0; n < 40; n++) {
          partie.actualiser(0.02f, avance);
          partie.ecrases([&](float x, float y, TypeObjet) { tombe |= x == o[k].x && y == o[k].y; });
        }
        abattus += tombe;
        break;
      }
    }
  TEST_ASSERT_GREATER_THAN(3, essais);
  TEST_ASSERT_GREATER_THAN(essais / 2, abattus);  // un mur ou une maison peut arrêter l'obus avant
}

void test_peinture() {
  monde.initialiser(7, false, true);
  static uint32_t memoire[1 << 20];
  TEST_ASSERT_TRUE(sizeof(memoire) >= Tuiles::tailleMemoire());
  static Tuiles tuiles;
  tuiles.initialiser(&monde, memoire);
  for (int n = 0; n < 8; n++) {
    Objet m;
    TEST_ASSERT_TRUE(maison(n, m));
    const int32_t i = (int32_t)floorf(m.x / CASE), j = (int32_t)floorf(m.y / CASE);
    tuiles.fenetre(i, j);
    static uint16_t avant[CASE * CASE], apres[CASE * CASE];
    std::copy_n(tuiles.exiger(i, j), CASE * CASE, avant);
    tuiles.ruiner(m);
    std::copy_n(tuiles.pixels(i, j), CASE * CASE, apres);
    int changes = 0;
    for (int p = 0; p < CASE * CASE; p++) {
      if (avant[p] == apres[p]) continue;
      changes++;
      const float x = i * CASE + p % CASE - m.x, y = j * CASE + p / CASE - m.y;
      TEST_ASSERT_TRUE(x >= -m.demiL - 2 && x <= m.demiL + 10 && y >= -m.demiH - 2 && y <= m.demiH + 10);
    }
    TEST_ASSERT_GREATER_THAN(20, changes);
    tuiles.ruiner(m);  // refaire ne change rien
    TEST_ASSERT_EQUAL_HEX16_ARRAY(apres, tuiles.pixels(i, j), CASE * CASE);
    tuiles.vider();
    tuiles.fenetre(i, j);
    TEST_ASSERT_EQUAL_HEX16_ARRAY(avant, tuiles.exiger(i, j), CASE * CASE);  // nouveau monde : debout
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_deux_tirs);
  RUN_TEST(test_explosion);
  RUN_TEST(test_arbre_abattu);
  RUN_TEST(test_dans_la_partie);
  RUN_TEST(test_peinture);
  return UNITY_END();
}
