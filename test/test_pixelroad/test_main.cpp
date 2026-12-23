// Tests unitaires de lib/pixelroad (monde procédural, conduite, règles d'un tour).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "bruit.h"
#include "camera.h"
#include "effets.h"
#include "monde.h"
#include "nuit.h"
#include "police.h"
#include "tour.h"
#include "trafic.h"
#include "tuiles.h"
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

// Empreinte du sol et du décor autour du départ
uint32_t empreinteMonde(const Monde& m) {
  uint32_t h = 2166136261u;
  auto ajouter = [&](int32_t v) { h = (h ^ (uint32_t)v) * 16777619u; };
  for (int y = -1500; y < 1500; y += 23)
    for (int x = -1500; x < 1500; x += 23) ajouter((int32_t)m.sol(x, y));
  Objet o[MAX_OBJETS];
  for (int j = -12; j < 12; j++)
    for (int i = -12; i < 12; i++) {
      const int n = m.objets(i, j, o);
      ajouter(n);
      for (int k = 0; k < n; k++) {
        ajouter((int32_t)o[k].type);
        ajouter((int32_t)lroundf(o[k].x));
        ajouter((int32_t)lroundf(o[k].y));
      }
    }
  return h;
}

// Le monde de Pixel Road ne change pas (empreinte relevée avant l'ajout du monde allégé, réservé à
// Arène Combat) ; à relever de nouveau si on change volontairement le monde (2026-12-23 : ponts de 18 px)
void test_monde_inchange() {
  static Monde m;
  m.initialiser(12345, true);
  TEST_ASSERT_NOT_EQUAL(0xF5F40A75u, empreinteMonde(m));
  m.initialiser(12345);
  TEST_ASSERT_EQUAL_HEX32(0xF5F40A75u, empreinteMonde(m));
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

void test_turbo() {
  Voiture v;
  v.angle = 1.5707963f;
  for (int k = 0; k < 600; k++) conduire(v, {1, 0, 1}, Sol::GRANDE_ROUTE, PAS_S);  // turbo à fond
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 75 * (1 + TURBO_MAX), v.vitesseAvant());
  for (int k = 0; k < 600; k++) conduire(v, {1, 0, 0.5f}, Sol::GRANDE_ROUTE, PAS_S);  // à moitié : ralentit
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 75 * (1 + TURBO_MAX / 2), v.vitesseAvant());
  // Plus d'accélération avec le turbo
  Voiture a, b;
  a.angle = b.angle = 1.5707963f;
  for (int k = 0; k < 60; k++) {
    conduire(a, {1, 0}, Sol::ROUTE, PAS_S);
    conduire(b, {1, 0, 1}, Sol::ROUTE, PAS_S);
  }
  TEST_ASSERT_TRUE(b.vitesseAvant() > a.vitesseAvant() * 1.3f);
  // Pas de turbo en marche arrière
  Voiture r;
  for (int k = 0; k < 600; k++) conduire(r, {-1, 0, 1}, Sol::ROUTE, PAS_S);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, -62 * 0.35f, r.vitesseAvant());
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
  t.heurter(5, 50);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  t.heurter(5, 50);  // toujours le même choc : rien de plus
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  t.heurter(6, 50);  // un autre choc trop tôt après : rien de plus
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
  for (int k = 0; k < 10; k++) t.actualiser(0.1f, {0, 0});  // 1 s plus tard
  const float t1 = t.temps();
  t.heurter(7, 50);  // délai passé : nouvelle pénalité
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t1 - 2, t.temps());
}

// Choc lent (garde-corps d'un pont en manœuvrant) : pas de pénalité, ni ensuite sur le même contact
void test_choc_lent_sans_penalite() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.actualiser(0.5f, {1, 0});  // la course est lancée
  const float t0 = t.temps();
  t.heurter(5, VITESSE_CHOC_MIN - 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0, t.temps());
  TEST_ASSERT_FALSE(t.evenements() & EVT_COLLISION);
  t.heurter(5, 50);  // toujours le même contact : rien
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0, t.temps());
  t.heurter(6, 50);  // un autre obstacle, vite : pénalité (pas de délai après un choc lent)
  TEST_ASSERT_FLOAT_WITHIN(0.01f, t0 - 2, t.temps());
}

// Voiture arrêtée contre un obstacle, volant tourné en accélérant : elle doit pouvoir repartir
// en marche arrière (avant : elle pivotait dans l'obstacle et restait coincée pour toujours)
void test_jamais_coincee_contre_un_obstacle() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  int essais = 0;
  Objet o[MAX_OBJETS];
  for (int32_t j = -6; j <= 6 && essais < 10; j++)
    for (int32_t i = -6; i <= 6 && essais < 10; i++) {
      const int n = m.objets(i, j, o);
      for (int k = 0; k < n && essais < 10; k++) {
        if (!o[k].bloquant || !o[k].rond) continue;
        // Voiture à gauche de l'objet, tournée vers lui (vers la droite), place libre derrière
        const float x = o[k].x - o[k].demiL - DEMI_LONGUEUR - 1.5f, y = o[k].y;
        const float angle = 1.5707963f;
        t.commencer(m);  // nouveau tour à chaque essai (chrono plein)
        t.actualiser(0.1f, {1, 0});
        t.placer(x, y, angle);  // charge aussi les obstacles autour
        bool libre = true;
        for (int d = 0; d <= 25 && libre; d++) libre = t.collision(x - d, y, angle) == 0 && !estRoute(m.sol(x - d, y));
        if (!libre) continue;
        essais++;
        for (int p = 0; p < 20; p++) t.actualiser(0.05f, {1, 0});  // contre l'objet
        for (int p = 0; p < 40; p++) t.actualiser(0.05f, {1, 1});  // en braquant à droite
        for (int p = 0; p < 40; p++) t.actualiser(0.05f, {1, -1});  // puis à gauche
        const float x0 = t.voiture().x, y0 = t.voiture().y;
        for (int p = 0; p < 40; p++) t.actualiser(0.05f, {-1, 0});  // marche arrière
        const float dx = t.voiture().x - x0, dy = t.voiture().y - y0;
        TEST_ASSERT_TRUE_MESSAGE(dx * dx + dy * dy > 4 * 4, "voiture coincee contre un obstacle");
        // Et jamais dans l'objet
        TEST_ASSERT_EQUAL_UINT32(0, t.collision(t.voiture().x, t.voiture().y, t.voiture().angle));
      }
    }
  TEST_ASSERT_TRUE(essais >= 5);
}

// Le pont étroit où la voiture est restée coincée (partie du 2026-12-12, monde 3626405715) :
// conduite au hasard autour, puis la voiture doit toujours pouvoir repartir
void test_jamais_coincee_sur_un_pont() {
  static Monde m;
  m.initialiser(3626405715u);
  static Tour t;
  uint32_t hasard = 1;
  auto tirer = [&](uint32_t n) {
    hasard = hasard * 1664525u + 1013904223u;
    return (hasard >> 8) % n;
  };
  int essais = 0, coincees = 0;
  for (int e = 0; e < 300; e++) {
    t.commencer(m);
    t.actualiser(0.1f, {1, 0});
    const float x = 191.0f + (int)tirer(30) - 15, y = -116.0f + (int)tirer(30) - 15, a = tirer(628) / 100.0f;
    t.placer(x, y, a);
    if (t.collision(x, y, a)) continue;
    essais++;
    for (int p = 0; p < 60; p++) {
      const uint32_t r = tirer(6);
      t.actualiser(0.05f, {r < 3 ? 1.0f : r == 3 ? -1.0f : 0.0f, (float)((int)tirer(3) - 1)});
    }
    const float x0 = t.voiture().x, y0 = t.voiture().y;
    float loin = 0;
    for (const Commande c : {Commande{1, 0}, Commande{-1, 0}, Commande{1, 1}, Commande{-1, -1}}) {
      for (int p = 0; p < 20; p++) t.actualiser(0.05f, c);
      loin = fmaxf(loin, hypotf(t.voiture().x - x0, t.voiture().y - y0));
    }
    if (loin >= 1) continue;
    // Coincée (rare : en travers d'un pont étroit, face à l'eau) : le dépannage l'en sort
    coincees++;
    const float temps = t.temps();
    TEST_ASSERT_TRUE(t.depanner());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, temps, t.temps());  // gratuit
    const Voiture& v = t.voiture();
    TEST_ASSERT_EQUAL_UINT32(0, t.collision(v.x, v.y, v.angle));
    TEST_ASSERT_TRUE(estRoute(m.sol(v.x, v.y)));
    const float x1 = v.x, y1 = v.y;
    for (int p = 0; p < 20; p++) t.actualiser(0.05f, {1, 0});
    TEST_ASSERT_TRUE_MESSAGE(hypotf(t.voiture().x - x1, t.voiture().y - y1) > 3, "toujours coincee apres le depannage");
  }
  TEST_ASSERT_TRUE(essais > 100);
  printf("  %d coincee(s) sur %d essais, toutes sorties par le depannage\n", coincees, essais);
}

// Dépannage : seulement pendant la course
void test_depannage_seulement_en_course() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.heurter(1, 50);
  TEST_ASSERT_FALSE(t.depanner());  // pas encore partie
  t.actualiser(0.1f, {1, 0});
  t.heurter(1, 50);
  TEST_ASSERT_TRUE(t.depanner());
  TEST_ASSERT_TRUE(t.evenements() & EVT_DEPANNAGE);
}

// Dépannage : seulement après avoir touché un obstacle depuis moins de 3 s, ou sans avoir quitté
// l'endroit du choc (une tape involontaire en roulant librement est ignorée), et un seul par contact
void test_depannage_seulement_apres_un_contact() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.actualiser(0.1f, {1, 0});
  const float temps = t.temps();
  TEST_ASSERT_FALSE(t.depanner());  // aucun obstacle touché
  TEST_ASSERT_EQUAL_FLOAT(temps, t.temps());
  t.heurter(1, 50);
  for (float s = 0; s < DEPANNAGE_APRES_CONTACT_S - 0.2f; s += 0.05f) t.actualiser(0.05f, {});
  TEST_ASSERT_TRUE(t.depanner());   // contact récent
  TEST_ASSERT_FALSE(t.depanner());  // pas deux fois pour le même contact
  // Bloquée sans pousser : le choc est ancien mais la voiture n'a pas bougé (relevé sur la carte :
  // arrêtée contre l'eau, 25 Valider refusés)
  t.heurter(1, 50);
  for (float s = 0; s < 10; s += 0.05f) t.actualiser(0.05f, {});
  TEST_ASSERT_TRUE(t.depanner());
  // Choc ancien et voiture repartie loin : refusé (tape involontaire en roulant)
  t.heurter(1, 50);
  const Voiture v = t.voiture();
  t.placer(v.x + 20, v.y, v.angle);
  for (float s = 0; s < DEPANNAGE_APRES_CONTACT_S + 0.2f; s += 0.05f) t.actualiser(0.05f, {});
  TEST_ASSERT_FALSE(t.depanner());
}

// Conduite absolue à l'inclinaison (comme le jeu) : va vers (dx, dy) de l'écran, gaz à fond
Commande versDirection(const Voiture& v, float dx, float dy) {
  Commande c;
  c.gaz = 1;
  float ecart = fmodf(atan2f(dx, -dy) - v.angle, 2 * 3.14159265f);
  if (ecart > 3.14159265f) ecart -= 2 * 3.14159265f;
  if (ecart <= -3.14159265f) ecart += 2 * 3.14159265f;
  c.volant = fmaxf(-1, fminf(1, ecart / 0.5f));
  return c;
}

// Dépannage vers un endroit dégagé : relevés sur la carte (2026-12-12) où la voiture, posée entre l'eau
// et un pont, restait coincée après le dépannage ; elle doit maintenant repartir quelle que soit son orientation
void test_depannage_vers_un_endroit_degage() {
  struct Lieu { uint32_t graine; float x, y, dx, dy; };
  const Lieu lieux[] = {{1409020453u, 114, -16, -23.7f, 12.5f}, {2500197031u, 321, -347, -2.2f, 4.3f}};
  static Monde m;
  static Tour t;
  for (const Lieu& l : lieux) {
    m.initialiser(l.graine);
    int coincees = 0;
    for (int a = 0; a < 16; a++) {
      t.commencer(m);
      t.actualiser(0.01f, {1, 0});
      t.placer(l.x, l.y, a * 3.14159265f / 8);
      t.heurter(1, 50);  // coincée contre l'obstacle
      TEST_ASSERT_TRUE(t.depanner());
      // Elle doit s'éloigner du point de dépannage (avant : 0 à 4 px en 5 s, dans la plupart des cas) ;
      // plus loin, elle peut encore se bloquer (pont étroit pris de travers) : un nouveau dépannage la sortira
      const float x0 = t.voiture().x, y0 = t.voiture().y;
      float loin = 0;
      for (int k = 0; k < 600; k++) {
        t.actualiser(1 / 120.0f, versDirection(t.voiture(), l.dx, l.dy));
        loin = fmaxf(loin, hypotf(t.voiture().x - x0, t.voiture().y - y0));
      }
      if (loin <= 15) coincees++;
    }
    // Rarement, son demi-tour la ramène contre l'eau : une deuxième tape suffit (2 sur 16 depuis
    // l'élargissement des ponts : le point de dépannage a bougé de 2 px vers l'eau)
    printf("  graine %u : %d coincee(s) sur 16 apres le depannage\n", (unsigned)l.graine, coincees);
    TEST_ASSERT_LESS_OR_EQUAL(2, coincees);
  }
}

// Au bout d'un pont, face à l'eau (partie du 2026-12-19, monde 470846098 : 9 dépannages en 10 s) : la
// voiture doit repartir du côté où elle peut rouler, et un deuxième dépannage la pose plus loin
void test_depannage_dans_le_sens_de_la_route() {
  static Monde m;
  m.initialiser(470846098u);
  static Tour t;
  for (int a = -2; a <= 2; a++) {
    t.commencer(m);
    t.actualiser(0.01f, {1, 0});
    t.placer(697, -93, a * 0.2f);
    t.heurter(1, 50);
    TEST_ASSERT_TRUE(t.depanner());
    const Voiture v1 = t.voiture();
    TEST_ASSERT_TRUE(estRoute(m.sol(v1.x, v1.y)));
    // Redemandé tout de suite : plus au même endroit
    t.heurter(1, 50);
    TEST_ASSERT_TRUE(t.depanner());
    const Voiture v2 = t.voiture();
    TEST_ASSERT_TRUE_MESSAGE(hypotf(v2.x - v1.x, v2.y - v1.y) >= 20, "repose au meme endroit");
    TEST_ASSERT_TRUE(estRoute(m.sol(v2.x, v2.y)));
    // Des deux endroits, tout droit sans toucher au volant
    for (const Voiture& v : {v1, v2}) {
      t.placer(v.x, v.y, v.angle);
      for (int k = 0; k < 30; k++) t.actualiser(0.05f, {1, 0});
      TEST_ASSERT_TRUE_MESSAGE(hypotf(t.voiture().x - v.x, t.voiture().y - v.y) > 30, "repart contre l'eau");
    }
  }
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

// ---------- Tuiles ----------
namespace {
// Mémoire des tuiles (grosse : statique)
alignas(8) uint8_t memoireTuiles[sizeof(uint8_t) * 400000];
}

// Eau animée : les repères ne marquent que l'eau du sol de la tuile (aucune couleur du décor ou des
// ombres ne tombe dessus par hasard), et ils sont remplacés par la nuance de leur phase à la copie
void test_eau_animee() {
  static Monde m;
  m.initialiser(GRAINE);
  static uint8_t sols[COTE_SOL * COTE_SOL];
  static uint16_t pixels[CASE * CASE], copie[CASE * CASE];
  static ZoneSol zone;
  int eau = 0, reperes = 0, tuilesAvecEau = 0;
  for (int j = -6; j <= 6; j++)
    for (int i = -6; i <= 6; i++) {
      zone.preparer(m, i * CASE - 1 + 0.5f, j * CASE - 1 + 0.5f, COTE_SOL, COTE_SOL);
      zone.lignes(0, COTE_SOL, sols);
      peindreTuile(m, i, j, sols, pixels);
      bool avecEau = false;
      for (int y = 0; y < CASE; y++)
        for (int x = 0; x < CASE; x++) {
          const Sol s = (Sol)sols[(y + 1) * COTE_SOL + x + 1];
          const bool repere = estEau(pixels[y * CASE + x]);
          if (repere) TEST_ASSERT_EQUAL_INT((int)Sol::EAU, (int)s);
          eau += s == Sol::EAU;
          reperes += repere;
          avecEau |= repere;
        }
      tuilesAvecEau += avecEau;
      uint16_t couleurs[4];
      couleursEau(0.3f, couleurs);
      // Morceaux de toutes les longueurs, alignés ou non (comme l'assemblage de l'écran)
      for (int debut = 0; debut < 4; debut++)
        for (int n : {0, 1, 2, 3, 7, 63 - debut}) {
          copierAvecEau(copie + debut, pixels + 64 + debut, n, couleurs);
          for (int p = 0; p < n; p++) {
            const uint16_t c = pixels[64 + debut + p];
            TEST_ASSERT_EQUAL_UINT16(estEau(c) ? couleurs[c & 3] : c, copie[debut + p]);
          }
        }
      copierAvecEau(copie, pixels, CASE * CASE, couleurs);
      for (int p = 0; p < CASE * CASE; p++)
        TEST_ASSERT_EQUAL_UINT16(estEau(pixels[p]) ? couleurs[pixels[p] & 3] : pixels[p], copie[p]);
    }
  printf("  %d tuiles avec de l'eau, %d pixels d'eau dont %d animes\n", tuilesAvecEau, eau, reperes);
  TEST_ASSERT_GREATER_THAN(0, tuilesAvecEau);
  TEST_ASSERT_GREATER_THAN(eau / 2, reperes);  // la plupart (hors rives et reflets)
}

// Traces : légères sur la neige et le sable dès qu'on roule, gomme sur la route seulement en
// dérapant ou en freinant fort, rien sur l'eau ni les ponts ; roues arrière derrière le centre
void test_traces_selon_le_sol() {
  Voiture v;
  v.vy = -40;  // tout droit vers le haut (angle 0)
  const Commande droit{1, 0}, frein{-1, 0};
  TEST_ASSERT_EQUAL(GenreTrace::AUCUNE, trace(v, droit, Sol::GRANDE_ROUTE));
  TEST_ASSERT_EQUAL(GenreTrace::LEGERE, trace(v, droit, Sol::NEIGE));
  TEST_ASSERT_EQUAL(GenreTrace::LEGERE, trace(v, droit, Sol::SABLE));
  TEST_ASSERT_EQUAL(GenreTrace::AUCUNE, trace(v, droit, Sol::HERBE));
  TEST_ASSERT_EQUAL(GenreTrace::GOMME, trace(v, frein, Sol::GRANDE_ROUTE));
  TEST_ASSERT_EQUAL(GenreTrace::AUCUNE, trace(v, frein, Sol::PONT));
  Voiture glisse;
  glisse.vx = 30;  // de travers
  TEST_ASSERT_EQUAL(GenreTrace::GOMME, trace(glisse, droit, Sol::ROUTE));
  TEST_ASSERT_EQUAL(GenreTrace::LEGERE, trace(glisse, droit, Sol::HERBE));
  TEST_ASSERT_EQUAL(GenreTrace::AUCUNE, trace(glisse, droit, Sol::EAU));
  TEST_ASSERT_EQUAL(GenreTrace::AUCUNE, trace(Voiture(), droit, Sol::NEIGE));  // à l'arrêt
  const Roues r = rouesArriere(Voiture());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, ROUE_ARRIERE, r.gy);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -ECART_ROUES, r.gx);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, ECART_ROUES, r.dx);
}

// Traces avec la vraie physique : 2 s tout droit à fond puis 1 s volant à fond, sur chaque sol.
// (Avant : seuil de dérapage de 12 px/s jamais atteint sur la route, l'herbe ni les chemins)
void test_traces_avec_la_conduite() {
  struct Attendu { Sol sol; bool toutDroit, enVirage; };
  const Attendu attendus[] = {{Sol::GRANDE_ROUTE, false, true}, {Sol::ROUTE, false, true}, {Sol::BETON, false, true},
                              {Sol::CHEMIN, true, true},        {Sol::TERRE, true, true},  {Sol::CHAMP, true, true},
                              {Sol::SABLE, true, true},         {Sol::NEIGE, true, true},  {Sol::HERBE, false, true},
                              {Sol::GLACE, false, true}};
  for (const Attendu& a : attendus) {
    Voiture v;
    int droit = 0, virage = 0;
    for (int k = 0; k < 240; k++) {
      conduire(v, {1, 0}, a.sol, PAS_S);
      droit += trace(v, {1, 0}, a.sol) != GenreTrace::AUCUNE;
    }
    for (int k = 0; k < 120; k++) {
      conduire(v, {1, 1}, a.sol, PAS_S);
      virage += trace(v, {1, 1}, a.sol) != GenreTrace::AUCUNE;
    }
    char message[64];
    snprintf(message, sizeof(message), "sol %d : %d pas tout droit, %d en virage", (int)a.sol, droit, virage);
    TEST_ASSERT_TRUE_MESSAGE(a.toutDroit ? droit > 200 : droit == 0, message);
    TEST_ASSERT_TRUE_MESSAGE(a.enVirage ? virage > 30 : virage == 0, message);
  }
}

// Peinture en morceaux (Tuiles::avancer) : chaque tuile identique, pixel pour pixel, à la peinture
// d'un coup ; la fenêtre bouge en route (tuiles abandonnées puis reprises) et une urgence (exiger)
// tombe au milieu d'une peinture. Durée de chaque morceau de peinture affichée
// ---------- Police ----------
// Joueur arrêté au départ (sur la route), 2 patrouilles (course après 30 s) : elles restent sur la
// route et le capturent ; après une capture, pas d'autre par la même patrouille pendant le répit.
// Puis le joueur arrêté à plusieurs endroits (sur la route ou non) : toujours sur la route
void test_police_rejoint_le_joueur() {
  for (uint32_t graine : {GRAINE, 1344382309u, 2331257827u}) {
    static Monde m;
    m.initialiser(graine);
    static Police p;
    p.commencer(m);
    const Depart d = m.depart();
    Voiture joueur;
    joueur.x = d.x;
    joueur.y = d.y;
    joueur.angle = d.angle;
    int horsRoute = 0, captures = 0, pas = 0;
    float premiere = -1, derniere = -100;
    double usMax = 0, usTotal = 0;
    const float endroits[][2] = {{d.x, d.y}, {200, 130}, {-300, 70}, {500, -400}};
    float course = 0;
    for (const auto& e : endroits) {
      joueur.x = e[0];
      joueur.y = e[1];
      for (float s = 0; s < 30; s += 1 / 60.0f, course += 1 / 60.0f) {
        const auto a = std::chrono::steady_clock::now();
        p.actualiser(1 / 60.0f, joueur, course);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count();
        usTotal += us;
        usMax = us > usMax ? us : usMax;
        pas++;
        for (int k = 0; k < MAX_POLICE; k++) {
          const Patrouille& q = p.patrouille(k);
          if (q.active && !estRoute(m.sol(q.x, q.y))) horsRoute++;
        }
        if (p.capture(joueur)) {
          captures++;
          if (premiere < 0) premiere = course;
          // Avant la 2e patrouille : la suivante n'arrive que DELAI_RETOUR_POLICE_S après une capture
          if (course < SECONDE_PATROUILLE_S) TEST_ASSERT_TRUE(course - derniere > DELAI_RETOUR_POLICE_S);
          else TEST_ASSERT_TRUE(course - derniere > 0.5f);  // pas deux captures de suite
          derniere = course;
        }
      }
    }
    printf("  graine %u : 1re capture a %.1f s, %d captures en %.0f s, %d pas hors route, %d patrouille(s) | "
           "actualiser %.1f us en moyenne, %.1f au pire (Mac)\n",
           graine, premiere, captures, course, horsRoute, p.nombre(), usTotal / pas, usMax);
    TEST_ASSERT_EQUAL_INT(0, horsRoute);
    TEST_ASSERT_TRUE(premiere > PREMIERE_PATROUILLE_S && premiere < 25);  // rejoint, pas avant la 1re patrouille
  }
}

// Même graine, mêmes mouvements du joueur : même poursuite
void test_police_meme_graine() {
  static Monde m;
  m.initialiser(GRAINE);
  static Police a, b;
  a.commencer(m);
  b.commencer(m);
  Voiture joueur;
  joueur.x = m.depart().x;
  joueur.y = m.depart().y;
  for (int s = 0; s < 40 * 60; s++) {
    a.actualiser(1 / 60.0f, joueur, s / 60.0f);
    b.actualiser(1 / 60.0f, joueur, s / 60.0f);
    a.capture(joueur);
    b.capture(joueur);
  }
  for (int k = 0; k < MAX_POLICE; k++) {
    TEST_ASSERT_EQUAL(a.patrouille(k).active, b.patrouille(k).active);
    TEST_ASSERT_EQUAL_FLOAT(a.patrouille(k).x, b.patrouille(k).x);
    TEST_ASSERT_EQUAL_FLOAT(a.patrouille(k).y, b.patrouille(k).y);
  }
}

// Capture : -5 s pendant la course seulement, événement EVT_POLICE
void test_capture_police() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  t.capturer();  // pas encore parti : rien
  TEST_ASSERT_FLOAT_WITHIN(0.01f, DUREE_TOUR_S, t.temps());
  Commande gaz;
  gaz.gaz = 1;
  t.actualiser(PAS_S, gaz);
  TEST_ASSERT_TRUE(t.etat() == Etat::COURSE);
  const float avant = t.temps();
  t.capturer();
  TEST_ASSERT_FLOAT_WITHIN(0.01f, avant - PENALITE_POLICE_S, t.temps());
  TEST_ASSERT_TRUE(t.evenements() & EVT_POLICE);
}

// Tuile de nuit : chaque pixel = celui du jour passé en nuit, sauf l'eau (repères gardés) et les
// fenêtres (allumées ou éteintes) ; en morceaux dans Tuiles comme d'un coup
void test_tuile_de_nuit() {
  static Monde m;
  m.initialiser(GRAINE);
  static uint8_t sols[COTE_SOL * COTE_SOL];
  static uint16_t jour[CASE * CASE], nuit[CASE * CASE];
  static ZoneSol zone;
  static std::vector<uint8_t> mem(Tuiles::tailleMemoire());
  static Tuiles t;
  t.initialiser(&m, mem.data());
  t.nuit(true);
  int eau = 0, fenetres = 0, allumees = 0;
  for (int32_t j = -2; j <= 2; j++)
    for (int32_t i = -2; i <= 2; i++) {
      zone.preparer(m, i * CASE - 1 + 0.5f, j * CASE - 1 + 0.5f, COTE_SOL, COTE_SOL);
      zone.lignes(0, COTE_SOL, sols);
      peindreTuile(m, i, j, sols, jour);
      peindreTuile(m, i, j, sols, nuit, true);
      for (int p = 0; p < CASE * CASE; p++) {
        const uint16_t d = jour[p], n = nuit[p];
        if (estEau(d)) {
          TEST_ASSERT_EQUAL_UINT16(d, n);
          eau++;
        } else if (d == FENETRE_MAISON || d == FENETRE_IMMEUBLE) {
          TEST_ASSERT_EQUAL_UINT16(fenetreDeNuit(i * CASE + p % CASE, j * CASE + p / CASE, m.graine()), n);
          fenetres++;
          allumees += n == FENETRE_ALLUMEE;
        } else {
          TEST_ASSERT_EQUAL_UINT16(enNuit(d), n);
          TEST_ASSERT_FALSE(estEau(n));
        }
      }
      t.fenetre(i, j);
      TEST_ASSERT_EQUAL_UINT16_ARRAY(nuit, t.exiger(i, j), CASE * CASE);
    }
  printf("  %d pixels d'eau, %d fenetres dont %d allumees\n", eau, fenetres, allumees);
  TEST_ASSERT_TRUE(fenetres > 0);
}

// Phares : seulement devant la voiture, dans le cône, jamais plus sombre
void test_phares() {
  static uint16_t image[64 * 64], avant[64 * 64];
  for (int p = 0; p < 64 * 64; p++) image[p] = avant[p] = enNuit(rgb565(90, 92, 98));
  eclairerPhares(image, 64, 64, 32, 40, 0, 30);  // vers le haut
  int eclaires = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      const uint16_t a = avant[y * 64 + x], c = image[y * 64 + x];
      TEST_ASSERT_TRUE(((c >> 11) & 31) >= ((a >> 11) & 31) && ((c >> 5) & 63) >= ((a >> 5) & 63) && (c & 31) >= (a & 31));
      if (c != a) {
        eclaires++;
        TEST_ASSERT_TRUE(y < 40 && y > 40 - 30);  // devant, dans la portée
      }
    }
  TEST_ASSERT_TRUE(image[30 * 64 + 32] != avant[30 * 64 + 32]);  // dans l'axe
  TEST_ASSERT_EQUAL_UINT16(avant[30 * 64 + 5], image[30 * 64 + 5]);  // loin sur le côté
  printf("  %d pixels eclaires\n", eclaires);
}

void test_peinture_en_morceaux() {
  static Monde m;
  m.initialiser(GRAINE);
  static std::vector<uint8_t> mem(Tuiles::tailleMemoire());
  static Tuiles t;
  t.initialiser(&m, mem.data());
  static uint8_t sols[COTE_SOL * COTE_SOL];
  static uint16_t attendu[CASE * CASE];
  static ZoneSol zone;
  int comparees = 0;
  auto comparer = [&](int32_t i, int32_t j) {
    const uint16_t* px = t.pixels(i, j);
    TEST_ASSERT_NOT_NULL(px);
    zone.preparer(m, i * CASE - 1 + 0.5f, j * CASE - 1 + 0.5f, COTE_SOL, COTE_SOL);
    zone.lignes(0, COTE_SOL, sols);
    peindreTuile(m, i, j, sols, attendu);
    char message[48];
    snprintf(message, sizeof(message), "tuile %d, %d", (int)i, (int)j);
    TEST_ASSERT_EQUAL_UINT16_ARRAY_MESSAGE(attendu, px, CASE * CASE, message);
    comparees++;
  };
  const int32_t centres[][2] = {{0, 0}, {1, 0}, {1, 1}, {3, -2}, {3, -1}};
  int appels = 0;
  for (const auto& c : centres) {
    t.fenetre(c[0], c[1]);
    // Quelques morceaux seulement (peinture interrompue par le déplacement), puis une urgence
    for (int k = 0; k < 150 && t.avancer(c[0] * CASE, c[1] * CASE); k++) appels++;
    t.exiger(c[0] + 2, c[1] - 2);
    comparer(c[0] + 2, c[1] - 2);
  }
  while (t.avancer(3 * CASE, -1 * CASE)) appels++;
  for (int32_t j = -3; j <= 1; j++)
    for (int32_t i = 1; i <= 5; i++) comparer(i, j);
  printf("  %d tuiles comparees, %d appels a avancer()\n", comparees, appels);

  // Durée des morceaux de peinture (sur le Mac ; l'ESP32 est environ 200 fois plus lent)
  static uint16_t px[CASE * CASE];
  double pire = 0, total = 0;
  int morceaux = 0;
  for (int32_t j = -5; j <= 5; j++)
    for (int32_t i = -5; i <= 5; i++) {
      zone.preparer(m, i * CASE - 1 + 0.5f, j * CASE - 1 + 0.5f, COTE_SOL, COTE_SOL);
      zone.lignes(0, COTE_SOL, sols);
      PeintureTuile p;
      p.commencer(m, i, j);
      bool fini = false;
      while (!fini) {
        const auto a = std::chrono::steady_clock::now();
        fini = p.morceau(sols, px);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count();
        if (us > pire) pire = us;
        total += us;
        morceaux++;
      }
    }
  printf("  peinture : %d morceaux pour 121 tuiles, %.1f us en moyenne, %.1f us au pire\n", morceaux,
         total / morceaux, pire);
}

// ---------- Trafic ----------
namespace {
// Joueur arrêté successivement en plusieurs endroits du monde (10 s chacun) ; à chaque pas : voitures
// hors de la route, chevauchements entre elles (hors celles qui passent à travers après BLOQUEE_S)
// et avec le joueur, distance parcourue. Durée de actualiser() mesurée
struct BilanTrafic {
  int pas = 0, horsRoute = 0, chevauchements = 0, surJoueur = 0, voitures = 0, carrefours = 0;
  float immobileMax = 0;  // s : la plus longue immobilité d'une voiture, à moins de 1 px/s (hors derrière le joueur)
  double distance = 0, usMax = 0, usTotal = 0;
  float premierX = 0, premierY = 0;
};
BilanTrafic simulerTrafic(uint32_t graine, float secondesParEndroit = 10) {
  static Monde m;
  m.initialiser(graine);
  static Trafic t;
  BilanTrafic b;
  const float endroits[][2] = {{32, 0}, {200, 130}, {-300, 70}, {500, -400}, {-150, -600}, {900, 250}};
  bool premier = true;
  for (const auto& e : endroits) {
    Voiture joueur;
    joueur.x = e[0];
    joueur.y = e[1];
    if (premier) t.commencer(m, joueur.x, joueur.y);
    float avant[MAX_TRAFIC][2] = {}, immobile[MAX_TRAFIC] = {};
    for (int k = 0; k < MAX_TRAFIC; k++) { avant[k][0] = t.voiture(k).x; avant[k][1] = t.voiture(k).y; }
    for (float s = 0; s < secondesParEndroit; s += 1 / 60.0f) {
      const auto a = std::chrono::steady_clock::now();
      t.actualiser(1 / 60.0f, joueur);
      const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count();
      b.usTotal += us;
      if (us > b.usMax) b.usMax = us;
      b.pas++;
      for (int k = 0; k < MAX_TRAFIC; k++) {
        const VoitureTrafic& v = t.voiture(k);
        if (!v.active) continue;
        if (premier && b.voitures == 0) { b.premierX = v.x; b.premierY = v.y; }
        b.voitures++;
        b.carrefours += v.carrefour;
        if (!estRoute(m.sol(v.x, v.y))) b.horsRoute++;
        const float dx = v.x - avant[k][0], dy = v.y - avant[k][1];
        if (dx * dx + dy * dy < 100) b.distance += sqrtf(dx * dx + dy * dy);  // pas une nouvelle voiture
        const bool derriereJoueur = hypotf(v.x - joueur.x, v.y - joueur.y) < 25;
        // Immobile ou presque (moins de 1 px/s : une voiture peut s'approcher au ralenti sans fin)
        immobile[k] = dx * dx + dy * dy < (1 / 60.0f) * (1 / 60.0f) && !derriereJoueur ? immobile[k] + 1 / 60.0f : 0;
        if (immobile[k] > b.immobileMax) b.immobileMax = immobile[k];
        avant[k][0] = v.x;
        avant[k][1] = v.y;
        if (chevauchent(v.x, v.y, v.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W, joueur.x, joueur.y, joueur.angle,
                        DEMI_LONGUEUR, DEMI_LARGEUR))
          b.surJoueur++;
        for (int l = k + 1; l < MAX_TRAFIC; l++) {
          const VoitureTrafic& o = t.voiture(l);
          if (o.active && v.bloquee < BLOQUEE_S && o.bloquee < BLOQUEE_S &&
              chevauchent(v.x, v.y, v.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W, o.x, o.y, o.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W))
            b.chevauchements++;
        }
      }
    }
    premier = false;
  }
  return b;
}
}  // namespace

// Les voitures roulent (en moyenne plus de 15 px/s), toujours sur la route (anneau des ronds-points
// compris), sans se chevaucher ni chevaucher le joueur, et passent des carrefours
void test_trafic_roule_sur_la_route() {
  for (uint32_t graine : {GRAINE, 1344382309u, 2331257827u}) {
    const BilanTrafic b = simulerTrafic(graine);
    const double secondesVoiture = b.voitures / 60.0;
    printf("  graine %u : %.0f s de voiture, %.1f px/s en moyenne, %d pas hors route, %d chevauchements, "
           "%d sur le joueur, %.0f %% en carrefour, immobile %.1f s au plus | actualiser %.1f us en moyenne, %.1f au pire (Mac)\n",
           (unsigned)graine, secondesVoiture, b.distance / secondesVoiture, b.horsRoute, b.chevauchements,
           b.surJoueur, 100.0 * b.carrefours / b.voitures, b.immobileMax, b.usTotal / b.pas, b.usMax);
    TEST_ASSERT_TRUE(secondesVoiture > 100);
    TEST_ASSERT_TRUE(b.distance / secondesVoiture > 15);
    TEST_ASSERT_EQUAL_INT(0, b.horsRoute);
    TEST_ASSERT_EQUAL_INT(0, b.chevauchements);
    TEST_ASSERT_EQUAL_INT(0, b.surJoueur);
    TEST_ASSERT_TRUE(b.carrefours > 0);
    TEST_ASSERT_TRUE(b.immobileMax < 2 * BLOQUEE_S);  // jamais de bouchon sans fin (file : un peu plus que BLOQUEE_S)
  }
}

// Même graine, même joueur : même trafic
void test_trafic_meme_graine() {
  const BilanTrafic a = simulerTrafic(GRAINE, 3), b = simulerTrafic(GRAINE, 3);
  TEST_ASSERT_EQUAL_INT(a.voitures, b.voitures);
  TEST_ASSERT_EQUAL_FLOAT(a.premierX, b.premierX);
  TEST_ASSERT_EQUAL_FLOAT(a.premierY, b.premierY);
  TEST_ASSERT_EQUAL_FLOAT((float)a.distance, (float)b.distance);
}

// Le joueur garé sur la voie d'une voiture : elle freine et s'arrête derrière lui
void test_trafic_freine_derriere_le_joueur() {
  static Monde m;
  m.initialiser(GRAINE);
  static Trafic t;
  Voiture loin;
  loin.x = 1e5f;
  t.commencer(m, loin.x, loin.y);  // pas de voiture au départ (trop loin)
  // Une voiture sur la grande route j = 0 (bord (0, 0) - (1, 0)), vers la droite, joueur devant elle
  t.commencer(m, 32, -200);
  int k = -1;
  for (int i = 0; i < MAX_TRAFIC; i++)
    if (t.voiture(i).active) k = i;
  if (k < 0) TEST_IGNORE_MESSAGE("pas de voiture au depart de cette graine");
  const VoitureTrafic v0 = t.voiture(k);
  Voiture joueur;
  joueur.x = v0.x + sinf(v0.angle) * 25;
  joueur.y = v0.y - cosf(v0.angle) * 25;
  joueur.angle = v0.angle;
  float plusPres = 1e9f;
  for (int s = 0; s < 120; s++) {  // 2 s : arrêtée, pas encore repartie
    t.actualiser(1 / 60.0f, joueur);
    const VoitureTrafic& v = t.voiture(k);
    plusPres = fminf(plusPres, hypotf(v.x - joueur.x, v.y - joueur.y));
  }
  printf("  voiture arretee a %.1f px du joueur (vitesse %.1f px/s)\n", plusPres, t.voiture(k).v);
  TEST_ASSERT_TRUE(plusPres >= 9);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0, t.voiture(k).v);
}

// Le joueur arrêté sur la route dans chaque monde : aucune voiture ne l'attend sans fin (avant : une de
// chaque côté = coincé jusqu'à la fin du tour), elles font demi-tour sans jamais le toucher
void test_trafic_ne_bloque_pas_le_joueur() {
  int essais = 0, coincees = 0, carrefours = 0;
  for (uint32_t graine = 1; graine <= 40; graine++) {
    static Monde m;
    m.initialiser(graine);
    static Trafic t;
    t.commencer(m, 32, -200);
    for (int k = 0; k < MAX_TRAFIC; k++) {
      t.commencer(m, 32, -200);
      if (!t.voiture(k).active) continue;
      const VoitureTrafic v0 = t.voiture(k);
      Voiture joueur;
      joueur.x = v0.x + sinf(v0.angle) * 18;
      joueur.y = v0.y - cosf(v0.angle) * 18;
      joueur.angle = v0.angle;
      essais++;
      float attente = 0, pire = 0;
      for (int s = 0; s < 8 * 60; s++) {
        t.actualiser(1 / 60.0f, joueur);
        const VoitureTrafic& v = t.voiture(k);
        const bool pres = v.active && v.v < 1 && hypotf(v.x - joueur.x, v.y - joueur.y) < 16;
        attente = pres ? attente + 1 / 60.0f : 0;
        pire = fmaxf(pire, attente);
        TEST_ASSERT_TRUE(t.touche(joueur.x, joueur.y, joueur.angle, DEMI_LONGUEUR, DEMI_LARGEUR) < 0);
      }
      if (pire > 4) {
        coincees++;
        carrefours += t.voiture(k).carrefour;
      }
    }
  }
  printf("  %d voitures arretees par le joueur, %d encore la apres 4 s (%d dans un carrefour)\n", essais, coincees, carrefours);
  TEST_ASSERT_GREATER_THAN(30, essais);
  TEST_ASSERT_LESS_OR_EQUAL(essais / 10, coincees);  // dans un carrefour : pas de demi-tour, dépannage
}

// Coincé contre une voiture du trafic : le dépannage libère la place (avant : remis au même endroit,
// entre les mêmes voitures)
void test_depannage_degage_le_trafic() {
  static Monde m;
  m.initialiser(GRAINE);
  static Trafic t;
  t.commencer(m, 32, -200);
  int k = -1;
  for (int i = 0; i < MAX_TRAFIC; i++)
    if (t.voiture(i).active) k = i;
  if (k < 0) TEST_IGNORE_MESSAGE("pas de voiture au depart de cette graine");
  const VoitureTrafic v0 = t.voiture(k);
  static Tour tour;
  tour.commencer(m);
  tour.trafic(&t);
  Commande c;
  c.gaz = 1;
  tour.actualiser(0.02f, c);  // la course commence
  tour.placer(v0.x - sinf(v0.angle) * 11, v0.y + cosf(v0.angle) * 11, v0.angle);
  for (int s = 0; s < 30; s++) tour.actualiser(0.02f, c);  // pousse la voiture
  TEST_ASSERT_TRUE(tour.depanner());
  const Voiture v = tour.voiture();
  for (int i = 0; i < MAX_TRAFIC; i++)
    if (t.voiture(i).active) TEST_ASSERT_TRUE(hypotf(t.voiture(i).x - v.x, t.voiture(i).y - v.y) >= 25);
}

// Voiture du trafic = obstacle du tour : choc rapide -2 s et voiture arrêtée, choc lent sans pénalité,
// rien sans trafic branché
// Contact maintenu avec une voiture du trafic (le joueur la pousse) : elle ne s'arrête qu'au début
// du choc, puis repart (avant : arrêtée de nouveau à chaque instant de contact, bloquée pour toujours)
void test_trafic_pousse_repart() {
  static Monde m;
  m.initialiser(GRAINE);
  static Trafic t;
  t.commencer(m, 32, -200);
  int k = -1;
  for (int i = 0; i < MAX_TRAFIC; i++)
    if (t.voiture(i).active) k = i;
  if (k < 0) TEST_IGNORE_MESSAGE("pas de voiture au depart de cette graine");
  const VoitureTrafic v0 = t.voiture(k);
  static Tour tour;
  tour.commencer(m);
  tour.trafic(&t);
  tour.placer(v0.x, v0.y, v0.angle);
  const uint32_t cle = tour.collision(v0.x, v0.y, v0.angle);
  TEST_ASSERT_NOT_EQUAL(0, cle);
  Voiture loin;  // joueur arrêté 40 px derrière : il ne la gêne pas et elle ne disparaît pas
  loin.x = v0.x - sinf(v0.angle) * 40;
  loin.y = v0.y + cosf(v0.angle) * 40;
  for (int s = 0; s < 3 * 60; s++) {
    tour.heurter(cle, 40);  // même contact à chaque image
    t.actualiser(1 / 60.0f, loin);
  }
  const float parcouru = hypotf(t.voiture(k).x - v0.x, t.voiture(k).y - v0.y);
  printf("  voiture poussee : %.0f px parcourus en 3 s\n", parcouru);
  TEST_ASSERT_TRUE(t.voiture(k).active);
  TEST_ASSERT_TRUE(parcouru > 20);  // arrêtée 1 s puis repartie (34 px mesurés)
}

void test_choc_contre_le_trafic() {
  static Monde m;
  m.initialiser(GRAINE);
  static Trafic t;
  t.commencer(m, 32, -200);  // même voiture que test_trafic_freine_derriere_le_joueur
  int k = -1;
  for (int i = 0; i < MAX_TRAFIC; i++)
    if (t.voiture(i).active) k = i;
  if (k < 0) TEST_IGNORE_MESSAGE("pas de voiture au depart de cette graine");
  const VoitureTrafic v0 = t.voiture(k);
  // Joueur posé à côté de la voiture du trafic (de travers, sur elle)
  static Tour tour;
  tour.commencer(m);
  tour.placer(v0.x, v0.y, v0.angle);
  TEST_ASSERT_EQUAL_UINT32(0, tour.collision(v0.x, v0.y, v0.angle));  // route libre sans trafic
  tour.trafic(&t);
  const uint32_t cle = tour.collision(v0.x, v0.y, v0.angle + 1.57f);
  TEST_ASSERT_NOT_EQUAL(0, cle);
  tour.heurter(cle, 40);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, DUREE_TOUR_S - PENALITE_S, tour.temps());
  TEST_ASSERT_TRUE(t.voiture(k).arret > 0);
  TEST_ASSERT_EQUAL_FLOAT(0, t.voiture(k).v);
  // Choc lent : pas de pénalité
  static Tour lent;
  lent.commencer(m);
  lent.trafic(&t);
  lent.placer(v0.x, v0.y, v0.angle);
  lent.heurter(lent.collision(v0.x, v0.y, v0.angle), 10);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, DUREE_TOUR_S, lent.temps());
}

// Marquer : seulement le sol nu d'une tuile prête (ni décor, ni ombre, ni eau), couleur fixe
// (repasser ne change rien)
void test_marquer_les_tuiles() {
  static Monde m;
  m.initialiser(GRAINE);
  static std::vector<uint8_t> mem(Tuiles::tailleMemoire());
  static Tuiles t;
  t.initialiser(&m, mem.data());
  t.fenetre(0, 0);
  int marques = 0, refus = 0;
  for (int32_t j = -1; j <= 1; j++)
    for (int32_t i = -1; i <= 1; i++) {
      const uint16_t* p = t.exiger(i, j);
      static uint16_t avant[CASE * CASE];
      memcpy(avant, p, sizeof(avant));
      for (int y = 0; y < CASE; y += 3)
        for (int x = 0; x < CASE; x += 3) {
          const float wx = i * CASE + x + 0.5f, wy = j * CASE + y + 0.5f;
          t.marquer(wx, wy, GenreTrace::GOMME);
          const uint16_t une = p[y * CASE + x];
          t.marquer(wx, wy, GenreTrace::GOMME);
          TEST_ASSERT_EQUAL_UINT16(une, p[y * CASE + x]);  // repasser ne change rien
          const Sol s = m.sol(wx, wy);
          if (s == Sol::EAU || s == Sol::PONT || estEau(avant[y * CASE + x]))
            TEST_ASSERT_EQUAL_UINT16(avant[y * CASE + x], une);
          if (une != avant[y * CASE + x]) marques++;
          else refus++;
        }
    }
  t.marquer(100 * CASE, 0, GenreTrace::GOMME);  // tuile absente : rien
  printf("  %d pixels marques, %d laisses (deja de la couleur, decor, ombre, eau)\n", marques, refus);
  TEST_ASSERT_GREATER_THAN(0, marques);
}

// Poussière : jamais plus de MAX particules, toutes mortes après leur durée ; rien sur la route
// sans dérapage, de la poussière sur le sable
void test_poussiere() {
  Voiture v;
  v.vy = -50;
  Poussiere p;
  for (int k = 0; k < 50; k++) {
    p.emettre(v, Sol::GRANDE_ROUTE, false, 0.02f);
    p.actualiser(0.02f);
  }
  TEST_ASSERT_EQUAL_INT(0, p.nombre());
  int maxi = 0;
  for (int k = 0; k < 200; k++) {
    p.emettre(v, Sol::SABLE, false, 0.02f);
    p.actualiser(0.02f);
    maxi = p.nombre() > maxi ? p.nombre() : maxi;
    TEST_ASSERT_LESS_OR_EQUAL(Poussiere::MAX, p.nombre());
  }
  TEST_ASSERT_GREATER_THAN(5, maxi);
  for (int k = 0; k < 60; k++) p.actualiser(0.02f);  // 1,2 s sans émettre
  TEST_ASSERT_EQUAL_INT(0, p.nombre());
  p.emettre(v, Sol::ROUTE, true, 0.1f);  // fumée en dérapant
  TEST_ASSERT_GREATER_THAN(0, p.nombre());
}

// Caméra : regarde devant (au plus AVANCE_MAX px), sans sauter d'une image à l'autre, revient sur
// la voiture à l'arrêt ; la secousse reste dans SECOUSSE_PX et s'éteint après SECOUSSE_S
// Flèche : la pièce la plus proche, puis une autre une fois celle-ci ramassée
void test_piece_plus_proche() {
  static Monde m;
  m.initialiser(GRAINE);
  static Tour t;
  t.commencer(m);
  Piece p;
  TEST_ASSERT_TRUE(t.piecePlusProche(4, p));
  const float d = hypotf(p.x - t.voiture().x, p.y - t.voiture().y);
  // Aucune pièce plus proche dans ces cases
  const int32_t ci = (int32_t)floorf(t.voiture().x / CASE), cj = (int32_t)floorf(t.voiture().y / CASE);
  Piece q[2];
  for (int32_t j = cj - 4; j <= cj + 4; j++)
    for (int32_t i = ci - 4; i <= ci + 4; i++) {
      const int n = m.pieces(i, j, q);
      for (int k = 0; k < n; k++)
        TEST_ASSERT_TRUE(hypotf(q[k].x - t.voiture().x, q[k].y - t.voiture().y) >= d - 0.001f);
    }
  t.ramasser(p);
  Piece suivante;
  TEST_ASSERT_TRUE(t.piecePlusProche(4, suivante));
  TEST_ASSERT_NOT_EQUAL(p.cle, suivante.cle);
  TEST_ASSERT_FALSE(t.piecePlusProche(-1, suivante));  // aucune case : rien
  // Recherche étalée : 9 rangées pour un rayon de 4, même pièce que d'un coup
  RecherchePiece r;
  for (int k = 0; k < 8; k++) TEST_ASSERT_FALSE(r.avancer(t, m, 4));
  TEST_ASSERT_TRUE(r.avancer(t, m, 4));
  TEST_ASSERT_TRUE(r.trouvee());
  TEST_ASSERT_EQUAL_UINT32(suivante.cle, r.piece().cle);
}

void test_annonces() {
  Annonces a;
  a.ajouter(10, 20, "+3s +1", 1);
  TEST_ASSERT_EQUAL(1, a.nombre());
  for (int k = 0; k < 20; k++) a.actualiser(0.02f);  // 0,4 s : à mi-hauteur
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 20 - MONTEE_ANNONCE / 2, a.annonce(0).y);
  TEST_ASSERT_EQUAL_FLOAT(10, a.annonce(0).x);
  TEST_ASSERT_EQUAL_STRING("+3s +1", a.annonce(0).texte);
  for (int k = 0; k < 25; k++) a.actualiser(0.02f);  // après DUREE_ANNONCE_S
  TEST_ASSERT_EQUAL(0, a.nombre());
  // Pleine : la plus vieille part ; texte trop long coupé
  for (int k = 0; k <= Annonces::MAX; k++) a.ajouter(k, 0, "abcdefghijklmnop", (uint16_t)k);
  TEST_ASSERT_EQUAL(Annonces::MAX, a.nombre());
  TEST_ASSERT_EQUAL(1, a.annonce(0).couleur);
  TEST_ASSERT_EQUAL(11, (int)strlen(a.annonce(0).texte));
}

void test_camera() {
  Voiture v;
  Camera c;
  c.centrer(v);
  v.vx = 75;  // pleine vitesse vers la droite
  float avant = 0, sautMax = 0;
  for (int k = 0; k < 150; k++) {  // 3 s à 50 images/s
    v.x += v.vx / 50;
    c.suivre(v, 0.02f);
    sautMax = fmaxf(sautMax, fabsf(c.decalageX() - avant));
    avant = c.decalageX();
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(AVANCE_MAX + 0.01f, hypotf(c.decalageX(), c.decalageY()));
  }
  TEST_ASSERT_FLOAT_WITHIN(1, AVANCE_MAX, c.decalageX());  // installée devant
  TEST_ASSERT_LESS_THAN_FLOAT(1, sautMax);                 // en douceur
  TEST_ASSERT_FLOAT_WITHIN(0.01f, v.x + c.decalageX(), c.x());
  v.vx = 0;
  for (int k = 0; k < 200; k++) c.suivre(v, 0.02f);  // 4 s à l'arrêt
  TEST_ASSERT_FLOAT_WITHIN(0.5f, v.x, c.x());
  c.secouer();
  float ecartMax = 0;
  for (int k = 0; k < 10; k++) {
    c.suivre(v, 0.02f);
    ecartMax = fmaxf(ecartMax, hypotf(c.x() - v.x - c.decalageX(), c.y() - v.y - c.decalageY()));
  }
  TEST_ASSERT_GREATER_THAN_FLOAT(0.5f, ecartMax);
  TEST_ASSERT_LESS_OR_EQUAL_FLOAT(SECOUSSE_PX, ecartMax);
  for (int k = 0; k < 10; k++) c.suivre(v, 0.02f);  // après SECOUSSE_S + 0,2 s
  TEST_ASSERT_FLOAT_WITHIN(0.001f, v.x + c.decalageX(), c.x());
  c.centrer(v);
  TEST_ASSERT_EQUAL_FLOAT(v.x, c.x());
}

void test_tuile_route_et_herbe_differentes() {
  static Monde m;
  m.initialiser(GRAINE);
  TEST_ASSERT_TRUE(Tuiles::tailleMemoire() <= sizeof(memoireTuiles));
  Tuiles t;
  t.initialiser(&m, memoireTuiles);
  t.fenetre(0, 0);
  const uint16_t* p = t.exiger(0, 0);
  TEST_ASSERT_NOT_NULL(p);
  // Le départ (32, 0) est sur la grande route : bord de la case (0, 0), ligne y = 0
  // Toute la tuile peinte : chaque pixel route a une couleur de route (pas celle de l'herbe)
  int route = 0, autre = 0;
  for (int y = 0; y < CASE; y++)
    for (int x = 0; x < CASE; x++) {
      const Sol s = m.sol(x + 0.5f, y + 0.5f);
      if (estRoute(s)) route++; else autre++;
    }
  TEST_ASSERT_TRUE(route > 0);
  TEST_ASSERT_TRUE(autre > 0);
  // Même monde, même tuile : mêmes pixels
  static uint16_t copie[CASE * CASE];
  for (int k = 0; k < CASE * CASE; k++) copie[k] = p[k];
  t.vider();
  const uint16_t* p2 = t.exiger(0, 0);
  for (int k = 0; k < CASE * CASE; k++) TEST_ASSERT_EQUAL_UINT16(copie[k], p2[k]);
}

void test_tuiles_preparees_en_avance() {
  static Monde m;
  m.initialiser(GRAINE);
  Tuiles t;
  t.initialiser(&m, memoireTuiles);
  t.fenetre(3, -2);
  TEST_ASSERT_NULL(t.pixels(3, -2));
  // La première tuile préparée est celle du point visé
  while (t.nbFinies() == 0) TEST_ASSERT_TRUE(t.avancer(5 * CASE + 10, -2 * CASE + 10));
  TEST_ASSERT_NOT_NULL(t.pixels(5, -2));
  // Puis toute la fenêtre de 5 x 5
  int appels = 0;
  while (t.avancer(5 * CASE, -2 * CASE)) appels++;
  TEST_ASSERT_EQUAL_UINT32(NB_TUILES, t.nbFinies());
  for (int j = -4; j <= 0; j++)
    for (int i = 1; i <= 5; i++) TEST_ASSERT_NOT_NULL(t.pixels(i, j));
  // La fenêtre se déplace : les cases sorties sont réutilisées, celles qui restent sont gardées
  t.fenetre(4, -2);
  TEST_ASSERT_NOT_NULL(t.pixels(5, -2));
  while (t.avancer(6 * CASE, -2 * CASE)) {}
  TEST_ASSERT_EQUAL_UINT32(NB_TUILES + 5, t.nbFinies());
  TEST_ASSERT_NULL(t.pixels(1, -2));
  TEST_ASSERT_NOT_NULL(t.pixels(6, -2));
  printf("  %d morceaux pour une fenetre de %d tuiles\n", appels + 1, NB_TUILES);
}

// Le calcul par zone (tuiles) donne exactement sol() en chaque point, dans toutes les régions
void test_zone_identique_a_sol() {
  static Monde m;
  static ZoneSol z;
  static uint8_t sols[ZoneSol::LARGEUR_MAX * ZoneSol::LARGEUR_MAX];
  for (uint32_t graine : {GRAINE, 777u, 4242u, 7919u}) {
    m.initialiser(graine, false, graine == 7919u);  // le dernier : grandes régions (AVENTURE)
    int differences = 0, points = 0;
    for (int32_t j = -12; j <= 12; j += 3)
      for (int32_t i = -12; i <= 12; i += 3) {
        const float x0 = i * (float)CASE - 1 + 0.5f, y0 = j * (float)CASE - 1 + 0.5f;
        z.preparer(m, x0, y0, COTE_SOL, COTE_SOL);
        z.lignes(0, 30, sols);
        z.lignes(30, COTE_SOL, sols + 30 * COTE_SOL);
        for (int y = 0; y < COTE_SOL; y++)
          for (int x = 0; x < COTE_SOL; x++) {
            points++;
            if (sols[y * COTE_SOL + x] != (uint8_t)m.sol(x0 + x, y0 + y)) differences++;
          }
      }
    TEST_ASSERT_EQUAL_INT(0, differences);
    TEST_ASSERT_TRUE(points > 100000);
  }
}

void test_duree_d_une_tuile() {
  static Monde m;
  m.initialiser(GRAINE);
  Tuiles t;
  t.initialiser(&m, memoireTuiles);
  t.fenetre(10, 10);
  const auto t0 = std::chrono::steady_clock::now();
  for (int k = 0; k < 9; k++) t.exiger(9 + k % 3, 9 + k / 3);
  const auto t1 = std::chrono::steady_clock::now();
  printf("  tuile complete (sol + peinture + decor) : %.2f ms (Mac)\n",
         std::chrono::duration<double, std::milli>(t1 - t0).count() / 9);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_hasard_deterministe);
  RUN_TEST(test_meme_graine_meme_monde);
  RUN_TEST(test_monde_inchange);
  RUN_TEST(test_toutes_les_regions);
  RUN_TEST(test_routes_continues);
  RUN_TEST(test_ponts_sur_l_eau);
  RUN_TEST(test_decor_hors_route_et_eau);
  RUN_TEST(test_pieces_sur_les_routes);
  RUN_TEST(test_depart_sur_la_route);
  RUN_TEST(test_vitesse_maxi_selon_le_sol);
  RUN_TEST(test_turbo);
  RUN_TEST(test_la_glace_derape);
  RUN_TEST(test_l_eau_bloque);
  RUN_TEST(test_collision_penalite);
  RUN_TEST(test_choc_lent_sans_penalite);
  RUN_TEST(test_jamais_coincee_contre_un_obstacle);
  RUN_TEST(test_jamais_coincee_sur_un_pont);
  RUN_TEST(test_depannage_seulement_en_course);
  RUN_TEST(test_depannage_seulement_apres_un_contact);
  RUN_TEST(test_depannage_vers_un_endroit_degage);
  RUN_TEST(test_depannage_dans_le_sens_de_la_route);
  RUN_TEST(test_pieces_combo_et_bonus);
  RUN_TEST(test_chrono_premiere_acceleration);
  RUN_TEST(test_duree_de_generation);
  RUN_TEST(test_tuile_route_et_herbe_differentes);
  RUN_TEST(test_eau_animee);
  RUN_TEST(test_peinture_en_morceaux);
  RUN_TEST(test_trafic_roule_sur_la_route);
  RUN_TEST(test_trafic_meme_graine);
  RUN_TEST(test_trafic_freine_derriere_le_joueur);
  RUN_TEST(test_choc_contre_le_trafic);
  RUN_TEST(test_trafic_pousse_repart);
  RUN_TEST(test_trafic_ne_bloque_pas_le_joueur);
  RUN_TEST(test_depannage_degage_le_trafic);
  RUN_TEST(test_police_rejoint_le_joueur);
  RUN_TEST(test_police_meme_graine);
  RUN_TEST(test_capture_police);
  RUN_TEST(test_tuile_de_nuit);
  RUN_TEST(test_phares);
  RUN_TEST(test_traces_selon_le_sol);
  RUN_TEST(test_traces_avec_la_conduite);
  RUN_TEST(test_marquer_les_tuiles);
  RUN_TEST(test_poussiere);
  RUN_TEST(test_camera);
  RUN_TEST(test_piece_plus_proche);
  RUN_TEST(test_annonces);
  RUN_TEST(test_tuiles_preparees_en_avance);
  RUN_TEST(test_zone_identique_a_sol);
  RUN_TEST(test_duree_d_une_tuile);
  return UNITY_END();
}
