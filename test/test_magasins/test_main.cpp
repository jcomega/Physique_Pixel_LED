// Tests unitaires des magasins d'AVENTURE (lib/aventure/aventure_magasins.h).
// Sur le Mac : pio test -e native -f test_magasins
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "aventure_base.h"
#include "aventure_magasins.h"
#include "aventure_partie.h"

using namespace aventure;
using namespace pixelroad;

void setUp() {}
void tearDown() {}

namespace {
constexpr int MONDES = 40;
static Monde monde;
static Magasins magasins;

// Cherche tout autour de (x, y) et rend les magasins des 3 x 3 blocs
int chercher(float x, float y, Magasin* sortie) {
  int appels = 0;
  while (magasins.suivre(x, y)) TEST_ASSERT_TRUE(++appels < 20000);
  return magasins.proches(x, y, 3 * BLOC_MAGASIN, sortie, 16);
}
}  // namespace

// Des magasins presque partout, sur une place libre au-dessus d'une route, loin de la base et des lieux
void test_places() {
  int total = 0;
  for (uint32_t g = 1; g <= MONDES; g++) {
    monde.initialiser(g, false, true);
    Base base;
    placerBase(monde, base);
    Lieu lieu;
    lieu.x = base.x + 500;
    lieu.y = base.y;
    magasins.commencer(monde, base.x, base.y, &lieu, 1);
    Magasin m[16];
    const int n = chercher(base.x, base.y, m);
    total += n;
    for (int k = 0; k < n; k++) {
      TEST_ASSERT_TRUE(hypotf(m[k].x - base.x, m[k].y - base.y) >= MAGASIN_LOIN_BASE);
      TEST_ASSERT_TRUE(hypotf(m[k].x - lieu.x, m[k].y - lieu.y) >= MAGASIN_LOIN_LIEU);
      for (int a = 0; a < k; a++) TEST_ASSERT_TRUE(hypotf(m[k].x - m[a].x, m[k].y - m[a].y) >= 170);  // jamais deux côte à côte : ils ne tiennent pas ensemble à l'écran
      int eau = 0, points = 0;  // un coin de rive recouvert par la façade ne se voit pas : 2 % tolérés
      for (float y = m[k].y - MAGASIN_DEMI_H; y <= m[k].y + MAGASIN_DEMI_H; y += 2)
        for (float x = m[k].x - MAGASIN_DEMI_L; x <= m[k].x + MAGASIN_DEMI_L; x += 2) {
          const Sol s = monde.sol(x, y);
          TEST_ASSERT_FALSE(s == Sol::PONT);
          eau += s == Sol::EAU;
          points++;
        }
      TEST_ASSERT_TRUE(eau * 50 <= points);
      // La zone est libre et une route passe tout près (devant, ou sur un côté)
      TEST_ASSERT_FALSE(monde.sol(m[k].xZone(), m[k].yZone()) == Sol::EAU);
      bool route = false;
      for (float d = 0; d <= 34; d += 2)
        for (float a = 0; a < 6.28f; a += 0.2f)
          route |= estRoute(monde.sol(m[k].xZone() + d * cosf(a), m[k].yZone() + d * sinf(a)));
      TEST_ASSERT_TRUE(route);
      Objet o[MAX_OBJETS];
      for (int32_t j = (int32_t)floorf((m[k].y - 40) / CASE); j <= (int32_t)floorf((m[k].y + 40) / CASE); j++)
        for (int32_t i = (int32_t)floorf((m[k].x - 40) / CASE); i <= (int32_t)floorf((m[k].x + 40) / CASE); i++) {
          const int nb = monde.objets(i, j, o);
          for (int q = 0; q < nb; q++) {
            const bool maison = o[q].type == TypeObjet::MAISON || o[q].type == TypeObjet::FERME || o[q].type == TypeObjet::IMMEUBLE;
            auto sur = [&](float y, float demiL, float demiH) {
              return fabsf(o[q].x - m[k].x) < demiL + o[q].demiL && fabsf(o[q].y - y) < demiH + o[q].demiH;
            };
            if (maison) TEST_ASSERT_FALSE(sur(m[k].y, MAGASIN_DEMI_L, MAGASIN_DEMI_H));
            if (o[q].bloquant) TEST_ASSERT_FALSE(sur(m[k].yZone(), ZONE_DEMI_L, ZONE_DEMI_H));
          }
        }
    }
  }
  printf("magasins dans les 3 x 3 blocs : %.1f en moyenne\n", (double)total / MONDES);
  TEST_ASSERT_GREATER_THAN(MONDES, total);  // 3 x 3 blocs de 256 px
}

// Même graine, mêmes magasins, quel que soit le chemin suivi
void test_toujours_au_meme_endroit() {
  monde.initialiser(7, false, true);
  magasins.commencer(monde, 0, 0, nullptr, 0);
  Magasin a[16], b[16];
  const int na = chercher(1000, 1000, a);
  chercher(3000, -500, b);
  magasins.commencer(monde, 0, 0, nullptr, 0);
  const int nb = chercher(1000, 1000, b);
  TEST_ASSERT_EQUAL(na, nb);
  TEST_ASSERT_GREATER_THAN(0, na);
  for (int k = 0; k < na; k++) {
    TEST_ASSERT_EQUAL_FLOAT(a[k].x, b[k].x);
    TEST_ASSERT_EQUAL_FLOAT(a[k].y, b[k].y);
  }
}

// Façade et zone dessinées, rien hors de l'image
void test_dessin() {
  monde.initialiser(7, false, true);
  magasins.commencer(monde, 0, 0, nullptr, 0);
  Magasin m[16];
  TEST_ASSERT_GREATER_THAN(0, chercher(1000, 1000, m));
  static uint16_t image[128 * 128 + 2];
  memset(image, 0, sizeof(image));
  magasins.dessiner(image + 1, 128, 128, (int32_t)m[0].x - 64, (int32_t)m[0].y - 64);
  TEST_ASSERT_NOT_EQUAL(0, image[1 + 64 * 128 + 64]);                        // façade
  TEST_ASSERT_NOT_EQUAL(0, image[1 + (64 + (int)MAGASIN_DEMI_H + 9) * 128 + 64]);  // zone
  magasins.dessiner(image + 1, 128, 128, (int32_t)m[0].x, (int32_t)m[0].y);  // à cheval sur le coin
  magasins.dessiner(image + 1, 128, 128, (int32_t)m[0].x - 128, (int32_t)m[0].y - 128);
  TEST_ASSERT_EQUAL(0, image[0]);
  TEST_ASSERT_EQUAL(0, image[128 * 128 + 1]);
}

// Dans la partie : le magasin arrête le tank et les obus, sa zone reste libre
void test_dans_la_partie() {
  monde.initialiser(7, false, true);
  Base base;
  placerBase(monde, base);
  static Partie partie;
  partie.commencer(monde, 7, nullptr, 0, 0, base);
  magasins.commencer(monde, base.x, base.y, nullptr, 0);
  Magasin m[16];
  TEST_ASSERT_GREATER_THAN(0, chercher(base.x + BLOC_MAGASIN, base.y, m));
  partie.placer(m[0].xZone(), m[0].yZone(), 0);
  for (int k = 0; k < 3000; k++) partie.actualiser(0.02f, Commande());
  TEST_ASSERT_FALSE(partie.libre(m[0].x, m[0].y));
  TEST_ASSERT_TRUE(partie.libre(m[0].xZone(), m[0].yZone()));
  static uint16_t image[128 * 128];
  memset(image, 0, sizeof(image));
  partie.magasins().dessiner(image, 128, 128, (int32_t)m[0].x - 64, (int32_t)m[0].y - 64);
  TEST_ASSERT_NOT_EQUAL(0, image[64 * 128 + 64]);
}

// Magasins différents à moins de 600 px de (x, y), en cherchant tout autour
int autour(float x, float y) {
  Magasin vus[64], m[16];
  int n = 0;
  for (float dy = -600; dy <= 600; dy += 200)
    for (float dx = -600; dx <= 600; dx += 200) {
      const int nb = chercher(x + dx, y + dy, m);
      for (int k = 0; k < nb; k++) {
        bool connu = hypotf(m[k].x - x, m[k].y - y) > 600;
        for (int a = 0; a < n; a++) connu |= vus[a].x == m[k].x && vus[a].y == m[k].y;
        if (!connu && n < 64) vus[n++] = m[k];
      }
    }
  return n;
}

// Assez de magasins pour en trouver, sans qu'ils se touchent (essai du 2026-12-26)
void test_beaucoup() {
  int total = 0, table = 0;
  for (uint32_t g = 0; g <= 20; g++) {
    monde.initialiser(g ? g : 3551416278u, false, true);  // 0 : le monde de la table du 2026-12-26
    Base base;
    placerBase(monde, base);
    magasins.commencer(monde, base.x, base.y, nullptr, 0);
    const int n = autour(base.x, base.y);
    if (g) total += n;
    else table = n;
  }
  printf("magasins a moins de 600 px : %.1f en moyenne, %d dans le monde de la table\n", total / 20.0, table);
  TEST_ASSERT_GREATER_OR_EQUAL(3, table);
  TEST_ASSERT_GREATER_OR_EQUAL(20 * 4, total);
}

// Le coin de la façade arrondi par le rayon du tank : y arriver en biais ne retire pas les murs
void test_coin() {
  Magasin m;
  m.x = 100;
  m.y = 200;
  const float xc = m.x + MAGASIN_DEMI_L, yc = m.y + MAGASIN_DEMI_H;
  TEST_ASSERT_TRUE(sousLeTank(m, m.x, m.y, 4.5f));
  TEST_ASSERT_TRUE(sousLeTank(m, m.x, yc + 4, 4.5f));
  TEST_ASSERT_FALSE(sousLeTank(m, m.x, yc + 4.5f, 4.5f));  // collé à la façade
  TEST_ASSERT_FALSE(sousLeTank(m, xc + 3.5f, yc + 3.5f, 4.5f));  // en biais : à 4,9 px du coin
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_coin);
  RUN_TEST(test_places);
  RUN_TEST(test_toujours_au_meme_endroit);
  RUN_TEST(test_dessin);
  RUN_TEST(test_dans_la_partie);
  RUN_TEST(test_beaucoup);
  return UNITY_END();
}
