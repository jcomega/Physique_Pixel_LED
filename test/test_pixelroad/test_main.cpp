// Tests unitaires de lib/pixelroad (monde procédural, conduite, règles d'un tour).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "bruit.h"
#include "monde.h"
#include "tour.h"
#include "voiture.h"

using namespace pixelroad;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t GRAINE = 12345;
constexpr int ZONE = 40;  // cases de chaque côté du départ pour les parcours (± 2560 px)

// Point d'eau quelconque (recherche en spirale grossière autour du départ)
bool trouverEau(const Monde& m, float& x, float& y) {
  for (int r = 0; r < 200; r++)
    for (int k = 0; k < 8 * r + 1; k++) {
      const float a = k * 6.2831853f / (8 * r + 1);
      x = 32 + r * 20 * cosf(a);
      y = r * 20 * sinf(a);
      if (m.sol(x, y) == Sol::EAU) return true;
    }
  return false;
}
}  // namespace

void test_hasard_deterministe() {
  TEST_ASSERT_EQUAL_UINT32(hacher(7, 3, -4, 9), hacher(7, 3, -4, 9));
  TEST_ASSERT_NOT_EQUAL(hacher(7, 3, -4, 9), hacher(8, 3, -4, 9));
  TEST_ASSERT_NOT_EQUAL(hacher(7, 3, -4, 9), hacher(7, 3, -4, 10));
  for (int k = 0; k < 1000; k++) {
    const float b = bruitValeur(7, k * 3.7f, k * -2.1f, 50, 1);
    TEST_ASSERT_TRUE(b >= 0 && b <= 1);
  }
}

void test_meme_graine_meme_monde() {
  static Monde a, b, c;
  a.initialiser(GRAINE);
  b.initialiser(GRAINE);
  c.initialiser(GRAINE + 1);
  int differences = 0;
  for (int y = -300; y < 300; y += 7)
    for (int x = -300; x < 300; x += 7) {
      TEST_ASSERT_EQUAL((int)a.sol(x, y), (int)b.sol(x, y));
      differences += a.sol(x, y) != c.sol(x, y);
    }
  TEST_ASSERT_TRUE(differences > 100);  // une autre graine donne un autre monde
  Objet oa[MAX_OBJETS], ob[MAX_OBJETS];
  for (int j = -5; j <= 5; j++)
    for (int i = -5; i <= 5; i++) {
      const int na = a.objets(i, j, oa), nb = b.objets(i, j, ob);
      TEST_ASSERT_EQUAL(na, nb);
      for (int k = 0; k < na; k++) {
        TEST_ASSERT_EQUAL((int)oa[k].type, (int)ob[k].type);
        TEST_ASSERT_EQUAL_FLOAT(oa[k].x, ob[k].x);
      }
    }
}

void test_toutes_les_regions() {
  static Monde m;
  m.initialiser(GRAINE);
  int compte[(int)Region::NB] = {};
  int total = 0;
  for (int y = -8000; y < 8000; y += 50)
    for (int x = -8000; x < 8000; x += 50) {
      compte[(int)m.region(x, y)]++;
      total++;
    }
  static const char* NOMS[] = {"campagne", "foret", "ville", "lacs", "desert", "neige"};
  for (int r = 0; r < (int)Region::NB; r++) {
    printf("  region %-9s %5.1f %%\n", NOMS[r], 100.0f * compte[r] / total);
    TEST_ASSERT_TRUE_MESSAGE(compte[r] > total * 0.03f, NOMS[r]);  // chaque région existe
    TEST_ASSERT_TRUE_MESSAGE(compte[r] < total * 0.45f, NOMS[r]);  // aucune n'écrase les autres
  }
}

void test_routes_continues() {
  static Monde m;
  m.initialiser(GRAINE);
  int routes = 0, grandes = 0;
  for (int j = -ZONE; j <= ZONE; j += 3)
    for (int i = -ZONE; i <= ZONE; i += 3)
      for (int axe = 0; axe < 2; axe++) {
        Route r;
        if (!m.route(i, j, (Axe)axe, r)) continue;
        routes++;
        grandes += r.type == TypeRoute::GRANDE;
        // Bouts exactement sur les nœuds : les routes se raccordent
        float x, y;
        Monde::point(r, 0, x, y);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, i * (float)CASE, x);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, j * (float)CASE, y);
        // Toute la courbe est de la route (hors îlot des ronds-points)
        for (int k = 0; k <= 20; k++) {
          Monde::point(r, k / 20.0f, x, y);
          const float dn0 = hypotf(x - i * CASE, y - j * CASE);
          const float dn1 = hypotf(x - (axe ? i : i + 1) * CASE, y - (axe ? j + 1 : j) * CASE);
          if (dn0 < RAYON_ILOT + 1 || dn1 < RAYON_ILOT + 1) continue;
          TEST_ASSERT_TRUE(estRoute(m.sol(x, y)));
        }
      }
  printf("  %d bords avec route, dont %d de grandes routes\n", routes, grandes);
  TEST_ASSERT_TRUE(routes > 300);
  TEST_ASSERT_TRUE(grandes > 20);
}

void test_ponts_sur_l_eau() {
  static Monde m;
  m.initialiser(GRAINE);
  int ponts = 0, eau = 0;
  for (int y = -3000; y < 3000; y += 3)
    for (int x = -3000; x < 3000; x += 9) {
      const Sol s = m.sol(x, y);
      ponts += s == Sol::PONT;
      eau += s == Sol::EAU || s == Sol::GLACE;
    }
  printf("  %d points de pont, %d points d'eau ou de glace\n", ponts, eau);
  TEST_ASSERT_TRUE(eau > 1000);  // il y a des rivières et des lacs
  TEST_ASSERT_TRUE(ponts > 20);  // et des ponts pour les traverser
}

void test_decor_hors_route_et_eau() {
  static Monde m;
  m.initialiser(GRAINE);
  Objet o[MAX_OBJETS];
  int total = 0, compte[(int)TypeObjet::NB] = {};
  for (int j = -ZONE / 2; j <= ZONE / 2; j++)
    for (int i = -ZONE / 2; i <= ZONE / 2; i++) {
      const int n = m.objets(i, j, o);
      TEST_ASSERT_TRUE(n <= MAX_OBJETS);
      for (int k = 0; k < n; k++) {
        total++;
        compte[(int)o[k].type]++;
        // Entièrement dans sa case
        TEST_ASSERT_TRUE(o[k].x - o[k].demiL >= i * CASE && o[k].x + o[k].demiL <= (i + 1) * CASE);
        TEST_ASSERT_TRUE(o[k].y - o[k].demiH >= j * CASE && o[k].y + o[k].demiH <= (j + 1) * CASE);
        for (float dx : {-o[k].demiL, 0.0f, o[k].demiL})
          for (float dy : {-o[k].demiH, 0.0f, o[k].demiH}) {
            const Sol s = m.sol(o[k].x + dx, o[k].y + dy);
            TEST_ASSERT_FALSE(estRoute(s));
            TEST_ASSERT_TRUE(s != Sol::EAU && s != Sol::GLACE);
          }
      }
    }
  printf("  %d objets ; arbres %d, sapins %d, cactus %d, rochers %d, buissons %d, meules %d, maisons %d, fermes %d, immeubles %d\n",
         total, compte[0], compte[1], compte[2], compte[3], compte[4], compte[5], compte[6], compte[7], compte[8]);
  for (int t = 0; t < (int)TypeObjet::NB; t++) TEST_ASSERT_TRUE(compte[t] > 0);  // tous les types existent
}

void test_pieces_sur_les_routes() {
  static Monde m;
  m.initialiser(GRAINE);
  Piece p[2];
  int total = 0, chrono = 0, triple = 0;
  for (int j = -ZONE; j <= ZONE; j++)
    for (int i = -ZONE; i <= ZONE; i++) {
      const int n = m.pieces(i, j, p);
      for (int k = 0; k < n; k++) {
        total++;
        chrono += p[k].type == TypePiece::CHRONO;
        triple += p[k].type == TypePiece::TRIPLE;
        TEST_ASSERT_TRUE(estRoute(m.sol(p[k].x, p[k].y)));
      }
    }
  printf("  %d pieces, dont %d chrono et %d triples\n", total, chrono, triple);
  TEST_ASSERT_TRUE(total > 300 && chrono > 0 && triple > 0);
}

void test_depart_sur_la_route() {
  static Monde m;
  for (uint32_t g = 1; g <= 20; g++) {  // pour beaucoup de graines
    m.initialiser(g);
    const Depart d = m.depart();
    const Sol s = m.sol(d.x, d.y);
    TEST_ASSERT_TRUE(s == Sol::GRANDE_ROUTE || s == Sol::PONT);
    static Tour t;
    t.commencer(m);
    TEST_ASSERT_EQUAL_UINT32(0, t.collision(d.x, d.y, d.angle));
    // Plein gaz 1 s : la voiture avance vers la droite sans rien heurter
    t.actualiser(0.1f, {1, 0});
    for (int k = 0; k < 9; k++) t.actualiser(0.1f, {1, 0});
    TEST_ASSERT_TRUE(t.voiture().x > d.x + 25);
    TEST_ASSERT_TRUE(t.temps() > 58.9f);  // pas de pénalité : il reste ~59 s
  }
}

void test_vitesse_maxi_selon_le_sol() {
  Voiture v;
  v.angle = 1.5707963f;
  for (int k = 0; k < 600; k++) conduire(v, {1, 0}, Sol::GRANDE_ROUTE, PAS_S);  // 5 s plein gaz
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 75, v.vitesseAvant());
  // En arrivant dans le sable à 75 px/s : ralentit progressivement, pas d'arrêt net
  conduire(v, {1, 0}, Sol::SABLE, PAS_S);
  TEST_ASSERT_TRUE(v.vitesseAvant() > 70);
  for (int k = 0; k < 600; k++) conduire(v, {1, 0}, Sol::SABLE, PAS_S);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 18, v.vitesseAvant());
  // Frein puis marche arrière limitée
  for (int k = 0; k < 600; k++) conduire(v, {-1, 0}, Sol::ROUTE, PAS_S);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, -62 * 0.35f, v.vitesseAvant());
}

void test_la_glace_derape() {
  float derapage[2];
  const Sol sols[2] = {Sol::ROUTE, Sol::GLACE};
  for (int s = 0; s < 2; s++) {
    Voiture v;
    v.vx = 45;  // lancée vers la droite
    v.angle = 1.5707963f;
    for (int k = 0; k < 60; k++) conduire(v, {0.3f, 1}, sols[s], PAS_S);  // 0,5 s en braquant
    derapage[s] = fabsf(v.vitesseTravers());
  }
  printf("  derapage apres 0,5 s de virage : route %.2f px/s, glace %.2f px/s\n", derapage[0], derapage[1]);
  TEST_ASSERT_TRUE(derapage[1] > 5 * derapage[0] + 1);
}

void test_l_eau_bloque() {
  static Monde m;
  m.initialiser(GRAINE);
  float x, y;
  TEST_ASSERT_TRUE(trouverEau(m, x, y));
  static Tour t;
  t.commencer(m);
  TEST_ASSERT_NOT_EQUAL(0, t.collision(x, y, 0));
}

void test_collision_penalite() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.actualiser(0.5f, {1, 0});  // la course est lancée
  const float t0 = t.temps();
  t.heurter(5);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  t.heurter(5);  // toujours le même choc : rien de plus
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  t.heurter(6);  // un autre choc trop tôt après : rien de plus
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  for (int k = 0; k < 10; k++) t.actualiser(0.1f, {0, 0});  // 1 s plus tard
  const float t1 = t.temps();
  t.heurter(7);  // délai passé : nouvelle pénalité
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t1 - 2, t.temps());
}

void test_pieces_combo_et_bonus() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.actualiser(0.1f, {1, 0});
  const float t0 = t.temps();
  Piece p;
  p.cle = 1;
  t.ramasser(p);
  t.ramasser(p);  // déjà prise : rien
  TEST_ASSERT_EQUAL(1, t.pieces());
  TEST_ASSERT_EQUAL(1, t.points());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 + 3, t.temps());
  p.cle = 2;
  t.ramasser(p);  // 2e à la suite : x1
  p.cle = 3;
  t.ramasser(p);  // 3e : x2
  TEST_ASSERT_EQUAL(2, t.multiplicateur());
  TEST_ASSERT_EQUAL(1 + 1 + 2, t.points());
  p.cle = 4;
  p.type = TypePiece::TRIPLE;
  t.ramasser(p);  // 4e : triple x2 = 6
  TEST_ASSERT_EQUAL(4 + 6, t.points());
  p.cle = 5;
  p.type = TypePiece::CHRONO;
  const float t1 = t.temps();
  t.ramasser(p);  // 5e : x3, +10 s
  TEST_ASSERT_EQUAL(3, t.multiplicateur());
  TEST_ASSERT_EQUAL(10 + 3, t.points());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t1 + 10, t.temps());
  TEST_ASSERT_EQUAL(5, t.meilleurCombo());
  // Plus de 3 s sans pièce : le combo repart de 1
  t.actualiser(0.1f, {0, 0});
  for (int k = 0; k < 35; k++) t.actualiser(0.1f, {0, 0});
  p.cle = 6;
  p.type = TypePiece::NORMALE;
  t.ramasser(p);
  TEST_ASSERT_EQUAL(1, t.combo());
  TEST_ASSERT_EQUAL(5, t.meilleurCombo());
}

void test_chrono_premiere_acceleration() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  for (int k = 0; k < 20; k++) t.actualiser(0.1f, {0, 0.5f});  // 2 s sans accélérer
  TEST_ASSERT_EQUAL((int)Etat::ATTENTE, (int)t.etat());
  TEST_ASSERT_EQUAL_FLOAT(DUREE_TOUR_S, t.temps());
  TEST_ASSERT_EQUAL_FLOAT(m.depart().x, t.voiture().x);  // la voiture n'a pas bougé
  t.actualiser(0.1f, {1, 0});
  TEST_ASSERT_TRUE(t.evenements() & EVT_DEPART);
  TEST_ASSERT_EQUAL((int)Etat::COURSE, (int)t.etat());
  bool fin = false;
  for (int k = 0; k < 2000 && !fin; k++) {
    t.actualiser(0.1f, {0, 0});
    fin = t.evenements() & EVT_FIN;
  }
  TEST_ASSERT_TRUE(fin);
  TEST_ASSERT_EQUAL((int)Etat::FINI, (int)t.etat());
  TEST_ASSERT_EQUAL_FLOAT(0, t.temps());
  TEST_ASSERT_TRUE(t.distance() > 0);
}

void test_duree_de_generation() {
  static Monde m;
  m.initialiser(GRAINE);
  const auto t0 = std::chrono::steady_clock::now();
  int n = 0;
  for (int y = 1000; y < 1064; y++)
    for (int x = 1000; x < 1064; x++) n += (int)m.sol(x, y);
  const auto t1 = std::chrono::steady_clock::now();
  Objet o[MAX_OBJETS];
  for (int k = 0; k < 16; k++) n += m.objets(20 + k, 20, o);
  const auto t2 = std::chrono::steady_clock::now();
  printf("  sol d'une tuile 64 x 64 : %.2f ms ; decor d'une case : %.3f ms (Mac, %d)\n",
         std::chrono::duration<double, std::milli>(t1 - t0).count(),
         std::chrono::duration<double, std::milli>(t2 - t1).count() / 16, n);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_hasard_deterministe);
  RUN_TEST(test_meme_graine_meme_monde);
  RUN_TEST(test_toutes_les_regions);
  RUN_TEST(test_routes_continues);
  RUN_TEST(test_ponts_sur_l_eau);
  RUN_TEST(test_decor_hors_route_et_eau);
  RUN_TEST(test_pieces_sur_les_routes);
  RUN_TEST(test_depart_sur_la_route);
  RUN_TEST(test_vitesse_maxi_selon_le_sol);
  RUN_TEST(test_la_glace_derape);
  RUN_TEST(test_l_eau_bloque);
  RUN_TEST(test_collision_penalite);
  RUN_TEST(test_pieces_combo_et_bonus);
  RUN_TEST(test_chrono_premiere_acceleration);
  RUN_TEST(test_duree_de_generation);
  return UNITY_END();
}
